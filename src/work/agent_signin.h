/* c3code work: signing an agent in from c3code (roadmap 52), as a conversation with the agent, portable. The front end
 * starts the agent on its own (Claude Code: `claude -p --input-format stream-json --output-format stream-json`; Codex:
 * `codex app-server`), writes what si_start and si_line put in out, opens the page si_line gives (SI_URL), and keeps the
 * process until SI_DONE or SI_FAILED (its callback is on this computer, in that process).
 *  - Claude Code: `claude_authenticate` (loginWithClaudeAi) answers with an automaticUrl (its callback on this computer)
 *    and a manualUrl; `claude_oauth_wait_for_completion` answers when it ends, either way (an error says why).
 *  - Codex: `initialize`, `initialized`, `account/login/start` (chatgpt) answers with an authUrl; `account/login/completed`
 *    says how it went; then `account/read`, to say which account.
 * Checked against Claude Code 2.1.332 and Codex 0.164.0, signed out, at no cost. */
#ifndef C3_AGENT_SIGNIN_H
#define C3_AGENT_SIGNIN_H
#include <stddef.h>

enum { SI_NONE, SI_URL, SI_DONE, SI_FAILED };

typedef struct {
    int codex;            /* 0 Claude Code, 1 Codex */
    int step;
    char out[1200];       /* lines to write to the agent now, each with its newline ("" none) */
    char url[2400];       /* SI_URL: the sign-in page to open */
    char words[700];      /* SI_DONE / SI_FAILED: what to say */
    char login_id[96];    /* Codex's, to cancel it */
    /* remote (c3code-server, roadmap 52b: the agent runs where no browser opens): Claude Code's manualUrl, whose page shows a
     * code to paste back (needs_code; si_code sends it, with the state its link carries); Codex's device code (code: what
     * to type at url) */
    int remote, needs_code;
    char code[64], state[200];
} SignIn;

/* The first lines (in out). version: c3code's, for Codex's clientInfo. */
void si_start(SignIn *s, int codex, const char *version);
void si_start_remote(SignIn *s, int codex, const char *version);   /* the same, for an agent on another computer (52b) */
/* Claude Code, remote: the code its page showed ("code#state", or the code alone), pasted back (in out). 0 if it isn't
 * waiting for one, or the text is empty. */
int si_code(SignIn *s, const char *pasted);
/* A line from the agent: SI_* (what happened), and in out what to write now. Lines it doesn't wait for: SI_NONE. */
int si_line(SignIn *s, const char *line);
/* It ended before SI_DONE or SI_FAILED (the process stopped, or ten minutes went by): SI_FAILED, with words. */
int si_gave_up(SignIn *s, int timed_out);
/* What to say for an agent signed in from a terminal (the ACP agents): its command in k_prov_signin's words
 * ("Sign in first: run  grok  once in a terminal..."), the text between "run  " and the next two spaces ("" if none). */
void si_terminal_command(const char *signin_words, char *out, size_t cap);

#endif
