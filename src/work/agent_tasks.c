/* c3code work: an agent's background work that outlives the turn (roadmap 44). See agent_tasks.h. */
#include "work/agent_tasks.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

static const char *s_(const cJSON *o, const char *k) { const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(x) ? x->valuestring : NULL; }
static double n_(const cJSON *o, const char *k) { const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsNumber(x) ? x->valuedouble : 0; }
static void cpy(char *d, size_t cap, const char *s)   /* on one line */
{
    size_t o = 0;
    for (; s && *s && o + 1 < cap; s++) d[o++] = (*s == '\n' || *s == '\r' || *s == '\t') ? ' ' : *s;
    while (o && d[o - 1] == ' ') o--;
    d[o] = 0;
}

static int find_(AtList *l, const char *id) { for (int i = 0; id && i < l->n; i++) if (!strcmp(l->t[i].id, id)) return i; return -1; }

static AtTask *add_(AtList *l, const char *id)
{
    int k = find_(l, id);
    if (k >= 0) return &l->t[k];
    if (l->n == AT_MAX) {   /* full: the oldest ended one makes room */
        int g = -1;
        for (int i = 0; i < l->n && g < 0; i++) if (l->t[i].state != AT_RUNNING) g = i;
        if (g < 0) return NULL;
        memmove(&l->t[g], &l->t[g + 1], sizeof l->t[0] * (size_t)(l->n - g - 1));
        l->n--;
    }
    AtTask *t = &l->t[l->n++];
    memset(t, 0, sizeof *t);
    cpy(t->id, sizeof t->id, id);
    return t;
}

int at_apply(AtList *l, const cJSON *msg, int *which)
{
    const char *ty = s_(msg, "type"), *st = s_(msg, "subtype");
    if (!ty || strcmp(ty, "system") || !st || cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(msg, "ambient"))) return AT_NONE;
    const char *id = s_(msg, "task_id");
    if (!strcmp(st, "task_started") && id) {
        AtTask *t = add_(l, id);
        if (!t) return AT_NONE;
        cpy(t->desc, sizeof t->desc, s_(msg, "description") ? s_(msg, "description") : "a task");
        cpy(t->kind, sizeof t->kind, s_(msg, "subagent_type") ? s_(msg, "subagent_type") : s_(msg, "task_type") ? s_(msg, "task_type") : "");
        cpy(t->tool_use_id, sizeof t->tool_use_id, s_(msg, "tool_use_id"));
        t->background = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(msg, "is_backgrounded"));
        t->state = AT_RUNNING;
        return AT_CHANGED;
    }
    if (!strcmp(st, "task_progress") && id) {
        int k = find_(l, id);
        if (k < 0) return AT_NONE;
        AtTask *t = &l->t[k];
        const cJSON *u = cJSON_GetObjectItemCaseSensitive(msg, "usage");
        t->tool_uses = (int)n_(u, "tool_uses");
        t->tokens = (long long)n_(u, "total_tokens");
        t->ms = (long long)n_(u, "duration_ms");
        if (s_(msg, "last_tool_name")) cpy(t->last_tool, sizeof t->last_tool, s_(msg, "last_tool_name"));
        return AT_CHANGED;
    }
    if (!strcmp(st, "task_updated") && id) {   /* (backgrounded later, by you or by it) */
        int k = find_(l, id);
        const cJSON *p = cJSON_GetObjectItemCaseSensitive(msg, "patch");
        if (k < 0 || !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p, "is_backgrounded"))) return AT_NONE;
        l->t[k].background = 1;
        return AT_CHANGED;
    }
    if (!strcmp(st, "task_notification") && id) {
        AtTask *t = add_(l, id);   /* (it may have started before c3code was listening) */
        if (!t) return AT_NONE;
        const char *status = s_(msg, "status");
        if (!t->desc[0]) cpy(t->desc, sizeof t->desc, s_(msg, "description") ? s_(msg, "description") : "a task");
        t->state = status && !strcmp(status, "failed") ? AT_FAILED : status && !strcmp(status, "stopped") ? AT_STOPPED : AT_DONE;
        cpy(t->summary, sizeof t->summary, s_(msg, "summary"));
        cpy(t->output, sizeof t->output, s_(msg, "output_file"));
        const cJSON *u = cJSON_GetObjectItemCaseSensitive(msg, "usage");
        if (u) { t->tool_uses = (int)n_(u, "tool_uses"); t->tokens = (long long)n_(u, "total_tokens"); t->ms = (long long)n_(u, "duration_ms"); }
        if (which) *which = (int)(t - l->t);
        return AT_ENDED;
    }
    if (!strcmp(st, "background_tasks_changed")) {   /* the ones still running: any running one not among them went */
        const cJSON *a = cJSON_GetObjectItemCaseSensitive(msg, "tasks"), *x;
        int changed = 0;
        cJSON_ArrayForEach(x, a) {
            if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "ambient")) || !s_(x, "task_id")) continue;
            int k = find_(l, s_(x, "task_id"));
            AtTask *t = k >= 0 ? &l->t[k] : add_(l, s_(x, "task_id"));
            if (!t) continue;
            if (k < 0) {
                cpy(t->desc, sizeof t->desc, s_(x, "description") ? s_(x, "description") : "a task");
                cpy(t->kind, sizeof t->kind, s_(x, "subagent_type") ? s_(x, "subagent_type") : s_(x, "task_type"));
                t->state = AT_RUNNING;
                changed = 1;
            }
            if (!t->background) { t->background = 1; changed = 1; }
        }
        return changed ? AT_CHANGED : AT_NONE;
    }
    return AT_NONE;
}

int at_running(const AtList *l) { int n = 0; for (int i = 0; i < l->n; i++) n += l->t[i].state == AT_RUNNING; return n; }

void at_forget_ended(AtList *l)
{
    int o = 0;
    for (int i = 0; i < l->n; i++) if (l->t[i].state == AT_RUNNING) l->t[o++] = l->t[i];
    l->n = o;
}

void at_end_words(const AtTask *t, char *out, size_t cap)
{
    const char *how = t->state == AT_FAILED ? "failed" : t->state == AT_STOPPED ? "was stopped" : "finished";
    int sub = !strcmp(t->kind, "Codex subagent");   /* one of Codex's subagents (roadmap 93) */
    int cmd = !strcmp(t->kind, "Codex command");    /* a command of Codex's that outlived its turn (roadmap 98) */
    size_t L = (size_t)snprintf(out, cap, "%s %s: %s.", sub ? "A subagent" : cmd ? "A background command" : t->background ? "A background task" : "A task", how, t->desc[0] ? t->desc : "a task");
    if (L < cap && t->summary[0]) {
        L += (size_t)snprintf(out + L, cap - L, " %s", t->summary);
        if (L < cap && L && !strchr(".!?", out[L - 1])) L += (size_t)snprintf(out + L, cap - L, ".");
    }
    if (L < cap && t->output[0]) snprintf(out + L, cap - L, " Its output: %s", t->output);
}

int at_stopping(AtList *l, const char *id)
{
    for (int i = 0; id && i < l->n; i++)
        if (!strcmp(l->t[i].id, id) && l->t[i].state == AT_RUNNING) { l->t[i].stopping = 1; return i; }
    return -1;
}
