/* c3code: work/agent_doctor.h. The agent doctor's probes (roadmap 129; the desktop's features/doctor before): an agent's
 * version, and whether it answers, through the shared protocol cores (Codex's app-server; ACP), with nothing that costs
 * tokens; and the report's lines for them, in the desktop's words. Portable: the desktop and c3code-server use it. */
#ifndef C3_AGENT_DOCTOR_H
#define C3_AGENT_DOCTOR_H

#include <stddef.h>

enum { AD_CODEX = 1, AD_ACP = 2 };   /* how to talk to it (Claude Code: no handshake without a real turn) */

typedef struct {
    int started; char start_err[160];   /* its process started in its agent mode, or why not */
    int state;                          /* Codex: 0 no answer, 1 it answers, 2 refused. ACP: 0 no answer, 1 refused, 2 signing in failed, 3 ready (a session opened), 4 a session refused, 5 a session didn't answer */
    char refused[320];                  /* the refusal's words (Codex refused; ACP's session refused) */
    char account[600]; int signed_out;  /* Codex: the sign-in line (`account/read`), and whether it says signed out */
    char *sandbox;                      /* Codex: windowsSandbox/readiness's reply, when asked (NULL: not asked, or no answer) */
} AdProbe;

/* Starts the agent (cmd: its agent mode's command line), asks, and stops it: blocks (run it on a worker). auth: the ACP
 * sign-in method to use if it asks ("" none); cwd: where an ACP session opens. */
void ad_probe(int kind, const char *cmd, const char *auth, const char *cwd, int ask_sandbox, AdProbe *r);
void ad_probe_free(AdProbe *r);

/* The first line of what cmd (its `--version`) prints ("" if nothing). Blocks. */
void ad_version(const char *cmd, char *out, size_t cap);

/* Codex's answer to account/read as the doctor's line: signed in (which account), or signed out and how to sign in. */
void ad_codex_account(const char *reply, char *line, size_t cap);

/* The handshake's lines, as the desktop's report says them (Codex: its answer and the sign-in line). */
void ad_lines(int kind, const AdProbe *r, char *out, size_t cap);

#endif
