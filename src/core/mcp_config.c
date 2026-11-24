/* c3code: core/mcp_config.c. A project's MCP servers: .mcp.json at the repository's top (the format Claude Code uses:
 * {"mcpServers": {"name": {"command": "...", "args": [...], "env": {...}}}}), passed to every agent. */
#include "app/c3.h"
#include "work/pack_core.h"

BOOL mcp_config_path(const wchar_t *folder, wchar_t *out)
{
    wchar_t top[MAX_PATH];
    if (!git_toplevel_w(folder, top)) { wcsncpy(top, folder, MAX_PATH - 1); top[MAX_PATH - 1] = 0; }
    _snwprintf(out, MAX_PATH - 1, L"%ls\\.mcp.json", top);
    out[MAX_PATH - 1] = 0;
    return GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES;
}

static char *project_mcp(const wchar_t *folder) { wchar_t p[MAX_PATH]; return mcp_config_path(folder, p) ? read_file(p, NULL) : NULL; }

char *mcp_config_read(const wchar_t *folder)   /* the project's MCP servers, with the team packs' (work/pack_core: the project's win) */
{
    char *proj = project_mcp(folder), *packs[8];
    int n = g_packs_mcp ? g_packs_mcp(packs, 8) : 0;
    if (!n) return proj;
    char *m = pack_mcp_merge(proj, (const char *const *)packs, n);
    for (int i = 0; i < n; i++) free(packs[i]);
    free(proj);
    return m;
}

BOOL mcp_config_path_agent(const wchar_t *folder, wchar_t *out)   /* for Claude's --mcp-config: the project's file, or (with packs) a merged copy */
{
    char *packs[8];
    int n = g_packs_mcp ? g_packs_mcp(packs, 8) : 0;
    for (int i = 0; i < n; i++) free(packs[i]);
    if (!n) return mcp_config_path(folder, out);
    char *m = mcp_config_read(folder);
    if (!m) return FALSE;
    unsigned h = 2166136261u;
    for (const wchar_t *p = folder; *p; p++) h = (h ^ (unsigned)*p) * 16777619u;
    _snwprintf(out, MAX_PATH - 1, L"%ls\\mcp-%08x.json", g_data_dir, h);
    out[MAX_PATH - 1] = 0;
    write_text_file(out, m);
    free(m);
    return TRUE;
}

static void toml_str(const char *s, char *out, size_t cap)   /* a TOML string inside a quoted command-line argument */
{
    size_t k = 0;
    out[k++] = '\\'; out[k++] = '"';
    for (; *s && k + 6 < cap; s++) {
        if (*s == '\\') { out[k++] = '\\'; out[k++] = '\\'; }
        else if (*s == '"') { out[k++] = '\\'; out[k++] = '\\'; out[k++] = '\\'; out[k++] = '"'; }
        else out[k++] = *s;
    }
    out[k++] = '\\'; out[k++] = '"';
    out[k] = 0;
}

void mcp_codex_args(const wchar_t *folder, wchar_t *out, size_t cap)   /* -c overrides for Codex, one server at a time */
{
    out[0] = 0;
    char *text = mcp_config_read(folder);
    cJSON *root = text ? cJSON_Parse(text) : NULL, *srv;
    free(text);
    char buf[4096];
    size_t len = 0;
    buf[0] = 0;
    cJSON_ArrayForEach(srv, cJSON_GetObjectItemCaseSensitive(root, "mcpServers")) {
        const char *cmd = jstr(srv, "command");
        if (!cmd || !srv->string) continue;
        char v[600];
        toml_str(cmd, v, sizeof v);
        len += (size_t)snprintf(buf + len, sizeof buf - len, "-c \"mcp_servers.%s.command=%s\" ", srv->string, v);
        const cJSON *a;
        char list[1500] = "[";
        size_t ll = 1;
        cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(srv, "args")) if (cJSON_IsString(a)) {
            toml_str(a->valuestring, v, sizeof v);
            ll += (size_t)snprintf(list + ll, sizeof list - ll, "%s%s", ll > 1 ? "," : "", v);
            if (ll >= sizeof list - 2) break;
        }
        snprintf(list + ll, sizeof list - ll, "]");
        len += (size_t)snprintf(buf + len, sizeof buf - len, "-c \"mcp_servers.%s.args=%s\" ", srv->string, list);
        if (len >= sizeof buf - 1) break;
    }
    cJSON_Delete(root);
    utf8_to_wbuf(buf, out, (int)cap);
}
