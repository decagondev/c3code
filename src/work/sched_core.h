/* c3code work: one scheduler (roadmap 18c), portable. The rules of work that waits for other work: which node may start
 * (its turn has come: all it waits for is done), whether there's room (so many at a time; nothing while held), what a
 * failure stops (what waits for it, and what waits for that), when it's all settled, and what a message queued behind a
 * thread does when that thread's turn ends. The agent team's tasks (work/team_core) and the task batch's (work/board_core)
 * are its nodes: each starts with SCHED_NODE, so they keep their own fields and are SchedNodes too. */
#ifndef C3_SCHED_CORE_H
#define C3_SCHED_CORE_H
#include <stddef.h>

#define SCHED_AFTER 8
/* the states: waiting (queued), running, done, failed, stopped, blocked (what it waits for didn't make it), then the busy
 * and failed kinds of the team's: landing (its work being merged), conflict, judging (a race step's judge at work) */
enum { SK_WAITING, SK_RUNNING, SK_DONE, SK_FAILED, SK_STOPPED, SK_BLOCKED, SK_LANDING, SK_CONFLICT, SK_JUDGING, SK_STATES };
#define SCHED_FIELDS int state, nafter; char key[24]; char after[SCHED_AFTER][24]; char uid[40]; char note[300];
typedef struct { SCHED_FIELDS } SchedNode;
/* first in a task's struct: its fields by name (t->state, t->key...), and the task as a SchedNode (&t->node) */
#define SCHED_NODE union { SchedNode node; struct { SCHED_FIELDS }; }

/* the nodes: an array of tasks, each `stride` bytes (sizeof the task), each starting with SCHED_NODE */
typedef struct { void *base; size_t stride; int n; } SchedSet;
#define SCHED_SET(arr, count) ((SchedSet){ (void *)(arr), sizeof (arr)[0], (count) })
SchedNode *sched_at(SchedSet s, int i);

const char *sched_word(int state);       /* "waiting", "running", "done", "failed", "stopped", "blocked", "landing", "conflict", "judging" */
int sched_word_state(const char *word);  /* the state for a word (-1 none) */
int sched_busy(int state);               /* running, landing, judging */
int sched_ended(int state);              /* done, failed, blocked, conflict: nothing more happens to it */

int sched_find(SchedSet s, const char *key);   /* -1: none */
/* the plan's check: names unique, what it waits for is there (not itself), no loop. 0: err says why */
int sched_check(SchedSet s, char *err, size_t cap);
int sched_ready(SchedSet s, int i);      /* waiting, and all it waits for done */
int sched_running(SchedSet s);           /* how many are busy */
int sched_next(SchedSet s, int parallel, int held);   /* the next to start, if there's room (-1: none) */
void sched_started(SchedSet s, int i, const char *uid);
/* i ends badly (state: failed, conflict, or blocked): the waiting ones after it (and after them) are blocked; how many */
int sched_fail(SchedSet s, int i, int state, const char *why);
void sched_stop(SchedSet s);             /* the waiting ones are stopped */
void sched_resume(SchedSet s);           /* the stopped ones wait again */
int sched_settled(SchedSet s, int held); /* nothing busy, nothing that could start */
void sched_counts(SchedSet s, int *waiting, int *running, int *done, int *failed);

/* "after": a message queued in one thread behind another's turn. What it does when that turn ends: go (the turn ended
 * well), wait (it failed: it goes when a later one ends well), or come back (the thread went: nothing to wait for) */
enum { SA_GO, SA_WAIT, SA_GIVE_BACK };
int sched_after_verdict(int thread_gone, int turn_failed);

#endif
