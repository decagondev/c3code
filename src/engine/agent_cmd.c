/* c3code engine: each agent's command line, in one place (see agent_cmd.h). */
#include "engine/agent_cmd.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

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


char *codex_mcp_config(const char *mcp_json)
{
    cJSON *root = mcp_json ? cJSON_Parse(mcp_json) : NULL, *srv, *out = cJSON_CreateObject(), *all = cJSON_AddObjectToObject(out, "mcp_servers");
    int n = 0;
    cJSON_ArrayForEach(srv, cJSON_GetObjectItemCaseSensitive(root, "mcpServers")) {
        if (!srv->string || !cJSON_IsObject(srv)) continue;
        const cJSON *cmd = cJSON_GetObjectItemCaseSensitive(srv, "command"), *url = cJSON_GetObjectItemCaseSensitive(srv, "url");
        cJSON *one = cJSON_CreateObject();
        if (cJSON_IsString(cmd) && *cmd->valuestring) {   /* one it runs: its command, arguments, environment, folder */
            cJSON_AddStringToObject(one, "command", cmd->valuestring);
            static const char *const keep[] = { "args", "env", "cwd" };
            for (int k = 0; k < 3; k++) { const cJSON *x = cJSON_GetObjectItemCaseSensitive(srv, keep[k]); if (x) cJSON_AddItemToObject(one, keep[k], cJSON_Duplicate(x, 1)); }
        } else if (cJSON_IsString(url) && *url->valuestring) {   /* one it reaches: its address, and its headers as Codex names them */
            cJSON_AddStringToObject(one, "url", url->valuestring);
            const cJSON *h = cJSON_GetObjectItemCaseSensitive(srv, "headers");
            if (cJSON_IsObject(h)) cJSON_AddItemToObject(one, "http_headers", cJSON_Duplicate(h, 1));
        } else { cJSON_Delete(one); continue; }
        cJSON_AddItemToObject(all, srv->string, one);
        n++;
    }
    cJSON_Delete(root);
    char *r = n ? cJSON_PrintUnformatted(out) : NULL;
    cJSON_Delete(out);
    return r;
}

static void json_merge(cJSON *dst, const cJSON *src)   /* src's members into dst; an object into an object, member by member */
{
    const cJSON *x;
    cJSON_ArrayForEach(x, src) {
        if (!x->string) continue;
        cJSON *d = cJSON_GetObjectItemCaseSensitive(dst, x->string);
        if (cJSON_IsObject(d) && cJSON_IsObject(x)) json_merge(d, x);
        else { cJSON_DeleteItemFromObjectCaseSensitive(dst, x->string); cJSON_AddItemToObject(dst, x->string, cJSON_Duplicate(x, 1)); }
    }
}

char *codex_extra_join(const char *a, const char *b)
{
    cJSON *o = cJSON_CreateObject();
    const char *const in[2] = { a, b };
    for (int k = 0; k < 2; k++) { cJSON *x = in[k] && *in[k] ? cJSON_Parse(in[k]) : NULL; if (cJSON_IsObject(x)) json_merge(o, x); cJSON_Delete(x); }
    char *r = o->child ? cJSON_PrintUnformatted(o) : NULL;
    cJSON_Delete(o);
    return r;
}

char *codex_config(const char *mcp_json, const char *add_dirs) { return codex_config_ex(mcp_json, add_dirs, NULL); }

char *codex_config_ex(const char *mcp_json, const char *add_dirs, const char *extra)
{
    char *m = codex_mcp_config(mcp_json);
    cJSON *out = m ? cJSON_Parse(m) : cJSON_CreateObject(), *wr = NULL;
    free(m);
    if (!out) out = cJSON_CreateObject();
    for (const char *d = add_dirs; d && *d; ) {
        const char *e = strchr(d, '\n');
        size_t n = e ? (size_t)(e - d) : strlen(d);
        if (n) {
            if (!wr) wr = cJSON_AddArrayToObject(cJSON_AddObjectToObject(out, "sandbox_workspace_write"), "writable_roots");
            char *one = malloc(n + 1); memcpy(one, d, n); one[n] = 0;
            cJSON_AddItemToArray(wr, cJSON_CreateString(one));
            free(one);
        }
        d = e ? e + 1 : d + n;
    }
    cJSON *ex = extra && *extra ? cJSON_Parse(extra) : NULL;   /* the sandbox policy's, a local model's (roadmap 161) */
    if (cJSON_IsObject(ex)) json_merge(out, ex);
    cJSON_Delete(ex);
    char *r = out->child ? cJSON_PrintUnformatted(out) : NULL;
    cJSON_Delete(out);
    return r;
}

int agent_cmd_claude(const AgentCmd *c, char *out, size_t cap)
{
    Out o = { out, cap, 0, 0 };
    out[0] = 0;
    addf(&o, "-p --input-format stream-json --output-format stream-json --verbose --include-partial-messages --include-hook-events --permission-prompt-tool stdio --permission-mode %s", c->mode && *c->mode ? c->mode : "default");   /* (stdio: it asks c3code, roadmap 36; hook events: a hook that failed or blocked, roadmap 47) */
    if (c->session && *c->session) { addf(&o, " --resume %s", c->session); if (c->allow_switch) add(&o, " --allow-account-switch"); }   /* (another account's conversation, gone on with: roadmap 163) */
    else if (c->fork_from && *c->fork_from) {
        addf(&o, " --resume %s --fork-session", c->fork_from);   /* the parent's conversation, a new id */
        if (c->fork_at && *c->fork_at) addf(&o, " --resume-session-at %s", c->fork_at);   /* ...up to there (roadmap 67) */
        if (c->fork_at && *c->fork_at && c->fork_drops && *c->fork_drops) addf(&o, " --resume-drops-turn %s", c->fork_drops);
    }
    if (c->model && *c->model) addf(&o, " --model %s", c->model);
    if (c->effort && *c->effort) addf(&o, " --effort %s", c->effort);
    if (c->fallback && *c->fallback && !(c->model && !strcmp(c->model, c->fallback))) addf(&o, " --fallback-model %s", c->fallback);   /* (roadmap 90) */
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
    if (c->settings && *c->settings) {   /* one --settings (given twice, Claude Code uses only the last): {...}, its quotes as \" so Windows and a shell both pass them */
        add(&o, " --settings \"{");
        for (const char *p = c->settings; *p; p++) { char ch[3] = { '\\', *p, 0 }; add(&o, *p == '"' ? ch : ch + 1); }
        add(&o, "}\"");
    }
    return !o.full;
}

/* A Claude session's settings, as JSON members: the sandbox's and where it compacts (roadmap 86), joined. */
void agent_cmd_join_settings(char *out, size_t cap, const char *a, const char *b)
{
    snprintf(out, cap, "%s%s%s", a ? a : "", a && *a && b && *b ? "," : "", b ? b : "");
}

int agent_cmd_codex(const AgentCmd *c, char *out, size_t cap)
{
    Out o = { out, cap, 0, 0 };
    out[0] = 0;
    /* (the project's MCP servers go in thread/start's config, over stdin, not here: roadmap 78) */
    if (c->sandbox_args && *c->sandbox_args) { add(&o, c->sandbox_args); add(&o, " "); }
    add(&o, "app-server");
    return !o.full;
}
