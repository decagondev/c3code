/* c3code work: everything that needs you (see focus.h). */
#include "work/focus.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp(const void *a, const void *b)
{
    const FocusItem *x = a, *y = b;
    if (x->priority != y->priority) return x->priority - y->priority;
    return x->since < y->since ? -1 : x->since > y->since;   /* the oldest first: nothing waits for ever */
}

int focus_items(const FocusThread *t, int n, FocusItem *out, int max)
{
    int k = 0;
    for (int i = 0; i < n && k < max; i++) {
        FocusItem it;
        memset(&it, 0, sizeof it);
        it.id = t[i].id;
        it.since = t[i].since;
        if (t[i].approval) { it.kind = FI_APPROVAL; it.priority = 1; snprintf(it.reason, sizeof it.reason, "wants your approval"); }
        else if (t[i].question) { it.kind = FI_QUESTION; it.priority = 1; snprintf(it.reason, sizeof it.reason, "asks you a question"); }
        else if (t[i].not_done) { it.kind = FI_NOT_DONE; it.priority = 2; snprintf(it.reason, sizeof it.reason, "isn't done: its checks fail"); }
        else if (t[i].ci_failing) { it.kind = FI_CI_FAILING; it.priority = 2; snprintf(it.reason, sizeof it.reason, "CI is failing"); }
        else if (t[i].lost) { it.kind = FI_LOST; it.priority = 2; snprintf(it.reason, sizeof it.reason, "can't be resumed: its session couldn't be saved"); }
        else if (t[i].task_failed) { it.kind = FI_TASK_FAILED; it.priority = 2; snprintf(it.reason, sizeof it.reason, "a background task failed"); }
        else if (t[i].mcp) { it.kind = FI_MCP; it.priority = 2; snprintf(it.reason, sizeof it.reason, "an MCP server didn't start"); }
        else if (t[i].error) { it.kind = FI_ERROR; it.priority = 3; snprintf(it.reason, sizeof it.reason, "stopped with an error"); }
        else if (t[i].unread) { it.kind = FI_UNREAD; it.priority = 4; snprintf(it.reason, sizeof it.reason, "finished: a reply you haven't read"); }
        else continue;
        out[k++] = it;
    }
    qsort(out, (size_t)k, sizeof *out, cmp);
    return k;
}

static int hm(const char *s, int *m)   /* "HH:MM" to minutes; chars used, or 0 */
{
    int h, mm, used = 0;
    if (sscanf(s, "%2d:%2d%n", &h, &mm, &used) != 2 || h < 0 || h > 23 || mm < 0 || mm > 59) return 0;
    *m = h * 60 + mm;
    return used;
}

int quiet_hours_valid(const char *spec)
{
    int a, b, u;
    if (!spec || !(u = hm(spec, &a)) || spec[u] != '-') return 0;
    int v = hm(spec + u + 1, &b);
    return v && !spec[u + 1 + v] && a != b;
}

int quiet_hours_now(const char *spec, int m)
{
    if (!quiet_hours_valid(spec)) return 0;
    int a, b, u = hm(spec, &a);
    hm(spec + u + 1, &b);
    return a < b ? (m >= a && m < b) : (m >= a || m < b);   /* across midnight: 22:00-08:00 */
}
