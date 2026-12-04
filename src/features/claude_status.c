/* c3code: features/claude_status.c. Claude Code's status (roadmap 96): "/status" in the message box of a Claude Code
 * thread, or "Claude Code's status" in Ctrl+K, asks the running session for its own /status (get_status) and never sends
 * "/status" as a message; engine/turn says the answer in the thread, its lines kept (a local command's answer). A thread
 * whose session isn't running starts it first, resumed, as a question on the side's does. */
#include "app/c3.h"
#include "ui/commands.h"
#include "ui/accessible.h"

void claude_status(Thread *t)
{
    if (!t || t->provider != PROV_CLAUDE) return;
    if (!t->session.agent.running && !agent_start(t)) { log_c3(t, "error", "Claude Code's status wasn't read: Claude Code didn't start."); return; }
    if (!turn_status(&t->tn)) { log_c3(t, "error", "Claude Code's status wasn't read: Claude Code isn't running."); return; }
    acc_announce_a("Asking Claude Code for its status: it's said in the thread.");
}

static BOOL when_st(Thread *t) { return t && t->provider == PROV_CLAUDE; }
static void run_st(Thread *t) { claude_status(t); }

CMD(k_cmd_claude_status, 118, L"Claude Code's status", L"its own /status: version, session, account, model, servers", NULL, NULL, NULL, when_st, run_st)
