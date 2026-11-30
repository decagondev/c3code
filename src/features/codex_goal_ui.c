/* c3code: features/codex_goal_ui.c. Codex's own goal (roadmap 77a): "Give Codex a goal..." on a Codex thread takes the
 * goal from the message box and asks for a token budget (none, or one of a few), and sends it (engine/turn:
 * thread/goal/set); Codex then works toward it by itself, turn after turn. How it stands is said in the thread as its
 * status changes, and in what's running now while it's active. "Pause Codex's goal", "Resume Codex's goal" and
 * "Clear Codex's goal" while it has one. c3code's own goals ("Work toward a goal...") are another thing: its checks,
 * any agent, in a worktree of its own. */
#include "app/c3.h"
#include "ui/commands.h"

static void goal_show(void *thread, const CgGoal *g, int changed)
{
    Thread *t = thread;
    if (changed) {
        char m[800];
        if (g->set) cg_changed(g, m, sizeof m);
        else snprintf(m, sizeof m, "Codex's goal is cleared.");
        log_c3(t, !strcmp(g->status, "blocked") ? "error" : "info", m);
        if (g->set && (!strcmp(g->status, "complete") || !strcmp(g->status, "blocked"))) acc_announce_a(m);
    }
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}
static void goal_failed(void *thread, const char *why)
{
    char m[600];
    snprintf(m, sizeof m, "Codex refused that for its goal (%.400s).", why && *why ? why : "it didn't say why");
    log_c3((Thread *)thread, "error", m);
}
static void agent_turn(void *thread)   /* Codex started a turn itself, for its goal: working, as if you'd sent a message */
{
    Thread *t = thread;
    if (t->session.busy) return;
    t->session.busy = TRUE;
    t->session.turn_start = GetTickCount();
    update_controls();
    invalidate_chrome();
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

static BOOL running_codex(Thread *t) { return t && t->provider == PROV_CODEX && t->session.agent.running && t->tn.ready; }
static BOOL when_give(Thread *t) { return t && t->provider == PROV_CODEX && !t->tn.goal.set; }
static void run_give(Thread *t)
{
    int n = GetWindowTextLengthW(g_input);
    if (n <= 0) { wcscpy(g_flash, L"Type the goal in the message box first, then give it to Codex"); g_flash_tick = GetTickCount(); return; }
    if (!running_codex(t)) { log_c3(t, "info", "Codex's session isn't running: send a message first, then give it a goal."); return; }
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, L"No token budget");
    AppendMenuW(m, MF_STRING, 2, L"Up to 100,000 tokens");
    AppendMenuW(m, MF_STRING, 3, L"Up to 500,000 tokens");
    AppendMenuW(m, MF_STRING, 4, L"Up to 2,000,000 tokens");
    menu_test_dump(m);
    RECT r;
    GetWindowRect(g_input, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_NONOTIFY, r.left, r.top - S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd < 1 || cmd > 4) return;
    static const long long budget[] = { 0, 0, 100000, 500000, 2000000 };
    wchar_t *w = calloc((size_t)n + 1, sizeof *w);
    if (!w) return;
    GetWindowTextW(g_input, w, n + 1);
    char *ob = wide_to_utf8(w);
    free(w);
    if (ob && turn_goal_set(&t->tn, ob, budget[cmd])) {
        char m8[900];
        snprintf(m8, sizeof m8, "Gave Codex a goal%s: %.700s", cmd == 1 ? "" : cmd == 2 ? " (up to 100,000 tokens)" : cmd == 3 ? " (up to 500,000 tokens)" : " (up to 2,000,000 tokens)", ob);
        log_c3(t, "info", m8);
        SetWindowTextW(g_input, L"");
    } else log_c3(t, "info", "Codex is still answering about its goal: try again in a moment.");
    free(ob);
}
CMD(k_cmd_codex_goal, 108, L"Give Codex a goal\x2026", L"Codex's own: it works toward what's in the message box by itself, turn after turn, with a token budget if you give one", NULL, NULL, NULL, when_give, run_give)

static BOOL when_pause(Thread *t) { return t && t->provider == PROV_CODEX && t->tn.goal.set && !strcmp(t->tn.goal.status, "active"); }
static void run_pause(Thread *t) { if (!running_codex(t) || !turn_goal_status(&t->tn, "paused")) log_c3(t, "info", "Codex's session isn't running, or it's still answering about its goal."); }
CMD(k_cmd_codex_goal_pause, 109, L"Pause Codex's goal", L"it stops working toward it until you resume it", NULL, NULL, NULL, when_pause, run_pause)

static BOOL when_resume(Thread *t) { return t && t->provider == PROV_CODEX && t->tn.goal.set && strcmp(t->tn.goal.status, "active") && strcmp(t->tn.goal.status, "complete"); }
static void run_resume(Thread *t) { if (!running_codex(t) || !turn_goal_status(&t->tn, "active")) log_c3(t, "info", "Codex's session isn't running, or it's still answering about its goal."); }
CMD(k_cmd_codex_goal_resume, 110, L"Resume Codex's goal", L"it goes on working toward it", NULL, NULL, NULL, when_resume, run_resume)

static BOOL when_clear(Thread *t) { return t && t->provider == PROV_CODEX && t->tn.goal.set; }
static void run_clear(Thread *t) { if (!running_codex(t) || !turn_goal_clear(&t->tn)) log_c3(t, "info", "Codex's session isn't running, or it's still answering about its goal."); }
CMD(k_cmd_codex_goal_clear, 111, L"Clear Codex's goal", L"the thread has no goal of Codex's any more", NULL, NULL, NULL, when_clear, run_clear)

__attribute__((constructor)) static void codex_goal_register(void) { g_codex_goal_show = goal_show; g_codex_goal_failed = goal_failed; g_codex_agent_turn = agent_turn; }
