/* c3code: features/hooks_view.c. Which hooks run (roadmap 62a): "Which hooks run here?" in the command palette, for a
 * Claude or Codex thread whose session runs, asks the agent (engine/turn: Claude Code's get_hooks_listing, Codex's
 * hooks/list) and says its list in the thread (work/hooks_list): each hook's event, matcher, what it runs and where it's
 * set; those off, or not trusted yet. */
#include "app/c3.h"
#include "ui/commands.h"
#include "work/hooks_list.h"

static void hooks_answer(void *thread, int codex, int ok, const char *json)
{
    Thread *t = thread;
    char *md = ok ? (codex ? hooks_codex_markdown(json) : hooks_claude_markdown(json)) : NULL;
    if (!md) {
        char m[600];
        snprintf(m, sizeof m, "%s couldn't list its hooks (%.400s).", codex ? "Codex" : "Claude Code", ok ? "its answer wasn't one c3code knows" : json);
        log_c3(t, "error", m);
        return;
    }
    emit_c3(t, c3_event("hooks", md));
    free(md);
}

static BOOL when_hooks(Thread *t) { return t && (t->provider == PROV_CLAUDE || t->provider == PROV_CODEX); }
static void run_hooks(Thread *t)
{
    if (!t->session.agent.running || !turn_hooks(&t->tn)) log_c3(t, "info", "Its session isn't running: send a message first, then ask which hooks run.");
}
CMD(k_cmd_hooks, 68, L"Which hooks run here?", L"each hook the agent runs, what it runs and where it's set (the agent's own list)", NULL, NULL, NULL, when_hooks, run_hooks)

__attribute__((constructor)) static void hooks_register(void) { g_hooks_show = hooks_answer; }
