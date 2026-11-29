/* c3code work: Codex takes on Claude Code's setup (roadmap 69). See ext_import.h. */
#include "work/ext_import.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); }
static const cJSON *jo(const cJSON *o, const char *k) { return cJSON_GetObjectItemCaseSensitive(o, k); }

const char *ei_kind_words(const char *k)
{
    static const char *const w[][2] = {
        { "AGENTS_MD", "CLAUDE.md, as AGENTS.md" }, { "CONFIG", "Settings" }, { "SKILLS", "Skills" }, { "PLUGINS", "Plugins" },
        { "MCP_SERVER_CONFIG", "MCP servers" }, { "SUBAGENTS", "Subagents" }, { "HOOKS", "Hooks" }, { "COMMANDS", "Commands" },
        { "MEMORY", "Memory" }, { "SESSIONS", "Past conversations" } };
    for (size_t i = 0; k && i < sizeof w / sizeof w[0]; i++) if (!strcmp(k, w[i][0])) return w[i][1];
    return k && *k ? k : "Something else";
}

char *ei_detect_params(const char *folder)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddBoolToObject(p, "includeHome", 1);
    cJSON *c = cJSON_AddArrayToObject(p, "cwds");
    if (folder && *folder) cJSON_AddItemToArray(c, cJSON_CreateString(folder));
    char *s = cJSON_PrintUnformatted(p);
    cJSON_Delete(p);
    return s;
}

static void names(char *b, size_t cap, const cJSON *arr, const char *key)   /* ": a, b, c" (at most a few, then "and N more") */
{
    int n = cJSON_GetArraySize(arr), k = 0;
    if (n <= 0) return;
    size_t L = strlen(b);
    const cJSON *x;
    cJSON_ArrayForEach(x, arr) {
        const char *nm = cJSON_IsString(x) ? x->valuestring : key ? js(x, key) : NULL;
        if (!nm) continue;
        if (k == 4) { L += (size_t)snprintf(b + L, cap > L ? cap - L : 0, " and %d more", n - 4); break; }
        L += (size_t)snprintf(b + L, cap > L ? cap - L : 0, "%s%s", k ? ", " : " (", nm);
        k++;
        if (L >= cap) break;
    }
    if (k && L < cap) snprintf(b + L, cap - L, ")");
}

int ei_parse(const char *result_json, EiItem *out, int max)
{
    cJSON *j = result_json ? cJSON_Parse(result_json) : NULL;
    const cJSON *x;
    int n = 0;
    cJSON_ArrayForEach(x, jo(j, "items")) {
        if (n >= max) break;
        EiItem *e = &out[n++];
        memset(e, 0, sizeof *e);
        snprintf(e->kind, sizeof e->kind, "%s", js(x, "itemType") ? js(x, "itemType") : "");
        const char *d = js(x, "description"), *cwd = js(x, "cwd");
        snprintf(e->label, sizeof e->label, "%s", ei_kind_words(e->kind));
        const cJSON *det = jo(x, "details");
        if (!strcmp(e->kind, "SKILLS")) names(e->label, sizeof e->label, jo(det, "skills"), "name");
        else if (!strcmp(e->kind, "MCP_SERVER_CONFIG")) names(e->label, sizeof e->label, jo(det, "mcpServers"), "name");
        else if (!strcmp(e->kind, "HOOKS")) names(e->label, sizeof e->label, jo(det, "hooks"), "name");
        else if (!strcmp(e->kind, "COMMANDS")) names(e->label, sizeof e->label, jo(det, "commands"), "name");
        else if (!strcmp(e->kind, "SUBAGENTS")) names(e->label, sizeof e->label, jo(det, "subagents"), "name");
        else if (!strcmp(e->kind, "SESSIONS") && cJSON_GetArraySize(jo(det, "sessions")) > 0) {
            size_t L = strlen(e->label);
            snprintf(e->label + L, sizeof e->label - L, " (%d)", cJSON_GetArraySize(jo(det, "sessions")));
        }
        size_t L = strlen(e->label);
        if (d && *d) L += (size_t)snprintf(e->label + L, sizeof e->label - L, ": %s", d);
        if (L < sizeof e->label) snprintf(e->label + L, sizeof e->label - L, " \xC2\xB7 %s", cwd && *cwd ? cwd : "your home");
        e->chosen = strcmp(e->kind, "SESSIONS") != 0;   /* (past conversations may be many: only if you choose them) */
    }
    cJSON_Delete(j);
    return n;
}

char *ei_import_params(const char *result_json, const EiItem *items, int n)
{
    cJSON *j = result_json ? cJSON_Parse(result_json) : NULL, *p = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(p, "migrationItems");
    const cJSON *x;
    int i = 0, any = 0;
    cJSON_ArrayForEach(x, jo(j, "items")) {
        if (i < n && items[i].chosen) { cJSON_AddItemToArray(a, cJSON_Duplicate(x, 1)); any = 1; }
        i++;
    }
    cJSON_AddStringToObject(p, "source", "c3code");
    char *s = any ? cJSON_PrintUnformatted(p) : NULL;
    cJSON_Delete(p);
    cJSON_Delete(j);
    return s;
}

void ei_result_words(const char *params_json, int done, char *out, size_t cap)
{
    if (!cap) return;
    cJSON *j = params_json ? cJSON_Parse(params_json) : NULL;
    const cJSON *r;
    char ok[1200] = "", bad[1800] = "";
    size_t lo = 0, lb = 0;
    cJSON_ArrayForEach(r, jo(j, "itemTypeResults")) {
        const char *k = ei_kind_words(js(r, "itemType"));
        int ns = cJSON_GetArraySize(jo(r, "successes")), nf = cJSON_GetArraySize(jo(r, "failures"));
        if (ns > 0 && lo < sizeof ok) lo += (size_t)snprintf(ok + lo, sizeof ok - lo, "%s%s (%d)", lo ? ", " : "", k, ns);
        const cJSON *f;
        cJSON_ArrayForEach(f, jo(r, "failures")) {
            if (lb >= sizeof bad) break;
            lb += (size_t)snprintf(bad + lb, sizeof bad - lb, "%s%s: %.200s", lb ? "; " : "", k, js(f, "message") ? js(f, "message") : "it failed");
        }
        (void)nf;
    }
    if (!lo && !lb) snprintf(out, cap, done ? "Codex finished, and brought nothing over." : "Codex is bringing it over\xE2\x80\xA6");
    else snprintf(out, cap, "%s%s%s%s%s", done ? "Codex brought Claude Code's setup over: " : "Bringing it over so far: ", lo ? ok : "nothing yet",
                  lb ? ". It couldn't bring over: " : "", lb ? bad : "", ".");
    cJSON_Delete(j);
}
