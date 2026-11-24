/* c3code work: a loop's core (roadmap 3f-1a), portable: what each kind sends (its prompt, every word as the desktop always
 * had it) and what happens after an iteration (the check's result, "did anything change?", the kind's rules: QA's pre-check
 * and re-runs, Understand -> Plan -> Execute -> Reflect's stages and the plan's review, triage's batches, the limits). It runs
 * nothing and writes nothing: it decides, and says what to show; the front end sends, runs the check, shows the lines. */
#ifndef C3_LOOP_CORE_H
#define C3_LOOP_CORE_H
#include "work/loop_rules.h"

enum { LCK_CUSTOM, LCK_RALPH, LCK_UPER, LCK_QA, LCK_TRIAGE, LCK_GOAL };   /* the desktop's LK_* order; a goal: work/goal_core (its prompt is the goal's, its check the definition of done) */
enum { LCS_STARTING, LCS_RUNNING, LCS_CHECKING, LCS_PAUSED, LCS_DONE, LCS_STUCK, LCS_LIMIT, LCS_STOPPED, LCS_FAILED };   /* LS_* */

typedef struct {
    int kind, state, iter, max_iter, stall, stall_limit, max_minutes, stage, reflect_rounds, precheck, reverify, ntickets, fresh;
    double max_cost;
    char marker[32], check[512], state_hash[64];
    char *last_check;          /* the tail of the last check's output (owned) */
    int last_check_code;       /* -1: no check yet */
} LoopCore;

enum { LA_NEXT, LA_FINISH, LA_RECHECK };
typedef struct {
    int action;                /* LA_*: start the next iteration, finish (state, why), or run the check again */
    int state; char why[200];  /* LA_FINISH: LCS_DONE / PAUSED / STUCK / LIMIT, and why */
    int stop_session;          /* LA_NEXT: start it in a fresh session (the loop is "fresh") */
    int plan_ready;            /* LA_FINISH, paused: UPER's plan is ready for your review */
    int collect;               /* triage: collect this batch's results */
    int show_results;          /* triage: every ticket done: show the results */
    int nsay; char say[3][400]; int say_error[3];   /* lines to show, in order (error: shown as one) */
} LoopStep;

/* After an iteration's check (code: its exit code, -1 none; out: its output, or NULL; hash: the repository's fingerprint, "" if
 * not a repository), the turn's reply (marked: it ends with the marker; stage_marked: with STAGE_DONE), what it has cost so
 * far and for how many minutes it has run. */
void loop_core_after_check(LoopCore *L, int code, const char *out, const char *hash, int marked, int stage_marked,
                           double cost, int minutes, LoopStep *st);
/* This iteration's prompt (a new string): base is the prompt (custom, Ralph, QA) or the goal (UPER); tickets, triage's. */
char *loop_core_prompt(const LoopCore *L, const char *base, const char *const *tickets);
extern const char *const k_loop_core_stage[5];
void loop_core_free(LoopCore *L);

#endif
