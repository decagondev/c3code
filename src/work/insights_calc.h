/* c3code work: cost and cache arithmetic for the insights view. Portable C, no platform headers. */
#ifndef C3_INSIGHTS_CALC_H
#define C3_INSIGHTS_CALC_H

typedef struct { double in, cached, cache_write, out, cost; } TurnUsage;   /* cached < 0: the agent doesn't report it */

typedef struct {
    int turns, cache_known, flagged;
    double input, cached, cache_write, output, cost;
    double read_total;   /* input + cached + cache writes: everything the model read */
    double cache_share;  /* cached / read_total (0..1), when known */
    double median_cost;
} UsageSummary;

/* Totals, the share read from the cache, and which turns were expensive (more than twice the median, over a cent,
 * with at least three turns). hot (n entries, may be NULL) gets 1 for each expensive turn. */
void usage_summarise(const TurnUsage *t, int n, UsageSummary *out, int *hot);

/* The report (Markdown, malloc'd), in the desktop's words (features/insights, roadmap 110): the totals and the share read
 * from the cache, a row per turn (whens[i] and models[i] may be NULL), the dear turns marked and why, and the cache and
 * context advice (ctx_share: how full the context is, 0..1; 0 not known). */
char *usage_report(const char *title, const TurnUsage *t, const char *const *whens, const char *const *models, int n, double ctx_share);

#endif
