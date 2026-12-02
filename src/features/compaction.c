#include "app/c3.h"

/* this file's own functions */
static const wchar_t *cmd_compact_label(Thread *t);
static void cmd_compact_run(Thread *t);

/* c3code: features/compaction.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- context management: compact, or continue in a fresh thread with a summary ---------- */

static const char *k_handoff_prompt =
    "We're about to continue this work in a fresh session, because the context is getting full. Write a hand-off "
    "summary for that session: the goal, decisions made and why, the current state (what's done, what isn't), the "
    "files involved, open problems, and the next steps. Be concrete and complete but concise. Reply with the "
    "summary only.";

BOOL compact_native(const Thread *t)
{
    const ProviderOps *ops = provider_ops(t->provider);
    return ops->compact && ops->can_compact && ops->can_compact(t);
}

void compact_start(Thread *t)
{
    if (!t || t->session.busy) { wcscpy(g_flash, L"Wait for the turn to finish first"); g_flash_tick = GetTickCount(); return; }
    t->offer = 0;
    if (t == g_cur) update_attach_ui();
    if (compact_native(t)) {
        if (!t->session.agent.running && !agent_start(t)) return;
        t->session.compacting = TRUE;
        t->session.busy = TRUE;
        t->session.turn_start = GetTickCount();
        log_c3(t, "info", "Compacting the conversation\xE2\x80\xA6");
        provider_ops(t->provider)->compact(t);   /* providers/provider_ops.c */
        update_controls();
        invalidate_chrome();
        return;
    }
    /* everyone else: ask for a hand-off summary, then start a fresh thread from it */
    t->handoff_pending = TRUE;
    send_text(t, k_handoff_prompt, NULL, NULL);
}

void handoff_finish(Thread *t)
{
    t->handoff_pending = FALSE;
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *summary = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    if (!summary || !*summary) { free(summary); log_c3(t, "info", "No summary came back, so nothing was handed off."); return; }
    Thread *nt = thread_new(WT(t->folder), t->mode, t->provider);
    if (!nt) { free(summary); return; }
    strcpy(nt->model_sel, t->model_sel);
    strcpy(nt->effort_sel, t->effort_sel);
    strcpy(nt->acp_mode, t->acp_mode);
    u8_set(nt->wt_main, sizeof nt->wt_main, t->wt_main);
    strcpy(nt->wt_branch, t->wt_branch);
    strcpy(nt->wt_base, t->wt_base);
    int at = tab_index(t) + 1;
    if (at <= 0 || at > g_ntabs) at = g_ntabs;
    memmove(&g_tabs_list[at + 1], &g_tabs_list[at], (g_ntabs - at) * sizeof(Thread *));
    g_tabs_list[at] = nt;
    g_ntabs++;
    size_t cap = strlen(summary) + 300;
    char *msg = malloc(cap);
    snprintf(msg, cap, "This continues earlier work from another session. Here is its hand-off summary:\n\n%s\n\n"
             "Read it, check the current state of the files if needed, and continue from the next steps.", summary);
    free(summary);
    thread_select(nt);
    send_text(nt, msg, NULL, NULL);
    free(msg);
    snprintf(nt->title, sizeof nt->title, "%s (continued)", t->title);
    char *ut = xstrdup(nt->title), info[300];
    snprintf(info, sizeof info, "Continued in a fresh thread: \xE2\x80\x9C%s\xE2\x80\x9D.", ut ? ut : "");
    free(ut);
    log_c3(t, "info", info);
    save_index();
    invalidate_chrome();
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static const wchar_t *cmd_compact_label(Thread *t) { (void)t; return compact_native(t) ? L"Compact the conversation" : L"Continue in a fresh thread with a summary"; }
static void cmd_compact_run(Thread *t) { (void)t; if (t) compact_start(t); }
/* ---- where Claude Code compacts, chosen for the thread (roadmap 86) ---- */

void compact_choose(Thread *t, const char *choice)
{
    if (!t || t->provider != PROV_CLAUDE || !compact_choice_valid(choice) || !strcmp(choice, t->compact_sel)) return;
    int on, how = compact_choice_change(t->compact_sel, choice, &on);
    char now[60], m[400];
    compact_choice_words(choice, now, sizeof now);
    snprintf(t->compact_sel, sizeof t->compact_sel, "%s", choice);
    BOOL run = t->session.agent.running;
    if (how == 1 && run && turn_set_autocompact(&t->tn, on))   /* off or on: in the running session, at once */
        snprintf(m, sizeof m, on ? "Auto-compact is on again for this thread: Claude Code compacts by itself when it's nearly full."
                                 : "Auto-compact is off for this thread now: Claude Code won't compact by itself (Compact still does).");
    else if (how == 2 && run) {   /* a window: given only as a session starts, so it resumes with it */
        t->session.restart_pending = TRUE;
        snprintf(m, sizeof m, "Where Claude Code compacts: %s. Its session resumes with it %s.", now, t->session.busy ? "after this turn" : "on your next message");
    } else snprintf(m, sizeof m, "Where Claude Code compacts: %s, from your next message.", now);
    log_c3(t, "info", m);
    save_index();
    update_controls();
    invalidate_chrome();
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

static BOOL when_compact_choice(Thread *t) { return t && t->provider == PROV_CLAUDE; }
static void run_compact_choice(Thread *t)
{
    if (!t) return;
    HMENU m = CreatePopupMenu();
    for (int i = 0; k_compact_choices[i]; i++) {
        char w[60];
        compact_choice_words(k_compact_choices[i], w, sizeof w);
        if (w[0] >= 'a' && w[0] <= 'z') w[0] = (char)(w[0] - 32);
        wchar_t *ww = utf8_to_wide(w);
        AppendMenuW(m, MF_STRING | (!strcmp(t->compact_sel, k_compact_choices[i]) ? MF_CHECKED : 0), (UINT_PTR)(i + 1), ww ? ww : L"");
        free(ww);
    }
    menu_test_dump(m);
    RECT r;
    GetWindowRect(g_input, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_NONOTIFY, r.left, r.top - S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd >= 1 && k_compact_choices[cmd - 1]) compact_choose(t, k_compact_choices[cmd - 1]);
}
CMD(k_cmd_compact_choice, 108, L"Where Claude Code compacts\x2026", L"a window of its own for this thread, or auto-compact off", NULL, NULL, NULL, when_compact_choice, run_compact_choice)

CMD(k_cmd_compact, 22, NULL, L"when the context is getting full", NULL, cmd_compact_label, NULL, NULL, cmd_compact_run)
