/* c3code work: what's running now (roadmap 66): the step that runs (its summary, since when; Claude Code's
 * tool_progress says its seconds so far), a Codex command's last line of output as it comes, and a hook while it runs;
 * and what to say of it, as of a moment ("Running Bash npm test: 42 s so far"). Portable C. */
#ifndef C3_RUNNING_NOW_H
#define C3_RUNNING_NOW_H
#include <stddef.h>

typedef struct {
    char step_id[96], step[200];   /* the step that runs ("" none): its id and summary ("Bash npm test") */
    long long step_since;          /* when it started (ms, the front end's clock: Claude Code's seconds so far, counted back) */
    char out[200];                 /* a Codex command's last line of output so far ("" none yet) */
    char hook[200];                /* a hook that runs ("" none): "the PreToolUse hook (lint)" */
} RunNow;

void rn_clear(RunNow *r);
void rn_step(RunNow *r, const char *id, const char *summary, long long now_ms);   /* a step started */
void rn_progress(RunNow *r, const char *id, const char *tool, double secs, long long now_ms);   /* Claude Code: tool_progress */
void rn_output(RunNow *r, const char *id, const char *delta);   /* Codex: a command's output, as it comes */
void rn_step_done(RunNow *r, const char *id);   /* (a step that isn't this one: no change) */
void rn_hook(RunNow *r, const char *event, const char *name);   /* a hook started; NULL event: it ended */

/* What to say, as of now_ms: a hook first; then the step, with its last line of output, or how long so far once it's
 * been 3 seconds; "" when there's nothing to say. 1 if there is. */
int rn_words(const RunNow *r, long long now_ms, char *out, size_t cap);

#endif
