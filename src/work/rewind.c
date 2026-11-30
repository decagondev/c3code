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

int rewind_files_words(const char *result_json, int dry_run, char *out, size_t cap)
{
    if (!cap) return 0;
    cJSON *j = result_json ? cJSON_Parse(result_json) : NULL;
    const cJSON *fc = cJSON_GetObjectItemCaseSensitive(j, "filesChanged"), *f;
    const cJSON *ins = cJSON_GetObjectItemCaseSensitive(j, "insertions"), *del = cJSON_GetObjectItemCaseSensitive(j, "deletions"), *sk = cJSON_GetObjectItemCaseSensitive(j, "skippedLinks");
    int can = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "canRewind")), n = cJSON_GetArraySize(fc);
    if (!j) { snprintf(out, cap, "Claude Code's answer wasn't one c3code knows, so the files stay as they are."); return 0; }
    if (!can) {
        const char *er = js(j, "error");
        snprintf(out, cap, "Claude Code can't put the files back (%.300s), so they stay as they are.", er && *er ? er : "it didn't say why");
        cJSON_Delete(j);
        return 0;
    }
    if (!n) { snprintf(out, cap, dry_run ? "Claude Code changed no files since then: none go back." : "Claude Code had no files to put back."); cJSON_Delete(j); return 1; }
    size_t L = (size_t)(n == 1 ? snprintf(out, cap, dry_run ? "This file goes back as it was then" : "Claude Code put back 1 file as it was then")
                               : snprintf(out, cap, dry_run ? "These %d files go back as they were then" : "Claude Code put back %d files as they were then", n));
    if (L < cap && (cJSON_IsNumber(ins) || cJSON_IsNumber(del))) L += (size_t)snprintf(out + L, cap - L, " (%d added, %d removed lines undone)", cJSON_IsNumber(ins) ? ins->valueint : 0, cJSON_IsNumber(del) ? del->valueint : 0);
    int k = 0;
    cJSON_ArrayForEach(f, fc) {
        if (!cJSON_IsString(f) || L >= cap) continue;
        if (k == 8) { L += (size_t)snprintf(out + L, cap - L, ", and %d more", n - 8); break; }
        L += (size_t)snprintf(out + L, cap - L, "%s%s", k ? ", " : ": ", f->valuestring);
        k++;
    }
    if (L < cap) L += (size_t)snprintf(out + L, cap - L, ".");
    if (L < cap && cJSON_IsNumber(sk) && sk->valueint > 0) snprintf(out + L, cap - L, " %d link%s left as %s.", sk->valueint, sk->valueint == 1 ? "" : "s", sk->valueint == 1 ? "it is" : "they are");
    cJSON_Delete(j);
    return 1;
}
