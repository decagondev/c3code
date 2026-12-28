/* c3code tui: what the TUI's screens need from an engine, and nothing more. The screens depend on this interface only:
 * today it's c3code-server over HTTP and its event stream (client/engine_http.c); later an in-process engine (round 3,
 * feature 3); in the tests, a fake. Portable C.
 *
 * Threads: calls are made from the UI thread. Live changes arrive on the engine's own thread and are queued; the UI
 * drains them with poll() on its tick, so screens never see two threads. */
#ifndef C3_TUI_ENGINE_H
#define C3_TUI_ENGINE_H

#include "work/review_findings.h"

typedef struct {
    int id;
    char title[200], agent[32], model[80], folder[512];
    int busy, waiting;          /* working; needs you (an approval or a question) */
    int done;                   /* the definition of done: 0 none, 1 met, 2 not met */
    int sandbox;                /* -1 no policy; 0 not sandboxed, 1 partly, 2 enforced (work/sandbox_policy) */
    char kind[24];              /* the project's kind ("Node.js", ...; "" if not known), for the welcome */
    char owner[40], share[12];  /* whose it is, how it's shared (work/share_core, on a team server) */
    int mine;
    char local[40];             /* on a local model (work/local_models): its endpoint ("" not); model: the one it uses there */
    char running[300];          /* what's running now: what to say ("" nothing; roadmap 66b) */
    char retrying[200];         /* it retries an API error: what to say ("" not; roadmap 42b) */
    int lost;                   /* its session couldn't be saved: it can't be resumed (roadmap 43b) */
    int background, task_failed;   /* background tasks running; one failed (roadmap 44b) */
    int mcp_trouble;            /* an MCP server didn't start (roadmap 45b) */
    int auto_look;              /* an automation's result worth a look (roadmap 114) */
    int declined_entry;         /* the request the model declined, no other model taking it: its entry + 1 (0 none), and its words, for the message box (roadmap 72b) */
    char declined[1200];
    char git_did[200];          /* what Claude Code last did to the repository, in words ("" none yet: roadmap 91b) */
    char fill[100]; int full;   /* how full, by Claude Code's own measure ("" not known), and whether it's getting full: 1, and it won't compact; 2 it compacts soon (roadmap 85b) */
} EngThread;

typedef struct { char value[96], name[96], desc[200]; } EngModel;
typedef struct { char value[12], words[60]; } EngCompact;
typedef struct { char value[96], name[96]; } EngFallback;   /* another model when Claude's fails, a choice (roadmap 90b) */   /* where Claude Code compacts, a choice (roadmap 86b) */
typedef struct { char label[600]; int chosen; } EngSetupItem;
typedef struct { char behavior[8], source[24], rule[400], where[60]; } EngRule;   /* a rule Claude Code keeps in a settings file (roadmap 83b) */
typedef struct { char name[64], desc[200]; int on; } EngSkill;   /* a Codex skill, on or off (roadmap 70b) */   /* what Codex found of Claude Code's setup (roadmap 69b) */   /* a model to pick (roadmap 68b) */

typedef struct { char name[64], desc[200], hint[80], insert[2]; int saved; char prompt[4000]; } EngCmd;
typedef struct { char ident[40], title[200], state[40]; } EngIssue;
typedef struct { int id, hits; char title[200], snippet[600]; } EngHit;
typedef struct { int thread; char text[1200], title[200]; } EngPast;   /* one of your past messages (roadmap 133) */
typedef struct { int n, running, code, seconds; char command[1000]; } EngProc;   /* a background process (roadmap 139) */
typedef struct { char word[12], path[600], lang[16]; char *body, *result; int subagent; } EngStep;   /* a step of the last turn, for the replay (roadmap 138): "Edited", its file or command; body and result are new strings */
typedef struct { char project[1024]; char f[4][1600]; int quiet; char webhook[1024], budget[40]; double spent_today; } EngProj;   /* a project's settings (roadmap 135): setup, copy, after_turn, before_commit (lines), quiet; (136) the webhook, the daily budget, what's spent today */
typedef struct { int thread, busy, files, add, del, spec_done, spec_total; char title[200], folder[400], branch[120], ci[200]; } EngOvRow;   /* a folder with work not committed (roadmap 125) */   /* a conversation that says it (roadmap 124) */
typedef struct { int entry; char text[130]; } EngBookmark;   /* a bookmark in a thread (roadmap 121): its entry, its first line */   /* a Linear issue (roadmap 116) */
typedef struct { char service[12], ntfy[512], chat[64], test_state[12], test_said[300], quiet[16]; int token_set, needs, finished, failed, autos, quiet_urgent, held; } EngNotify;   /* phone notifications from the server (roadmap 115) */
typedef struct { char name[96], schedule[48], agent[16], folder[300], last[160], next[40], wrong[300]; int enabled, thread; } EngAuto;   /* a scheduled automation on the server (roadmap 114) */
typedef struct { char kind[12], label[240]; } EngNext;   /* what to do next (roadmap 111): "ci", "tests", "risk", "commit", "spec", in the desktop's words */
typedef struct { int number; char title[200], about[240]; } EngPr;   /* a pull request (roadmap 107): about: its author, branch, draft, review in words */   /* saved: one of your saved prompts, its text filled for the thread in prompt (roadmap 104) */   /* one of the agent's own commands ("/") or skills ("$") (roadmap 48b) */

typedef struct { char where[300], status[900]; int own, sent, pending, keys_refused; } EngTraceExport;
typedef struct { char trace_id[33], day[11], line[400]; int failed; } EngTvTurn;
typedef struct { char id[16], name[40], base[100]; int keys; char guide[2400]; } EngTool;   /* a tracing tool to run locally (work/trace_local) */   /* a recorded turn, as a line (work/trace_view) */
typedef struct { EngTvTurn *t; int n; char totals[400]; char agents[32][32], projects[32][400], days[30][11]; int nagents, nprojects, ndays; } EngTvList;
typedef struct { const char *kind, *region, *url, *public_key, *project, *headers, *key, *key_env; int inherit; } EngTxSet;   /* NULL: not given */
typedef struct { char name[40], kind[24], url[300]; int running, local, nmodels; char models[16][96]; } EngLocal;   /* a local model endpoint, and what it offers */

typedef struct {
    char text[2000];
    int file;                   /* about a file (Always means "this file, from now on") */
    int no_always;              /* the agent offers no "always" (Claude, when it suggests no rule: roadmap 36b) */
    int plan;                   /* Claude's plan to approve (roadmap 40b): text is the plan; "always" is approve, then plan_mode */
    char plan_mode[24];
    int codex_plan;             /* ...Codex's (roadmap 80b): Implement goes back to plan_mode, and "Implement the plan." */
    int mcp;                    /* an MCP server's tool, under Codex (roadmap 79b): "always" is for this thread */
    char why[24];               /* why it asks, when it says ("classifier": Claude's auto mode, roadmap 37) */
} EngApproval;

typedef struct {   /* a question: an MCP server's (roadmap 38b), a form (its schema: work/mcp_ask reads it) or a link; or Claude's own (39b), a form */
    char server[64], message[2000], url[1000], schema[8000], order[1000];
    int url_mode;
    int claude;                 /* Claude's own question */
    int codex;                  /* Codex's own (roadmap 80b) */
} EngAsk;

typedef struct {
    char path[512], status[3];
    int add, del, untracked, binary;
} EngChange;

typedef struct {   /* the last 30 days: day[0] is the oldest */
    int nagents, nproj;
    char agent[12][24], proj[16][64], first[16], last[16];
    double day[30][12], agent_total[12], proj_cost[16], total;
} EngSpending;

typedef struct { int entry; char text[400]; } EngRequest;   /* one of your requests in a thread */
typedef struct { int id, thread, iteration; char kind[12], state[12], stage[16], why[200];
                 int is_goal, passed, total, milestones, checkpoints; double spent, budget; char name[96], progress[300]; } EngLoop;   /* a loop (work/loop_core); a goal's (work/goal_core): where it stands */
typedef struct { char kind[10], text[240], agent[24], branch[96]; int col, index, id; } EngCard;
typedef struct { int n, turn, passed, total; char sha[16], text[200]; } EngCheckpoint;   /* one of a goal's checkpoints (roadmap 160) */
typedef struct { char plugin[80], title[120], sub[200]; int index; } EngPlugCmd;   /* a plugin's command (work/plugins_core, on the server) */   /* a card: backlog / queued (index), thread (id) */
typedef struct { char state[10]; int queued, running, done, failed, parallel; } EngBatch;       /* the task batch: none / running / held */
typedef struct { int thread, files, added, removed, stats, seconds; double cost; char agent[24], state[12]; } EngRacer;   /* one attempt */
typedef struct { int id, n, winner, picked, judging; char task[300], why[600]; EngRacer a[9]; } EngRace;   /* a race (work/race_core); winner, picked: from 0, -1 none */
typedef struct { int id, thread; char title[200], author[40], recipient[40]; long long made; } EngHandoff;
/* an agent team (work/team_core): a plan waiting (or being written), and the team (running, held, finished) */
typedef struct { int has_plan, planning, has_team, active, held; char goal[400], err[300], note[600], branch[96]; char *plan, *graph; } EngTeam;   /* a handoff (work/handoff_core); thread 0: none here */

enum { ENG_CHANGED_LIST = 1, ENG_CHANGED_THREAD = 2, ENG_LOST = 4 };   /* what poll() says changed */

typedef struct { char state[16], agent[16], url[2400], code[64], words[700]; int needs_code; } EngSignin;
typedef struct { char id[64], desc[200], kind[40]; int steps, stopping; } EngTask;
typedef struct { char name[80], state[16], link[1200]; } EngMcp;
typedef struct { char task[64]; int ok, truncated, running, seq; long long total; char text[8400]; } EngTaskOut;   /* a background task's output, as last asked (roadmap 60b) */   /* an MCP server in trouble, to fix from here (roadmap 54b) */   /* a background task still running (roadmap 56b) */   /* (roadmap 52b) "none", "starting", "waiting", "done", "failed" */
typedef struct Engine Engine;
struct Engine {
    void *self;
    int show_reasoning;   /* the agent's reasoning in a thread's markdown too (roadmap 103) */
    /* the threads, newest first; *n how many (the array is the engine's, valid until the next call) */
    const EngThread *(*threads)(Engine *e, int *n);
    /* a thread's conversation as Markdown (a new string), and its approval if it's waiting (0 if not) */
    char *(*markdown)(Engine *e, int id);
    int (*approval)(Engine *e, int id, EngApproval *out);
    /* doing things: 1 on success; *err says why not */
    int (*send)(Engine *e, int id, const char *text, char *err, unsigned errcap);
    int (*answer)(Engine *e, int id, int choice, char *err, unsigned errcap);   /* 0 yes, 1 always, 2 no */
    int (*answer_why)(Engine *e, int id, int choice, const char *why, char *err, unsigned errcap);   /* the same; a no says why, in your words (a plan's "keep planning": roadmap 40b) */
    int (*stop)(Engine *e, int id, char *err, unsigned errcap);
    int (*create)(Engine *e, const char *folder, const char *agent, int *id, char *err, unsigned errcap);
    /* review: the thread's folder's changes (a new array; -1 if it isn't a git repository), a file's diff (a new string),
     * putting a file back as committed, committing everything */
    int (*changes)(Engine *e, int id, EngChange **out);
    char *(*diff)(Engine *e, int id, const char *path);
    int (*revert)(Engine *e, int id, const char *path, char *err, unsigned errcap);
    int (*commit)(Engine *e, int id, const char *message, char *err, unsigned errcap);
    int (*spending)(Engine *e, EngSpending *out);   /* 1 if it could say */
    char *(*explain)(Engine *e, int id);             /* the last turn's changes, explained (Markdown; a new string) */
    /* rewind: your requests in a thread (a new array, oldest first), and going back to before one: the files then, a new
     * thread from there (*new_id), and what you asked (request) to change and send again */
    int (*requests)(Engine *e, int id, EngRequest **out);
    char *(*context)(Engine *e, int id);             /* what's in the agent's context, as far as c3code knows (Markdown) */
    char *(*outline)(Engine *e, int id);             /* the thread's outline: requests, results, decisions (Markdown) */
    int (*undo)(Engine *e, int id, int redo, char *err, unsigned errcap);   /* the last turn's files back (or, redo: the undo undone); 1 if done */
    int (*loops)(Engine *e, EngLoop **out);          /* every loop (a new array); how many */
    int (*loop_start)(Engine *e, int id, const char *kind, const char *goal, const char *check, char *err, unsigned errcap);   /* its id, or 0 */
    char *(*loop_report)(Engine *e, int loop);       /* a goal's report (Markdown, a new string; NULL none) */
    int (*loop_act)(Engine *e, int loop, int stop, char *err, unsigned errcap);   /* pause or resume (stop: 0), or stop; 1 if done */
    int (*board)(Engine *e, EngCard **out, EngBatch *batch);   /* every card, by column (a new array); how many */
    int (*backlog_add)(Engine *e, int id, const char *text, char *err, unsigned errcap);   /* in thread id's project */
    int (*backlog_remove)(Engine *e, int index, char *err, unsigned errcap);
    int (*board_move)(Engine *e, const EngCard *c, int col, const char *agent, char *msg, unsigned msgcap);   /* 0 refused (msg why); a started thread's id, or 1 */
    int (*batch_start)(Engine *e, int id, const char *tasks, int parallel, char *err, unsigned errcap);   /* tasks: one per line, in thread id's project */
    int (*batch_act)(Engine *e, const char *act, char *err, unsigned errcap);   /* "stop" / "resume" */
    /* the project's spec (SPEC.md): -1 couldn't ask, 0 none, 1 there (total, done; next: the next item, "" when all done) */
    int (*spec)(Engine *e, int id, int *total, int *done, char *next, unsigned nextcap);
    int (*spec_act)(Engine *e, int id, const char *act, char *err, unsigned errcap);   /* "create" / "next"; 1 if done */
    int (*mem_search)(Engine *e, int id, const char *query, char *err, unsigned errcap);   /* the matches go in the thread; how many (-1 error) */
    int (*mem_give)(Engine *e, int id, char *err, unsigned errcap);   /* the related (or best found) thread's notes to the agent */
    char *(*commit_draft)(Engine *e, int id);   /* the message's first draft (a new string), NULL if it couldn't */
    int (*commit_flow)(Engine *e, int id, const char *action, const char *message, char *err, unsigned errcap);   /* "commit" / "push" / "pr": started (the result goes into the thread) */
    int (*plugins)(Engine *e, EngPlugCmd **out, char *summary, unsigned cap);   /* the commands (a new array), what's loaded and not; how many */
    int (*plugins_reload)(Engine *e, char *err, unsigned errcap);
    /* run one: 1 started (msg), 2 it needs your trust first (msg: the question; again with trust 1), 0 refused (msg why) */
    int (*plugin_run)(Engine *e, int id, const char *plugin, int index, int trust, char *msg, unsigned msgcap);
    /* the team server (work/share_core): share the thread ("private", "watch", "comment", "approve", "control"); a comment;
     * pass the last comment to the agent; add a teammate (the server's owner; token: theirs, shown once) */
    int (*share)(Engine *e, int id, const char *level, char *err, unsigned errcap);
    int (*comment)(Engine *e, int id, const char *text, char *err, unsigned errcap);
    int (*comment_send)(Engine *e, int id, char *err, unsigned errcap);
    int (*person_add)(Engine *e, const char *name, char *token, unsigned tokcap, char *err, unsigned errcap);
    int (*takeover)(Engine *e, int id, const char *folder, char *err, unsigned errcap);   /* a desktop's thread, continued here: the new thread's id, 0 refused */
    /* team packs (work/pack_core, on the server: its owner's). act: "list" (msg: each, a line), "fetch" (arg: where; msg:
     * what it brings), "accept", "reject", "update", "rules" (id: the thread's project), "remove" (arg: its name).
     * 1 done (msg: what was said), 0 refused (msg: why) */
    int (*packs)(Engine *e, const char *act, const char *arg, int id, char *msg, unsigned msgcap);
    /* handoffs (work/handoff_core): one written of a thread, for someone ("" whoever picks it up), in the background (1
     * started, 0 refused: err); the ones you may read, newest first (a new array; how many); one's Markdown (a new string) */
    int (*handoff)(Engine *e, int id, const char *recipient, char *err, unsigned errcap);
    int (*handoffs)(Engine *e, EngHandoff **out);
    char *(*handoff_get)(Engine *e, int h);
    /* agent teams: the one there is (plan and graph: new strings, the caller frees them); a plan for a goal (the planner,
     * in the background; in the thread's project); an action: "start", "stop", "resume", "finish", "discard" */
    int (*team)(Engine *e, EngTeam *out);
    int (*team_plan)(Engine *e, int id, const char *goal, char *err, unsigned errcap);
    int (*team_act)(Engine *e, const char *action, char *err, unsigned errcap);
    /* local models: the endpoints and what each offers (a new array; how many); a thread's model: one of an endpoint's
     * (local), or the agent's own (local NULL); 0: err (the project's privacy policy, say) */
    int (*local_list)(Engine *e, EngLocal **out);
    int (*thread_model)(Engine *e, int id, const char *local, const char *model, char *err, unsigned errcap);
    /* traces (roadmap 21, the server owner's): whether turns are recorded, and with content; record, content -1: as they are.
     * Out: what they are now, how many days are kept. 1 if it worked */
    int (*traces)(Engine *e, int record, int content, int *rec, int *con, int *days, char *err, unsigned errcap);
    int (*commands)(Engine *e, int thread, EngCmd *out, int max, char *err, unsigned errcap);   /* the agent's own commands or skills (roadmap 48b): how many, or -1 */
    /* signing an agent in on the server (roadmap 52b): agent "claude"/"codex" starts it, code sends the code its page showed,
     * neither: where it's at. 1 if the server answered (out filled) */
    int (*signin)(Engine *e, const char *agent, const char *code, EngSignin *out, char *err, unsigned errcap);
    int (*bg_tasks)(Engine *e, int thread, EngTask *out, int max, char *err, unsigned errcap);   /* its background tasks still running (roadmap 56b): how many, or -1 */
    int (*stop_task)(Engine *e, int thread, const char *task, char *err, unsigned errcap);         /* stop one: 1 if asked (its end says it stopped) */
    int (*mcp_list)(Engine *e, int thread, EngMcp *out, int max, int *can_off, char *err, unsigned errcap);   /* its MCP servers in trouble (roadmap 54b): how many, or -1 */
    int (*mcp_fix)(Engine *e, int thread, const char *server, const char *what, const char *url, char *err, unsigned errcap);   /* signin, restart, off, callback (url) */
    int (*skills)(Engine *e, int thread, EngSkill *out, int max, char *err, unsigned errcap);   /* a Codex thread's skills, on and off (roadmap 70b): how many, or -1 */
    int (*skill_set)(Engine *e, int thread, const char *name, int enabled, char *err, unsigned errcap);   /* ...one turned off or on: 1, or 0 */
    int (*kept_rules)(Engine *e, int thread, EngRule *out, int max, int *session_only, char *err, unsigned errcap);   /* the rules Claude Code keeps in a file (roadmap 83b): how many, or -1 */
    int (*rule_forget)(Engine *e, int thread, const EngRule *r, char *file, unsigned filecap, char *err, unsigned errcap);   /* ...one taken out of its file: 1 (file: which), or 0 */
    int (*review_choices)(Engine *e, int thread, char (*labels)[300], int max, char *err, unsigned errcap);   /* Codex reviews the changes (roadmap 75b): what it can review, as labels; how many, or -1 */
    int (*review)(Engine *e, int thread, int choice, char *err, unsigned errcap);   /* ...one chosen: started (1), or 0 */
    int (*codex_goal)(Engine *e, int thread, const char *objective, long long budget, const char *action, char *err, unsigned errcap);   /* Codex's own goal (roadmap 77b): given one (objective), or "pause", "resume", "clear": 1, or 0 */
    int (*setup_items)(Engine *e, int thread, EngSetupItem *out, int max, char *err, unsigned errcap);   /* Codex takes on Claude Code's setup (roadmap 69b): what it finds, asked (waits for it); how many, or -1 (err says) */
    int (*setup_import)(Engine *e, int thread, const int *chosen, int n, char *err, unsigned errcap);   /* ...the chosen ones brought over: 1, or 0 */
    int (*models)(Engine *e, int thread, EngModel *out, int max, char *cur, unsigned curcap, char *err, unsigned errcap);   /* Claude Code's own models to pick from (roadmap 68b): how many (0: none listed), or -1; cur: its model */
    int (*modes)(Engine *e, int thread, char (*out)[24], int max, char *cur, unsigned curcap, char *err, unsigned errcap);   /* the modes to switch to (roadmap 57b): how many, or -1; cur: its mode */
    int (*set_mode)(Engine *e, int thread, const char *mode, char *err, unsigned errcap);
    int (*compacts)(Engine *e, int thread, EngCompact *out, int max, char *cur, unsigned curcap, char *err, unsigned errcap);   /* where Claude Code compacts (roadmap 86b): the choices, how many (0: not a Claude thread), or -1; cur: its choice */
    int (*set_compact)(Engine *e, int thread, const char *choice, char *err, unsigned errcap);
    int (*fallbacks)(Engine *e, EngFallback *out, int max, char *cur, unsigned curcap, char *err, unsigned errcap);   /* another model when Claude's fails (roadmap 90b): the models to choose (None not among them), or -1; cur: what's set ("": none) */
    int (*set_fallback)(Engine *e, const char *value, char *said, unsigned saidcap, char *err, unsigned errcap);   /* "" for none: 1 if taken, said what it means now */
    int (*to_background)(Engine *e, int thread, char *err, unsigned errcap);   /* send what Claude Code runs in the foreground to the background (roadmap 95): 1 if asked; the answer comes in the thread */
    int (*claude_status)(Engine *e, int thread, char *err, unsigned errcap);   /* Claude Code's own /status (roadmap 96): 1 if asked; the thread says it */
    int (*repos)(Engine *e, int thread, const char *add, const char *remove, char *list, unsigned listcap, char *err, unsigned errcap);   /* a thread's other repositories (roadmap 101): one attached (add) or removed (remove), or neither; 1 if done, list: them now, one a line; what's said comes in the thread */
    int (*ci)(Engine *e, int thread, int fix, char *err, unsigned errcap);
    int (*fix)(Engine *e, int thread, char *err, unsigned errcap);
    int (*next)(Engine *e, int thread, EngNext *out, int max, char *err, unsigned errcap);   /* what to do next after the last turn (roadmap 111): how many, best first, or -1 */
    int (*next_do)(Engine *e, int thread, const char *kind, char *err, unsigned errcap);   /* ...do one: 1 if sent to the agent */
    char *(*insights)(Engine *e, int thread);   /* cost and cache for the thread (roadmap 110): its report, Markdown (a new string), or NULL */   /* "Ask the agent to fix this" (roadmap 109): the last failed step, quoted, sent; 1 if sent */
    int (*budget)(Engine *e, int thread, double set, double *limit, double *spent, char *err, unsigned errcap);   /* a thread's spending limit (roadmap 108): set (set >= 0; 0 none) or only read (set < 0); 1 if done, *limit and *spent as they now stand */
    int (*prs)(Engine *e, int thread, EngPr *out, int max, char *err, unsigned errcap);   /* other people's pull requests (roadmap 107): the thread's repository's open ones, how many, or -1 (err: why) */
    int (*pr_comments)(Engine *e, int thread, int number, char *err, unsigned errcap);   /* how many review comments a pull request has (read now), or -1 */
    int (*pr_thread)(Engine *e, int thread, int number, const char *kind, char *err, unsigned errcap);   /* a thread on its branch ("checkout", "review", "address"): the new thread, or 0 */   /* a branch's CI checks (roadmap 105): asked (fix 0), or the failing ones handed to the agent (fix 1); 1 if done; the thread says the answer */
    int (*cd_trust)(Engine *e, int thread, char *err, unsigned errcap);   /* Claude Code moved to another folder (roadmap 97): trust the folder it asked about, and move; the thread says the answer */
    int (*unsteer)(Engine *e, int thread, char *err, unsigned errcap);   /* take back the message sent while Claude Code works (roadmap 88b): 1 if asked; what happens comes in the thread */
    int (*fast)(Engine *e, int thread, int *now_on, char *err, unsigned errcap);   /* Fast, turned on if it isn't, off if it is (roadmap 89b): 1 if taken, *now_on what it is now; what the agent says comes in the thread */
    int (*task_output)(Engine *e, int thread, const char *task, char *err, unsigned errcap);
    int (*plans)(Engine *e, char *out, unsigned cap, int *asking);
    char *(*permissions)(Engine *e, int thread);   /* what the agent may do here (roadmap 65b): the agent's answer, as Markdown (a new string), or NULL */
    char *(*hooks)(Engine *e, int thread);   /* which hooks run (roadmap 62b): the agent's list, as Markdown (a new string), or NULL */   /* how much of each plan is used (roadmap 58b): 1 if the server could say; asking: still asking the agents */   /* ask for a background task's output (roadmap 60b) */
    int (*task_output_get)(Engine *e, int thread, EngTaskOut *out, char *err, unsigned errcap);   /* its answer, as last asked: 1 if there's one */   /* in place in a running session, else from its next message */
    /* trace export (roadmap 22, the server owner's): where a project's traces go (folder NULL: everything's), set it, a
     * test trace (msg: whether it arrived, in words; 1 if it did) */
    int (*trace_export_get)(Engine *e, const char *folder, EngTraceExport *out);
    int (*trace_export_set)(Engine *e, const char *folder, const EngTxSet *set, char *err, unsigned errcap);
    int (*trace_export_test)(Engine *e, const char *folder, char *msg, unsigned cap);
    /* the trace viewer (roadmap 23b, the server owner's): the recorded turns that match (NULL or "": any), newest first; a
     * turn as a timeline, markdown (a new string) */
    int (*trace_view)(Engine *e, const char *agent, const char *project, const char *day, int failed, EngTvList *out);
    char *(*trace_turn)(Engine *e, const char *trace_id, const char *day);
    /* a tracing tool on the server's machine (roadmap 24): the ones c3code knows; check one ("check"), or send traces to
     * it ("use"; url NULL: its default; Langfuse's keys) (msg: what happened, in words) */
    int (*trace_local)(Engine *e, EngTool *out, int max);
    /* the plain-language mode (roadmap 25b): where it stands for a thread (its own, "project", and its project's), set a
     * thread's own ("project": back to its project's) or the project's (project 1); tighten what you typed (a helper's
     * turn: then ask how it's going: 1 working, 2 done (text, a new string), 3 it couldn't, 0 nothing asked) */
    int (*plain_get)(Engine *e, int id, char *thread, char *project, char *level, unsigned cap);
    int (*plain_set)(Engine *e, int id, const char *level, int project, char *msg, unsigned cap);
    int (*plain_tighten)(Engine *e, int id, const char *text, char *err, unsigned cap);
    int (*plain_tightened)(Engine *e, int id, char **text);
    /* the prompt sharpener (roadmap 112): what you typed, rewritten by a helper as a clear brief; then ask how it's going,
     * as plain_tightened answers */
    int (*sharpen)(Engine *e, int id, const char *text, char *err, unsigned cap);
    int (*sharpened)(Engine *e, int id, char **text);
    /* the server's scheduled automations (roadmap 114): how many (-1 couldn't), and its file; one run now (the thread, in
     * *thread), or turned off or on ("run", "on", "off") */
    int (*autos)(Engine *e, EngAuto *out, int max, char *file, unsigned fcap, char *err, unsigned errcap);
    int (*auto_do)(Engine *e, const char *name, const char *act, int *thread, char *err, unsigned errcap);
    /* phone notifications (roadmap 115): as they are (set: a JSON object of what changes, or NULL just to ask); a test sent */
    int (*notify)(Engine *e, const char *set, EngNotify *out, char *err, unsigned errcap);
    int (*notify_test)(Engine *e, char *err, unsigned errcap);
    /* Linear (roadmap 116): connected, as whom (key: one to check and keep, "" to forget, NULL just to ask; waits for
     * Linear's answer); your open issues (how many, -1 couldn't); a thread started from one (its id in *thread) */
    /* project notes (roadmap 118): a helper's rules from the thread's last exchange (how many, up to 3 of 400 bytes each; -1
     * couldn't: err says why; waits for the helper), and one kept under "## Notes" in the project's context file */
    /* bookmarks (roadmap 121): one marked or unmarked (entry, or -1: the last reply; *marked says which), the thread's
     * (how many, -1 couldn't), one whole (a new string, NULL couldn't) */
    int (*bookmark)(Engine *e, int thread, int entry, int *marked, char *err, unsigned errcap);
    int (*bookmarks)(Engine *e, int thread, EngBookmark *out, int max);
    char *(*bookmark_text)(Engine *e, int thread, int entry);
    int (*routing)(Engine *e, const char *agent, int set, char *quick, unsigned qcap, char *deep, unsigned dcap, char *err, unsigned errcap);   /* model routing (roadmap 134): an agent's quick and deep models, read (set 0) or set (1) */
    int (*proj_settings)(Engine *e, int thread, int field, const char *value, EngProj *out, char *err, unsigned errcap);   /* a project's settings (roadmap 135): read (field -1), or one set (0-3 the lines, 4 quiet: value "1" or "", 5 the webhook, 6 the daily budget) */
    int (*history)(Engine *e, EngPast *out, int max, char *err, unsigned errcap);   /* your past messages, newest first, each once (roadmap 133); -1 if it couldn't ask */
    int (*thread_act)(Engine *e, int thread, int what, int *other, char *err, unsigned errcap);   /* roadmap 133: 0 a thread like this one (*other), 1 the walk-through */
    char *(*context_md)(Engine *e, int thread, int draft, int *other, char *err, unsigned errcap);   /* roadmap 132: the project's AGENTS.md as a document (draft 0), or drafted by the agent in a thread of its own (draft 1: *other, NULL returned) */
    int (*crossreview)(Engine *e, int thread, const char *agent, int back, int *other, char *err, unsigned errcap);   /* roadmap 131: back 0, another agent reviews the last turn (*other: the review); back 1, the review's feedback sent back (*other: that thread) */
    char *(*spending_csv)(Engine *e, char *err, unsigned errcap);   /* the last 30 days as the desktop's CSV (roadmap 130); NULL if it couldn't ask */
    char *(*doctor)(Engine *e, char *err, unsigned errcap);   /* the agent doctor (roadmap 129): run, waited for; its report (Markdown), NULL if it couldn't ask */
    int (*resend)(Engine *e, int thread, const char *model, char *err, unsigned errcap);   /* your last message again with another model, that turn only (roadmap 128) */
    int (*after)(Engine *e, int thread, int after, const char *text, char *back, unsigned bcap, char *err, unsigned errcap);   /* a message that waits for another thread's turn (roadmap 127); after < 0: cancelled, its text in back */
    int (*procs)(Engine *e, int thread, EngProc *out, int max, int n, char **output, char *err, unsigned errcap);   /* the thread's background processes (roadmap 139): how many, or -1; with n, that one's output in *output (a new string) */
    int (*proc_start)(Engine *e, int thread, const char *command, char *err, unsigned errcap);   /* started: its number, or 0 with why */
    int (*proc_act)(Engine *e, int thread, int n, const char *act, char *err, unsigned errcap);   /* "stop", "restart", "send": 1 done */
    char *(*triage)(Engine *e, int thread, char *err, unsigned errcap);
    int (*triage_act)(Engine *e, int thread, int what, const char *ids, char *err, unsigned errcap);   /* (roadmap 142) 0 fix them (a task batch), 1 label them on GitHub; ids: "12, 15" or "all"; how many, 0 with why */   /* the thread's last ticket triage, as Markdown (roadmap 141); NULL with why */
    int (*replay)(Engine *e, int thread, EngStep **out, int *undo, char *err, unsigned errcap);   /* the last turn's steps (roadmap 138): how many (*out a new array; free each body and result, then it), or -1 with why */
    char *(*share_page)(Engine *e, int thread, char *file, unsigned fcap);   /* the conversation as one web page (roadmap 137), its file name in file; NULL if it couldn't ask */
    char *(*export_md)(Engine *e, int thread, char *file, unsigned fcap);   /* the whole conversation as Markdown (roadmap 126), its file name in file; NULL if it couldn't ask */
    int (*overview)(Engine *e, EngOvRow *out, int max, char *err, unsigned errcap);   /* the changes across projects (roadmap 125): how many folders, most recent first; -1 if it couldn't ask */
    int (*search)(Engine *e, const char *q, EngHit *out, int max, char *err, unsigned errcap);   /* search inside conversations (roadmap 124): how many found, newest first; -1 refused (err says why) */
    char *(*away)(Engine *e, int *nothing);   /* "while you were away" (roadmap 123): the Markdown, the last one's span to now, as the desktop's command; NULL if it couldn't ask */
    int (*prompts_save)(Engine *e, int thread, const char *name, char *saved, unsigned scap, char *err, unsigned errcap);   /* the thread as a saved prompt (roadmap 120): the name it got */
    int (*notes)(Engine *e, int thread, char rules[][400], int max, char *err, unsigned errcap);
    int (*notes_keep)(Engine *e, int thread, const char *rule, char *err, unsigned errcap);
    int (*linear)(Engine *e, const char *key, char *name, unsigned ncap, char *err, unsigned errcap);
    int (*linear_issues)(Engine *e, EngIssue *out, int max, char *err, unsigned errcap);
    int (*linear_import)(Engine *e, const char *folder, const char *team, char *said, unsigned scap, char *err, unsigned errcap);   /* into the board (roadmap 119): what it says */
    int (*linear_start)(Engine *e, const char *issue, const char *folder, const char *agent, int *thread, char *err, unsigned errcap);
    int (*linear_spec)(Engine *e, int thread, int what, const char *arg, char *err, unsigned errcap);   /* roadmap 122: 0 the spec's open items to a team (arg), 1 an issue's (arg) sub-issues into the spec, 2 the thread's issue Done; (roadmap 140) 3 the repository's GitHub issues to a team (arg), 4 a Linear issue (arg) to GitHub; what happens is said in the thread */
    /* a project's test command (roadmap 113): set (NULL: just ask; "": none); what it is now, and the guess from its files */
    int (*tests)(Engine *e, int thread, const char *set, char *cmd, unsigned cmdcap, char *guess, unsigned gcap, char *err, unsigned errcap);
    /* the checker (roadmap 26b): the last reply's marks, markdown (a new string); hand the worst sentences back or not (the
     * owner's; handback -1: as it is; out: what it is now) */
    char *(*plain_check)(Engine *e, int id);
    int (*plain_settings)(Engine *e, int handback, int *now, char *err, unsigned cap);
    /* does plain language help? (roadmap 27b): a trial of a task, from a thread (its number, 0: err); the latest trial (or
     * trial n): 1 running, 2 done (report, markdown, a new string), 0 none */
    int (*plain_trial_start)(Engine *e, int id, const char *text, const char *level, char *err, unsigned cap);
    int (*plain_trial_get)(Engine *e, int trial, int *number, char **report);
    /* the review gate (roadmap 28b): its switch for the thread's project (on: 1, 0, or -1 just to ask; switching is the
     * owner's) and where it stands (state: "none", "reviewing" or "waiting"; findings, when it waits: a new string, or
     * NULL); 1 on, 0 off, -1 couldn't (err). Answering: "commit", "send" or "neither" */
    int (*review_gate)(Engine *e, int id, int on, char *state, unsigned statecap, char **findings, char *err, unsigned cap);
    int (*review_gate_answer)(Engine *e, int id, const char *choice, char *err, unsigned cap);
    /* a review's findings (roadmap 166c): the thread's, into out (free with rf_free); set >= 0 puts that one in state
     * ("open", "resolved", "dismissed") first. How many; -1 couldn't (err) */
    int (*findings)(Engine *e, int id, int set, const char *state, RfReview *out, char *err, unsigned cap);
    int (*trace_local_act)(Engine *e, const char *action, const char *tool, const char *url, const char *public_key, const char *key, const char *key_env, char *msg, unsigned cap);
    int (*races)(Engine *e, EngRace **out);          /* every race, newest first (a new array); how many */
    int (*race_start)(Engine *e, int id, const char *task, const char *const *agents, int n, char *err, unsigned errcap);   /* its id, or 0 */
    int (*race_judge)(Engine *e, int race, char *err, unsigned errcap);   /* a judge compares the attempts; 1 if it started */
    int (*race_resume)(Engine *e, int race, char *err, unsigned errcap);
    int (*notice)(Engine *e, char *out, unsigned cap);
    int (*ask)(Engine *e, int id, EngAsk *out);   /* the thread's question (an MCP server's or Claude's), if one waits (roadmap 38b, 39b) */
    int (*ask_answer)(Engine *e, int id, const char *action, const char *content_json, char *err, unsigned errcap);   /* accept (content), decline, cancel */   /* what the server says needs you beyond the threads (roadmap 32: the agent's sign-in); 1 if any */  /* after a restart: the interrupted attempts go on; 1 if any did */
    /* after a restart, a held trial: how "go_on" (both sides carry on) or "report" (as things stand); 1 if done */
    int (*plain_trial_resume)(Engine *e, int trial, const char *how, char *err, unsigned errcap);
    int (*race_pick)(Engine *e, int race, int attempt, int discard_others, char *msg, unsigned msgcap);   /* 1 if merged; msg says what happened */
    int (*rewind)(Engine *e, int id, int entry, int files, int *new_id, char *request, unsigned reqcap, char *err, unsigned errcap);   /* files: Claude Code puts back the files it changed (roadmap 71b) */
    int (*rewind_files)(Engine *e, int id, int entry, char *words, unsigned cap, int *can);   /* which files a rewind there puts back, said for the question (roadmap 71b): can, if Claude Code would put some back; 0 if it couldn't be asked */
    /* one general call (roadmap 159): POST path with body (JSON text); 1 if it worked; said: the server's words (its
     * "said" or "message", or its error) */
    int (*act)(Engine *e, const char *path, const char *body, char *said, unsigned cap);
    int (*people)(Engine *e, char names[][40], int max);   /* the server's people (the owner's): how many, -1 couldn't */
    int (*goal_checkpoints)(Engine *e, int loop, EngCheckpoint *out, int max);   /* a goal's checkpoints (roadmap 160): how many */
    char *(*health)(Engine *e);   /* Claude Code's sign-in, checked again, and the usage limits agents warned of or reached (roadmap 160): Markdown, a new string; NULL couldn't */
    /* what changed since the last poll (ENG_* bits); *thread: which thread, when it's one */
    int (*poll)(Engine *e, int *thread);
    void (*close)(Engine *e);
};

#endif
