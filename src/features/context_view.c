/* c3code: features/context_view.c. What's in the agent's context (work/context_report): the instruction files it reads,
 * the conversation since the last compaction (what was said, and what its tools returned), what c3code added, its MCP
 * servers; against the total it reports; and plainly, what c3code can't see. */
#include "app/c3.h"
#include "work/context_report.h"

static int agent_kind(int p) { return p == PROV_CLAUDE ? CA_CLAUDE : p == PROV_CODEX ? CA_CODEX : p == PROV_GEMINI ? CA_GEMINI : p == PROV_COPILOT ? CA_COPILOT : p == PROV_CURSOR ? CA_CURSOR : CA_OTHER; }

static size_t file_size(const char *path) { size_t n = 0; char *b = pl_read_file(path, &n); free(b); return b ? n : 0; }

static void context_show(Thread *t, const char *why)   /* c3code's estimate; why: why Claude Code's own count isn't here, or NULL */
{
    CtxReport r;
    memset(&r, 0, sizeof r);
    r.used = t->ctx_used;
    r.window = t->ctx_window;
    char top[MAX_PATH * 3];
    wchar_t topw[MAX_PATH];
    if (git_toplevel_w(WT(t->folder), topw)) wset(top, sizeof top, topw); else u8_set(top, sizeof top, t->folder);
    const char *pf[8], *uf[4];
    int nu, np = context_instruction_files(agent_kind(t->provider), pf, 8, uf, 4, &nu);
    for (int i = 0; i < np; i++) {   /* the project's instruction files */
        char p[MAX_PATH * 3 + 64];
        snprintf(p, sizeof p, "%s\\%s", top, pf[i]);
        for (char *c = p + strlen(top); *c; c++) if (*c == '/') *c = '\\';
        size_t n = file_size(p);
        if (n) context_add(&r, CK_INSTRUCTIONS, pf[i], p, n, 0);
    }
    const char *home = getenv("USERPROFILE");
    for (int i = 0; i < nu && home; i++) {   /* and your own, from your home folder */
        char p[MAX_PATH * 3 + 64], name[96];
        snprintf(p, sizeof p, "%s\\%s", home, uf[i]);
        for (char *c = p + strlen(home); *c; c++) if (*c == '/') *c = '\\';
        snprintf(name, sizeof name, "~/%s (yours, every project)", uf[i]);
        size_t n = file_size(p);
        if (n) context_add(&r, CK_INSTRUCTIONS, name, p, n, 0);
    }
    int n = 0, from = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    for (int i = 0; i < n; i++) if (strstr(v[i], "\"compact_boundary\"")) from = i + 1;   /* a compaction starts it over */
    size_t said = 0, tools = 0;
    for (int i = from; i < n; i++) {
        cJSON *e = cJSON_Parse(v[i]);
        if (!e) continue;
        const char *c3 = jstr(e, "c3"), *type = jstr(e, "type");
        if (c3 && (!strcmp(c3, "user") || !strcmp(c3, "text")) && jstr(e, "text")) said += strlen(jstr(e, "text"));
        else if (c3 && !strcmp(c3, "tool_result") && jstr(e, "text")) tools += strlen(jstr(e, "text"));
        else if (type && (!strcmp(type, "assistant") || !strcmp(type, "user"))) {   /* Claude: text blocks, and what tools returned */
            const cJSON *b;
            cJSON_ArrayForEach(b, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(e, "message"), "content")) {
                const char *bt = jstr(b, "type");
                if (!bt) continue;
                if (!strcmp(bt, "text") && jstr(b, "text")) said += strlen(jstr(b, "text"));
                else if (!strcmp(bt, "tool_result")) {
                    const cJSON *c = cJSON_GetObjectItemCaseSensitive(b, "content");
                    if (cJSON_IsString(c)) tools += strlen(c->valuestring);
                    else { const cJSON *x; cJSON_ArrayForEach(x, c) if (jstr(x, "text")) tools += strlen(jstr(x, "text")); }
                } else if (!strcmp(bt, "tool_use")) { char *in = cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(b, "input")); tools += in ? strlen(in) : 0; free(in); }
            }
        }
        cJSON_Delete(e);
    }
    free(v);
    free(storage);
    if (said) context_add(&r, CK_CONVERSATION, from ? "Your messages and its replies (since the last compaction)" : "Your messages and its replies", NULL, said, 0);
    if (tools) context_add(&r, CK_CONVERSATION, "What its tools returned (files it read, command output)", NULL, tools, 0);
    if (t->carry) context_add(&r, CK_ADDED, "Context carried from a rewind (goes with your next message)", NULL, strlen(t->carry), 0);
    char *mcp = mcp_config_read(WT(t->folder));   /* the project's MCP servers */
    if (mcp) {
        cJSON *j = cJSON_Parse(mcp);
        const cJSON *servers = cJSON_GetObjectItemCaseSensitive(j, "mcpServers");
        int count = cJSON_GetArraySize(servers);
        if (count) context_add(&r, CK_TOOLS, "MCP servers for this project", NULL, 0, count);
        cJSON_Delete(j);
        free(mcp);
    }
    char *md = context_markdown(&r);
    if (why) {
        size_t L = strlen(md) + strlen(why) + 200;
        char *w = malloc(L);
        if (w) { snprintf(w, L, "Claude Code couldn't say (%s), so this is c3code's estimate.\n\n%s", why, md); free(md); md = w; }
    }
    emit_c3(t, c3_event("context", md));
    free(md);
}

static void context_answer(void *thread, int ok, const char *json)   /* Claude Code's own count (roadmap 59a) */
{
    Thread *t = thread;
    char *md = ok ? context_claude_markdown(json) : NULL;
    if (!md) { context_show(t, ok ? "its answer wasn't one c3code knows" : json); return; }
    emit_c3(t, c3_event("context", md));
    free(md);
}

static BOOL cmd_context_when(Thread *t) { return t != NULL; }
static void cmd_context_run(Thread *t)   /* Claude Code's own count when its session runs (roadmap 59a); else c3code's estimate */
{
    if (t->provider == PROV_CLAUDE && t->session.agent.running && turn_context(&t->tn)) return;   /* (its answer shows it) */
    context_show(t, NULL);
}
__attribute__((constructor)) static void context_register(void) { g_context_show = context_answer; }
CMD(k_cmd_context, 69, L"What's in the agent's context?", L"its instruction files, the conversation, what c3code added: sizes, and what c3code can't see", NULL, NULL, NULL, cmd_context_when, cmd_context_run)
