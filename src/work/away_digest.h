/* c3code: work/away_digest.h. "While you were away" (roadmap 123): since a time, by thread, what needs you, what went
 * wrong and what finished, in the desktop's words and order, as Markdown. Portable: the desktop and c3code-server build
 * it from what they know of each thread. */
#ifndef C3_AWAY_DIGEST_H
#define C3_AWAY_DIGEST_H

enum { AWAY_NONE = 0, AWAY_RUN, AWAY_EDIT, AWAY_QUESTION };   /* what a thread waits on */

typedef struct {
    const char *title, *agent;    /* as shown; the agent's name ("Claude Code") */
    int waits;                    /* AWAY_*: an approval to run, to edit, or a question */
    const char *what;             /* what it waits on (its first line is used) */
    const char *const *lines;     /* its log's JSON lines (any order; each with "c3ts") */
    int nlines;
    double spent;                 /* what it cost since then */
} AwayThread;

typedef struct { int needs, finished, problems; } AwayCounts;

/* The digest (a new string), or NULL when nothing happened since then (counts all 0). hint: a line after "Needs you"
 * (the front-end's way to the approvals), or NULL. */
char *away_digest(const AwayThread *t, int n, long long since, long long now, const char *hint, AwayCounts *out);

#endif
