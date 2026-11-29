/* c3code work: the agents' own commands and skills (roadmap 48). See agent_commands.h. */
#include "work/agent_commands.h"
#include "cJSON.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const char *s_(const cJSON *o, const char *k) { const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(x) ? x->valuestring : NULL; }
static void cpy(char *d, size_t cap, const char *s)
{
    size_t o = 0;
    for (; s && *s && o + 1 < cap; s++) d[o++] = (*s == '\n' || *s == '\r' || *s == '\t') ? ' ' : *s;
    while (o && d[o - 1] == ' ') o--;
    d[o] = 0;
}
static int in_(const cJSON *arr, const char *name)
{
    const cJSON *x;
    cJSON_ArrayForEach(x, arr) if (cJSON_IsString(x) && !strcmp(x->valuestring, name)) return 1;
    return 0;
}
static int same_(const AcList *a, const AcList *b) { return a->n == b->n && a->skills == b->skills && !memcmp(a->c, b->c, sizeof a->c[0] * (size_t)a->n); }

int ac_from_claude(AcList *l, const cJSON *msg)
{
    static AcList nw;   /* (large: not on the stack) */
    memset(&nw, 0, sizeof nw);
    const char *ty = s_(msg, "type"), *st = s_(msg, "subtype");
    const cJSON *cmds = NULL, *names = NULL, *term = NULL, *x;
    if (ty && !strcmp(ty, "system") && st && !strcmp(st, "init")) { names = cJSON_GetObjectItemCaseSensitive(msg, "slash_commands"); term = cJSON_GetObjectItemCaseSensitive(msg, "terminal_slash_commands"); }
    else if (ty && !strcmp(ty, "system") && st && !strcmp(st, "commands_changed")) cmds = cJSON_GetObjectItemCaseSensitive(msg, "commands");
    else if (ty && !strcmp(ty, "control_response")) {
        const cJSON *r = cJSON_GetObjectItemCaseSensitive(msg, "response");
        cmds = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(r, "response"), "commands");
    }
    if (cJSON_IsArray(names)) {
        if (l->n && l->c[0].desc[0]) return 0;   /* (the fuller list came first: keep it) */
        cJSON_ArrayForEach(x, names) {
            if (!cJSON_IsString(x) || in_(term, x->valuestring) || nw.n == AC_MAX) continue;
            cpy(nw.c[nw.n++].name, sizeof nw.c[0].name, x->valuestring[0] == '/' ? x->valuestring + 1 : x->valuestring);
        }
    } else if (cJSON_IsArray(cmds)) {
        cJSON_ArrayForEach(x, cmds) {
            const char *nm = s_(x, "name");
            if (!nm || nw.n == AC_MAX) continue;
            AcCmd *c = &nw.c[nw.n++];
            cpy(c->name, sizeof c->name, nm[0] == '/' ? nm + 1 : nm);
            cpy(c->desc, sizeof c->desc, s_(x, "description"));
            cpy(c->hint, sizeof c->hint, s_(x, "argumentHint"));
        }
    } else return 0;
    if (same_(l, &nw)) return 0;
    *l = nw;
    return 1;
}

int ac_from_codex(AcList *l, const cJSON *result)
{
    static AcList nw;
    memset(&nw, 0, sizeof nw);
    nw.skills = 1;
    const cJSON *e, *x;
    cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(result, "data"))
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(e, "skills")) {
            const char *nm = s_(x, "name");
            const cJSON *on = cJSON_GetObjectItemCaseSensitive(x, "enabled");
            if (!nm || nw.n == AC_MAX || ac_find(&nw, nm) >= 0) continue;
            AcCmd *c = &nw.c[nw.n++];
            c->off = cJSON_IsFalse(on);   /* (kept, marked: roadmap 70) */
            cpy(c->name, sizeof c->name, nm);
            cpy(c->desc, sizeof c->desc, s_(x, "shortDescription") ? s_(x, "shortDescription") : s_(x, "description"));
            cpy(c->path, sizeof c->path, s_(x, "path"));
        }
    if (same_(l, &nw)) return 0;
    *l = nw;
    return 1;
}

int ac_find(const AcList *l, const char *name)
{
    for (int i = 0; i < l->n; i++) if (!strcmp(l->c[i].name, name)) return i;
    return -1;
}

int ac_match(const AcList *l, const char *q, int *idx, int max)
{
    char lq[64];
    size_t k = 0;
    for (; q && q[k] && k + 1 < sizeof lq; k++) lq[k] = (char)tolower((unsigned char)q[k]);
    lq[k] = 0;
    int n = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < l->n && n < max; i++) {
            if (l->c[i].off) continue;   /* (a skill turned off isn't offered: roadmap 70) */
            char nm[64];
            size_t j = 0;
            for (; l->c[i].name[j] && j + 1 < sizeof nm; j++) nm[j] = (char)tolower((unsigned char)l->c[i].name[j]);
            nm[j] = 0;
            int pre = !strncmp(nm, lq, strlen(lq)), sub = strstr(nm, lq) != NULL;
            if ((pass == 0 && pre) || (pass == 1 && sub && !pre)) idx[n++] = i;
        }
    return n;
}
