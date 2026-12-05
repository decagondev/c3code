/* c3code work: a thread's spending limit (roadmap 108). See thread_budget.h. */
#include "work/thread_budget.h"
#include <stdio.h>

int tb_check(Budget *b, double spent, char *out, size_t cap)
{
    if (cap) out[0] = 0;
    if (b->budget <= 0) return 0;
    if (!b->warned && spent >= b->budget * 0.8 && spent < b->budget) {
        b->warned = 1;
        snprintf(out, cap, "This thread has used 80%% of its spending limit ($%.2f of $%.2f).", spent, b->budget);
    }
    if (!b->hit && spent >= b->budget) {
        b->hit = b->warned = 1;
        snprintf(out, cap, "This thread reached its spending limit ($%.2f; $%.2f spent): nothing more is sent until you raise it.", b->budget, spent);
        return 1;
    }
    return 0;
}

int tb_refuses(const Budget *b, double spent, char *out, size_t cap)
{
    if (b->budget <= 0 || spent < b->budget) return 0;
    snprintf(out, cap, "Not sent: this thread has reached its spending limit ($%.2f; $%.2f spent). Raise it to go on.", b->budget, spent);
    return 1;
}

void tb_set(Budget *b, double budget, double spent, char *out, size_t cap)
{
    b->budget = budget > 0 ? budget : 0;
    b->warned = b->budget > 0 && spent >= b->budget * 0.8;
    b->hit = b->budget > 0 && spent >= b->budget;
    if (b->budget > 0) snprintf(out, cap, "Spending limit: $%.2f ($%.2f spent so far).", b->budget, spent);
    else snprintf(out, cap, "No spending limit for this thread.");
}
