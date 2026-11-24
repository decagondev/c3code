/* c3code work: one scheduler (see sched_core.h). */
#include "work/sched_core.h"
#include <stdio.h>
#include <string.h>

SchedNode *sched_at(SchedSet s, int i) { return (SchedNode *)((char *)s.base + (size_t)i * s.stride); }

static const char *k_words[SK_STATES] = { "waiting", "running", "done", "failed", "stopped", "blocked", "landing", "conflict", "judging" };
const char *sched_word(int st) { return st >= 0 && st < SK_STATES ? k_words[st] : "?"; }
int sched_word_state(const char *w) { for (int i = 0; w && i < SK_STATES; i++) if (!strcmp(w, k_words[i])) return i; return -1; }
int sched_busy(int st) { return st == SK_RUNNING || st == SK_LANDING || st == SK_JUDGING; }
int sched_ended(int st) { return st == SK_DONE || st == SK_FAILED || st == SK_BLOCKED || st == SK_CONFLICT; }

int sched_find(SchedSet s, const char *key)
{
    for (int i = 0; key && i < s.n; i++) if (!strcmp(sched_at(s, i)->key, key)) return i;
    return -1;
}

static int loop_from(SchedSet s, int i, int *mark)   /* a loop through i? (mark: 0 new, 1 on the path, 2 checked) */
{
    if (mark[i] == 1) return 1;
    if (mark[i] == 2) return 0;
    mark[i] = 1;
    const SchedNode *x = sched_at(s, i);
    for (int k = 0; k < x->nafter; k++) { int j = sched_find(s, x->after[k]); if (j >= 0 && loop_from(s, j, mark)) return 1; }
    mark[i] = 2;
    return 0;
}

int sched_check(SchedSet s, char *err, size_t cap)
{
    for (int i = 0; i < s.n; i++) {
        const SchedNode *x = sched_at(s, i);
        if (sched_find(s, x->key) != i) { snprintf(err, cap, "Two tasks are called \"%s\": each needs its own name.", x->key); return 0; }
        for (int k = 0; k < x->nafter; k++) {
            if (!strcmp(x->after[k], x->key)) { snprintf(err, cap, "Task \"%s\" waits for itself.", x->key); return 0; }
            if (sched_find(s, x->after[k]) < 0) { snprintf(err, cap, "Task \"%s\" waits for \"%s\", which isn't in the plan.", x->key, x->after[k]); return 0; }
        }
    }
    int mark[256] = { 0 };
    for (int i = 0; i < s.n && i < 256; i++)
        if (loop_from(s, i, mark)) { snprintf(err, cap, "The tasks wait for each other in a loop (through \"%s\"): nothing could start.", sched_at(s, i)->key); return 0; }
    return 1;
}

int sched_ready(SchedSet s, int i)
{
    const SchedNode *x = sched_at(s, i);
    if (x->state != SK_WAITING) return 0;
    for (int k = 0; k < x->nafter; k++) { int j = sched_find(s, x->after[k]); if (j < 0 || sched_at(s, j)->state != SK_DONE) return 0; }
    return 1;
}

int sched_running(SchedSet s) { int r = 0; for (int i = 0; i < s.n; i++) r += sched_busy(sched_at(s, i)->state); return r; }

int sched_next(SchedSet s, int parallel, int held)
{
    if (held || sched_running(s) >= (parallel < 1 ? 1 : parallel)) return -1;
    for (int i = 0; i < s.n; i++) if (sched_ready(s, i)) return i;
    return -1;
}

void sched_started(SchedSet s, int i, const char *uid)
{
    SchedNode *x = sched_at(s, i);
    x->state = SK_RUNNING;
    snprintf(x->uid, sizeof x->uid, "%s", uid ? uid : "");
}

static int block_after(SchedSet s, int i)
{
    int n = 0;
    const char *key = sched_at(s, i)->key;
    if (!key[0]) return 0;   /* (a batch's tasks have no names: nothing waits for them) */
    for (int j = 0; j < s.n; j++) {
        SchedNode *y = sched_at(s, j);
        if (y->state != SK_WAITING) continue;
        for (int k = 0; k < y->nafter; k++)
            if (!strcmp(y->after[k], key)) {
                y->state = SK_BLOCKED;
                char nb[64];
                snprintf(nb, sizeof nb, "\"%.40s\" didn't land", key);
                memcpy(y->note, nb, strlen(nb) + 1);
                n += 1 + block_after(s, j);
                break;
            }
    }
    return n;
}

int sched_fail(SchedSet s, int i, int state, const char *why)
{
    SchedNode *x = sched_at(s, i);
    x->state = state;
    if (why && why != x->note) { size_t L = strlen(why); if (L >= sizeof x->note) L = sizeof x->note - 1; memmove(x->note, why, L); x->note[L] = 0; }
    return block_after(s, i);
}

void sched_stop(SchedSet s)
{
    for (int i = 0; i < s.n; i++) { SchedNode *x = sched_at(s, i); if (x->state == SK_WAITING) { x->state = SK_STOPPED; snprintf(x->note, sizeof x->note, "stopped"); } }
}

void sched_resume(SchedSet s)
{
    for (int i = 0; i < s.n; i++) { SchedNode *x = sched_at(s, i); if (x->state == SK_STOPPED) { x->state = SK_WAITING; x->note[0] = 0; } }
}

int sched_settled(SchedSet s, int held)
{
    if (sched_running(s)) return 0;
    for (int i = 0; i < s.n; i++) {
        if (!held && sched_ready(s, i)) return 0;
        if (held && sched_at(s, i)->state == SK_WAITING) return 0;
    }
    return 1;
}

void sched_counts(SchedSet s, int *waiting, int *running, int *done, int *failed)
{
    int w = 0, r = 0, d = 0, f = 0;
    for (int i = 0; i < s.n; i++) {
        int st = sched_at(s, i)->state;
        if (st == SK_WAITING || st == SK_STOPPED) w++;
        else if (sched_busy(st)) r++;
        else if (st == SK_DONE) d++;
        else f++;
    }
    if (waiting) *waiting = w;
    if (running) *running = r;
    if (done) *done = d;
    if (failed) *failed = f;
}

int sched_after_verdict(int thread_gone, int turn_failed) { return thread_gone ? SA_GIVE_BACK : turn_failed ? SA_WAIT : SA_GO; }
