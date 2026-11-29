/* c3code engine: each agent's command line, in one place (see agent_cmd.h). */
#include "engine/agent_cmd.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

typedef struct { char *b; size_t cap, len; int full; } Out;
static void add(Out *o, const char *s)
{
    size_t k = strlen(s);
    if (o->full || o->len + k + 1 > o->cap) { o->full = 1; return; }
    memcpy(o->b + o->len, s, k + 1);
    o->len += k;
}
static void addf(Out *o, const char *fmt, const char *a)
{
    char tmp[2400];
    int n = snprintf(tmp, sizeof tmp, fmt, a);
    if (n < 0 || (size_t)n >= sizeof tmp) { o->full = 1; return; }
    add(o, tmp);
}

static void toml_str(const char *s, char *out, size_t cap)   /* a TOML string inside a quoted command-line argument */
{
    size_t k = 0;
    out[k++] = '\\'; out[k++] = '"';
    for (; *s && k + 8 < cap; s++) {
        if (*s == '\\') { out[k++] = '\\'; out[k++] = '\\'; }
        else if (*s == '"') { out[k++] = '\\'; out[k++] = '\\'; out[k++] = '\\'; out[k++] = '"'; }
        else out[k++] = *s;
    }
    out[k++] = '\\'; out[k++] = '"';
    out[k] = 0;
}

int codex_mcp_overrides(const char *mcp_json, char *out, size_t cap)
{
    Out o = { out, cap, 0, 0 };
    out[0] = 0;
    cJSON *root = mcp_json ? cJSON_Parse(mcp_json) : NULL, *srv;
    cJSON_ArrayForEach(srv, cJSON_GetObjectItemCaseSensitive(root, "mcpServers")) {
        const cJSON *cmd = cJSON_GetObjectItemCaseSensitive(srv, "command");
        if (!cJSON_IsString(cmd) || !srv->string) continue;
        char v[600], arg[900];
        toml_str(cmd->valuestring, v, sizeof v);
        snprintf(arg, sizeof arg, "-c \"mcp_servers.%s.command=%s\" ", srv->string, v);
        add(&o, arg);
        char list[1500] = "[";
        size_t ll = 1;
        const cJSON *a;
        cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(srv, "args")) if (cJSON_IsString(a)) {
            toml_str(a->valuestring, v, sizeof v);
            ll += (size_t)snprintf(list + ll, sizeof list - ll, "%s%s", ll > 1 ? "," : "", v);
            if (ll >= sizeof list - 2) { o.full = 1; break; }
        }
        snprintf(list + ll, sizeof list - ll, "]");
        char arg2[1700];
        snprintf(arg2, sizeof arg2, "-c \"mcp_servers.%s.args=%s\" ", srv->string, list);
        add(&o, arg2);
    }
    cJSON_Delete(root);
    return !o.full;
}

int agent_cmd_claude(const AgentCmd *c, char *out, size_t cap)
{
    Out o = { out, cap, 0, 0 };
    out[0] = 0;
    addf(&o, "-p --input-format stream-json --output-format stream-json --verbose --include-partial-messages --include-hook-events --permission-prompt-tool stdio --permission-mode %s", c->mode && *c->mode ? c->mode : "default");   /* (stdio: it asks c3code, roadmap 36; hook events: a hook that failed or blocked, roadmap 47) */
    if (c->session && *c->session) addf(&o, " --resume %s", c->session);
    else if (c->fork_from && *c->fork_from) {
        addf(&o, " --resume %s --fork-session", c->fork_from);   /* the parent's conversation, a new id */
        if (c->fork_at && *c->fork_at) addf(&o, " --resume-session-at %s", c->fork_at);   /* ...up to there (roadmap 67) */
        if (c->fork_at && *c->fork_at && c->fork_drops && *c->fork_drops) addf(&o, " --resume-drops-turn %s", c->fork_drops);
    }
    if (c->model && *c->model) addf(&o, " --model %s", c->model);
    if (c->effort && *c->effort) addf(&o, " --effort %s", c->effort);
    for (const char *d = c->add_dirs; d && *d; ) {   /* other folders it works in */
        const char *e = strchr(d, '\n');
        size_t L = e ? (size_t)(e - d) : strlen(d);
        char dir[1100];
        if (L >= sizeof dir) { o.full = 1; break; }
        memcpy(dir, d, L); dir[L] = 0;
        if (L) addf(&o, " --add-dir \"%s\"", dir);
        d = e ? e + 1 : d + L;
    }
    if (c->mcp_path && *c->mcp_path) addf(&o, " --mcp-config \"%s\"", c->mcp_path);
    if (c->sandbox_args && *c->sandbox_args) addf(&o, " %s", c->sandbox_args);
    return !o.full;
}

int agent_cmd_codex(const AgentCmd *c, char *out, size_t cap)
{
    Out o = { out, cap, 0, 0 };
    out[0] = 0;
    char mc[4096];
    if (!codex_mcp_overrides(c->mcp_json, mc, sizeof mc)) return 0;
    add(&o, mc);   /* -c overrides before the subcommand */
    if (c->sandbox_args && *c->sandbox_args) { add(&o, c->sandbox_args); add(&o, " "); }
    add(&o, "app-server");
    return !o.full;
}
