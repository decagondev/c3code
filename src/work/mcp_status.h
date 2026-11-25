/* c3code work: MCP servers that didn't start (roadmap 45), portable. Claude Code's `system` `init` message lists each
 * server it was given and its status (connected, failed, needs-auth, pending, disabled); Codex sends
 * `mcpServer/startupStatus/updated` (starting, ready, failed or cancelled; an error; reauthenticationRequired). This
 * reads both, and words a server that failed, or needs signing in, with what fixes it. */
#ifndef C3_MCP_STATUS_H
#define C3_MCP_STATUS_H
#include <stddef.h>

typedef struct cJSON cJSON;

enum { MS_OK, MS_STARTING, MS_FAILED, MS_SIGNIN, MS_OFF };

typedef struct { char name[80]; int state; char error[300]; } McpSt;

/* Claude Code's init message: up to max servers, how many */
int ms_from_claude_init(const cJSON *init, McpSt *out, int max);
/* Codex's `mcpServer/startupStatus/updated` params: 1 if read */
int ms_from_codex(const cJSON *params, McpSt *out);
/* A server that failed or needs signing in, as words (empty otherwise). agent: "Claude", "Codex"; its command: "claude" /
 * "codex". "The MCP server github needs signing in, so Claude can't use its tools: run claude mcp login github." */
void ms_words(const McpSt *s, const char *agent, const char *command, char *out, size_t cap);

#endif
