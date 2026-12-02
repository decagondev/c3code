/* c3code work: what's in an agent's context, as far as c3code can know: the instruction files that agent reads (and
 * their size), the conversation, what c3code added; against the total the agent reports. The rest of that total (its
 * own system prompt, its tools) isn't visible to c3code, and the report says so. Portable C. */
#ifndef C3_CONTEXT_REPORT_H
#define C3_CONTEXT_REPORT_H
#include <stddef.h>

enum { CA_CLAUDE, CA_CODEX, CA_GEMINI, CA_COPILOT, CA_CURSOR, CA_OTHER };
enum { CK_INSTRUCTIONS, CK_CONVERSATION, CK_ADDED, CK_TOOLS };
typedef struct { int kind; char name[160], path[600]; size_t bytes; int count; } CtxSource;   /* count: e.g. MCP servers */
typedef struct { CtxSource s[24]; int n; double used, window; } CtxReport;

/* The instruction files this agent reads, relative to the project's top (and, for user ones, home): up to max. */
int context_instruction_files(int agent, const char **project, int max, const char **user, int umax, int *nuser);
void context_add(CtxReport *r, int kind, const char *name, const char *path, size_t bytes, int count);
size_t context_tokens(size_t bytes);   /* a rough estimate: about four bytes a token */
char *context_markdown(const CtxReport *r);   /* the report (a new string) */
/* Claude Code's own account of its context (roadmap 59): get_context_usage's answer (the response's JSON) as the report
 * (a new string), or NULL if it isn't one. */
char *context_claude_markdown(const char *response_json);
/* How full, by Claude Code's own measure (roadmap 85): from get_context_usage's answer, the tokens it holds (used), the
 * window it fills (maxTokens: an auto-compact window lowers it) and where it compacts by itself (compact_at: its
 * autoCompactThreshold; -1 when it won't compact; 0 when it didn't say). 1 if the answer gives a window. */
int context_fill(const char *response_json, double *used, double *window, double *compact_at);
/* The meter's words: "Context 42%", then " \xC2\xB7 compacts at 92%" or " \xC2\xB7 won't compact" when that's known. */
void context_fill_words(double used, double window, double compact_at, char *out, size_t cap);
/* Is it getting full? 0 no; 1 yes, and it won't compact by itself (80% of the window, as before, when where it compacts
 * isn't known either); 2 it will compact by itself soon (within a tenth of the window of where it does). */
int context_getting_full(double used, double window, double compact_at);

/* Where Claude Code compacts, chosen for a thread (roadmap 86): "" Claude Code's own setting (nothing given), a window in
 * tokens ("300000"), "auto" (the window tuned for the model) or "off". */
extern const char *const k_compact_choices[];   /* the choices offered, "" first; NULL-ended */
int compact_choice_valid(const char *choice);
/* Its settings for --settings, as JSON members ("\"autoCompactWindow\":300000"); "" for Claude Code's own. 1 if any. */
int compact_choice_settings(const char *choice, char *out, size_t cap);
/* In words: "Claude Code's own setting", "a 300K window", "the window tuned for the model", "auto-compact off". */
void compact_choice_words(const char *choice, char *out, size_t cap);
/* What a change from one choice to another needs: 0 nothing, 1 auto-compact turned off or on in the running session
 * (apply_flag_settings: *on says which), 2 the session started again (its window is given only at launch). */
int compact_choice_change(const char *from, const char *to, int *on);

#endif
