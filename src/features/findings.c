/* c3code: features/findings.c. A thread's review findings on the desktop (roadmap 166b): kept with the thread (saved in
 * index.json), taken from a cross-agent review when it finishes and from the review gate. What a finding is, and how a
 * reply is read, is work/review_findings'; the review panel (ui/review_panel.c) lists them. */
#include "app/c3.h"
#include "work/review_findings.h"

/* The last turn's reply (a new string, or NULL). */
char *findings_reply(Thread *t)
{
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    return reply;
}

/* A new review's findings replace the thread's. */
void findings_set(Thread *t, RfReview *r)
{
    rf_sort(r);
    cJSON_Delete(t->findings);
    t->findings = rf_to_json(r);
    save_index();
    char counts[120], m[240];
    rf_counts(r, counts, sizeof counts);
    snprintf(m, sizeof m, "Review: %s%s", counts, r->n ? ". Ctrl+K > Review changes lists them." : "");
    log_c3(t, "info", m);
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
    if (g_reviewwin && g_review_tid == t->id) review_reload();
}

static void set_state(cJSON *f, int state)
{
    cJSON_DeleteItemFromObjectCaseSensitive(f, "state");
    cJSON_AddStringToObject(f, "state", rf_state_name(state));
}

void findings_state(Thread *t, int i, int state)
{
    cJSON *f = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(t->findings, "findings"), i);
    if (!f) return;
    set_state(f, state);
    save_index();
}

void findings_sent(Thread *t)   /* the open ones have gone to the agent */
{
    cJSON *f;
    cJSON_ArrayForEach(f, cJSON_GetObjectItemCaseSensitive(t->findings, "findings")) {
        const char *s = jstr(f, "state");
        if (s && !strcmp(s, rf_state_name(RF_OPEN))) set_state(f, RF_SENT);
    }
    save_index();
}

/* A cross-agent review is done: what it found goes to the thread it reviewed. */
static void findings_on_turn_done(const Event *e, void *ctx)
{
    (void)ctx;
    Thread *rv = thread_by_id(e->thread);
    if (!rv || !rv->review_of[0] || rv->scratch_for > 0) return;
    Thread *orig = thread_by_uid(rv->review_of);
    if (!orig) return;
    char *reply = findings_reply(rv);
    if (reply && *reply) {
        RfReview r;
        rf_parse(reply, &r);
        if (r.n || !r.text) findings_set(orig, &r);   /* (prose alone leaves the earlier ones) */
        rf_free(&r);
    }
    free(reply);
}
__attribute__((constructor)) static void findings_listen(void) { ev_subscribe(EV_TURN_DONE, findings_on_turn_done, NULL); }
