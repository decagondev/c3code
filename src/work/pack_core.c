/* c3code work: team packs (see pack_core.h). */
#include "work/pack_core.h"
#include "git/git_core.h"
#include "platform/platform.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); }

int pack_manifest_parse(const char *json, PackManifest *m)
{
    memset(m, 0, sizeof *m);
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    if (!cJSON_IsObject(o)) { snprintf(m->error, sizeof m->error, "pack.json isn't valid JSON"); cJSON_Delete(o); return 0; }
    const char *n = js(o, "name"), *v = js(o, "version"), *d = js(o, "description");
    if (!n || !*n) snprintf(m->error, sizeof m->error, "pack.json has no \"name\"");
    else if (!v || !*v || !isdigit((unsigned char)v[0])) snprintf(m->error, sizeof m->error, "pack.json needs a \"version\" (like 1.0.0)");
    else {
        snprintf(m->name, sizeof m->name, "%s", n);
        snprintf(m->version, sizeof m->version, "%s", v);
        snprintf(m->desc, sizeof m->desc, "%s", d ? d : "");
    }
    cJSON_Delete(o);
    return m->error[0] == 0;
}

int pack_version_newer(const char *a, const char *b)
{
    while (*a || *b) {
        long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
        if (x != y) return x > y;
        if (*a == '.') a++;
        if (*b == '.') b++;
        if (!isdigit((unsigned char)*a) && !isdigit((unsigned char)*b)) break;
    }
    return 0;
}

void pack_slug(const char *name, char *out, size_t cap)
{
    size_t k = 0;
    int dash = 0;
    for (const char *p = name; *p && k + 1 < cap; p++) {
        if (isalnum((unsigned char)*p)) { if (dash && k) out[k++] = '-'; out[k++] = (char)tolower((unsigned char)*p); dash = 0; }
        else dash = 1;
    }
    out[k] = 0;
    if (!k) snprintf(out, cap, "pack");
}

char *pack_file(const char *dir, const char *name)
{
    char p[1200];
    snprintf(p, sizeof p, "%s%c%s", dir, pl_sep(), name);
    return pl_read_file(p, NULL);
}

void pack_contents(const char *dir, PackContents *c)
{
    memset(c, 0, sizeof *c);
    char *s = pack_file(dir, "AGENTS.md");
    c->rules = s && *s;
    free(s);
    s = pack_file(dir, "recipes.md");
    for (const char *p = s; p && *p; p++) if ((p == s || p[-1] == '\n') && !strncmp(p, "## ", 3)) c->recipes++;   /* a recipe each "## " */
    free(s);
    char pd[1200], **names;
    snprintf(pd, sizeof pd, "%s%cplugins", dir, pl_sep());
    int n = pl_list_dir(pd, 1, &names);
    for (int i = 0; i < n; i++) {
        char mf[1400];
        snprintf(mf, sizeof mf, "%s%c%s%cplugin.json", pd, pl_sep(), names[i], pl_sep());
        c->plugins += pl_exists(mf);
        free(names[i]);
    }
    if (n > 0) free(names);
    s = pack_file(dir, "routing.json");
    cJSON *o = s ? cJSON_Parse(s) : NULL, *x;
    cJSON_ArrayForEach(x, o) c->routing_agents += cJSON_IsObject(x);
    cJSON_Delete(o);
    free(s);
    s = pack_file(dir, "mcp.json");
    o = s ? cJSON_Parse(s) : NULL;
    c->mcp_servers = cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(o, "mcpServers"));
    cJSON_Delete(o);
    free(s);
}

void pack_summary(const PackManifest *m, const PackContents *c, char *out, size_t cap)
{
    char parts[5][80];
    int n = 0;
    if (c->rules) snprintf(parts[n++], 80, "the team's rules (AGENTS.md)");
    if (c->recipes) snprintf(parts[n++], 80, "%d recipe%s", c->recipes, c->recipes == 1 ? "" : "s");
    if (c->plugins) snprintf(parts[n++], 80, "%d plugin%s", c->plugins, c->plugins == 1 ? "" : "s");
    if (c->routing_agents) snprintf(parts[n++], 80, "model routing for %d agent%s", c->routing_agents, c->routing_agents == 1 ? "" : "s");
    if (c->mcp_servers) snprintf(parts[n++], 80, "%d MCP server%s", c->mcp_servers, c->mcp_servers == 1 ? "" : "s");
    size_t L = (size_t)snprintf(out, cap, "%s %s brings: ", m->name, m->version);
    if (!n && L < cap) snprintf(out + L, cap - L, "nothing c3code uses yet.");
    for (int i = 0; i < n && L < cap; i++) L += (size_t)snprintf(out + L, cap - L, "%s%s", parts[i], i + 1 < n ? (i + 2 == n ? " and " : ", ") : ".");
}

static void markers(const char *pack, char *open, size_t oc, char *close, size_t cc)
{
    snprintf(open, oc, "<!-- c3code team pack: %s", pack);
    snprintf(close, cc, "<!-- end of team pack: %s -->", pack);
}

int pack_section_has(const char *text, const char *pack)
{
    char o[160], c[160];
    markers(pack, o, sizeof o, c, sizeof c);
    return text && strstr(text, o) != NULL;
}

char *pack_section_merge(const char *text, const char *pack, const char *version, const char *body)
{
    char o[160], c[160];
    markers(pack, o, sizeof o, c, sizeof c);
    const char *t = text ? text : "", *a = strstr(t, o), *b = a ? strstr(a, c) : NULL;
    size_t before = a ? (size_t)(a - t) : strlen(t);
    const char *after = b ? b + strlen(c) : a ? a + strlen(a) : "";
    while (a && *after == '\n') after++;
    while (before && (t[before - 1] == '\n')) before--;   /* one blank line between */
    size_t cap = strlen(t) + (body ? strlen(body) : 0) + 400;
    char *out = malloc(cap);
    size_t L = (size_t)snprintf(out, cap, "%.*s", (int)before, t);
    if (body) {
        size_t bl = strlen(body);
        while (bl && body[bl - 1] == '\n') bl--;
        L += (size_t)snprintf(out + L, cap - L, "%s%s (%s). Kept up to date from the pack: change it there. -->\n%.*s\n%s\n",
                              L ? "\n\n" : "", o, version ? version : "", (int)bl, body, c);
    } else if (L) L += (size_t)snprintf(out + L, cap - L, "\n");
    if (*after) snprintf(out + L, cap - L, "%s%s", body || L ? "\n" : "", after);
    return out;
}

char *pack_mcp_merge(const char *project_json, const char *const *pack_jsons, int n)
{
    cJSON *root = project_json ? cJSON_Parse(project_json) : NULL;
    if (!cJSON_IsObject(root)) { cJSON_Delete(root); root = cJSON_CreateObject(); }
    cJSON *srv = cJSON_GetObjectItemCaseSensitive(root, "mcpServers");
    if (!cJSON_IsObject(srv)) { cJSON_DeleteItemFromObject(root, "mcpServers"); srv = cJSON_AddObjectToObject(root, "mcpServers"); }
    int added = 0;
    for (int i = 0; i < n; i++) {
        cJSON *p = pack_jsons[i] ? cJSON_Parse(pack_jsons[i]) : NULL, *x;
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(p, "mcpServers"))
            if (x->string && !cJSON_GetObjectItemCaseSensitive(srv, x->string)) { cJSON_AddItemToObject(srv, x->string, cJSON_Duplicate(x, 1)); added++; }   /* the project's win */
        cJSON_Delete(p);
    }
    char *s = cJSON_GetArraySize(srv) ? cJSON_PrintUnformatted(root) : NULL;
    (void)added;
    cJSON_Delete(root);
    return s;
}

int pack_routing_merge(cJSON *mine, const cJSON *pack)
{
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, pack) {
        if (!x->string || !cJSON_IsObject(x) || cJSON_GetObjectItemCaseSensitive(mine, x->string)) continue;   /* yours win */
        cJSON_AddItemToObject(mine, x->string, cJSON_Duplicate(x, 1));
        n++;
    }
    return n;
}

int pack_fetch(const char *source, const char *dest, char *err, size_t cap)
{
    int code;
    char *o = git_run(NULL, NULL, &code, "clone -q --depth 1 \"%s\" \"%s\"", source, dest);
    if (code != 0) snprintf(err, cap, "git couldn't fetch it: %.150s", o && *o ? o : "no answer");
    free(o);
    return code == 0;
}

int pack_update_check(const char *dir, const char *have, char *newver, size_t cap, char *err, size_t errcap)
{
    int code;
    char *o = git_run(dir, NULL, &code, "fetch -q --depth 1 origin");
    if (code != 0) { snprintf(err, errcap, "couldn't reach it: %.150s", o && *o ? o : "no answer"); free(o); return -1; }
    free(o);
    char *pj = git_run(dir, NULL, &code, "show FETCH_HEAD:pack.json");
    PackManifest m;
    int ok = code == 0 && pack_manifest_parse(pj, &m);
    free(pj);
    if (!ok) { snprintf(err, errcap, "its newest pack.json isn't valid"); return -1; }
    snprintf(newver, cap, "%s", m.version);
    return pack_version_newer(m.version, have ? have : "0");
}

int pack_update(const char *dir)
{
    int code;
    free(git_run(dir, NULL, &code, "reset -q --hard FETCH_HEAD"));
    return code == 0;
}

int pack_rules_apply(const char *top, const char *pack, const char *version, const char *body)
{
    char ap[1200], cp[1200];
    snprintf(ap, sizeof ap, "%s%cAGENTS.md", top, pl_sep());
    snprintf(cp, sizeof cp, "%s%cCLAUDE.md", top, pl_sep());
    char *cur = pl_read_file(ap, NULL), *out = pack_section_merge(cur, pack, version, body);
    int ok = pl_write_file(ap, out, strlen(out));
    free(cur);
    free(out);
    char *cl = pl_read_file(cp, NULL);
    if (ok && body && (!cl || !strstr(cl, "@AGENTS.md"))) {   /* anything already in CLAUDE.md stays, after the import */
        size_t cap = (cl ? strlen(cl) : 0) + 64;
        char *o = malloc(cap);
        snprintf(o, cap, "@AGENTS.md\n%s%s", cl && *cl ? "\n" : "", cl ? cl : "");
        pl_write_file(cp, o, strlen(o));
        free(o);
    }
    free(cl);
    return ok;
}

int pack_remove_dir(const char *dir)
{
    char **names;
    int n = pl_list_dir(dir, 0, &names);
    for (int i = 0; i < n; i++) {
        char p[1400], **sub;
        snprintf(p, sizeof p, "%s%c%s", dir, pl_sep(), names[i]);
        int m = pl_list_dir(p, 0, &sub);   /* a folder: what's in it, then it */
        if (m >= 0) { for (int k = 0; k < m; k++) free(sub[k]); free(sub); pack_remove_dir(p); }
        else pl_delete_file(p);
        free(names[i]);
    }
    if (n > 0) free(names);
    return pl_remove_dir(dir);
}
