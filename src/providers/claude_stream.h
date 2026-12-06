/* c3code providers: Claude Code's stream-json protocol as plain events. Portable C (uses cJSON), no platform headers.
 * Shared by the headless server now, and by the Windows app's Claude provider later. */
#ifndef C3_CLAUDE_STREAM_H
#define C3_CLAUDE_STREAM_H

typedef struct cJSON cJSON;

typedef enum { CS_INIT, CS_TEXT, CS_TOOL, CS_TOOL_RESULT, CS_RESULT, CS_CONTROL, CS_PERMISSION, CS_WITHDRAWN, CS_ELICIT, CS_MODE, CS_LIMIT, CS_RETRY, CS_NOTE, CS_TASK, CS_MCP, CS_COMMANDS, CS_AGENT_ERROR, CS_PROGRESS, CS_GIT, CS_THOUGHT } CsKind;   /* CS_THOUGHT (roadmap 103): an assistant message's thinking block, its text in text */   /* CS_GIT (roadmap 91): input is a vcs_state_changed message (tool "vcs"), or a Bash result's gitOperation (tool "op") */   /* CS_PROGRESS: input is a tool_progress message, or a hook_started one (roadmap 66) */   /* CS_PERMISSION: it asks to use a tool (roadmap 36); CS_WITHDRAWN: it no longer waits for an answer to id */

typedef struct {
    CsKind kind;
    char *text;                   /* text, a tool's short summary, a tool result (cut short), the result's text (new strings) */
    char session[128];            /* CS_INIT: the session id (resume uses it) */
    char tool[64];                /* CS_TOOL: the tool's name */
    char id[96];                  /* CS_TEXT: its message's uuid (roadmap 72); CS_TOOL: its id; CS_TOOL_RESULT: the tool it answers (to pair them: traces); CS_CONTROL: an answer's request_id, the answer in input (roadmap 55) */
    char model[96];               /* CS_INIT: the model it runs */
    long long in_tokens, out_tokens, cache_read_tokens, cache_write_tokens;   /* CS_RESULT: what the turn used, if it said (cache writes: roadmap 110) */
    double cost, duration_ms;     /* CS_RESULT */
    int is_error;                 /* CS_RESULT / CS_TOOL_RESULT */
    int max_turns;                /* CS_RESULT: it stopped at the turn limit (offer to continue, not retry) */
    /* CS_PERMISSION (`can_use_tool`, with --permission-prompt-tool stdio): id is the request's id, tool the tool's name, text
     * what it wants ("Bash npm test"); input and suggest the tool's input and its suggested rules for "always" (JSON, new
     * strings, sent back with the answer); reason why it asks (ANSI escapes taken out) and reason_type ("classifier"...);
     * no_always: don't offer "always"; file: an edit. CS_WITHDRAWN: id is the request it withdrew. */
    char *input, *suggest;
    char reason[400], reason_type[24];
    int no_always, file;
    /* CS_ELICIT (an MCP server asks you, `elicitation`; roadmap 38): id the request's id, tool the server's name, text its
     * question; url_mode with url (a link to open); else input its form's schema and suggest the fields' order (JSON) */
    char *url;
    int url_mode;
    /* CS_PERMISSION for ExitPlanMode (roadmap 40): plan is set, text is the plan itself, plan_mode the mode Claude Code
     * suggests working in once it's approved ("" if none). CS_MODE: mode is the permission mode it says it's in now. */
    int plan;
    char plan_mode[24], mode[24];
    char elicit_id[96];        /* CS_ELICIT: the MCP server's own id for it (its `elicitation_complete` names it: roadmap 50) */
    /* CS_AGENT_ERROR (roadmap 53): an assistant message that carries `error`, its code in err ("authentication_failed",
     * "billing_error"...) and its words in text; synthetic: Claude Code wrote it (model "<synthetic>"), so it has no reply
     * of its own, and its text isn't sent as CS_TEXT. CS_RESULT: expires, its `credential_expires_at` ("" if none). */
    char err[40], expires[40];
    int synthetic;
    /* CS_LIMIT (`rate_limit_event`, roadmap 42): input is its `rate_limit_info` (JSON). CS_RETRY (`system` `api_retry`): input is
     * the whole message (JSON); work/agent_limits reads both. CS_NOTE (roadmap 43: `permission_denied`, `model_refusal_fallback`,
     * `informational`, `session_writes_lost`): input is the whole message (JSON), for work/agent_say. CS_TASK (roadmap 44: `task_*`,
     * `background_tasks_changed`): the same, for work/agent_tasks. CS_MCP (roadmap 45: an `init` that lists MCP servers): the same,
     * for work/mcp_status (it follows the CS_INIT). CS_COMMANDS (roadmap 48: `init`'s names, `commands_changed`, the reply to
     * c3code's `initialize`): the whole message, for work/agent_commands. */
} CsEvent;

/* One line from claude's stdout: the events in it (an assistant message may hold several blocks). Partial-message deltas
 * (stream_event) give none: callers that want live text read them on their own. Returns how many, up to max. */
int cs_parse(const char *line, CsEvent *ev, int max);
void cs_free(CsEvent *ev, int n);

/* A result message already parsed: fills e as CS_RESULT. Any "success..." subtype is a success. */
void cs_result_from(const cJSON *j, CsEvent *e);

/* Lines for claude's stdin (new strings): a user message, and an interrupt request. */
char *cs_user_message(const char *text, const char *session);
typedef struct { const char *media, *data; } CsImage;   /* "image/png", base64 */
char *cs_user_message_images(const char *text, const char *session, const CsImage *im, int n);   /* images first, then the text */
char *cs_interrupt(const char *request_id);
char *cs_user_message_next(const char *text, const char *session, const char *uuid);   /* a message while it works (roadmap 61): priority "next", taken at its next step; its uuid (roadmap 88), or NULL */
char *cs_cancel_async(const char *message_uuid);   /* cancel_async_message: one sent while it works, taken back while it waits (roadmap 88) */
int cs_cancel_answer(const char *response_json);   /* 1 if it was taken back; 0 if Claude Code had already taken it in */
enum { CS_LC_QUEUED = 1, CS_LC_STARTED, CS_LC_COMPLETED, CS_LC_CANCELLED };
int cs_lifecycle(const char *line, char *uuid, unsigned ucap);   /* a command_lifecycle line: CS_LC_* and its message's uuid; else 0 */
char *cs_stop_task(const char *task_id);
/* What runs in the foreground, sent to the background (roadmap 95): background_tasks, as Claude Code's own Ctrl+B, for the task
 * its tool_use started (NULL: all of them). Checked against Claude Code 2.1.336. Its answer: cs_background_answer. */
char *cs_background_tasks(const char *tool_use_id);
int cs_background_answer(const char *response_json);   /* 0 if it had already ended (backgrounded: false); 1 if it went (or all did) */
/* Claude Code's status (roadmap 96): get_status, the rows of its own /status screen (version, session, account, model,
 * servers...), each value as text. Checked against Claude Code 2.1.336. cs_status_text says the answer as lines: "Claude
 * Code's status", then each section's title and its rows ("label: value"), a blank line before each; NULL if it has no rows. */
char *cs_status(void);
char *cs_status_text(const char *response_json);
/* Claude Code moved to another folder (roadmap 97): set_cwd, its own /cd, with path; trusted: the folder Claude Code named
 * as needing trust, echoed exactly, once the person said yes (NULL: not yet). Checked against Claude Code 2.1.336.
 * cs_cwd_answer reads its answer: CWD_MOVED (out: the folder it runs in now), CWD_SAME (out: that folder), CWD_TRUST (out:
 * the folder to ask about, exactly), CWD_REFUSED (out: its own why: not there, a turn in progress...). */
enum { CWD_REFUSED = -1, CWD_SAME = 0, CWD_MOVED = 1, CWD_TRUST = 2 };
char *cs_set_cwd(const char *path, const char *trusted);
int cs_cwd_answer(const char *response_json, char *out, size_t cap);
/* A model or an effort, in a running session (roadmap 55): set_model (model NULL or "": the default), apply_flag_settings
 * (effortLevel), get_settings (what it applied). Checked against Claude Code 2.1.332. */
char *cs_set_model(const char *model);
char *cs_set_effort(const char *effort);
char *cs_set_autocompact(int on);   /* auto-compact off or on, in the running session (roadmap 86) */
char *cs_side_question(const char *question, const char *history_json);   /* a question on the side (roadmap 87): history, a JSON array of {question, response}, or NULL */
int cs_side_answer(const char *response_json, char **answer);   /* its answer: 1 and the text (malloc), else 0 */
char *cs_side_history_add(const char *history_json, const char *question, const char *response, int max);   /* (malloc) the history with this one added, at most max */
char *cs_set_mode(const char *mode);
char *cs_task_output(const char *task_id);
char *cs_context_usage(void);
char *cs_turn_changes(const char *user_message_id);   /* the turn's changes, where there's no git (roadmap 76): a dry run of rewind_files for its message ("c3-rwf-chg") */
char *cs_rewind_files(const char *user_message_id, int dry_run);   /* rewind_files (roadmap 71) */
char *cs_permission_rules(void);   /* list_permission_rules (roadmap 65) */
char *cs_context_fill(void);   /* how full, by its own measure, after each turn (roadmap 85) */
char *cs_hooks_listing(void);   /* get_hooks_listing (roadmap 62) */   /* get_context_usage, summary (roadmap 59) */   /* get_task_output (roadmap 60) */   /* set_permission_mode, in a running session (roadmap 57) */
char *cs_get_settings(void);
/* An MCP server's (roadmap 54): mcp_authenticate, mcp_reconnect, mcp_toggle (enabled 0/1; -1: none), mcp_status (server NULL) */
char *cs_mcp(const char *rid, const char *subtype, const char *server, int enabled);   /* stop one background task (roadmap 56) */
char *cs_initialize(const char *request_id);   /* the handshake the Agent SDK sends first: its reply lists the commands (roadmap 48) */
/* the answer to a CS_PERMISSION (roadmap 36): choice 0 allow, 1 always (with its suggested rules), 2 deny (a new string) */
char *cs_permission_answer(const char *request_id, int choice, const char *input_json, const char *suggest_json);
/* a deny that says why, in your words or c3code's (Claude reads it) */
char *cs_permission_deny(const char *request_id, const char *message);
/* the answer to a CS_ELICIT: action "accept" (with content, a JSON object), "decline" or "cancel" (a new string) */
char *cs_elicit_answer(const char *request_id, const char *action, const char *content_json);

/* The command-line arguments after the program name, for a permission mode and an optional session to resume. */
void cs_args(char *dst, unsigned cap, const char *mode, const char *resume_session);

#endif
