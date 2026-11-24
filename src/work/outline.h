/* c3code work: an outline of a long thread, from its log and nothing else: each turn's request (its first line), its
 * result as recorded (files changed, the checks, an error), and up to two of the agent's own sentences that state a
 * decision ("I'll use...", "instead of..."), quoted. Each turn knows its log line, to jump to. Portable C (cJSON). */
#ifndef C3_OUTLINE_H
#define C3_OUTLINE_H

typedef struct { int line, failed, ndec; char request[160], result[200], decision[2][220]; } OutlineTurn;

int outline_build(char **lines, int n, OutlineTurn *out, int max);   /* the turns, in order; how many */
char *outline_markdown(const OutlineTurn *t, int n);               /* for reading, copying, a handoff (a new string) */

#endif
