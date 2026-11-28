/* c3code work: how much of your plan is used (roadmap 58), asked of the agents themselves. Claude Code's get_usage
 * (skip_behaviors: only the plan's windows) and Codex's account/rateLimits/read, either in a running session or in a short
 * conversation of its own (a process started for it, as signing in does): the lines to write, the lines read, and what
 * they say, in words. Portable C. */
#ifndef C3_PLAN_USAGE_H
#define C3_PLAN_USAGE_H
#include <stddef.h>

enum { PU_NONE, PU_DONE, PU_FAILED };

typedef struct {
    int codex, step;
    long long now;            /* (epoch seconds: "resets in ...") */
    char out[600];            /* lines to write now (each ends in \n), or "" */
    char words[1600];         /* the answer, in words (PU_DONE), or why not (PU_FAILED) */
} PlanAsk;

/* A conversation of its own: what to write first (initialize, then the question) */
void pu_start(PlanAsk *p, int codex, const char *version, long long now);
/* One line from the agent: PU_NONE (nothing yet: write p->out, if any), PU_DONE or PU_FAILED (p->words) */
int pu_line(PlanAsk *p, const char *line);

/* The words, from an answer: Claude Code's get_usage response, Codex's GetAccountRateLimitsResponse (or the
 * RateLimitSnapshot of account/rateLimits/updated). 1 if it was one. */
int pu_claude_words(const char *response_json, long long now, char *out, size_t cap);
int pu_codex_words(const char *result_json, long long now, char *out, size_t cap);

/* When a window resets, from now, as words: "in 2 h 10 min", "in 3 days", "now" */
void pu_resets(long long at, long long now, char *out, size_t cap);
long long pu_iso_time(const char *iso);   /* "2026-11-28T15:00:00Z" (or with an offset; fractions ignored) as epoch seconds, or 0 */

#endif
