/* c3code work: a review's findings (roadmap 166), one shape for every review: where, how serious, what kind, what's
 * wrong, a replacement for the lines if there is one, and what to ask an agent to fix it. This holds the reviewer's
 * prompt, reads its reply, and saves the findings with their states. A reply that doesn't fit is kept as text, so
 * nothing the reviewer said is lost. Portable C. */
#ifndef C3CODE_REVIEW_FINDINGS_H
#define C3CODE_REVIEW_FINDINGS_H

#include <stddef.h>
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

typedef struct RfReview {
    RfFinding *f;
    int n;
    int skipped;             /* entries in the reply that weren't usable findings */
    char *text;              /* the whole reply, unless it was only findings and every one was read; else NULL */
} RfReview;

/* The reply's shape, in words, for a prompt that asks for findings. */
const char *rf_reply_shape(void);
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

#define RF_EVERY RF_NSEVERITY   /* rf_shows: everything, the resolved and dismissed too */
/* Is it in a list filtered to this severity and worse? (A resolved or dismissed one only with RF_EVERY.) */
int rf_shows(const RfFinding *f, int severity);
/* "3 findings (1 critical, 2 minor)", "no findings". */
void rf_counts(const RfReview *r, char *out, size_t cap);
/* A numbered list, for an agent or a thread (a new string). */
char *rf_markdown(const RfReview *r);
/* Which row of a file's diff shows this line of the new file: rows count from the first "@@" (a diff with none: the
 * rows are the file's lines). -1: not shown. */
int rf_diff_row(const char *diff, int line);

/* A review's prompt with the findings' shape asked for too (a new string); gate: the review gate's, whose verdict
 * stays on the first line. */
char *rf_prompt_also(const char *prompt, int gate);
/* The states of saved findings (rf_to_json's object; NULL is nothing): the state named (-1: none), one set by its
 * place (1 if there), and the open ones marked sent. */
int rf_state_of(const char *name);
int rf_json_set_state(cJSON *saved, int i, int state);
void rf_json_sent(cJSON *saved);
/* For saving with a thread: a new object, and back (1 if it was one). */
cJSON *rf_to_json(const RfReview *r);
int rf_from_json(const cJSON *j, RfReview *r);

#endif
