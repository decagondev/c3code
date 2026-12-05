/* c3code work: what the agents say while they work that isn't the reply (roadmap 43), as words, portable. Read from:
 *  - Claude Code's `system` messages: `permission_denied` (auto mode's classifier, a rule, the mode or a hook refused an
 *    action), `model_refusal_fallback` (it changed model after a refusal), `model_fallback` (the turn's model failed and it went on with the other, roadmap 90), `informational` (info, notice, suggestion or
 *    warning) and `session_writes_lost` (a full disk: the session can't be resumed);
 *  - Codex's notifications: `model/rerouted`, `warning` and `deprecationNotice`;
 *  - a hook that failed or blocked (roadmap 47): Claude Code's `hook_response` (with --include-hook-events), Codex's
 *    `hook/completed`; one that succeeded isn't said.
 * The front ends show the words: in the thread, the trace (a refused step) and what needs you (a session lost). */
#ifndef C3_AGENT_SAY_H
#define C3_AGENT_SAY_H
#include <stddef.h>

typedef struct cJSON cJSON;

enum { AS_NONE, AS_REFUSED, AS_SWITCHED, AS_NOTICE, AS_WARNING, AS_LOST, AS_HOOK, AS_LOCAL, AS_RESET, AS_MEMORY, AS_SIGNED_IN, AS_DECLINED };   /* AS_HOOK: a hook that failed or blocked (roadmap 47); AS_LOCAL: a local command's answer (48); AS_RESET: the conversation started again, its new id in id (49);
 * AS_MEMORY: the memories Claude recalled; AS_SIGNED_IN: an MCP server says what its link asked is done, its id in id (50);
 * AS_DECLINED: the model declined your request and no other model took it, the request's uuid in id: it goes back in the message box (72) */

/* Claude Code's message (the whole line, parsed): AS_* and the words; for AS_REFUSED, the refused step's tool_use_id
 * in id (to mark it in the trace). "Auto mode didn't allow Bash: it deletes files outside the project." */
int as_claude(const cJSON *msg, char *out, size_t cap, char *id, size_t idcap);
/* Codex's notification, by its method: AS_* and the words. "Codex switched from gpt-5.5 to gpt-5.5-mini: ..." */
int as_codex(const char *method, const cJSON *params, char *out, size_t cap);

/* What Auto mode couldn't check (roadmap 106): a `result`'s `permission_denials` that carry `auto_mode_unchecked`
 * (Claude Code 2.1.337: refused without its safety check, not judged unsafe), said once: which steps, how many each, and
 * what to do. 0 when there are none. *only: 1 if the result is an error for that alone (its `errors` end
 * "[auto_mode_unchecked]" and it's a "success" otherwise): it isn't a failed turn. */
int as_unchecked(const cJSON *result, char *out, size_t cap, int *only);

/* "Ask the agent to fix this" (roadmap 109): the request for an error, quoted, in the desktop's words (malloc'd). */
char *as_fix_request(const char *error);

int fallback_would_help(const char *result);   /* an error result another model would have taken (its model unavailable or overloaded: roadmap 90) */

#endif
