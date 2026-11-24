/* c3code: features/mcp.c. A project's MCP servers: Ctrl+K > MCP servers for this project creates (or opens) .mcp.json,
 * which every agent then gets (core/mcp_config.c): Claude with --mcp-config, Codex as config overrides, the ACP agents
 * in their session. */
#include "app/c3.h"

static const wchar_t *cmd_mcp_label(Thread *t)
{
    static wchar_t lab[120];
    wchar_t p[MAX_PATH];
    int n = 0;
    if (t && mcp_config_path(WT(t->folder), p)) {
        char *s = mcp_config_read(WT(t->folder));
        cJSON *r = s ? cJSON_Parse(s) : NULL;
        n = cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(r, "mcpServers"));
        cJSON_Delete(r);
        free(s);
        _snwprintf(lab, 119, L"MCP servers for this project (%d in .mcp.json)\x2026", n);
    } else wcscpy(lab, L"MCP servers for this project\x2026");
    return lab;
}
static void cmd_mcp_run(Thread *t)
{
    if (!t) return;
    wchar_t p[MAX_PATH];
    if (!mcp_config_path(WT(t->folder), p)) {
        write_text_file(p, "{\n  \"mcpServers\": {\n  }\n}\n");
        log_c3(t, "info", "Created .mcp.json: add servers as \"name\": {\"command\": \"...\", \"args\": [...], \"env\": {...}}. Every agent in this "
                          "project gets them from its next session (Claude, Codex, Grok, OpenCode, Cursor).");
    }
    char *u = wide_to_utf8(p);
    pl_open(u);
    free(u);
}
CMD(k_cmd_mcp, 63, NULL, L".mcp.json: the tools every agent in this project gets", NULL, cmd_mcp_label, NULL, NULL, cmd_mcp_run)
