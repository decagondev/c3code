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
    const char *settings;      /* Claude: its settings as JSON members (the sandbox's, where it compacts: roadmap 86), given as one --settings */
    const char *fallback;      /* Claude: another model for a turn whose model fails (roadmap 90); not given when it's the model itself */
    int allow_switch;          /* Claude: go on with a conversation started under another account or API key (--allow-account-switch, roadmap 163); only when resuming */
} AgentCmd;

int agent_cmd_claude(const AgentCmd *o, char *out, size_t cap);   /* its arguments; 1, or 0 if they wouldn't fit */
int agent_cmd_codex(const AgentCmd *o, char *out, size_t cap);
void agent_cmd_join_settings(char *out, size_t cap, const char *a, const char *b);   /* two sets of JSON members as one (roadmap 86) */
/* A project's MCP servers (its .mcp.json, {"mcpServers": ...}) as Codex's config (roadmap 78): {"mcp_servers": {name:
 * {"command", "args", "env", "cwd"} or {"url", "http_headers"}}}, for thread/start's, thread/resume's and thread/fork's
 * "config" (over stdin: nothing of them on its command line). A new string, or NULL if there are none. */
char *codex_mcp_config(const char *mcp_json);
char *codex_config(const char *mcp_json, const char *add_dirs);
/* ...with extra members (a JSON object: the sandbox policy's network, a local model's provider, roadmap 161) merged in, an
 * object into an object; and two such objects joined (NULL: neither has anything) */
char *codex_config_ex(const char *mcp_json, const char *add_dirs, const char *extra);
char *codex_extra_join(const char *a, const char *b);   /* thread/start's config: the MCP servers (roadmap 78) and the other repositories, writable in the folder sandbox (sandbox_workspace_write.writable_roots, 100); NULL: none */

#endif
