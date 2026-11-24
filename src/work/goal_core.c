/* c3code work: goals (see goal_core.h). */
#include "work/goal_core.h"
#include "git/git_core.h"
#include "platform/platform.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <stdarg.h>

const char *const k_goal_marker = "GOAL DONE";

typedef struct { char *b; size_t len, cap; } Sb;
static void sb_add(Sb *s, const char *t, size_t n)
{
    if (s->len + n + 1 > s->cap) { s->cap = (s->len + n + 1) * 2 + 64; s->b = realloc(s->b, s->cap); }
    memcpy(s->b + s->len, t, n);
    s->len += n;
    s->b[s->len] = 0;
}
static void sb_s(Sb *s, const char *t) { sb_add(s, t, strlen(t)); }
static void sb_fmt(Sb *s, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void sb_fmt(Sb *s, const char *fmt, ...)
{
    char line[2000];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    sb_s(s, line);
}

void goal_init(GoalCore *g, const char *objective, const char *done_when)
{
    memset(g, 0, sizeof *g);
    snprintf(g->objective, sizeof g->objective, "%s", objective ? objective : "");
    snprintf(g->done_when, sizeof g->done_when, "%s", done_when ? done_when : "");
    g->last_total = -1;
}

void goal_free(GoalCore *g) { free(g->journal); g->journal = NULL; }

static void journal_add(GoalCore *g, int iter, const char *text)
{
    size_t have = g->journal ? strlen(g->journal) : 0, add = strlen(text) + 24;
    char *j = malloc(have + add + 1);
    size_t L = (size_t)snprintf(j, have + add + 1, "%s%d: %s\n", g->journal ? g->journal : "", iter, text);
    if (L > GOAL_JOURNAL) {   /* its start goes, at a line */
        const char *cut = j + L - GOAL_JOURNAL, *nl = strchr(cut, '\n');
        if (nl) cut = nl + 1;
        memmove(j, cut, strlen(cut) + 1);
    }
    free(g->journal);
    g->journal = j;
}

static const char *after_word(const char *line, const char *word)   /* "PROGRESS: x" (bold, a list's dash allowed) -> "x" */
{
    while (*line == ' ' || *line == '*' || *line == '-' || *line == '>' || *line == '#') line++;
    size_t n = strlen(word);
    if (strncasecmp(line, word, n)) return NULL;
    line += n;
    while (*line == '*') line++;
    if (*line != ':') return NULL;
    line++;
    while (*line == ' ' || *line == '*') line++;
    return line;
}

int goal_reply(GoalCore *g, int iter, const char *reply, double cost, long long now)
{
    int added = 0;
    g->claimed = 0;
    g->progress[0] = 0;
    for (const char *p = reply ? reply : ""; *p;) {
        const char *e = strchr(p, '\n');
        if (!e) e = p + strlen(p);
        char line[1200];
        snprintf(line, sizeof line, "%.*s", (int)(e - p < 1199 ? e - p : 1199), p);
        p = *e ? e + 1 : e;
        size_t L = strlen(line);
        while (L && (line[L - 1] == '\r' || line[L - 1] == ' ' || line[L - 1] == '*')) line[--L] = 0;
        const char *v;
        if ((v = after_word(line, "PROGRESS")) && *v) { journal_add(g, iter, v); snprintf(g->progress, sizeof g->progress, "%.299s", v); }
        else if ((v = after_word(line, "MILESTONE")) && *v && g->nm < GOAL_MILESTONES) {
            GoalMilestone *m = &g->m[g->nm++];
            m->iter = iter;
            m->at = now;
            m->cost = cost;
            snprintf(m->text, sizeof m->text, "%.299s", v);
            char jl[340];
            snprintf(jl, sizeof jl, "milestone: %.300s", v);
            journal_add(g, iter, jl);
            added++;
        }
        if (strstr(line, k_goal_marker)) g->claimed = 1;
    }
    return added;
}

void goal_checks(GoalCore *g, int passed, int total, const char *summary)
{
    g->last_passed = passed;
    g->last_total = total;
    snprintf(g->last_summary, sizeof g->last_summary, "%.299s", summary ? summary : "");
}

char *goal_prompt(const GoalCore *g, int iter, const char *const *check_names, int nchecks, const char *report, int fresh)
{
    Sb s = { 0 };
    sb_fmt(&s, "You're working toward a goal over many turns (this is turn %d%s).\n\nThe goal:\n%s\n", iter,
           fresh && iter > 1 ? ", in a fresh session: what's below is all you know of the turns before" : "", g->objective);
    sb_s(&s, "\nIt's done when ");
    if (nchecks) {
        sb_s(&s, "these checks pass (they run after every turn):");
        for (int i = 0; i < nchecks; i++) sb_fmt(&s, "%s %s", i ? "," : "", check_names[i]);
        sb_s(&s, g->done_when[0] ? ", and " : ".\n");
    }
    if (g->done_when[0]) sb_fmt(&s, "%s%s\n", nchecks ? "" : "", g->done_when);
    else if (!nchecks) sb_s(&s, "the goal is met, as you judge it.\n");
    if (g->journal && *g->journal) { sb_s(&s, "\nWhere things stand (the goal's journal, turn by turn):\n"); sb_s(&s, g->journal); }
    if (g->nm) {
        sb_s(&s, "\nMilestones reached:");
        for (int i = 0; i < g->nm; i++) sb_fmt(&s, "\n- %s (turn %d)", g->m[i].text, g->m[i].iter);
        sb_s(&s, "\n");
    }
    if (g->last_total > 0) {
        sb_fmt(&s, "\nThe checks after the last turn: %d of %d passed (%s).\n", g->last_passed, g->last_total, g->last_summary);
        if (report && *report && g->last_passed < g->last_total) { sb_s(&s, "What failed:\n"); sb_add(&s, report, strlen(report) > 6000 ? 6000 : strlen(report)); sb_s(&s, "\n"); }
    }
    sb_fmt(&s, "\nDo the next useful piece of work toward the goal. End your reply with:\n"
               "PROGRESS: <one line: what this turn did>\n"
               "MILESTONE: <one line, only when a real milestone was reached>\n"
               "and, only when the goal is fully met, a line saying %s. c3code commits a checkpoint after every turn: "
               "don't switch branches.\n", k_goal_marker);
    return s.b;
}

int goal_checkpoint(GoalCore *g, const char *folder, int iter)
{
    int code;
    free(git_run(folder, NULL, &code, "add -A"));
    if (code != 0) return -1;
    if (!git_is_dirty(folder)) return 0;
    char msg[600], mp[1200];
    snprintf(msg, sizeof msg, "Goal checkpoint %d%s%.400s\n", iter, g->progress[0] ? ": " : "", g->progress);
    snprintf(mp, sizeof mp, "%s%c.git-c3-goal-msg", folder, pl_sep());
    pl_write_file(mp, msg, strlen(msg));
    free(git_run(folder, NULL, &code, "reset -q -- .git-c3-goal-msg"));
    char *o = git_run(folder, NULL, &code, "-c user.name=c3code -c user.email=c3code@localhost commit -q -F \"%s\"", mp);
    pl_delete_file(mp);
    free(o);
    if (code != 0) return -1;
    char *sha = git_run(folder, NULL, &code, "rev-parse --short HEAD");
    if (g->ncp >= GOAL_CHECKPOINTS) { memmove(g->cp, g->cp + 1, sizeof g->cp[0] * (GOAL_CHECKPOINTS - 1)); g->ncp--; }
    GoalCheckpoint *c = &g->cp[g->ncp++];
    memset(c, 0, sizeof *c);
    c->iter = iter;
    c->passed = g->last_passed;
    c->total = g->last_total;
    size_t L = sha ? strcspn(sha, "\r\n") : 0;
    snprintf(c->sha, sizeof c->sha, "%.*s", (int)(L < 15 ? L : 15), sha ? sha : "");
    snprintf(c->text, sizeof c->text, "%.199s", g->progress[0] ? g->progress : "(no progress line)");
    free(sha);
    return 1;
}

int goal_rollback(GoalCore *g, const char *folder, int k, char *err, size_t cap)
{
    if (k < 0 || k >= g->ncp) { snprintf(err, cap, "There's no checkpoint %d.", k + 1); return 0; }
    int code;
    char *o = git_run(folder, NULL, &code, "reset -q --hard %s", g->cp[k].sha);
    if (code != 0) { snprintf(err, cap, "git couldn't go back: %.200s", o ? o : ""); free(o); return 0; }
    free(o);
    free(git_run(folder, NULL, &code, "clean -q -fd"));
    char jl[300];
    snprintf(jl, sizeof jl, "went back to checkpoint %d (turn %d): what came after it was dropped", k + 1, g->cp[k].iter);
    journal_add(g, g->cp[k].iter, jl);
    g->ncp = k + 1;
    return 1;
}

char *goal_report(const GoalCore *g, const char *name, const char *state, int iter, int minutes, int max_minutes, double spent, double budget)
{
    Sb s = { 0 };
    sb_fmt(&s, "# Goal: %s\n\n%s\n\n", name && *name ? name : "a goal", g->objective);
    sb_fmt(&s, "**%s** after %d turn%s \xC2\xB7 %dh%02dm", state ? state : "", iter, iter == 1 ? "" : "s", minutes / 60, minutes % 60);
    if (max_minutes > 0) sb_fmt(&s, " of %dh%02dm", max_minutes / 60, max_minutes % 60);
    sb_fmt(&s, " \xC2\xB7 $%.2f", spent);
    if (budget > 0) sb_fmt(&s, " of $%.2f", budget);
    sb_s(&s, "\n\n## Done means\n\n");
    if (g->done_when[0]) sb_fmt(&s, "%s\n\n", g->done_when);
    if (g->last_total > 0) sb_fmt(&s, "The checks: %d of %d pass (%s).\n", g->last_passed, g->last_total, g->last_summary);
    else if (g->last_total == 0) sb_s(&s, "No checks: the project has no definition of done (.c3code/done.json).\n");
    else sb_s(&s, "The checks haven't run yet.\n");
    sb_s(&s, "\n## Milestones\n\n");
    for (int i = 0; i < g->nm; i++) sb_fmt(&s, "- %s (turn %d, $%.2f)\n", g->m[i].text, g->m[i].iter, g->m[i].cost);
    if (!g->nm) sb_s(&s, "- None yet.\n");
    sb_s(&s, "\n## Checkpoints\n\n");
    for (int i = 0; i < g->ncp; i++) {
        sb_fmt(&s, "%d. `%s` turn %d: %s", i + 1, g->cp[i].sha, g->cp[i].iter, g->cp[i].text);
        if (g->cp[i].total > 0) sb_fmt(&s, " (checks %d/%d)", g->cp[i].passed, g->cp[i].total);
        sb_s(&s, "\n");
    }
    if (!g->ncp) sb_s(&s, "- None yet: nothing has changed.\n");
    sb_s(&s, "\n## Journal\n\n");
    sb_s(&s, g->journal && *g->journal ? "```text\n" : "- Empty.\n");
    if (g->journal && *g->journal) { sb_s(&s, g->journal); sb_s(&s, "```\n"); }
    return s.b;
}

cJSON *goal_to_json(const GoalCore *g)
{
    cJSON *o = cJSON_CreateObject(), *m = cJSON_AddArrayToObject(o, "milestones"), *c = cJSON_AddArrayToObject(o, "checkpoints");
    cJSON_AddStringToObject(o, "objective", g->objective);
    cJSON_AddStringToObject(o, "done_when", g->done_when);
    cJSON_AddStringToObject(o, "journal", g->journal ? g->journal : "");
    cJSON_AddStringToObject(o, "progress", g->progress);
    cJSON_AddNumberToObject(o, "passed", g->last_passed);
    cJSON_AddNumberToObject(o, "total", g->last_total);
    cJSON_AddStringToObject(o, "summary", g->last_summary);
    for (int i = 0; i < g->nm; i++) {
        cJSON *x = cJSON_CreateObject();
        cJSON_AddNumberToObject(x, "iter", g->m[i].iter);
        cJSON_AddNumberToObject(x, "at", (double)g->m[i].at);
        cJSON_AddNumberToObject(x, "cost", g->m[i].cost);
        cJSON_AddStringToObject(x, "text", g->m[i].text);
        cJSON_AddItemToArray(m, x);
    }
    for (int i = 0; i < g->ncp; i++) {
        cJSON *x = cJSON_CreateObject();
        cJSON_AddNumberToObject(x, "iter", g->cp[i].iter);
        cJSON_AddNumberToObject(x, "passed", g->cp[i].passed);
        cJSON_AddNumberToObject(x, "total", g->cp[i].total);
        cJSON_AddStringToObject(x, "sha", g->cp[i].sha);
        cJSON_AddStringToObject(x, "text", g->cp[i].text);
        cJSON_AddItemToArray(c, x);
    }
    return o;
}

static void cp(char *dst, size_t cap, const cJSON *o, const char *k)
{
    const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k));
    snprintf(dst, cap, "%s", v ? v : "");
}
static int ni(const cJSON *o, const char *k) { return (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, k)); }

int goal_from_json(GoalCore *g, const cJSON *o)
{
    if (!cJSON_IsObject(o) || !cJSON_IsString(cJSON_GetObjectItemCaseSensitive(o, "objective"))) return 0;
    char ob[4000], dw[600];
    cp(ob, sizeof ob, o, "objective");
    cp(dw, sizeof dw, o, "done_when");
    goal_init(g, ob, dw);
    const char *j = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "journal"));
    if (j && *j) { size_t n = strlen(j); g->journal = malloc(n + 1); memcpy(g->journal, j, n + 1); }
    cp(g->progress, sizeof g->progress, o, "progress");
    cp(g->last_summary, sizeof g->last_summary, o, "summary");
    g->last_passed = ni(o, "passed");
    g->last_total = cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(o, "total")) ? ni(o, "total") : -1;
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "milestones")) {
        if (g->nm >= GOAL_MILESTONES) break;
        GoalMilestone *m = &g->m[g->nm++];
        m->iter = ni(x, "iter");
        m->at = (long long)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "at"));
        m->cost = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "cost"));
        cp(m->text, sizeof m->text, x, "text");
    }
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "checkpoints")) {
        if (g->ncp >= GOAL_CHECKPOINTS) break;
        GoalCheckpoint *c = &g->cp[g->ncp++];
        c->iter = ni(x, "iter");
        c->passed = ni(x, "passed");
        c->total = ni(x, "total");
        cp(c->sha, sizeof c->sha, x, "sha");
        cp(c->text, sizeof c->text, x, "text");
    }
    return 1;
}
