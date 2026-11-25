/* c3code work: an agent's usage limits and its retries, said (roadmap 42), portable. One reading of both agents':
 *  - Claude Code's `rate_limit_event` (its `rate_limit_info`: allowed, allowed_warning or rejected; which limit; how
 *    much is used; when it resets) and Codex's `account/rateLimits/updated` (a primary and a secondary window, each with
 *    usedPercent, its length and resetsAt);
 *  - Claude Code's `system` `api_retry` and Codex's `error` with willRetry, as one line for the thread's working line;
 *  - when to say a limit: a warning once per limit and window, a limit reached once, and again only when it changes.
 * The front end shows what this returns: the thread, its working line, and what needs you. */
#ifndef C3_AGENT_LIMITS_H
#define C3_AGENT_LIMITS_H
#include <stddef.h>

typedef struct cJSON cJSON;

enum { AL_FINE, AL_WARNING, AL_REACHED };

typedef struct {
    char agent[16];       /* "Claude", "Codex" */
    char which[40];       /* the limit, as words: "5-hour limit", "weekly limit", "weekly Opus limit", "extra usage" */
    int state;            /* AL_* */
    int used;             /* percent used, 0-100; -1 if the agent didn't say */
    long long resets;     /* when it resets, seconds since 1970 (UTC); 0 if not said */
    int extra;            /* Claude: extra usage is in use (it goes on past the limit, and costs) */
} AgentLimit;

/* Claude Code's `rate_limit_info` (from a `rate_limit_event`): 1 if read */
int al_from_claude(const cJSON *info, AgentLimit *out);
/* Codex's `rateLimits` (a RateLimitSnapshot, from `account/rateLimits/updated`): how many read (0-2), into out[2].
 * A window at 80% used or more is a warning; at 100%, or when the snapshot says a limit was reached, reached. */
int al_from_codex(const cJSON *snap, AgentLimit out[2]);

/* What to say: "Claude's 5-hour limit is reached, so it can't go on until then. It resets at 14:00 (in 2 h 10 min)." /
 * "Claude has used 85% of its
 * weekly limit. It resets on Thu 3 Dec at 09:00." / "Claude's 5-hour limit is reached; it goes on with extra usage,
 * which costs." now: seconds since 1970; local times use the C library's localtime. Empty for AL_FINE. */
void al_words(const AgentLimit *l, long long now, char *out, size_t cap);

/* An agent's limits as it last said them (up to max): l replaces the one of the same name, or goes if it's fine again */
void al_keep(AgentLimit *all, int *n, int max, const AgentLimit *l);
/* The first one reached that hasn't reset by now (NULL if none) */
const AgentLimit *al_reached(const AgentLimit *all, int n, long long now);

/* Whether to say this one now: once per limit, state and window; memo is the front end's, per agent (zeroed to start) */
typedef struct { char key[8][64]; int n; } AlMemo;
int al_should_say(AlMemo *m, const AgentLimit *l);

/* The working line while an agent retries: "Retrying, 2 of 10, in 8s: the API is overloaded." (a new string).
 * Claude: the `api_retry` message; Codex: the `error` notification's params, when willRetry (NULL otherwise). */
char *al_retry_claude(const cJSON *msg);
char *al_retry_codex(const cJSON *params);

#endif
