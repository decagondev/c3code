/* c3code: features/mcp_fix_ui.c. An MCP server that needs signing in or didn't start, fixed from c3code (roadmap 54a):
 * in the command palette, for the first one in trouble in this thread, "Sign in to the MCP server X" (its sign-in page
 * opened in your browser; c3code asks the agent until it's connected), "Start the MCP server X again", and (Claude Code)
 * "Turn the MCP server X off for this session". engine/turn does the asking; this opens the page and says how it went.
 * With C3CODE_NO_OPEN (the tests), the page isn't opened: its link goes to mcp_opened.txt in the data folder. */
#include "app/c3.h"
#include "ui/commands.h"
#include "ui/accessible.h"

static void fix_show(void *thread, const char *server, int ev, const char *text)
{
    Thread *t = thread;
    if (ev == MF_URL) {
        if (getenv("C3CODE_NO_OPEN")) {   /* (the tests) */
            char *dd = wide_to_utf8(g_data_dir), p[MAX_PATH * 3];
            snprintf(p, sizeof p, "%s\\mcp_opened.txt", dd ? dd : ".");
            pl_write_file(p, text, strlen(text));
            free(dd);
        } else {
            wchar_t *w = utf8_to_wide(text);
            if (w) { ShellExecuteW(g_hwnd, L"open", w, NULL, NULL, SW_SHOWNORMAL); free(w); }
        }
        char m[300];
        snprintf(m, sizeof m, "Sign in to the MCP server %s in your browser: c3code waits for it to connect (ten minutes at most).", server);
        log_c3(t, "info", m);
        acc_announce_a(m);
        return;
    }
    log_c3(t, ev == MF_FAILED ? "error" : "info", text);
    if (ev != MF_INFO) acc_announce_a(text);
}

static const char *first_bad(const Thread *t, int signin)   /* the first server in trouble (signin: the first that needs signing in) */
{
    for (int k = 0; t && k < t->nmcp_bad; k++) if (!signin || t->mcp_bad_st[k] == MS_SIGNIN) return t->mcp_bad[k];
    return NULL;
}

static void fix(Thread *t, int what)
{
    const char *s = first_bad(t, what == MCPF_SIGNIN);
    if (!s) return;
    char nm[80];
    snprintf(nm, sizeof nm, "%s", s);
    if (!t->session.agent.running || !turn_mcp_fix(&t->tn, nm, what)) {
        log_c3(t, "error", !t->session.agent.running ? "Its session isn't running: send a message first, then fix the MCP server."
                                                     : "This agent can't do that from c3code.");
        return;
    }
    if (what == MCPF_SIGNIN) {
        char m[200];
        snprintf(m, sizeof m, "Signing in to the MCP server %s\xE2\x80\xA6", nm);
        acc_announce_a(m);
    }
}

static BOOL when_signin(Thread *t) { return t && t->tn.kind != TK_ACP && first_bad(t, 1) != NULL; }
static BOOL when_restart(Thread *t) { return t && t->tn.kind != TK_ACP && first_bad(t, 0) != NULL; }
static BOOL when_off(Thread *t) { return t && t->provider == PROV_CLAUDE && first_bad(t, 0) != NULL; }
static const wchar_t *label(Thread *t, const wchar_t *fmt, int signin)
{
    static wchar_t b[3][160];
    static int k;
    wchar_t *o = b[k++ % 3], *w = utf8_to_wide(first_bad(t, signin) ? first_bad(t, signin) : "");
    _snwprintf(o, 159, fmt, w ? w : L"");
    o[159] = 0;
    free(w);
    return o;
}
static const wchar_t *label_signin(Thread *t) { return label(t, L"Sign in to the MCP server %ls", 1); }
static const wchar_t *label_restart(Thread *t) { return label(t, L"Start the MCP server %ls again", 0); }
static const wchar_t *label_off(Thread *t) { return label(t, L"Turn the MCP server %ls off for this session", 0); }
static void run_signin(Thread *t) { fix(t, MCPF_SIGNIN); }
static void run_restart(Thread *t) { fix(t, MCPF_RESTART); }
static void run_off(Thread *t) { fix(t, MCPF_OFF); }

CMD(k_cmd_mcp_signin, 64, L"Sign in to an MCP server", L"its sign-in page, in your browser; c3code waits for it to connect", NULL, label_signin, NULL, when_signin, run_signin)
CMD(k_cmd_mcp_restart, 65, L"Start an MCP server again", L"the agent starts it again and says how it went", NULL, label_restart, NULL, when_restart, run_restart)
CMD(k_cmd_mcp_off, 66, L"Turn an MCP server off for this session", L"Claude Code stops using its tools until the session starts again", NULL, label_off, NULL, when_off, run_off)

__attribute__((constructor)) static void mcp_fix_register(void) { g_mcp_fix_show = fix_show; }
