/* c3code work: which board column a thread belongs in. Portable C, no platform headers. */
#ifndef C3_BOARD_RULES_H
#define C3_BOARD_RULES_H

enum { BC_BACKLOG, BC_QUEUED, BC_WORKING, BC_NEEDS, BC_REVIEW, BC_DONE, BC_COUNT };
enum { BOARD_STAGE_AUTO = 0, BOARD_STAGE_REVIEW = 2, BOARD_STAGE_DONE = 3 };

typedef struct {
    int waiting;          /* an approval or question is pending */
    int loop_paused;      /* its loop is paused or stuck */
    int busy;             /* a turn is running */
    int loop_active;      /* its loop is running */
    int stage;            /* the stage you set by moving the card (BOARD_STAGE_*) */
    int worktree_work;    /* an isolated worktree thread that has done something */
} BoardFacts;

/* Needs you and Working follow the thread; otherwise the stage you set; worktree work waits in Review; else Done. */
int board_column(const BoardFacts *f);

#endif
