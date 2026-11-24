/* c3code work: the board's core (roadmap 3g-1), portable: the backlog, which threads show and in what order, and the task
 * batch (a list of tasks run as separate threads, N at a time). It decides; it starts nothing: the front end starts the
 * threads, shows the cards, says what happened. The columns themselves are work/board_rules. */
#ifndef C3_BOARD_CORE_H
#define C3_BOARD_CORE_H
#include "cJSON.h"
#include "work/sched_core.h"

/* ---- the backlog: [{ "text", "folder", optionally "issue" (GitHub), "linear", "url" }] ---- */

cJSON *backlog_add(cJSON **bl, const char *text, const char *folder);   /* the new card (more fields can be added to it) */
int backlog_has_issue(const cJSON *bl, int issue);                      /* a GitHub issue already on it */
int backlog_has_linear(const cJSON *bl, const char *id);                /* a Linear issue already on it */
int backlog_edit(cJSON *bl, int i, const char *text);                   /* 1 if done */
int backlog_remove(cJSON *bl, int i);                                   /* 1 if done */
typedef struct { char *text; char folder[1024], linear[64]; int issue; } BacklogCard;   /* issue 0: none */
int backlog_take(cJSON *bl, int i, BacklogCard *out);   /* started: off the backlog, into out (out->text is yours to free); 1 if done */

/* ---- the threads on the board: newest first; the Done ones only from the last week, at most 30 ---- */

typedef struct { int id, col; long long updated; } BoardThread;   /* col: work/board_rules' column */
int board_pick_threads(BoardThread *t, int n, long long now);      /* sorts t, keeps the ones to show at the front; how many */

/* ---- moving a card: what it does, or why not (the desktop's words, the server's too) ---- */

enum { BK_BACKLOG, BK_QUEUED, BK_THREAD };                         /* the card's kind */
enum { BM_REFUSE, BM_NOTHING, BM_START, BM_REVIEW, BM_DONE };      /* start: the backlog card becomes a thread */
int board_move_rule(int kind, int from, int to, const char **why); /* BM_*; why: when refused */
const char *board_col_name(int col);                               /* "Backlog" ... "Done" */

/* ---- the task batch ---- */

/* a batch's tasks are the scheduler's nodes (work/sched_core): none waits for another, so it only says when there's room */
enum { BT_QUEUED = SK_WAITING, BT_RUNNING = SK_RUNNING, BT_DONE = SK_DONE, BT_FAILED = SK_FAILED, BT_STOPPED = SK_STOPPED };
typedef struct { SCHED_NODE; char *text; } BatchTask;
typedef struct {
    int active, held;          /* held: back after a restart, nothing more starts until it's resumed */
    char folder[1024];         /* where (UTF-8) */
    char agent[16];            /* the agent, by name ("" when the front end uses provider) */
    int provider, parallel, worktrees, n;
    BatchTask *tasks;
} BatchCore;

void batch_core_clear(BatchCore *b);                    /* no tasks, not active (the settings stay) */
int batch_core_set_lines(BatchCore *b, const char *text);   /* one task per line ("- task" lists welcome); how many */
void batch_core_add(BatchCore *b, const char *task);    /* one more, queued */
/* the running ones whose turn ended: status(ctx, uid) says 0 still going, 1 done, 2 failed, 3 its thread is gone */
void batch_core_reap(BatchCore *b, int (*status)(void *ctx, const char *uid), void *ctx);
int batch_core_running(const BatchCore *b);
int batch_core_next(const BatchCore *b);                /* the next task to start, if there's room (-1: none, or held) */
void batch_core_started(BatchCore *b, int i, const char *uid);
void batch_core_start_failed(BatchCore *b, int i);
void batch_core_stop(BatchCore *b);                     /* nothing new starts; running turns finish */
int batch_core_finish(BatchCore *b, int *done, int *failed);   /* nothing left: not active any more, 1 (once) */
void batch_core_counts(const BatchCore *b, int *queued, int *running, int *done, int *failed);
cJSON *batch_core_to_json(const BatchCore *b);          /* NULL when not active */
int batch_core_from_json(BatchCore *b, const cJSON *o); /* back, held; running ones stopped (their agents went); how many queued, -1 none */

#endif
