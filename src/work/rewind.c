/* c3code work: rewinding a thread (see rewind.h). */
#include "work/rewind.h"
#include "work/turn_steps.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }

static int take_ids(RewindPoint *p, const cJSON *j, int claude)   /* a turn_ids entry (roadmap 67): Claude Code's (its prompt) or Codex's (its turn) */
{
    const char *c3 = js(j, "c3");
    if (!c3 || strcmp(c3, "turn_ids") || !js(j, "session")) return 0;
    if (claude ? !js(j, "prompt") : !js(j, "turn")) return 0;
    snprintf(p->session, sizeof p->session, "%s", js(j, "session"));
    snprintf(p->before, sizeof p->before, "%s", js(j, "before") ? js(j, "before") : "");
    snprintf(p->prompt, sizeof p->prompt, "%s", js(j, "prompt") ? js(j, "prompt") : "");
    snprintf(p->turn, sizeof p->turn, "%s", js(j, "turn") ? js(j, "turn") : "");
    return 1;
}

static int next_to(char **lines, int n, int i, int step, RewindPoint *p)   /* Claude Code's ids, right next to the request (a checkpoint between) */
{
    for (; i >= 0 && i < n; i += step) {
        cJSON *j = cJSON_Parse(lines[i]);
        const char *c3 = j ? js(j, "c3") : NULL;
        int took = j && take_ids(p, j, 1), go_on = !took && c3 && !strcmp(c3, "checkpoint");
        cJSON_Delete(j);
        if (took) return 1;
        if (!go_on) return 0;
    }
    return 0;
}

int rewind_point(char **lines, int n, int at, RewindPoint *p)
{
    memset(p, 0, sizeof *p);
    int from, to;
    if (!turn_bounds(lines, n, at, &from, &to)) return 0;
    p->from = from;
    for (int i = from; i < to; i++) {
        cJSON *j = cJSON_Parse(lines[i]);
        const char *c3 = j ? js(j, "c3") : NULL;
        if (c3 && !strcmp(c3, "user") && !p->request && js(j, "text")) { size_t L = strlen(js(j, "text")); p->request = malloc(L + 1); memcpy(p->request, js(j, "text"), L + 1); }
        if (c3 && !strcmp(c3, "checkpoint") && !p->commit[0] && js(j, "commit")) snprintf(p->commit, sizeof p->commit, "%s", js(j, "commit"));
        if (j && !p->session[0]) take_ids(p, j, 0);   /* Codex's: in the turn they're for */
        cJSON_Delete(j);
    }
    if (!p->session[0] && !next_to(lines, n, from - 1, -1, p)) next_to(lines, n, from + 1, 1, p);   /* Claude Code's: just before the request (sent, then logged), or just after */
    return 1;
}

typedef struct { char *b; size_t len, cap; } Buf;
static void add(Buf *o, const char *who, const char *text)
{
    size_t need = strlen(who) + strlen(text) + 8;
    if (o->len + need + 1 > o->cap) { o->cap = (o->len + need + 1) * 2; o->b = realloc(o->b, o->cap); }
    o->len += (size_t)snprintf(o->b + o->len, o->cap - o->len, "%s%s: %s", o->len ? "\n\n" : "", who, text);
}

char *rewind_context(char **lines, int upto, size_t cap)
{
    Buf o = { 0 };
    for (int i = 0; i < upto; i++) {
        cJSON *j = cJSON_Parse(lines[i]);
        if (!j) continue;
        const char *c3 = js(j, "c3"), *type = js(j, "type");
        if (c3 && !strcmp(c3, "user") && js(j, "text")) add(&o, "You", js(j, "text"));
        else if (c3 && !strcmp(c3, "text") && js(j, "text")) add(&o, "Agent", js(j, "text"));
        else if (type && !strcmp(type, "assistant") && !js(j, "parent_tool_use_id")) {   /* Claude: its text blocks (not a subagent's) */
            const cJSON *b;
            cJSON_ArrayForEach(b, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "message"), "content")) {
                const char *bt = js(b, "type");
                if (bt && !strcmp(bt, "text") && js(b, "text")) add(&o, "Agent", js(b, "text"));
            }
        }
        cJSON_Delete(j);
    }
    if (!o.len) { free(o.b); return NULL; }
    if (cap && o.len > cap) {   /* too long: the latest part, from a message boundary */
        const char *start = o.b + o.len - cap, *cut = strstr(start, "\n\nYou: ");
        if (!cut) cut = strstr(start, "\n\nAgent: ");
        start = cut ? cut + 2 : start;
        size_t L = strlen(start);
        char *r = malloc(L + 64);
        snprintf(r, L + 64, "(earlier messages left out)\n\n%s", start);
        free(o.b);
        return r;
    }
    return o.b;
}

void rewind_free(RewindPoint *p) { free(p->request); p->request = NULL; }
