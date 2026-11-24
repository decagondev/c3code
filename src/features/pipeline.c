/* c3code: features/pipeline.c. Work that waits for other work: a message queued in one thread is sent when another
 * thread's turn ends well ("write the docs once the API thread is done"). Saved with the thread. What it does when that
 * turn ends is the scheduler's rule (work/sched_core), the one agent teams and batches run on. */
#include "app/c3.h"
#include "work/sched_core.h"

static void after_picked(Thread *a, void *ctx);
static void after_clear(Thread *t) { t->after_uid[0] = 0; free(t->after_msg); t->after_msg = NULL; }

static void pipe_on_turn_done(const Event *e, void *ctx)   /* a turn ended: the threads waiting for it go, or keep waiting */
{
    (void)ctx;
    Thread *a = thread_by_id(e->thread);
    if (!a) return;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *b = g_threads[i];
        if (!b->after_uid[0] || strcmp(b->after_uid, a->uid) || !b->after_msg) continue;
        char m[400];
        if (sched_after_verdict(0, a->offer == 1) == SA_WAIT) {   /* the turn failed (Retry is on offer there): it waits for a better one */
            snprintf(m, sizeof m, "Still waiting: \"%.120s\" ended with an error. This goes when its next turn ends well (or send it yourself).", a->title);
            log_c3(b, "info", m);
            continue;
        }
        char *msg = b->after_msg;
        b->after_msg = NULL;
        b->after_uid[0] = 0;
        snprintf(m, sizeof m, "\"%.120s\" finished its turn, so the queued message went.", a->title);
        log_c3(b, "info", m);
        if (b->session.busy) { b->session.pending_input = msg; msg = NULL; }   /* sent when this one's turn ends */
        else send_text(b, msg, NULL, NULL);
        free(msg);
        save_index();
    }
}

static void pipe_on_closing(const Event *e, void *ctx)   /* the thread being waited for goes: nothing to wait for */
{
    (void)ctx;
    Thread *a = thread_by_id(e->thread);
    if (!a) return;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *b = g_threads[i];
        if (b != a && b->after_uid[0] && !strcmp(b->after_uid, a->uid) && sched_after_verdict(1, 0) == SA_GIVE_BACK) {
            char m[1800];   /* never lost: in the thread's log, and in the message box if it's on screen */
            snprintf(m, sizeof m, "The thread this was waiting for was deleted, so the queued message didn't go. It was:\n%.1500s", b->after_msg ? b->after_msg : "");
            log_c3(b, "info", m);
            if (b == g_cur && b->after_msg) composer_set(b->after_msg);
            after_clear(b);
        }
    }
}

__attribute__((constructor)) static void pipe_listen(void) { ev_subscribe(EV_TURN_DONE, pipe_on_turn_done, NULL); ev_subscribe(EV_CLOSING, pipe_on_closing, NULL); }

static BOOL cmd_after_when(Thread *t) { return t && (t->after_uid[0] || GetWindowTextLengthW(g_input) > 0); }
static const wchar_t *cmd_after_label(Thread *t)
{
    static wchar_t lab[220];
    Thread *a = t && t->after_uid[0] ? thread_by_uid(t->after_uid) : NULL;
    if (t && t->after_uid[0]) _snwprintf(lab, 219, L"Cancel the queued message (waiting for \x201C%.60ls\x201D)", a ? WT(a->title) : L"a thread");
    else wcscpy(lab, L"Send this after another thread's turn\x2026");
    return lab;
}
static void cmd_after_run(Thread *t)
{
    if (!t) return;
    if (t->after_uid[0]) {   /* cancel: the message comes back */
        if (t->after_msg) composer_set(t->after_msg);
        after_clear(t);
        save_index();
        invalidate_chrome();
        return;
    }
    if (GetWindowTextLengthW(g_input) <= 0) return;
    palette_pick_thread(L"Send it after which thread's turn?", after_picked, (void *)(intptr_t)t->id, t);   /* the palette lists the threads */
}

static void after_picked(Thread *a, void *ctx)   /* the thread to wait for: queue what's in the message box */
{
    Thread *t = thread_by_id((int)(intptr_t)ctx);
    int len = GetWindowTextLengthW(g_input);
    if (!t || !a || len <= 0) return;
    wchar_t *w = malloc((size_t)(len + 1) * sizeof(wchar_t));
    GetWindowTextW(g_input, w, len + 1);
    free(t->after_msg);
    t->after_msg = wide_to_utf8(w);
    free(w);
    snprintf(t->after_uid, sizeof t->after_uid, "%s", a->uid);
    composer_set("");
    char msg[300];
    snprintf(msg, sizeof msg, "Queued: this message goes when \"%.120s\" finishes its turn.", a->title);
    log_c3(t, "info", msg);
    save_index();
    invalidate_chrome();
}
CMD(k_cmd_after, 22, NULL, L"queue what's in the message box: it goes when that thread's turn ends well", NULL, cmd_after_label, NULL, cmd_after_when, cmd_after_run)
