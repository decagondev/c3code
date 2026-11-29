/* c3code engine: each agent's command line, built in one place (roadmap 3d-3a) from one set of options, for the desktop
 * and c3code-server alike. A line that wouldn't fit is refused (0), never cut short: a cut could drop the project's MCP
 * servers or its sandbox. Portable C. */
#ifndef C3_AGENT_CMD_H
#define C3_AGENT_CMD_H
#include <stddef.h>

typedef struct {
    const char *mode;          /* Claude: its permission mode ("default", "plan"...) */
    const char *session;       /* Claude: a session to resume */
    const char *fork_from;     /* Claude: ...or one to continue under a new id */
    const char *fork_at;       /* Claude: ...up to this entry's uuid only (a rewind it remembers, roadmap 67) */
    const char *fork_drops;    /* Claude: ...the prompt uuid of the turn it drops (it checks that's all it drops) */
    const char *model, *effort;
    const char *add_dirs;      /* Claude: other folders it works in, one a line */
    const char *mcp_path;      /* Claude: the project's .mcp.json (it reads the file) */
    const char *mcp_json;      /* Codex: the project's .mcp.json, its text (as -c overrides) */
    const char *sandbox_args;  /* the sandbox plan's arguments (work/sandbox_policy), if any */
} AgentCmd;

int agent_cmd_claude(const AgentCmd *o, char *out, size_t cap);   /* its arguments; 1, or 0 if they wouldn't fit */
int agent_cmd_codex(const AgentCmd *o, char *out, size_t cap);
int codex_mcp_overrides(const char *mcp_json, char *out, size_t cap);   /* -c "mcp_servers.<name>.command=..." ...; 1, or 0 */

#endif
