/* c3code: features/agent_git_ui.c. What Claude Code did to the repository, followed (roadmap 91a): when it says it
 * committed, pushed, merged or rebased, the folder's git state is looked at then, not only when the turn ends; what it
 * did is said in the thread (work/agent_git words its gitOperation); and a push it made is followed as one made from
 * c3code is (EV_PUSHED: CI watching when the project asks for it, the pull request onto the Linear issue). */
#include "app/c3.h"
#include "work/agent_git.h"

static void git_did(void *thread, const char *kind, const char *branch, const char *words, int what)
{
    Thread *t = thread;
    (void)branch;
    if (!t) return;
    if (kind) { git_refresh(t, TRUE); return; }   /* a signal: look again */
    if (words && *words) {
        log_c3(t, "info", words);
        if (t == g_cur) acc_announce_a(words);
    }
    if (what & AG_PUSH) ev_publish(EV_PUSHED, t->id, NULL, NULL);
}
__attribute__((constructor)) static void agent_git_register(void) { g_git_did = git_did; }
