/* c3code work: a turn's changes where there's no git (roadmap 76): from the agent itself. Codex's turn/diff/updated (the
 * turn's unified diff, counted: its files, the lines added and removed) or Claude Code's rewind_files dry run for the
 * turn's own message (its filesChanged, insertions and deletions); said as git's change summary is
 * ("2 files changed, +12 −3"). Portable C. */
#ifndef C3_TURN_CHANGES_H
#define C3_TURN_CHANGES_H
#include <stddef.h>

#define TC_MAX 50
typedef struct { char path[300]; int add, del; } TcFile;   /* add/del -1: not said per file (Claude Code's totals only) */
typedef struct { TcFile f[TC_MAX]; int n, files, add, del; } TcSummary;   /* n listed (at most TC_MAX), files all of them */

int tc_from_diff(const char *diff, TcSummary *s);           /* a unified diff: 1 if it changed anything */
int tc_from_rewind(const char *result_json, TcSummary *s);  /* a RewindFilesResult (a dry run): 1 if it changed anything */
void tc_line(const TcSummary *s, char *out, size_t cap);     /* "2 files changed, +12 −3" */

#endif
