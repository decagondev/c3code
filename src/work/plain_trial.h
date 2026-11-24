/* c3code work: does the plain-language mode help? (roadmap 27), portable. One task run twice on the same agent, the mode
 * off and on, each in its own worktree; compared on what c3code already measures: the definition of done, the turns
 * and cost it took, what the explanation's risk rules flag in the change, the checker's score of the last reply, its
 * length, the change's size. The report says what differs and what doesn't, on this one task: one run of each, so it's
 * something to weigh, not a finding. The front end runs the sides and gathers the numbers. */
#ifndef C3_PLAIN_TRIAL_H
#define C3_PLAIN_TRIAL_H
#include <stddef.h>
#include "cJSON.h"

typedef struct {
    int level;                 /* work/plain_lang's (PL_OFF for the side without it) */
    int turns;                 /* turns it took (yours, and what c3code handed back) */
    double cost; int has_cost; /* what the agent said it cost */
    int done;                  /* the definition of done: 1 met, 0 not, -1 there isn't one */
    int done_rounds;           /* its failures handed back */
    int files, add, del;       /* the change */
    int risks;                 /* the risk rules' flags on it */
    int score, sentences, marked, words;   /* the checker, on the last reply (at the trial's level) */
} PtSide;

/* the report, markdown (a new string): a table, then what differs, then how far to trust it */
char *plain_trial_report(const char *task, const PtSide *off, const PtSide *on);
cJSON *plain_trial_json(const char *task, const PtSide *off, const PtSide *on);
/* how the sides compare on one measure: 1 the mode's side did better, -1 worse, 0 about the same */
int plain_trial_cmp(const PtSide *off, const PtSide *on, int measure);
enum { PT_DONE, PT_TURNS, PT_COST, PT_RISKS, PT_SCORE, PT_WORDS, PT_MEASURES };
const char *plain_trial_measure_name(int measure);

#endif
