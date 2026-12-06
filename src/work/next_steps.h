/* c3code work: what to do next after a turn (roadmap 111), as the desktop suggests it (features/next_steps): from what's
 * already known, no model call: the failing CI checks, changes no command in the turn tested, a risky change, a
 * worktree ready to commit and open a pull request, the spec's next item. Best first; the best one is a chip. Portable C. */
#ifndef C3_NEXT_STEPS_H
#define C3_NEXT_STEPS_H
#include <stddef.h>

enum { NS_CI, NS_TESTS, NS_RISK, NS_COMMIT, NS_SPEC };

typedef struct {
    int ci_failing;          /* the last CI check found failing checks */
    int changed;             /* files changed in the working copy (git's status) */
    int untested;            /* no command in the turn ran the tests */
    char risk_why[160];      /* the risk rules' reason for what changed ("" none) */
    char test_cmd[120];      /* the likely test command ("" unknown) */
    int worktree;            /* the thread works in its own worktree */
    char spec_next[200];     /* the spec's next item ("" none) */
} NsFacts;

typedef struct { int kind; char label[240]; } NsStep;

/* The steps due, best first, in the desktop's words ("Check and fix the failing CI", "Run the tests (npm test)", "Review
 * the risky change: ...", "Commit and open a pull request", "Next in the spec: ..."): how many (at most max). */
int ns_list(const NsFacts *f, NsStep *out, int max);
/* The chip: "Next: <the best>", and "  (+n)" when there are more. */
void ns_chip(const NsStep *s, int n, char *out, size_t cap);
/* 1 if one of a turn's commands (n of them) looks like a test run. */
int ns_ran_tests(const char *const *cmds, int n);
/* The likely test command, from the project's files in folder ("" when none is known). */
const char *ns_test_guess(const char *folder);
/* What's asked of the agent: "Run the tests (npm test) and fix anything that fails." */
void ns_test_message(const char *cmd, char *out, size_t cap);
/* A kind's name ("ci", "tests", "risk", "commit", "spec") and back (-1 unknown). */
const char *ns_kind_name(int kind);
int ns_kind(const char *name);

#endif
