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
        const char *nm = k_prov_names_a[t->provider];
        if (!strncmp(text, nm, strlen(nm))) snprintf(m, sizeof m, "%s", text);   /* (it names the agent already: roadmap 63a) */
        else snprintf(m, sizeof m, "%s warns: %s", nm, text);
        log_c3(t, "info", m);
        acc_announce_a(m);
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
    if (kind == AS_DECLINED) {   /* declined, no other model took it (roadmap 72a): said, and the request back in the message box, to change */
        log_c3(t, "error", text);
        acc_announce_a(text);
        const char *last = hist_last(t);
        if (last) {
            if (t == g_cur && g_input) { if (GetWindowTextLengthW(g_input) == 0) composer_set(last); }
            else if (!t->draft) t->draft = utf8_to_wide(last);   /* (there when you go to it) */
        }
        return;
    }
    log_c3(t, kind == AS_REFUSED || kind == AS_LOST || kind == AS_HOOK ? "error" : "info", text);
    if (kind == AS_SWITCHED && t == g_cur) acc_announce_a(text);   /* another model for the turn (roadmap 72, 90): you hear it */
    if (kind == AS_LOST && !t->session_lost) { t->session_lost = 1; inbox_changed(); acc_announce_a(text); }
}

static void mcp_status_show(void *thread, const McpSt *s, const char *words)   /* an MCP server that didn't start (roadmap 45a) */
{
    Thread *t = thread;
    int k = 0;
    while (k < t->nmcp_bad && strcmp(t->mcp_bad[k], s->name)) k++;
    if (s->state == MS_OK || s->state == MS_OFF) {   /* fine again, or turned off: no longer one to fix */
        if (k < t->nmcp_bad) { memmove(&t->mcp_bad[k], &t->mcp_bad[k + 1], (size_t)(t->nmcp_bad - k - 1) * sizeof t->mcp_bad[0]); memmove(&t->mcp_bad_st[k], &t->mcp_bad_st[k + 1], (size_t)(t->nmcp_bad - k - 1) * sizeof t->mcp_bad_st[0]); t->nmcp_bad--; }
        if (t->mcp_trouble > 0) t->mcp_trouble--;
        inbox_changed();
        ev_publish(EV_CHANGED, t->id, NULL, NULL);
        return;
    }
    log_c3(t, "error", words);
    if (k == t->nmcp_bad && k < 8) { snprintf(t->mcp_bad[k], sizeof t->mcp_bad[k], "%s", s->name); t->nmcp_bad++; }
    if (k < 8) t->mcp_bad_st[k] = s->state;
    char m[300];   /* (roadmap 54a) fixed here */
    snprintf(m, sizeof m, "Fix it here: Ctrl+K, then %s the MCP server %s.", s->state == MS_SIGNIN ? "Sign in to" : "Start again:", s->name);
    if (s->state != MS_SIGNIN) snprintf(m, sizeof m, "Fix it here: Ctrl+K, then Start the MCP server %s again (or turn it off for this session).", s->name);
    log_c3(t, "info", m);
    t->mcp_trouble++;
    inbox_changed();
}

__attribute__((constructor)) static void agent_say_register(void) { g_said_show = said_show; g_mcp_status_show = mcp_status_show; }
