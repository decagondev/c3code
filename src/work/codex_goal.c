/* c3code work: Codex's own goal (roadmap 77). See codex_goal.h. */
#include "work/codex_goal.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

static long long num(const cJSON *o, const char *k) { const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsNumber(x) ? (long long)x->valuedouble : 0; }

int cg_parse(const char *goal_json, CgGoal *g)
{
    memset(g, 0, sizeof *g);
    cJSON *j = goal_json ? cJSON_Parse(goal_json) : NULL;
    const char *ob = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "objective")), *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "status"));
    if (!ob || !st) { cJSON_Delete(j); return 0; }
    g->set = 1;
    size_t k = 0;
    for (const char *p = ob; *p && k + 1 < sizeof g->objective; p++) g->objective[k++] = *p == '\n' || *p == '\r' || *p == '\t' ? ' ' : *p;   /* (one line) */
    g->objective[k] = 0;
    snprintf(g->status, sizeof g->status, "%s", st);
    g->budget = num(j, "tokenBudget");
    g->used = num(j, "tokensUsed");
    g->secs = num(j, "timeUsedSeconds");
    cJSON_Delete(j);
    return 1;
}

static void thousands(long long n, char *out, size_t cap)
{
    char d[32];
    int L = snprintf(d, sizeof d, "%lld", n < 0 ? 0 : n);
    size_t o = 0;
    for (int i = 0; i < L && o + 2 < cap; i++) { if (i && (L - i) % 3 == 0) out[o++] = ','; out[o++] = d[i]; }
    out[o] = 0;
}

static void spent(const CgGoal *g, char *out, size_t cap)   /* "12,400 tokens of 200,000, 3 min" */
{
    char u[32], b[32];
    thousands(g->used, u, sizeof u);
    size_t L = (size_t)snprintf(out, cap, "%s token%s", u, g->used == 1 ? "" : "s");
    if (g->budget > 0 && L < cap) { thousands(g->budget, b, sizeof b); L += (size_t)snprintf(out + L, cap - L, " of %s", b); }
    if (L < cap) {
        if (g->secs < 60) snprintf(out + L, cap - L, ", %lld s", g->secs);
        else snprintf(out + L, cap - L, ", %lld min", g->secs / 60);
    }
}

void cg_running(const CgGoal *g, char *out, size_t cap)
{
    if (!cap) return;
    out[0] = 0;
    if (!g->set || strcmp(g->status, "active")) return;
    char sp[120];
    spent(g, sp, sizeof sp);
    snprintf(out, cap, "Codex's goal: %s so far", sp);
}

void cg_changed(const CgGoal *g, char *out, size_t cap)
{
    if (!cap) return;
    const char *st = g->status, *w =
        !strcmp(st, "active") ? "Codex is working toward its goal" :
        !strcmp(st, "paused") ? "Codex's goal is paused: it goes on when you resume it" :
        !strcmp(st, "blocked") ? "Codex's goal is blocked: it needs something from you to go on (its last reply says what)" :
        !strcmp(st, "usageLimited") ? "Codex's goal stopped at the account's usage limit: it can go on once the limit resets" :
        !strcmp(st, "budgetLimited") ? "Codex's goal used its token budget, so it stopped" :
        !strcmp(st, "complete") ? "Codex says its goal is complete" : NULL;
    char sp[120];
    spent(g, sp, sizeof sp);
    if (w) snprintf(out, cap, "%s: %.400s (%s).", w, g->objective, sp);
    else snprintf(out, cap, "Codex's goal is %.20s: %.400s (%s).", st, g->objective, sp);
}
