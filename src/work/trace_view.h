/* c3code work: the trace viewer's core (roadmap 23), portable. The turns work/trace recorded (a line of OTLP/JSON a
 * turn, in the data folder's traces/YYYY-MM-DD.jsonl) read back for people: newest first, each with its agent, model,
 * project, thread, when, how long, tokens, cost and how it ended, and its tool steps with their times; filtered by
 * agent, project, day, or only what failed; the totals; a turn's timeline as text (c3 tui; the desktop draws its own).
 * Nothing here sends anything anywhere. */
#ifndef C3_TRACE_VIEW_H
#define C3_TRACE_VIEW_H
#include <stddef.h>
#include "cJSON.h"

typedef struct { char name[64], kind[24]; long long start_ms, dur_ms; int failed; } TvStep;   /* start: from the turn's */
typedef struct {
    char trace_id[33], agent[32], provider[40], model[96], project[400], thread[64], conversation[128], error[200], day[11];
    unsigned long long start_ms;   /* wall clock */
    long long dur_ms, in_tokens, out_tokens, cache_tokens, total_tokens;   /* tokens: -1 not said */
    double cost;
    int failed, nsteps, failed_steps;
    TvStep *steps;
    char *input, *output;          /* when content was recorded (the conventions' messages' text), else NULL */
} TvTurn;
typedef struct { TvTurn *t; int n, cap; int more; } TvList;   /* more: there were more than were kept */
typedef struct {
    char agent[32];                /* "" any */
    char project[400];             /* "" any; a folder: it or inside it */
    char day[11];                  /* "" any; "2026-11-22" */
    int failed_only;
} TvFilter;

int tv_parse(const char *line, TvTurn *out);   /* one recorded turn; 0 if it isn't one */
void tv_turn_free(TvTurn *t);
int tv_match(const TvTurn *t, const TvFilter *f);
/* the turns in traces_dir that match (NULL: all), newest first, up to max (more is set if there were others) */
int tv_load(const char *traces_dir, const TvFilter *f, int max, TvList *out);
void tv_list_free(TvList *l);
int tv_days(const char *traces_dir, char (*days)[11], int max);   /* the days recorded, newest first */

typedef struct { int turns, failed, steps, failed_steps; long long dur_ms, in_tokens, out_tokens; double cost; } TvTotals;
void tv_totals(const TvList *l, TvTotals *out);
/* the agents and projects among them (each once, in the order first seen); how many */
int tv_agents(const TvList *l, char (*out)[32], int max);
int tv_projects(const TvList *l, char (*out)[400], int max);

/* words for numbers: "4.1 s", "2 min 5 s", "350 ms"; "1.2k", "3.4M"; "$0.0123" */
void tv_dur(long long ms, char *out, size_t cap);
void tv_tokens(long long n, char *out, size_t cap);
/* one line for a list: "12:04  claude  app  4.1 s  1.2k in / 300 out  $0.0123  2 steps  failed: interrupted" */
void tv_line(const TvTurn *t, char *out, size_t cap);
/* the turn as a timeline, width columns of bar: a header, then the turn and each step on a line of its own (a new
 * string, lines ending in \n) */
char *tv_timeline(const TvTurn *t, int width);
/* for an API: the list (each turn's steps if steps) and the totals */
cJSON *tv_to_json(const TvList *l, int steps);

#endif
