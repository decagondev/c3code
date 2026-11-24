/* c3code work: the steps of an agent's turn (see turn_steps.h). */
#include "work/turn_steps.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dup0(const char *s) { if (!s) return NULL; size_t n = strlen(s); char *r = malloc(n + 1); memcpy(r, s, n + 1); return r; }
static const char *js(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }

static int is_user_line(const char *l)
{
    cJSON *j = cJSON_Parse(l);
    const char *c3 = j ? js(j, "c3") : NULL;
    int yes = c3 && !strcmp(c3, "user");
    cJSON_Delete(j);
    return yes;
}

int turn_bounds(char **lines, int n, int at, int *from, int *to)
{
    if (n <= 0) return 0;
    if (at < 0 || at >= n) at = n - 1;
    int f = at;
    while (f >= 0 && !is_user_line(lines[f])) f--;
    if (f < 0) return 0;
    int t = f + 1;
    while (t < n && !is_user_line(lines[t])) t++;
    *from = f;
    *to = t;
    return 1;
}

static int kind_of(const char *name)
{
    if (!name) return STEP_OTHER;
    static const struct { const char *n; int k; } map[] = {
        { "Read", STEP_READ }, { "read", STEP_READ }, { "View", STEP_READ },
        { "Edit", STEP_EDIT }, { "MultiEdit", STEP_EDIT }, { "edit", STEP_EDIT }, { "apply_patch", STEP_EDIT },
        { "Write", STEP_WRITE }, { "write", STEP_WRITE }, { "Create", STEP_WRITE },
        { "Bash", STEP_COMMAND }, { "Shell", STEP_COMMAND }, { "shell", STEP_COMMAND }, { "execute", STEP_COMMAND }, { "Run", STEP_COMMAND },
    };
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++) if (!strcmp(name, map[i].n)) return map[i].k;
    return STEP_OTHER;
}

static char *edit_diff(const char *old_s, const char *new_s)   /* old lines as -, new lines as + */
{
    size_t cap = (old_s ? strlen(old_s) : 0) + (new_s ? strlen(new_s) : 0) + 64, len = 0;
    char *d = malloc(cap);
    d[0] = 0;
    for (int pass = 0; pass < 2; pass++) {
        const char *s = pass ? new_s : old_s;
        char mark = pass ? '+' : '-';
        while (s && *s) {
            const char *nl = strchr(s, '\n');
            size_t L = nl ? (size_t)(nl - s) : strlen(s);
            if (len + L + 3 > cap) { cap = (len + L + 3) * 2; d = realloc(d, cap); }
            d[len++] = mark;
            memcpy(d + len, s, L);
            len += L;
            d[len++] = '\n';
            d[len] = 0;
            s = nl ? nl + 1 : s + L;
        }
    }
    return d;
}

static const char *ext_of(const char *path) { const char *dot = path ? strrchr(path, '.') : NULL; return dot && !strpbrk(dot, "/\\") ? dot + 1 : ""; }

static char *result_text(const cJSON *content)   /* a tool_result's content: a string, or text blocks */
{
    if (cJSON_IsString(content)) return dup0(content->valuestring);
    if (!cJSON_IsArray(content)) return NULL;
    size_t cap = 256, len = 0;
    char *r = malloc(cap);
    r[0] = 0;
    const cJSON *b;
    cJSON_ArrayForEach(b, content) {
        const char *t = js(b, "text");
        if (!t) continue;
        size_t L = strlen(t);
        if (len + L + 2 > cap) { cap = (len + L + 2) * 2; r = realloc(r, cap); }
        if (len) r[len++] = '\n';
        memcpy(r + len, t, L + 1);
        len += L;
    }
    return r;
}

static TurnStep *push(TurnStep **v, int *n, int *cap)
{
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 16; *v = realloc(*v, (size_t)*cap * sizeof **v); }
    TurnStep *s = &(*v)[(*n)++];
    memset(s, 0, sizeof *s);
    return s;
}

int turn_steps(char **lines, int from, int to, TurnStep **out)
{
    TurnStep *v = NULL;
    int n = 0, cap = 0;
    char **ids = NULL;   /* Claude's tool_use ids, parallel to v */
    for (int i = from; i < to; i++) {
        cJSON *j = cJSON_Parse(lines[i]);
        if (!j) continue;
        const char *c3 = js(j, "c3"), *type = js(j, "type");
        if (c3 && !strcmp(c3, "tool")) {   /* Codex, ACP: normalised */
            const char *name = js(j, "name");
            TurnStep *s = push(&v, &n, &cap);
            ids = realloc(ids, (size_t)cap * sizeof *ids);
            ids[n - 1] = NULL;
            s->kind = kind_of(name);
            s->name = dup0(name ? name : "tool");
            s->path = dup0(js(j, "detail"));
            s->body = dup0(js(j, "body"));
            s->lang = dup0(js(j, "lang") ? js(j, "lang") : s->kind == STEP_EDIT ? "diff" : "");
            s->event = i;
        } else if (c3 && !strcmp(c3, "tool_result")) {
            for (int k = n - 1; k >= 0; k--) if (!v[k].result && !ids[k]) { v[k].result = dup0(js(j, "text")); break; }
        } else if (type && !strcmp(type, "assistant")) {   /* Claude: tool_use blocks */
            const cJSON *b;
            cJSON_ArrayForEach(b, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "message"), "content")) {
                const char *bt = js(b, "type");
                if (!bt || strcmp(bt, "tool_use")) continue;
                const char *name = js(b, "name");
                const cJSON *in = cJSON_GetObjectItemCaseSensitive(b, "input");
                TurnStep *s = push(&v, &n, &cap);
                ids = realloc(ids, (size_t)cap * sizeof *ids);
                ids[n - 1] = dup0(js(b, "id") ? js(b, "id") : "");
                s->parent = dup0(js(j, "parent_tool_use_id"));   /* inside a subagent */
                s->kind = kind_of(name);
                s->name = dup0(name ? name : "tool");
                s->event = i;
                const char *fp = js(in, "file_path") ? js(in, "file_path") : js(in, "path");
                s->path = dup0(fp);
                if (s->kind == STEP_EDIT && (js(in, "old_string") || js(in, "new_string"))) { s->body = edit_diff(js(in, "old_string"), js(in, "new_string")); s->lang = dup0("diff"); }
                else if (s->kind == STEP_WRITE && js(in, "content")) { s->body = dup0(js(in, "content")); s->lang = dup0(ext_of(fp)); }
                else if (s->kind == STEP_COMMAND && js(in, "command")) { s->body = dup0(js(in, "command")); s->lang = dup0("sh"); }
                else if (s->kind != STEP_READ && in) { s->body = cJSON_Print(in); s->lang = dup0("json"); }
            }
        } else if (type && !strcmp(type, "user")) {   /* Claude: tool_result blocks, matched by id */
            const cJSON *b;
            cJSON_ArrayForEach(b, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "message"), "content")) {
                const char *bt = js(b, "type"), *id = js(b, "tool_use_id");
                if (!bt || strcmp(bt, "tool_result") || !id) continue;
                for (int k = 0; k < n; k++) if (ids[k] && !strcmp(ids[k], id) && !v[k].result) { v[k].result = result_text(cJSON_GetObjectItemCaseSensitive(b, "content")); break; }
            }
        }
        cJSON_Delete(j);
    }
    for (int k = 0; k < n; k++) free(ids ? ids[k] : NULL);
    free(ids);
    *out = v;
    return n;
}

void turn_steps_free(TurnStep *s, int n)
{
    for (int i = 0; i < n; i++) { free(s[i].name); free(s[i].path); free(s[i].body); free(s[i].lang); free(s[i].result); free(s[i].parent); }
    free(s);
}
