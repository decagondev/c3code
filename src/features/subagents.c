/* c3code: features/subagents.c. A Claude turn's subagents (its Task / Agent tool): each one, its steps, and how it
 * ended, tracked live from the stream so the sidebar can show them under the thread; a click replays one's steps. */
#include "app/c3.h"

static void subagents_turn_start(Thread *t) { if (t) { t->nsubs = 0; at_forget_ended(&t->bg); if (t->bg_failed) { t->bg_failed = 0; inbox_changed(); } } }   /* a new turn: last turn's subagents go (background tasks still running stay); a failed one has been seen */

static int sub_find(Thread *t, const char *id) { for (int i = 0; i < t->nsubs; i++) if (!strcmp(t->subs[i].id, id)) return i; return -1; }

static void subagents_on_line(Thread *t, const cJSON *j)   /* one stream-json message from Claude */
{
    const char *type = jstr(j, "type");
    if (!type) return;
    BOOL changed = FALSE;
    const cJSON *content = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "message"), "content");
    if (!strcmp(type, "assistant")) {
        const char *parent = jstr(j, "parent_tool_use_id");
        int pi = parent ? sub_find(t, parent) : -1;
        const cJSON *b;
        cJSON_ArrayForEach(b, content) {
            const char *bt = jstr(b, "type");
            if (!bt || strcmp(bt, "tool_use")) continue;
            if (pi >= 0) { t->subs[pi].steps++; changed = TRUE; continue; }   /* a step inside a subagent */
            const char *name = jstr(b, "name");
            if (!name || (strcmp(name, "Task") && strcmp(name, "Agent")) || t->nsubs >= 8) continue;
            const cJSON *in = cJSON_GetObjectItemCaseSensitive(b, "input");
            int k = t->nsubs++;
            memset(&t->subs[k], 0, sizeof t->subs[k]);
            u8_set(t->subs[k].id, sizeof t->subs[k].id, jstr(b, "id") ? jstr(b, "id") : "");
            u8_set(t->subs[k].desc, sizeof t->subs[k].desc, jstr(in, "description") ? jstr(in, "description") : "subagent");
            u8_set(t->subs[k].type, sizeof t->subs[k].type, jstr(in, "subagent_type") ? jstr(in, "subagent_type") : "");
            changed = TRUE;
        }
    } else if (!strcmp(type, "user")) {   /* a subagent's result: it's done */
        const cJSON *b;
        cJSON_ArrayForEach(b, content) {
            const char *bt = jstr(b, "type"), *id = jstr(b, "tool_use_id");
            int k = bt && !strcmp(bt, "tool_result") && id ? sub_find(t, id) : -1;
            if (k < 0) continue;
            t->subs[k].state = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(b, "is_error")) ? 2 : 1;
            changed = TRUE;
        }
    }
    if (changed) ev_publish(EV_CHANGED, t->id, NULL, NULL);   /* the sidebar redraws */
}

/* Its background work (roadmap 44a: work/agent_tasks): listed under the thread while it runs, its end said in the thread
 * (with its summary and output file), and a failed one in everything that needs you until your next message. */
static void on_task(const Event *e, void *ctx)
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t || !e->data) return;
    int which = -1, r = at_apply(&t->bg, (const cJSON *)e->data, &which);
    if (r == AT_NONE) return;
    if (r == AT_ENDED && which >= 0 && t->bg.t[which].background) {
        AtTask *bt = &t->bg.t[which];
        char m[1300];
        at_end_words(bt, m, sizeof m);
        log_c3(t, bt->state == AT_FAILED ? "error" : "info", m);
        if (bt->state == AT_FAILED) { t->bg_failed = 1; inbox_changed(); }
        if (!t->session.busy) acc_announce_a(m);   /* (between turns, nothing else says it) */
    }
    ev_publish(EV_CHANGED, t->id, NULL, NULL);   /* the sidebar redraws */
}

/* ---- wired to the event bus: the providers and the session layer don't know this feature exists ---- */

static void on_recorded(const Event *e, void *ctx)   /* each message Claude's stream put in the log */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (t && t->provider == PROV_CLAUDE && e->data) subagents_on_line(t, (const cJSON *)e->data);
}
static void on_sent(const Event *e, void *ctx) { (void)ctx; subagents_turn_start(thread_by_id(e->thread)); }

__attribute__((constructor)) static void subagents_listen(void)
{
    ev_subscribe(EV_RECORDED, on_recorded, NULL);
    ev_subscribe(EV_SENT, on_sent, NULL);
    ev_subscribe(EV_TASK, on_task, NULL);
}
