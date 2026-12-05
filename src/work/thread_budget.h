/* c3code work: a thread's spending limit (roadmap 108), as the desktop keeps it (features/thread_budget, core/session.c):
 * a warning once at 80%, the limit reached once (nothing more is sent until it's raised), and the words. Portable C. */
#ifndef C3_THREAD_BUDGET_H
#define C3_THREAD_BUDGET_H
#include <stddef.h>

typedef struct { double budget; int warned, hit; } Budget;   /* budget 0: none */

/* After the thread's cost changed: what to say now ("" nothing), once each: the warning at 80%, the limit reached. 1 if
 * it's reached now (a turn under way stops). */
int tb_check(Budget *b, double spent, char *out, size_t cap);
/* A message about to be sent: 1 if it's refused (the limit reached), with why. */
int tb_refuses(const Budget *b, double spent, char *out, size_t cap);
/* The limit set (0 none): what the thread says; the warning and the limit are as they now stand. */
void tb_set(Budget *b, double budget, double spent, char *out, size_t cap);

#endif
