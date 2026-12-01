/* c3code: features/perm_view.c. What the agent may do here (roadmap 65a): "What may the agent do here?" in the command
 * palette, for a Claude or Codex thread whose session runs, asks the agent (engine/turn: Claude Code's
 * list_permission_rules, Codex's config/read for the folder) and says the answer in the thread (work/perm_rules): Claude
 * Code's rules by allow, ask and deny, where each is set, the extra folders and the settings files it skipped; for Codex,
 * the thread's own mode first, then what its settings say and where. Read-only. */
#include "app/c3.h"
#include "ui/commands.h"
#include "work/perm_rules.h"

int rule_forget_take(Thread *t, int ok, const char *json);   /* features/rule_forget.c (roadmap 83a): its answers first */

static void perms_answer(void *thread, int codex, int ok, const char *json)
{
    Thread *t = thread;
    if (!codex && rule_forget_take(t, ok, json)) return;
    int m = t->mode >= 0 && t->mode < mode_count(PROV_CODEX) ? t->mode : 0;
    char *md = ok ? (codex ? perms_codex_markdown(json, k_codex_approval[m], k_codex_sandbox[m]) : perms_claude_markdown(json)) : NULL;
    if (!md) {
        char w[600];
        snprintf(w, sizeof w, "%s couldn't say what it may do here (%.400s).", codex ? "Codex" : "Claude Code", ok ? "its answer wasn't one c3code knows" : json);
        log_c3(t, "error", w);
        return;
    }
    emit_c3(t, c3_event("permissions", md));
    free(md);
}

static BOOL when_perms(Thread *t) { return t && (t->provider == PROV_CLAUDE || t->provider == PROV_CODEX); }
static void run_perms(Thread *t)
{
    if (!t->session.agent.running || !turn_permissions(&t->tn)) log_c3(t, "info", "Its session isn't running: send a message first, then ask what it may do.");
}
CMD(k_cmd_perms, 104, L"What may the agent do here?", L"its rules: what it may do without asking, what it asks, what it never does, and where each is set", NULL, NULL, NULL, when_perms, run_perms)

__attribute__((constructor)) static void perms_register(void) { g_perms_show = perms_answer; }
