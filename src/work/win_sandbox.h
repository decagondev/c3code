/* c3code work: Codex's sandbox on Windows (roadmap 64). Whether it's set up (`windowsSandbox/readiness`: ready,
 * notConfigured, updateRequired) and how setting it up went (`windowsSandbox/setupStart`, then
 * `windowsSandbox/setupCompleted`), in words. Portable C. */
#ifndef C3_WIN_SANDBOX_H
#define C3_WIN_SANDBOX_H
#include <stddef.h>

enum { WS_READY, WS_NOT_SET_UP, WS_UPDATE, WS_UNKNOWN,   /* readiness */
       WS_SETUP_STARTED, WS_SETUP_DONE, WS_SETUP_FAILED };   /* setting it up */

/* readiness's status ("ready", "notConfigured", "updateRequired") as WS_*; anything else is WS_UNKNOWN */
int ws_status(const char *status);
/* What it means, in words: for the thread (WS_NOT_SET_UP, WS_UPDATE: what it means and how to set it up), and for the
 * agent doctor (each, short; why = Codex's error, for WS_UNKNOWN) */
void ws_thread_words(int ws, char *out, size_t cap);
void ws_doctor_words(int ws, const char *why, char *out, size_t cap);
/* Setting it up: WS_SETUP_STARTED (elevated: Windows asks), WS_SETUP_DONE, WS_SETUP_FAILED (why: Codex's error) */
void ws_setup_words(int ws, int elevated, const char *why, char *out, size_t cap);
/* windowsSandbox/setupStart's params: {"mode":"elevated"|"unelevated","cwd":folder}, malloc'd */
char *ws_setup_params(int elevated, const char *folder);

#endif
