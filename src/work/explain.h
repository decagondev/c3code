/* c3code work: explaining a turn's changes from what is known for certain: what git says changed, which files the agent
 * edited (and how often), what it said about each, and the risk rules (git/risk_rules); riskiest first. Nothing invented.
 * Each front end supplies the inputs it has (the desktop: the turn's logged steps; the server: its entries). Portable C. */
#ifndef C3_EXPLAIN_H
#define C3_EXPLAIN_H

typedef struct { const char *path; int add, del, created, deleted; const char *diff; } ExplainChange;
typedef struct { char path[512]; int add, del, created, deleted, edits, risk; char risk_why[160]; char *words; } ExplainFile;
typedef struct { ExplainFile *f; int n, add, del; char *summary; } Explanation;

/* changes: what git says; edited: the paths the agent wrote to this turn (one per edit, any slashes, absolute or not);
 * texts: what it said this turn, in order (the last one is its summary). Returns the number of files. */
int explain_build(const ExplainChange *changes, int n, const char *const *edited, int nedited, const char *const *texts, int ntexts, Explanation *out);
char *explain_markdown(const Explanation *e);   /* a new string */
void explain_free(Explanation *e);

/* The request that has the agent walk you through its last turn's changes (roadmap 133; the desktop's). */
const char *explain_walk_prompt(void);

#endif
