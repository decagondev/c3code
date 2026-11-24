/* c3code work: what a typed request means ("switch to codex", "new worktree thread for the login bug", "show me what
 * failed"): rules, no model. An intent, its argument, and the words to show before anything is done. Portable C. */
#ifndef C3_INTENT_H
#define C3_INTENT_H

enum { IN_NONE, IN_SWITCH_AGENT, IN_MODE, IN_NEW_THREAD, IN_NEW_WORKTREE, IN_NEEDS_ME, IN_REVIEW, IN_OUTLINE, IN_CONTEXT,
       IN_UNDO, IN_REWIND, IN_STOP, IN_FIND, IN_COMMIT };
typedef struct { int kind, agent;   /* agent: an index into the names given, or -1 */
                 char arg[200];     /* the task, the mode, what to find, the commit message */
                 char preview[320]; } Intent;   /* "New worktree thread with Codex: the login bug" */

/* agents: the agents' names, lower case ("claude", "codex", ...), and how many. modes: the modes' names. */
int intent_parse(const char *text, const char *const *agents, int nagents, const char *const *modes, int nmodes, Intent *out);

/* A quick model's answer to "which of these commands did they mean?": the one its last line names, exactly (case, quotes,
 * a bullet or a full stop aside), or -1 ("NONE", or anything that isn't one of them: nothing is guessed). */
int intent_pick(const char *reply, const char *const *names, int n);

#endif
