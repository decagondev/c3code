/* c3code work: what a loop does after an iteration (see loop_rules.h). */
#include "work/loop_rules.h"

LoopDecision loop_decide(const LoopFacts *f)
{
    if (f->marked && (!f->has_check || f->check_code == 0)) return LD_DONE;
    if (f->max_iter && f->iter >= f->max_iter) return LD_LIMIT_ITERATIONS;
    if (f->max_minutes && f->minutes >= f->max_minutes) return LD_LIMIT_TIME;
    if (f->max_cost > 0 && f->cost >= f->max_cost) return LD_LIMIT_COST;
    if (f->stall_limit && f->stall >= f->stall_limit) return LD_STUCK;
    return LD_NEXT;
}

const char *loop_decision_reason(LoopDecision d, int has_check)
{
    switch (d) {
    case LD_DONE: return has_check ? "the agent said it's done and the check passes" : "the agent said it's done";
    case LD_LIMIT_ITERATIONS: return "reached the iteration limit";
    case LD_LIMIT_TIME: return "reached the time limit";
    case LD_LIMIT_COST: return "reached the cost limit";
    case LD_STUCK: return "several iterations in a row changed nothing";
    default: return "";
    }
}
