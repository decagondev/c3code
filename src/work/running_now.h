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
    char hook_out[120];            /* its last line of output so far (roadmap 92; "" none yet) */
    char goal[160];                /* Codex's own goal, while it's active (roadmap 77): what to say when nothing else is */
    char review[160];              /* Codex reviews the changes (roadmap 75): what of ("" not reviewing), said when nothing else is */
    char held[240];                /* Codex holds the reply for a safety check (roadmap 74): what to say ("" not held) */
    int thinking;                  /* the model thinks (roadmap 73): since the last step or reply */
    long long think_tokens;        /* Claude Code: about how many tokens so far (thinking_tokens; 0 not said) */
    char think_sum[300], think_head[160];   /* Codex: its summary so far, and its heading once it has one ("Checking the build script") */
} RunNow;

void rn_clear(RunNow *r);
void rn_step(RunNow *r, const char *id, const char *summary, long long now_ms);   /* a step started */
void rn_progress(RunNow *r, const char *id, const char *tool, double secs, long long now_ms);   /* Claude Code: tool_progress */
void rn_output(RunNow *r, const char *id, const char *delta);   /* Codex: a command's output, as it comes; an MCP tool's progress message (roadmap 74) */
void rn_step_done(RunNow *r, const char *id);   /* (a step that isn't this one: no change) */
void rn_hook(RunNow *r, const char *event, const char *name);   /* a hook started; NULL event: it ended. A name that is the event and a matcher ("PreToolUse:Bash") is said as "the PreToolUse hook for Bash" */
void rn_hook_output(RunNow *r, const char *output);   /* Claude Code: hook_progress, all its output so far: its last line is said (roadmap 92) */
void rn_think_tokens(RunNow *r, long long estimated);   /* Claude Code: thinking_tokens, as it comes (roadmap 73) */
void rn_think_text(RunNow *r, const char *delta);       /* Codex: its reasoning summary, as it comes; its first line's heading (**...**) is said */
void rn_think_raw(RunNow *r);                           /* Codex: its reasoning as text, as it comes (a local model, roadmap 102): thinking; no heading is said from it */
void rn_think_part(RunNow *r);                          /* Codex: a new part of its summary: a new heading to come */
void rn_think_done(RunNow *r);                          /* it stopped thinking: a reply, or its reasoning done */
void rn_held(RunNow *r, const char *const *reasons, int n);   /* Codex holds the reply for a safety check, for these reasons (none: not said why); n < 0: no longer held (roadmap 74) */

/* What to say, as of now_ms: a hook first (with its last line of output); then a held reply; then thinking (with its heading, or about how much so far); then the step, with its last line of output, or how long so far once it's
 * been 3 seconds; "" when there's nothing to say. 1 if there is. */
int rn_words(const RunNow *r, long long now_ms, char *out, size_t cap);

#endif
