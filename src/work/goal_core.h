/* c3code work: goals (roadmap 19a), portable. A goal is a long-running objective (hours or days) worked on as a loop
 * (work/loop_core's LCK_GOAL): each iteration a turn, then the definition of done (work/done_checks) as its check, until
 * the agent says it's met and the checks agree, or a cap (budget, time, iterations) or getting stuck stops it. What a
 * loop lacks, this adds: the goal's journal (each turn's PROGRESS and MILESTONE lines) carried into every prompt, so a
 * fresh session knows where things stand; a checkpoint each iteration (a commit on the goal's own branch) and going back
 * to one; and the milestone report. The front end runs the turns, the checks and the files. */
#ifndef C3_GOAL_CORE_H
#define C3_GOAL_CORE_H
#include <stddef.h>
#include "cJSON.h"

#define GOAL_MILESTONES 32
#define GOAL_CHECKPOINTS 64
#define GOAL_JOURNAL 6000      /* the journal's last characters kept (its start is cut) */
extern const char *const k_goal_marker;   /* "GOAL DONE": the agent's word that the objective is met */

typedef struct { int iter; long long at; double cost; char text[300]; } GoalMilestone;
typedef struct { int iter, passed, total; char sha[16], text[200]; } GoalCheckpoint;
typedef struct {
    char objective[4000];
    char done_when[600];       /* in your words, besides the checks ("the importer handles all three formats") */
    char *journal;             /* "3: wrote the parser\n4: ..." (owned) */
    GoalMilestone m[GOAL_MILESTONES]; int nm;
    GoalCheckpoint cp[GOAL_CHECKPOINTS]; int ncp;
    int claimed;               /* the last reply said GOAL DONE */
    char progress[300];        /* the last reply's PROGRESS line ("" none) */
    int last_passed, last_total;   /* the definition of done's last result (-1 total: not run yet) */
    char last_summary[300];
} GoalCore;

void goal_init(GoalCore *g, const char *objective, const char *done_when);
void goal_free(GoalCore *g);
/* an iteration's reply: its PROGRESS lines go to the journal, MILESTONE lines become milestones (with the iteration,
 * when, what it had cost), and whether it said GOAL DONE. How many milestones it added */
int goal_reply(GoalCore *g, int iter, const char *reply, double cost, long long now);
/* the definition of done's result after an iteration: how many checks passed of how many, and their summary */
void goal_checks(GoalCore *g, int passed, int total, const char *summary);
/* the iteration's message (a new string): the objective, what done means (the checks, your words), where things stand
 * (the journal, the milestones, the checks' last result and what failed: report), and how to answer. fresh: a new
 * session (it knows nothing but this) */
char *goal_prompt(const GoalCore *g, int iter, const char *const *check_names, int nchecks, const char *report, int fresh);
/* a checkpoint: what changed in the goal's worktree committed on its branch ("Goal checkpoint 4: wrote the parser"). 1
 * made (sha recorded), 0 nothing had changed, -1 git failed */
int goal_checkpoint(GoalCore *g, const char *folder, int iter);
/* back to checkpoint k: the worktree as it was then (what came after is dropped from the list). 1 done; 0: err */
int goal_rollback(GoalCore *g, const char *folder, int k, char *err, size_t cap);
/* the milestone report (Markdown, a new string): the objective, where it stands (state, iterations, time, spent of the
 * budget), the definition of done's last result, the milestones, the checkpoints, the journal */
char *goal_report(const GoalCore *g, const char *name, const char *state, int iter, int minutes, int max_minutes, double spent, double budget);
cJSON *goal_to_json(const GoalCore *g);
int goal_from_json(GoalCore *g, const cJSON *o);   /* 0: not a goal */

#endif
