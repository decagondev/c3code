/* c3code work: Codex's own goal (roadmap 77): a thread's goal as Codex says it (thread/goal/set's answer,
 * thread/goal/updated: its objective, status, budget, tokens and time used), and what to say of it: as it stands,
 * while it's active ("Codex's goal: 12,400 tokens, 3 min so far"), and when its status changes ("Codex's goal is
 * complete: ..."). Portable C. */
#ifndef C3_CODEX_GOAL_H
#define C3_CODEX_GOAL_H
#include <stddef.h>

typedef struct {
    int set;                 /* it has one */
    char objective[600], status[24];   /* status: active, paused, blocked, usageLimited, budgetLimited, complete */
    long long budget, used, secs;      /* budget 0: none */
} CgGoal;

int cg_parse(const char *goal_json, CgGoal *g);   /* a ThreadGoal (JSON): 1 if it is one */
void cg_running(const CgGoal *g, char *out, size_t cap);    /* while it's active: "Codex's goal: 12,400 tokens of 200,000, 3 min so far" ("" otherwise) */
void cg_changed(const CgGoal *g, char *out, size_t cap);    /* its status, in words, for the thread: "Codex's goal is complete: List the files." */

#endif
