/* c3code work: cost and cache arithmetic (see insights_calc.h). */
#include "work/insights_calc.h"
#include <stdlib.h>
#include <string.h>

static int cmp_d(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }

void usage_summarise(const TurnUsage *t, int n, UsageSummary *s, int *hot)
{
    memset(s, 0, sizeof *s);
    s->turns = n;
    double *costs = n ? malloc((size_t)n * sizeof *costs) : NULL;
    for (int i = 0; i < n; i++) {
        s->input += t[i].in;
        if (t[i].cached >= 0) { s->cached += t[i].cached; s->cache_known = 1; }
        s->cache_write += t[i].cache_write;
        s->output += t[i].out;
        s->cost += t[i].cost;
        costs[i] = t[i].cost;
    }
    s->read_total = s->input + s->cached + s->cache_write;
    s->cache_share = s->cache_known && s->read_total > 0 ? s->cached / s->read_total : 0;
    if (n) { qsort(costs, (size_t)n, sizeof *costs, cmp_d); s->median_cost = costs[n / 2]; }
    for (int i = 0; i < n; i++) {
        int h = t[i].cost > 0.01 && t[i].cost > 2 * s->median_cost && n > 2;
        if (hot) hot[i] = h;
        s->flagged += h;
    }
    free(costs);
}
