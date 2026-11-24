/* c3code work: a race's core (see race_core.h). */
#include "work/race_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static int number_before(const char *o, const char *word)   /* "3 files changed": the 3 */
{
    const char *p = strstr(o, word);
    if (!p) return 0;
    const char *q = p;
    while (q > o && q[-1] >= '0' && q[-1] <= '9') q--;
    return atoi(q);
}

void race_stats_parse(const char *shortstat, const char *untracked, int *files, int *add, int *del)
{
    *files = *add = *del = 0;
    if (shortstat) { *files = number_before(shortstat, " file"); *add = number_before(shortstat, " insertion"); *del = number_before(shortstat, " deletion"); }
    for (const char *c = untracked; c && *c; c++) if (*c == '\n') (*files)++;   /* new files count too */
}

char *race_judge_prompt(const char *task, const RaceAttempt *a, int n)
{
    size_t cap = 60000, len = 0;
    char *pr = malloc(cap);
    len = (size_t)snprintf(pr, cap,
        "Several agents attempted the same task, each in its own copy of the project. Compare their changes and recommend one. "
        "Judge correctness first, then completeness, then how clean and small the change is. Don't change any files.\n\n"
        "Your first line must be exactly \"WINNER: <number>\". Then, in a few lines: why it wins, and the main weakness of each "
        "of the others.\n\nThe task:\n%.4000s\n", task ? task : "(not recorded)");
    for (int i = 0; i < n && len < cap - 1; i++) {
        if (a[i].discarded) len += (size_t)snprintf(pr + len, cap - len, "\nAttempt %d (%s): discarded.\n", i + 1, a[i].agent);
        else len += (size_t)snprintf(pr + len, cap - len, "\n--- Attempt %d (%s) ---\nNew files:\n%.800s\nThe diff:\n%.9000s\n", i + 1, a[i].agent,
                                     a[i].untracked && *a[i].untracked ? a[i].untracked : "(none)", a[i].diff && *a[i].diff ? a[i].diff : "(no changes)");
        if (len >= cap - 1) len = cap - 1;
    }
    return pr;
}

int race_parse_winner(const char *reply, int n, const char **why)
{
    *why = "";
    for (const char *p = reply; p && *p; ) {   /* the first "WINNER: n" line */
        const char *nl = strchr(p, '\n');
        while (*p == ' ' || *p == '*' || *p == '`' || *p == '#') p++;
        if (!strncasecmp(p, "WINNER:", 7)) {
            int pick = atoi(p + 7) - 1;
            *why = nl ? nl + 1 : "";
            return pick >= 0 && pick < n ? pick : -1;
        }
        p = nl ? nl + 1 : NULL;
    }
    return -1;
}

void race_commit_message(const char *agent, const char *task, char *out, size_t cap)
{
    snprintf(out, cap, "%s: %.200s", agent, task ? task : "race");
    for (char *c = out; *c; c++) if (*c == '"') *c = '\'';
}
