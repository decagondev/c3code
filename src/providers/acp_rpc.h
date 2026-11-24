/* c3code providers: the Agent Client Protocol (Grok, OpenCode, Cursor) as plain events. Portable C (uses cJSON).
 * Shared by the headless server now, and by the Windows app's ACP provider later. */
#ifndef C3_ACP_RPC_H
#define C3_ACP_RPC_H

typedef struct cJSON cJSON;

typedef enum { AC_READY, AC_AUTHED, AC_SESSION, AC_TEXT, AC_THOUGHT, AC_TOOL, AC_PERMISSION, AC_TURN_DONE, AC_ERROR, AC_TOOL_UPDATE, AC_PLAN, AC_MODE, AC_OPTIONS, AC_REQUEST, AC_RESPONSE } AcKind;

typedef struct {
    AcKind kind;
    char *text;                   /* a chunk of text or thought; a tool's title; what a permission is for; an error (new strings) */
    char id[160];                 /* AC_SESSION: the session id */
    char *request_id;             /* AC_PERMISSION: the request's id as JSON, for ac_permission_answer (new string) */
    char opt_allow[64], opt_always[64], opt_deny[64];   /* AC_PERMISSION: the agent's option ids ("" if not offered) */
    int file;                     /* AC_PERMISSION: the tool edits files */
    int command;                  /* AC_PERMISSION: the tool runs a command (text is the command line) */
    int failed;                   /* AC_TURN_DONE: not a normal end of turn (cancelled, refused, error) */
    int can_load, can_resume;     /* AC_READY: what the agent can do with an earlier session */
    int auth;                     /* AC_READY: it offers the authentication method asked for */
    char item_id[128];            /* AC_TOOL / AC_TOOL_UPDATE: the tool call, to match its start and its updates */
    char tool_kind[24];           /* AC_TOOL: the agent's kind ("read", "edit", "execute"...) */
    char *body;                   /* AC_TOOL / AC_TOOL_UPDATE: a diff, or output; AC_PLAN: the entries, one a line, "x " done / "> " now / "  " to do;
                                   * AC_OPTIONS: the agent's options, as JSON; AC_SESSION: its modes and models, as JSON, if it said (new strings) */
    int status;                   /* AC_TOOL_UPDATE: 0 still going, 1 done, 2 failed */
    int images;                   /* AC_READY: it takes images in a prompt */
    int rid;                      /* AC_ERROR: the request that failed; AC_RESPONSE: the front end's request it answers */
} AcEvent;

typedef struct { int next, rpc_init, rpc_auth, rpc_session, rpc_prompt; } AcConn;

/* Lines for the agent's stdin (new strings, without the newline). */
char *ac_initialize(AcConn *c);
char *ac_authenticate(AcConn *c, const char *method);
char *ac_session_new(AcConn *c, const char *cwd);
char *ac_session_open(AcConn *c, const char *session_id, const char *cwd, int use_load);   /* session/load, or session/resume */
char *ac_prompt(AcConn *c, const char *session_id, const char *text);
/* MCP servers for a session: .mcp.json's {"mcpServers": {...}} as ACP's list (a new cJSON array; empty if none). */
cJSON *ac_mcp_from_json(const char *mcp_json);
char *ac_session_new_mcp(AcConn *c, const char *cwd, const cJSON *mcp);
char *ac_session_open_mcp(AcConn *c, const char *session_id, const char *cwd, int use_load, const cJSON *mcp);
typedef struct { const char *mime, *data; } AcImage;   /* "image/png", base64 */
char *ac_prompt_images(AcConn *c, const char *session_id, const char *text, const AcImage *im, int n);
char *ac_cancel(const char *session_id);
char *ac_answer(const char *request_id_json, const char *result_json);   /* an answer to the agent's request (the front end's) */
char *ac_error_answer(const char *request_id_json, int code, const char *message);
char *ac_call(AcConn *c, const char *method, const char *params_json, int *id);   /* any request (a model, a mode...); *id: its id */
char *ac_permission_answer(const char *request_id_json, const char *option_id);   /* NULL: cancelled */

/* A session/request_permission request already parsed (id and params): fills e as AC_PERMISSION. Deny prefers
 * "reject once" over "reject always", so refusing never forbids the tool for good by accident. */
void ac_permission_from(const cJSON *id, const cJSON *params, AcEvent *e);

/* A line from the agent: its events (up to max). want_auth: the authentication method to look for (or NULL). */
int ac_parse(AcConn *c, const char *line, const char *want_auth, AcEvent *ev, int max);
void ac_free(AcEvent *ev, int n);

#endif
