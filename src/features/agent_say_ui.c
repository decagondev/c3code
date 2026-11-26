/* c3code: features/agent_say_ui.c. What the agents say while they work that isn't the reply, said (roadmap 43a;
 * work/agent_say words it, engine/turn passes it on): an action auto mode, a rule, the mode or a hook refused; a change
 * of model and why; the agents' notices and warnings; and a session that couldn't be saved, which can't be resumed, as
 * something that needs you; and an MCP server that didn't start, or needs signing in (roadmap 45a). */
#include "app/c3.h"
#include "work/agent_say.h"

static void said_show(void *thread, int kind, const char *text)
{
    Thread *t = thread;
    if (kind == AS_WARNING) {
        char m[800];
        snprintf(m, sizeof m, "%s warns: %s", k_prov_names_a[t->provider], text);
        log_c3(t, "info", m);
        return;
    }
    if (kind == AS_LOCAL) {   /* a local command's answer (/usage...: roadmap 48a), as it said it: its lines kept (Markdown would join them) */
        size_t L = strlen(text), o = 0;
        char *m = malloc(L * 3 + 1);
        if (!m) return;
        for (size_t i = 0; i < L; i++) { if (text[i] == '\n' && i && text[i - 1] != '\n' && i + 1 < L && text[i + 1] != '\n') { m[o++] = ' '; m[o++] = ' '; } m[o++] = text[i]; }
        m[o] = 0;
        log_c3(t, "command_output", m);
        free(m);
        return;
    }
    log_c3(t, kind == AS_REFUSED || kind == AS_LOST || kind == AS_HOOK ? "error" : "info", text);
    if (kind == AS_LOST && !t->session_lost) { t->session_lost = 1; inbox_changed(); acc_announce_a(text); }
}

static void mcp_status_show(void *thread, const McpSt *s, const char *words)   /* an MCP server that didn't start (roadmap 45a) */
{
    Thread *t = thread;
    if (s->state == MS_OK) { if (t->mcp_trouble > 0) t->mcp_trouble--; inbox_changed(); return; }   /* fine again */
    log_c3(t, "error", words);
    t->mcp_trouble++;
    inbox_changed();
}

__attribute__((constructor)) static void agent_say_register(void) { g_said_show = said_show; g_mcp_status_show = mcp_status_show; }
