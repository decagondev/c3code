/* c3code work: what a loop does after an iteration. Portable C, no platform headers. */
#ifndef C3_LOOP_RULES_H
#define C3_LOOP_RULES_H

typedef enum { LD_NEXT, LD_DONE, LD_LIMIT_ITERATIONS, LD_LIMIT_TIME, LD_LIMIT_COST, LD_STUCK } LoopDecision;

typedef struct {
    int marked;          /* the agent ended its reply with the done marker */
    int has_check;       /* a check command is set */
    int check_code;      /* its exit code after this iteration (0 = passed) */
    int iter, max_iter;  /* iterations done, and the limit (0 = none) */
    int stall, stall_limit;   /* iterations in a row without changes, and the limit (0 = none) */
    int minutes, max_minutes;
    double cost, max_cost;
} LoopFacts;

/* Done (marked, and the check passes if there is one), a limit, stuck, or on to the next iteration, in that order. */
LoopDecision loop_decide(const LoopFacts *f);

/* Why, in a few words (for the transcript and the Loops board). */
const char *loop_decision_reason(LoopDecision d, int has_check);

#endif
