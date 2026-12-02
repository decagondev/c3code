/* c3code: features/fast_mode.c. Fast, chosen for a thread (roadmap 89a). "Turn on Fast" / "Turn off Fast" in Ctrl+K:
 * Claude Code's fast mode ("fastMode" in its --settings, so its session resumes with it) or Codex's fast tier
 * (serviceTier, from the next turn). What the agent says of it is said in the thread (on; or why it isn't), and
 * "Fast" shows beside the model while it runs fast. The words are work/fast_mode's. */
#include "app/c3.h"

static const char *codex_fast_words(const Thread *t)   /* its model's fast tier, in Codex's words; NULL: none (or not known yet) */
{
    const CxModel *c = t->model_sel[0] ? cx_find(t->model_sel) : t->model[0] && cx_find(t->model) ? cx_find(t->model) : cx_default();   /* (chosen; else the one it runs; else Codex's default) */
    return c && c->fast[0] ? c->fast : NULL;
}

static void fast_state(void *c, int on, const char *state, const char *reason)
{
    Thread *t = c;
    char say[600];
    t->fast_on = on;
    fast_state_words(t->provider == PROV_CODEX, t->fast_sel, on, state, reason, t->provider == PROV_CODEX ? codex_fast_words(t) : NULL, say, sizeof say);
    if (say[0]) { log_c3(t, "info", say); if (t == g_cur) acc_announce_a(say); }
    if (t == g_cur) update_controls();
    invalidate_chrome();
}
__attribute__((constructor)) static void fast_mode_register(void) { g_fast_state = fast_state; }

static void fast_choose(Thread *t, int sel)
{
    if (!t || (t->provider != PROV_CLAUDE && t->provider != PROV_CODEX) || !fast_choice_valid(sel) || sel == t->fast_sel) return;
    BOOL codex = t->provider == PROV_CODEX, run = t->session.agent.running;
    t->fast_sel = sel;
    char m[400];
    fast_choice_words(codex, sel, run, t->session.busy, codex ? codex_fast_words(t) : NULL, m, sizeof m);
    turn_set_fast(&t->tn, sel);   /* Codex: its next turn asks for the tier; either: what it says of it is said again */
    if (!codex && run) t->session.restart_pending = TRUE;   /* Claude Code takes it only as a session starts, so it resumes with it */
    log_c3(t, "info", m);
    if (t == g_cur) acc_announce_a(m);
    save_index();
    update_controls();
    invalidate_chrome();
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

static BOOL fast_is_on(Thread *t) { return t->fast_sel == FAST_ON || (t->fast_sel == FAST_AGENT && t->fast_on); }
static BOOL when_fast(Thread *t)
{
    if (!t) return FALSE;
    if (t->provider == PROV_CLAUDE) return TRUE;
    return t->provider == PROV_CODEX && (g_ncx == 0 || codex_fast_words(t) || t->fast_on || t->fast_sel == FAST_ON);   /* (offered where its model has a fast tier) */
}
static const wchar_t *fast_label(Thread *t) { return t && fast_is_on(t) ? L"Turn off Fast" : L"Turn on Fast"; }
static const wchar_t *fast_sub(Thread *t)
{
    if (t && t->provider == PROV_CODEX) return L"Codex's fast tier, for this thread (it uses more of your plan)";
    return L"Claude Code's fast mode, for this thread (it draws on usage credits)";
}
static void run_fast(Thread *t) { if (t) fast_choose(t, fast_is_on(t) ? FAST_OFF : FAST_ON); }
CMD(k_cmd_fast, 115, NULL, NULL, NULL, fast_label, fast_sub, when_fast, run_fast)
