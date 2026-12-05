/* c3code work: a pull request's CI checks (roadmap 105), as the desktop says them (features/ci_checks): `gh pr checks
 * --json name,state,bucket,link` read into what's said and which runs failed, and the message that hands the failure to
 * the agent with the end of each failed run's log (`gh run view <run> --log-failed`). Portable C. */
#ifndef C3_CI_CHECKS_H
#define C3_CI_CHECKS_H
#include <stddef.h>

typedef struct {
    int ok;                       /* gh answered with the checks (else its words are what's said) */
    int pass, fail, pending;
    char failing[600];            /* the failing checks' names, ", " between */
    char runs[2][24]; int nruns;  /* the failed GitHub Actions runs, at most two, for their logs */
} CiResult;

/* gh's answer (its output, NULL if it couldn't run) into r: 1 if it was the checks. */
int ci_parse(const char *gh_out, CiResult *r);
/* What the thread says: "CI: 1 failing (build), 1 passed, 0 pending", "CI: 2 passed, 1 still running", "CI: all 3 checks
 * passed"; when gh didn't answer with the checks, "CI: " and its own words on one line. */
void ci_summary(const CiResult *r, const char *gh_out, char *out, size_t cap);
/* The message for the agent when a check failed (malloc'd; NULL when none did): what failed, then each log's end
 * (logs[k] for runs[k], NULL when it couldn't be had; at most r->nruns of them). */
char *ci_fix_message(const CiResult *r, char *const *logs);

#endif
