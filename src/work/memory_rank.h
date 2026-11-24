/* c3code work: how related an earlier thread is to what you're asking now. Portable C.
 * Words (lower case, 3+ letters, common words left out) shared between the question and the thread's text, each
 * counted once per occurrence up to a cap, rarer-looking (longer) words weighing more. */
#ifndef C3_MEMORY_RANK_H
#define C3_MEMORY_RANK_H
double mem_score(const char *query, const char *doc);   /* 0: nothing in common */
#define MEM_SUGGEST_MIN 1.0   /* a related thread is suggested on its own from this score */
int mem_top(const double *score, int n, int *out, int max);   /* the best ones (score > 0), best first; how many */
/* what the agent is given: the earlier thread's title, what it was asked (lines), its last answer (a new string) */
char *mem_digest(const char *title, const char *asks, const char *last);
/* "Earlier threads in this project about "q":\n1. ..." for the ones in order (a new string); NULL when none */
char *mem_list(const char *query, const char *const *titles, const int *order, int n);
#endif
