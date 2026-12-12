/* c3code engine: one turn engine for every front end (roadmap 3d). The state machine around an agent's session: the
 * handshake (Codex's initialize and thread start, ACP's initialize, sign-in and session), a message waiting until the
 * session is ready, the agent's lines turned into events, approvals and their answers, stopping a turn, a turn's end, the
 * process ending. The agent's output is parsed by the shared parsers (providers/claude_stream, codex_rpc, acp_rpc); the
 * process is the platform's (pl_proc); what to do with each event is the front end's, through a TurnSink.
 * Portable C. Used by c3code-server (3d-1), then the desktop's providers (3d-2, 3d-3). */
#ifndef C3_ENGINE_TURN_H
#define C3_ENGINE_TURN_H
#include <stddef.h>

#include "providers/codex_rpc.h"
#include "providers/acp_rpc.h"
#include "providers/claude_stream.h"
#include "work/agent_limits.h"
#include "work/agent_say.h"
#include "work/agent_tasks.h"
#include "work/mcp_status.h"
#include "work/agent_commands.h"
#include "work/running_now.h"
#include "work/turn_changes.h"
#include "work/codex_goal.h"

typedef enum { TK_CLAUDE, TK_CODEX, TK_ACP } TurnKind;

typedef struct {   /* an approval the agent is waiting for */
    char *id, *text;           /* the agent's request id; what it wants to run or edit (Codex: "command  ·  reason") */
    int file;                  /* an edit, not a command */
    int command;               /* ACP: it runs a command (an allow list applies to those) */
    char opt_allow[64], opt_always[64], opt_deny[64];   /* ACP: the agent's own option ids for each answer */
    int no_always;             /* Claude (and Codex's MCP tools, roadmap 79): don't offer "always" (it has no rule to suggest, or says not to) */
    int mcp;                   /* Codex: an MCP tool's run (text: "asker's tool deploy: target web-1"); "always" is for this thread (roadmap 79) */
    char *input, *suggest;     /* Claude: the tool's input and its suggested rules (JSON), sent back with the answer */
    char why_kind[24];         /* Claude: why it asks ("classifier", "rule", "mode"...), when it says */
    int plan;                  /* Claude: a plan to approve (ExitPlanMode, roadmap 40): text is the plan; "always" is approve, then plan_mode */
    char plan_mode[24];        /* the mode Claude Code suggests working in once it's approved ("" if none: no second answer) */
    int codex_plan;            /* Codex's plan, from Plan mode (roadmap 80): c3code's own question, not Codex's (id "codex-plan"); approving it is
                                  the front end's to carry out (its mode back from Plan, then "Implement the plan."), keep planning too (your words, sent) */
} TurnApproval;

typedef struct {   /* a question waiting for you: an MCP server's (Claude: `elicitation`, roadmap 38), or Claude's own (AskUserQuestion, 39) */
    char *id;                  /* the request's id */
    int claude;                /* Claude's own question, not an MCP server's: answered as an approval of AskUserQuestion */
    char *input;               /* Claude's: the questions as they came (JSON), sent back with the answers */
    char server[64];           /* which MCP server asks ("Claude": Claude itself) */
    char *message;             /* its question */
    int url_mode;              /* a link to open (url), not a form */
    char *url;
    char *schema, *order;      /* the form: its JSON schema, its fields' order (JSON; NULL if none): work/mcp_ask reads them */
    char elicit_id[96];        /* the MCP server's own id for it: its completion names it (roadmap 50) */
    int codex;                 /* passed on by Codex (mcpServer/elicitation/request, roadmap 79): answered as Codex takes it */
    int codex_own;             /* ...Codex's own questions, in Plan mode (item/tool/requestUserInput, roadmap 80): input is {"questions"} as they came */
} TurnAsk;

enum { TS_START, TS_UPDATE, TS_DONE, TS_FAILED };
typedef struct {   /* a tool step, structured (the desktop shows it; the server shows edits' diffs) */
    const char *id, *kind;     /* the agent's id for it (to match start and end); "command", "edit", "mcp", "read"... */
    const char *title, *body;  /* "Edit src/app.js"; a diff, or output (may be NULL) */
    const char *lang;          /* the body's: "diff", "text", or NULL */
    int status;                /* TS_* */
} TurnToolStep;

typedef struct {   /* how to open the agent's thread (Codex; any may be NULL / 0: the defaults from the mode) */
    const char *model, *approval, *sandbox;   /* "gpt-5"; "on-request" / "never"...; "workspace-write" / "read-only"... */
    const char *fork_from;     /* a new thread from another one's history */
    int daybreak;              /* Codex's extra setting */
    const char *fork_at;       /* Claude: a fork up to this entry only (its command line says so; the front end builds it): its first result says if it took (roadmap 67) */
    const char *revert_before; /* Codex: a fork cut before this turn (thread/revert), before anything is sent (roadmap 67) */
    int agent_changes;         /* the folder isn't a repository: the turn's changes come from the agent (roadmap 76): Codex's turn/diff/updated, Claude Code's rewind_files dry run */
    int win_sandbox;           /* Codex: ask whether its sandbox on Windows is set up, as the thread opens (roadmap 64); the front end sets it on Windows */
    const char *name;          /* the agent's name, for messages ("Grok couldn't sign in: ...") */
    const char *mcp_json;      /* ACP: the project's MCP servers, for the session (as c3code keeps them) */
    const char *add_dirs;      /* Codex: the thread's other repositories, one a line (roadmap 100): writable in its folder sandbox, their skills offered */
    const char *cx_extra;      /* Codex: more of its thread's config, a JSON object (roadmap 161): the sandbox policy's network, a local model's provider */
    int codex_plan;            /* Codex: the thread is in Plan mode (roadmap 80): its turns say so (collaborationMode), with the sandbox read-only */
    const char *fallback_hint; /* Claude: said after a turn that failed because its model did, when no other model is set (roadmap 90b; the front end's words; NULL: nothing) */
    int fast;                  /* Fast, chosen for the thread (roadmap 89): FAST_AGENT, FAST_ON, FAST_OFF (work/fast_mode.h); Codex: its serviceTier (Claude Code's is in its --settings, which the front end builds) */
} TurnOpts;

typedef struct {   /* one message's extras (Codex) */
    const char *model, *effort;   /* for this turn on (they become the thread's) */
    const char *const *image_paths; int nimages;
    const char *cyber, *summary;  /* Codex's extra setting; reasoning summaries ("auto") */
    const AcImage *acp_images; int nacp_images;   /* ACP: images, as data (the agent reads no files) */
    const CsImage *claude_images; int nclaude_images;   /* Claude: images, as data, in its own format */
} TurnSendOpts;

enum { TS_STEER_WAITS = 1, TS_STEER_TAKEN, TS_STEER_BACK, TS_STEER_LATE, TS_STEER_FAILED };   /* (roadmap 88) sent and waiting; taken in; taken back; too late; it couldn't */
#define TURN_MAX_WAITING 8
typedef struct {   /* the front end's side: what happens with each event (any may be NULL, except write) */
    void *ctx;
    void (*write)(void *ctx, const char *line);                 /* a line to the agent (JSON; the newline is the sink's) */
    void (*raw)(void *ctx, const char *line);                   /* every line from the agent, as it came (the desktop logs them) */
    void (*session)(void *ctx, const char *id);                 /* the agent's session id: keep it, to resume */
    void (*text)(void *ctx, const char *text);                  /* a whole message from the agent */
    void (*tool)(void *ctx, const char *summary);               /* a tool step ("Edit src/app.js") */
    void (*tool_error)(void *ctx, const char *text);            /* a tool that failed */
    void (*approval)(void *ctx, const TurnApproval *a);         /* waiting for you */
    void (*approval_gone)(void *ctx);
    void (*ask)(void *ctx, const TurnAsk *q);                   /* an MCP server asks you (roadmap 38) */
    void (*ask_gone)(void *ctx);                                /* it stopped waiting for the answer */                           /* the agent withdrew what it was waiting for (Claude: control_cancel_request) */
    void (*turn_done)(void *ctx, int failed, const char *why, double cost, double secs);   /* why: "interrupted", "cancelled"... */
    void (*error)(void *ctx, const char *text);                 /* from the agent (the turn may go on) */
    void (*step)(void *ctx, const TurnToolStep *s);                 /* a tool step, structured: started, updated, done, failed */
    void (*thought)(void *ctx, const char *text);               /* its thinking, whole */
    void (*plan)(void *ctx, const char *lines);                 /* its plan: a line each, "x " done, "> " now, "  " to do */
    void (*mode)(void *ctx, const char *id);                    /* ACP: the agent's mode changed */
    void (*options)(void *ctx, const char *json);               /* ACP: the agent's options changed (JSON) */
    void (*catalog)(void *ctx, const char *json);               /* ACP: its session's modes and models (the reply, JSON) */
    void (*model)(void *ctx, const char *model);                /* Codex: the model it chose for the thread */
    void (*response)(void *ctx, int id, const char *line);      /* an answer to a request the front end made (turn_request) */
    void (*usage)(void *ctx, double tokens);                    /* what the turn used, just before it ends (if the agent said) */
    void (*notice)(void *ctx, const char *text);                /* something to tell you that isn't an error ("Couldn't resume...: a new thread") */
    void (*opened)(void *ctx, int resumed, int forked);         /* Codex: the thread is open (follow-ups: settings, a compaction asked for early) */
    void (*interrupt_ack)(void *ctx);                           /* Codex: it took the interrupt; the turn's end follows */
    int  (*request)(void *ctx, const char *id_json, const char *method, const char *line);   /* ACP: the agent asks something the engine
                                   * doesn't own (Cursor's questions...): 1 if the front end will answer (turn_respond); else "not supported" */
    void (*trace)(void *ctx, const char *otlp_json);            /* a turn's trace, as it ends (with turn_trace_on): one line of OTLP/JSON */
    void (*limit)(void *ctx, const AgentLimit *l, int say);     /* a usage limit as the agent says it (roadmap 42); say: it's time to say it
                                   * (a warning once per limit and window; reached once), else only its state (a limit no longer reached: AL_FINE) */
    void (*retry)(void *ctx, const char *line);                 /* it retries an API error: the working line ("Retrying, 2 of 10, in 8s: ..."); NULL: no longer */
    void (*said)(void *ctx, int kind, const char *text);        /* what it says that isn't the reply (roadmap 43): AS_REFUSED, AS_SWITCHED, AS_NOTICE,
                                   * AS_WARNING or AS_LOST (work/agent_say), and the words */
    void (*mcp)(void *ctx, const McpSt *s, const char *words);  /* an MCP server that failed or needs signing in (roadmap 45: work/mcp_status), once each
                                   * per session, with what to say; words "" for one that's fine again (MS_OK: it no longer needs you) */
    void (*commands)(void *ctx, const AcList *l);              /* the agent's own commands (Claude) or skills (Codex) changed (roadmap 48: work/agent_commands) */
    void (*tasks)(void *ctx, const AtList *l, int ended);       /* its tasks changed (roadmap 44b: work/agent_tasks); ended: the one that just ended, or -1 */
    void (*task_msg)(void *ctx, const char *json);              /* a Codex subagent's start or end as a task message, as Claude Code's are (roadmap 93): for a front end that lists them itself */
    void (*account)(void *ctx, const char *words);              /* which account the agent uses (roadmap 53): "Claude Code is signed in as ...", once a session; set it and Codex is asked */
    void (*account_switch)(void *ctx);   /* Claude Code stopped before going on with another account's or API key's conversation (roadmap 163): its next start may (sending again is the answer) */
    void (*credential)(void *ctx, long long expires, int signed_out);   /* Claude Code's sign-in (roadmap 53): when it ends (seconds since 1970, from each result; 0: it answered, so it's signed in, no date), or signed out now */
    void (*context)(void *ctx, int ok, const char *json);
    void (*hooks)(void *ctx, int codex, int ok, const char *json);
    void (*steer_failed)(void *ctx, const char *text, const char *why);   /* a message sent while it worked that the agent didn't take (Codex: its turn had ended): the front end sends it as the next one (roadmap 61) */   /* which hooks run, as asked (roadmap 62): the answer's JSON (Claude Code's response, Codex's result), or why not */   /* Claude Code's own account of its context, as asked (roadmap 59): get_context_usage's answer (JSON), or why not */
    void (*permissions)(void *ctx, int codex, int ok, const char *json);   /* what the agent may do here, as asked (roadmap 65): the answer's JSON (Claude Code's list_permission_rules response, Codex's config/read result), or why not */
    void (*turn_ids)(void *ctx, const char *session, const char *before, const char *prompt, const char *turn);   /* the agent's own ids for a turn, as it starts (roadmap 67): Claude Code's session, its last entry before the turn and the turn's prompt; Codex's thread and turn */
    void (*rewind_result)(void *ctx, int ok, const char *why);   /* a rewind's fork, up to there: taken (1), or refused, with why (0: the front end starts afresh) (roadmap 67) */
    void (*goal)(void *ctx, const CgGoal *g, int changed);   /* Codex's own goal, as it stands (roadmap 77): changed, its status changed (or it was set or cleared: g->set 0); else only its use so far */
    void (*goal_failed)(void *ctx, const char *why);         /* ...a goal set, paused, resumed or cleared, refused: why */
    void (*agent_turn)(void *ctx);                           /* the agent started a turn by itself (Codex, for its goal): it's working, as if you'd sent a message */
    void (*changes)(void *ctx, const TcSummary *s);   /* a turn's changes, as the agent says them where there's no git (roadmap 76): after the turn */
    void (*rewind_files)(void *ctx, int dry_run, int ok, const char *json);   /* Claude Code's files put back, or which would be (roadmap 71): its RewindFilesResult (JSON), or why not */
    void (*skill_set)(void *ctx, const char *name, int ok, int enabled, const char *why);   /* a Codex skill turned off or on (roadmap 70): whether it's on now, or why not */
    void (*ext_import)(void *ctx, int what, int ok, const char *json);   /* Codex takes on Claude Code's setup (roadmap 69): EXT_FOUND (detect's result), EXT_STARTED, EXT_PROGRESS, EXT_DONE (their params); ok 0: why not */
    void (*claude_models)(void *ctx, const char *models_json);   /* Claude Code's own model list (roadmap 68): its initialize answer's `models` (JSON), when it lists any */
    void (*running)(void *ctx, const RunNow *r);   /* what's running now, as it changes (roadmap 66): work/running_now's rn_words says it, as of now (pl_now_ms) */
    void (*sandbox)(void *ctx, int ws, const char *words);   /* Codex's sandbox on Windows (roadmap 64): WS_* (work/win_sandbox.h) and what to say ("" for WS_READY) */
    void (*task_output)(void *ctx, const char *task, int ok, const char *text, long long total, int truncated);   /* a background task's output, as asked (roadmap 60): its end (ok), or why not (text) */
    void (*switched)(void *ctx, int what, int ok, const char *words);   /* a model (1), an effort (2) or a mode (3, roadmap 57) switched in place, or refused, with what to say (roadmap 55) */
    void (*mcp_fix)(void *ctx, const char *server, int ev, const char *text);   /* an MCP server fixed from c3code (roadmap 54): MF_URL (its sign-in page, to open), MF_DONE, MF_FAILED, MF_INFO (words) */
    void (*side)(void *ctx, int ok, const char *text);   /* a question on the side, answered (roadmap 87): ok, its answer; else why not */
    void (*steer_state)(void *ctx, int what, const char *text);   /* a message sent while Claude Code works (roadmap 88): TS_STEER_*, and the message */
    void (*git)(void *ctx, const char *kind, const char *branch, const char *words, int what);   /* what Claude Code did to the repository (roadmap 91): kind (and branch) when it says it changed ("commit", "push", "merge", "rebase": look again); or words, what it did, with what (AG_*: work/agent_git) */
    void (*fast_state)(void *ctx, int on, const char *state, const char *reason);   /* Fast (roadmap 89), when what the agent says of it changes: on (running fast); Claude Code's fast_mode_state and why it's off; Codex's tier (reason NULL) */
    void (*cwd)(void *ctx, int what, const char *folder);   /* Claude Code moved to another folder (roadmap 97): CWD_MOVED, the folder it runs in now (the thread's, from now); CWD_TRUST, the folder to ask the person to trust, exactly */
    void (*fill)(void *ctx, double used, double window, double compact_at);   /* how full, by Claude Code's own measure, after each turn (roadmap 85): compact_at -1 when it won't compact, 0 unsaid */
    int draws_results;   /* the front end draws a result's words and fix itself (the desktop's render): not said again (roadmap 84) */
} TurnSink;

typedef struct {
    TurnKind kind;
    TurnSink sink;
    char session[128], folder[1024], mode[24], turn_id[128], acp_auth[32];
    char o_model[96], o_approval[24], o_sandbox[32], o_fork[128]; int o_daybreak, o_winsbx;   /* TurnOpts, kept */
    char item_id[96], item_text[600];   /* Codex: the latest item, for an approval that names only it */
    char name[32];             /* the agent's, for messages */
    int loading;               /* ACP: a session reopening replays its history first: not passed on (nothing twice) */
    int can_images;            /* ACP: the agent takes images in a prompt */
    char *mcp_json;            /* TurnOpts.mcp_json, kept */
    char *o_roots;             /* TurnOpts.add_dirs, kept (roadmap 100) */
    char *cx_config;           /* ...as Codex's config, for its thread (roadmap 78) */
    char last_error[400];      /* the turn's error, if it ended in one (the front end words it) */
    char interrupt_id[32];     /* Claude: the last interrupt's request id (its answer names it) */
    int ready, busy, can_load, can_resume, interrupt_seq;
    char *pending;             /* a message waiting for the session */
    char *chunk; size_t chunk_len;   /* ACP: the message so far */
    char *thinking; size_t thinking_len;   /* ACP: the thought so far */
    char *cx_plan, *cx_plan_why;   /* Codex's plan as it stands, and why it last changed: passed on as the turn ends (roadmap 46) */
    TurnApproval appr;         /* appr.id != NULL: waiting */
    TurnAsk ask;               /* ask.id != NULL: an MCP server's question waits */
    CxConn cx;
    AcConn ac;
    struct TraceTurn_ *trace;  /* turn_trace_on: the turn being traced (work/trace) */
    char review_of[160];   /* Codex reviews the changes (roadmap 75): what of, for its heading ("" not reviewing) */
    int sub_stop_rid;   /* a Codex subagent's stop in flight (roadmap 93) */
    CgGoal goal; int goal_rid;   /* Codex's own goal, as it last said it; its request in flight (roadmap 77) */
    int o_agent_changes; char *turn_diff; char cl_prompt[40];   /* (roadmap 76) TurnOpts.agent_changes; Codex's last diff of the turn; Claude: the turn's own message's uuid */
    int held_noted;   /* Codex named a faster model whose replies aren't held for a safety check: said once (roadmap 74) */
    char text_uuid[16][40]; int ntext_uuid;   /* the replies' uuids, this session, newest last (Claude Code: a reply a fallback takes back, roadmap 72) */
    double u_in, u_cached, u_cw, u_out; int u_has; double ux_in, ux_cached, ux_cw, ux_out;   /* the last finished turn's tokens (roadmap 110): u_has until the front end takes them; ux: Codex's, summed over the turn so far */
    char tr_agent[32], tr_model[96], tr_thread[64], tr_project[200], tr_version[24], tr_host[64]; int tr_capture;
    AlMemo al_memo;            /* the limits said (roadmap 42) */
    int retrying;              /* the working line says it retries: cleared by what the agent sends next */
    char mcp_said[8][88];      /* the MCP servers said this session ("name|state"), so each is said once (roadmap 45) */
    AcList cmds;               /* its own commands or skills, as it last said them (roadmap 48) */
    int skills_rid;            /* Codex: the skills/list in flight */
    AtList tasks;              /* Claude's tasks: background ones go on across turns (roadmap 44b) */
    char bg_desc[200];         /* what was sent to the background, until Claude Code answers (roadmap 95) */
    int signout_said;             /* "signed out" said this turn (roadmap 51) */
    int account_rid, account_said;  /* Codex's account/read (roadmap 53); the account said this session */
    int req_said;                   /* what an organization allows Codex, said this session (roadmap 99) */
    char live_model[96], live_effort[24];   /* what the running session uses (roadmap 55): set at its start, then by each switch */
    char pend_model[96], pend_effort[24], req_model[96], req_effort[24];
    char live_mode[24], pend_mode[24], req_mode[24], mode_label[60];   /* Claude: the session's permission mode, one asked for (roadmap 57) */
    char cl_last_uuid[64], o_fork_at[64], o_revert[128]; int rw_rid;   /* a rewind the agent remembers (roadmap 67): Claude Code's last entry so far; the fork asked for */
    int sbx_rid, sbx_setup_rid, sbx_elevated, sbx_asked;   /* Codex: windowsSandbox/readiness and setupStart asked (roadmap 64) */
    RunNow rn;   /* what's running now (roadmap 66) */
    int ext_det_rid, ext_imp_rid, skill_rid; char skill_name[64];   /* (roadmap 69; skills/config/write asked, and for which skill, 70) */   /* Codex: externalAgentConfig/detect and /import asked (roadmap 69) */
    int perms_rid;   /* Codex: config/read asked (roadmap 65) */
    int hooks_rid, steer_rid; char *steer_text;   /* Codex: hooks/list asked (roadmap 62); a turn/steer and its message, until it answers (61) */
    struct { char uuid[40]; char *text; int cancelling, taken; } cl_wait[TURN_MAX_WAITING]; int cl_nwait;   /* Claude: messages sent while it works, not yet taken in (roadmap 88) */
    char o_fb_hint[300];       /* (roadmap 90b) */
    char ran_on[96];           /* Claude: the model this turn went on with when its own failed (model_fallback, roadmap 90b); "" when it didn't; cleared once the turn's end is passed on */
    int fast_sel, fast_known; char fast_st[16], fast_why[32];   /* Fast (roadmap 89): the choice; what the agent last said of it */
                             /* Codex: hooks/list asked (roadmap 62) */
    int pend_flags;                         /* 1 a model, 2 an effort, 4 a mode: asked for during the turn, sent when it ends */
    char mcp_wait[80]; int mcp_wait_ticks, mcp_wait_most;   /* an MCP server being fixed (roadmap 54): asked about until it's connected */
    int cx_mcp_login_rid, cx_mcp_reload_rid; char cx_mcp_login[80];
    int cx_plan_mode, cx_collab_told;       /* Codex's Plan mode (roadmap 80): wanted; what its turns last said (0 nothing yet, 1 plan, 2 default) */
    char *cx_proposed;                      /* ...its plan this turn (the `plan` item): to approve as the turn ends */
} Turn;

/* mode: Codex's approval mode ("on-request", "never", "read-only"); acp_auth: an auth method to use when asked (Cursor's
 * "cursor_login"), or NULL; session: one to resume, or NULL. */
void turn_init(Turn *t, TurnKind kind, const char *folder, const char *mode, const char *session, const char *acp_auth, TurnSink sink);
void turn_set_options(Turn *t, const TurnOpts *o);   /* before turn_opened */
void turn_opened(Turn *t);                   /* the agent's process started: the handshake begins */
void turn_line(Turn *t, const char *line);   /* a line from the agent */
int  turn_stop_task(Turn *t, const char *task_id);
/* Sent to the background (roadmap 95): what Claude Code runs in the foreground (a command or a subagent the turn waits on),
 * if anything: its task, else NULL. turn_background sends it there (task_id NULL: that one), as Claude Code's Ctrl+B:
 * the turn goes on, the task is one of its background tasks from then; the answer is said (sink.said, AS_NOTICE; an
 * error, sink.error). 0 if it isn't Claude Code's, or nothing runs in the foreground. */
const AtTask *turn_foreground(const Turn *t);
int  turn_background(Turn *t, const char *task_id);
int  turn_status(Turn *t);   /* Claude: its own /status (roadmap 96), said when it answers (sink.said, AS_LOCAL; one that fails, sink.error); 0 if it can't */
int  turn_set_cwd(Turn *t, const char *path, const char *trusted);   /* Claude: its own /cd (roadmap 97): moved, said (sink.said, AS_NOTICE) and sink.cwd(CWD_MOVED); the same folder, said;
                                                                     * one that needs trust, sink.cwd(CWD_TRUST, the folder: ask, then again with trusted); refused, sink.error with its why; 0 if it can't */
/* An MCP server that needs signing in or didn't start, fixed from c3code (roadmap 54): MCPF_SIGNIN (its sign-in page:
 * sink.mcp_fix's MF_URL, then asked about until it's connected), MCPF_RESTART, MCPF_OFF (for this session). 1 if asked;
 * 0 if this agent can't (Codex can't turn one off) */
enum { MCPF_SIGNIN = 1, MCPF_RESTART, MCPF_OFF };
enum { MF_URL = 1, MF_DONE, MF_FAILED, MF_INFO };
int  turn_mcp_fix(Turn *t, const char *server, int what);
int  turn_mcp_callback(Turn *t, const char *server, const char *url);   /* Claude Code: the address a browser on another computer ended on, after signing in (roadmap 54b) */
void turn_tick(Turn *t);   /* each second (roadmap 54: an MCP server being signed in) */
/* A model or an effort for Claude Code's running session, in place (roadmap 55): 1 if it goes that way (now, or when the
 * turn ends; sink.switched says how it went), 0 if only a new session can (another agent; back to the default effort) */
int  turn_set_model(Turn *t, const char *model, const char *effort);
/* A mode switched in place (roadmap 57): Claude Code's permission mode (set_permission_mode, when the turn ends; sink.switched,
 * 3, says how it went), or Codex's approval and sandbox, on its next turn/start (said at once). label: the mode as said
 * ("accept edits"). 1 if it's switched in place, 0 if only a new session can (ACP; no session). */
int  turn_set_mode(Turn *t, const char *mode, const char *approval, const char *sandbox, const char *label);
void turn_session_mode(Turn *t, const char *mode);
/* One of Claude Code's background tasks: the end of its output (roadmap 60), through sink.task_output. 1 if asked. */
int  turn_task_output(Turn *t, const char *task_id);
/* Claude Code's own account of its context (roadmap 59), through sink.context. 1 if asked. */
int  turn_context(Turn *t);
int  turn_side_question(Turn *t, const char *question, const char *history_json);   /* Claude: a question on the side (roadmap 87), answered through the sink's side; 0 if it can't */
int  turn_set_autocompact(Turn *t, int on);   /* Claude: auto-compact off or on in the running session (roadmap 86); 0 if it can't */
/* Which hooks run (roadmap 62): Claude Code's get_hooks_listing, Codex's hooks/list for the thread; through sink.hooks. 1 if asked. */
int  turn_hooks(Turn *t);
/* A message while it works (roadmap 61): into the running turn (Claude Code: priority "next"; Codex: turn/steer). 1 if sent
 * (Codex may still refuse it: sink.steer_failed), 0 if not (not working; another agent): send it as the next one. */
int  turn_steer(Turn *t, const char *text);   /* Claude: the mode it starts in (its command line) */
/* Take back the last message sent while Claude Code works that it hasn't taken in yet (roadmap 88): cancel_async_message;
 * said through sink.steer_state (TS_STEER_BACK, or TS_STEER_LATE if it had just taken it in). 1 if asked, 0 if none waits. */
int  turn_unsteer(Turn *t);
int  turn_set_fast(Turn *t, int sel);   /* Fast, chosen (roadmap 89): Codex's next turn asks for its tier; what the agent says of it is said again. 1 if taken */
int  turn_steer_waiting(const Turn *t);   /* how many sent while it works wait to be taken in (not being taken back) */
void turn_steer_words(int what, const char *text, int in_box, char *out, unsigned cap);   /* what to say of sink.steer_state's TS_STEER_* (in_box: the text was put back in the message box) */
/* Codex: set up its sandbox on Windows (roadmap 64), as an administrator (elevated: Windows asks) or as you; said through
 * sink.sandbox (WS_SETUP_STARTED, then WS_SETUP_DONE or WS_SETUP_FAILED). 0 if not (not Codex; no session yet). */
int  turn_sandbox_setup(Turn *t, int elevated);
/* Codex takes on Claude Code's setup (roadmap 69): what it finds here and in your home; the items chosen, brought over. 0 if not (not Codex; not started). */
enum { EXT_FOUND, EXT_STARTED, EXT_PROGRESS, EXT_DONE };
int  turn_ext_detect(Turn *t);
/* Codex: a skill (by its path) turned off or on (roadmap 70); the list is asked again after. 0 if not (not Codex; not started; one at a time). */
int  turn_skill_set(Turn *t, const char *name, const char *path, int enabled);
/* Claude Code: the files it changed since a message (its uuid), put back; a dry run says which (roadmap 71). 0 if not Claude. */
int  turn_rewind_files(Turn *t, const char *user_message_id, int dry_run);
int  turn_ext_import(Turn *t, const char *params_json);
/* Claude: the session's last entry so far, as kept (a session resumed after a restart: its next turn can be rewound to, roadmap 67) */
void turn_seed_uuid(Turn *t, const char *uuid);
/* What the agent may do here (roadmap 65): Claude Code's list_permission_rules, Codex's config/read for the folder; the
 * answer goes to sink.permissions. 0 if not (another agent; Codex with no session yet). */
int  turn_permissions(Turn *t);
void turn_session_model(Turn *t, const char *model, const char *effort);   /* what a new session starts with */   /* stop one of Claude Code's background tasks (roadmap 56): 1 if it was running and asked */
int  turn_send(Turn *t, const char *text);   /* a message: now, or when the session is ready. 1 if it's on its way */
/* Codex reviews the changes (roadmap 75): review/start on its thread (kind and arg as cx_review_start; what: what of, in
 * words, for what's running now and the review's heading). Not while it works, nor before its thread is open. 1 if sent. */
int  turn_review(Turn *t, const char *kind, const char *arg, const char *title, const char *what);
/* Codex's own goal (roadmap 77): set (budget 0: none; it starts working by itself), paused ("paused"), resumed
 * ("active"), cleared. Codex's thread must be open; one at a time. 1 if sent. */
int  turn_goal_set(Turn *t, const char *objective, long long budget);
int  turn_goal_status(Turn *t, const char *status);
int  turn_goal_clear(Turn *t);
int  turn_send_with(Turn *t, const char *text, const TurnSendOpts *o);   /* with images, a model or an effort (Codex; else as turn_send) */
void turn_stop(Turn *t);                     /* stop the turn (the agent says when it has) */
int  turn_request(Turn *t, const char *method, const char *params_json);   /* a request of the front end's own (Codex, ACP); its id (0: not here) */
int  turn_respond(Turn *t, const char *id_json, const char *result_json);   /* ACP: the front end's answer to the agent's request */
int  turn_respond_error(Turn *t, const char *id_json, int code, const char *message);   /* ACP: ...or its error */
int  turn_answer(Turn *t, int choice);
int  turn_answer_why(Turn *t, int choice, const char *why);   /* the same; a deny carries why, in your words (Claude reads it; a plan's "keep planning") */
int  turn_ask_answer(Turn *t, const char *action, const char *content_json);   /* the waiting question: "accept" (content: JSON, its fields' values), "decline", "cancel"; 1 if there was one */       /* the waiting approval: 0 allow, 1 always (if offered), 2 deny. 1 if there was one */
void turn_closed(Turn *t);
void turn_closed_why(Turn *t, const char *how);
void turn_trace_closed(Turn *t, const char *how);   /* only the trace: a turn still open when its process ended is written, failed, with how (roadmap 41) */   /* the same, with how it ended (roadmap 32: "Claude Code stopped (exit code 1): ..."), for the trace */
/* traces (roadmap 21): each turn from here on becomes a span, given to sink.trace as it ends (after turn_init).
 * agent: its slug ("claude", "codex", "gemini"...); capture: prompts, outputs and tool arguments too (they can hold code
 * and secrets: off unless you turn it on). on 0: off */
void turn_trace_on(Turn *t, int on, int capture, const char *agent, const char *thread, const char *project, const char *version, const char *host);                   /* the process ended: a turn in progress ends as an error */
void turn_free(Turn *t);

#endif
