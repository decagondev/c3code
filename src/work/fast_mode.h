/* c3code work: Fast, chosen for a thread (roadmap 89). Claude Code's fast mode (opted in by "fastMode":true in its
 * --settings at launch; it says fast_mode_state and why it's off in its init answer and each result) and Codex's fast
 * tier (serviceTier "priority", with each turn; thread/start answers the tier that applies). Portable C. */
#ifndef C3_FAST_MODE_H
#define C3_FAST_MODE_H
#include <stddef.h>

enum { FAST_AGENT = 0, FAST_ON = 1, FAST_OFF = 2 };   /* the thread's choice: left to the agent (nothing given), Fast, turned off */

int fast_choice_valid(int sel);
/* Claude Code's --settings member for the choice ("\"fastMode\":true" when Fast; "" otherwise). */
const char *fast_claude_settings(int sel);
/* Codex's serviceTier for the choice ("priority", "default"; NULL when it's left to Codex). */
const char *fast_codex_tier(int sel);
/* From one line of Claude Code's (its init answer, a result): fast_mode_state ("on", "off", "cooldown") and
 * fast_mode_disabled_reason ("" when none). 1 if the line says it. */
int fast_from_claude(const char *line, char *state, size_t scap, char *reason, size_t rcap);
/* Why it isn't on, in plain words, from Claude Code's reason ("" reason: it didn't say). */
void fast_reason_words(const char *reason, char *out, size_t cap);
/* Is a Codex tier the fast one? */
int fast_codex_is_fast(const char *tier);
/* What the thread says when its state changes. codex: Codex (else Claude Code); sel: the choice; on: running fast;
 * state/reason: Claude Code's (NULL for Codex); words: Codex's words for its fast tier, if known. "" when nothing needs
 * saying (not chosen, and not running fast). */
void fast_state_words(int codex, int sel, int on, const char *state, const char *reason, const char *words, char *out, size_t cap);
/* What the thread says when the choice is changed. running: its session is running; busy: a turn runs. */
void fast_choice_words(int codex, int sel, int running, int busy, const char *words, char *out, size_t cap);

#endif
