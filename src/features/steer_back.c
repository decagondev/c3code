/* c3code: features/steer_back.c. A message sent while Claude Code works, taken back while it waits (roadmap 88a). Claude
 * Code takes such a message in at its next step (61); until then "Take back the message sent while it works" in Ctrl+K
 * asks it to drop it (cancel_async_message). The thread says when it's taken in, taken back (the text back in the message
 * box, and not part of the conversation), or that it was too late. Codex takes its own at once, so it isn't offered. */
#include "app/c3.h"

static void steer_state(void *c, int what, const char *text)
{
    Thread *t = c;
    char say[700];
    BOOL here = what == TS_STEER_BACK && t == g_cur && GetWindowTextLengthW(g_input) == 0;
    if (here) { composer_set(text); SetFocus(g_input); int L = GetWindowTextLengthW(g_input); SendMessageW(g_input, EM_SETSEL, L, L); }
    turn_steer_words(what, text, here, say, sizeof say);
    log_c3(t, "info", say);
    acc_announce_a(say);
    invalidate_chrome();
}
__attribute__((constructor)) static void steer_back_register(void) { g_steer_state = steer_state; }

static BOOL when_back(Thread *t) { return t && t->provider == PROV_CLAUDE && t->session.agent.running && turn_steer_waiting(&t->tn) > 0; }
static void run_back(Thread *t)
{
    if (!t || !turn_unsteer(&t->tn)) log_c3(t, "info", "Nothing to take back: Claude Code has taken in every message sent while it works, or one is being taken back.");
}
CMD(k_cmd_steer_back, 114, L"Take back the message sent while it works", L"before Claude Code takes it in at its next step", NULL, NULL, NULL, when_back, run_back)
