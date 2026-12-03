/* c3code work: what Claude Code did to the repository (roadmap 91), in words. Claude Code 2.1.334 says it twice: a
 * `vcs_state_changed` system message as each git command ends (kind: commit, push, merge, rebase; a signal to look at
 * the repository again), and the Bash tool's result's `gitOperation` (commit {sha, kind, branch}, push {branch},
 * branch {ref, action}, pr {number, url, action, changed}), which says exactly what was done. Portable C. */
#ifndef C3_AGENT_GIT_H
#define C3_AGENT_GIT_H
#include <stddef.h>

struct cJSON;
enum { AG_COMMIT = 1, AG_PUSH = 2, AG_BRANCH = 4, AG_PR = 8 };

/* What a gitOperation says was done, as one sentence ("Claude Code committed fc86089 on main and pushed main.");
 * which parts it had (AG_*), 0 when there's nothing to say (none, or a pull request gh had nothing to do to). */
int ag_words(const struct cJSON *op, char *out, size_t cap);
/* A vcs_state_changed message's kind ("commit", "push", "merge", "rebase"; another kind is still a change) and branch
 * ("" when it wasn't said). 1 if the line is one. */
int ag_vcs(const struct cJSON *msg, char *kind, size_t kcap, char *branch, size_t bcap);

#endif
