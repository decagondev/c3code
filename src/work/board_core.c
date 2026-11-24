/* c3code work: the board's core (see board_core.h). */
#include "work/board_core.h"
#include "work/board_rules.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }
static char *dup(const char *s) { size_t n = strlen(s ? s : "") + 1; char *d = malloc(n); memcpy(d, s ? s : "", n); return d; }

/* ---- the backlog ---- */

cJSON *backlog_add(cJSON **bl, const char *text, const char *folder)
{
    if (!*bl) *bl = cJSON_CreateArray();
    cJSON *it = cJSON_CreateObject();
    cJSON_AddStringToObject(it, "text", text ? text : "");
    cJSON_AddStringToObject(it, "folder", folder ? folder : "");
    cJSON_AddItemToArray(*bl, it);
    return it;
}

int backlog_has_issue(const cJSON *bl, int issue)
{
    const cJSON *b;
    cJSON_ArrayForEach(b, bl) { const cJSON *in = cJSON_GetObjectItemCaseSensitive(b, "issue"); if (cJSON_IsNumber(in) && in->valueint == issue) return 1; }
    return 0;
}

int backlog_has_linear(const cJSON *bl, const char *id)
{
    const cJSON *b;
    cJSON_ArrayForEach(b, bl) if (id && js(b, "linear") && !strcmp(js(b, "linear"), id)) return 1;
    return 0;
}

int backlog_edit(cJSON *bl, int i, const char *text)
{
    cJSON *it = i >= 0 ? cJSON_GetArrayItem(bl, i) : NULL;
    if (!it || !text || !*text) return 0;
    if (cJSON_GetObjectItemCaseSensitive(it, "text")) cJSON_ReplaceItemInObjectCaseSensitive(it, "text", cJSON_CreateString(text));
    else cJSON_AddStringToObject(it, "text", text);
    return 1;
}

int backlog_remove(cJSON *bl, int i)
{
    if (i < 0 || i >= cJSON_GetArraySize(bl)) return 0;
    cJSON_DeleteItemFromArray(bl, i);
    return 1;
}

int backlog_take(cJSON *bl, int i, BacklogCard *out)
{
    memset(out, 0, sizeof *out);
    cJSON *it = i >= 0 ? cJSON_GetArrayItem(bl, i) : NULL;
    if (!it) return 0;
    out->text = dup(js(it, "text"));
    snprintf(out->folder, sizeof out->folder, "%s", js(it, "folder") ? js(it, "folder") : "");
    snprintf(out->linear, sizeof out->linear, "%s", js(it, "linear") ? js(it, "linear") : "");
    const cJSON *iss = cJSON_GetObjectItemCaseSensitive(it, "issue");
    if (cJSON_IsNumber(iss)) out->issue = iss->valueint;
    cJSON_DeleteItemFromArray(bl, i);
    return 1;
}

/* ---- the threads on the board ---- */

static int newer_first(const void *a, const void *b)
{
    long long x = ((const BoardThread *)a)->updated, y = ((const BoardThread *)b)->updated;
    return x < y ? 1 : x > y ? -1 : 0;
}

int board_pick_threads(BoardThread *t, int n, long long now)
{
    qsort(t, (size_t)n, sizeof *t, newer_first);
    long long week = now - 7LL * 86400;
    int k = 0, done = 0;
    for (int i = 0; i < n; i++) {
        if (t[i].col == BC_DONE && (t[i].updated < week || ++done > 30)) continue;   /* the recent ones */
        t[k++] = t[i];
    }
    return k;
}

/* ---- moving a card ---- */

int board_move_rule(int kind, int from, int to, const char **why)
{
    static const char *dummy;
    if (!why) why = &dummy;
    *why = NULL;
    if (from == to) return BM_NOTHING;
    if (to < 0 || to >= BC_COUNT) { *why = "No such column"; return BM_REFUSE; }
    if (kind == BK_BACKLOG) {
        if (to == BC_QUEUED || to == BC_WORKING) return BM_START;
        *why = "Drag a backlog card to Queued or Working to start it";
        return BM_REFUSE;
    }
    if (kind == BK_THREAD) {
        if (to == BC_REVIEW) return BM_REVIEW;
        if (to == BC_DONE) return BM_DONE;
        *why = "Working and Needs you follow the threads themselves; Backlog and Queued are for work not started yet";
        return BM_REFUSE;
    }
    *why = "Queued tasks start on their own as the batch runs";
    return BM_REFUSE;
}

const char *board_col_name(int col)
{
    static const char *k[BC_COUNT] = { "Backlog", "Queued", "Working", "Needs you", "Review", "Done" };
    return col >= 0 && col < BC_COUNT ? k[col] : "";
}

/* ---- the task batch ---- */

void batch_core_clear(BatchCore *b)
{
    for (int i = 0; i < b->n; i++) free(b->tasks[i].text);
    free(b->tasks);
    b->tasks = NULL;
    b->n = 0;
    b->active = b->held = 0;
}

void batch_core_add(BatchCore *b, const char *task)
{
    b->tasks = realloc(b->tasks, (size_t)(b->n + 1) * sizeof *b->tasks);
    memset(&b->tasks[b->n], 0, sizeof b->tasks[0]);
    b->tasks[b->n].text = dup(task);
    b->tasks[b->n++].state = BT_QUEUED;
}

int batch_core_set_lines(BatchCore *b, const char *text)
{
    batch_core_clear(b);
    for (const char *p = text ? text : ""; *p; ) {
        const char *nl = strchr(p, '\n');
        size_t L = nl ? (size_t)(nl - p) : strlen(p);
        while (L && (*p == ' ' || *p == '-' || *p == '*' || *p == '\t')) { p++; L--; }   /* "- task" lists welcome */
        while (L && (p[L - 1] == '\r' || p[L - 1] == ' ' || p[L - 1] == '\t')) L--;
        if (L) {
            char *t = malloc(L + 1);
            memcpy(t, p, L);
            t[L] = 0;
            batch_core_add(b, t);
            free(t);
        }
        if (!nl) break;
        p = nl + 1;
    }
    return b->n;
}

#define BSET(b) SCHED_SET((b)->tasks, (b)->n)

void batch_core_reap(BatchCore *b, int (*status)(void *ctx, const char *uid), void *ctx)
{
    for (int i = 0; i < b->n; i++) {
        BatchTask *bt = &b->tasks[i];
        if (bt->state != BT_RUNNING) continue;
        int s = status(ctx, bt->uid);
        if (s == 1) bt->state = BT_DONE;
        else if (s == 2 || s == 3) sched_fail(BSET(b), i, BT_FAILED, s == 2 ? "its turn failed" : "its thread is gone");
    }
}

int batch_core_running(const BatchCore *b) { return sched_running(BSET(b)); }
int batch_core_next(const BatchCore *b) { return b->active ? sched_next(BSET(b), b->parallel, b->held) : -1; }
void batch_core_started(BatchCore *b, int i, const char *uid) { if (i >= 0 && i < b->n) sched_started(BSET(b), i, uid); }
void batch_core_start_failed(BatchCore *b, int i) { if (i >= 0 && i < b->n) sched_fail(BSET(b), i, BT_FAILED, "it couldn't start"); }
void batch_core_stop(BatchCore *b) { sched_stop(BSET(b)); }
void batch_core_counts(const BatchCore *b, int *queued, int *running, int *done, int *failed)   /* (stopped ones count as none: a stopped batch can finish) */
{
    int q = 0, r = 0, d = 0, f = 0;
    for (int i = 0; i < b->n; i++) switch (b->tasks[i].state) { case BT_QUEUED: q++; break; case BT_RUNNING: r++; break; case BT_DONE: d++; break; case BT_FAILED: f++; break; }
    if (queued) *queued = q;
    if (running) *running = r;
    if (done) *done = d;
    if (failed) *failed = f;
}

int batch_core_finish(BatchCore *b, int *done, int *failed)
{
    int q, r;
    batch_core_counts(b, &q, &r, done, failed);
    if (!b->active || q || r) return 0;
    b->active = 0;
    return 1;
}

cJSON *batch_core_to_json(const BatchCore *b)
{
    if (!b->active) return NULL;
    cJSON *o = cJSON_CreateObject(), *tasks;
    cJSON_AddStringToObject(o, "folder", b->folder);
    cJSON_AddNumberToObject(o, "provider", b->provider);
    if (b->agent[0]) cJSON_AddStringToObject(o, "agent", b->agent);
    cJSON_AddNumberToObject(o, "parallel", b->parallel);
    cJSON_AddBoolToObject(o, "worktrees", b->worktrees);
    tasks = cJSON_AddArrayToObject(o, "tasks");
    for (int i = 0; i < b->n; i++) {
        cJSON *t = cJSON_CreateObject();
        cJSON_AddStringToObject(t, "text", b->tasks[i].text ? b->tasks[i].text : "");
        cJSON_AddNumberToObject(t, "state", b->tasks[i].state);
        cJSON_AddStringToObject(t, "thread", b->tasks[i].uid);
        cJSON_AddItemToArray(tasks, t);
    }
    return o;
}

int batch_core_from_json(BatchCore *b, const cJSON *o)
{
    const cJSON *tasks = cJSON_GetObjectItemCaseSensitive(o, "tasks"), *x;
    if (!cJSON_IsObject(o) || b->active || cJSON_GetArraySize(tasks) <= 0) return -1;
    batch_core_clear(b);
    snprintf(b->folder, sizeof b->folder, "%s", js(o, "folder") ? js(o, "folder") : "");
    snprintf(b->agent, sizeof b->agent, "%s", js(o, "agent") ? js(o, "agent") : "");
    double pv = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "provider"));
    b->provider = pv == pv ? (int)pv : 0;   /* (NaN: not there) */
    b->parallel = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "parallel"));
    if (b->parallel < 1) b->parallel = 1;
    b->worktrees = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "worktrees"));
    int queued = 0;
    cJSON_ArrayForEach(x, tasks) {
        batch_core_add(b, js(x, "text"));
        BatchTask *bt = &b->tasks[b->n - 1];
        const cJSON *st = cJSON_GetObjectItemCaseSensitive(x, "state");
        bt->state = cJSON_IsNumber(st) ? st->valueint : BT_QUEUED;
        if (js(x, "thread")) snprintf(bt->uid, sizeof bt->uid, "%s", js(x, "thread"));
        if (bt->state == BT_RUNNING) bt->state = BT_STOPPED;   /* its agent was stopped with c3code */
        queued += bt->state == BT_QUEUED;
    }
    b->active = b->held = 1;
    return queued;
}
