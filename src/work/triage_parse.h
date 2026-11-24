/* c3code work: ticket triage text in and out. Portable C (uses cJSON), no platform headers. */
#ifndef C3_TRIAGE_PARSE_H
#define C3_TRIAGE_PARSE_H

/* Pasted tickets: blocks separated by blank lines or "---", else one per line. Tickets without "#id" get "#T1", "#T2"...
 * *out is a new array of new strings; returns how many. */
int triage_split(const char *text, char ***out);

/* The agent's reply: every line that is a JSON object with an "id" (numbers become strings), re-serialised.
 * *out is a new array of new strings; returns how many. */
int triage_results(const char *reply, char ***out);

/* "P0".."P3" -> 0..3; anything else 9 (sorts last). */
int triage_priority_rank(const char *priority);

void triage_free(char **v, int n);

#endif
