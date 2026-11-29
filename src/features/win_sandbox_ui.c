/* c3code: features/win_sandbox_ui.c. Codex's sandbox on Windows (roadmap 64a): when a Codex thread's session opens,
 * engine/turn asks windowsSandbox/readiness; if it isn't set up, the thread says so once, with what it's for and how to
 * set it up (work/win_sandbox). Two commands in the palette set it up: as an administrator (Windows asks; the stronger
 * one) or as you; each says how it went (windowsSandbox/setupCompleted). The agent doctor checks it too (doctor.c). */
#include "app/c3.h"
#include "ui/commands.h"
#include "work/win_sandbox.h"

static void sandbox_show(void *thread, int ws, const char *words)
{
    Thread *t = thread;
    if (!words || !*words) return;   /* (ready: nothing to say) */
    log_c3(t, ws == WS_SETUP_FAILED ? "error" : "info", words);
    if (ws != WS_SETUP_STARTED) acc_announce_a(words);
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

static BOOL when_codex(Thread *t) { return t && t->provider == PROV_CODEX; }
static void setup(Thread *t, int elevated)
{
    if (!t->session.agent.running || !turn_sandbox_setup(&t->tn, elevated))
        log_c3(t, "info", "Codex's session isn't running: send a message first, then set up its sandbox.");
}
static void run_admin(Thread *t) { setup(t, 1); }
static void run_user(Thread *t) { setup(t, 0); }
CMD(k_cmd_sbx_admin, 102, L"Set up Codex's sandbox as an administrator", L"Windows asks first; the stronger one, Codex's docs say (windowsSandbox/setupStart)", NULL, NULL, NULL, when_codex, run_admin)
CMD(k_cmd_sbx_user, 103, L"Set up Codex's sandbox as you", L"the weaker one, for when an administrator's setup is blocked", NULL, NULL, NULL, when_codex, run_user)

__attribute__((constructor)) static void win_sandbox_register(void) { g_sandbox_show = sandbox_show; }
