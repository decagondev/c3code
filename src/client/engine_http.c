/* c3: the TUI's engine over HTTP (see engine_http.h). A background thread keeps the event stream open (reconnecting
 * with a growing pause) and records what changed; the UI collects it with poll(). */
#define _POSIX_C_SOURCE 200809L
#include "client/engine_http.h"
#include "core/http.h"
#include "platform/platform.h"
#include "tui/app.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

typedef struct {
    char host[256], token[128];
    int port, running;
    EngThread *list; int n, cap, list_valid;
    PlSem *lock; int flags, thread;   /* what changed, since the last poll */
} Http;

static void flag(Http *h, int f, int id)
{
    pl_sem_wait(h->lock);
    h->flags |= f;
    if (id) h->thread = h->thread && h->thread != id ? -1 : id;   /* -1: more than one */
    pl_sem_post(h->lock);
    tui_redraw();   /* the UI looks on its next pass */
}

static cJSON *get(Http *h, const char *method, const char *path, cJSON *body, int *st, char *err, unsigned errcap)
{
    char *b = body ? cJSON_PrintUnformatted(body) : NULL, e2[200];
    int s = 0;
    unsigned long long t0 = pl_now_ms();
    char *o = http_request(h->host, h->port, method, path, h->token, b, &s, err ? err : e2, err ? errcap : sizeof e2);
    const char *trace = getenv("C3_HTTP_TRACE");   /* each request and how long it took, for finding a stall */
    if (trace && *trace) { FILE *f = fopen(trace, "a"); if (f) { fprintf(f, "%llu %s %s -> %d in %llu ms\n", t0, method, path, s, pl_now_ms() - t0); fclose(f); } }
    free(b);
    if (st) *st = s;
    cJSON *j = o ? cJSON_Parse(o) : NULL;
    if (s >= 400 && err) {
        const char *m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "error"));
        snprintf(err, errcap, "%s", m ? m : s == 401 ? "the server refused the token" : "the server said no");
    }
    free(o);
    if (s >= 400) { cJSON_Delete(j); return NULL; }
    return j;
}

static int on_event(void *ctx, const char *data)
{
    Http *h = ctx;
    cJSON *e = cJSON_Parse(data);
    const char *type = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(e, "type"));
    const cJSON *idv = cJSON_GetObjectItemCaseSensitive(e, "id");
    int id = cJSON_IsNumber(idv) ? idv->valueint : 0;
    if (type) {
        if (!strcmp(type, "entry")) flag(h, ENG_CHANGED_THREAD, id);
        else if (!strcmp(type, "thread") || !strcmp(type, "approval")) flag(h, ENG_CHANGED_LIST | ENG_CHANGED_THREAD, id);
        else if (!strcmp(type, "lost") || !strcmp(type, "ready")) flag(h, ENG_CHANGED_LIST | ENG_CHANGED_THREAD | ENG_LOST, 0);
    }
    cJSON_Delete(e);
    return h->running;
}

static void events_thread(void *arg)   /* the stream, kept open */
{
    Http *h = arg;
    unsigned pause = 1000;
    while (h->running) {
        int st = 0;
        char err[160];
        int r = http_events(h->host, h->port, "/api/events", h->token, 40000, on_event, h, &st, err, sizeof err);
        if (!h->running) break;
        if (r == -1 && st == 404) { flag(h, ENG_LOST, 0); break; }   /* an old server: no live updates */
        flag(h, ENG_CHANGED_LIST | ENG_CHANGED_THREAD | ENG_LOST, 0);
        if (st == 200) pause = 1000;   /* it was connected (a server restarting): try again soon, not after the pause a long outage grew */
        for (unsigned t = 0; t < pause && h->running; t += 100) { struct timespec ts = { 0, 100000000L }; nanosleep(&ts, NULL); }
        if (pause < 10000) pause *= 2;
    }
}

static void refresh_list(Http *h)
{
    cJSON *a = get(h, "GET", "/api/threads", NULL, NULL, NULL, 0), *t;
    if (!a) return;
    h->n = 0;
    cJSON_ArrayForEach(t, a) {
        if (h->n == h->cap) { h->cap = h->cap ? h->cap * 2 : 32; h->list = realloc(h->list, (size_t)h->cap * sizeof *h->list); }
        EngThread *e = &h->list[h->n++];
        memset(e, 0, sizeof *e);
        e->id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(t, "id"));
        const char *s;
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "title")))) snprintf(e->title, sizeof e->title, "%s", s);
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "agent")))) snprintf(e->agent, sizeof e->agent, "%s", s);
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "model")))) snprintf(e->model, sizeof e->model, "%s", s);
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "folder")))) snprintf(e->folder, sizeof e->folder, "%s", s);
        e->busy = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "busy"));
        s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "retrying"));
        snprintf(e->retrying, sizeof e->retrying, "%s", s ? s : "");
        s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "running"));   /* (roadmap 66b) */
        snprintf(e->running, sizeof e->running, "%s", s ? s : "");
        e->lost = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "lost"));
        e->background = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(t, "background"));
        if (e->background < 0) e->background = 0;
        e->task_failed = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "task_failed"));
        e->mcp_trouble = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "mcp_trouble"));
        { const cJSON *cx = cJSON_GetObjectItemCaseSensitive(t, "context"); const char *cw = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cx, "words"));   /* (roadmap 85b) */
          if (cw) { snprintf(e->fill, sizeof e->fill, "%s", cw); e->full = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(cx, "full")); } }
        { const char *gw = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(t, "git_did"), "words"));   /* (roadmap 91b) */
          if (gw) snprintf(e->git_did, sizeof e->git_did, "%s", !strncmp(gw, "Claude Code ", 12) ? gw + 12 : gw); }
        { const cJSON *dq = cJSON_GetObjectItemCaseSensitive(t, "declined"); const char *dt = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(dq, "text"));   /* (roadmap 72b) */
          if (dt) { e->declined_entry = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(dq, "entry")) + 1; snprintf(e->declined, sizeof e->declined, "%s", dt); } }
        e->waiting = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "waiting"));
        e->auto_look = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "auto_look"));   /* (roadmap 114) */
        e->done = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(t, "done"));
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "kind")))) snprintf(e->kind, sizeof e->kind, "%s", s);
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "owner")))) snprintf(e->owner, sizeof e->owner, "%s", s);
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "share")))) snprintf(e->share, sizeof e->share, "%s", s);
        { const cJSON *mn = cJSON_GetObjectItemCaseSensitive(t, "mine"); e->mine = !mn || cJSON_IsTrue(mn); }
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "local")))) snprintf(e->local, sizeof e->local, "%s", s);
        const cJSON *sbx = cJSON_GetObjectItemCaseSensitive(t, "sandbox");
        e->sandbox = cJSON_IsNumber(sbx) ? sbx->valueint : -1;
    }
    cJSON_Delete(a);
    h->list_valid = 1;
}

static const EngThread *h_threads(Engine *e, int *n) { Http *h = e->self; if (!h->list_valid) refresh_list(h); *n = h->n; return h->list; }

static char *h_markdown(Engine *e, int id)
{
    char p[80];
    snprintf(p, sizeof p, "/api/thread?id=%d%s", id, e->show_reasoning ? "&reasoning=1" : "");   /* (its reasoning too: roadmap 103) */
    cJSON *t = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "markdown"));
    char *r = NULL;
    if (md) { size_t L = strlen(md); r = malloc(L + 1); memcpy(r, md, L + 1); }
    cJSON_Delete(t);
    return r;
}

static int h_approval(Engine *e, int id, EngApproval *out)
{
    char p[64];
    snprintf(p, sizeof p, "/api/thread?id=%d", id);
    cJSON *t = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(t, "approval");
    int has = a && !cJSON_IsNull(a);
    if (has) {
        const char *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "text"));
        snprintf(out->text, sizeof out->text, "%s", tx ? tx : "");
        out->file = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(a, "file"));
        const cJSON *al = cJSON_GetObjectItemCaseSensitive(a, "always");
        out->no_always = cJSON_IsBool(al) && !cJSON_IsTrue(al);
        const char *why = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "why"));
        snprintf(out->why, sizeof out->why, "%s", why ? why : "");
        out->plan = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(a, "plan"));
        out->mcp = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(a, "mcp"));
        out->codex_plan = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(a, "codex_plan"));
        const char *pm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "plan_mode"));
        snprintf(out->plan_mode, sizeof out->plan_mode, "%s", pm ? pm : "");
    }
    cJSON_Delete(t);
    return has;
}

static int post(Engine *e, const char *path, cJSON *b, char *err, unsigned errcap)
{
    cJSON *r = get(e->self, "POST", path, b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!r) return 0;
    cJSON_Delete(r);
    return 1;
}
static int h_send(Engine *e, int id, const char *text, char *err, unsigned cap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "text", text);
    return post(e, "/api/send", b, err, cap);
}
static int h_answer(Engine *e, int id, int choice, char *err, unsigned cap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddNumberToObject(b, "choice", choice);
    return post(e, "/api/approve", b, err, cap);
}
static int h_answer_why(Engine *e, int id, int choice, const char *why, char *err, unsigned cap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddNumberToObject(b, "choice", choice);
    if (why && *why) cJSON_AddStringToObject(b, "message", why);
    return post(e, "/api/approve", b, err, cap);
}
static int h_stop(Engine *e, int id, char *err, unsigned cap) { cJSON *b = cJSON_CreateObject(); cJSON_AddNumberToObject(b, "id", id); return post(e, "/api/stop", b, err, cap); }
static int h_create(Engine *e, const char *folder, const char *agent, int *id, char *err, unsigned cap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "folder", folder);
    if (agent && *agent) cJSON_AddStringToObject(b, "agent", agent);
    cJSON *r = get(e->self, "POST", "/api/new", b, NULL, err, cap);
    cJSON_Delete(b);
    if (!r) return 0;
    *id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(r, "id"));
    cJSON_Delete(r);
    ((Http *)e->self)->list_valid = 0;
    return 1;
}

static int h_changes(Engine *e, int id, EngChange **out)
{
    char p[64];
    snprintf(p, sizeof p, "/api/changes?id=%d", id);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0), *f;
    *out = NULL;
    if (!o) return -1;
    if (!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "repo"))) { cJSON_Delete(o); return -1; }
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "files");
    int n = cJSON_GetArraySize(a), k = 0;
    *out = calloc((size_t)(n ? n : 1), sizeof **out);
    cJSON_ArrayForEach(f, a) {
        EngChange *c = &(*out)[k++];
        const char *s;
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(f, "path")))) snprintf(c->path, sizeof c->path, "%s", s);
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(f, "status")))) snprintf(c->status, sizeof c->status, "%s", s);
        c->add = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(f, "add"));
        c->del = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(f, "del"));
        c->untracked = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "untracked"));
        c->binary = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "binary"));
    }
    cJSON_Delete(o);
    return k;
}

static void url_enc(const char *in, char *out, size_t cap)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t k = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && k + 4 < cap; p++) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.' || *p == '/') out[k++] = (char)*p;
        else { out[k++] = '%'; out[k++] = hex[*p >> 4]; out[k++] = hex[*p & 15]; }
    }
    out[k] = 0;
}

static char *h_diff(Engine *e, int id, const char *path)
{
    char enc[1600], p[1700];
    url_enc(path, enc, sizeof enc);
    snprintf(p, sizeof p, "/api/diff?id=%d&path=%s", id, enc);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const char *d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "diff"));
    char *r = NULL;
    if (d) { size_t L = strlen(d); r = malloc(L + 1); memcpy(r, d, L + 1); }
    cJSON_Delete(o);
    return r;
}

static int h_revert(Engine *e, int id, const char *path, char *err, unsigned cap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "path", path);
    return post(e, "/api/revert", b, err, cap);
}

static int h_commit(Engine *e, int id, const char *message, char *err, unsigned cap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "message", message);
    return post(e, "/api/commit", b, err, cap);
}

static int h_spending(Engine *e, EngSpending *out)
{
    memset(out, 0, sizeof *out);
    cJSON *o = get(e->self, "GET", "/api/spending", NULL, NULL, NULL, 0), *x;
    if (!o) return 0;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "agents")) {
        if (out->nagents == 12) break;
        snprintf(out->agent[out->nagents], 24, "%s", x->string);
        out->agent_total[out->nagents++] = x->valuedouble;
    }
    int k = 0;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "days")) {
        if (k == 30) break;
        const char *date = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "date"));
        if (date && !k) snprintf(out->first, sizeof out->first, "%s", date);
        if (date) snprintf(out->last, sizeof out->last, "%s", date);
        cJSON *a;
        cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(x, "agents"))
            for (int i = 0; i < out->nagents; i++) if (!strcmp(out->agent[i], a->string)) out->day[k][i] = a->valuedouble;
        k++;
    }
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "projects")) {
        if (out->nproj == 16) break;
        snprintf(out->proj[out->nproj], 64, "%s", x->string);
        out->proj_cost[out->nproj++] = x->valuedouble;
    }
    out->total = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "total"));
    cJSON_Delete(o);
    return 1;
}

static char *h_md(Engine *e, const char *what, int id)   /* a GET that answers {"markdown": ...} */
{
    char p[96];
    snprintf(p, sizeof p, "/api/%s?id=%d", what, id);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown"));
    char *r = NULL;
    if (md) { size_t L = strlen(md); r = malloc(L + 1); memcpy(r, md, L + 1); }
    cJSON_Delete(o);
    return r;
}
static char *h_context(Engine *e, int id)   /* with Claude Code's session running, it's asked: a moment later, its own count (roadmap 59b) */
{
    char p[96];
    snprintf(p, sizeof p, "/api/context?id=%d", id);
    char *r = NULL;
    for (int tries = 0; tries < 12; tries++) {
        cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
        const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown"));
        int asking = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "asking"));
        if (md && (!asking || tries == 11)) { size_t L = strlen(md); r = malloc(L + 1); if (r) memcpy(r, md, L + 1); }
        cJSON_Delete(o);
        if (r || !md) break;
        struct timespec ts = { 0, 250 * 1000000 };
        nanosleep(&ts, NULL);
    }
    return r;
}
static char *h_outline(Engine *e, int id) { return h_md(e, "outline", id); }

static char *h_explain(Engine *e, int id)
{
    char p[64];
    snprintf(p, sizeof p, "/api/explain?id=%d", id);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown"));
    char *r = NULL;
    if (md) { size_t L = strlen(md); r = malloc(L + 1); memcpy(r, md, L + 1); }
    cJSON_Delete(o);
    return r;
}

static int h_requests(Engine *e, int id, EngRequest **out)
{
    char p[64];
    snprintf(p, sizeof p, "/api/thread?id=%d", id);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0), *q;
    *out = NULL;
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "requests");
    int n = cJSON_GetArraySize(a), k = 0;
    *out = calloc((size_t)(n ? n : 1), sizeof **out);
    cJSON_ArrayForEach(q, a) {
        (*out)[k].entry = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(q, "entry"));
        const char *t = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "text"));
        snprintf((*out)[k].text, sizeof (*out)[k].text, "%s", t ? t : "");
        k++;
    }
    cJSON_Delete(o);
    return k;
}

static void cpy(char *d, size_t cap, const cJSON *o, const char *k) { const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); snprintf(d, cap, "%s", v ? v : ""); }
static int num(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsNumber(v) ? v->valueint : 0; }

static int h_loops(Engine *e, EngLoop **out)
{
    cJSON *o = get(e->self, "GET", "/api/loops", NULL, NULL, NULL, 0), *l;
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "loops");
    int n = cJSON_GetArraySize(a), k = 0;
    *out = calloc((size_t)(n ? n : 1), sizeof **out);
    cJSON_ArrayForEach(l, a) {
        EngLoop *x = &(*out)[k++];
        x->id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(l, "id"));
        x->thread = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(l, "thread"));
        x->iteration = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(l, "iteration"));
        const char *s;
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(l, "kind")))) snprintf(x->kind, sizeof x->kind, "%s", s);
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(l, "state")))) snprintf(x->state, sizeof x->state, "%s", s);
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(l, "stage")))) snprintf(x->stage, sizeof x->stage, "%s", s);
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(l, "why")))) snprintf(x->why, sizeof x->why, "%s", s);
        const cJSON *g = cJSON_GetObjectItemCaseSensitive(l, "goal");
        if (cJSON_IsObject(g)) {   /* a goal: where it stands */
            x->is_goal = 1;
            x->passed = num(g, "passed");
            x->total = num(g, "total");
            x->milestones = num(g, "milestones");
            x->checkpoints = num(g, "checkpoints");
            x->spent = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(g, "spent"));
            x->budget = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(g, "budget"));
            cpy(x->name, sizeof x->name, g, "name");
            cpy(x->progress, sizeof x->progress, g, "progress");
        }
    }
    cJSON_Delete(o);
    return k;
}

static char *h_loop_report(Engine *e, int loop)
{
    char p[64];
    snprintf(p, sizeof p, "/api/loops/report?loop=%d", loop);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown"));
    char *r = md ? strdup(md) : NULL;
    cJSON_Delete(o);
    return r;
}

static int h_loop_start(Engine *e, int id, const char *kind, const char *goal, const char *check, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "kind", kind);
    if (goal && !strcmp(kind, "triage")) cJSON_AddStringToObject(b, "tickets", goal);   /* (roadmap 141: a triage's tickets; empty: the repository's GitHub issues) */
    else if (goal) cJSON_AddStringToObject(b, "goal", goal);
    if (check) cJSON_AddStringToObject(b, "check", check);
    cJSON *r = get(e->self, "POST", "/api/loops", b, NULL, err, errcap);
    cJSON_Delete(b);
    int lid = r ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(r, "id")) : 0;
    cJSON_Delete(r);
    return lid;
}

static int h_loop_act(Engine *e, int loop, int stop, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "loop", loop);
    cJSON *r = get(e->self, "POST", stop ? "/api/loops/stop" : "/api/loops/pause", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!r) return 0;
    cJSON_Delete(r);
    return 1;
}


static int h_board(Engine *e, EngCard **out, EngBatch *batch)
{
    cJSON *o = get(e->self, "GET", "/api/board", NULL, NULL, NULL, 0), *c;
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "cards"), *b = cJSON_GetObjectItemCaseSensitive(o, "batch");
    int n = cJSON_GetArraySize(a), k = 0;
    *out = calloc((size_t)(n ? n : 1), sizeof **out);
    cJSON_ArrayForEach(c, a) {
        EngCard *x = &(*out)[k++];
        cpy(x->kind, sizeof x->kind, c, "kind");
        cpy(x->text, sizeof x->text, c, "text");
        cpy(x->agent, sizeof x->agent, c, "agent");
        cpy(x->branch, sizeof x->branch, c, "branch");
        x->col = num(c, "col");
        x->index = num(c, "index");
        x->id = num(c, "id");
    }
    if (batch) {
        memset(batch, 0, sizeof *batch);
        cpy(batch->state, sizeof batch->state, b, "state");
        batch->queued = num(b, "queued"); batch->running = num(b, "running"); batch->done = num(b, "done"); batch->failed = num(b, "failed"); batch->parallel = num(b, "parallel");
    }
    cJSON_Delete(o);
    return k;
}

static int post_ok(Engine *e, const char *path, cJSON *b, char *err, unsigned errcap, cJSON **keep)   /* 1 if it worked */
{
    cJSON *r = get(e->self, "POST", path, b, NULL, err, errcap);
    cJSON_Delete(b);
    if (keep) *keep = r; else cJSON_Delete(r);
    return r != NULL;
}

static int h_backlog_add(Engine *e, int id, const char *text, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "text", text);
    return post_ok(e, "/api/backlog", b, err, errcap, NULL);
}

static int h_backlog_remove(Engine *e, int index, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "index", index);
    return post_ok(e, "/api/backlog/remove", b, err, errcap, NULL);
}

static int h_board_move(Engine *e, const EngCard *c, int col, const char *agent, char *msg, unsigned msgcap)
{
    cJSON *b = cJSON_CreateObject(), *r = NULL;
    cJSON_AddStringToObject(b, "kind", c->kind);
    cJSON_AddNumberToObject(b, "index", c->index);
    cJSON_AddNumberToObject(b, "id", c->id);
    cJSON_AddNumberToObject(b, "col", col);
    if (agent) cJSON_AddStringToObject(b, "agent", agent);
    if (!post_ok(e, "/api/board/move", b, msg, msgcap, &r)) return 0;
    cpy(msg, msgcap, r, "message");
    int t = num(r, "thread");
    cJSON_Delete(r);
    return t ? t : 1;
}

static int h_batch_start(Engine *e, int id, const char *tasks, int parallel, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "tasks", tasks);
    cJSON_AddNumberToObject(b, "parallel", parallel);
    return post_ok(e, "/api/batch", b, err, errcap, NULL);
}

static int h_batch_act(Engine *e, const char *act, char *err, unsigned errcap)
{
    char path[40];
    snprintf(path, sizeof path, "/api/batch/%s", act);
    return post_ok(e, path, cJSON_CreateObject(), err, errcap, NULL);
}

static int h_spec(Engine *e, int id, int *total, int *done, char *next, unsigned nextcap)
{
    char path[40];
    snprintf(path, sizeof path, "/api/spec?id=%d", id);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, NULL, 0);
    if (!o) return -1;
    int have = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "exists"));
    *total = num(o, "total");
    *done = num(o, "done");
    cpy(next, nextcap, o, "next");
    cJSON_Delete(o);
    return have;
}

static int h_spec_act(Engine *e, int id, const char *act, char *err, unsigned errcap)
{
    char path[40];
    snprintf(path, sizeof path, "/api/spec/%s", act);
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    return post_ok(e, path, b, err, errcap, NULL);
}

static int h_mem_search(Engine *e, int id, const char *query, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject(), *r = NULL;
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "query", query);
    if (!post_ok(e, "/api/memory/search", b, err, errcap, &r)) return -1;
    int n = cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(r, "matches"));
    cJSON_Delete(r);
    return n;
}

static int h_mem_give(Engine *e, int id, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    return post_ok(e, "/api/memory/give", b, err, errcap, NULL);
}

static char *h_commit_draft(Engine *e, int id)
{
    char path[48];
    snprintf(path, sizeof path, "/api/commit/draft?id=%d", id);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, NULL, 0);
    const char *m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "message"));
    char *d = m ? strdup(m) : NULL;
    cJSON_Delete(o);
    return d;
}

static int h_commit_flow(Engine *e, int id, const char *action, const char *message, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "action", action);
    if (message) cJSON_AddStringToObject(b, "message", message);
    return post_ok(e, "/api/commit", b, err, errcap, NULL);
}

static int h_plugins(Engine *e, EngPlugCmd **out, char *summary, unsigned cap)
{
    cJSON *o = get(e->self, "GET", "/api/plugins", NULL, NULL, NULL, 0), *p, *c;
    int n = 0, k = 0;
    size_t L = 0;
    *out = NULL;
    if (summary && cap) L = (size_t)snprintf(summary, cap, "Plugins live in %s on the server.", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "folder")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "folder")) : "?");
    cJSON_ArrayForEach(p, cJSON_GetObjectItemCaseSensitive(o, "plugins")) n += cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(p, "commands"));
    *out = calloc((size_t)(n ? n : 1), sizeof **out);
    cJSON_ArrayForEach(p, cJSON_GetObjectItemCaseSensitive(o, "plugins")) {
        const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "name"));
        int ok = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p, "ok"));
        int nc = cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(p, "commands"));
        if (summary && L < cap) {
            if (ok) L += (size_t)snprintf(summary + L, cap - L, " %s: %d command%s%s.", name ? name : "?", nc, nc == 1 ? "" : "s", cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p, "trusted")) ? ", trusted" : "");
            else L += (size_t)snprintf(summary + L, cap - L, " %s: not loaded: %s.", name ? name : "?", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "error")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "error")) : "");
        }
        cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(p, "commands")) {
            EngPlugCmd *x = &(*out)[k++];
            snprintf(x->plugin, sizeof x->plugin, "%s", name ? name : "");
            cpy(x->title, sizeof x->title, c, "title");
            cpy(x->sub, sizeof x->sub, c, "subtitle");
            x->index = num(c, "index");
        }
    }
    if (summary && cap && !cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(o, "plugins")) && L < cap) snprintf(summary + L, cap - L, " None yet.");
    cJSON_Delete(o);
    return k;
}

static int h_plugins_reload(Engine *e, char *err, unsigned errcap) { return post_ok(e, "/api/plugins/reload", cJSON_CreateObject(), err, errcap, NULL); }

static int h_plugin_run(Engine *e, int id, const char *plugin, int index, int trust, char *msg, unsigned msgcap)
{
    cJSON *b = cJSON_CreateObject();
    if (id) cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "plugin", plugin);
    cJSON_AddNumberToObject(b, "command", index);
    if (trust) cJSON_AddBoolToObject(b, "trust", 1);
    int st = 0;
    cJSON *r = get(e->self, "POST", "/api/plugins/run", b, &st, msg, msgcap);   /* refused: msg gets the server's words */
    cJSON_Delete(b);
    if (!r) return st == 409 && strstr(msg, "Run the plugin") ? 2 : 0;   /* 409 with the question: it needs your trust first */
    cpy(msg, msgcap, r, "message");
    cJSON_Delete(r);
    return 1;
}

static int h_share(Engine *e, int id, const char *level, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "level", level);
    return post_ok(e, "/api/share", b, err, errcap, NULL);
}

static int h_comment(Engine *e, int id, const char *text, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "text", text);
    return post_ok(e, "/api/comment", b, err, errcap, NULL);
}

static int h_comment_send(Engine *e, int id, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    return post_ok(e, "/api/comment/send", b, err, errcap, NULL);
}

static int h_person_add(Engine *e, const char *name, char *token, unsigned tokcap, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject(), *r = NULL;
    cJSON_AddStringToObject(b, "name", name);
    if (!post_ok(e, "/api/people/add", b, err, errcap, &r)) return 0;
    cpy(token, tokcap, r, "token");
    cJSON_Delete(r);
    return 1;
}

static int h_takeover(Engine *e, int id, const char *folder, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject(), *r = NULL;
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "folder", folder);
    if (!post_ok(e, "/api/takeover", b, err, errcap, &r)) return 0;
    int n = num(r, "id");
    cJSON_Delete(r);
    return n;
}

static int h_packs(Engine *e, const char *act, const char *arg, int id, char *msg, unsigned msgcap)
{
    cJSON *r = NULL;
    int st = 0;
    if (!strcmp(act, "list")) r = get(e->self, "GET", "/api/packs", NULL, &st, msg, msgcap);
    else {
        char path[48];
        cJSON *b = cJSON_CreateObject();
        snprintf(path, sizeof path, "/api/packs/%s", act);
        if (arg) cJSON_AddStringToObject(b, !strcmp(act, "fetch") ? "source" : "name", arg);
        if (id) cJSON_AddNumberToObject(b, "id", id);
        r = get(e->self, "POST", path, b, &st, msg, msgcap);
        cJSON_Delete(b);
    }
    if (!r) return 0;
    const cJSON *pd = cJSON_GetObjectItemCaseSensitive(r, "pending"), *p;
    if (!strcmp(act, "fetch") && pd) {   /* what it brings, to accept or not */
        const char *ds = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(pd, "description"));
        snprintf(msg, msgcap, "%s%s%s\n\nAdd it? It's kept up to date from %s.", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(pd, "summary")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(pd, "summary")) : "",
                 ds && *ds ? "\n\n" : "", ds ? ds : "", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(pd, "source")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(pd, "source")) : "?");
    } else if (!strcmp(act, "list")) {
        size_t L = (size_t)snprintf(msg, msgcap, "Team packs on the server (kept up to date once a day):");
        int n = 0;
        cJSON_ArrayForEach(p, cJSON_GetObjectItemCaseSensitive(r, "packs")) {
            if (L < msgcap) L += (size_t)snprintf(msg + L, msgcap - L, "\n\xE2\x80\xA2 %s (from %s)", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "summary")), cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "source")));
            n++;
        }
        const char *last = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "message"));
        if (!n && L < msgcap) L += (size_t)snprintf(msg + L, msgcap - L, " none yet (Ctrl+K > Add a team pack).");
        if (last && L < msgcap) snprintf(msg + L, msgcap - L, "\n\n%s", last);
    } else cpy(msg, msgcap, r, "said");
    cJSON_Delete(r);
    return 1;
}

static int h_handoff(Engine *e, int id, const char *recipient, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    if (recipient && *recipient) cJSON_AddStringToObject(b, "for", recipient);
    return post_ok(e, "/api/handoff", b, err, errcap, NULL);
}

static int h_act(Engine *e, const char *path, const char *body, char *said, unsigned cap)   /* one general call (roadmap 159) */
{
    cJSON *b = body ? cJSON_Parse(body) : cJSON_CreateObject(), *r = NULL;
    if (cap) said[0] = 0;
    if (!b) { snprintf(said, cap, "(c3 tui: not JSON)"); return 0; }
    if (!post_ok(e, path, b, said, cap, &r)) return 0;
    const char *w = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "said"));
    if (!w) w = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "message"));
    if (w && cap) snprintf(said, cap, "%s", w);
    cJSON_Delete(r);
    return 1;
}

static int h_goal_checkpoints(Engine *e, int loop, EngCheckpoint *out, int max)   /* roadmap 160 */
{
    cJSON *o = get(e->self, "GET", "/api/loops", NULL, NULL, NULL, 0), *l, *c;
    int n = 0;
    cJSON_ArrayForEach(l, cJSON_GetObjectItemCaseSensitive(o, "loops")) {
        if (num(l, "id") != loop) continue;
        cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(l, "goal"), "checkpoint_list")) {
            if (n >= max) break;
            EngCheckpoint *x = &out[n++];
            memset(x, 0, sizeof *x);
            x->n = num(c, "n"); x->turn = num(c, "turn"); x->passed = num(c, "passed"); x->total = num(c, "total");
            cpy(x->sha, sizeof x->sha, c, "sha");
            cpy(x->text, sizeof x->text, c, "text");
        }
    }
    cJSON_Delete(o);
    return n;
}

static char *h_health(Engine *e)   /* roadmap 160: the sign-in checked again (it answers in a moment), and the limits */
{
    cJSON *b = cJSON_CreateObject(), *o = get(e->self, "POST", "/api/agent_health", b, NULL, NULL, 0), *l;
    cJSON_Delete(b);
    if (!o) return NULL;
    static const char *const st[][2] = { { "fine", "signed in" }, { "soon", "its sign-in ends soon" }, { "ended", "its sign-in may have ended" }, { "signed_out", "not signed in" }, { "unknown", "not known yet" } };
    const cJSON *cl = cJSON_GetObjectItemCaseSensitive(o, "claude");
    const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cl, "state")), *msg = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cl, "message")), *w = "not known yet";
    for (unsigned i = 0; s && i < sizeof st / sizeof st[0]; i++) if (!strcmp(s, st[i][0])) w = st[i][1];
    size_t cap = 4096, n = 0;
    char *md = malloc(cap);
    n += (size_t)snprintf(md + n, cap - n, "# Usage limits and sign-in\n\n**Claude Code on the server:** %s.%s%s\n\nIt was checked again just now: look again in a moment for the answer.\n\n## Usage limits\n\n", w, msg && *msg ? " " : "", msg && *msg ? msg : "");
    int k = 0;
    cJSON_ArrayForEach(l, cJSON_GetObjectItemCaseSensitive(o, "limits")) {
        const char *t = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(l, "text"));
        if (!t) continue;
        size_t need = strlen(t) + 64;
        if (n + need >= cap) { cap = (n + need) * 2; md = realloc(md, cap); }
        n += (size_t)snprintf(md + n, cap - n, "- %s\n", t);
        k++;
    }
    if (!k) snprintf(md + n, cap - n, "No agent has warned of a limit.\n");
    cJSON_Delete(o);
    return md;
}

static int h_people(Engine *e, char names[][40], int max)
{
    cJSON *o = get(e->self, "GET", "/api/people", NULL, NULL, NULL, 0), *x;
    if (!o) return -1;
    int n = 0;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "people")) if (cJSON_IsString(x) && n < max) snprintf(names[n++], 40, "%s", x->valuestring);
    cJSON_Delete(o);
    return n;
}

static int h_handoffs(Engine *e, EngHandoff **out)
{
    cJSON *o = get(e->self, "GET", "/api/handoffs", NULL, NULL, NULL, 0), *x;
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "handoffs");
    int n = cJSON_GetArraySize(a), k = 0;
    *out = calloc((size_t)(n ? n : 1), sizeof **out);
    cJSON_ArrayForEach(x, a) {
        EngHandoff *h = &(*out)[k++];
        h->id = num(x, "id");
        h->thread = num(x, "thread");
        h->made = (long long)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "made"));
        cpy(h->title, sizeof h->title, x, "title");
        cpy(h->author, sizeof h->author, x, "author");
        cpy(h->recipient, sizeof h->recipient, x, "for");
    }
    cJSON_Delete(o);
    return k;
}

static char *h_handoff_get(Engine *e, int h)
{
    char p[64];
    snprintf(p, sizeof p, "/api/handoffs/get?h=%d", h);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown"));
    char *r = NULL;
    if (md) { size_t L = strlen(md); r = malloc(L + 1); memcpy(r, md, L + 1); }
    cJSON_Delete(o);
    return r;
}

static int h_team(Engine *e, EngTeam *out)
{
    memset(out, 0, sizeof *out);
    cJSON *o = get(e->self, "GET", "/api/team", NULL, NULL, NULL, 0);
    if (!o) return 0;
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(o, "plan"), *t = cJSON_GetObjectItemCaseSensitive(o, "team");
    if (cJSON_IsObject(p)) {
        out->has_plan = 1;
        out->planning = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p, "planning"));
        cpy(out->goal, sizeof out->goal, p, "goal");
        cpy(out->err, sizeof out->err, p, "error");
        const char *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "text"));
        if (tx) out->plan = strdup(tx);
    }
    if (cJSON_IsObject(t)) {
        out->has_team = 1;
        out->active = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "active"));
        out->held = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "held"));
        if (!out->has_plan) cpy(out->goal, sizeof out->goal, t, "goal");
        cpy(out->note, sizeof out->note, t, "note");
        cpy(out->branch, sizeof out->branch, t, "branch");
        const char *g = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "graph"));
        if (g) out->graph = strdup(g);
    }
    cJSON_Delete(o);
    return 1;
}

static int h_team_plan(Engine *e, int id, const char *goal, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "goal", goal);
    return post_ok(e, "/api/team/plan", b, err, errcap, NULL);
}

static int h_team_act(Engine *e, const char *action, char *err, unsigned errcap)
{
    char p[64];
    snprintf(p, sizeof p, "/api/team/%s", action);
    return post_ok(e, p, cJSON_CreateObject(), err, errcap, NULL);
}

static int h_local_list(Engine *e, EngLocal **out)
{
    cJSON *o = get(e->self, "GET", "/api/local", NULL, NULL, NULL, 0), *x;
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "endpoints");
    int n = cJSON_GetArraySize(a), k = 0;
    *out = calloc((size_t)(n ? n : 1), sizeof **out);
    cJSON_ArrayForEach(x, a) {
        EngLocal *l = &(*out)[k++];
        cpy(l->name, sizeof l->name, x, "name");
        cpy(l->kind, sizeof l->kind, x, "kind");
        cpy(l->url, sizeof l->url, x, "url");
        l->running = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "running"));
        l->local = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "local"));
        const cJSON *m;
        cJSON_ArrayForEach(m, cJSON_GetObjectItemCaseSensitive(x, "models")) if (cJSON_IsString(m) && l->nmodels < 16) snprintf(l->models[l->nmodels++], 96, "%s", m->valuestring);
    }
    cJSON_Delete(o);
    return k;
}

static int h_thread_model(Engine *e, int id, const char *local, const char *model, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    if (local) cJSON_AddStringToObject(b, "local", local);
    if (model) cJSON_AddStringToObject(b, "model", model);
    return post_ok(e, "/api/thread/model", b, err, errcap, NULL);
}

static int h_traces(Engine *e, int record, int content, int *rec, int *con, int *days, char *err, unsigned errcap)
{
    cJSON *b = NULL;
    if (record >= 0 || content >= 0) {
        b = cJSON_CreateObject();
        if (record >= 0) cJSON_AddBoolToObject(b, "record", record);
        if (content >= 0) cJSON_AddBoolToObject(b, "content", content);
    }
    cJSON *o = get(e->self, b ? "POST" : "GET", "/api/traces", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    *rec = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "record"));
    *con = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "content"));
    *days = cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(o, "days"));
    cJSON_Delete(o);
    return 1;
}

static int h_commands(Engine *e, int thread, EngCmd *out, int max, char *err, unsigned errcap)   /* (roadmap 48b) */
{
    char path[64];
    snprintf(path, sizeof path, "/api/commands?id=%d", thread);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "commands")) {
        if (n >= max) break;
        const char *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "name")), *ds = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "description")),
                   *hn = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "hint")), *in = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "insert"));
        if (!nm) continue;
        snprintf(out[n].name, sizeof out[n].name, "%s", nm);
        snprintf(out[n].desc, sizeof out[n].desc, "%s", ds ? ds : "");
        snprintf(out[n].hint, sizeof out[n].hint, "%s", hn ? hn : "");
        snprintf(out[n].insert, sizeof out[n].insert, "%s", in && *in ? in : "/");
        out[n].saved = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "saved"));   /* (one of your saved prompts: roadmap 104) */
        if (out[n].saved) snprintf(out[n].desc, sizeof out[n].desc, "Your saved prompt: %.170s", ds ? ds : "");
        { const char *pr = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "prompt")); snprintf(out[n].prompt, sizeof out[n].prompt, "%s", pr ? pr : ""); }
        n++;
    }
    cJSON_Delete(o);
    return n;
}

static int h_bg_tasks(Engine *e, int thread, EngTask *out, int max, char *err, unsigned errcap)   /* (roadmap 56b) */
{
    char path[64];
    snprintf(path, sizeof path, "/api/thread?id=%d", thread);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "tasks")) {
        if (n >= max) break;
        EngTask *k = &out[n++];
        memset(k, 0, sizeof *k);
        const char *v;
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "id")))) snprintf(k->id, sizeof k->id, "%s", v);
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "description")))) snprintf(k->desc, sizeof k->desc, "%s", v);
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "kind")))) snprintf(k->kind, sizeof k->kind, "%s", v);
        k->steps = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "steps"));
        if (k->steps < 0) k->steps = 0;
        k->stopping = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "stopping"));
    }
    cJSON_Delete(o);
    return n;
}

static int h_stop_task(Engine *e, int thread, const char *task, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "task", task);
    cJSON *o = get(e->self, "POST", "/api/stop_task", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_mcp_list(Engine *e, int thread, EngMcp *out, int max, int *can_off, char *err, unsigned errcap)   /* (roadmap 54b) */
{
    char path[64];
    snprintf(path, sizeof path, "/api/thread?id=%d", thread);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "mcp")) {
        if (n >= max) break;
        EngMcp *k = &out[n++];
        memset(k, 0, sizeof *k);
        const char *v;
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "name")))) snprintf(k->name, sizeof k->name, "%s", v);
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "state")))) snprintf(k->state, sizeof k->state, "%s", v);
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "link")))) snprintf(k->link, sizeof k->link, "%s", v);
    }
    if (can_off) *can_off = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "mcp_can_off"));
    cJSON_Delete(o);
    return n;
}

static int h_modes(Engine *e, int thread, char (*out)[24], int max, char *cur, unsigned curcap, char *err, unsigned errcap)   /* (roadmap 57b) */
{
    char path[64];
    snprintf(path, sizeof path, "/api/thread?id=%d", thread);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "modes")) if (n < max && cJSON_GetStringValue(x)) snprintf(out[n++], 24, "%s", cJSON_GetStringValue(x));
    const char *m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "mode"));
    if (cur && curcap) snprintf(cur, curcap, "%s", m ? m : "");
    cJSON_Delete(o);
    return n;
}

static int h_skills(Engine *e, int thread, EngSkill *out, int max, char *err, unsigned errcap)   /* (roadmap 70b) */
{
    char p[96];
    snprintf(p, sizeof p, "/api/commands?id=%d&all=1", thread);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "skills")))
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "commands")) {
            if (n >= max) break;
            const char *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "name")), *d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "description"));
            snprintf(out[n].name, sizeof out[n].name, "%s", nm ? nm : "");
            snprintf(out[n].desc, sizeof out[n].desc, "%s", d ? d : "");
            out[n].on = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(x, "on"));
            n++;
        }
    cJSON_Delete(o);
    return n;
}

static int h_skill_set(Engine *e, int thread, const char *name, int enabled, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "name", name);
    cJSON_AddBoolToObject(b, "enabled", enabled);
    cJSON *o = get(e->self, "POST", "/api/skill", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_review_choices(Engine *e, int thread, char (*labels)[300], int max, char *err, unsigned errcap)   /* (roadmap 75b) */
{
    char p[96];
    snprintf(p, sizeof p, "/api/review?id=%d", thread);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "choices")) {
        if (n >= max) break;
        const char *lb = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "label"));
        snprintf(labels[n++], 300, "%s", lb ? lb : "");
    }
    cJSON_Delete(o);
    return n;
}

static int h_review(Engine *e, int thread, int choice, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddNumberToObject(b, "choice", choice);
    cJSON *o = get(e->self, "POST", "/api/review", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_codex_goal(Engine *e, int thread, const char *objective, long long budget, const char *action, char *err, unsigned errcap)   /* (roadmap 77b) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    if (objective) { cJSON_AddStringToObject(b, "objective", objective); if (budget > 0) cJSON_AddNumberToObject(b, "budget", (double)budget); }
    else cJSON_AddStringToObject(b, "action", action ? action : "");
    cJSON *o = get(e->self, "POST", "/api/codex_goal", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_setup_items(Engine *e, int thread, EngSetupItem *out, int max, char *err, unsigned errcap)   /* (roadmap 69b): asked, then its items a moment later */
{
    char p[96];
    snprintf(p, sizeof p, "/api/setup_from_claude?id=%d", thread);
    for (int tries = 0; tries < 24; tries++) {
        cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap);
        if (!o) return -1;
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "error"));
        if (er) { snprintf(err, errcap, "%s", er); cJSON_Delete(o); return -1; }
        if (!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "asking"))) {
            int n = 0;
            const cJSON *x;
            cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "items")) {
                if (n >= max) break;
                const char *l = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "label"));
                snprintf(out[n].label, sizeof out[n].label, "%s", l ? l : "");
                out[n].chosen = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "chosen"));
                n++;
            }
            cJSON_Delete(o);
            return n;
        }
        cJSON_Delete(o);
        struct timespec ts = { 0, 250 * 1000000 }; nanosleep(&ts, NULL);
    }
    snprintf(err, errcap, "Codex didn't say what it finds.");
    return -1;
}

static int h_setup_import(Engine *e, int thread, const int *chosen, int n, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(b, "chosen");
    cJSON_AddNumberToObject(b, "id", thread);
    for (int i = 0; i < n; i++) cJSON_AddItemToArray(a, cJSON_CreateNumber(chosen[i]));
    cJSON *o = get(e->self, "POST", "/api/setup_from_claude", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_models(Engine *e, int thread, EngModel *out, int max, char *cur, unsigned curcap, char *err, unsigned errcap)   /* (roadmap 68b) */
{
    char path[64];
    snprintf(path, sizeof path, "/api/thread?id=%d", thread);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "models")) {
        const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "value")), *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "name")), *d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "desc"));
        if (!v || n >= max) continue;
        snprintf(out[n].value, sizeof out[n].value, "%s", v);
        snprintf(out[n].name, sizeof out[n].name, "%s", nm ? nm : v);
        snprintf(out[n].desc, sizeof out[n].desc, "%s", d ? d : "");
        n++;
    }
    const char *m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "model"));
    if (cur && curcap) snprintf(cur, curcap, "%s", m ? m : "");
    cJSON_Delete(o);
    return n;
}

static int h_compacts(Engine *e, int thread, EngCompact *out, int max, char *cur, unsigned curcap, char *err, unsigned errcap)   /* (roadmap 86b) */
{
    char path[64];
    snprintf(path, sizeof path, "/api/thread?id=%d", thread);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "compact_choices")) {
        const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "value")), *w = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "words"));
        if (n < max && v && w) { snprintf(out[n].value, sizeof out[n].value, "%s", v); snprintf(out[n].words, sizeof out[n].words, "%s", w); n++; }
    }
    const char *c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "compact"));
    if (cur && curcap) snprintf(cur, curcap, "%s", c ? c : "");
    cJSON_Delete(o);
    return n;
}

static int h_set_compact(Engine *e, int thread, const char *choice, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "compact", choice);
    cJSON *o = get(e->self, "POST", "/api/thread/compact", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_fallbacks(Engine *e, EngFallback *out, int max, char *cur, unsigned curcap, char *err, unsigned errcap)   /* (roadmap 90b) */
{
    cJSON *o = get(e->self, "GET", "/api/claude/fallback", NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "models")) {
        const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "value")), *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "name"));
        if (n < max && v && *v) { snprintf(out[n].value, sizeof out[n].value, "%s", v); snprintf(out[n].name, sizeof out[n].name, "%s", nm ? nm : v); n++; }
    }
    const char *c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "fallback"));
    if (cur && curcap) snprintf(cur, curcap, "%s", c ? c : "");
    cJSON_Delete(o);
    return n;
}

static int h_set_fallback(Engine *e, const char *value, char *said, unsigned saidcap, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "fallback", value ? value : "");
    cJSON *o = get(e->self, "POST", "/api/claude/fallback", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "said"));
    if (said && saidcap) snprintf(said, saidcap, "%s", s ? s : "");
    cJSON_Delete(o);
    return 1;
}

static int h_fast(Engine *e, int thread, int *now_on, char *err, unsigned errcap)   /* (roadmap 89b): on if it isn't (chosen, or the agent's own), off if it is */
{
    char p[64];
    snprintf(p, sizeof p, "/api/thread?id=%d", thread);
    cJSON *t = get(e->self, "GET", p, NULL, NULL, err, errcap);
    if (!t) return 0;
    const cJSON *f = cJSON_GetObjectItemCaseSensitive(t, "fast");
    int has = cJSON_IsNumber(f), on = has && (f->valueint == 1 || (f->valueint == 0 && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "fast_on"))));
    cJSON_Delete(t);
    if (!has) { snprintf(err, errcap, "Fast is Claude Code's and Codex's."); return 0; }
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddBoolToObject(b, "fast", !on);
    cJSON *o = get(e->self, "POST", "/api/thread/fast", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    *now_on = !on;
    return 1;
}

static int h_unsteer(Engine *e, int thread, char *err, unsigned errcap)   /* (roadmap 88b) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON *o = get(e->self, "POST", "/api/thread/unsteer", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_to_background(Engine *e, int thread, char *err, unsigned errcap)   /* (roadmap 95) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON *o = get(e->self, "POST", "/api/background", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_claude_status(Engine *e, int thread, char *err, unsigned errcap)   /* (roadmap 96) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON *o = get(e->self, "POST", "/api/status", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_repos(Engine *e, int thread, const char *add, const char *remove, char *list, unsigned listcap, char *err, unsigned errcap)   /* (roadmap 101) */
{
    if (add || remove) {
        cJSON *b = cJSON_CreateObject();
        cJSON_AddNumberToObject(b, "id", thread);
        cJSON_AddStringToObject(b, add ? "add" : "remove", add ? add : remove);
        cJSON *o = get(e->self, "POST", "/api/thread/repos", b, NULL, err, errcap);
        cJSON_Delete(b);
        if (!o) return 0;
        cJSON_Delete(o);
    }
    if (list && listcap) {
        char p[64];
        list[0] = 0;
        snprintf(p, sizeof p, "/api/thread?id=%d", thread);
        cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap), *d;
        if (!o) return 0;
        cJSON_ArrayForEach(d, cJSON_GetObjectItemCaseSensitive(o, "repos")) if (cJSON_IsString(d)) { size_t L = strlen(list); snprintf(list + L, listcap - L, "%s%s", L ? "\n" : "", d->valuestring); }
        cJSON_Delete(o);
    }
    return 1;
}

static cJSON *h_wait(Engine *e, const char *path, char *err, unsigned errcap)   /* (roadmap 107) gh's answer, asked again while the server says it's asking (up to half a minute) */
{
    for (int k = 0; k < 120; k++) {
        cJSON *o = get(e->self, "GET", path, NULL, NULL, err, errcap);
        if (!o || !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "asking")) || cJSON_GetObjectItemCaseSensitive(o, "prs")) return o;
        cJSON_Delete(o);
        struct timespec ts = { 0, 250 * 1000000 };
        nanosleep(&ts, NULL);
    }
    snprintf(err, errcap, "GitHub didn't answer in time.");
    return NULL;
}

static int h_prs(Engine *e, int thread, EngPr *out, int max, char *err, unsigned errcap)
{
    char p[64];
    snprintf(p, sizeof p, "/api/prs?id=%d", thread);
    cJSON *o = h_wait(e, p, err, errcap), *x;
    if (!o) return -1;
    const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "error"));
    if (er) { snprintf(err, errcap, "%s", er); cJSON_Delete(o); return -1; }
    int n = 0;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "prs")) {
        if (n == max) break;
        const char *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "title")), *au = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "author")),
                   *br = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "branch")), *rv = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "review"));
        out[n].number = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "number"));
        snprintf(out[n].title, sizeof out[n].title, "%s", ti ? ti : "");
        snprintf(out[n].about, sizeof out[n].about, "%s \xC2\xB7 %s%s%s%s", au ? au : "", br ? br : "", cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "draft")) ? " \xC2\xB7 draft" : "", rv && *rv ? " \xC2\xB7 " : "", rv ? rv : "");
        n++;
    }
    cJSON_Delete(o);
    return n;
}

static int h_pr_comments(Engine *e, int thread, int number, char *err, unsigned errcap)
{
    char p[80];
    snprintf(p, sizeof p, "/api/prs/view?id=%d&number=%d", thread, number);
    cJSON *o = h_wait(e, p, err, errcap);
    if (!o) return -1;
    const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "error"));
    int n = er ? -1 : (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "ncomments"));
    if (er) snprintf(err, errcap, "%s", er);
    cJSON_Delete(o);
    return n;
}

static int h_pr_thread(Engine *e, int thread, int number, const char *kind, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddNumberToObject(b, "number", number);
    cJSON_AddStringToObject(b, "kind", kind);
    cJSON *o = get(e->self, "POST", "/api/prs/thread", b, NULL, err, errcap);
    cJSON_Delete(b);
    int id = o ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "id")) : 0;
    cJSON_Delete(o);
    if (e->self) ((Http *)e->self)->list_valid = 0;   /* (a new thread: the list again) */
    return id;
}

static int h_fix(Engine *e, int thread, char *err, unsigned errcap)   /* (roadmap 109) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON *o = get(e->self, "POST", "/api/fix", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_next(Engine *e, int thread, EngNext *out, int max, char *err, unsigned errcap)   /* (roadmap 111) */
{
    char p[64];
    snprintf(p, sizeof p, "/api/thread?id=%d", thread);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *it;
    cJSON_ArrayForEach(it, cJSON_GetObjectItemCaseSensitive(o, "next")) {
        if (n >= max) break;
        const char *k = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "kind")), *l = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "label"));
        if (!k || !l) continue;
        snprintf(out[n].kind, sizeof out[n].kind, "%s", k);
        snprintf(out[n].label, sizeof out[n].label, "%s", l);
        n++;
    }
    cJSON_Delete(o);
    return n;
}

static int h_next_do(Engine *e, int thread, const char *kind, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "kind", kind);
    cJSON *o = get(e->self, "POST", "/api/next", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_autos(Engine *e, EngAuto *out, int max, char *file, unsigned fcap, char *err, unsigned errcap)   /* (roadmap 114) */
{
    cJSON *o = get(e->self, "GET", "/api/automations", NULL, NULL, err, errcap);
    if (!o) return -1;
    const char *f = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "file"));
    if (file && fcap) snprintf(file, fcap, "%s", f ? f : "");
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "automations")) {
        if (n >= max) break;
        EngAuto *a = &out[n++];
        memset(a, 0, sizeof *a);
        const char *s;
#define AS(k, f) if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, k)))) snprintf(a->f, sizeof a->f, "%s", s)
        AS("name", name); AS("schedule", schedule); AS("agent", agent); AS("folder", folder); AS("wrong", wrong);
#undef AS
        a->enabled = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "enabled"));
        { double th = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "thread")); a->thread = th == th && th > 0 ? (int)th : 0; }
        const char *res = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "last_result"));
        double lr = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "last_run")), nr = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "next_run"));
        char w[40];
        if (res && lr == lr && lr > 0) { time_t tt = (time_t)lr; strftime(w, sizeof w, "%a %H:%M", localtime(&tt)); snprintf(a->last, sizeof a->last, "%.30s, %.120s", w, res); }
        if (nr == nr && nr > 0) { time_t tt = (time_t)nr; strftime(a->next, sizeof a->next, "%a %H:%M", localtime(&tt)); }
    }
    cJSON_Delete(o);
    return n;
}

static void h_nap(int ms) { struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L }; nanosleep(&ts, NULL); }

static int h_bookmark(Engine *e, int thread, int entry, int *marked, char *err, unsigned errcap)   /* (roadmap 121) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    if (entry < 0) cJSON_AddBoolToObject(b, "last", 1); else cJSON_AddNumberToObject(b, "entry", entry);
    cJSON *o = get(e->self, "POST", "/api/bookmark", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    if (marked) *marked = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "marked"));
    cJSON_Delete(o);
    return 1;
}

static int h_bookmarks(Engine *e, int thread, EngBookmark *out, int max)
{
    char p[64];
    snprintf(p, sizeof p, "/api/thread?id=%d", thread);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "bookmarks")) {
        if (n >= max) break;
        const char *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "text"));
        out[n].entry = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "entry"));
        snprintf(out[n].text, sizeof out[n].text, "%s", tx && *tx ? tx : "(a message)");
        n++;
    }
    cJSON_Delete(o);
    return n;
}

static char *h_bookmark_text(Engine *e, int thread, int entry)
{
    char p[80];
    snprintf(p, sizeof p, "/api/bookmark?id=%d&entry=%d", thread, entry);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const char *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
    char *r = NULL;
    if (tx) { size_t n = strlen(tx) + 1; r = malloc(n); if (r) memcpy(r, tx, n); }
    cJSON_Delete(o);
    return r;
}

static int h_routing(Engine *e, const char *agent, int set, char *quick, unsigned qcap, char *deep, unsigned dcap, char *err, unsigned errcap)   /* (roadmap 134) */
{
    cJSON *o;
    if (set) {
        cJSON *b = cJSON_CreateObject();
        cJSON_AddStringToObject(b, "agent", agent);
        cJSON_AddStringToObject(b, "quick", quick ? quick : "");
        cJSON_AddStringToObject(b, "deep", deep ? deep : "");
        o = get(e->self, "POST", "/api/routing", b, NULL, err, errcap);
        cJSON_Delete(b);
    } else o = get(e->self, "GET", "/api/routing", NULL, NULL, err, errcap);
    if (!o) return 0;
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(o, "routing"), agent);
    const char *q = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "quick")), *d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "deep"));
    if (!set) { if (quick && qcap) snprintf(quick, qcap, "%s", q ? q : ""); if (deep && dcap) snprintf(deep, dcap, "%s", d ? d : ""); }
    cJSON_Delete(o);
    return 1;
}

static int h_proj_settings(Engine *e, int thread, int field, const char *value, EngProj *out, char *err, unsigned errcap)   /* (roadmap 135) */
{
    static const char *const k[4] = { "setup", "copy", "after_turn", "before_commit" };
    cJSON *o;
    if (field >= 0) {
        cJSON *b = cJSON_CreateObject();
        cJSON_AddNumberToObject(b, "id", thread);
        if (field < 4) cJSON_AddStringToObject(b, k[field], value ? value : "");
        else if (field == 4) cJSON_AddBoolToObject(b, "quiet", value && *value);
        else cJSON_AddStringToObject(b, field == 5 ? "webhook" : "budget", value && *value ? value : field == 5 ? "" : "0");   /* (roadmap 136) */
        o = get(e->self, "POST", "/api/project_settings", b, NULL, err, errcap);
        cJSON_Delete(b);
    } else {
        char p[80];
        snprintf(p, sizeof p, "/api/project_settings?id=%d", thread);
        o = get(e->self, "GET", p, NULL, NULL, err, errcap);
    }
    if (!o) return 0;
    if (out) {
        const char *pj = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "project"));
        snprintf(out->project, sizeof out->project, "%s", pj ? pj : "");
        for (int i = 0; i < 4; i++) { const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k[i])); snprintf(out->f[i], sizeof out->f[i], "%s", v ? v : ""); }
        out->quiet = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "quiet"));
        const char *wh = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "webhook")), *bu = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "budget"));
        snprintf(out->webhook, sizeof out->webhook, "%s", wh ? wh : "");
        snprintf(out->budget, sizeof out->budget, "%s", bu ? bu : "");
        out->spent_today = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "spent_today"));
        if (out->spent_today != out->spent_today) out->spent_today = 0;
    }
    cJSON_Delete(o);
    return 1;
}

static int h_history(Engine *e, EngPast *out, int max, char *err, unsigned errcap)   /* (roadmap 133) */
{
    cJSON *o = get(e->self, "GET", "/api/history", NULL, NULL, err, errcap);
    if (!o) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "messages")) {
        if (n >= max) break;
        const char *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "text")), *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "title"));
        const cJSON *th = cJSON_GetObjectItemCaseSensitive(x, "thread");
        out[n].thread = cJSON_IsNumber(th) ? th->valueint : 0;
        snprintf(out[n].text, sizeof out[n].text, "%s", tx ? tx : "");
        snprintf(out[n].title, sizeof out[n].title, "%s", ti ? ti : "");
        n++;
    }
    cJSON_Delete(o);
    return n;
}

static int h_thread_act(Engine *e, int thread, int what, int *other, char *err, unsigned errcap)   /* (roadmap 133) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON *o = get(e->self, "POST", what == 0 ? "/api/new_like" : "/api/walk", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    const cJSON *th = cJSON_GetObjectItemCaseSensitive(o, "thread");
    if (other) *other = cJSON_IsNumber(th) ? th->valueint : 0;
    cJSON_Delete(o);
    return 1;
}

static char *h_context_md(Engine *e, int thread, int draft, int *other, char *err, unsigned errcap)   /* (roadmap 132) */
{
    cJSON *o;
    if (draft) {
        cJSON *b = cJSON_CreateObject();
        cJSON_AddNumberToObject(b, "id", thread);
        cJSON_AddBoolToObject(b, "draft", 1);
        o = get(e->self, "POST", "/api/project_context", b, NULL, err, errcap);
        cJSON_Delete(b);
        const cJSON *th = cJSON_GetObjectItemCaseSensitive(o, "thread");
        if (other) *other = cJSON_IsNumber(th) ? th->valueint : 0;
        cJSON_Delete(o);
        return NULL;
    }
    char p[80];
    snprintf(p, sizeof p, "/api/project_context?id=%d", thread);
    o = get(e->self, "GET", p, NULL, NULL, err, errcap);
    if (!o) return NULL;
    const char *path = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "path")), *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text")),
               *len = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "length")), *cl = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "claude"));
    int ex = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "exists"));
    size_t cap = (tx ? strlen(tx) : 0) + 2000;
    char *md = malloc(cap);
    if (md) snprintf(md, cap, "# Project context\n\n*%s%s \xC2\xB7 %s \xC2\xB7 CLAUDE.md %s*\n\n%s%s",
                     path ? path : "", ex ? "" : " (not there yet: \"Have the agent draft AGENTS.md\" in Ctrl+K)", len ? len : "",
                     cl && !strcmp(cl, "imports") ? "imports it" : cl && !strcmp(cl, "own") ? "holds instructions of its own" : "isn't there",
                     ex ? "---\n\n" : "", tx ? tx : "");
    cJSON_Delete(o);
    return md;
}

static int h_crossreview(Engine *e, int thread, const char *agent, int back, int *other, char *err, unsigned errcap)   /* (roadmap 131) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    if (!back) cJSON_AddStringToObject(b, "agent", agent ? agent : "");
    cJSON *o = get(e->self, "POST", back ? "/api/crossreview/back" : "/api/crossreview", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    const cJSON *th = cJSON_GetObjectItemCaseSensitive(o, "thread");
    if (other) *other = cJSON_IsNumber(th) ? th->valueint : 0;
    cJSON_Delete(o);
    return 1;
}

static char *h_spending_csv(Engine *e, char *err, unsigned errcap)   /* (roadmap 130): the desktop's columns, from the server's rows */
{
    cJSON *o = get(e->self, "GET", "/api/spending", NULL, NULL, err, errcap);
    if (!o) return NULL;
    size_t cap = 4096, len = 0;
    char *b = malloc(cap);
    if (!b) { cJSON_Delete(o); return NULL; }
    len = (size_t)snprintf(b, cap, "date,agent,project,cost_usd,tokens\n");
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "rows")) {
        const char *d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "date")), *a = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "agent")), *p = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "project"));
        char proj[200], line[400];
        size_t q = 0;   /* the project as one CSV field */
        proj[q++] = '"';
        for (const char *c = p ? p : ""; *c && q < sizeof proj - 3; c++) { if (*c == '"') proj[q++] = '"'; proj[q++] = *c; }
        proj[q++] = '"';
        proj[q] = 0;
        int n = snprintf(line, sizeof line, "%.12s,%.40s,%s,%.4f,%.0f\n", d ? d : "", a ? a : "", proj, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "cost")), cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "tokens")));
        if (n < 0) continue;
        if (len + (size_t)n + 1 > cap) { while (len + (size_t)n + 1 > cap) cap *= 2; char *nb = realloc(b, cap); if (!nb) break; b = nb; }
        memcpy(b + len, line, (size_t)n + 1);
        len += (size_t)n;
    }
    cJSON_Delete(o);
    return b;
}

static char *h_doctor(Engine *e, char *err, unsigned errcap)   /* (roadmap 129) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON *o = get(e->self, "POST", "/api/doctor", b, NULL, err, errcap);
    cJSON_Delete(b);
    for (int i = 0; o && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "running")) && i < 150; i++) {
        cJSON_Delete(o);
        h_nap(600);
        o = get(e->self, "GET", "/api/doctor", NULL, NULL, err, errcap);
    }
    if (!o) return NULL;
    const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown"));
    char *r = NULL;
    if (md && !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "running"))) { size_t n = strlen(md) + 1; r = malloc(n); if (r) memcpy(r, md, n); }
    else if (err && errcap) snprintf(err, errcap, "The doctor is still checking: ask again in a moment.");
    cJSON_Delete(o);
    return r;
}

static int h_resend(Engine *e, int thread, const char *model, char *err, unsigned errcap)   /* (roadmap 128) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "model", model ? model : "");
    cJSON *o = get(e->self, "POST", "/api/resend", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_after(Engine *e, int thread, int after, const char *text, char *back, unsigned bcap, char *err, unsigned errcap)   /* (roadmap 127) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    if (after < 0) cJSON_AddBoolToObject(b, "cancel", 1);
    else { cJSON_AddNumberToObject(b, "after", after); cJSON_AddStringToObject(b, "text", text ? text : ""); }
    cJSON *o = get(e->self, "POST", "/api/after", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    const char *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
    if (back && bcap) snprintf(back, bcap, "%s", tx ? tx : "");
    cJSON_Delete(o);
    return 1;
}

static int h_procs(Engine *e, int thread, EngProc *out, int max, int n, char **output, char *err, unsigned errcap)   /* (roadmap 139) */
{
    char p[100];
    if (n > 0) snprintf(p, sizeof p, "/api/procs?id=%d&n=%d", thread, n);
    else snprintf(p, sizeof p, "/api/procs?id=%d", thread);
    if (output) *output = NULL;
    cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap);
    if (!o) return -1;
    int k = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "procs")) {
        if (k >= max) break;
        const char *c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "command"));
        out[k].n = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "n"));
        out[k].running = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "running"));
        const cJSON *cv = cJSON_GetObjectItemCaseSensitive(x, "code");
        out[k].code = cJSON_IsNumber(cv) ? cv->valueint : 0;
        out[k].seconds = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "seconds"));
        snprintf(out[k].command, sizeof out[k].command, "%s", c ? c : "");
        k++;
    }
    const char *op = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "output"));
    if (output && op) { size_t l = strlen(op) + 1; *output = malloc(l); if (*output) memcpy(*output, op, l); }
    cJSON_Delete(o);
    return k;
}

static int h_proc_start(Engine *e, int thread, const char *command, char *err, unsigned errcap)   /* (roadmap 139) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "command", command ? command : "");
    cJSON *o = get(e->self, "POST", "/api/procs", b, NULL, err, errcap);
    cJSON_Delete(b);
    int n = o ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "n")) : 0;
    cJSON_Delete(o);
    return n;
}

static int h_proc_act(Engine *e, int thread, int n, const char *act, char *err, unsigned errcap)   /* (roadmap 139) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddNumberToObject(b, "n", n);
    cJSON_AddStringToObject(b, "act", act);
    cJSON *o = get(e->self, "POST", "/api/procs/act", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static char *h_triage(Engine *e, int thread, char *err, unsigned errcap)   /* the thread's last ticket triage, as Markdown (roadmap 141) */
{
    char p[80];
    snprintf(p, sizeof p, "/api/loops/triage?id=%d", thread);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap);
    if (!o) return NULL;
    const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown")), *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "state"));
    int tk = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "tickets")), tr = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "triaged"));
    size_t cap = (md ? strlen(md) : 0) + 300;
    char *r = malloc(cap);
    if (r) snprintf(r, cap, "# Ticket triage\n\n*%d of %d tickets triaged \xC2\xB7 %s*\n\n%s\n", tr, tk, st ? st : "", md ? md : "");
    cJSON_Delete(o);
    return r;
}

static int h_triage_act(Engine *e, int thread, int what, const char *ids, char *err, unsigned errcap)   /* (roadmap 142) */
{
    cJSON *b = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(b, "tickets");
    cJSON_AddNumberToObject(b, "id", thread);
    while (ids && *ids == ' ') ids++;
    if (ids && !strcmp(ids, "all")) {   /* every result's id */
        char p[80];
        snprintf(p, sizeof p, "/api/loops/triage?id=%d", thread);
        cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap), *x;
        if (!o) { cJSON_Delete(b); return 0; }
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "results")) { const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "id")); if (id) cJSON_AddItemToArray(a, cJSON_CreateString(id)); }
        cJSON_Delete(o);
    } else {
        for (const char *q = ids ? ids : ""; *q; ) {   /* "12, 15 #T3": each id, without # */
            while (*q == ' ' || *q == ',' || *q == '#') q++;
            const char *s = q;
            while (*q && *q != ' ' && *q != ',') q++;
            if (q > s) { char one[32]; snprintf(one, sizeof one, "%.*s", (int)(q - s) < 31 ? (int)(q - s) : 31, s); cJSON_AddItemToArray(a, cJSON_CreateString(one)); }
        }
    }
    int n = cJSON_GetArraySize(a);
    cJSON *o = get(e->self, "POST", what == 0 ? "/api/loops/triage/fix" : "/api/loops/triage/label", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return n;
}

static int h_replay(Engine *e, int thread, EngStep **out, int *undo, char *err, unsigned errcap)   /* (roadmap 138) */
{
    char p[80];
    snprintf(p, sizeof p, "/api/replay?id=%d", thread);
    *out = NULL;
    cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap);
    if (!o) return -1;
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "steps"), *x;
    int n = cJSON_GetArraySize(a), k = 0;
    EngStep *v = n > 0 ? calloc((size_t)n, sizeof *v) : NULL;
    cJSON_ArrayForEach(x, a) {
        if (!v || k >= n) break;
        EngStep *s = &v[k++];
        const char *w = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "word")), *pa = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "path")),
                   *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "name")), *bo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "body")),
                   *la = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "lang")), *re = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "result")),
                   *ki = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "kind"));
        snprintf(s->word, sizeof s->word, "%s", w ? w : "Used");
        if (pa && *pa) snprintf(s->path, sizeof s->path, "%s", pa);
        else if (ki && !strcmp(ki, "command") && bo && *bo) { const char *nl = strchr(bo, '\n'); snprintf(s->path, sizeof s->path, "%.*s", (int)(nl ? nl - bo : (long)strlen(bo)) > 590 ? 590 : (int)(nl ? nl - bo : (long)strlen(bo)), bo); }
        else snprintf(s->path, sizeof s->path, "%s", nm ? nm : "");
        snprintf(s->lang, sizeof s->lang, "%s", la ? la : "");
        if (bo && *bo) { size_t l = strlen(bo) + 1; s->body = malloc(l); if (s->body) memcpy(s->body, bo, l); }
        if (re && *re) { size_t l = strlen(re) + 1; s->result = malloc(l); if (s->result) memcpy(s->result, re, l); }
        s->subagent = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "subagent"));
    }
    if (undo) *undo = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "undo"));
    cJSON_Delete(o);
    *out = v;
    return k;
}

static char *h_share_page(Engine *e, int thread, char *file, unsigned fcap)   /* (roadmap 137) */
{
    char p[80];
    snprintf(p, sizeof p, "/api/share_page?id=%d", thread);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const char *h = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "html")), *f = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "file"));
    char *r = NULL;
    if (h) { size_t n = strlen(h) + 1; r = malloc(n); if (r) memcpy(r, h, n); }
    if (file && fcap) snprintf(file, fcap, "%s", f ? f : "thread.html");
    cJSON_Delete(o);
    return r;
}

static char *h_export_md(Engine *e, int thread, char *file, unsigned fcap)   /* (roadmap 126) */
{
    char p[80];
    snprintf(p, sizeof p, "/api/export?id=%d", thread);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown")), *f = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "file"));
    char *r = NULL;
    if (md) { size_t n = strlen(md) + 1; r = malloc(n); if (r) memcpy(r, md, n); }
    if (file && fcap) snprintf(file, fcap, "%s", f ? f : "thread.md");
    cJSON_Delete(o);
    return r;
}

static int h_overview(Engine *e, EngOvRow *out, int max, char *err, unsigned errcap)   /* (roadmap 125): asked again until it's looked */
{
    cJSON *r = NULL;
    for (int i = 0; i < 60; i++) {
        r = get(e->self, "GET", i == 0 ? "/api/overview?refresh=1" : "/api/overview", NULL, NULL, err, errcap);
        if (!r) return -1;
        if (!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "scanning"))) break;
        cJSON_Delete(r);
        r = NULL;
        h_nap(500);
    }
    if (!r) { if (err && errcap) snprintf(err, errcap, "The server is still looking at your projects."); return -1; }
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(r, "rows")) {
        if (n >= max) break;
        EngOvRow *o = &out[n++];
        memset(o, 0, sizeof *o);
        const char *v;
        const cJSON *k;
        if ((k = cJSON_GetObjectItemCaseSensitive(x, "thread")) && cJSON_IsNumber(k)) o->thread = k->valueint;
        o->busy = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "busy"));
        if ((k = cJSON_GetObjectItemCaseSensitive(x, "files")) && cJSON_IsNumber(k)) o->files = k->valueint;
        if ((k = cJSON_GetObjectItemCaseSensitive(x, "added")) && cJSON_IsNumber(k)) o->add = k->valueint;
        if ((k = cJSON_GetObjectItemCaseSensitive(x, "removed")) && cJSON_IsNumber(k)) o->del = k->valueint;
        if ((k = cJSON_GetObjectItemCaseSensitive(x, "spec_done")) && cJSON_IsNumber(k)) o->spec_done = k->valueint;
        if ((k = cJSON_GetObjectItemCaseSensitive(x, "spec_total")) && cJSON_IsNumber(k)) o->spec_total = k->valueint;
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "title")))) snprintf(o->title, sizeof o->title, "%s", v);
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "folder")))) snprintf(o->folder, sizeof o->folder, "%s", v);
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "branch")))) snprintf(o->branch, sizeof o->branch, "%s", v);
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "ci")))) snprintf(o->ci, sizeof o->ci, "%s", v);
    }
    cJSON_Delete(r);
    return n;
}

static int h_search(Engine *e, const char *q, EngHit *out, int max, char *err, unsigned errcap)   /* (roadmap 124) */
{
    char path[700], enc[600];
    size_t o = 0;
    for (const unsigned char *c = (const unsigned char *)q; *c && o + 4 < sizeof enc; c++) {
        if (isalnum(*c) || *c == '-' || *c == '_' || *c == '.' || *c == '~') enc[o++] = (char)*c;
        else { snprintf(enc + o, 4, "%%%02X", *c); o += 3; }
    }
    enc[o] = 0;
    snprintf(path, sizeof path, "/api/search?q=%s", enc);
    cJSON *r = get(e->self, "GET", path, NULL, NULL, err, errcap);
    if (!r) return -1;
    int n = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(r, "threads")) {
        if (n >= max) break;
        const char *t = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "title")), *sn = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "snippet"));
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(x, "id"), *h = cJSON_GetObjectItemCaseSensitive(x, "hits");
        out[n].id = cJSON_IsNumber(id) ? id->valueint : 0;
        out[n].hits = cJSON_IsNumber(h) ? h->valueint : 0;
        snprintf(out[n].title, sizeof out[n].title, "%s", t ? t : "");
        snprintf(out[n].snippet, sizeof out[n].snippet, "%s", sn ? sn : "");
        n++;
    }
    cJSON_Delete(r);
    return n;
}

static char *h_away(Engine *e, int *nothing)   /* (roadmap 123) */
{
    cJSON *o = get(e->self, "GET", "/api/away?again=1", NULL, NULL, NULL, 0);
    const char *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown"));
    char *r = NULL;
    if (tx) { size_t n = strlen(tx) + 1; r = malloc(n); if (r) memcpy(r, tx, n); }
    if (nothing) *nothing = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "nothing"));
    cJSON_Delete(o);
    return r;
}

static int h_prompts_save(Engine *e, int thread, const char *name, char *saved, unsigned scap, char *err, unsigned errcap)   /* (roadmap 120) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "name", name ? name : "");
    cJSON *o = get(e->self, "POST", "/api/prompts/save", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    const char *n = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "name"));
    if (saved && scap) snprintf(saved, scap, "%s", n ? n : "");
    cJSON_Delete(o);
    return 1;
}

static int h_notes(Engine *e, int thread, char rules[][400], int max, char *err, unsigned errcap)   /* (roadmap 118) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON *o = get(e->self, "POST", "/api/notes", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return -1;
    cJSON_Delete(o);
    char path[64];
    snprintf(path, sizeof path, "/api/notes?id=%d", thread);
    for (int i = 0; i < 120; i++) {   /* (the helper: about a minute at most) */
        h_nap(500);
        o = get(e->self, "GET", path, NULL, NULL, err, errcap);
        if (!o) return -1;
        const char *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "state"));
        if (st && !strcmp(st, "working")) { cJSON_Delete(o); continue; }
        int n = 0;
        const cJSON *x;
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "rules")) if (n < max && cJSON_IsString(x)) snprintf(rules[n++], 400, "%s", x->valuestring);
        if (st && !strcmp(st, "failed") && err && errcap) snprintf(err, errcap, "The helper couldn't answer.");
        int failed = !st || strcmp(st, "done");
        cJSON_Delete(o);
        return failed ? -1 : n;
    }
    if (err && errcap) snprintf(err, errcap, "The helper didn't answer.");
    return -1;
}

static int h_notes_keep(Engine *e, int thread, const char *rule, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "rule", rule);
    cJSON *o = get(e->self, "POST", "/api/notes/keep", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_linear(Engine *e, const char *key, char *name, unsigned ncap, char *err, unsigned errcap)   /* (roadmap 116) 1 connected, 0 not, -1 couldn't ask */
{
    if (name && ncap) name[0] = 0;
    if (key) {
        cJSON *b = cJSON_CreateObject();
        cJSON_AddStringToObject(b, "key", key);
        cJSON *o = get(e->self, "POST", "/api/linear", b, NULL, err, errcap);
        cJSON_Delete(b);
        if (!o) return -1;
        cJSON_Delete(o);
    }
    for (int i = 0; i < 60; i++) {   /* (Linear's answer: about 30 seconds at most) */
        cJSON *o = get(e->self, "GET", "/api/linear", NULL, NULL, err, errcap);
        if (!o) return -1;
        int checking = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "checking")), con = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "connected"));
        const char *n = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "name")), *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "error"));
        if (!checking) {
            if (name && ncap && n) snprintf(name, ncap, "%s", n);
            if (er && err && errcap) snprintf(err, errcap, "%s", er);
            cJSON_Delete(o);
            return con;
        }
        cJSON_Delete(o);
        h_nap(500);
    }
    if (err && errcap) snprintf(err, errcap, "Linear didn't answer.");
    return -1;
}

static int h_linear_issues(Engine *e, EngIssue *out, int max, char *err, unsigned errcap)
{
    for (int i = 0; i < 60; i++) {
        cJSON *o = get(e->self, "GET", i ? "/api/linear/issues" : "/api/linear/issues?refresh=1", NULL, NULL, err, errcap);
        if (!o) return -1;
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "asking"))) { cJSON_Delete(o); h_nap(500); continue; }
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "error"));
        const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "issues"), *x;
        if (!cJSON_IsArray(a)) { if (err && errcap) snprintf(err, errcap, "%s", er && *er ? er : "Linear didn't answer."); cJSON_Delete(o); return -1; }
        int n = 0;
        cJSON_ArrayForEach(x, a) {
            if (n >= max) break;
            const char *s;
            memset(&out[n], 0, sizeof out[n]);
            if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "identifier")))) snprintf(out[n].ident, sizeof out[n].ident, "%s", s);
            if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "title")))) snprintf(out[n].title, sizeof out[n].title, "%s", s);
            if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "state")))) snprintf(out[n].state, sizeof out[n].state, "%s", s);
            n++;
        }
        cJSON_Delete(o);
        return n;
    }
    if (err && errcap) snprintf(err, errcap, "Linear didn't answer.");
    return -1;
}

static int h_linear_spec(Engine *e, int thread, int what, const char *arg, char *err, unsigned errcap)   /* (roadmap 122) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    if (what == 0 || what == 3) cJSON_AddStringToObject(b, "team", arg ? arg : "");
    if (what == 1 || what == 4) cJSON_AddStringToObject(b, "issue", arg ? arg : "");
    static const char *const path[5] = { "/api/linear/spec_send", "/api/linear/spec_add", "/api/linear/done", "/api/linear/gh2lin", "/api/linear/lin2gh" };   /* (3, 4: roadmap 140) */
    cJSON *o = get(e->self, "POST", path[what >= 0 && what < 5 ? what : 2], b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}
static int h_linear_import(Engine *e, const char *folder, const char *team, char *said, unsigned scap, char *err, unsigned errcap)   /* (roadmap 119) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "folder", folder);
    if (team && *team) cJSON_AddStringToObject(b, "team", team);
    cJSON *o = get(e->self, "POST", "/api/linear/import", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    for (int i = 0; i < 60; i++) {
        h_nap(500);
        o = get(e->self, "GET", "/api/linear", NULL, NULL, err, errcap);
        if (!o) return 0;
        int busy = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "importing"));
        const char *w = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "imported"));
        if (!busy) { if (said && scap) snprintf(said, scap, "%s", w ? w : ""); cJSON_Delete(o); return 1; }
        cJSON_Delete(o);
    }
    if (err && errcap) snprintf(err, errcap, "Linear didn't answer.");
    return 0;
}

static int h_linear_start(Engine *e, const char *issue, const char *folder, const char *agent, int *thread, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "issue", issue);
    cJSON_AddStringToObject(b, "folder", folder);
    if (agent && *agent) cJSON_AddStringToObject(b, "agent", agent);
    cJSON *o = get(e->self, "POST", "/api/linear/start", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    if (thread) *thread = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "thread"));
    cJSON_Delete(o);
    return 1;
}

static int h_notify(Engine *e, const char *set, EngNotify *n, char *err, unsigned errcap)   /* (roadmap 115) */
{
    cJSON *b = set ? cJSON_Parse(set) : NULL;
    cJSON *o = get(e->self, set ? "POST" : "GET", "/api/notify", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    memset(n, 0, sizeof *n);
    const char *s;
#define NS(k, f) if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)))) snprintf(n->f, sizeof n->f, "%s", s)
    NS("service", service); NS("ntfy", ntfy); NS("telegram_chat", chat); NS("quiet", quiet);
#undef NS
    n->token_set = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "telegram_token_set"));
    n->needs = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "needs")); n->finished = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "finished"));
    n->failed = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "failed")); n->autos = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "automations"));
    n->quiet_urgent = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "quiet_urgent"));   /* (roadmap 117) */
    { double h = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "held")); n->held = h == h && h > 0 ? (int)h : 0; }
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(o, "test");
    if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "state")))) snprintf(n->test_state, sizeof n->test_state, "%s", s);
    if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "said")))) snprintf(n->test_said, sizeof n->test_said, "%s", s);
    cJSON_Delete(o);
    return 1;
}

static int h_notify_test(Engine *e, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON *o = get(e->self, "POST", "/api/notify/test", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_auto_do(Engine *e, const char *name, const char *act, int *thread, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "name", name);
    if (strcmp(act, "run")) cJSON_AddBoolToObject(b, "on", !strcmp(act, "on"));
    cJSON *o = get(e->self, "POST", strcmp(act, "run") ? "/api/automations/enable" : "/api/automations/run", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    if (thread && !strcmp(act, "run")) *thread = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "thread"));
    cJSON_Delete(o);
    return 1;
}

static int h_tests(Engine *e, int thread, const char *set, char *cmd, unsigned cmdcap, char *guess, unsigned gcap, char *err, unsigned errcap)   /* (roadmap 113) */
{
    cJSON *b = NULL, *o;
    char p[64];
    if (set) {
        b = cJSON_CreateObject();
        cJSON_AddNumberToObject(b, "id", thread);
        cJSON_AddStringToObject(b, "command", set);
        o = get(e->self, "POST", "/api/tests", b, NULL, err, errcap);
        cJSON_Delete(b);
    } else {
        snprintf(p, sizeof p, "/api/tests?id=%d", thread);
        o = get(e->self, "GET", p, NULL, NULL, err, errcap);
    }
    if (!o) return 0;
    const char *c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "command")), *g = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "guess"));
    if (cmd && cmdcap) snprintf(cmd, cmdcap, "%s", c ? c : "");
    if (guess && gcap) snprintf(guess, gcap, "%s", g ? g : "");
    cJSON_Delete(o);
    return 1;
}

static int h_budget(Engine *e, int thread, double set, double *limit, double *spent, char *err, unsigned errcap)   /* (roadmap 108) */
{
    if (set >= 0) {
        cJSON *b = cJSON_CreateObject();
        cJSON_AddNumberToObject(b, "id", thread);
        cJSON_AddNumberToObject(b, "budget", set);
        cJSON *o = get(e->self, "POST", "/api/thread/budget", b, NULL, err, errcap);
        cJSON_Delete(b);
        if (!o) return 0;
        cJSON_Delete(o);
    }
    char p[64];
    snprintf(p, sizeof p, "/api/thread?id=%d", thread);
    cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap);
    if (!o) return 0;
    if (limit) *limit = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "budget"));
    if (limit && *limit != *limit) *limit = 0;
    if (spent) *spent = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "spent"));
    if (spent && *spent != *spent) *spent = 0;
    cJSON_Delete(o);
    return 1;
}

static int h_ci(Engine *e, int thread, int fix, char *err, unsigned errcap)   /* (roadmap 105) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON *o = get(e->self, "POST", fix ? "/api/ci/fix" : "/api/ci", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_cd_trust(Engine *e, int thread, char *err, unsigned errcap)   /* (roadmap 97): the folder Claude Code asked to be trusted in */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddTrueToObject(b, "trust");
    cJSON *o = get(e->self, "POST", "/api/cwd", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_set_mode(Engine *e, int thread, const char *mode, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "mode", mode);
    cJSON *o = get(e->self, "POST", "/api/thread/mode", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static char *h_doc(Engine *e, const char *path, int id)   /* asked, then its answer a moment later (roadmap 62b; 65b) */
{
    char p[96];
    snprintf(p, sizeof p, "%s?id=%d", path, id);
    char *r = NULL;
    for (int tries = 0; tries < 16 && !r; tries++) {
        cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
        if (!o) break;
        const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown"));
        if (md) { size_t L = strlen(md); r = malloc(L + 1); if (r) memcpy(r, md, L + 1); }
        cJSON_Delete(o);
        if (!r) { struct timespec ts = { 0, 250 * 1000000 }; nanosleep(&ts, NULL); }
    }
    return r;
}

static int h_kept_rules(Engine *e, int thread, EngRule *out, int max, int *session_only, char *err, unsigned errcap)   /* (roadmap 83b): asked, then its answer */
{
    char p[96];
    snprintf(p, sizeof p, "/api/permissions?id=%d", thread);
    if (session_only) *session_only = 0;
    for (int tries = 0; tries < 16; tries++) {
        cJSON *o = get(e->self, "GET", p, NULL, NULL, err, errcap);
        if (!o) return -1;
        const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "markdown"));
        const cJSON *rules = cJSON_GetObjectItemCaseSensitive(o, "rules"), *x;
        if (md && !cJSON_IsArray(rules)) { snprintf(err, errcap, "%s", strncmp(md, "**", 2) ? md : "Only Claude Code keeps rules in its settings files."); cJSON_Delete(o); return -1; }
        if (md) {
            int n = 0;
            cJSON_ArrayForEach(x, rules) {
                if (n >= max) break;
                const char *v[4] = { cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "behavior")), cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "source")),
                                     cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "rule")), cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "where")) };
                snprintf(out[n].behavior, sizeof out[n].behavior, "%s", v[0] ? v[0] : "");
                snprintf(out[n].source, sizeof out[n].source, "%s", v[1] ? v[1] : "");
                snprintf(out[n].rule, sizeof out[n].rule, "%s", v[2] ? v[2] : "");
                snprintf(out[n].where, sizeof out[n].where, "%s", v[3] ? v[3] : "");
                n++;
            }
            if (session_only) *session_only = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "session_only"));
            cJSON_Delete(o);
            return n;
        }
        cJSON_Delete(o);
        struct timespec ts = { 0, 250 * 1000000 };
        nanosleep(&ts, NULL);
    }
    snprintf(err, errcap, "Claude Code didn't say which rules it keeps in time: try again.");
    return -1;
}

static int h_rule_forget(Engine *e, int thread, const EngRule *r, char *file, unsigned filecap, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "behavior", r->behavior);
    cJSON_AddStringToObject(b, "source", r->source);
    cJSON_AddStringToObject(b, "rule", r->rule);
    cJSON *o = get(e->self, "POST", "/api/permissions/forget", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    const char *f = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "file"));
    snprintf(file, filecap, "%s", f ? f : "");
    cJSON_Delete(o);
    return 1;
}

static char *h_hooks(Engine *e, int id) { return h_doc(e, "/api/hooks", id); }   /* (roadmap 62b) */
static char *h_perms(Engine *e, int id) { return h_doc(e, "/api/permissions", id); }   /* (roadmap 65b) */
static char *h_insights(Engine *e, int id) { return h_doc(e, "/api/insights", id); }   /* (roadmap 110) */

static int h_plans(Engine *e, char *out, unsigned cap, int *asking)   /* (roadmap 58b) */
{
    cJSON *o = get(e->self, "GET", "/api/plans", NULL, NULL, NULL, 0);
    if (!o) return 0;
    size_t n = 0;
    out[0] = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "plans")) {
        const char *w = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "words"));
        if (w && n < cap) n += (size_t)snprintf(out + n, cap - n, "%s%s", n ? "\n" : "", w);
    }
    if (asking) *asking = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "asking"));
    cJSON_Delete(o);
    return 1;
}

static int h_task_output(Engine *e, int thread, const char *task, char *err, unsigned errcap)   /* (roadmap 60b) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "task", task);
    cJSON *o = get(e->self, "POST", "/api/task_output", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_task_output_get(Engine *e, int thread, EngTaskOut *out, char *err, unsigned errcap)
{
    char path[64];
    snprintf(path, sizeof path, "/api/thread?id=%d", thread);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, err, errcap);
    if (!o) return 0;
    memset(out, 0, sizeof *out);
    const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, "task_output"), *n;
    int have = cJSON_IsObject(x);
    if (have) {
        const char *v;
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "task")))) snprintf(out->task, sizeof out->task, "%s", v);
        out->ok = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "ok"));
        out->truncated = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "truncated"));
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, out->ok ? "output" : "error")))) snprintf(out->text, sizeof out->text, "%s", v);
        if (cJSON_IsNumber(n = cJSON_GetObjectItemCaseSensitive(x, "total_bytes"))) out->total = (long long)n->valuedouble;
        if (cJSON_IsNumber(n = cJSON_GetObjectItemCaseSensitive(x, "seq"))) out->seq = (int)n->valuedouble;
        const cJSON *tk;
        cJSON_ArrayForEach(tk, cJSON_GetObjectItemCaseSensitive(o, "tasks")) { const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(tk, "id")); if (id && !strcmp(id, out->task)) out->running = 1; }
    }
    cJSON_Delete(o);
    return have;
}

static int h_mcp_fix(Engine *e, int thread, const char *server, const char *what, const char *url, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", thread);
    cJSON_AddStringToObject(b, "server", server);
    cJSON_AddStringToObject(b, "what", what);
    if (url) cJSON_AddStringToObject(b, "url", url);
    cJSON *o = get(e->self, "POST", "/api/mcp_fix", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!o) return 0;
    cJSON_Delete(o);
    return 1;
}

static int h_signin(Engine *e, const char *agent, const char *code, EngSignin *out, char *err, unsigned errcap)   /* (roadmap 52b) */
{
    cJSON *in = NULL;
    if (agent || code) { in = cJSON_CreateObject(); cJSON_AddStringToObject(in, agent ? "agent" : "code", agent ? agent : code); }
    cJSON *o = get(e->self, agent || code ? "POST" : "GET", code && !agent ? "/api/signin/code" : "/api/signin", in, NULL, err, errcap);
    cJSON_Delete(in);
    if (!o) return 0;
    memset(out, 0, sizeof *out);
    const char *k[] = { "state", "agent", "url", "code", "words" };
    char *d[] = { out->state, out->agent, out->url, out->code, out->words };
    size_t c[] = { sizeof out->state, sizeof out->agent, sizeof out->url, sizeof out->code, sizeof out->words };
    for (int i = 0; i < 5; i++) { const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k[i])); snprintf(d[i], c[i], "%s", v ? v : ""); }
    out->needs_code = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "needs_code"));
    cJSON_Delete(o);
    return 1;
}

static void tx_folder_q(char *out, size_t cap, const char *folder)   /* ?folder=..., escaped */
{
    size_t k = (size_t)snprintf(out, cap, "/api/trace_export");
    if (!folder || !*folder) return;
    k += (size_t)snprintf(out + k, cap - k, "?folder=");
    for (const unsigned char *c = (const unsigned char *)folder; *c && k + 4 < cap; c++)
        k += isalnum(*c) || strchr("-_.~/", *c) ? (size_t)snprintf(out + k, cap - k, "%c", *c) : (size_t)snprintf(out + k, cap - k, "%%%02X", *c);
}

static int h_trace_export_get(Engine *e, const char *folder, EngTraceExport *x)
{
    char path[2200];
    tx_folder_q(path, sizeof path, folder);
    memset(x, 0, sizeof *x);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, NULL, 0);
    if (!o || cJSON_GetObjectItemCaseSensitive(o, "error")) { cJSON_Delete(o); return 0; }
    cpy(x->where, sizeof x->where, o, "where");
    cpy(x->status, sizeof x->status, o, "status");
    x->own = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "own"));
    x->sent = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "sent"));
    x->pending = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "pending"));
    x->keys_refused = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "keys_refused"));
    cJSON_Delete(o);
    return 1;
}

static int h_trace_export_set(Engine *e, const char *folder, const EngTxSet *t, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    if (folder && *folder) cJSON_AddStringToObject(b, "folder", folder);
    if (t->inherit) cJSON_AddBoolToObject(b, "inherit", 1);
    const char *k[] = { "kind", "region", "url", "public_key", "project", "headers", "key", "key_env" };
    const char *v[] = { t->kind, t->region, t->url, t->public_key, t->project, t->headers, t->key, t->key_env };
    for (int i = 0; i < 8; i++) if (v[i] && *v[i]) cJSON_AddStringToObject(b, k[i], v[i]);
    return post_ok(e, "/api/trace_export", b, err, errcap, NULL);
}

static int h_trace_export_test(Engine *e, const char *folder, char *msg, unsigned cap)
{
    cJSON *b = cJSON_CreateObject(), *o = NULL;
    if (folder && *folder) cJSON_AddStringToObject(b, "folder", folder);
    if (!post_ok(e, "/api/trace_export/test", b, msg, cap, &o)) return 0;
    cpy(msg, cap, o, "message");
    int ok = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "ok"));
    cJSON_Delete(o);
    return ok;
}

static void q_add(char *o, size_t *k, size_t cap, const char *name, const char *v)   /* &name=v, escaped */
{
    if (!v || !*v || *k + 8 >= cap) return;
    *k += (size_t)snprintf(o + *k, cap - *k, "&%s=", name);
    for (const unsigned char *c = (const unsigned char *)v; *c && *k + 4 < cap; c++)
        *k += isalnum(*c) || strchr("-_.~/", *c) ? (size_t)snprintf(o + *k, cap - *k, "%c", *c) : (size_t)snprintf(o + *k, cap - *k, "%%%02X", *c);
}

static const char *tv_base(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, '\\'); const char *c = a > b ? a : b; return c ? c + 1 : p; }
static void tv_dur(double ms, char *o, size_t cap) { if (ms < 1000) snprintf(o, cap, "%.0f ms", ms); else if (ms < 60000) snprintf(o, cap, "%.1f s", ms / 1000); else snprintf(o, cap, "%.0f min %.0f s", (double)(long long)(ms / 60000), (double)((long long)ms % 60000 / 1000)); }
static void tv_tok(double n, char *o, size_t cap) { if (n < 1000) snprintf(o, cap, "%.0f", n); else if (n < 1e6) snprintf(o, cap, "%.1fk", n / 1000); else snprintf(o, cap, "%.1fM", n / 1e6); }

static int h_trace_view(Engine *e, const char *agent, const char *project, const char *day, int failed, EngTvList *out)
{
    char path[2400];
    size_t k = (size_t)snprintf(path, sizeof path, "/api/trace_view?limit=500");
    q_add(path, &k, sizeof path, "agent", agent);
    q_add(path, &k, sizeof path, "project", project);
    q_add(path, &k, sizeof path, "day", day);
    if (failed) q_add(path, &k, sizeof path, "failed", "1");
    memset(out, 0, sizeof *out);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, NULL, 0), *x;
    if (!o || cJSON_GetObjectItemCaseSensitive(o, "error")) { cJSON_Delete(o); return -1; }
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "turns");
    int n = cJSON_GetArraySize(a);
    out->t = calloc((size_t)(n ? n : 1), sizeof *out->t);
    cJSON_ArrayForEach(x, a) {
        EngTvTurn *t = &out->t[out->n++];
        cpy(t->trace_id, sizeof t->trace_id, x, "trace_id");
        cpy(t->day, sizeof t->day, x, "day");
        t->failed = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "failed"));
        time_t secs = (time_t)(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "start_ms")) / 1000);
        struct tm *tm = localtime(&secs);
        char when[24] = "", d[32], in[16], ou[16], tk[48] = "", c[24] = "", f[260] = "";
        if (tm) strftime(when, sizeof when, "%d %b %H:%M", tm);
        tv_dur(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "dur_ms")), d, sizeof d);
        const cJSON *ti = cJSON_GetObjectItemCaseSensitive(x, "in_tokens"), *to = cJSON_GetObjectItemCaseSensitive(x, "out_tokens"), *tt = cJSON_GetObjectItemCaseSensitive(x, "total_tokens");
        if (ti || to) { tv_tok(cJSON_GetNumberValue(ti), in, sizeof in); tv_tok(cJSON_GetNumberValue(to), ou, sizeof ou); snprintf(tk, sizeof tk, "  %s in / %s out", in, ou); }
        else if (tt) { tv_tok(cJSON_GetNumberValue(tt), in, sizeof in); snprintf(tk, sizeof tk, "  %s tokens", in); }
        double cost = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "cost"));
        if (cost > 0) snprintf(c, sizeof c, "  $%.4f", cost);
        int ns = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "nsteps")), fs = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "failed_steps"));
        if (t->failed) snprintf(f, sizeof f, "  failed: %.200s", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "error")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "error")) : "error");
        else if (fs) snprintf(f, sizeof f, "  %d step%s failed", fs, fs == 1 ? "" : "s");
        const char *ag = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "agent")), *pj = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "project"));
        snprintf(t->line, sizeof t->line, "%s  %-8.8s  %-16.16s  %8s%s%s  %d step%s%s", when, ag ? ag : "", pj ? tv_base(pj) : "", d, tk, c, ns, ns == 1 ? "" : "s", f);
    }
    const cJSON *tt = cJSON_GetObjectItemCaseSensitive(o, "totals");
    char d[32], in[16], ou[16];
    tv_dur(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(tt, "dur_ms")), d, sizeof d);
    tv_tok(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(tt, "in_tokens")), in, sizeof in);
    tv_tok(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(tt, "out_tokens")), ou, sizeof ou);
    snprintf(out->totals, sizeof out->totals, "%d turns, %d failed  \xC2\xB7  %d steps  \xC2\xB7  %s  \xC2\xB7  %s in / %s out  \xC2\xB7  $%.4f%s",
             (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(tt, "turns")), (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(tt, "failed")),
             (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(tt, "steps")), d, in, ou, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(tt, "cost")),
             cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "more")) ? "  (the newest 500)" : "");
    const cJSON *fa = cJSON_GetObjectItemCaseSensitive(o, "facets");
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(fa, "agents")) if (cJSON_IsString(x) && out->nagents < 32) snprintf(out->agents[out->nagents++], 32, "%s", x->valuestring);
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(fa, "projects")) if (cJSON_IsString(x) && out->nprojects < 32) snprintf(out->projects[out->nprojects++], 400, "%s", x->valuestring);
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(fa, "days")) if (cJSON_IsString(x) && out->ndays < 30) snprintf(out->days[out->ndays++], 11, "%.10s", x->valuestring);
    cJSON_Delete(o);
    return out->n;
}

static char *h_trace_turn(Engine *e, const char *trace_id, const char *day)
{
    char path[300];
    size_t k = (size_t)snprintf(path, sizeof path, "/api/trace_view/turn?x=1");
    q_add(path, &k, sizeof path, "trace", trace_id);
    q_add(path, &k, sizeof path, "day", day);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, NULL, 0);
    const char *tl = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "timeline"));
    if (!tl) { cJSON_Delete(o); return NULL; }
    const char *in = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "input")), *ou = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "output"));
    size_t cap = strlen(tl) + (in ? strlen(in) : 0) + (ou ? strlen(ou) : 0) + 200;
    char *md = malloc(cap);
    snprintf(md, cap, "```\n%s```\n%s%s%s%s", tl, in ? "\n**Prompt**\n\n" : "", in ? in : "", ou ? "\n\n**Reply**\n\n" : "", ou ? ou : "");
    cJSON_Delete(o);
    return md;
}

static int h_trace_local(Engine *e, EngTool *out, int max)
{
    cJSON *o = get(e->self, "GET", "/api/trace_local", NULL, NULL, NULL, 0), *x;
    int n = 0;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "tools")) {
        if (n >= max) break;
        EngTool *t = &out[n++];
        cpy(t->id, sizeof t->id, x, "id");
        cpy(t->name, sizeof t->name, x, "name");
        cpy(t->base, sizeof t->base, x, "base");
        cpy(t->guide, sizeof t->guide, x, "guide");
        t->keys = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "keys"));
    }
    cJSON_Delete(o);
    return n;
}

static int h_trace_local_act(Engine *e, const char *action, const char *tool, const char *url, const char *public_key, const char *key, const char *key_env, char *msg, unsigned cap)
{
    cJSON *b = cJSON_CreateObject(), *o = NULL;
    const char *k[] = { "tool", "url", "public_key", "key", "key_env" }, *v[] = { tool, url, public_key, key, key_env };
    for (int i = 0; i < 5; i++) if (v[i] && *v[i]) cJSON_AddStringToObject(b, k[i], v[i]);
    char path[80];
    snprintf(path, sizeof path, "/api/trace_local/%s", action);
    if (!post_ok(e, path, b, msg, cap, &o)) return 0;
    cpy(msg, cap, o, "message");
    int ok = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, !strcmp(action, "use") ? "running" : "ok"));
    cJSON_Delete(o);
    return ok;
}

static int h_plain_get(Engine *e, int id, char *thread, char *project, char *level, unsigned cap)
{
    char path[80];
    snprintf(path, sizeof path, "/api/plain?id=%d", id);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, NULL, 0);
    if (!o || cJSON_GetObjectItemCaseSensitive(o, "error")) { cJSON_Delete(o); return 0; }
    cpy(thread, cap, o, "thread");
    cpy(project, cap, o, "project");
    cpy(level, cap, o, "level");
    cJSON_Delete(o);
    return 1;
}

static int h_plain_set(Engine *e, int id, const char *level, int project, char *msg, unsigned cap)
{
    cJSON *b = cJSON_CreateObject(), *o = NULL;
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "level", level);
    if (project) cJSON_AddStringToObject(b, "scope", "project");
    if (!post_ok(e, "/api/plain", b, msg, cap, &o)) return 0;
    cpy(msg, cap, o, "message");
    cJSON_Delete(o);
    return 1;
}

static int h_rewrite(Engine *e, const char *api, int id, const char *text, char *err, unsigned cap)   /* a helper rewrites what you typed */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "text", text);
    return post_ok(e, api, b, err, cap, NULL);
}

static int h_rewritten(Engine *e, const char *api, int id, char **text);
static int h_plain_tighten(Engine *e, int id, const char *text, char *err, unsigned cap) { return h_rewrite(e, "/api/plain/tighten", id, text, err, cap); }
static int h_plain_tightened(Engine *e, int id, char **text) { return h_rewritten(e, "/api/plain/tighten", id, text); }
static int h_sharpen(Engine *e, int id, const char *text, char *err, unsigned cap) { return h_rewrite(e, "/api/sharpen", id, text, err, cap); }   /* roadmap 112 */
static int h_sharpened(Engine *e, int id, char **text) { return h_rewritten(e, "/api/sharpen", id, text); }

static int h_rewritten(Engine *e, const char *api, int id, char **text)
{
    char path[80];
    snprintf(path, sizeof path, "%s?id=%d", api, id);
    *text = NULL;
    cJSON *o = get(e->self, "GET", path, NULL, NULL, NULL, 0);
    const char *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "state")), *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
    int r = !st ? 0 : !strcmp(st, "working") ? 1 : !strcmp(st, "done") ? 2 : !strcmp(st, "failed") ? 3 : 0;
    if (r == 2 && tx) { size_t n = strlen(tx) + 1; *text = malloc(n); memcpy(*text, tx, n); }
    cJSON_Delete(o);
    return r;
}

static char *h_plain_check(Engine *e, int id)
{
    char path[80];
    snprintf(path, sizeof path, "/api/plain/check?id=%d", id);
    cJSON *o = get(e->self, "GET", path, NULL, NULL, NULL, 0);
    const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "report"));
    char *r = NULL;
    if (md) { size_t n = strlen(md) + 1; r = malloc(n); memcpy(r, md, n); }
    cJSON_Delete(o);
    return r;
}

static int h_plain_settings(Engine *e, int handback, int *now, char *err, unsigned cap)
{
    cJSON *b = NULL, *o;
    if (handback >= 0) { b = cJSON_CreateObject(); cJSON_AddBoolToObject(b, "handback", handback); }
    o = get(e->self, b ? "POST" : "GET", "/api/plain/settings", b, NULL, err, cap);
    cJSON_Delete(b);
    if (!o) return 0;
    *now = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "handback"));
    cJSON_Delete(o);
    return 1;
}

static int h_plain_trial_start(Engine *e, int id, const char *text, const char *level, char *err, unsigned cap)
{
    cJSON *b = cJSON_CreateObject(), *o = NULL;
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "text", text);
    cJSON_AddStringToObject(b, "level", level);
    if (!post_ok(e, "/api/plain/trial", b, err, cap, &o)) return 0;
    int n = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "trial"));
    cJSON_Delete(o);
    return n;
}

static int h_review_gate(Engine *e, int id, int on, char *state, unsigned statecap, char **findings, char *err, unsigned cap)
{
    cJSON *b = NULL, *o = NULL;
    char path[60];
    if (findings) *findings = NULL;
    if (state && statecap) state[0] = 0;
    if (on >= 0) {
        b = cJSON_CreateObject();
        cJSON_AddNumberToObject(b, "id", id);
        cJSON_AddBoolToObject(b, "on", on);
        if (!post_ok(e, "/api/review_gate", b, err, cap, &o)) return -1;
    } else {
        snprintf(path, sizeof path, "/api/review_gate?id=%d", id);
        o = get(e->self, "GET", path, NULL, NULL, err, cap);
        if (!o) return -1;
    }
    const char *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "state")), *f = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "findings"));
    if (state && statecap) snprintf(state, statecap, "%s", st ? st : "none");
    if (findings && f) { size_t n = strlen(f) + 1; *findings = malloc(n); if (*findings) memcpy(*findings, f, n); }
    int r = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "on"));
    cJSON_Delete(o);
    return r;
}

static int h_review_gate_answer(Engine *e, int id, const char *choice, char *err, unsigned cap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "choice", choice);
    return post_ok(e, "/api/review_gate/answer", b, err, cap, NULL);
}

static int h_findings(Engine *e, int id, int set, const char *state, RfReview *out, char *err, unsigned cap)
{
    cJSON *o = NULL;
    memset(out, 0, sizeof *out);
    if (set >= 0) {
        cJSON *b = cJSON_CreateObject();
        cJSON_AddNumberToObject(b, "id", id);
        cJSON_AddNumberToObject(b, "index", set);
        cJSON_AddStringToObject(b, "state", state);
        if (!post_ok(e, "/api/findings", b, err, cap, &o)) return -1;
    } else {
        char path[60];
        snprintf(path, sizeof path, "/api/findings?id=%d", id);
        o = get(e->self, "GET", path, NULL, NULL, err, cap);
        if (!o) return -1;
    }
    rf_from_json(o, out);
    cJSON_Delete(o);
    return out->n;
}

static int h_plain_trial_get(Engine *e, int trial, int *number, char **report)
{
    char path[80];
    if (trial) snprintf(path, sizeof path, "/api/plain/trial?trial=%d", trial); else snprintf(path, sizeof path, "/api/plain/trial");
    *report = NULL;
    *number = 0;
    cJSON *o = get(e->self, "GET", path, NULL, NULL, NULL, 0);
    const char *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "state")), *rp = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "report"));
    int r = !st ? 0 : !strcmp(st, "done") ? 2 : !strcmp(st, "held") ? 3 : 1;   /* 3: held, after a restart */
    *number = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "trial"));
    if (r == 2 && rp) { size_t n = strlen(rp) + 1; *report = malloc(n); memcpy(*report, rp, n); }
    cJSON_Delete(o);
    return r;
}

static int h_races(Engine *e, EngRace **out)
{
    cJSON *o = get(e->self, "GET", "/api/races", NULL, NULL, NULL, 0), *r, *x;
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "races");
    int n = cJSON_GetArraySize(a), k = 0;
    *out = calloc((size_t)(n ? n : 1), sizeof **out);
    cJSON_ArrayForEach(r, a) {
        EngRace *R = &(*out)[k++];
        const char *s;
        R->id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(r, "id"));
        R->winner = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(r, "winner"));
        R->picked = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(r, "picked"));
        R->judging = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "judging"));
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "task")))) snprintf(R->task, sizeof R->task, "%s", s);
        if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "why")))) snprintf(R->why, sizeof R->why, "%s", s);
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(r, "attempts")) {
            if (R->n == 9) break;
            EngRacer *t = &R->a[R->n++];
            const cJSON *f = cJSON_GetObjectItemCaseSensitive(x, "files");
            t->thread = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "thread"));
            t->stats = cJSON_IsNumber(f);
            if (t->stats) {
                t->files = f->valueint;
                t->added = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "added"));
                t->removed = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "removed"));
            }
            t->seconds = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "seconds"));
            t->cost = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "cost"));
            if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "agent")))) snprintf(t->agent, sizeof t->agent, "%s", s);
            if ((s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "state")))) snprintf(t->state, sizeof t->state, "%s", s);
        }
    }
    cJSON_Delete(o);
    return k;
}

static int h_race_start(Engine *e, int id, const char *task, const char *const *agents, int n, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject(), *a;
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "task", task);
    a = cJSON_AddArrayToObject(b, "agents");
    for (int i = 0; i < n; i++) cJSON_AddItemToArray(a, cJSON_CreateString(agents[i]));
    cJSON *r = get(e->self, "POST", "/api/races", b, NULL, err, errcap);
    cJSON_Delete(b);
    int rid = r ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(r, "id")) : 0;
    cJSON_Delete(r);
    return rid;
}

static int h_ask(Engine *e, int id, EngAsk *out)
{
    char p[64];
    snprintf(p, sizeof p, "/api/thread?id=%d", id);
    cJSON *t = get(e->self, "GET", p, NULL, NULL, NULL, 0);
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(t, "ask");
    int has = cJSON_IsObject(a);
    memset(out, 0, sizeof *out);
    if (has) {
#define AS(f, k) { const char *v_ = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, k)); snprintf(out->f, sizeof out->f, "%s", v_ ? v_ : ""); }
        AS(server, "server") AS(message, "message") AS(url, "url") AS(schema, "schema") AS(order, "order")
#undef AS
        out->url_mode = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(a, "url_mode"));
        const char *kind = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "kind"));
        out->claude = kind && !strcmp(kind, "claude");
        out->codex = kind && !strcmp(kind, "codex");
    }
    cJSON_Delete(t);
    return has;
}

static int h_ask_answer(Engine *e, int id, const char *action, const char *content_json, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject(), *c = content_json ? cJSON_Parse(content_json) : NULL;
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "action", action);
    cJSON_AddItemToObject(b, "content", c ? c : cJSON_CreateObject());
    return post_ok(e, "/api/ask/answer", b, err, errcap, NULL);
}

static int h_notice(Engine *e, char *out, unsigned cap)
{
    cJSON *r = get(e->self, "GET", "/api/me", NULL, NULL, NULL, 0);
    const char *n = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "notice")), *l = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "limit"));
    if (cap) out[0] = 0;   /* the sign-in, and a usage limit reached (roadmap 42b) */
    if (cap) snprintf(out, cap, "%s%s%s", n ? n : "", n && l ? "  " : "", l ? l : "");
    cJSON_Delete(r);
    return out[0] != 0;
}

static int h_race_resume(Engine *e, int race, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "race", race);
    return post_ok(e, "/api/races/resume", b, err, errcap, NULL);
}

static int h_plain_trial_resume(Engine *e, int trial, const char *how, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "trial", trial);
    cJSON_AddStringToObject(b, "how", how);
    return post_ok(e, "/api/plain/trial/resume", b, err, errcap, NULL);
}

static int h_race_judge(Engine *e, int race, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "race", race);
    cJSON *r = get(e->self, "POST", "/api/races/judge", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!r) return 0;
    cJSON_Delete(r);
    return 1;
}

static int h_race_pick(Engine *e, int race, int attempt, int discard_others, char *msg, unsigned msgcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "race", race);
    cJSON_AddNumberToObject(b, "attempt", attempt);
    cJSON_AddBoolToObject(b, "discard_others", discard_others);
    cJSON *r = get(e->self, "POST", "/api/races/pick", b, NULL, msg, msgcap);
    cJSON_Delete(b);
    if (!r) return 0;
    const char *m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "message"));
    if (m && msgcap) snprintf(msg, msgcap, "%s", m);
    cJSON_Delete(r);
    return 1;
}

static int h_undo(Engine *e, int id, int redo, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON *r = get(e->self, "POST", redo ? "/api/redo" : "/api/undo", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!r) return 0;
    cJSON_Delete(r);
    ((Http *)e->self)->list_valid = 0;
    return 1;
}

static int h_rewind_files(Engine *e, int id, int entry, char *words, unsigned cap, int *can)   /* asked, then its answer a moment later (roadmap 71b) */
{
    char p[96];
    snprintf(p, sizeof p, "/api/rewind_files?id=%d&entry=%d", id, entry);
    *can = 0;
    for (int tries = 0; tries < 24; tries++) {
        cJSON *o = get(e->self, "GET", p, NULL, NULL, NULL, 0);
        if (!o) return 0;
        const char *w = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "words"));
        if (w) {
            snprintf(words, cap, "%s", w);
            *can = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "can"));
            cJSON_Delete(o);
            return 1;
        }
        cJSON_Delete(o);
        struct timespec ts = { 0, 250 * 1000000 };
        nanosleep(&ts, NULL);
    }
    return 0;
}

static int h_rewind(Engine *e, int id, int entry, int files, int *new_id, char *request, unsigned reqcap, char *err, unsigned errcap)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddNumberToObject(b, "entry", entry);
    if (files) cJSON_AddBoolToObject(b, "files", 1);
    cJSON *r = get(e->self, "POST", "/api/rewind", b, NULL, err, errcap);
    cJSON_Delete(b);
    if (!r) return 0;
    *new_id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(r, "id"));
    const char *q = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "request"));
    snprintf(request, reqcap, "%s", q ? q : "");
    cJSON_Delete(r);
    ((Http *)e->self)->list_valid = 0;
    return 1;
}

static int h_poll(Engine *e, int *thread)
{
    Http *h = e->self;
    pl_sem_wait(h->lock);
    int f = h->flags;
    if (thread) *thread = h->thread;
    h->flags = 0;
    h->thread = 0;
    pl_sem_post(h->lock);
    if (f & ENG_CHANGED_LIST) h->list_valid = 0;
    return f;
}

static void h_close(Engine *e) { Http *h = e->self; h->running = 0; free(h->list); /* the stream thread ends on its own */ }

Engine *engine_http_open(const char *host, int port, const char *token, char *err, unsigned errcap)
{
    Http *h = calloc(1, sizeof *h);
    snprintf(h->host, sizeof h->host, "%s", host);
    snprintf(h->token, sizeof h->token, "%s", token ? token : "");
    h->port = port;
    int st = 0;
    cJSON *probe = get(h, "GET", "/api/threads", NULL, &st, err, errcap);   /* reachable, and the token's good? */
    if (!probe) { if (err && !err[0]) snprintf(err, errcap, "can't reach %s:%d", host, port); free(h); return NULL; }
    cJSON_Delete(probe);
    h->lock = pl_sem_new();
    pl_sem_post(h->lock);
    h->running = 1;
    static Engine e;
    e = (Engine){ .self = h, .threads = h_threads, .markdown = h_markdown, .approval = h_approval, .send = h_send, .answer = h_answer, .answer_why = h_answer_why,
                  .stop = h_stop, .create = h_create, .changes = h_changes, .diff = h_diff, .revert = h_revert, .commit = h_commit, .spending = h_spending, .explain = h_explain, .requests = h_requests, .context = h_context, .outline = h_outline, .undo = h_undo, .loops = h_loops, .loop_start = h_loop_start, .loop_report = h_loop_report, .loop_act = h_loop_act, .board = h_board, .backlog_add = h_backlog_add, .backlog_remove = h_backlog_remove, .board_move = h_board_move, .batch_start = h_batch_start, .batch_act = h_batch_act, .spec = h_spec, .spec_act = h_spec_act, .mem_search = h_mem_search, .mem_give = h_mem_give, .commit_draft = h_commit_draft, .commit_flow = h_commit_flow, .plugins = h_plugins, .plugins_reload = h_plugins_reload, .plugin_run = h_plugin_run, .share = h_share, .comment = h_comment, .comment_send = h_comment_send, .person_add = h_person_add, .takeover = h_takeover, .packs = h_packs, .handoff = h_handoff, .handoffs = h_handoffs, .handoff_get = h_handoff_get, .team = h_team, .team_plan = h_team_plan, .team_act = h_team_act, .local_list = h_local_list, .thread_model = h_thread_model, .traces = h_traces, .commands = h_commands, .signin = h_signin, .bg_tasks = h_bg_tasks, .stop_task = h_stop_task, .mcp_list = h_mcp_list, .mcp_fix = h_mcp_fix, .modes = h_modes, .set_mode = h_set_mode, .compacts = h_compacts, .set_compact = h_set_compact, .unsteer = h_unsteer, .to_background = h_to_background, .claude_status = h_claude_status, .cd_trust = h_cd_trust, .repos = h_repos, .ci = h_ci, .budget = h_budget, .fix = h_fix, .next = h_next, .next_do = h_next_do, .sharpen = h_sharpen, .sharpened = h_sharpened, .autos = h_autos, .auto_do = h_auto_do, .notify = h_notify, .notify_test = h_notify_test, .bookmark = h_bookmark, .bookmarks = h_bookmarks, .bookmark_text = h_bookmark_text, .away = h_away, .search = h_search, .overview = h_overview, .export_md = h_export_md, .share_page = h_share_page, .replay = h_replay, .triage = h_triage, .triage_act = h_triage_act, .procs = h_procs, .proc_start = h_proc_start, .proc_act = h_proc_act, .after = h_after, .resend = h_resend, .doctor = h_doctor, .spending_csv = h_spending_csv, .crossreview = h_crossreview, .context_md = h_context_md, .history = h_history, .proj_settings = h_proj_settings, .routing = h_routing, .thread_act = h_thread_act, .prompts_save = h_prompts_save, .notes = h_notes, .notes_keep = h_notes_keep, .linear = h_linear, .linear_issues = h_linear_issues, .linear_import = h_linear_import, .linear_spec = h_linear_spec, .linear_start = h_linear_start, .tests = h_tests, .insights = h_insights, .prs = h_prs, .pr_comments = h_pr_comments, .pr_thread = h_pr_thread, .fast = h_fast, .fallbacks = h_fallbacks, .set_fallback = h_set_fallback, .task_output = h_task_output, .plans = h_plans, .hooks = h_hooks, .permissions = h_perms, .models = h_models, .setup_items = h_setup_items, .skills = h_skills, .skill_set = h_skill_set, .kept_rules = h_kept_rules, .rule_forget = h_rule_forget, .review_choices = h_review_choices, .review = h_review, .codex_goal = h_codex_goal, .setup_import = h_setup_import, .task_output_get = h_task_output_get, .trace_export_get = h_trace_export_get, .trace_export_set = h_trace_export_set, .trace_export_test = h_trace_export_test, .trace_view = h_trace_view, .trace_turn = h_trace_turn, .trace_local = h_trace_local, .trace_local_act = h_trace_local_act, .plain_get = h_plain_get, .plain_set = h_plain_set, .plain_tighten = h_plain_tighten, .plain_tightened = h_plain_tightened, .plain_check = h_plain_check, .plain_settings = h_plain_settings, .plain_trial_start = h_plain_trial_start, .plain_trial_get = h_plain_trial_get, .review_gate = h_review_gate, .review_gate_answer = h_review_gate_answer, .findings = h_findings, .races = h_races, .race_start = h_race_start, .race_judge = h_race_judge, .race_resume = h_race_resume, .notice = h_notice, .ask = h_ask, .ask_answer = h_ask_answer, .plain_trial_resume = h_plain_trial_resume, .race_pick = h_race_pick, .rewind = h_rewind, .rewind_files = h_rewind_files, .act = h_act, .people = h_people, .goal_checkpoints = h_goal_checkpoints, .health = h_health,
                  .poll = h_poll, .close = h_close };
    pl_thread_start(events_thread, h);
    return &e;
}
