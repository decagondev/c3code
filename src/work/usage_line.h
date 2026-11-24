/* c3code work: the cost of one turn, from one log line (Claude's result event, or c3's "done" event for the others).
 * Portable C (cJSON); the Usage and Spending windows read the logs through it. */
#ifndef C3_USAGE_LINE_H
#define C3_USAGE_LINE_H

/* 1 if the line ends a turn: its cost (USD), tokens and time (unix seconds, or -1 if it has none). */
int usage_line(const char *line, double *cost, double *tokens, long long *ts);
/* Whole days between two local dates (0: the same day). */
int usage_days_between(long long earlier, long long later);

#endif
