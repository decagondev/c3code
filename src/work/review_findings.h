/* c3code work: a review's findings (roadmap 166), one shape for every review: where, how serious, what kind, what's
 * wrong, a replacement for the lines if there is one, and what to ask an agent to fix it. This holds the reviewer's
 * prompt, reads its reply, and saves the findings with their states. A reply that doesn't fit is kept as text, so
 * nothing the reviewer said is lost. Portable C. */
#ifndef C3CODE_REVIEW_FINDINGS_H
#define C3CODE_REVIEW_FINDINGS_H

#include "cJSON.h"

#define RF_MAX 200   /* findings kept from one review */

enum { RF_CRITICAL, RF_MAJOR, RF_MINOR, RF_TRIVIAL, RF_NSEVERITY };
enum { RF_SECURITY, RF_CORRECTNESS, RF_DATA, RF_STABILITY, RF_PERFORMANCE, RF_MAINTAINABILITY, RF_NCATEGORY };
enum { RF_OPEN, RF_SENT, RF_ADDRESSED, RF_RESOLVED, RF_DISMISSED, RF_NSTATE };   /* (git/review_notes' states, and dismissed) */

typedef struct {
    char *file;              /* inside the repository */
    int line, end_line;      /* 0, 0: the whole file */
    int severity, category, state;
    char *title, *explanation;
    char *replacement;       /* new text for lines line..end_line; NULL: none offered; "": delete them */
    char *fix_prompt;        /* what to ask an agent */
} RfFinding;

typedef struct {
    RfFinding *f;
    int n;
    int skipped;             /* entries in the reply that weren't usable findings */
    char *text;              /* the whole reply, unless it was only findings and every one was read; else NULL */
} RfReview;

/* The reviewer's prompt (a new string): the project's rules (may be NULL), the diff (cut, and said), the reply's shape. */
char *rf_prompt(const char *rules, const char *diff);
/* A reply (may be NULL) into r. Never fails: what can't be read stays in r->text. Returns r->n. */
int rf_parse(const char *reply, RfReview *r);
void rf_free(RfReview *r);
/* Most serious first, then by file and line. */
void rf_sort(RfReview *r);

const char *rf_severity_name(int severity);
const char *rf_category_name(int category);
const char *rf_state_name(int state);

/* For saving with a thread: a new object, and back (1 if it was one). */
cJSON *rf_to_json(const RfReview *r);
int rf_from_json(const cJSON *j, RfReview *r);

#endif
