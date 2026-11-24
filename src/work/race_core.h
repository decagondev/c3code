/* c3code work: a race's core (roadmap 3f-2a), portable: how much each attempt changed, what the judge is asked (every word as
 * the desktop always had it), reading its verdict, and the winner's commit message. It runs nothing: the front end runs git, the
 * judge's turn, the merge. */
#ifndef C3_RACE_CORE_H
#define C3_RACE_CORE_H
#include <stddef.h>

typedef struct { const char *agent, *diff, *untracked; int discarded; } RaceAttempt;   /* one attempt, for the judge */

/* "git diff --shortstat" and "git ls-files --others" (new files count too): files changed, lines added and removed. */
void race_stats_parse(const char *shortstat, const char *untracked, int *files, int *add, int *del);
char *race_judge_prompt(const char *task, const RaceAttempt *a, int n);   /* a new string */
/* The judge's reply: the first "WINNER: n" line (it may narrate before it), as an index (-1: no clear pick); *why: what follows. */
int race_parse_winner(const char *reply, int n, const char **why);
void race_commit_message(const char *agent, const char *task, char *out, size_t cap);   /* "Codex: the task" (no double quotes) */

#endif
