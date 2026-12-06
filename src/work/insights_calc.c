/* c3code work: cost and cache arithmetic (see insights_calc.h). */
#include "work/insights_calc.h"
#include <stdio.h>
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

static void md_put(char **b, size_t *len, size_t *cap, const char *s)
{
    size_t k = 0;
    while (s[k]) k++;
    if (*len + k + 1 > *cap) { *cap = (*len + k + 1) * 2; *b = realloc(*b, *cap); }
    for (size_t i = 0; i <= k; i++) (*b)[*len + i] = s[i];
    *len += k;
}

char *usage_report(const char *title, const TurnUsage *t, const char *const *whens, const char *const *models, int n, double ctx_share)   /* (roadmap 110) */
{
    size_t len = 0, cap = 1024;
    char *md = malloc(cap), line[700];
    md[0] = 0;
    snprintf(line, sizeof line, "# Cost and cache: %.300s\n\n", title ? title : "");
    md_put(&md, &len, &cap, line);
    if (n <= 0) { md_put(&md, &len, &cap, "No finished turns yet.\n"); return md; }
    int *hot = calloc((size_t)n, sizeof *hot);
    UsageSummary us;
    usage_summarise(t, n, &us, hot);
    if (us.cache_known && us.read_total > 0)
        snprintf(line, sizeof line, "**%d turns**  \xC2\xB7  $%.3f  \xC2\xB7  %.0fk tokens read, **%.0f%% from the cache**  \xC2\xB7  %.0fk written\n\n",
                 n, us.cost, us.read_total / 1000, 100.0 * us.cached / us.read_total, us.output / 1000);
    else snprintf(line, sizeof line, "**%d turns**  \xC2\xB7  $%.3f  \xC2\xB7  %.0fk tokens  \xC2\xB7  this agent doesn't report cache use\n\n", n, us.cost, (us.input + us.output) / 1000);
    md_put(&md, &len, &cap, line);
    md_put(&md, &len, &cap, "| # | When | Model | Input | From cache | Cache write | Output | Cost |\n|---|---|---|---|---|---|---|---|\n");
    int flagged = 0;
    for (int i = 0; i < n; i++) {
        char cached[32];
        if (t[i].cached < 0) snprintf(cached, sizeof cached, "?"); else snprintf(cached, sizeof cached, "%.1fk", t[i].cached / 1000);
        if (hot[i]) flagged++;
        snprintf(line, sizeof line, "| %d | %.40s | %.60s | %.1fk | %s | %.1fk | %.1fk | %s$%.3f%s |\n", i + 1, whens && whens[i] ? whens[i] : "", models && models[i] ? models[i] : "",
                 t[i].in / 1000, cached, t[i].cache_write / 1000, t[i].out / 1000, hot[i] ? "**" : "", t[i].cost, hot[i] ? "** \xE2\x9A\xA0" : "");
        md_put(&md, &len, &cap, line);
    }
    md_put(&md, &len, &cap, "\n");
    if (flagged) { snprintf(line, sizeof line, "%d turn%s cost more than twice the usual (\xE2\x9A\xA0). Big file reads, long tool output or a cold cache are the usual causes.\n\n", flagged, flagged == 1 ? "" : "s"); md_put(&md, &len, &cap, line); }
    if (us.cache_known && us.read_total > 50000 && us.cached / us.read_total < 0.5)
        md_put(&md, &len, &cap, "Less than half of the input came from the cache. Pauses of more than about five minutes between turns let it expire; "
                                "keeping related work in one sitting (or compacting before a long break) helps.\n\n");
    if (ctx_share > 0.6) md_put(&md, &len, &cap, "The context is over 60% full: every turn re-sends it, so compacting now makes the remaining turns cheaper.\n\n");
    free(hot);
    return md;
}
