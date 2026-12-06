/* c3code providers: the Codex app-server's JSON-RPC conversation as plain events. Portable C (uses cJSON).
 * Shared by the headless server now, and by the Windows app's Codex provider later. */
#ifndef C3_CODEX_RPC_H
#define C3_CODEX_RPC_H
#include <stddef.h>

typedef struct cJSON cJSON;

typedef enum { CX_READY, CX_THREAD, CX_TURN_STARTED, CX_TEXT, CX_TOOL, CX_APPROVAL, CX_TURN_DONE, CX_ERROR, CX_UNSUPPORTED, CX_TOOL_DONE, CX_THOUGHT, CX_RESPONSE, CX_INTERRUPT_ACK, CX_LIMIT, CX_RETRY, CX_NOTE, CX_MCP, CX_PLAN, CX_SKILLS_CHANGED, CX_MCP_LOGIN, CX_PROGRESS, CX_REVIEW, CX_DIFF, CX_GOAL, CX_ASK, CX_RESOLVED, CX_QUESTIONS, CX_PROPOSED, CX_TIER, CX_TASK, CX_SIDE, CX_REQ, CX_USAGE } CxKind;   /* CX_USAGE (roadmap 110): thread/tokenUsage/updated's `last` (one model call): in, cached, cache_write, out in the event's usage */   /* CX_REQ: Codex fell back from a setting its organization's requirements don't allow (roadmap 99); its own warning about it isn't said */   /* CX_SIDE: a question on the side (roadmap 94): id the fork, when it's made (then cx_side_inject and cx_side_turn); else its answer in text, or why not (failed) */   /* CX_TASK: a subagent's start or end (roadmap 93), body a task message as Claude Code's are (task_started / task_notification), for work/agent_tasks */   /* CX_TIER: thread/settings/updated's serviceTier, in tier ("" when none: roadmap 89) */   /* CX_QUESTIONS: Codex's own questions in Plan mode (item/tool/requestUserInput, roadmap 80): body {"questions":[...]} as Codex sent them, request_id to answer; CX_PROPOSED: its plan (a `plan` item), text the Markdown */   /* CX_ASK: an MCP server asks you (mcpServer/elicitation/request, roadmap 79): text its message, body its form's schema (JSON), raw its link (url mode, file = 1), item_id the server, id its elicitationId; CX_RESOLVED: serverRequest/resolved, request_id the one it names */   /* CX_GOAL: body is thread/goal/updated's goal (JSON), or NULL for thread/goal/cleared (roadmap 77) */   /* CX_DIFF: text is turn/diff/updated's diff (roadmap 76) */   /* CX_REVIEW: a review turn's end (`exitedReviewMode`), text its review (roadmap 75) */   /* CX_PROGRESS: body is {"method","params"} for item/commandExecution/outputDelta or hook/started (roadmap 66) */   /* CX_LIMIT: body is `account/rateLimits/updated`'s rateLimits (JSON); CX_RETRY: body is an `error` notification's params, when it will retry (roadmap 42); CX_NOTE: body is {"method","params"} for `model/rerouted`, `warning` or `deprecationNotice` (roadmap 43); CX_MCP: body is `mcpServer/startupStatus/updated`'s params (roadmap 45); CX_MCP_LOGIN: body is `mcpServer/oauthLogin/completed`'s (roadmap 54); CX_PLAN: text is its plan, a line a step ("x " done, "> " now, "  " to do), reason why it changed (roadmap 46) */

typedef struct {
    CxKind kind;
    char *text;                   /* a message; a tool's summary; what an approval is for; an error (new strings) */
    char id[128];                 /* CX_THREAD: the thread id (resume uses it); CX_TURN_STARTED: the turn id */
    char *request_id;             /* CX_APPROVAL / CX_UNSUPPORTED: the request's id as JSON, to answer it (new string) */
    char *reason;                 /* CX_APPROVAL: why codex asks, if it says (new string, or NULL) */
    int file;                     /* CX_APPROVAL / CX_TOOL: a file change (else a command) */
    int failed;                   /* CX_TURN_DONE: the turn failed or was interrupted; CX_TOOL_DONE: the step failed */
    char item_id[96];             /* CX_TOOL / CX_TOOL_DONE: the item, to match its start and its end */
    char model[96];               /* CX_THREAD: the model Codex chose, if it said */
    char *body;                   /* CX_TOOL: an edit's diff; CX_TOOL_DONE: a command's output (new strings, or NULL) */
    int mcp;                      /* CX_TOOL: an MCP tool call */
    char step_kind[8];            /* CX_TOOL: c3code's kind when it's neither of those: "web", "read" (roadmap 81) */
    int rid;                      /* CX_RESPONSE: the request it answers (one the front end made); CX_ERROR: the request that failed (0: none) */
    double tokens;                /* CX_TURN_DONE: what the turn used, if Codex said */
    double u_in, u_cached, u_cw, u_out;   /* CX_USAGE (roadmap 110) */
    char *raw;                    /* CX_TOOL: a command, as it is (the text is its summary, "Shell ..."); CX_ASK: its link */
    int no_always;                /* CX_APPROVAL (mcp): Codex can't keep the answer for the thread */
    char tier[16];                /* CX_THREAD, CX_TIER: the service tier that applies ("priority": fast; "" none said: roadmap 89) */
} CxEvent;

typedef struct { int next, rpc_init, rpc_thread, rpc_turn, rpc_interrupt; const char *item_id, *item_text;
                 char skill_name[64], skill_path[400];
                 char next_approval[24], next_sandbox[32];
                 char next_collab[12], collab_model[96];
                 char tier[12];
                 char thread[128];   /* the thread's own id (roadmap 93): what another thread sends is a subagent's */
                 struct { char id[128], turn[96], name[120], words[600]; } sub[8]; int nsub;   /* its subagents: thread, running turn, task name, last words */
                 struct { char item[96], pid[24], cmd[200]; int bg, stopping; } run[8]; int nrun;   /* its commands with a processId (roadmap 98): one still running at its turn's end goes on, a background task */
                 struct { char thread[128], words[4000]; int pending, fork_rid, inject_rid, turn_rid, close_rid; char *q, *boundary; } side;
                 const char *roots;   /* the thread's other repositories, one a line (roadmap 100): the writableRoots of a folder sandbox switched in place; the Turn's */
                 struct { int rid, known, fallback; char approvals[160], sandboxes[160], src[200], asked_appr[24], asked_sbx[32], ran_appr[24], ran_sbx[32]; } req;   /* what an organization allows (roadmap 99): configRequirements/read's lists (",a,b,"; "" none said), where Codex said they're set, what thread/start asked and what it runs with */   /* a question on the side (roadmap 94): its fork, kept apart */
               } CxConn;   /* tier: the serviceTier each thread/start, thread/resume and turn/start asks for ("priority", "default"; "" Codex's own: roadmap 89) */   /* next_collab: the next turn/start's collaborationMode ("plan" or "default", roadmap 80), with the thread's model; then cleared */   /* next_*: a mode switched in place (roadmap 57): the next turn/start carries it, then cleared */   /* skill_*: the next turn names one of Codex's skills (roadmap 48): sent with it, then cleared */   /* request ids in flight, per connection; the latest item (an approval may name only it) */

typedef struct {                  /* a turn's extras (any may be NULL / 0) */
    const char *model, *effort, *cyber;   /* per-turn overrides; they become the thread's defaults */
    const char *summary;          /* reasoning summaries ("auto"), or NULL */
    const char *const *image_paths; int nimages;
} CxTurnOpts;

/* Lines for codex's stdin (new strings, without the newline). The app-server's JSON-RPC omits the "jsonrpc" field. */
char *cx_initialize(CxConn *c);
char *cx_initialized(void);
char *cx_thread_start(CxConn *c, const char *cwd, const char *approval_policy, const char *sandbox, const char *model);
char *cx_thread_start_ex(CxConn *c, const char *cwd, const char *approval_policy, const char *sandbox, const char *model, int daybreak, const char *config);   /* + Codex's extra setting; config: its settings for the thread as JSON (the project's MCP servers, roadmap 78), or NULL */
char *cx_thread_fork(CxConn *c, const char *from_thread, const char *model, const char *config);   /* a new thread from another one's history */
char *cx_call(CxConn *c, const char *method, const char *params_json, int *id);   /* any request (the model catalogue...); *id: its id */
char *cx_thread_resume(CxConn *c, const char *thread_id);
char *cx_thread_resume_cfg(CxConn *c, const char *thread_id, const char *config);
char *cx_turn_start(CxConn *c, const char *thread_id, const char *text);
/* Codex reviews the changes (roadmap 75): review/start, inline on the thread; kind "uncommittedChanges", "baseBranch"
 * (arg: the branch), "commit" (arg: its sha; title its subject) or "custom" (arg: what to review). Its answer is a
 * turn's, as turn/start's. */
char *cx_review_start(CxConn *c, const char *thread_id, const char *kind, const char *arg, const char *title);
char *cx_turn_start_opts(CxConn *c, const char *thread_id, const char *text, const CxTurnOpts *opts);   /* images first; text if any */
char *cx_turn_interrupt(CxConn *c, const char *thread_id, const char *turn_id);
char *cx_approval_answer(const char *request_id_json, int choice);   /* 0 accept, 1 for the session, 2 decline */
/* an MCP server's ask (roadmap 79): an MCP tool's approval (0 accept, 1 for the thread: persist "session", 2 decline);
 * a server's question: action "accept" (content: JSON, its values), "decline" or "cancel" */
char *cx_mcp_approval_answer(const char *request_id_json, int choice);
char *cx_elicit_answer(const char *request_id_json, const char *action, const char *content_json);
/* Codex's own questions (roadmap 80): answers_json is {"<question id>": {"answers": ["..."]}, ...} ({} for none) */
char *cx_user_input_answer(const char *request_id_json, const char *answers_json);

/* A request from codex, already parsed: an approval (CX_APPROVAL), or one c3code doesn't handle (CX_UNSUPPORTED, to be
 * answered with cx_error_answer so codex isn't left waiting). item_id / item_text: the last item codex started, if known;
 * a file-change approval for that item describes it. */
void cx_request_from(const char *method, const cJSON *id, const cJSON *params, const char *item_id, const char *item_text, CxEvent *e);
char *cx_error_answer(const char *request_id_json, const char *message);

/* A line from codex's stdout: its events (up to max). */
int cx_parse(CxConn *c, const char *line, CxEvent *ev, int max);
void cx_free(CxEvent *ev, int n);

char *cx_web_step_text(const cJSON *item);
/* Stop one of its subagents (roadmap 93): turn/interrupt for the subagent's thread and running turn (*id: the request's
 * id), or NULL (not one of its subagents, or not running) */
char *cx_sub_stop(CxConn *c, const char *sub_thread, int *id);
/* Stop one of its commands that outlived the turn (roadmap 98): thread/backgroundTerminals/terminate for the task's
 * processId (*id: the request's id), or NULL (not one of them, or not running); its end says it was stopped */
char *cx_cmd_stop(CxConn *c, const char *task_id, int *id);
/* Whether this item is one of its commands that outlived the turn (roadmap 98): its end is the task's, not a step's */
int cx_cmd_background(const CxConn *c, const char *item_id);
/* What an organization allows Codex (roadmap 99). cx_req_allowed: 1 if requirements allow this approval policy and
 * sandbox (each NULL to skip), each part in *appr_ok / *sbx_ok; with none known, all allowed. cx_req_words: the plain
 * words for a fallback: what isn't allowed (asked) and what Codex works with (ran); switched: a mode switched in place.
 * 0 when asked and ran are the same and Codex said no fallback. */
char *cx_req_read(CxConn *c);   /* configRequirements/read, with an id of its own (the others' ids don't move) */
int cx_req_allowed(const CxConn *c, const char *approval, const char *sandbox, int *appr_ok, int *sbx_ok);
int cx_req_words(const char *asked_appr, const char *asked_sbx, const char *ran_appr, const char *ran_sbx, const char *src, int switched, char *out, size_t cap);
/* A question on the side (roadmap 94): the thread forked, ephemeral, read-only and asking nothing; the boundary put in
 * (with history_json's earlier questions and answers, [{question, response}], or NULL); asked; its answer from its
 * turn's end (CX_SIDE); the fork closed. cx_side_ask: 0 when one is already being answered; else *out the fork's request,
 * or NULL until the thread is open (cx_side_fork then, at CX_THREAD, while side.pending). */
int   cx_side_ask(CxConn *c, const char *question, const char *history_json, char **out);
char *cx_side_fork(CxConn *c);
char *cx_side_inject(CxConn *c);
char *cx_side_turn(CxConn *c);
char *cx_side_close(CxConn *c);   /* NULL when there's no fork; forgets the question either way */   /* a webSearch or imageView item as words (roadmap 81); the caller frees it */

#endif
