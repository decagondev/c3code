/* c3code work: when an agent fails, say why (roadmap 32), portable. Two readings every front end shares:
 *  - how an agent's process ended: its exit code and what it wrote to stderr, as one message for the thread (the error
 *    line, not the stack) and, for the causes c3code knows, what fixes it;
 *  - Claude Code's sign-in: `claude auth status`'s JSON (loginExpiresAt, since Claude Code 2.1.318), and whether it's
 *    time to say so (from a week before; a sign-in can end up to three days before that time).
 * The front end runs the agent and `claude auth status`, keeps the stderr, and shows what this returns. */
#ifndef C3_AGENT_HEALTH_H
#define C3_AGENT_HEALTH_H
#include <stddef.h>

/* The message for a process that ended (a new string). agent: "Claude Code", "Codex"...; started: whether it had begun
 * its session (a failure before is "failed to start"); code: its exit code, or -1 if unknown; err: its stderr (or NULL).
 * "Claude Code stopped (exit code 1): Credit balance is too low" / "... (exit code 1), and didn't say why". */
char *agent_exit_message(const char *agent, int started, int code, const char *err);

/* What fixes it, for the causes c3code knows (NULL if none): signin is the agent's own sign-in command. */
const char *agent_exit_hint(const char *message, const char *signin);
/* Whether an agent's words say it is signed out, or its sign-in ended and couldn't be renewed (roadmap 51): "Failed to
 * authenticate: OAuth session expired...", "token_expired", "401 Unauthorized", "Not logged in"... */
int agent_signed_out(const char *message);
/* Claude Code's `error` code on an assistant message (roadmap 53), as what to say, with its fix: 1 if there's something
 * to say. synthetic: Claude Code wrote the message (no reply of its own), so an unknown code is said too, with its words. */
int agent_error_words(const char *code, const char *text, int synthetic, char *out, size_t cap);
/* Which account (roadmap 53), as a line for the thread: Claude Code's `account` (from `initialize`'s reply), Codex's
 * `account/read` result. 1 if there's an account to name ("Claude Code is signed in as me@example.com (Claude Max, Acme)"). */
typedef struct cJSON cJSON;
int agent_account_claude(const cJSON *account, char *out, size_t cap);
int agent_account_codex(const cJSON *result, char *out, size_t cap);
/* Claude Code refused set_model (roadmap 55): its error_code (and words) as what to say, with the fix. */
int agent_model_words(const char *model, const char *code, const char *error, char *out, size_t cap);

/* Claude Code's error result (roadmap 84): its `errors` (Claude Code's own words, one per line) into words, and the fix
 * for its `startup_failure_reason` into fix (empty if c3code has none). Flags: AR_WORDS if there are words, AR_STARTUP
 * if it didn't start (a reason given), AR_GONE if the conversation to resume is gone (`resume_target_not_found`, or
 * before Claude Code 2.1.334 the words "No conversation found with session ID"), AR_ACCOUNT if it stopped before going on
 * with another account's or API key's conversation (Claude Code 2.1.341: a reason naming an account, or words naming
 * --allow-account-switch; roadmap 163). 0: not an error result, or nothing said. */
enum { AR_WORDS = 1, AR_STARTUP = 2, AR_GONE = 4, AR_ACCOUNT = 8 };
int agent_result_failure(const cJSON *result, char *words, size_t wcap, char *fix, size_t fcap);

enum { AH_UNKNOWN, AH_FINE, AH_SOON, AH_ENDED, AH_SIGNED_OUT };   /* the sign-in */

typedef struct {
    int logged_in;        /* 1, 0, or -1 if the JSON didn't say */
    long long expires;    /* loginExpiresAt, in seconds since 1970 (UTC); 0 if none (an API key, a token, or older) */
    char method[32];      /* authMethod, if given */
    char email[160], org[120], plan[40];   /* which account, if it says (roadmap 53): email, orgName, subscriptionType */
} AhAuth;

/* `claude auth status`'s output (its JSON; the text after any lines before it): 1 if it read, 0 if not */
int agent_auth_parse(const char *out, AhAuth *a);
/* AH_*, and the message for it (empty for AH_FINE and AH_UNKNOWN): now in seconds since 1970 */
int agent_auth_state(const AhAuth *a, long long now, char *msg, size_t cap);
/* "2026-12-03T20:14:46.229Z" -> seconds since 1970, or 0 */
long long agent_iso_time(const char *s);

#endif
