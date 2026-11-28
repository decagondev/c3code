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

#endif
