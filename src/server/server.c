/* c3code-server: c3code without a window. Threads in folders, driven through the remote page or its API, on any POSIX
 * system. Built from the portable parts only: platform/posix, core/http, providers/claude_stream, the page.
 *   c3code-server [--port 8765] [--lan] [--token T] [--data DIR] [--claude PATH]
 * Agents: Claude Code (stream-json), Codex (app-server JSON-RPC) and Grok, OpenCode, Cursor (ACP); approvals are
 * answered from the page. */
#define _XOPEN_SOURCE 700
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <signal.h>
#include <time.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <ctype.h>
#include <pthread.h>
#include "cJSON.h"
#include "platform/platform.h"
#include "core/sse_hub.h"
#include "git/review_core.h"
#include "work/usage_line.h"
#include "core/sha256.h"
#include "work/done_checks.h"
#include "work/explain.h"
#include "work/rewind.h"
#include "work/sandbox_policy.h"
#include "work/context_report.h"
#include "work/fast_mode.h"
#include "work/extra_repos.h"
#include "work/saved_prompts.h"
#include "work/ci_checks.h"
#include "work/next_steps.h"
#include "work/sharpen_brief.h"
#include "work/project_notes.h"
#include "work/automations_core.h"
#include "work/push_req.h"
#include "work/linear_api.h"
#include "work/away_digest.h"
#include "work/convo_search.h"
#include "work/agent_doctor.h"
#include "work/cross_review.h"
#include "work/review_findings.h"
#include "work/share_page.h"
#include "work/turn_steps.h"
#include "work/triage_parse.h"
#include "work/focus.h"
#include "work/pull_reqs.h"
#include "work/thread_budget.h"
#include "work/insights_calc.h"
#include "core/textutil.h"
#include "core/placeholders.h"
#include "work/agent_git.h"
#include "work/onboarding.h"
#include "work/outline.h"
#include "engine/turn.h"
#include "engine/agent_cmd.h"
#include "work/loop_core.h"
#include "work/race_core.h"
#include "work/board_core.h"
#include "work/board_rules.h"
#include "work/spec_parse.h"
#include "work/memory_rank.h"
#include "work/plugins_core.h"
#include "work/share_core.h"
#include "work/mirror_core.h"
#include "work/handoff_core.h"
#include "work/team_core.h"
#include "work/goal_core.h"
#include "work/local_models.h"
#include "work/trace.h"
#include "work/trace_export.h"
#include "work/trace_view.h"
#include "work/trace_local.h"
#include "work/plain_lang.h"
#include "work/ste_check.h"
#include "work/plain_trial.h"
#include "work/review_gate.h"
#include "work/agent_health.h"
#include "work/mcp_ask.h"
#include "git/risk_rules.h"
#include "core/version.h"
#include "work/agent_signin.h"
#include "work/plan_usage.h"
#include "work/hooks_list.h"
#include "work/perm_rules.h"
#include "work/settings_edit.h"
#include "work/claude_models.h"
#include "work/ext_import.h"
#include "work/pack_core.h"
#include "git/git_core.h"
#include "core/http.h"
#include "providers/claude_stream.h"
#include "providers/codex_rpc.h"
#include "providers/acp_rpc.h"
#include "features/remote_page.h"

int pl_run_posted(void);   /* platform/posix: run what was posted to the main loop */

typedef struct { char role[12]; char *text; char who[40]; long long at; } Entry;   /* (at: when, for "while you were away", roadmap 123; 0 before v2.88) */   /* who: the person who sent it, commented, answered ("" the agent, c3code) */
typedef struct {
    int id, gen;
    char uid[24], title[200], folder[1024], session[128], mode[24], agent[16];   /* session: saved, to resume */
    Turn tn;                     /* the agent's session (engine/turn): busy, the approval waiting, the protocol state */
    PlProc *proc;
    Entry *e; int ne, ce;
    double cost; long long updated;
    int ev_known, ev_busy, ev_wait, ev_ne, ev_started; char ev_title[200], ev_running[300];   /* what the event stream last said about it (ev_known 0: say it again; ev_started: its entries are followed) */
    double ev_cost;              /* the cost when its last turn ended: the next turn's is the difference */
    int done_state, done_rounds, done_running, done_sending;   /* the definition of done: 0 none, 1 met, 2 not; fix rounds */
    char done_print[65];         /* the repository's state when the checks last ran (they run again when it changes) */
    char *carry;                 /* context for the next message to the agent (a rewound thread's earlier conversation) */
    char fork_from[128], fork_at[64], fork_drops[64], fork_revert[128], cl_uuid[64];   /* a rewind the agent remembers (roadmap 67b): the session it forks, up to there; Claude Code's last entry, kept */
    int declined;                /* the request the model declined, no other model taking it: its entry + 1, until the next message (roadmap 72b), for the message box */
    char *rw_carry, *rw_msg; int rw_afresh;
    char *ei_found; time_t ei_at, ei_asked; char *ei_why;   /* Codex takes on Claude Code's setup (roadmap 69b): what it found, as last asked, or why not */   /* ...and if it refuses: the conversation so far and the message, to start afresh with */
    char turn_ckpt[48], redo[48];
    char wt_main[1024], wt_branch[96], wt_base[96];   /* a worktree thread: the main working copy, its branch, where it started */   /* the files as the last turn started (its change summary, undo); after an undo, as they were before it */
    int sandbox;                 /* -1 no policy; else SBX_NONE / SBX_PARTIAL / SBX_ENFORCED for its session */
    int race_id, judge_of;       /* a race's attempt (its race); a race's judge (its race): a helper, not listed or saved; -1 also another helper (a handoff's writer) */
    int handoff_of;              /* a handoff's writer (work/handoff_core): the thread it writes about */
    int plain_own, plain_sent;   /* the plain-language mode (work/plain_lang): its own level + 1 (0: as its project); the level + 1 its agent has had the rules at */
    int tighten_of;              /* a helper tightening a thread's request to the plain-language rules: that thread */
    int tighten_state; char *tightened;   /* (that thread) 0 none, 1 working, 2 done (tightened), 3 it couldn't */
    char tests_top[1024]; int tests_known;   /* (roadmap 113) its repository's top folder, as the test command's key: once (the guess from its files, each time: they change) */
    int done_legacy;
    char linear_id[40];          /* (roadmap 116) the Linear issue it was started from ("" none) */
    char after_uid[24]; char *after_msg; int after_go;   /* a message waiting for another thread's turn (roadmap 127): that thread; the text; 1: it went ahead, sent when this turn ends */
    int bm[64], nbm;             /* (roadmap 121) its bookmarks: entries */
    char auto_name[96];          /* (roadmap 114) the scheduled automation this turn runs, until it ends */
    int auto_look, aside;        /* an automation's result: worth a look (it needs you, until you open it); quiet (set aside, out of the list) */             /* the checks that ran were the test command's (roadmap 113), not a definition of done */
    int tighten_brief;           /* (that thread) what's asked of the helper: 0 plain language, 1 a clear brief (the sharpener, roadmap 112), 2 project notes (roadmap 118) */
    int ste_handbacks, ste_handback_sent, ste_score, ste_total, ste_marked;
    int plain_trial;             /* a side of a plain-language trial (roadmap 27b): its number */   /* the checker (work/ste_check): handed back for this request; its last reply's score */
    char handoff_for[40], handoff_by[40];
    int team_planner;            /* an agent team's planner (work/team_core): a helper */
    int team_judge;              /* an agent team's race step's judge: the task (+1) it judges; a helper */
    int board_stage;             /* the stage you set by moving its card (work/board_rules' BOARD_STAGE_*) */
    int related;                 /* an earlier thread in its project about the same thing (work/memory_rank), 0 none */
    int committing;              /* a commit / push / pull request is under way (git/git_core's flow), or waits for the review gate */
    int gate_of;                 /* the review gate's reviewer (work/review_gate): the thread whose commit it reviews; a helper */
    int lines_seen; char *exit_msg; const char *exit_hint;   /* (roadmap 32) whether the agent said anything; how its process ended, and what fixes it */
    int ask_claude;   /* the last question was Claude's own (roadmap 39b), for what's said when it goes */
    int ask_codex;    /* ...or Codex's own (roadmap 80b) */
    char mode_before_plan[24];   /* a Codex thread in Plan mode: the mode Implement goes back to (roadmap 80b) */
    char *retry_line;            /* the agent retries an API error: what to say while it does (roadmap 42b), or NULL */
    int session_lost;            /* Claude Code couldn't save its session (a full disk): it can't be resumed (roadmap 43b) */
    int allow_switch;            /* Claude Code stopped before going on with another account's conversation: its next start goes on with it (--allow-account-switch, once: roadmap 163) */
    int task_failed;             /* a background task failed: it needs you until your next message (roadmap 44b) */
    int mcp_trouble;             /* MCP servers that failed or need signing in, this session (roadmap 45b) */
    char mcp_bad[8][80]; int mcp_bad_st[8], nmcp_bad;   /* which, and how, to fix from here (roadmap 54b) */
    char *ctx_md, *ctx_why; time_t ctx_at, ctx_asked;
    char *side_q, *side_next, *side_hist; int side_waiting;
    char cd_trust[1024];   /* Claude Code moved to another folder (roadmap 97b): the folder it asked to be trusted in, exactly, until the person answers ("" none) */
    char *back_text; int back_n;   /* a message sent while it works, the last one taken back, and how many (roadmap 88b: the page puts it back in its message box) */
    char *side_last; int side_last_ok, side_n;   /* (the last answer, or why not, and how many: for the page to say it to a screen reader) */   /* a question on the side (roadmap 87b): the one being answered, the one waiting, the earlier ones (JSON) */
    char *prs_out; long long prs_at; int prs_asking; int prv_number, prv_asking; char *prv_view, *prv_lines;   /* other people's pull requests (work/pull_reqs, roadmap 107): gh's list, as last asked; one's view and line comments */
    int fix_entry;   /* "Ask the agent to fix this" (roadmap 109): the last failed step, its entry + 1, until the next message */
    NsStep next[5]; int nnext, next_gen;   /* what to do next (work/next_steps, roadmap 111): worked out after a turn, until the next message */
    Budget budget;   /* its spending limit (work/thread_budget, roadmap 108) */
    char ci_last[300];           /* the last CI result it said (roadmap 125: the changes across projects) */
    char *ci_fix; int ci_asking;   /* CI checks (work/ci_checks, roadmap 105): the failure to hand to the agent, as last asked; a check under way */
    char repos[4200]; int repos_restart, repos_told;   /* its other repositories, one a line (work/extra_repos, roadmap 101); its session starts again with the next message to take them; another agent has been told them */
    char compact[12];            /* where Claude Code compacts, chosen for it (roadmap 86b): "" its own setting, a window, "auto", "off" */
    char git_did[600]; long long git_did_at;   /* what Claude Code last did to the repository, in words, and when (roadmap 91b) */
    int fast, fast_on;           /* Fast, chosen for it (roadmap 89b): FAST_AGENT, FAST_ON, FAST_OFF; and whether the agent says it runs fast (not kept) */
    double ctx_used, ctx_window, ctx_compact;   /* how full, by Claude Code's own measure after its last turn (roadmap 85b): window 0 not known; compact -1 it won't, 0 not said */
    char *perms_md; time_t perms_at, perms_asked;   /* what the agent may do here, as last asked (roadmap 65b): the list, or why not */
    char *perms_json;            /* (Claude Code's answer itself: the rules it keeps in a file, roadmap 83b) */
    char rf_beh[8], rf_src[24], rf_rule[700], rf_file[1400]; int rf_tries; time_t rf_next;   /* a rule taken out of its file, until Claude Code no longer lists it (roadmap 83b) */
    char *rwf_words; int rwf_can, rwf_entry, rwf_new; time_t rwf_at, rwf_asked;   /* a rewind's files, as Claude Code last said for the dry run (roadmap 71b); the new thread its real answer is said in */
    char *hooks_md; time_t hooks_at, hooks_asked;   /* which hooks run, as last asked (roadmap 62b): the list, or why not */   /* Claude Code's own account of its context, as last asked (roadmap 59b) */
    char tout_task[64]; char *tout_text; long long tout_total; int tout_ok, tout_trunc, tout_seq;   /* a background task's output, as last asked (roadmap 60b) */
    char mcp_link_srv[80], mcp_link[1200];               /* a sign-in's page, shown (its callback is on this computer: paste back where the browser ended) */
    int gate_state, gate_verdict; char *gate_findings; void *gate_flow;   /* (that thread) 0 none, 1 reviewing, 2 waiting for you; the verdict, its findings; the commit that waits (an SFlow) */
    char model[96];              /* the model you chose ("" the agent's default) */
    char review_of[24];          /* a cross-agent review (roadmap 131): the thread it reviews ("" none) */
    cJSON *findings;             /* a review's findings (work/review_findings, roadmap 166), saved with the thread */
    char **rp_lines; int rp_n, rp_cap; size_t rp_bytes;   /* the last turn's steps, as work/turn_steps reads them (roadmap 138): Claude Code's tool_use / tool_result lines; Codex's and the others' as c3's tool events */
    int setup_running; char *setup_msg[4]; int nsetup_msg;   /* a new worktree being set up (roadmap 135): what was sent meanwhile waits for it */
    char model_back[96]; int model_back_set;   /* "Resend with" (roadmap 128): the thread's own model, to go back to when this turn ends */
    char local_ep[40];           /* on a local model (work/local_models): its endpoint ("" the agent's own, a cloud model) */
    char owner[40];              /* whose it is (work/share_core); the server's owner for older threads */
    int share;                   /* SH_*: what the team may do with it */
    /* a desktop's thread, mirrored here (work/mirror_core, roadmap 15b): no agent of its own; its conversation as the
     * desktop last pushed it, whether it's working, the approval it waits for, and what the team did, for it to pull */
    int mirror, mirror_busy, mirror_seen;   /* seen: the entries the desktop has pulled (they're in its conversation now) */
    char *mirror_md, *mirror_appr;
    MirrorPull *mq;
} HThread;

static HThread *g_t[512];
static int g_nt, g_next_id = 1, g_port = 8765, g_lan;
static char g_data[1024], g_token[80], g_claude[1024] = "claude", g_codex[1024] = "codex", g_grok[1024] = "grok",
            g_opencode[1024] = "opencode", g_cursor[1024] = "cursor-agent",
            g_gemini[1024] = "gemini", g_qwen[1024] = "qwen", g_goose[1024] = "goose", g_copilot[1024] = "copilot";
static int is_acp(const void *t);
static const char *agent_name(const void *t);
static int is_codex(const void *t);
static volatile sig_atomic_t g_run = 1;
static PlSock *g_listener;
static SseHub *g_hub;   /* /api/events: the live stream (core/sse_hub) */
static void stream_events(PlSock *c, const char *who, int admin);

static HThread *by_id(int id) { for (int i = 0; i < g_nt; i++) if (g_t[i]->id == id) return g_t[i]; return NULL; }
static void path_of(char *out, size_t cap, const HThread *t, const char *ext) { snprintf(out, cap, "%s/threads/%s%s", g_data, t->uid, ext); }

/* the people (work/share_core, roadmap 15a): <data>/people.json, a name and a token each; the server's own token is its
 * owner's (the admin). g_actor, g_admin: who's asking, while a request is answered (api_main) */
static Person g_people[PEOPLE_MAX];
static int g_npeople;
static char g_owner_name[40] = "owner", g_actor[40];
static int g_admin;

static void people_save(void)
{
    char p[1100], tmp[1110], *s = people_json(g_people, g_npeople);
    snprintf(p, sizeof p, "%s/people.json", g_data);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    if (s && pl_write_file(tmp, s, strlen(s))) { rename(tmp, p); chmod(p, 0600); }   /* tokens: yours to read */
    free(s);
}

static void people_load(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/people.json", g_data);
    char *s = pl_read_file(p, NULL);
    g_npeople = s ? people_parse(s, g_people, PEOPLE_MAX) : 0;
    free(s);
}

static int is_owner(const HThread *t) { return g_actor[0] && !strcmp(t->owner, g_actor); }

static cJSON *g_backlog;   /* the board's backlog (work/board_core) */
static char *g_plugin_trust;   /* the trusted plugin manifests' hashes, a line each (work/plugins_core) */
static char g_fallback[96];   /* another of Claude Code's models for a turn whose model fails ("": none; roadmap 90b) */
/* team packs (work/pack_core, roadmap 16b): the server's owner's, in <data>/packs/<name>: their plugins and MCP servers in
 * use here, their rules in a project when asked; a fetched one waits (pending) until it's accepted or not */
static cJSON *g_spacks;
static char g_pack_pending[1100], g_pack_pending_src[600], g_packs_msg[600];
static int g_packs_checking;
static long long g_packs_checked;

static char *smcp(const char *folder, char *path, size_t cap)   /* the project's MCP servers and the packs' (the project's win); path: a file of them, or "" */
{
    char top[1024], mp[1200];
    if (!git_toplevel(folder, top, sizeof top)) snprintf(top, sizeof top, "%s", folder);
    snprintf(mp, sizeof mp, "%s/.mcp.json", top);
    char *proj = pl_read_file(mp, NULL), *packs[8];
    int n = 0;
    const cJSON *p;
    cJSON_ArrayForEach(p, g_spacks) if (n < 8) { const char *d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "dir")); if (d && (packs[n] = pack_file(d, "mcp.json"))) n++; }
    if (path) snprintf(path, cap, "%s", proj ? mp : "");
    if (!n) return proj;
    char *m = pack_mcp_merge(proj, (const char *const *)packs, n);
    for (int i = 0; i < n; i++) free(packs[i]);
    free(proj);
    if (path && m) {   /* Claude reads a file: the merged copy */
        unsigned h = 2166136261u;
        for (const char *c = top; *c; c++) h = (h ^ (unsigned char)*c) * 16777619u;
        snprintf(path, cap, "%s/mcp-%08x.json", g_data, h);
        pl_write_file(path, m, strlen(m));
    }
    return m;
}
static BatchCore g_sbatch;  /* the task batch (work/board_core): one at a time, as the desktop's */
static Team g_steam;        /* the agent team (work/team_core): one at a time, as the desktop's */
/* handoffs (work/handoff_core, roadmap 17): written here (a helper reads the thread) or sent by a desktop; each a Markdown
 * file in <data>/handoffs, listed in the index. thread: the server thread it's about (0 none, or a desktop's) */
#define MAX_HANDOFFS 400
typedef struct { int id, thread; char thread_uid[24], title[200], author[40], recipient[40], file[200]; long long made; } SHandoff;
static SHandoff g_ho[MAX_HANDOFFS];
static int g_nho, g_next_ho = 1;
static cJSON *shandoffs_json(int for_people);   /* (below) */
static void shandoff_done(HThread *sc);
static void stighten_done(HThread *sc);
static void sgate_done(HThread *sc);
static int sexe_found(const char *cmd);
static void ste_after_turn(HThread *t, int failed);
static cJSON *sgoals_save(void);   /* (below) */
static void sgoals_load(const cJSON *a);
static cJSON *sloops_save(void);   /* the other loops, races, trials, the gate's question: what a restart keeps (roadmap 29) */
static void sloops_load(const cJSON *a);
static cJSON *sraces_save(void);
static void sraces_load(const cJSON *a);
static cJSON *strials_save(void);
static void strials_load(const cJSON *a);
static cJSON *sgate_save_thread(const HThread *t);
static void sgate_load_thread(HThread *t, const cJSON *g);
static char *last_reply(const HThread *t);
static HThread *by_uid(const char *uid);

static void save_index(void)
{
    cJSON *root = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(root, "threads");
    for (int i = 0; i < g_nt; i++) {
        HThread *t = g_t[i];
        if (t->judge_of) continue;   /* a race's judge: a helper, gone with the server */
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "uid", t->uid);
        cJSON_AddStringToObject(o, "title", t->title);
        cJSON_AddStringToObject(o, "folder", t->folder);
        cJSON_AddStringToObject(o, "session", t->session);
        cJSON_AddStringToObject(o, "mode", t->mode);
        if (t->mode_before_plan[0]) cJSON_AddStringToObject(o, "mode_before_plan", t->mode_before_plan);
        if (t->model[0]) cJSON_AddStringToObject(o, "model", t->model);
        if (t->local_ep[0]) cJSON_AddStringToObject(o, "local_ep", t->local_ep);
        if (t->fork_from[0]) { cJSON_AddStringToObject(o, "fork_from", t->fork_from); cJSON_AddStringToObject(o, "fork_at", t->fork_at); cJSON_AddStringToObject(o, "fork_drops", t->fork_drops); cJSON_AddStringToObject(o, "fork_revert", t->fork_revert); }   /* (roadmap 67b) */
        { const char *cu = t->tn.cl_last_uuid[0] ? t->tn.cl_last_uuid : t->cl_uuid; if (*cu) cJSON_AddStringToObject(o, "cl_uuid", cu); }
        if (t->plain_own) cJSON_AddStringToObject(o, "plain", plain_level_name(t->plain_own - 1));
        cJSON_AddStringToObject(o, "agent", t->agent);
        if (t->wt_branch[0]) { cJSON_AddStringToObject(o, "wt_main", t->wt_main); cJSON_AddStringToObject(o, "wt_branch", t->wt_branch); cJSON_AddStringToObject(o, "wt_base", t->wt_base); }
        cJSON_AddNumberToObject(o, "cost", t->cost);
        if (t->compact[0]) cJSON_AddStringToObject(o, "compact", t->compact);   /* (roadmap 86b) */
        if (t->repos[0]) cJSON_AddStringToObject(o, "repos", t->repos);   /* (roadmap 101) */
        if (t->budget.budget > 0) { cJSON_AddNumberToObject(o, "budget", t->budget.budget); if (t->budget.warned) cJSON_AddBoolToObject(o, "budget_warned", 1); if (t->budget.hit) cJSON_AddBoolToObject(o, "budget_hit", 1); }   /* (roadmap 108) */
        if (t->repos_told) cJSON_AddBoolToObject(o, "repos_told", 1);
        if (t->auto_look) cJSON_AddBoolToObject(o, "auto_look", 1);   /* (roadmap 114) */
        if (t->linear_id[0]) cJSON_AddStringToObject(o, "linear", t->linear_id);   /* (roadmap 116) */
        if (t->model_back_set) cJSON_AddStringToObject(o, "model_back", t->model_back);   /* (roadmap 128) */
        if (t->review_of[0]) cJSON_AddStringToObject(o, "review_of", t->review_of);   /* (roadmap 131) */
        if (t->findings) cJSON_AddItemToObject(o, "findings", cJSON_Duplicate(t->findings, 1));   /* (roadmap 166) */
        if (t->after_msg) { cJSON *af = cJSON_AddObjectToObject(o, "after"); cJSON_AddStringToObject(af, "uid", t->after_uid); cJSON_AddStringToObject(af, "text", t->after_msg); if (t->after_go) cJSON_AddBoolToObject(af, "go", 1); }   /* (roadmap 127) */
        if (t->nbm) cJSON_AddItemToObject(o, "bookmarks", cJSON_CreateIntArray(t->bm, t->nbm));   /* (roadmap 121) */
        if (t->aside) cJSON_AddBoolToObject(o, "aside", 1);
        if (t->fast) cJSON_AddNumberToObject(o, "fast", t->fast);   /* (roadmap 89b) */
        if (t->git_did[0]) { cJSON_AddStringToObject(o, "git_did", t->git_did); cJSON_AddNumberToObject(o, "git_did_at", (double)t->git_did_at); }   /* (roadmap 91b) */
        if (t->ctx_window > 0) { cJSON_AddNumberToObject(o, "ctx_used", t->ctx_used); cJSON_AddNumberToObject(o, "ctx_window", t->ctx_window); cJSON_AddNumberToObject(o, "ctx_compact", t->ctx_compact); }   /* (roadmap 85b) */
        cJSON_AddNumberToObject(o, "updated", (double)t->updated);
        if (t->board_stage) cJSON_AddNumberToObject(o, "board_stage", t->board_stage);
        cJSON_AddStringToObject(o, "owner", t->owner);
        if (t->share) cJSON_AddNumberToObject(o, "share", t->share);
        if (t->race_id) cJSON_AddNumberToObject(o, "race", t->race_id);   /* an attempt in a race */
        if (t->plain_trial) cJSON_AddNumberToObject(o, "trial", t->plain_trial);   /* a side of a plain trial */
        if (t->gate_state) cJSON_AddItemToObject(o, "gate", sgate_save_thread(t));   /* the review gate's question (or a review that was under way) */
        if (t->mirror) {   /* its conversation as last pushed, beside it */
            cJSON_AddBoolToObject(o, "mirror", 1);
            char mp[1200];
            snprintf(mp, sizeof mp, "%s/%s.mirror.md", g_data, t->uid);
            if (t->mirror_md) pl_write_file(mp, t->mirror_md, strlen(t->mirror_md));
        }
        cJSON_AddItemToArray(a, o);
    }
    if (g_backlog) cJSON_AddItemToObject(root, "backlog", cJSON_Duplicate(g_backlog, 1));
    if (g_plugin_trust) cJSON_AddStringToObject(root, "plugin_trust", g_plugin_trust);
    if (g_fallback[0]) cJSON_AddStringToObject(root, "claude_fallback", g_fallback);   /* (roadmap 90b) */
    if (g_spacks) cJSON_AddItemToObject(root, "packs", cJSON_Duplicate(g_spacks, 1));
    if (g_nho) cJSON_AddItemToObject(root, "handoffs", shandoffs_json(0));
    { cJSON *bt = batch_core_to_json(&g_sbatch); if (bt) cJSON_AddItemToObject(root, "batch", bt); }
    { cJSON *tm = team_to_json(&g_steam); if (tm) cJSON_AddItemToObject(root, "team", tm); }
    { cJSON *gl = sgoals_save(); if (cJSON_GetArraySize(gl)) cJSON_AddItemToObject(root, "goals", gl); else cJSON_Delete(gl); }
    { cJSON *x = sloops_save(); if (cJSON_GetArraySize(x)) cJSON_AddItemToObject(root, "loops", x); else cJSON_Delete(x); }
    { cJSON *x = sraces_save(); if (cJSON_GetArraySize(x)) cJSON_AddItemToObject(root, "races", x); else cJSON_Delete(x); }
    { cJSON *x = strials_save(); if (cJSON_GetArraySize(x)) cJSON_AddItemToObject(root, "trials", x); else cJSON_Delete(x); }
    char *s = cJSON_Print(root), p[1100], tmp[1110];
    snprintf(p, sizeof p, "%s/index.json", g_data);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    if (s && pl_write_file(tmp, s, strlen(s))) rename(tmp, p);   /* never a half-written index */
    free(s);
    cJSON_Delete(root);
}

static void add_entry(HThread *t, const char *role, const char *text, int persist)
{
    if (t->ne == t->ce) { t->ce = t->ce ? t->ce * 2 : 32; t->e = realloc(t->e, (size_t)t->ce * sizeof *t->e); }
    snprintf(t->e[t->ne].role, sizeof t->e[t->ne].role, "%s", role);
    snprintf(t->e[t->ne].who, sizeof t->e[t->ne].who, "%s", g_actor);   /* who's asking (a request), or "" (the agent, c3code) */
    t->e[t->ne].text = strdup(text ? text : "");
    t->e[t->ne].at = (long long)time(NULL);
    t->ne++;
    t->updated = (long long)time(NULL);
    if (!persist) return;
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "role", role);
    cJSON_AddStringToObject(o, "text", text ? text : "");
    if (g_actor[0]) cJSON_AddStringToObject(o, "who", g_actor);
    cJSON_AddNumberToObject(o, "c3ts", (double)t->e[t->ne - 1].at);
    char *s = cJSON_PrintUnformatted(o), p[1100];
    cJSON_Delete(o);
    path_of(p, sizeof p, t, ".jsonl");
    FILE *f = fopen(p, "ab");
    if (f && s) { fputs(s, f); fputc('\n', f); }
    if (f) fclose(f);
    free(s);
}

static void load_all(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/index.json", g_data);
    char *s = pl_read_file(p, NULL);
    cJSON *root = s ? cJSON_Parse(s) : NULL, *o;
    free(s);
    cJSON_ArrayForEach(o, cJSON_GetObjectItemCaseSensitive(root, "threads")) {
        if (g_nt == 512) break;
        HThread *t = calloc(1, sizeof *t);
    t->sandbox = -1;
        t->sandbox = -1;   /* not known until its session starts */
        t->id = g_next_id++;
        const cJSON *v;
        #define GS(k, dst) if ((v = cJSON_GetObjectItemCaseSensitive(o, k)) && cJSON_IsString(v)) snprintf(dst, sizeof dst, "%s", v->valuestring)
        GS("uid", t->uid); GS("title", t->title); GS("folder", t->folder); GS("session", t->session); GS("mode", t->mode); GS("agent", t->agent); GS("wt_main", t->wt_main); GS("wt_branch", t->wt_branch); GS("wt_base", t->wt_base); GS("owner", t->owner); GS("model", t->model); GS("local_ep", t->local_ep);
        GS("fork_from", t->fork_from); GS("fork_at", t->fork_at); GS("fork_drops", t->fork_drops); GS("fork_revert", t->fork_revert); GS("cl_uuid", t->cl_uuid);   /* (roadmap 67b) */
        GS("mode_before_plan", t->mode_before_plan);   /* (roadmap 80b) */
        GS("compact", t->compact); if (!compact_choice_valid(t->compact)) t->compact[0] = 0;   /* (roadmap 86b) */
        { const cJSON *bv = cJSON_GetObjectItemCaseSensitive(o, "budget"); if (cJSON_IsNumber(bv) && bv->valuedouble > 0) { t->budget.budget = bv->valuedouble; t->budget.warned = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "budget_warned")); t->budget.hit = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "budget_hit")); } }   /* (roadmap 108) */
        GS("repos", t->repos); t->repos_told = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "repos_told"));   /* (roadmap 101) */
        { const char *li = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "linear")); if (li) snprintf(t->linear_id, sizeof t->linear_id, "%s", li); }
        { const char *ro = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "review_of")); if (ro) snprintf(t->review_of, sizeof t->review_of, "%s", ro); }   /* (roadmap 131) */
        { const cJSON *fd = cJSON_GetObjectItemCaseSensitive(o, "findings"); if (cJSON_IsObject(fd)) t->findings = cJSON_Duplicate(fd, 1); }   /* (roadmap 166) */
        { const char *mb = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "model_back")); if (mb) { snprintf(t->model_back, sizeof t->model_back, "%s", mb); t->model_back_set = 1; } }   /* (roadmap 128: back at the next turn's end) */
        { const cJSON *af = cJSON_GetObjectItemCaseSensitive(o, "after"); const char *au = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(af, "uid")), *ax = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(af, "text"));
          if (au && ax) { snprintf(t->after_uid, sizeof t->after_uid, "%s", au); t->after_msg = strdup(ax); t->after_go = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(af, "go")); } }   /* (roadmap 127) */
        { const cJSON *b, *bms = cJSON_GetObjectItemCaseSensitive(o, "bookmarks"); cJSON_ArrayForEach(b, bms) if (cJSON_IsNumber(b) && t->nbm < 64) t->bm[t->nbm++] = b->valueint; }   /* (roadmap 121) */
        t->auto_look = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "auto_look")); t->aside = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "aside"));   /* (roadmap 114) */
        { const cJSON *fv = cJSON_GetObjectItemCaseSensitive(o, "fast"); if (cJSON_IsNumber(fv) && fast_choice_valid(fv->valueint)) t->fast = fv->valueint; }   /* (roadmap 89b) */
        { const char *gd = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "git_did")); const cJSON *ga = cJSON_GetObjectItemCaseSensitive(o, "git_did_at"); if (gd) { snprintf(t->git_did, sizeof t->git_did, "%s", gd); t->git_did_at = cJSON_IsNumber(ga) ? (long long)ga->valuedouble : 0; } }   /* (roadmap 91b) */
        { const char *pv = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "plain")); if (plain_level_parse(pv) >= 0) t->plain_own = plain_level_parse(pv) + 1; }
        if (!t->agent[0]) strcpy(t->agent, "claude");
        #undef GS
        t->cost = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "cost"));
        if (t->cost != t->cost) t->cost = 0;
        { const cJSON *cu = cJSON_GetObjectItemCaseSensitive(o, "ctx_used"), *cw = cJSON_GetObjectItemCaseSensitive(o, "ctx_window"), *cc = cJSON_GetObjectItemCaseSensitive(o, "ctx_compact");   /* (roadmap 85b) */
          if (cJSON_IsNumber(cw) && cw->valuedouble > 0) { t->ctx_window = cw->valuedouble; t->ctx_used = cJSON_IsNumber(cu) ? cu->valuedouble : 0; t->ctx_compact = cJSON_IsNumber(cc) ? cc->valuedouble : 0; } }
        t->updated = (long long)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "updated"));
        const cJSON *bs = cJSON_GetObjectItemCaseSensitive(o, "board_stage");
        if (cJSON_IsNumber(bs)) t->board_stage = bs->valueint;
        if (!t->owner[0]) snprintf(t->owner, sizeof t->owner, "%s", g_owner_name);   /* older threads: the server's owner's */
        const cJSON *shv = cJSON_GetObjectItemCaseSensitive(o, "share");
        if (cJSON_IsNumber(shv) && shv->valueint > 0 && shv->valueint < SH_COUNT) t->share = shv->valueint;
        { int ri = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "race")), ti = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "trial")); t->race_id = ri > 0 ? ri : 0; t->plain_trial = ti > 0 ? ti : 0; }
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "mirror"))) {
            char mp[1200];
            snprintf(mp, sizeof mp, "%s/%s.mirror.md", g_data, t->uid);
            t->mirror = 1;
            t->mirror_md = pl_read_file(mp, NULL);
        }
        g_t[g_nt++] = t;
        path_of(p, sizeof p, t, ".jsonl");
        char *log = pl_read_file(p, NULL);
        for (char *q = log ? strtok(log, "\n") : NULL; q; q = strtok(NULL, "\n")) {
            cJSON *e = cJSON_Parse(q);
            const cJSON *r = cJSON_GetObjectItemCaseSensitive(e, "role"), *x = cJSON_GetObjectItemCaseSensitive(e, "text");
            const char *wh = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(e, "who"));
            snprintf(g_actor, sizeof g_actor, "%s", wh ? wh : "");   /* who it was */
            if (cJSON_IsString(r) && cJSON_IsString(x)) { long long u = t->updated; add_entry(t, r->valuestring, x->valuestring, 0); t->updated = u; const cJSON *ts = cJSON_GetObjectItemCaseSensitive(e, "c3ts"); t->e[t->ne - 1].at = cJSON_IsNumber(ts) ? (long long)ts->valuedouble : 0; }
            g_actor[0] = 0;
            cJSON_Delete(e);
        }
        free(log);
        if (cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(o, "gate"))) sgate_load_thread(t, cJSON_GetObjectItemCaseSensitive(o, "gate"));   /* (after its conversation: what it says goes last) */
    }
    const char *ptr = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "plugin_trust"));
    if (ptr) g_plugin_trust = strdup(ptr);
    snprintf(g_fallback, sizeof g_fallback, "%s", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "claude_fallback")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "claude_fallback")) : "");   /* (roadmap 90b) */
    const cJSON *pks = cJSON_GetObjectItemCaseSensitive(root, "packs");
    if (cJSON_IsArray(pks)) g_spacks = cJSON_Duplicate(pks, 1);
    const cJSON *hos = cJSON_GetObjectItemCaseSensitive(root, "handoffs"), *ho;
    cJSON_ArrayForEach(ho, hos) {
        if (g_nho >= MAX_HANDOFFS) break;
        SHandoff *h = &g_ho[g_nho++];
        memset(h, 0, sizeof *h);
        h->id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(ho, "id"));
        h->thread = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(ho, "thread"));
        h->made = (long long)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(ho, "made"));
        #define HS(k, dst) { const char *v_ = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ho, k)); snprintf(dst, sizeof dst, "%s", v_ ? v_ : ""); }
        HS("title", h->title); HS("author", h->author); HS("for", h->recipient); HS("file", h->file); HS("thread_uid", h->thread_uid);
        #undef HS
        if (h->id >= g_next_ho) g_next_ho = h->id + 1;
    }
    const cJSON *bl = cJSON_GetObjectItemCaseSensitive(root, "backlog");
    if (cJSON_IsArray(bl)) g_backlog = cJSON_Duplicate(bl, 1);
    sgoals_load(cJSON_GetObjectItemCaseSensitive(root, "goals"));
    sloops_load(cJSON_GetObjectItemCaseSensitive(root, "loops"));
    sraces_load(cJSON_GetObjectItemCaseSensitive(root, "races"));
    strials_load(cJSON_GetObjectItemCaseSensitive(root, "trials"));
    if (team_from_json(&g_steam, cJSON_GetObjectItemCaseSensitive(root, "team")) && g_steam.active)
        fprintf(stderr, "c3code-server: an agent team was interrupted: it's held (POST /api/team/resume)\n");
    int queued = batch_core_from_json(&g_sbatch, cJSON_GetObjectItemCaseSensitive(root, "batch"));   /* back, held */
    if (queued >= 0) fprintf(stderr, "c3code-server: a task batch was interrupted: %d task%s still queued (POST /api/batch/resume)\n", queued, queued == 1 ? "" : "s");
    cJSON_Delete(root);
}

/* ---------- the agent ---------- */

typedef struct { int id, gen; char line[]; } LinePost;
static int is_codex(const void *t) { return !strcmp(((const HThread *)t)->agent, "codex"); }
static int is_acp(const void *t)
{
    const char *a = ((const HThread *)t)->agent;
    return !strcmp(a, "grok") || !strcmp(a, "opencode") || !strcmp(a, "cursor") || !strcmp(a, "gemini") || !strcmp(a, "qwen") || !strcmp(a, "goose") || !strcmp(a, "copilot");
}
static const char *agent_signin(const HThread *t)   /* the agent's own sign-in command, for "sign in again" */
{
    const char *a = t->agent;
    return !strcmp(a, "codex") ? "codex login" : !strcmp(a, "gemini") ? "gemini (then /auth)" : !strcmp(a, "copilot") ? "copilot (then /login)" : !strcmp(a, "cursor") ? "cursor-agent login"
         : !strcmp(a, "claude") || !a[0] ? "claude auth login (for a server, claude setup-token)" : "the agent's own sign-in";
}

static const char *agent_name(const void *t)
{
    const char *a = ((const HThread *)t)->agent;
    return !strcmp(a, "codex") ? "Codex" : !strcmp(a, "grok") ? "Grok" : !strcmp(a, "opencode") ? "OpenCode" : !strcmp(a, "cursor") ? "Cursor" : !strcmp(a, "gemini") ? "Gemini" : !strcmp(a, "qwen") ? "Qwen Code" : !strcmp(a, "goose") ? "Goose" : !strcmp(a, "copilot") ? "Copilot" : "Claude";
}


/* ---- the server's side of the turn engine (engine/turn): each event, as the conversation's entries ---- */

static void sk_write(void *c, const char *line) { HThread *t = c; if (t->proc) { pl_proc_write(t->proc, line, strlen(line)); pl_proc_write(t->proc, "\n", 1); } }
static void sk_session(void *c, const char *id) { HThread *t = c; snprintf(t->session, sizeof t->session, "%s", id); t->fork_from[0] = 0; save_index(); }   /* (a fork's own id: from now on it's its own session) */
static void sk_turn_ids(void *c, const char *session, const char *before, const char *prompt, const char *turn)   /* the agent's own ids for the turn, kept, not shown (roadmap 67b): what a rewind forks from */
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "session", session);
    if (before) cJSON_AddStringToObject(o, "before", before);
    if (prompt) cJSON_AddStringToObject(o, "prompt", prompt);
    if (turn) cJSON_AddStringToObject(o, "turn", turn);
    char *js = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    add_entry(c, "turn_ids", js, 1);
    free(js);
}
static void sk_skill_set(void *c, const char *name, int ok, int enabled, const char *why)   /* a Codex skill turned off or on (roadmap 70b): what took effect, in the thread */
{
    char m[600];
    if (ok) snprintf(m, sizeof m, "Codex turned the skill %s %s.", name, enabled ? "on" : "off: it isn't offered until you turn it on again");
    else snprintf(m, sizeof m, "Codex couldn't turn the skill %s off or on (%.400s).", name, why && *why ? why : "it didn't say why");
    add_entry(c, ok ? "info" : "error", m, 1);
    ((HThread *)c)->ev_known = 0;
}
static void sk_ext_import(void *c, int what, int ok, const char *json)   /* Codex takes on Claude Code's setup (roadmap 69b): what it found, kept for /api/setup_from_claude; how it went, in the thread */
{
    HThread *t = c;
    char m[2000];
    if (what == EXT_FOUND) {
        free(t->ei_found); free(t->ei_why);
        t->ei_found = ok ? strdup(json) : NULL;
        t->ei_why = ok ? NULL : strdup(json ? json : "no answer");
        t->ei_at = time(NULL);
    } else if (what == EXT_STARTED && !ok) {
        snprintf(m, sizeof m, "Codex couldn't start bringing Claude Code's setup over (%.400s).", json ? json : "no answer");
        add_entry(t, "error", m, 1);
    } else if (what == EXT_DONE) {
        ei_result_words(json, 1, m, sizeof m);
        add_entry(t, "info", m, 1);
    }
    t->ev_known = 0;
}
static void sk_rewind_result(void *c, int ok, const char *why)   /* a rewind's fork, up to there: taken, or refused (roadmap 67b) */
{
    HThread *t = c;
    const char *nm = is_codex(t) ? "Codex" : "Claude Code", *what = is_codex(t) ? "thread" : "session";
    char m[700];
    t->fork_at[0] = t->fork_drops[0] = t->fork_revert[0] = 0;
    if (ok) {
        free(t->rw_carry); free(t->rw_msg); t->rw_carry = t->rw_msg = NULL;
        snprintf(m, sizeof m, "%s went on from its own %s, up to there: it remembers the conversation as it was.", nm, what);
        add_entry(t, "info", m, 1);
    } else {
        t->fork_from[0] = 0;
        snprintf(m, sizeof m, "%s couldn't go on from its own %s up to there (%.400s), so it starts afresh, with the conversation so far, and your message goes again.", nm, what, why && *why ? why : "it didn't say why");
        add_entry(t, "info", m, 1);
        t->rw_afresh = 1;   /* (the main loop: its session goes, and the message again) */
    }
    t->ev_known = 0;
    save_index();
}
static void sk_rewind_files(void *c, int dry, int ok, const char *json)   /* a rewind's files (roadmap 71b): the dry run's answer, kept for /api/rewind_files; the real one, said in the new thread */
{
    HThread *t = c;
    char w[1400];
    int can = ok && rewind_files_words(json, dry, w, sizeof w);
    if (!ok) snprintf(w, sizeof w, "Claude Code couldn't say which files would go back (%.300s), so they stay as they are.", json ? json : "no answer");
    if (dry) {
        free(t->rwf_words);
        t->rwf_words = strdup(w);
        t->rwf_can = can;
        t->rwf_at = time(NULL);
        return;
    }
    HThread *n = t->rwf_new ? by_id(t->rwf_new) : NULL;
    t->rwf_new = 0;
    add_entry(n ? n : t, ok && can ? "info" : "error", w, 1);
    if (n) n->ev_known = 0;
    t->ev_known = 0;
    save_index();
}
static int srw_point(HThread *t, int u, RewindPoint *rp)   /* the agent's own ids for the turn at entry u (roadmap 67b): its entries, as log lines for rewind_point */
{
    char **all = calloc((size_t)t->ne + 1, sizeof *all);
    for (int i = 0; i < t->ne; i++) {
        cJSON *o = !strcmp(t->e[i].role, "turn_ids") ? cJSON_Parse(t->e[i].text) : NULL;
        if (!o) o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "c3", !strcmp(t->e[i].role, "turn_ids") ? "turn_ids" : t->e[i].role);
        if (!strcmp(t->e[i].role, "user")) cJSON_AddStringToObject(o, "text", t->e[i].text);
        if (!strcmp(t->e[i].role, "checkpoint")) cJSON_AddStringToObject(o, "commit", t->e[i].text);
        all[i] = cJSON_PrintUnformatted(o);
        cJSON_Delete(o);
    }
    int ok = rewind_point(all, t->ne, u, rp);
    for (int i = 0; i < t->ne; i++) free(all[i]);
    free(all);
    return ok;
}
static void sk_changes(void *c, const TcSummary *x)   /* a turn's changes, as the agent says them where there's no git (roadmap 76b): as git's, with the files */
{
    char line[120], m[700];
    tc_line(x, line, sizeof line);
    size_t L = (size_t)snprintf(m, sizeof m, "%s", line);
    for (int i = 0; i < x->n && i < 6 && L + 4 < sizeof m; i++) L += (size_t)snprintf(m + L, sizeof m - L, "%s%.120s", i ? ", " : " (", x->f[i].path);
    if (x->n > 6 && L + 12 < sizeof m) L += (size_t)snprintf(m + L, sizeof m - L, ", and %d more", x->files - 6);
    if (x->n && L + 2 < sizeof m) snprintf(m + L, sizeof m - L, ")");
    add_entry(c, "changes", m, 1);
}
static void sk_goal(void *c, const CgGoal *g, int changed)   /* Codex's own goal (roadmap 77b): its status said as it changes; its use in the thread's JSON */
{
    HThread *t = c;
    if (changed) {
        char m[800];
        if (g->set) cg_changed(g, m, sizeof m); else snprintf(m, sizeof m, "Codex's goal is cleared.");
        add_entry(t, !strcmp(g->status, "blocked") ? "error" : "info", m, 1);
    }
    t->ev_known = 0;
}
static void sk_goal_failed(void *c, const char *why) { char m[600]; snprintf(m, sizeof m, "Codex refused that for its goal (%.400s).", why && *why ? why : "it didn't say why"); add_entry(c, "error", m, 1); }
static void sk_agent_turn(void *c) { ((HThread *)c)->ev_known = 0; }   /* (a turn Codex started itself: busy, from the engine) */
static void sk_text(void *c, const char *x) { add_entry(c, "assistant", x, 1); }
static void sk_tool(void *c, const char *x) { add_entry(c, "tool", x, 1); }
static void sk_thought(void *c, const char *x) { if (x && *x) add_entry(c, "thought", x, 1); }   /* its reasoning, kept; shown when asked (roadmap 103) */
static void sk_tool_error(void *c, const char *x) { HThread *t = c; add_entry(t, "error", x, 1); t->fix_entry = t->ne; }   /* (a failed step: it can go back to the agent, roadmap 109) */
static void sk_approval(void *c, const TurnApproval *a)
{
    if (a->plan) {   /* Claude's plan (roadmap 40b), or Codex's (80b): in the thread, in full */
        size_t L = strlen(a->text ? a->text : "") + 120;
        char *m = malloc(L);
        if (m) { snprintf(m, L, "**%s's plan, for you to approve:**\n\n%s", a->codex_plan ? "Codex" : "Claude", a->text ? a->text : ""); add_entry(c, "plan_review", m, 1); free(m); }   /* its own role: Claude's plan, as Markdown, not one italic line */
        return;
    }
    char m[700];
    if (a->mcp) snprintf(m, sizeof m, "Waiting for approval to run an MCP tool: %.600s", a->text);   /* Codex: an MCP server's tool (roadmap 79b) */
    else snprintf(m, sizeof m, "Waiting for approval to %s: %.600s", a->file ? "edit" : "run", a->text);
    add_entry(c, "info", m, 1);
}
static void sk_approval_gone(void *c) { add_entry(c, "info", ((HThread *)c)->tn.kind == TK_CLAUDE ? "Claude no longer needs that approval." : "Codex no longer needs that approval.", 1); }   /* it withdrew it (roadmap 36b) */
static void sk_ask(void *c, const TurnAsk *q)   /* an MCP server asks you (roadmap 38b), or Claude does (39b): it waits, as something that needs you */
{
    char m[800];
    if (q->codex_own) snprintf(m, sizeof m, "Codex asks you: %.600s", q->message ? q->message : "");   /* Codex's own questions, in Plan mode (roadmap 80b) */
    else if (q->claude) snprintf(m, sizeof m, "Claude asks you: %.600s", q->message ? q->message : "");
    else snprintf(m, sizeof m, "An MCP server asks you (%s): %.600s", q->server, q->message ? q->message : "");
    ((HThread *)c)->ask_claude = q->claude && !q->codex_own;
    ((HThread *)c)->ask_codex = q->codex_own;
    add_entry(c, "info", m, 1);
}
static const char *const *server_modes(const HThread *t)   /* the modes c3code switches for this agent (roadmap 57b), or NULL (ACP: its own) */
{
    static const char *const claude[] = { "default", "acceptEdits", "plan", "bypassPermissions", "auto", NULL }, *const codex[] = { "untrusted", "on-request", "never", "read-only", "plan", NULL };   /* plan: Codex's Plan mode, read-only (roadmap 80b) */
    return is_codex(t) ? codex : is_acp(t) ? NULL : claude;
}
static void sk_mode(void *c, const char *id)   /* Claude Code says its mode changed (an approved plan's, roadmap 40b): the thread's follows */
{
    HThread *t = c;
    if (!id || !*id || !strcmp(t->mode, id) || is_codex(t) || is_acp(t)) return;
    snprintf(t->mode, sizeof t->mode, "%s", id);
    char m[120];
    snprintf(m, sizeof m, "Claude Code is now in %s mode.", id);
    add_entry(t, "info", m, 1);
    save_index();
}
/* ---- limits and retries (roadmap 42b): work/agent_limits reads them, as on the desktop. The agents' limits are the
 * server's (its owner's accounts): said in the thread they came in, and a limit reached in /api/me until it resets ---- */
#define SLIM_MAX 6
static AgentLimit g_slim[2][SLIM_MAX];   /* Claude's, Codex's: as each last said them */
static int g_nslim[2];
static void sk_limit(void *c, const AgentLimit *l, int say)
{
    HThread *t = c;
    int a = is_codex(t) ? 1 : 0;
    al_keep(g_slim[a], &g_nslim[a], SLIM_MAX, l);
    if (!say) return;
    char m[400];
    al_words(l, (long long)time(NULL), m, sizeof m);
    add_entry(t, l->state == AL_REACHED ? "error" : "info", m, 1);
}
static void sk_retry(void *c, const char *line)
{
    HThread *t = c;
    free(t->retry_line);
    t->retry_line = line ? strdup(line) : NULL;
    t->ev_known = 0;   /* (the thread's event says it) */
}
static void sk_said(void *c, int kind, const char *text)   /* what was refused or switched (roadmap 43b): as the desktop says it */
{
    HThread *t = c;
    if (kind == AS_WARNING) { char m[800]; const char *nm = is_codex(t) ? "Codex" : "Claude"; if (!strncmp(text, nm, strlen(nm))) snprintf(m, sizeof m, "%s", text); else snprintf(m, sizeof m, "%s warns: %s", nm, text); add_entry(t, "info", m, 1); return; }   /* (it may name the agent already: roadmap 63b) */
    if (kind == AS_RESET) { add_entry(t, "info", text, 1); return; }
    if (kind == AS_DECLINED) {   /* declined, no other model took it (roadmap 72b): said as an error; the request, for the message box */
        for (int i = t->ne - 1; i >= 0; i--) if (!strcmp(t->e[i].role, "user")) { t->declined = i + 1; break; }
        add_entry(t, "error", text, 1);
        return;
    }   /* the conversation started again (roadmap 49b): the engine follows its new session */
    if (kind == AS_LOCAL) {   /* a local command's answer (/usage...: roadmap 48b), its lines kept (Markdown would join them) */
        size_t L = strlen(text), o = 0;
        char *m = malloc(L * 3 + 1);
        if (!m) return;
        for (size_t i = 0; i < L; i++) { if (text[i] == '\n' && i && text[i - 1] != '\n' && i + 1 < L && text[i + 1] != '\n') { m[o++] = ' '; m[o++] = ' '; } m[o++] = text[i]; }
        m[o] = 0;
        add_entry(t, "cmd_output", m, 1);   /* (a role is at most 11 characters) */
        free(m);
        return;
    }
    add_entry(t, kind == AS_REFUSED || kind == AS_LOST || kind == AS_HOOK ? "error" : "info", text, 1);
    if (kind == AS_LOST) { t->session_lost = 1; t->ev_known = 0; }
}
static void sk_mcp(void *c, const McpSt *st, const char *words)   /* an MCP server that didn't start (roadmap 45b): as the desktop says it */
{
    HThread *t = c;
    int k = 0;
    while (k < t->nmcp_bad && strcmp(t->mcp_bad[k], st->name)) k++;
    if (st->state == MS_OK || st->state == MS_OFF) {
        if (k < t->nmcp_bad) {   /* (roadmap 54b) no longer one to fix */
            memmove(&t->mcp_bad[k], &t->mcp_bad[k + 1], (size_t)(t->nmcp_bad - k - 1) * sizeof t->mcp_bad[0]);
            memmove(&t->mcp_bad_st[k], &t->mcp_bad_st[k + 1], (size_t)(t->nmcp_bad - k - 1) * sizeof t->mcp_bad_st[0]);
            t->nmcp_bad--;
        }
        if (!strcmp(t->mcp_link_srv, st->name)) t->mcp_link_srv[0] = t->mcp_link[0] = 0;
        if (t->mcp_trouble > 0) t->mcp_trouble--;
    } else {
        add_entry(t, "error", words, 1);
        t->mcp_trouble++;
        if (k == t->nmcp_bad && k < 8) { snprintf(t->mcp_bad[k], sizeof t->mcp_bad[k], "%s", st->name); t->nmcp_bad++; }
        if (k < 8) t->mcp_bad_st[k] = st->state;
    }
    t->ev_known = 0;
}
static void sk_mcp_fix(void *c, const char *server, int ev, const char *text)   /* an MCP server fixed from here (roadmap 54b): a sign-in's page shown, not opened */
{
    HThread *t = c;
    if (ev == MF_URL) {
        snprintf(t->mcp_link_srv, sizeof t->mcp_link_srv, "%s", server);
        snprintf(t->mcp_link, sizeof t->mcp_link, "%s", text);
        char m[1500];
        snprintf(m, sizeof m, "Sign in to the MCP server %s: open [its sign-in page](%s). %s", server, text,
                 t->tn.kind == TK_CLAUDE ? "Its last step goes to this computer: when your browser ends on a page that doesn't load, paste that page's address back here."
                                         : "Codex finishes it on the computer it runs on.");
        add_entry(t, "info", m, 1);
    } else {
        if (ev == MF_DONE || ev == MF_FAILED) { if (!strcmp(t->mcp_link_srv, server)) t->mcp_link_srv[0] = t->mcp_link[0] = 0; }
        add_entry(t, ev == MF_FAILED ? "error" : "info", text, 1);
    }
    t->ev_known = 0;
}
static void sk_tasks(void *c, const AtList *l, int ended)   /* its background work (roadmap 44b): as the desktop says it */
{
    HThread *t = c;
    if (ended >= 0 && ended < l->n && l->t[ended].background) {
        char m[1300];
        at_end_words(&l->t[ended], m, sizeof m);
        add_entry(t, l->t[ended].state == AT_FAILED ? "error" : "info", m, 1);
        if (l->t[ended].state == AT_FAILED) t->task_failed = 1;
    }
    t->ev_known = 0;   /* (the thread's event says what's running) */
}
static void sk_task_output(void *c, const char *task, int ok, const char *text, long long total, int truncated)   /* a background task's output (roadmap 60b): kept for the thread's JSON */
{
    HThread *t = c;
    snprintf(t->tout_task, sizeof t->tout_task, "%s", task);
    free(t->tout_text);
    t->tout_text = strdup(text ? text : "");
    t->tout_ok = ok; t->tout_total = total; t->tout_trunc = truncated; t->tout_seq++;
    t->ev_known = 0;
}
static int thread_send(HThread *t, const char *shown);
static void sk_steer_failed(void *c, const char *text, const char *why)   /* Codex didn't take a message while it worked (its turn had ended): it goes as the next one (roadmap 61b) */
{
    HThread *t = c;
    (void)why;
    if (!text || !*text) return;
    if (t->tn.busy) { add_entry(t, "info", "It wasn't taken while it worked: send it again when it's done.", 1); return; }
    add_entry(t, "info", "That turn had just ended, so it goes as your next message.", 1);
    char *x = strdup(text);
    if (x) { thread_send(t, x); free(x); }
}
static void sk_hooks(void *c, int codex, int ok, const char *json)   /* which hooks run (roadmap 62b): kept for /api/hooks */
{
    HThread *t = c;
    free(t->hooks_md);
    t->hooks_md = ok ? (codex ? hooks_codex_markdown(json) : hooks_claude_markdown(json)) : NULL;
    if (!t->hooks_md) {
        char m[600];
        snprintf(m, sizeof m, "%s couldn't list its hooks (%.400s).", codex ? "Codex" : "Claude Code", ok ? "its answer wasn't one c3code knows" : json ? json : "no answer");
        t->hooks_md = strdup(m);
    }
    t->hooks_at = time(NULL);
    t->ev_known = 0;
}
static int running_words(const HThread *t, char *b, size_t cap)   /* what's running now (roadmap 66b), as of now: "" when nothing */
{
    b[0] = 0;
    return t->tn.busy && rn_words(&t->tn.rn, (long long)pl_now_ms(), b, cap);
}
static char *g_claude_models;   /* Claude Code's own model list (roadmap 68b): its initialize answer's models, kept in <data>/claude_models.json */
static void claude_models_load(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/claude_models.json", g_data);
    FILE *f = fopen(p, "rb");
    if (!f) return;
    char b[65536];
    size_t n = fread(b, 1, sizeof b - 1, f);
    fclose(f);
    b[n] = 0;
    ClModel l[CM_MAX];
    if (cm_parse(b, l, CM_MAX, NULL)) { free(g_claude_models); g_claude_models = strdup(b); }
}
static void sk_claude_models(void *c, const char *json)
{
    (void)c;
    if (!json || (g_claude_models && !strcmp(g_claude_models, json))) return;
    free(g_claude_models);
    g_claude_models = strdup(json);
    char p[1100];
    snprintf(p, sizeof p, "%s/claude_models.json", g_data);
    FILE *f = fopen(p, "wb");
    if (f) { fputs(json, f); fclose(f); }
}
static void models_json(const HThread *t, cJSON *o)   /* a Claude thread's models to pick from (roadmap 68b): c3code's "default" first, then Claude Code's own */
{
    ClModel l[CM_MAX], d;
    int n = strcmp(t->agent, "claude") || !g_claude_models ? 0 : cm_parse(g_claude_models, l, CM_MAX, &d);
    if (!n) return;
    cJSON *a = cJSON_AddArrayToObject(o, "models"), *x = cJSON_CreateObject();
    cJSON_AddStringToObject(x, "value", "");
    cJSON_AddStringToObject(x, "name", "Default model");
    cJSON_AddStringToObject(x, "desc", d.desc[0] ? d.desc : "whatever Claude Code is configured to use");
    cJSON_AddItemToArray(a, x);
    for (int i = 0; i < n; i++) {
        x = cJSON_CreateObject();
        cJSON_AddStringToObject(x, "value", l[i].value);
        cJSON_AddStringToObject(x, "name", l[i].name);
        cJSON_AddStringToObject(x, "desc", l[i].desc);
        cJSON_AddItemToArray(a, x);
    }
}
static void sk_perms(void *c, int codex, int ok, const char *json)   /* what the agent may do here (roadmap 65b): kept for /api/permissions */
{
    HThread *t = c;
    free(t->perms_md);
    t->perms_md = NULL;
    if (ok && codex) {   /* the thread's own approval and sandbox first: as engine/turn opens Codex's thread (c3code's mode, or the one switched to) */
        int never = !strcmp(t->tn.mode, "never"), ro = !strcmp(t->tn.mode, "read-only") || !strcmp(t->tn.mode, "plan");
        const char *ap = t->tn.o_approval[0] ? t->tn.o_approval : never ? "never" : "on-request";
        const char *sb = t->tn.o_sandbox[0] ? t->tn.o_sandbox : never ? "danger-full-access" : ro ? "read-only" : "workspace-write";
        t->perms_md = perms_codex_markdown(json, ap, sb);
    } else if (ok) {
        t->perms_md = perms_claude_markdown(json);
        free(t->perms_json);
        t->perms_json = t->perms_md && json ? strdup(json) : NULL;
        if (t->rf_file[0] && t->perms_json) {   /* a rule forgotten (roadmap 83b): gone yet? asked again shortly, a few times */
            int still = se_rule_listed(json, t->rf_beh, t->rf_src, t->rf_rule) == 1;
            if (still && ++t->rf_tries < 5) t->rf_next = time(NULL) + 1;
            else {
                char m[3000];
                se_forgot_words(m, sizeof m, t->rf_beh, t->rf_src, t->rf_rule, t->rf_file, still);
                add_entry(t, still ? "error" : "info", m, 1);
                t->rf_file[0] = 0;
                t->rf_next = 0;
            }
        }
    }
    if (!t->perms_md) {
        char m[600];
        snprintf(m, sizeof m, "%s couldn't say what it may do here (%.400s).", codex ? "Codex" : "Claude Code", ok ? "its answer wasn't one c3code knows" : json ? json : "no answer");
        t->perms_md = strdup(m);
    }
    t->perms_at = time(NULL);
    t->ev_known = 0;
}
static void sk_context(void *c, int ok, const char *json)   /* Claude Code's own account of its context (roadmap 59b): kept for /api/context */
{
    HThread *t = c;
    free(t->ctx_md); free(t->ctx_why);
    t->ctx_md = ok ? context_claude_markdown(json) : NULL;
    t->ctx_why = t->ctx_md ? NULL : strdup(ok ? "its answer wasn't one c3code knows" : json ? json : "no answer");
    t->ctx_at = time(NULL);
    t->ev_known = 0;
}
static cJSON *tasks_json(const HThread *t)   /* its background tasks still running */
{
    cJSON *a = cJSON_CreateArray();
    for (int k = 0; k < t->tn.tasks.n; k++) {
        const AtTask *x = &t->tn.tasks.t[k];
        if (x->state != AT_RUNNING || !x->background) continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "id", x->id);
        cJSON_AddStringToObject(o, "description", x->desc);
        if (x->kind[0]) cJSON_AddStringToObject(o, "kind", x->kind);
        cJSON_AddNumberToObject(o, "steps", x->tool_uses);
        if (x->stopping) cJSON_AddBoolToObject(o, "stopping", 1);   /* (roadmap 56b) */
        cJSON_AddItemToArray(a, o);
    }
    return a;
}
static const AgentLimit *slim_reached(void)   /* a limit reached, not yet reset: Claude's first */
{
    const AgentLimit *l = al_reached(g_slim[0], g_nslim[0], (long long)time(NULL));
    return l ? l : al_reached(g_slim[1], g_nslim[1], (long long)time(NULL));
}
static cJSON *slim_json(void)   /* every limit an agent has warned of or reached, as it last said them */
{
    cJSON *a = cJSON_CreateArray();
    long long now = (long long)time(NULL);
    for (int g = 0; g < 2; g++)
        for (int k = 0; k < g_nslim[g]; k++) {
            const AgentLimit *l = &g_slim[g][k];
            if (l->state == AL_REACHED && l->resets && l->resets <= now) continue;   /* reset since */
            cJSON *o = cJSON_CreateObject();
            char m[400];
            al_words(l, now, m, sizeof m);
            cJSON_AddStringToObject(o, "agent", l->agent);
            cJSON_AddStringToObject(o, "limit", l->which);
            cJSON_AddStringToObject(o, "state", l->state == AL_REACHED ? "reached" : "warning");
            if (l->used >= 0) cJSON_AddNumberToObject(o, "used", l->used);
            if (l->resets) cJSON_AddNumberToObject(o, "resets", (double)l->resets);
            if (l->extra) cJSON_AddBoolToObject(o, "extra", 1);
            cJSON_AddStringToObject(o, "text", m);
            cJSON_AddItemToArray(a, o);
        }
    return a;
}
static void sk_fill(void *c, double used, double window, double compact_at)   /* how full, by Claude Code's own measure, after its turn (roadmap 85b): kept, saved, said */
{
    HThread *t = c;
    t->ctx_window = window;
    t->ctx_compact = compact_at;
    if (used > 0) t->ctx_used = used;
    save_index();
    t->ev_known = 0;
}
static void context_fill_json(cJSON *o, const HThread *t)   /* the thread's "context": how full, in numbers and words (roadmap 85b) */
{
    if (t->ctx_window <= 0) return;
    cJSON *x = cJSON_AddObjectToObject(o, "context");
    char w[100];
    int full = context_getting_full(t->ctx_used, t->ctx_window, t->ctx_compact);
    context_fill_words(t->ctx_used, t->ctx_window, t->ctx_compact, w, sizeof w);
    cJSON_AddNumberToObject(x, "used", t->ctx_used);
    cJSON_AddNumberToObject(x, "window", t->ctx_window);
    cJSON_AddNumberToObject(x, "percent", (int)(t->ctx_used * 100 / t->ctx_window + 0.5));
    if (t->ctx_compact > 0) cJSON_AddNumberToObject(x, "compacts_at", (int)(t->ctx_compact * 100 / t->ctx_window + 0.5));
    if (t->ctx_compact < 0) cJSON_AddBoolToObject(x, "wont_compact", 1);
    cJSON_AddStringToObject(x, "words", w);
    cJSON_AddNumberToObject(x, "full", full);
    if (full) cJSON_AddStringToObject(x, "full_words", full == 2 ? "Claude Code will compact it by itself soon" : "it's getting full, and Claude Code won't compact it by itself");
}
static int agent_start(HThread *t);   /* (below) */
#define SIDE_HIST_MAX 10   /* the earlier questions and answers a question on the side is given, at most */
static const char *side_who(const HThread *t) { return !strcmp(t->agent, "codex") ? "Codex" : "Claude Code"; }   /* (roadmap 94: Codex's too) */
static void side_end(HThread *t)   /* its session ended (or a new one starts): one being answered isn't; the next starts with none before it */
{
    if (t->side_waiting) { char m[200]; snprintf(m, sizeof m, "The question on the side wasn't answered: %s's session ended. Ask it again.", side_who(t)); t->side_waiting = 0; add_entry(t, "error", m, 1); }
    free(t->side_q); t->side_q = NULL;
    free(t->side_next); t->side_next = NULL;
    free(t->side_hist); t->side_hist = NULL;
}
static int side_send(HThread *t, const char *q, char *why, size_t cap)   /* (roadmap 87b): its session started first, resumed, if it isn't running */
{
    if (!t->proc && !agent_start(t)) { snprintf(why, cap, "The question on the side wasn't asked: %s didn't start.", side_who(t)); return 0; }
    if (!turn_side_question(&t->tn, q, t->side_hist)) { snprintf(why, cap, "The question on the side wasn't asked: %s isn't running.", side_who(t)); return 0; }
    free(t->side_q);
    t->side_q = strdup(q);
    t->side_waiting = 1;
    add_entry(t, "side_q", q, 1);
    char said[160];
    snprintf(said, sizeof said, "Asked on the side: %s is answering. It isn't added to the conversation.", side_who(t));
    add_entry(t, "info", said, 1);
    t->ev_known = 0;
    return 1;
}
static int status_is(const char *text)   /* "/status" alone (roadmap 96b) */
{
    if (!text || strncasecmp(text, "/status", 7)) return 0;
    for (const char *e = text + 7; *e; e++) if (*e != ' ' && *e != '\n' && *e != '\t' && *e != '\r') return 0;
    return 1;
}
static int status_ask(HThread *t, char *why, size_t cap)   /* Claude Code's status (roadmap 96b): its own /status, said in the thread when it answers */
{
    if (strcmp(t->agent, "claude")) { snprintf(why, cap, "Claude Code's status is for a Claude Code thread."); return 0; }
    if (!t->proc && !agent_start(t)) { snprintf(why, cap, "Claude Code's status wasn't read: Claude Code didn't start."); return 0; }
    if (!turn_status(&t->tn)) { snprintf(why, cap, "Claude Code's status wasn't read: Claude Code isn't running."); return 0; }
    t->ev_known = 0;
    return 1;
}
static int cd_is(const char *text)   /* "/cd" and a folder, or alone (roadmap 97b) */
{
    return text && !strncasecmp(text, "/cd", 3) && (!text[3] || text[3] == ' ' || text[3] == '\t' || text[3] == '\n');
}
static int cd_ask(HThread *t, const char *path, int trust, char *why, size_t cap)   /* Claude Code moved to another folder (roadmap 97b): its own /cd; trust: the folder it asked about */
{
    char p[1024] = "";
    if (strcmp(t->agent, "claude")) { snprintf(why, cap, "Moving to another folder is for a Claude Code thread."); return 0; }
    if (trust) {
        if (!t->cd_trust[0] || (path && *path && strcmp(path, t->cd_trust))) { snprintf(why, cap, "Claude Code hasn't asked to be trusted in that folder."); return 0; }
        snprintf(p, sizeof p, "%s", t->cd_trust);
    } else if (path) {
        while (*path == ' ' || *path == '\t') path++;
        snprintf(p, sizeof p, "%s", path);
        for (size_t n = strlen(p); n && (p[n - 1] == ' ' || p[n - 1] == '\t' || p[n - 1] == '\n' || p[n - 1] == '\r'); n--) p[n - 1] = 0;
    }
    if (!p[0]) { snprintf(why, cap, "Type the folder after /cd: Claude Code moves there, and the thread with it."); return 0; }
    if (!t->proc && !agent_start(t)) { snprintf(why, cap, "Claude Code didn't move: Claude Code didn't start."); return 0; }
    if (!turn_set_cwd(&t->tn, p, trust ? p : NULL)) { snprintf(why, cap, "Claude Code didn't move: Claude Code isn't running."); return 0; }
    t->cd_trust[0] = 0;   /* (asked: answered, either way) */
    t->ev_known = 0;
    return 1;
}
static void sk_cwd(void *c, int what, const char *folder)   /* Claude Code moved: the thread's folder from now; or it asks to be trusted in a folder */
{
    HThread *t = c;
    if (what == CWD_MOVED) {
        snprintf(t->folder, sizeof t->folder, "%s", folder);
        t->cd_trust[0] = 0;
        save_index();
    } else if (what == CWD_TRUST) {
        char m[1400];
        snprintf(t->cd_trust, sizeof t->cd_trust, "%s", folder);
        snprintf(m, sizeof m, "Claude Code hasn't been trusted in %s. Its settings, hooks and tools would run there: trust it to move this thread there.", folder);
        add_entry(t, "info", m, 1);
    }
    t->ev_known = 0;
}
static void sk_steer_state(void *c, int what, const char *text)   /* a message sent while Claude Code works (roadmap 88b): taken in, taken back, too late */
{
    HThread *t = c;
    char say[700];
    turn_steer_words(what, text, 0, say, sizeof say);
    add_entry(t, "info", say, 1);
    if (what == TS_STEER_BACK) { free(t->back_text); t->back_text = strdup(text ? text : ""); t->back_n++; }
    t->ev_known = 0;
}
static void sk_git(void *c, const char *kind, const char *branch, const char *words, int what)   /* what Claude Code did to the repository (roadmap 91b): said in the thread, and kept as the last it did */
{
    HThread *t = c;
    (void)branch; (void)what;
    if (kind || !words || !*words) return;   /* (a signal to look again: the server keeps no git state of its own) */
    add_entry(t, "info", words, 1);
    snprintf(t->git_did, sizeof t->git_did, "%s", words);
    t->git_did_at = (long long)time(NULL);
    t->ev_known = 0;
    save_index();
}
static void sk_fast_state(void *c, int on, const char *state, const char *reason)   /* Fast (roadmap 89b): what the agent says of it, in the thread */
{
    HThread *t = c;
    char say[600];
    t->fast_on = on;
    fast_state_words(t->tn.kind == TK_CODEX, t->fast, on, state, reason, NULL, say, sizeof say);
    if (say[0]) add_entry(t, "info", say, 1);
    t->ev_known = 0;
}
static void sk_side(void *c, int ok, const char *text)   /* its answer, or why there isn't one: in the thread, set apart, never sent as a message */
{
    HThread *t = c;
    if (!t->side_waiting) return;
    t->side_waiting = 0;
    add_entry(t, ok ? "side" : "side_fail", text, 1);
    free(t->side_last); t->side_last = strdup(text ? text : ""); t->side_last_ok = ok; t->side_n++;
    if (ok) { char *h = cs_side_history_add(t->side_hist, t->side_q, text, SIDE_HIST_MAX); free(t->side_hist); t->side_hist = h; }
    free(t->side_q); t->side_q = NULL;
    if (t->side_next) {   /* the one that waited */
        char *q = t->side_next, why[200];
        t->side_next = NULL;
        if (!side_send(t, q, why, sizeof why)) add_entry(t, "error", why, 1);
        free(q);
    }
    t->ev_known = 0;
}
static int side_ask(HThread *t, const char *q, char *why, size_t cap)   /* 0 refused (why), 1 asked, 2 waits for the one before */
{
    while (q && (*q == ' ' || *q == '\n' || *q == '\t')) q++;
    if (strcmp(t->agent, "claude") && strcmp(t->agent, "codex")) { snprintf(why, cap, "A question on the side is for Claude Code and Codex, so it wasn't sent. Send it as a message instead."); return 0; }
    if (!q || !*q) { snprintf(why, cap, "Type the question after /btw: %s answers it on the side.", side_who(t)); return 0; }
    if (t->side_waiting && !t->proc) side_end(t);   /* (its session ended without a word) */
    if (t->side_waiting) {   /* one at a time: the next waits for this one's answer */
        if (t->side_next) { snprintf(why, cap, "A question on the side is already waiting: ask this one after it's answered."); return 0; }
        t->side_next = strdup(q);
        add_entry(t, "info", "This question on the side waits for the one before it to be answered.", 1);
        return 2;
    }
    return side_send(t, q, why, cap);
}
static void sk_ask_gone(void *c) { add_entry(c, "info", ((HThread *)c)->ask_codex ? "Codex no longer needs an answer." : ((HThread *)c)->ask_claude ? "Claude no longer needs an answer." : "The MCP server no longer needs an answer.", 1); }
/* ---- the spec and memory (work/spec_parse, work/memory_rank, roadmap 3h): SPEC.md at the repository's top (or the folder,
 * outside git); earlier threads in the same project about the same thing. As the desktop says them. ---- */

static void sspec_path(const HThread *t, char *out, size_t cap)
{
    char top[1024];
    if (!git_toplevel(t->folder, top, sizeof top)) snprintf(top, sizeof top, "%s", t->folder);
    snprintf(out, cap, "%s/SPEC.md", top);
}

static int sspec_read(const HThread *t, SpecInfo *si, char *path, size_t cap)   /* 0: there's no spec */
{
    char p[1100];
    sspec_path(t, p, sizeof p);
    if (path) snprintf(path, cap, "%s", p);
    memset(si, 0, sizeof *si);
    char *md = pl_read_file(p, NULL);
    if (!md) return 0;
    spec_parse(md, si);
    free(md);
    return 1;
}

static int same_project(const HThread *a, const HThread *b)
{
    return !strcmp(a->wt_main[0] ? a->wt_main : a->folder, b->wt_main[0] ? b->wt_main : b->folder);
}

static char *smem_text(const HThread *t, char **asks, char **last)   /* its conversation: your messages and the answers */
{
    size_t cap = 1, acap = 1;
    for (int i = 0; i < t->ne; i++) if (!strcmp(t->e[i].role, "user") || !strcmp(t->e[i].role, "assistant")) cap += strlen(t->e[i].text) + 1;
    char *b = malloc(cap), *ab = NULL;
    size_t L = 0, AL = 0;
    b[0] = 0;
    const char *lastr = NULL;
    int nasks = 0;
    if (asks) { acap = 5 * 160 + 1; ab = malloc(acap); ab[0] = 0; }
    for (int i = 0; i < t->ne; i++) {
        int user = !strcmp(t->e[i].role, "user");
        if (!user && strcmp(t->e[i].role, "assistant")) continue;
        L += (size_t)snprintf(b + L, cap - L, "%s\n", t->e[i].text);
        if (!user) lastr = t->e[i].text;
        else if (ab && nasks++ < 5) {
            char one[160];
            snprintf(one, sizeof one, "- %.140s", t->e[i].text);
            for (char *c = one; *c; c++) if (*c == '\n') *c = ' ';
            AL += (size_t)snprintf(ab + AL, acap - AL, "%s\n", one);
        }
    }
    if (asks) *asks = ab;
    if (last) *last = strdup(lastr ? lastr : "");
    return b;
}

static int smem_rank(const HThread *t, const char *query, int *top, int max)   /* the project's earlier threads about it, best first */
{
    double *sc = calloc((size_t)(g_nt ? g_nt : 1), sizeof *sc);
    for (int i = 0; i < g_nt; i++) {
        const HThread *o = g_t[i];
        if (o == t || o->judge_of || !o->ne || !same_project(o, t)) continue;
        char *conv = smem_text(o, NULL, NULL);
        sc[i] = mem_score(query, conv);
        free(conv);
    }
    int n = mem_top(sc, g_nt, top, max);
    if (n && sc[top[0]] < 0) n = 0;
    free(sc);
    return n;
}

static double smem_best_score(const HThread *t, const char *query, int *best)   /* the best one's score (0: none) */
{
    int top[1];
    if (!smem_rank(t, query, top, 1)) return 0;
    char *conv = smem_text(g_t[top[0]], NULL, NULL);
    double sc = mem_score(query, conv);
    free(conv);
    *best = g_t[top[0]]->id;
    return sc;
}

static char *smem_digest(const HThread *o)   /* what the agent is given (work/memory_rank's words) */
{
    char *asks, *last, *conv = smem_text(o, &asks, &last);
    char *d = mem_digest(o->title, asks, last);
    free(conv);
    free(asks);
    free(last);
    return d;
}

/* ---- loops (work/loop_core, roadmap 3f-1b): the core decides; this sends, runs the check, shows. Custom, Understand -> Plan
 * -> Execute -> Reflect, QA, Ralph and ticket triage (roadmap 141). Every message as the desktop says it. ---- */

static int thread_send(HThread *t, const char *shown);   /* (below) */
typedef struct {
    int used, id, tid, awaiting, spec; LoopCore core; char *goal; long long started; double cost_at_start; char why[200];
    GoalCore *gc;               /* a goal's (LCK_GOAL, work/goal_core): its journal, milestones, checkpoints; owned */
    char name[96];              /* a goal's name */
    int want_start;             /* a goal back after a restart: the main loop starts its next turn */
    char **tickets, **results; int nresults;   /* ticket triage (roadmap 141): the tickets (core.ntickets of them); each batch's JSON lines, collected */
} SLoop;
static SLoop g_loops[16];
static int g_loop_seq;
static const char *k_lk_names[] = { "custom", "ralph", "uper", "qa", "triage", "goal" };
static const char *k_ls_names[] = { "starting", "working", "checking", "paused", "done", "stuck", "limit", "stopped", "failed" };
typedef struct { int loop_id; char folder[1024], check[512], hash[64]; int code; char *out; int goal, passed, total; char summary[300]; } SLoopCheck;   /* goal: the definition of done is the check */
static void sloop_start_iter(SLoop *L);

static SLoop *sloop_by_id(int id) { for (int i = 0; i < 16; i++) if (g_loops[i].used && g_loops[i].id == id) return &g_loops[i]; return NULL; }
static int sloop_active(const SLoop *L) { return L->core.state == LCS_STARTING || L->core.state == LCS_RUNNING || L->core.state == LCS_CHECKING; }

typedef struct { int tid, n, ok; char folder[1100]; char ids[50][24], types[50][24], prios[50][8]; } STriLabel;   /* (roadmap 142) */
static void striage_label_said(void *arg)   /* main loop */
{
    STriLabel *j = arg;
    HThread *t = by_id(j->tid);
    if (t) { char m[160]; snprintf(m, sizeof m, "Labelled %d of %d issue%s on GitHub.", j->ok, j->n, j->n == 1 ? "" : "s"); add_entry(t, j->ok == j->n ? "info" : "error", m, 1); t->ev_known = 0; }
    free(j);
}
static void striage_label_worker(void *arg)   /* gh issue edit, each: its type and priority as labels (the desktop's) */
{
    STriLabel *j = arg;
    char gh[1100];
    int have = pl_find_program("gh", gh, sizeof gh);
    for (int i = 0; i < j->n && have; i++) {
        int num = 1;
        for (const char *c = j->ids[i]; *c; c++) if (*c < '0' || *c > '9') num = 0;   /* (GitHub's issue numbers only) */
        if (!num || !j->ids[i][0]) continue;
        char cmd[1400];
        snprintf(cmd, sizeof cmd, "'%s' issue edit %s --add-label '%s' --add-label '%s'", gh, j->ids[i], j->types[i], j->prios[i]);
        int code = 1;
        free(pl_run(cmd, j->folder, NULL, 1u << 16, 60000, &code));
        if (code == 0) j->ok++;
    }
    if (!pl_post_main(striage_label_said, j)) free(j);
}
static int striage_cmp(const void *a, const void *b)   /* most urgent first (work/triage_parse's rank); ties as they came */
{
    cJSON *x = cJSON_Parse(*(char *const *)a), *y = cJSON_Parse(*(char *const *)b);
    int r = triage_priority_rank(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "priority"))) - triage_priority_rank(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(y, "priority")));
    cJSON_Delete(x); cJSON_Delete(y);
    return r ? r : (a > b) - (a < b);
}
static void striage_sort(SLoop *L) { if (L->nresults > 1) qsort(L->results, (size_t)L->nresults, sizeof *L->results, striage_cmp); }
static char *striage_md(SLoop *L)   /* the desktop's "Copy as Markdown" table, most urgent first (a new string) */
{
    striage_sort(L);
    size_t cap = 300;
    for (int i = 0; i < L->nresults; i++) cap += strlen(L->results[i]) + 40;
    char *b = malloc(cap);
    if (!b) return NULL;
    size_t n = (size_t)snprintf(b, cap, "Ticket triage: %d ticket%s, most urgent first.\n\n| # | Title | Type | Priority | Area | Effort | Next |\n|---|---|---|---|---|---|---|\n", L->nresults, L->nresults == 1 ? "" : "s");
    for (int i = 0; i < L->nresults && n < cap; i++) {
        cJSON *j = cJSON_Parse(L->results[i]);
        const char *f[7] = { "id", "title", "type", "priority", "area", "effort", "next" };
        for (int k = 0; k < 7 && n < cap; k++) { const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, f[k])); n += (size_t)snprintf(b + n, cap - n, "| %s ", v ? v : ""); }
        if (n < cap) n += (size_t)snprintf(b + n, cap - n, "|\n");
        cJSON_Delete(j);
    }
    return b;
}
static void sloop_free_triage(SLoop *L) { for (int i = 0; i < L->core.ntickets && L->tickets; i++) free(L->tickets[i]); free(L->tickets); L->tickets = NULL; triage_free(L->results, L->nresults); L->results = NULL; L->nresults = 0; }

static void sloop_finish(SLoop *L, int state, const char *why)
{
    L->core.state = state;
    snprintf(L->why, sizeof L->why, "%s", why ? why : "");
    HThread *t = by_id(L->tid);
    if (t) {
        char line[300];
        snprintf(line, sizeof line, "Loop %s after %d iteration%s: %s", state == LCS_DONE ? "finished" : state == LCS_PAUSED ? "paused" : "stopped",
                 L->core.iter, L->core.iter == 1 ? "" : "s", why ? why : "");
        add_entry(t, state == LCS_DONE ? "info" : "error", line, 1);
        t->ev_known = 0;
    }
    save_index();   /* (what a restart keeps) */
}

static void sloop_check_deliver(void *arg);
static void sloop_check_worker(void *arg)   /* a background thread: the check, and the fingerprint */
{
    SLoopCheck *c = arg;
    c->code = -1;
    if (c->goal) {   /* a goal's: the project's definition of done (work/done_checks), every check */
        DoneDef *dd = calloc(1, sizeof *dd);
        if (done_load(c->folder, dd) == 1 && dd->n) {
            DoneResult *r = calloc((size_t)dd->n, sizeof *r);
            int failed = done_run(c->folder, dd, "%s", r);
            char *sum = done_summary(dd, r);
            c->out = failed ? done_report(dd, r) : NULL;
            snprintf(c->summary, sizeof c->summary, "%s", sum ? sum : "");
            free(sum);
            c->code = failed;
            c->total = dd->n;
            c->passed = dd->n - failed;
            done_results_free(r, dd->n);
            free(r);
        }
        free(dd);
    } else if (c->check[0]) c->out = pl_run(c->check, c->folder, NULL, 1u << 20, 600000, &c->code);
    git_fingerprint(c->folder, c->hash, sizeof c->hash);
    if (!pl_post_main(sloop_check_deliver, c)) { free(c->out); free(c); }
}

static void sloop_run_check(SLoop *L)
{
    HThread *t = by_id(L->tid);
    if (!t) { sloop_finish(L, LCS_FAILED, "its thread is gone"); return; }
    L->core.state = LCS_CHECKING;
    SLoopCheck *c = calloc(1, sizeof *c);
    c->loop_id = L->id;
    snprintf(c->folder, sizeof c->folder, "%s", t->folder);
    snprintf(c->check, sizeof c->check, "%s", L->core.check);
    c->goal = L->gc != NULL;
    pl_thread_start(sloop_check_worker, c);
}

static void sgoal_report_path(const SLoop *L, char *out, size_t cap) { snprintf(out, cap, "%s/goals/goal-%d.md", g_data, L->id); }

static void sgoal_write_report(SLoop *L)   /* the milestone report, after every turn (work/goal_core) */
{
    HThread *t = by_id(L->tid);
    static const char *words[] = { "working", "working", "working", "paused", "done", "stuck", "stopped at a cap", "stopped", "failed" };
    char *md = goal_report(L->gc, L->name, words[L->core.state], L->core.iter, (int)((pl_now_ms() / 1000 - L->started) / 60), L->core.max_minutes,
                           t ? t->cost - L->cost_at_start : 0, L->core.max_cost);
    char dir[1100], p[1200];
    snprintf(dir, sizeof dir, "%s/goals", g_data);
    pl_make_dir(dir);
    sgoal_report_path(L, p, sizeof p);
    if (md) pl_write_file(p, md, strlen(md));
    free(md);
}

static int reply_has(const HThread *t, const char *marker)   /* the last turn's reply says it */
{
    int from = 0;
    for (int i = t->ne - 1; i >= 0; i--) if (!strcmp(t->e[i].role, "user")) { from = i; break; }
    for (int i = from; i < t->ne; i++) if (!strcmp(t->e[i].role, "assistant") && t->e[i].text && strstr(t->e[i].text, marker)) return 1;
    return 0;
}

static void sloop_check_deliver(void *arg)   /* main thread: the core decides; this shows and does */
{
    SLoopCheck *c = arg;
    SLoop *L = sloop_by_id(c->loop_id);
    HThread *t = L ? by_id(L->tid) : NULL;
    if (!L || !t || L->core.state != LCS_CHECKING) { free(c->out); free(c); return; }
    if (L->gc) {   /* a goal: the checks' result, a checkpoint, the report; then the loop's core decides (done: it said so and the checks agree) */
        GoalCore *g = L->gc;
        goal_checks(g, c->total > 0 ? c->passed : 0, c->total, c->summary);
        char m[600];
        if (c->total > 0) { snprintf(m, sizeof m, "Definition of done: %d of %d pass (%s)", c->passed, c->total, c->summary); add_entry(t, c->passed == c->total ? "info" : "error", m, 1); }
        int made = goal_checkpoint(g, t->folder, L->core.iter);
        if (made == 1) { snprintf(m, sizeof m, "Checkpoint %d: %s (turn %d)", g->ncp, g->cp[g->ncp - 1].sha, L->core.iter); add_entry(t, "info", m, 1); }
        else if (made < 0) add_entry(t, "error", "The checkpoint couldn't be committed (git): the goal goes on without it.", 1);
        LoopStep st;
        loop_core_after_check(&L->core, c->total > 0 ? c->code : 0, NULL, c->hash, g->claimed, 0, t->cost - L->cost_at_start, (int)((pl_now_ms() / 1000 - L->started) / 60), &st);
        free(L->core.last_check);
        L->core.last_check = c->out;   /* what failed: for the next prompt */
        free(c);
        for (int i = 0; i < st.nsay; i++) add_entry(t, st.say_error[i] ? "error" : "info", st.say[i], 1);
        if (st.action == LA_FINISH) sloop_finish(L, st.state, st.why);
        sgoal_write_report(L);
        save_index();
        if (st.action == LA_FINISH) return;
        if (t->proc) { pl_proc_kill(t->proc); pl_proc_finish(t->proc, 2000); t->proc = NULL; turn_closed(&t->tn); t->session[0] = 0; }   /* a fresh session each turn */
        sloop_start_iter(L);
        return;
    }
    SpecInfo si;
    if (L->spec && sspec_read(t, &si, NULL, 0) && spec_complete(&si)) { free(c->out); free(c); sloop_finish(L, LCS_DONE, "every spec item is done"); return; }   /* a spec loop is done when the spec is */
    LoopStep st;
    loop_core_after_check(&L->core, c->code, c->check[0] ? (c->out ? c->out : "") : NULL, c->hash,
                          reply_has(t, L->core.marker), L->core.kind == LCK_UPER && reply_has(t, "STAGE_DONE"),
                          t->cost - L->cost_at_start, (int)((pl_now_ms() / 1000 - L->started) / 60), &st);
    free(c->out);
    free(c);
    for (int i = 0; i < st.nsay; i++) add_entry(t, st.say_error[i] ? "error" : "info", st.say[i], 1);
    if (st.collect) {   /* a triage's batch: its JSON lines, as the desktop collects them (work/triage) */
        char *rep = last_reply(t), **res = NULL;
        int n2 = triage_results(rep, &res);
        free(rep);
        for (int i = 0; i < n2; i++) { char **nv = realloc(L->results, (size_t)(L->nresults + 1) * sizeof *nv); if (!nv) { free(res[i]); continue; } L->results = nv; L->results[L->nresults++] = res[i]; }
        free(res);
        char line[120];
        snprintf(line, sizeof line, "Triaged %d of %d tickets so far.", L->nresults, L->core.ntickets);
        add_entry(t, "info", line, 1);
    }
    if (st.show_results) {   /* every ticket: the table, most urgent first */
        char *md = striage_md(L);
        if (md) { add_entry(t, "info", md, 1); free(md); }
    }
    if (st.action == LA_RECHECK) { sloop_run_check(L); return; }
    if (st.action == LA_FINISH) { sloop_finish(L, st.state, st.why); return; }
    if (st.stop_session && t->proc) {   /* fresh context: a new session for the next one */
        pl_proc_kill(t->proc);
        pl_proc_finish(t->proc, 2000);
        t->proc = NULL;
        turn_closed(&t->tn);
        t->session[0] = 0;
    }
    sloop_start_iter(L);
}

static void sroute_apply(HThread *t, int deep, const char *why);   /* (below: model routing, roadmap 134) */
static void sloop_start_iter(SLoop *L)
{
    HThread *t = by_id(L->tid);
    if (!t) { sloop_finish(L, LCS_FAILED, "its thread is gone"); return; }
    L->core.iter++;
    L->core.state = LCS_RUNNING;
    char div[120];
    snprintf(div, sizeof div, "\xE2\x80\x94 Loop iteration %d%s \xE2\x80\x94", L->core.iter, L->core.fresh && L->core.iter > 1 ? " (fresh session)" : "");
    add_entry(t, "info", div, 1);
    char *pr;
    if (L->gc) {   /* a goal's prompt (work/goal_core): its journal, its checks, what failed */
        static DoneDef dd;
        const char *names[DONE_MAX];
        int nn = 0;
        if (done_load(t->folder, &dd) == 1) for (int k = 0; k < dd.n; k++) names[nn++] = dd.c[k].name;
        pr = goal_prompt(L->gc, L->core.iter, names, nn, L->core.last_check, 1);
    } else pr = loop_core_prompt(&L->core, L->goal ? L->goal : "", (const char *const *)L->tickets);
    if (L->core.kind == LCK_UPER) sroute_apply(t, L->core.stage != 3, L->core.stage == 3 ? "executing plan steps" : "this stage");   /* (model routing, roadmap 134: the desktop's) */
    L->awaiting = 1;
    if (!thread_send(t, pr)) { L->awaiting = 0; sloop_finish(L, LCS_FAILED, "couldn't reach the agent"); }
    free(pr);
}

static void sloop_turn_done(HThread *t, int failed)   /* from the turn's end (sk_done) */
{
    for (int i = 0; i < 16; i++) {
        SLoop *L = &g_loops[i];
        if (!L->used || L->tid != t->id || !L->awaiting || L->core.state != LCS_RUNNING) continue;
        L->awaiting = 0;
        if (failed) { sloop_finish(L, LCS_PAUSED, "the turn failed or was interrupted; resume when ready"); if (L->gc) { sgoal_write_report(L); save_index(); } return; }
        if (L->gc) {   /* the reply's PROGRESS and MILESTONE lines, into the goal's journal */
            char *rep = last_reply(t);
            int before = L->gc->nm;
            goal_reply(L->gc, L->core.iter, rep, t->cost - L->cost_at_start, (long long)time(NULL));
            free(rep);
            for (int k = before; k < L->gc->nm; k++) { char m[400]; snprintf(m, sizeof m, "Milestone: %s", L->gc->m[k].text); add_entry(t, "info", m, 1); }
        }
        sloop_run_check(L);
        return;
    }
}

static void sloop_pause_resume(SLoop *L)
{
    HThread *t = by_id(L->tid);
    if (sloop_active(L)) { L->core.state = LCS_PAUSED; snprintf(L->why, sizeof L->why, "paused by you"); L->awaiting = 0; save_index(); return; }
    if (L->core.state != LCS_PAUSED && L->core.state != LCS_STUCK && L->core.state != LCS_LIMIT) return;
    if (L->core.kind == LCK_UPER && L->core.stage == 2) { L->core.stage = 3; if (t) add_entry(t, "info", "Plan approved. Stage: Execute", 1); }   /* the plan, approved */
    if (L->core.state == LCS_LIMIT && L->core.max_iter && L->core.iter >= L->core.max_iter) L->core.max_iter += 5;   /* past a limit: a few more */
    L->core.stall = 0;
    L->why[0] = 0;
    if (t && t->tn.busy) { L->core.state = LCS_RUNNING; L->awaiting = 1; save_index(); return; }   /* (it carries on when this turn ends) */
    sloop_start_iter(L);
    save_index();
}

static cJSON *sloop_json(const SLoop *L)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "id", L->id);
    cJSON_AddNumberToObject(o, "thread", L->tid);
    cJSON_AddStringToObject(o, "kind", k_lk_names[L->core.kind]);
    cJSON_AddStringToObject(o, "state", k_ls_names[L->core.state]);
    cJSON_AddNumberToObject(o, "iteration", L->core.iter);
    if (L->core.kind == LCK_UPER) cJSON_AddStringToObject(o, "stage", k_loop_core_stage[L->core.stage]);
    if (L->core.kind == LCK_TRIAGE) { cJSON_AddNumberToObject(o, "tickets", L->core.ntickets); cJSON_AddNumberToObject(o, "triaged", L->nresults); }   /* (roadmap 141) */
    cJSON_AddStringToObject(o, "why", L->why);
    if (L->gc) {   /* a goal: where it stands */
        const HThread *t = by_id(L->tid);
        cJSON *g = cJSON_AddObjectToObject(o, "goal");
        cJSON_AddStringToObject(g, "name", L->name);
        cJSON_AddStringToObject(g, "objective", L->gc->objective);
        cJSON_AddStringToObject(g, "progress", L->gc->progress);
        cJSON_AddNumberToObject(g, "milestones", L->gc->nm);
        cJSON_AddNumberToObject(g, "checkpoints", L->gc->ncp);
        cJSON *cl = cJSON_AddArrayToObject(g, "checkpoint_list");   /* each one, to go back to (roadmap 158) */
        for (int k = 0; k < L->gc->ncp; k++) {
            const GoalCheckpoint *c = &L->gc->cp[k];
            cJSON *x = cJSON_CreateObject();
            cJSON_AddNumberToObject(x, "n", k + 1);
            cJSON_AddNumberToObject(x, "turn", c->iter);
            cJSON_AddStringToObject(x, "sha", c->sha);
            cJSON_AddNumberToObject(x, "passed", c->passed);
            cJSON_AddNumberToObject(x, "total", c->total);
            cJSON_AddStringToObject(x, "text", c->text);
            cJSON_AddItemToArray(cl, x);
        }
        cJSON_AddNumberToObject(g, "passed", L->gc->last_passed);
        cJSON_AddNumberToObject(g, "total", L->gc->last_total);
        cJSON_AddNumberToObject(g, "spent", t ? t->cost - L->cost_at_start : 0);
        cJSON_AddNumberToObject(g, "budget", L->core.max_cost);
        cJSON_AddNumberToObject(g, "minutes", (double)((pl_now_ms() / 1000 - L->started) / 60));
        cJSON_AddNumberToObject(g, "max_minutes", L->core.max_minutes);
    }
    return o;
}

static cJSON *sgoals_save(void)   /* goals survive a restart, and go on by themselves (the other loops come back held: sloops_save) */
{
    cJSON *a = cJSON_CreateArray();
    for (int i = 0; i < 16; i++) {
        const SLoop *L = &g_loops[i];
        const HThread *t = L->used && L->gc ? by_id(L->tid) : NULL;
        if (!t || !(sloop_active(L) || L->core.state == LCS_PAUSED)) continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "thread", t->uid);
        cJSON_AddStringToObject(o, "name", L->name);
        cJSON_AddNumberToObject(o, "iter", L->core.iter);
        cJSON_AddNumberToObject(o, "max_iter", L->core.max_iter);
        cJSON_AddNumberToObject(o, "stall", L->core.stall);
        cJSON_AddNumberToObject(o, "stall_limit", L->core.stall_limit);
        cJSON_AddNumberToObject(o, "max_minutes", L->core.max_minutes);
        cJSON_AddNumberToObject(o, "max_cost", L->core.max_cost);
        cJSON_AddNumberToObject(o, "spent", t->cost - L->cost_at_start);
        cJSON_AddNumberToObject(o, "elapsed_s", (double)(pl_now_ms() / 1000 - L->started));
        cJSON_AddStringToObject(o, "state_hash", L->core.state_hash);
        cJSON_AddStringToObject(o, "why", L->why);
        cJSON_AddBoolToObject(o, "was_running", sloop_active(L));
        cJSON_AddItemToObject(o, "goal", goal_to_json(L->gc));
        cJSON_AddItemToArray(a, o);
    }
    return a;
}

static void sgoals_load(const cJSON *a)   /* back: a running one goes on by itself (the main loop starts its next turn) */
{
    const cJSON *o;
    cJSON_ArrayForEach(o, a) {
        HThread *t = by_uid(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "thread")));
        SLoop *L = NULL;
        for (int i = 0; i < 16 && !L; i++) if (!g_loops[i].used) L = &g_loops[i];
        GoalCore *g = calloc(1, sizeof *g);
        if (!t || !L || !goal_from_json(g, cJSON_GetObjectItemCaseSensitive(o, "goal"))) { free(g); continue; }
        memset(L, 0, sizeof *L);
        L->used = 1; L->id = ++g_loop_seq; L->tid = t->id; L->gc = g;
        #define GN(k) cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, k))
        L->core.kind = LCK_GOAL; L->core.fresh = 1; L->core.last_check_code = -1;
        L->core.iter = (int)GN("iter"); L->core.max_iter = (int)GN("max_iter"); L->core.stall = (int)GN("stall"); L->core.stall_limit = (int)GN("stall_limit");
        L->core.max_minutes = (int)GN("max_minutes"); L->core.max_cost = GN("max_cost");
        L->cost_at_start = t->cost - GN("spent");
        L->started = (long long)(pl_now_ms() / 1000) - (long long)GN("elapsed_s");
        #undef GN
        snprintf(L->core.marker, sizeof L->core.marker, "%s", k_goal_marker);
        snprintf(L->core.check, sizeof L->core.check, "the definition of done");
        const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "name"));
        snprintf(L->name, sizeof L->name, "%s", v ? v : "Goal");
        v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "state_hash"));
        snprintf(L->core.state_hash, sizeof L->core.state_hash, "%s", v ? v : "");
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "was_running"))) {
            L->core.state = LCS_RUNNING;
            L->want_start = 1;
            char m[300];
            snprintf(m, sizeof m, "Goal \"%s\" goes on after the restart, in a fresh session: its journal says where it stands.", L->name);
            add_entry(t, "info", m, 1);
        } else { L->core.state = LCS_PAUSED; v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "why")); snprintf(L->why, sizeof L->why, "%s", v ? v : "paused"); }
    }
}

static void sgoals_tick(void)   /* the main loop: goals back after a restart start their next turn */
{
    for (int i = 0; i < 16; i++) if (g_loops[i].used && g_loops[i].want_start) { g_loops[i].want_start = 0; sloop_start_iter(&g_loops[i]); }
}

static cJSON *sloops_save(void)   /* the other loops (custom, UPER, QA, a spec's): what a restart keeps (roadmap 29) */
{
    cJSON *a = cJSON_CreateArray();
    for (int i = 0; i < 16; i++) {
        const SLoop *L = &g_loops[i];
        const HThread *t = L->used && !L->gc ? by_id(L->tid) : NULL;
        if (!t || !(sloop_active(L) || L->core.state == LCS_PAUSED || L->core.state == LCS_STUCK || L->core.state == LCS_LIMIT)) continue;   /* (what you could go on with) */
        cJSON *o = cJSON_CreateObject();
        const LoopCore *c = &L->core;
        cJSON_AddStringToObject(o, "thread", t->uid);
        cJSON_AddNumberToObject(o, "id", L->id);
        cJSON_AddStringToObject(o, "kind", k_lk_names[c->kind]);
        cJSON_AddStringToObject(o, "state", k_ls_names[c->state]);
        if (L->goal) cJSON_AddStringToObject(o, "goal", L->goal);
        if (L->spec) cJSON_AddBoolToObject(o, "spec", 1);
        cJSON_AddStringToObject(o, "why", L->why);
        #define LN(k, v) cJSON_AddNumberToObject(o, k, v)
        LN("iter", c->iter); LN("max_iter", c->max_iter); LN("stall", c->stall); LN("stall_limit", c->stall_limit); LN("max_minutes", c->max_minutes);
        LN("stage", c->stage); LN("reflect_rounds", c->reflect_rounds); LN("precheck", c->precheck); LN("reverify", c->reverify); LN("fresh", c->fresh);
        LN("max_cost", c->max_cost); LN("last_check_code", c->last_check_code);
        LN("spent", t->cost - L->cost_at_start); LN("elapsed_s", (double)(pl_now_ms() / 1000 - L->started));
        #undef LN
        cJSON_AddStringToObject(o, "marker", c->marker);
        cJSON_AddStringToObject(o, "check", c->check);
        cJSON_AddStringToObject(o, "state_hash", c->state_hash);
        if (c->last_check) cJSON_AddStringToObject(o, "last_check", c->last_check);
        cJSON_AddItemToArray(a, o);
    }
    return a;
}

static void sloops_load(const cJSON *a)   /* back, held: one that was running is paused where it was, for you to resume */
{
    const cJSON *o;
    cJSON_ArrayForEach(o, a) {
        HThread *t = by_uid(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "thread")));
        const char *kind = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "kind")), *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "state"));
        int k = -1, state = -1;
        for (int i = 0; kind && i < 6; i++) if (!strcmp(kind, k_lk_names[i])) k = i;
        for (int i = 0; st && i < 9; i++) if (!strcmp(st, k_ls_names[i])) state = i;
        SLoop *L = NULL;
        for (int i = 0; i < 16 && !L; i++) if (!g_loops[i].used) L = &g_loops[i];
        if (!t || !L || k < 0 || k == LCK_GOAL || state < 0) continue;
        memset(L, 0, sizeof *L);
        LoopCore *c = &L->core;
        #define GN(x) cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, x))
        #define GS(x, dst) { const char *v_ = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, x)); snprintf(dst, sizeof dst, "%s", v_ ? v_ : ""); }
        int want = (int)GN("id");
        L->used = 1; L->tid = t->id;
        L->id = want > 0 && !sloop_by_id(want) ? want : g_loop_seq + 1;
        if (L->id > g_loop_seq) g_loop_seq = L->id;
        c->kind = k;
        c->iter = (int)GN("iter"); c->max_iter = (int)GN("max_iter"); c->stall = (int)GN("stall"); c->stall_limit = (int)GN("stall_limit"); c->max_minutes = (int)GN("max_minutes");
        c->stage = (int)GN("stage"); c->reflect_rounds = (int)GN("reflect_rounds"); c->precheck = (int)GN("precheck"); c->reverify = (int)GN("reverify"); c->fresh = (int)GN("fresh");
        c->max_cost = GN("max_cost");
        c->last_check_code = cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(o, "last_check_code")) ? (int)GN("last_check_code") : -1;
        L->cost_at_start = t->cost - GN("spent");
        L->started = (long long)(pl_now_ms() / 1000) - (long long)GN("elapsed_s");
        GS("marker", c->marker); GS("check", c->check); GS("state_hash", c->state_hash); GS("why", L->why);
        #undef GN
        #undef GS
        const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "goal"));
        L->goal = v ? strdup(v) : NULL;
        v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "last_check"));
        c->last_check = v ? strdup(v) : NULL;
        L->spec = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "spec"));
        c->state = state;
        if (state == LCS_STARTING || state == LCS_RUNNING || state == LCS_CHECKING) {   /* it was running: held, not restarted */
            c->state = LCS_PAUSED;
            snprintf(L->why, sizeof L->why, "the server restarted; resume it to go on");
            char m[300];
            snprintf(m, sizeof m, "The %s loop was running when the server stopped: it's paused at iteration %d. Resume it to go on.", L->spec ? "spec" : kind, c->iter);
            add_entry(t, "info", m, 1);
        }
    }
}

/* ---- races (work/race_core, roadmap 3f-2b-2): one task, several agents, each in its own worktree (git/git_core); a judge
 * compares them and recommends one; the pick is yours: the winner is committed and merged, the others can go. Every
 * message as the desktop says it. Races are kept across a restart (sraces_save): what was cut off is "interrupted". ---- */

static HThread *thread_new(const char *folder, const char *mode, const char *agent);   /* (below) */
#define MAX_SRACES 8
#define MAX_RACERS 9
typedef struct { int tid; char agent[16], name[24]; long long start_ms, end_ms; int gone, interrupted; } SRacer;   /* interrupted: by a restart, mid-turn */
typedef struct { int used, id; char *task, main[1024]; SRacer e[MAX_RACERS]; int n, judge_tid, winner, picked; char why[2100]; } SRace;
static SRace g_races[MAX_SRACES];
static int g_race_seq;

static SRace *srace_by_id(int id) { for (int i = 0; i < MAX_SRACES; i++) if (g_races[i].used && g_races[i].id == id) return &g_races[i]; return NULL; }

/* ---- project settings (roadmap 135, part 1): a new worktree's setup, commands after each turn, the before-commit command ---- */

static cJSON *g_projects;   /* {main working copy: {setup, copy, after_turn, quiet, before_commit}}, <data>/projects.json */
static cJSON *sprojects(void)
{
    if (g_projects) return g_projects;
    char p[1100];
    snprintf(p, sizeof p, "%s/projects.json", g_data);
    char *s = pl_read_file(p, NULL);
    g_projects = s ? cJSON_Parse(s) : NULL;
    free(s);
    if (!cJSON_IsObject(g_projects)) { cJSON_Delete(g_projects); g_projects = cJSON_CreateObject(); }
    return g_projects;
}
static void sproj_key(const char *folder, const char *wt_main, char *key, size_t cap)   /* the project: its main working copy */
{
    if (wt_main && *wt_main) { snprintf(key, cap, "%s", wt_main); return; }
    if (!git_toplevel(folder, key, cap)) snprintf(key, cap, "%s", folder);
}
static const char *sproj_get(const char *key, const char *name)
{
    const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(sprojects(), key), name));
    return v && *v ? v : NULL;
}

typedef struct { int tid, kind; char folder[1100], from[1100]; char *cmds, *copy, *out; int code; long long ms; char failed[300]; } SCmdJob;   /* kind 0: a worktree's setup; 1: after a turn */

static void scmd_deliver(void *arg)   /* main loop: what ran, said as the desktop says it */
{
    SCmdJob *j = arg;
    HThread *t = by_id(j->tid);
    if (t && j->kind == 0) {
        t->setup_running = 0;
        char m[400];
        if (j->code == 0) {
            snprintf(m, sizeof m, "Worktree ready (setup took %.1fs).", j->ms / 1000.0);
            add_entry(t, "info", m, 1);
            int n = t->nsetup_msg;
            t->nsetup_msg = 0;
            for (int k = 0; k < n; k++) { thread_send(t, t->setup_msg[k]); free(t->setup_msg[k]); }
        } else {
            if (j->out && *j->out) add_entry(t, "cmd_output", j->out, 1);
            snprintf(m, sizeof m, "`%.200s` failed (exit %d).", j->failed, j->code);
            add_entry(t, "error", m, 1);
            for (int k = 0; k < t->nsetup_msg; k++) {   /* back to you, not to an agent in a broken worktree */
                char *gb = malloc(strlen(t->setup_msg[k]) + 200);
                if (gb) { sprintf(gb, "Worktree setup failed, so this wasn't sent to the agent (fix it, or change the project settings, and send it again):\n%s", t->setup_msg[k]); add_entry(t, "error", gb, 1); free(gb); }
                free(t->setup_msg[k]);
            }
            t->nsetup_msg = 0;
        }
        t->ev_known = 0;
    } else if (t && j->kind == 1) {
        if (j->code == 0) { char k2[1100]; sproj_key(t->folder, t->wt_main, k2, sizeof k2); if (!sproj_get(k2, "quiet")) add_entry(t, "info", "\xE2\x9C\x93 After-turn checks passed.", 1); }
        else {
            char m[400];
            if (j->out && *j->out) add_entry(t, "cmd_output", j->out, 1);
            snprintf(m, sizeof m, "After the turn: `%.200s` failed (exit %d).", j->failed, j->code);
            add_entry(t, "error", m, 1);
        }
        t->ev_known = 0;
    }
    free(j->cmds); free(j->copy); free(j->out); free(j);
}

static void scmd_worker(void *arg)   /* the files copied, then each command in turn, stopping at the first failure */
{
    SCmdJob *j = arg;
    long long t0 = (long long)pl_now_ms();
    for (char *q = j->copy; q && *q; ) {   /* files git doesn't carry (.env ...): from the main copy */
        char *nl = strchr(q, '\n');
        if (nl) *nl = 0;
        while (*q == ' ') q++;
        if (*q && !strstr(q, "..")) {
            char src[2300], dst[2300];
            snprintf(src, sizeof src, "%s/%s", j->from, q);
            snprintf(dst, sizeof dst, "%s/%s", j->folder, q);
            size_t n = 0;
            char *data = pl_read_file(src, &n);
            if (data) {
                char dir[2300];
                snprintf(dir, sizeof dir, "%s", dst);
                for (char *c = dir + strlen(j->folder) + 1; *c; c++) if (*c == '/') { *c = 0; mkdir(dir, 0755); *c = '/'; }
                pl_write_file(dst, data, n);
                free(data);
            }
        }
        q = nl ? nl + 1 : q + strlen(q);
    }
    j->code = 0;
    for (char *q = j->cmds; q && *q; ) {
        char *nl = strchr(q, '\n');
        if (nl) *nl = 0;
        while (*q == ' ') q++;
        if (*q) {
            int code = 0;
            free(j->out);
            j->out = pl_run_shell(q, j->folder, NULL, 1u << 20, 600000, &code);
            if (code != 0) { j->code = code ? code : 1; snprintf(j->failed, sizeof j->failed, "%.290s", q); break; }
        }
        q = nl ? nl + 1 : q + strlen(q);
    }
    if (j->out) {   /* (its last 60 lines) */
        int lines = 0;
        for (char *c = j->out + strlen(j->out); c > j->out; c--) if (c[-1] == '\n' && ++lines > 60) { memmove(j->out, c, strlen(c) + 1); break; }
    }
    j->ms = (long long)pl_now_ms() - t0;
    if (!pl_post_main(scmd_deliver, j)) { free(j->cmds); free(j->copy); free(j->out); free(j); }
}

static void sproj_run(HThread *t, int kind, const char *from)   /* a worktree's setup (0), or the after-turn commands (1), when the project has them */
{
    char key[1100];
    sproj_key(t->folder, t->wt_main, key, sizeof key);
    const char *cmds = sproj_get(key, kind ? "after_turn" : "setup"), *copy = kind ? NULL : sproj_get(key, "copy");
    if (!cmds && !copy) return;
    SCmdJob *j = calloc(1, sizeof *j);
    if (!j) return;
    j->tid = t->id;
    j->kind = kind;
    snprintf(j->folder, sizeof j->folder, "%s", t->folder);
    snprintf(j->from, sizeof j->from, "%s", from ? from : "");
    j->cmds = cmds ? strdup(cmds) : NULL;
    j->copy = copy ? strdup(copy) : NULL;
    if (!kind) { t->setup_running = 1; add_entry(t, "info", "Setting up the new worktree (the project's settings)\xE2\x80\xA6", 1); }
    pl_thread_start(scmd_worker, j);
}

/* ---- background processes (roadmap 139, the desktop's features/processes): a dev server, a watcher or a long build in a
 * thread's folder; its output kept (the last 256 KB); stopped (the whole tree), started again, or its output sent to the agent ---- */

#define MAX_SBP 8
typedef struct { int used, running, n, tid, gen, code, stopping; char cmd[1000], folder[1100]; PlProc *pp; char *buf; size_t len, cap; pthread_mutex_t mu; time_t started, ended; } SBp;
static SBp g_sbp[MAX_SBP];
static int g_sbp_seq;
static void *sbp_ctx(SBp *b) { return (void *)(intptr_t)((((intptr_t)(b - g_sbp)) << 16) | (b->gen & 0xFFFF)); }
static void sbp_on_line(void *ctx, const char *line)   /* a reader thread: kept, the last 256 KB once it passes 512 */
{
    SBp *b = &g_sbp[(intptr_t)ctx >> 16];
    size_t n = strlen(line);
    pthread_mutex_lock(&b->mu);
    if (b->len + n + 1 > (512u << 10)) {
        size_t keep = b->len > (256u << 10) ? (256u << 10) : b->len;
        memmove(b->buf, b->buf + b->len - keep, keep);
        b->len = keep;
    }
    if (b->len + n + 2 > b->cap) { size_t nc = (b->len + n + 2) * 2; char *nb = realloc(b->buf, nc); if (!nb) { pthread_mutex_unlock(&b->mu); return; } b->buf = nb; b->cap = nc; }
    memcpy(b->buf + b->len, line, n);
    b->len += n;
    b->buf[b->len++] = '\n';
    b->buf[b->len] = 0;
    pthread_mutex_unlock(&b->mu);
}
static void sbp_ended(void *ctx)   /* main loop: reaped; said in its thread, as the desktop says it */
{
    intptr_t v = (intptr_t)ctx;
    SBp *b = &g_sbp[v >> 16];
    if (!b->used || (b->gen & 0xFFFF) != (int)(v & 0xFFFF) || !b->pp) return;   /* (an earlier run of this slot) */
    b->code = pl_proc_finish(b->pp, 3000);
    b->pp = NULL;
    b->running = 0;
    b->ended = time(NULL);
    HThread *t = by_id(b->tid);
    if (t) {
        char m[1200];
        if (b->stopping) snprintf(m, sizeof m, "Stopped `%.900s`.", b->cmd);   /* (you stopped it: not an error) */
        else snprintf(m, sizeof m, "`%.900s` exited (code %d).", b->cmd, b->code);
        add_entry(t, b->code && !b->stopping ? "error" : "info", m, 1);
        b->stopping = 0;
        t->ev_known = 0;
    }
}
static void sbp_on_done(void *ctx) { if (!pl_post_main(sbp_ended, ctx)) {} }   /* a reader thread */
static int sbp_launch(SBp *b, char *err, size_t cap)
{
    b->gen++;
    pthread_mutex_lock(&b->mu);
    b->len = 0;
    if (b->buf) b->buf[0] = 0;
    pthread_mutex_unlock(&b->mu);
    b->pp = pl_proc_start(b->cmd, b->folder, NULL, sbp_on_line, sbp_on_done, sbp_ctx(b), err, cap);
    if (!b->pp) return 0;
    pl_proc_close_input(b->pp);   /* (nothing to type into it) */
    b->running = 1;
    b->started = time(NULL);
    b->ended = 0;
    b->code = 0;
    b->stopping = 0;
    return 1;
}
static SBp *sbp_by_n(int n, int tid) { for (int i = 0; i < MAX_SBP; i++) if (g_sbp[i].used && g_sbp[i].n == n && g_sbp[i].tid == tid) return &g_sbp[i]; return NULL; }
static void sbp_halt(SBp *b)   /* stopped, and waited for: its end is said by sbp_ended unless it's restarted */
{
    if (!b->pp) return;
    b->stopping = 1;
    pl_proc_kill(b->pp);
}
static void sbp_stop_all(void) { for (int i = 0; i < MAX_SBP; i++) if (g_sbp[i].pp) { pl_proc_kill(g_sbp[i].pp); pl_proc_finish(g_sbp[i].pp, 2000); g_sbp[i].pp = NULL; } }
static char *sbp_tail(SBp *b, int lines, int *cut)   /* its last lines (a new string) */
{
    pthread_mutex_lock(&b->mu);
    const char *u = b->buf ? b->buf : "";
    size_t L = strlen(u);
    const char *tail = u;
    int k = 0;
    if (cut) *cut = 0;
    for (const char *q = u + L; lines > 0 && q > u; q--) if (q[-1] == '\n' && q != u + L && ++k >= lines) { tail = q; if (cut) *cut = 1; break; }
    char *r = malloc(strlen(tail) + 1);
    if (r) memcpy(r, tail, strlen(tail) + 1);
    pthread_mutex_unlock(&b->mu);
    return r;
}

/* ---- project settings, part 2 (roadmap 136): a webhook told when a turn ends; a daily budget, a heads-up ---- */

typedef struct { char url[1024]; char *body; } SHook;
static void shook_worker(void *arg)   /* a Slack-style {"text": ...}, 20 seconds at most; a failure in the server's log only */
{
    SHook *h = arg;
    int st = 0;
    char err[200] = "";
    char *resp = pl_https_request("POST", h->url, "Content-Type: application/json\r\n", h->body, &st, err, sizeof err);
    if (!resp || st < 200 || st >= 300) fprintf(stderr, "c3code-server: the project's webhook: %s\n", resp ? "it answered with an error" : err[0] ? err : "no answer");
    free(resp);
    free(h->body);
    free(h);
}
static void shook_turn_end(HThread *t, int failed)   /* the desktop's words (work/project_settings' hooks_turn_end) */
{
    char key[1100];
    sproj_key(t->folder, t->wt_main, key, sizeof key);
    const char *hook = sproj_get(key, "webhook");
    if (!hook || strncmp(hook, "http", 4)) return;
    SHook *h = calloc(1, sizeof *h);
    if (!h) return;
    snprintf(h->url, sizeof h->url, "%s", hook);
    char msg[600];
    snprintf(msg, sizeof msg, "c3code: \xE2\x80\x9C%.400s\xE2\x80\x9D (%s) %s.", t->title, agent_name(t), failed ? "stopped with an error" : "finished a turn");
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "text", msg);
    h->body = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (!h->body) { free(h); return; }
    pl_thread_start(shook_worker, h);
}

static cJSON *g_spend_day;   /* {project: {day, usd, warned}}, <data>/spend_day.json */
static void sday_today(char *day, size_t cap) { time_t now = time(NULL); struct tm tm; localtime_r(&now, &tm); strftime(day, cap, "%Y-%m-%d", &tm); }
static cJSON *sday_get(const char *key, int make)   /* the project's spend for today (a new day starts it again) */
{
    if (!g_spend_day) {
        char p[1100];
        snprintf(p, sizeof p, "%s/spend_day.json", g_data);
        char *x = pl_read_file(p, NULL);
        g_spend_day = x ? cJSON_Parse(x) : NULL;
        free(x);
        if (!cJSON_IsObject(g_spend_day)) { cJSON_Delete(g_spend_day); g_spend_day = cJSON_CreateObject(); }
    }
    char day[16];
    sday_today(day, sizeof day);
    cJSON *o = cJSON_GetObjectItemCaseSensitive(g_spend_day, key);
    const char *d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "day"));
    if (o && d && !strcmp(d, day)) return o;
    if (!make) return NULL;
    cJSON_DeleteItemFromObjectCaseSensitive(g_spend_day, key);
    o = cJSON_AddObjectToObject(g_spend_day, key);
    cJSON_AddStringToObject(o, "day", day);
    cJSON_AddNumberToObject(o, "usd", 0);
    return o;
}
static double sday_spent(const char *key) { cJSON *o = sday_get(key, 0); return o ? cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "usd")) : 0; }
static void snotify_send(const char *title, const char *msg, const char *tags, int test);
static void sbudget_add(HThread *t, double spent)   /* a turn's cost: the project's day; past its budget, once a day, the desktop's heads-up */
{
    if (!(spent > 0)) return;
    char key[1100];
    sproj_key(t->folder, t->wt_main, key, sizeof key);
    cJSON *o = sday_get(key, 1);
    cJSON *usd = cJSON_GetObjectItemCaseSensitive(o, "usd");
    double total = cJSON_GetNumberValue(usd) + spent;
    cJSON_SetNumberValue(usd, total);
    const char *b = sproj_get(key, "budget");
    double budget = b ? atof(b) : 0;
    if (budget > 0 && total >= budget && !cJSON_GetObjectItemCaseSensitive(o, "warned")) {
        cJSON_AddNumberToObject(o, "warned", 1);
        char line[300];
        snprintf(line, sizeof line, "This project has spent $%.2f today, over its daily budget of $%.2f (Project settings). Nothing is stopped: this is a heads-up.", total, budget);
        add_entry(t, "error", line, 1);
        char ti[300];
        snprintf(ti, sizeof ti, "%.200s is over the project's daily budget", t->title);
        snotify_send(ti, line, PUSH_TAG_FAILED, 0);
    }
    char p[1100], *js = cJSON_Print(g_spend_day);
    snprintf(p, sizeof p, "%s/spend_day.json", g_data);
    if (js) pl_write_file(p, js, strlen(js));
    free(js);
}

/* a thread in a new worktree of the repository at folder (its main working copy): as /api/new's "worktree" makes it */
static HThread *worktree_thread_new(const char *folder, const char *name, const char *agent, const char *mode, char *err, size_t cap)
{
    char wpath[1100] = "", wbr[96] = "", wbase[96] = "", wmain[1024] = "";
    err[0] = 0;
    if (!git_toplevel(folder, wmain, sizeof wmain) || !git_worktree_add(folder, name, '/', (unsigned long)(pl_now_ms() % 100000), wpath, sizeof wpath, wbr, sizeof wbr, wbase, sizeof wbase, err, cap)) {
        if (!err[0]) snprintf(err, cap, "this folder isn't in a git repository");
        return NULL;
    }
    HThread *n = thread_new(wpath, mode, agent);
    if (!n) { git_worktree_remove(wmain, wpath, wbr, 1); snprintf(err, cap, "unknown agent: claude, codex, grok, opencode, cursor, gemini, qwen, goose or copilot"); return NULL; }
    snprintf(n->wt_main, sizeof n->wt_main, "%s", wmain);
    snprintf(n->wt_branch, sizeof n->wt_branch, "%s", wbr);
    snprintf(n->wt_base, sizeof n->wt_base, "%s", wbase);
    save_index();
    sproj_run(n, 0, wmain);   /* the project's setup, before the agent's first message (roadmap 135) */
    return n;
}

static void srace_stats(const HThread *t, int *files, int *add, int *del)   /* against the branch it started from (work/race_core) */
{
    int code;
    char *o = git_run(t->folder, NULL, &code, "diff --shortstat %s", t->wt_base[0] ? t->wt_base : "HEAD");
    char *u = git_run(t->folder, NULL, &code, "ls-files --others --exclude-standard");
    race_stats_parse(o, u, files, add, del);
    free(o);
    free(u);
}

static int srace_failed(const HThread *t)   /* its last turn ended badly */
{
    for (int i = t->ne - 1; i >= 0; i--) {
        if (!strcmp(t->e[i].role, "user")) return 0;
        if (!strcmp(t->e[i].role, "result")) return strncmp(t->e[i].text, "Done", 4) != 0;
    }
    return 0;
}

static cJSON *srace_json(SRace *R)
{
    cJSON *o = cJSON_CreateObject(), *a;
    cJSON_AddNumberToObject(o, "id", R->id);
    cJSON_AddStringToObject(o, "task", R->task ? R->task : "");
    cJSON_AddNumberToObject(o, "winner", R->winner);   /* the judge's pick, from 0 (-1: none yet) */
    cJSON_AddBoolToObject(o, "judging", R->judge_tid != 0);
    cJSON_AddNumberToObject(o, "picked", R->picked);   /* the one you kept, from 0 (-1: not yet) */
    cJSON_AddStringToObject(o, "why", R->why);
    a = cJSON_AddArrayToObject(o, "attempts");
    long long now = pl_now_ms();
    for (int i = 0; i < R->n; i++) {
        SRacer *e = &R->e[i];
        HThread *t = e->gone ? NULL : by_id(e->tid);
        cJSON *x = cJSON_CreateObject();
        cJSON_AddNumberToObject(x, "thread", e->tid);
        cJSON_AddStringToObject(x, "agent", e->name);
        const char *st = !t ? (R->picked == i ? "merged" : "discarded") : t->tn.appr.id ? "needs you" : t->tn.busy ? "working" : e->interrupted ? "interrupted" : srace_failed(t) ? "failed" : "done";
        cJSON_AddStringToObject(x, "state", st);
        if (t && !t->tn.busy) {
            int f, ad, de;
            srace_stats(t, &f, &ad, &de);
            cJSON_AddNumberToObject(x, "files", f);
            cJSON_AddNumberToObject(x, "added", ad);
            cJSON_AddNumberToObject(x, "removed", de);
        }
        cJSON_AddNumberToObject(x, "seconds", (double)(((e->end_ms ? e->end_ms : now) - e->start_ms) / 1000));
        const HThread *ct = by_id(e->tid);   /* its cost stays when its worktree's gone */
        cJSON_AddNumberToObject(x, "cost", ct ? ct->cost : 0);
        cJSON_AddItemToArray(a, x);
    }
    return o;
}

static int srace_start(HThread *base, const char *task, const cJSON *agents, char *err, size_t cap)   /* the race's id, or 0 */
{
    int n = 0;
    const cJSON *a;
    cJSON_ArrayForEach(a, agents) if (cJSON_IsString(a)) n++;
    if (n < 2) { snprintf(err, cap, "a race needs two agents or more"); return 0; }
    if (n > MAX_RACERS) { snprintf(err, cap, "at most %d agents in a race", MAX_RACERS); return 0; }
    char top[1024];
    if (!git_toplevel(base->wt_main[0] ? base->wt_main : base->folder, top, sizeof top)) { snprintf(err, cap, "this folder isn't in a git repository"); return 0; }
    SRace *R = NULL;
    for (int i = 0; i < MAX_SRACES && !R; i++) if (!g_races[i].used) R = &g_races[i];
    if (!R) {   /* the oldest goes (as the desktop's) */
        int old = 0;
        for (int i = 1; i < MAX_SRACES; i++) if (g_races[i].id < g_races[old].id) old = i;
        R = &g_races[old];
        free(R->task);
    }
    memset(R, 0, sizeof *R);
    R->used = 1; R->id = ++g_race_seq; R->winner = -1; R->picked = -1;
    R->task = strdup(task);
    snprintf(R->main, sizeof R->main, "%s", top);
    cJSON_ArrayForEach(a, agents) {
        if (!cJSON_IsString(a)) continue;
        char name[80], e2[320];
        HThread probe = { 0 };
        snprintf(probe.agent, sizeof probe.agent, "%s", a->valuestring);
        snprintf(name, sizeof name, "race %d %s", R->id, agent_name(&probe));
        HThread *t = worktree_thread_new(top, name, a->valuestring, NULL, e2, sizeof e2);
        if (!t) { snprintf(err, cap, "%s", e2); continue; }
        t->race_id = R->id;
        SRacer *e = &R->e[R->n++];
        e->tid = t->id;
        snprintf(e->agent, sizeof e->agent, "%s", t->agent);
        snprintf(e->name, sizeof e->name, "%s", agent_name(t));
        e->start_ms = pl_now_ms();
        thread_send(t, task);
        snprintf(t->title, sizeof t->title, "Race %d (%s): %.120s", R->id, e->name, task);   /* after: sending names the thread */
        save_index();
    }
    if (!R->n) { free(R->task); R->used = 0; return 0; }
    return R->id;
}

static void srace_turn_done(HThread *t)   /* an attempt's turn ended: its time stops */
{
    SRace *R = t->race_id ? srace_by_id(t->race_id) : NULL;
    for (int i = 0; R && i < R->n; i++) if (R->e[i].tid == t->id) R->e[i].end_ms = pl_now_ms();
}

static const char k_go_on[] = "The server restarted while you were working, and your last turn was cut off. Go on with the task where you left off; if it's done, say so.";

static int srace_resume(SRace *R, char *err, size_t cap)   /* after a restart: the interrupted attempts, told to go on */
{
    int n = 0;
    for (int i = 0; i < R->n; i++) {
        SRacer *e = &R->e[i];
        HThread *t = e->gone || !e->interrupted ? NULL : by_id(e->tid);
        if (!t || t->tn.busy) continue;
        long long ran = e->end_ms - e->start_ms;
        e->interrupted = 0;
        e->start_ms = pl_now_ms() - ran;   /* (its time goes on from where it stopped) */
        e->end_ms = 0;
        if (thread_send(t, k_go_on)) n++;
    }
    if (!n) { snprintf(err, cap, "Nothing in this race was interrupted."); return 0; }
    save_index();
    return n;
}

static cJSON *sraces_save(void)
{
    cJSON *a = cJSON_CreateArray();
    long long now = pl_now_ms();
    for (int k = 0; k < MAX_SRACES; k++) {
        const SRace *R = &g_races[k];
        if (!R->used) continue;
        cJSON *o = cJSON_CreateObject(), *at;
        cJSON_AddNumberToObject(o, "id", R->id);
        cJSON_AddStringToObject(o, "task", R->task ? R->task : "");
        cJSON_AddStringToObject(o, "main", R->main);
        cJSON_AddNumberToObject(o, "winner", R->winner);
        cJSON_AddNumberToObject(o, "picked", R->picked);
        cJSON_AddStringToObject(o, "why", R->why);
        if (R->judge_tid) cJSON_AddBoolToObject(o, "judging", 1);
        at = cJSON_AddArrayToObject(o, "attempts");
        for (int i = 0; i < R->n; i++) {
            const SRacer *e = &R->e[i];
            const HThread *t = by_id(e->tid);
            cJSON *x = cJSON_CreateObject();
            cJSON_AddStringToObject(x, "thread", t ? t->uid : "");
            cJSON_AddStringToObject(x, "agent", e->agent);
            cJSON_AddStringToObject(x, "name", e->name);
            cJSON_AddNumberToObject(x, "ran_ms", (double)((e->end_ms ? e->end_ms : now) - e->start_ms));
            if (!e->gone && (!e->end_ms || e->interrupted || (t && t->tn.busy))) cJSON_AddBoolToObject(x, "unfinished", 1);   /* mid-turn (or cut off before) */
            if (e->gone) cJSON_AddBoolToObject(x, "gone", 1);
            cJSON_AddItemToArray(at, x);
        }
        cJSON_AddItemToArray(a, o);
    }
    return a;
}

static void sraces_load(const cJSON *a)   /* back: the attempts' threads and worktrees as they are; what was cut off, said */
{
    const cJSON *o;
    long long now = pl_now_ms();
    cJSON_ArrayForEach(o, a) {
        SRace *R = NULL;
        for (int i = 0; i < MAX_SRACES && !R; i++) if (!g_races[i].used) R = &g_races[i];
        int id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "id"));
        if (!R || id <= 0 || srace_by_id(id)) continue;
        memset(R, 0, sizeof *R);
        R->used = 1; R->id = id;
        if (id > g_race_seq) g_race_seq = id;
        const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "task"));
        R->task = strdup(v ? v : "");
        v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "main"));
        snprintf(R->main, sizeof R->main, "%s", v ? v : "");
        R->winner = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "winner"));
        R->picked = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "picked"));
        v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "why"));
        snprintf(R->why, sizeof R->why, "%s", v ? v : "");
        int cut = 0, judging = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "judging"));
        HThread *first = NULL;
        const cJSON *x;
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "attempts")) {
            if (R->n == MAX_RACERS) break;
            SRacer *e = &R->e[R->n++];
            HThread *t = by_uid(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "thread")));
            e->tid = t ? t->id : 0;
            e->gone = !t || cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "gone"));
            #define XS(k, dst) { const char *v_ = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, k)); snprintf(dst, sizeof dst, "%s", v_ ? v_ : ""); }
            XS("agent", e->agent); XS("name", e->name);
            #undef XS
            e->end_ms = now;
            e->start_ms = now - (long long)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(x, "ran_ms"));
            if (!e->gone && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "unfinished"))) { e->interrupted = 1; cut++; }
            if (t && !e->gone) { t->race_id = id; if (!first) first = t; }
        }
        if (judging) { R->winner = -1; snprintf(R->why, sizeof R->why, "The judge was reading the attempts when the server stopped: ask it again."); }
        if (first && (cut || judging)) {
            char m[400];
            if (cut) snprintf(m, sizeof m, "Race %d was under way when the server stopped: %d attempt%s cut off%s. Go on (the Races view's g), or judge them as they stand.",
                              id, cut, cut == 1 ? " was" : "s were", judging ? ", and the judge's reading with them" : "");
            else snprintf(m, sizeof m, "Race %d: the judge was reading the attempts when the server stopped. Ask it again.", id);
            add_entry(first, "info", m, 1);
        }
    }
}


static void srace_judge_done(HThread *sc)   /* the judge answered: the first "WINNER: n" line (work/race_core) */
{
    SRace *R = srace_by_id(sc->judge_of);
    sc->judge_of = -1;   /* done: it stays hidden, and isn't asked again */
    if (!R || R->judge_tid != sc->id) return;
    R->judge_tid = 0;
    size_t cap = 1, len = 0;
    int from = 0;
    for (int i = sc->ne - 1; i >= 0; i--) if (!strcmp(sc->e[i].role, "user")) { from = i; break; }
    for (int i = from; i < sc->ne; i++) if (!strcmp(sc->e[i].role, "assistant")) cap += strlen(sc->e[i].text) + 1;
    char *reply = malloc(cap);
    reply[0] = 0;
    for (int i = from; i < sc->ne; i++) if (!strcmp(sc->e[i].role, "assistant")) len += (size_t)snprintf(reply + len, cap - len, "%s\n", sc->e[i].text);
    const char *why = "";
    int pick = race_parse_winner(reply, R->n, &why);
    HThread *first = NULL;
    for (int i = 0; i < R->n && !first; i++) if (!R->e[i].gone) first = by_id(R->e[i].tid);
    if (pick < 0) {
        snprintf(R->why, sizeof R->why, "no clear pick");
        if (first) add_entry(first, "info", "Race judge: no clear pick (its reply didn't name a winner). Compare them yourself in the Races view.", 1);
    } else {
        R->winner = pick;
        snprintf(R->why, sizeof R->why, "%.2000s", why);
        char m[2400];
        snprintf(m, sizeof m, "Race judge picks #%d (%s). %.2000s\nThe pick is yours: Races view > Pick winner.", pick + 1, R->e[pick].name, why);
        for (int i = 0; i < R->n; i++) { HThread *t = R->e[i].gone ? NULL : by_id(R->e[i].tid); if (t) { add_entry(t, "info", m, 1); t->ev_known = 0; } }
    }
    free(reply);
}

static int srace_judge(SRace *R, char *err, size_t cap)
{
    if (R->judge_tid) { snprintf(err, cap, "The judge is still reading the attempts"); return 0; }
    RaceAttempt at[MAX_RACERS] = { { 0 } };   /* each attempt's diff and new files (work/race_core's prompt) */
    char *keep[2 * MAX_RACERS] = { 0 };
    HThread *base = NULL;
    int code, live = 0;
    const char *agent = NULL;
    for (int i = 0; i < R->n; i++) {
        HThread *t = R->e[i].gone ? NULL : by_id(R->e[i].tid);
        at[i] = (RaceAttempt){ R->e[i].name, NULL, NULL, !t };
        if (!t) continue;
        if (t->tn.busy) { snprintf(err, cap, "%s is still working. Ask the judge when they're all done.", R->e[i].name); for (int k = 0; k < 2 * MAX_RACERS; k++) free(keep[k]); return 0; }
        live++;
        if (!base) base = t;
        if (!agent || !strcmp(t->agent, "claude")) agent = t->agent;   /* Claude reads it, if it raced */
        const char *b = t->wt_base[0] ? t->wt_base : "HEAD";
        at[i].diff = keep[2 * i] = git_run(t->folder, NULL, &code, "diff %s --no-color", b);
        at[i].untracked = keep[2 * i + 1] = git_run(t->folder, NULL, &code, "ls-files --others --exclude-standard");
    }
    if (live < 2) { for (int k = 0; k < 2 * MAX_RACERS; k++) free(keep[k]); snprintf(err, cap, "Nothing to compare: fewer than two attempts are left"); return 0; }
    char *pr = race_judge_prompt(R->task, at, R->n);
    for (int k = 0; k < 2 * MAX_RACERS; k++) free(keep[k]);
    HThread *sc = thread_new(base->folder, !strcmp(agent, "claude") ? "plan" : NULL, agent);   /* read-only, where the agent has it */
    if (!sc) { free(pr); snprintf(err, cap, "couldn't start the judge"); return 0; }
    sc->judge_of = R->id;
    snprintf(sc->title, sizeof sc->title, "Race %d judge", R->id);
    save_index();   /* (it isn't saved: the index drops it again) */
    R->judge_tid = sc->id;
    R->winner = -1;
    R->why[0] = 0;
    int ok = thread_send(sc, pr);
    free(pr);
    if (!ok) { R->judge_tid = 0; sc->judge_of = -1; snprintf(err, cap, "couldn't reach the judge's agent"); return 0; }
    return 1;
}

static int srace_pick(SRace *R, int i, int discard_others, char *msg, size_t cap)   /* the winner: commit, merge; the others can go */
{
    HThread *w = i >= 0 && i < R->n && !R->e[i].gone ? by_id(R->e[i].tid) : NULL;
    if (!w) { snprintf(msg, cap, "no such attempt"); return 0; }
    if (w->tn.busy) { snprintf(msg, cap, "That agent is still working. Pick when it's done."); return 0; }
    int code, conflict = 0;
    if (git_is_dirty(w->folder)) {
        char m8[300];
        race_commit_message(R->e[i].name, R->task, m8, sizeof m8);   /* work/race_core */
        free(git_run(w->folder, NULL, &code, "add -A"));
        free(git_run(w->folder, NULL, &code, "-c user.name=c3code -c user.email=c3code@localhost commit -q -m \"%s\"", m8));
    }
    if (!git_worktree_merge(w->wt_main, w->wt_branch, msg, cap, &conflict)) {   /* the git core's, its words */
        add_entry(w, "error", msg, 1);
        if (conflict) add_entry(w, "info", "Resolve the conflicts in your main working copy, commit, then remove this worktree.", 1);
        return 0;
    }
    add_entry(w, "info", msg, 1);
    if (w->proc) { pl_proc_kill(w->proc); pl_proc_finish(w->proc, 2000); w->proc = NULL; turn_closed(&w->tn); }
    git_worktree_remove(w->wt_main, w->folder, w->wt_branch, 1);
    add_entry(w, "info", "The worktree and its branch are removed; this thread's history stays.", 1);
    w->wt_branch[0] = 0;
    R->e[i].gone = 1;
    R->picked = i;
    int dropped = 0;
    for (int k = 0; discard_others && k < R->n; k++) {
        HThread *o = k != i && !R->e[k].gone ? by_id(R->e[k].tid) : NULL;
        if (!o || o->tn.busy || !o->wt_branch[0]) continue;
        if (o->proc) { pl_proc_kill(o->proc); pl_proc_finish(o->proc, 2000); o->proc = NULL; turn_closed(&o->tn); }
        git_worktree_remove(o->wt_main, o->folder, o->wt_branch, 1);
        add_entry(o, "info", "Discarded: the worktree and its branch are deleted.", 1);
        o->wt_branch[0] = 0;
        R->e[k].gone = 1;
        dropped++;
    }
    save_index();
    size_t L = strlen(msg);
    if (dropped) snprintf(msg + L, cap - L, " Discarded the other %d worktree%s.", dropped, dropped == 1 ? "" : "s");
    return 1;
}

static void smem_first_turn(HThread *t)   /* its first turn ended: anything related from before? (as the desktop offers it) */
{
    int users = 0, first = -1;
    for (int i = 0; i < t->ne; i++) if (!strcmp(t->e[i].role, "user")) { if (first < 0) first = i; users++; }
    if (users != 1 || t->related || t->race_id || t->judge_of || t->plain_trial) return;
    for (int i = 0; i < 16; i++) if (g_loops[i].used && g_loops[i].tid == t->id) return;   /* a loop's: not a question */
    int best = 0;
    if (smem_best_score(t, t->e[first].text, &best) < MEM_SUGGEST_MIN) return;
    HThread *o = by_id(best);
    t->related = best;
    char m[400];
    snprintf(m, sizeof m, "Related earlier thread: \u201C%.120s\u201D. To give the agent what it found: Ctrl+K > Give the agent what the related thread found.", o ? o->title : "");
    add_entry(t, "info", m, 1);
}

/* ---- committing, pushing, a pull request (git/git_core's flow, roadmap 3i): in the background; what happened goes into
 * the thread, as the desktop says it ---- */

typedef struct { int tid; char folder[1024]; char *msg, *before; GitFlowReq rq; GitFlowRes res; char gh[1024]; } SFlow;

static void slin_pr(HThread *t, const char *url);   /* (below: Linear, roadmap 116) */
static void slin_card_started(HThread *t, const char *ident);   /* (roadmap 119: a board card from a Linear issue, started; its thread done) */
static void slin_card_done(HThread *t);

static void sflow_deliver(void *arg)
{
    SFlow *f = arg;
    HThread *t = by_id(f->tid);
    if (t) {
        t->committing = 0;
        add_entry(t, f->res.ok ? "info" : "error", f->res.out, 1);
        if (f->res.pr_url[0]) {
            char m[400];
            snprintf(m, sizeof m, "%s: %s", strstr(f->res.pr_url, "/compare/") ? "Create the pull request on GitHub" : "The pull request", f->res.pr_url);
            add_entry(t, "info", m, 1);
            if (t->linear_id[0] && !strstr(f->res.pr_url, "/compare/")) slin_pr(t, f->res.pr_url);   /* onto its Linear issue, In Review (roadmap 116) */
        }
        t->ev_known = 0;
    }
    free(f->msg);
    free(f->before);
    free(f);
}

static void sflow_worker(void *arg)
{
    SFlow *f = arg;
    git_flow_run(f->folder, &f->rq, &f->res);
    if (!pl_post_main(sflow_deliver, f)) { free(f->msg); free(f->before); free(f); }
}

static void sflow_go(HThread *t, SFlow *f)   /* the flow starts, in the background */
{
    t->committing = 1;
    pl_thread_start(sflow_worker, f);
    add_entry(t, "info", f->rq.action == GF_COMMIT ? "Committing…" : f->rq.action == GF_PUSH ? "Committing and pushing…" : "Committing, pushing and opening a pull request…", 1);
}
static void sflow_free(SFlow *f) { if (f) { free(f->msg); free(f->before); free(f); } }

/* ---- the review gate (work/review_gate, roadmap 28b): a project's switch, the owner's (<data>/review_gate.json: the
 * projects, by their main working copy). With it on, a commit waits while another agent reviews the diff, read-only;
 * approved, it goes on; changes asked for, or no verdict, it waits for you (listed as needing you): commit anyway, send
 * the findings to the agent, or neither (POST /api/review_gate/answer) ---- */
static cJSON *g_gate_projects;

static void sgate_root(const HThread *t, char *out, size_t cap)
{
    if (t->wt_main[0]) snprintf(out, cap, "%s", t->wt_main);
    else if (!git_toplevel(t->folder, out, cap)) snprintf(out, cap, "%s", t->folder);
}

static int sgate_on(const HThread *t)
{
    char r[1024];
    sgate_root(t, r, sizeof r);
    const cJSON *p;
    cJSON_ArrayForEach(p, g_gate_projects) if (cJSON_IsString(p) && !strcmp(p->valuestring, r)) return 1;
    return 0;
}

static void sgate_save(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/review_gate.json", g_data);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddItemToObject(o, "projects", cJSON_Duplicate(g_gate_projects ? g_gate_projects : cJSON_CreateArray(), 1));
    char *s = cJSON_Print(o);
    if (s) pl_write_file(p, s, strlen(s));
    free(s);
    cJSON_Delete(o);
}

static void sgate_load(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/review_gate.json", g_data);
    char *s = pl_read_file(p, NULL);
    cJSON *o = s ? cJSON_Parse(s) : NULL;
    free(s);
    cJSON_Delete(g_gate_projects);
    g_gate_projects = cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(o, "projects")) ? cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(o, "projects"), 1) : cJSON_CreateArray();
    cJSON_Delete(o);
}

static void sgate_set(const HThread *t, int on)
{
    char r[1024];
    sgate_root(t, r, sizeof r);
    if (!g_gate_projects) g_gate_projects = cJSON_CreateArray();
    for (int i = cJSON_GetArraySize(g_gate_projects) - 1; i >= 0; i--) { const cJSON *p = cJSON_GetArrayItem(g_gate_projects, i); if (cJSON_IsString(p) && !strcmp(p->valuestring, r)) cJSON_DeleteItemFromArray(g_gate_projects, i); }
    if (on) cJSON_AddItemToArray(g_gate_projects, cJSON_CreateString(r));
    sgate_save();
}

/* a review's findings (roadmap 166): a new review's replace the thread's; the thread says how many */
static void sfindings_set(HThread *t, RfReview *r)
{
    rf_sort(r);
    cJSON_Delete(t->findings);
    t->findings = rf_to_json(r);
    char counts[120], m[240];
    rf_counts(r, counts, sizeof counts);
    snprintf(m, sizeof m, "Review: %s%s", counts, r->n ? ". Review changes lists them." : "");
    add_entry(t, "info", m, 1);
    t->ev_known = 0;
    save_index();
}

static void sfindings_reviewed(HThread *rv)   /* a cross-agent review's turn is over: what it found goes to the thread it reviewed */
{
    HThread *orig = NULL;
    for (int k = 0; k < g_nt; k++) if (!strcmp(g_t[k]->uid, rv->review_of)) orig = g_t[k];
    char *rep = orig ? last_reply(rv) : NULL;
    if (rep && *rep) {
        RfReview r;
        rf_parse(rep, &r);
        if (r.n || !r.text) sfindings_set(orig, &r);   /* (prose alone leaves the earlier ones) */
        rf_free(&r);
    }
    free(rep);
}

static int sgate_start(HThread *t, SFlow *f)   /* 1: the commit waits for the review; 0: nothing to review, or no reviewer (it goes on) */
{
    int code;
    char *diff = git_run(t->folder, NULL, &code, "diff HEAD --no-color");
    char *untracked = git_run(t->folder, NULL, &code, "ls-files --others --exclude-standard");
    if (!review_gate_needed(diff, untracked)) { free(diff); free(untracked); return 0; }   /* a ready branch: nothing new to review */
    char root[1024], ap[1100];
    sgate_root(t, root, sizeof root);
    snprintf(ap, sizeof ap, "%s/AGENTS.md", root);
    char *agents = pl_read_file(ap, NULL);
    PrivacyPolicy pp;
    int local_only = privacy_load(t->folder, &pp) == 1 && pp.local_only;
    const char *ag = sexe_found(g_claude) && !t->local_ep[0] && !local_only ? "claude" : t->agent;   /* Claude reviews, read-only, when it's here; else the thread's agent, on its model */
    HThread *sc = thread_new(t->folder, !strcmp(ag, "claude") ? "plan" : NULL, ag);
    char *bare = sc ? review_gate_prompt(agents, untracked, diff) : NULL, *pr = bare ? rf_prompt_also(bare, 1) : NULL;   /* (and as findings) */
    free(bare);
    free(diff); free(untracked); free(agents);
    if (sc) {
        sc->judge_of = -1;   /* a helper: not listed, not saved */
        sc->gate_of = t->id;
        if (!strcmp(ag, t->agent)) { snprintf(sc->model, sizeof sc->model, "%s", t->model); snprintf(sc->local_ep, sizeof sc->local_ep, "%s", t->local_ep); }
        snprintf(sc->title, sizeof sc->title, "Reviewing thread %d's commit", t->id);
    }
    if (!sc || !pr || !thread_send(sc, pr)) {
        free(pr);
        if (sc) sc->gate_of = 0;
        add_entry(t, "error", "Review gate: the reviewer couldn't start, so the commit goes on without a review.", 1);
        return 0;
    }
    free(pr);
    t->gate_flow = f;
    t->gate_state = 1;
    t->committing = 1;
    free(t->gate_findings);
    t->gate_findings = NULL;
    add_entry(t, "info", "Review gate: another agent is reviewing the changes before they're committed…", 1);
    t->ev_known = 0;
    save_index();
    return 1;
}

static void sgate_done(HThread *sc)   /* the reviewer answered */
{
    HThread *t = by_id(sc->gate_of);
    sc->gate_of = -1;
    if (!t || t->gate_state != 1 || !t->gate_flow) return;
    char *rep = last_reply(sc);
    RgVerdict v;
    review_gate_parse(rep, &v);
    {   /* findings, kept with the thread and said as a list (roadmap 166) */
        RfReview r;
        rf_parse(rep, &r);
        if (r.n && v.verdict == RG_CHANGES) {
            free(v.findings);
            v.findings = rf_markdown(&r);
            v.nfindings = r.n;
        }
        if (r.n || v.verdict == RG_APPROVE) sfindings_set(t, &r);
        rf_free(&r);
    }
    free(rep);
    char *said = review_gate_summary(&v);
    add_entry(t, "info", said, 1);
    free(said);
    if (v.verdict == RG_APPROVE) {
        SFlow *f = t->gate_flow;
        t->gate_flow = NULL;
        t->gate_state = 0;
        sflow_go(t, f);
    } else {
        t->gate_state = 2;
        t->gate_verdict = v.verdict;
        t->gate_findings = v.findings;
        v.findings = NULL;
        add_entry(t, "info", review_gate_choice_said(RG_ASK), 1);
    }
    review_gate_free(&v);
    t->ev_known = 0;
    save_index();
}

static int sgate_answer(HThread *t, int choice, char *err, size_t cap)
{
    if (t->gate_state != 2 || !t->gate_flow) { snprintf(err, cap, "Nothing here waits for the review gate."); return 0; }
    if (choice == RG_ASK) { snprintf(err, cap, "choice: commit, send or neither"); return 0; }
    if (choice == RG_SEND && t->tn.busy) { snprintf(err, cap, "The agent is working: answer when it's done."); return 0; }
    SFlow *f = t->gate_flow;
    RgVerdict v = { t->gate_verdict, t->gate_findings, 0 };
    t->gate_flow = NULL;
    t->gate_state = 0;
    add_entry(t, "info", review_gate_choice_said(choice), 1);
    if (choice == RG_COMMIT) sflow_go(t, f);
    else {
        sflow_free(f);
        t->committing = 0;
        if (choice == RG_SEND) { char *fix = review_gate_fix_message(&v); if (thread_send(t, fix)) rf_json_sent(t->findings); free(fix); }
    }
    free(t->gate_findings);
    t->gate_findings = NULL;
    t->ev_known = 0;
    save_index();
    return 1;
}

static cJSON *sgate_save_thread(const HThread *t)   /* the question that waits for you, and the commit it holds (roadmap 29) */
{
    cJSON *o = cJSON_CreateObject();
    const SFlow *f = t->gate_flow;
    cJSON_AddStringToObject(o, "state", t->gate_state == 2 ? "waiting" : "reviewing");
    if (t->gate_state == 2 && f) {
        cJSON_AddStringToObject(o, "verdict", t->gate_verdict == RG_CHANGES ? "changes" : "none");
        cJSON_AddStringToObject(o, "findings", t->gate_findings ? t->gate_findings : "");
        cJSON_AddNumberToObject(o, "action", f->rq.action);
        cJSON_AddStringToObject(o, "message", f->msg ? f->msg : "");
        if (f->before) cJSON_AddStringToObject(o, "before_commit", f->before);
        cJSON_AddBoolToObject(o, "stage_all", f->rq.stage_all);
        cJSON_AddBoolToObject(o, "skip_commit", f->rq.skip_commit);
    }
    return o;
}

static void sgate_load_thread(HThread *t, const cJSON *g)
{
    const char *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(g, "state"));
    int a = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(g, "action"));
    if (st && !strcmp(st, "waiting") && a >= GF_COMMIT && a <= GF_PR) {   /* still waiting for you */
        SFlow *f = calloc(1, sizeof *f);
        const char *msg = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(g, "message")), *before = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(g, "before_commit"));
        f->tid = t->id;
        snprintf(f->folder, sizeof f->folder, "%s", t->folder);
        f->msg = strdup(msg ? msg : "");
        f->before = before ? strdup(before) : NULL;
        int have_gh = a == GF_PR && pl_find_program("gh", f->gh, sizeof f->gh);
        f->rq = (GitFlowReq){ f->msg, f->before, have_gh ? f->gh : NULL, a, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(g, "stage_all")), cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(g, "skip_commit")) };
        const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(g, "verdict")), *fi = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(g, "findings"));
        t->gate_flow = f;
        t->gate_state = 2;
        t->gate_verdict = v && !strcmp(v, "changes") ? RG_CHANGES : RG_NONE;
        t->gate_findings = strdup(fi ? fi : "");
        t->committing = 1;
        add_entry(t, "info", "Review gate: still waiting for you after the restart: commit anyway, send the findings to the agent, or neither.", 1);
    } else add_entry(t, "info", "Review gate: the review was under way when the server stopped, so the commit didn't happen. Commit again to have it reviewed.", 1);
}

static cJSON *sgate_json(const HThread *t)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "on", sgate_on(t));
    cJSON_AddStringToObject(o, "state", t->gate_state == 1 ? "reviewing" : t->gate_state == 2 ? "waiting" : "none");
    if (t->gate_state == 2) {
        cJSON_AddStringToObject(o, "verdict", t->gate_verdict == RG_CHANGES ? "changes" : "none");
        cJSON_AddStringToObject(o, "findings", t->gate_findings ? t->gate_findings : "");
        cJSON *c = cJSON_AddArrayToObject(o, "choices");
        cJSON_AddItemToArray(c, cJSON_CreateString("commit"));
        cJSON_AddItemToArray(c, cJSON_CreateString("send"));
        cJSON_AddItemToArray(c, cJSON_CreateString("neither"));
    }
    return o;
}

/* ---- plugins (work/plugins_core, roadmap 3j): <data>/plugins, a folder each with a plugin.json; a command runs in the
 * background, in its folder, with the thread's details; trust is asked once per manifest; the output goes into the
 * thread (or to the agent), as the desktop says it ---- */

static PluginInfo *g_plugins;
static int g_nplugins;

static void splugins_load(void)
{
    char dir[1100];
    snprintf(dir, sizeof dir, "%s/plugins", g_data);
    free(g_plugins);
    g_nplugins = plugins_scan(dir, &g_plugins);
    const cJSON *p;
    cJSON_ArrayForEach(p, g_spacks) {   /* the team packs' plugins, from their own folders */
        char pd[1200];
        snprintf(pd, sizeof pd, "%s/plugins", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "dir")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "dir")) : "");
        if (!pl_exists(pd)) continue;
        PluginInfo *more;
        int m = plugins_scan(pd, &more);
        if (m > 0) { g_plugins = realloc(g_plugins, (size_t)(g_nplugins + m) * sizeof *g_plugins); memcpy(g_plugins + g_nplugins, more, (size_t)m * sizeof *more); g_nplugins += m; }
        free(more);
    }
}

typedef struct { int tid, output; char title[120], *out; int code, ran, k; PluginInfo info; PluginCtx c; char *ctxs[5]; } SPlug;

static void splug_deliver(void *arg)
{
    SPlug *j = arg;
    HThread *t = j->tid ? by_id(j->tid) : NULL;
    char *m, line[420];
    int where = plugin_result(j->title, j->output, j->ran, j->code, j->out, t != NULL, &m);
    if (!t) fprintf(stderr, "c3code-server: plugin: %s\n", m);
    else if (where == PR_ERROR) add_entry(t, "error", m, 1);
    else if (where == PR_SEND && !t->tn.busy) thread_send(t, m);
    else if (where == PR_SEND || where == PR_COMPOSER) {   /* no message box here: what it wrote, to send yourself */
        size_t n = strlen(m) + 200;
        char *x = malloc(n);
        snprintf(x, n, "The plugin command \"%s\" wrote this for your message:\n%s", j->title, m);
        add_entry(t, "info", x, 1);
        free(x);
    } else if (where == PR_NOTIFY) { snprintf(line, sizeof line, "%.120s: %.250s", j->title, m); add_entry(t, "info", line, 1); }
    else add_entry(t, "info", m, 1);
    if (t) t->ev_known = 0;
    free(m);
    free(j->out);
    for (int i = 0; i < 5; i++) free(j->ctxs[i]);
    free(j);
}

static void splug_worker(void *arg)
{
    SPlug *j = arg;
    j->out = plugin_run(&j->info, j->k, &j->c, &j->code, &j->ran);
    if (!pl_post_main(splug_deliver, j)) { free(j->out); for (int i = 0; i < 5; i++) free(j->ctxs[i]); free(j); }
}

static cJSON *splugins_json(void)
{
    cJSON *o = cJSON_CreateObject(), *a;
    char dir[1100];
    snprintf(dir, sizeof dir, "%s/plugins", g_data);
    cJSON_AddStringToObject(o, "folder", dir);
    a = cJSON_AddArrayToObject(o, "plugins");
    for (int i = 0; i < g_nplugins; i++) {
        const PluginInfo *p = &g_plugins[i];
        cJSON *x = cJSON_CreateObject(), *cs;
        cJSON_AddStringToObject(x, "name", p->def.name);
        cJSON_AddStringToObject(x, "version", p->def.version);
        cJSON_AddBoolToObject(x, "ok", p->ok);
        if (!p->ok) cJSON_AddStringToObject(x, "error", p->def.error);
        cJSON_AddBoolToObject(x, "trusted", plugin_trusted(g_plugin_trust, p->hash));
        cs = cJSON_AddArrayToObject(x, "commands");
        for (int k = 0; p->ok && k < p->def.n; k++) {
            cJSON *c = cJSON_CreateObject();
            cJSON_AddNumberToObject(c, "index", k);
            cJSON_AddStringToObject(c, "title", p->def.e[k].title);
            cJSON_AddStringToObject(c, "subtitle", p->def.e[k].sub[0] ? p->def.e[k].sub : p->def.name);
            cJSON_AddStringToObject(c, "when", p->def.e[k].when == PW_GIT ? "git" : p->def.e[k].when == PW_THREAD ? "thread" : "always");
            cJSON_AddItemToArray(cs, c);
        }
        cJSON_AddItemToArray(a, x);
    }
    return o;
}

/* run a plugin's command: 1 started; 0 refused (msg why); 2 it needs your trust first (msg: the question) */
static int splug_run(HThread *t, const char *name, int k, int trust, char *msg, size_t cap)
{
    const PluginInfo *p = NULL;
    for (int i = 0; i < g_nplugins && !p; i++) if (name && !strcmp(g_plugins[i].def.name, name)) p = &g_plugins[i];
    if (!p || !p->ok || k < 0 || k >= p->def.n) { snprintf(msg, cap, "no such plugin command"); return 0; }
    const PluginEntry *e = &p->def.e[k];
    char top[1024];
    if (e->when != PW_ALWAYS && !t) { snprintf(msg, cap, "This command needs a thread (id)."); return 0; }
    if (e->when == PW_GIT && !git_toplevel(t->folder, top, sizeof top)) { snprintf(msg, cap, "This command is for threads in a git repository."); return 0; }
    if (!plugin_trusted(g_plugin_trust, p->hash)) {   /* a plugin is code: ask, once per version of its manifest */
        if (!g_admin) { snprintf(msg, cap, "Only the server's owner can trust a new plugin (it runs code on this computer)."); return 0; }
        if (!trust) { plugin_question(p, k, "the computer running c3code-server", msg, cap); return 2; }
        char *tr = plugin_trust_add(g_plugin_trust, p->hash);
        free(g_plugin_trust);
        g_plugin_trust = tr;
        save_index();
    }
    SPlug *j = calloc(1, sizeof *j);
    j->tid = t ? t->id : 0;
    j->output = e->output;
    snprintf(j->title, sizeof j->title, "%s", e->title);
    j->info = *p;
    j->k = k;
    j->c.data_dir = j->ctxs[0] = strdup(g_data);
    if (t) {
        j->c.folder = j->ctxs[1] = strdup(t->folder);
        j->c.title = j->ctxs[2] = strdup(t->title[0] ? t->title : "New thread");   /* as it's shown */
        j->c.agent = j->ctxs[3] = strdup(agent_name(t));
        j->c.project = j->ctxs[4] = strdup(t->wt_main[0] ? t->wt_main : t->folder);
    }
    pl_thread_start(splug_worker, j);
    snprintf(msg, cap, "Running \"%s\"\xE2\x80\xA6", e->title);
    return 1;
}

/* ---- a desktop's thread mirrored here (work/mirror_core, roadmap 15b) ---- */

static char *thread_markdown(const HThread *t);   /* (below) */
static char *smirror_markdown(HThread *t)   /* what the desktop pushed, then what the team did since it last pulled */
{
    char *tail = NULL;
    if (t->mirror_seen < t->ne) {   /* the newer entries only: the desktop has the older ones in its own conversation */
        int ne = t->ne;
        Entry *e = t->e;
        t->ne = ne - t->mirror_seen;
        t->e = e + t->mirror_seen;
        tail = thread_markdown(t);
        t->ne = ne;
        t->e = e;
    }
    const char *md = t->mirror_md ? t->mirror_md : "*Waiting for the desktop to send the conversation\xE2\x80\xA6*";
    size_t n = strlen(md) + (tail ? strlen(tail) : 0) + 80;
    char *b = malloc(n);
    snprintf(b, n, "%s%s%s", md, tail && *tail ? "\n\n---\n\n" : "", tail ? tail : "");
    free(tail);
    return b;
}

static MirrorPull *smq(HThread *t)
{
    if (!t->mq) { t->mq = malloc(sizeof *t->mq); mirror_pull_clear(t->mq); }
    return t->mq;
}

/* ---- team packs (work/pack_core, roadmap 16b) ---- */

static const char *spk(const cJSON *p, const char *k) { const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, k)); return v ? v : ""; }

static void spack_apply(cJSON *p)   /* its rules in the projects that took them, from this version; its plugins */
{
    char *rules = pack_file(spk(p, "dir"), "AGENTS.md");
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(p, "rules")) if (cJSON_IsString(x)) pack_rules_apply(x->valuestring, spk(p, "name"), spk(p, "version"), rules && *rules ? rules : NULL);
    free(rules);
    splugins_load();
    save_index();
}

static cJSON *spacks_json(void)
{
    cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "packs");
    const cJSON *p;
    cJSON_ArrayForEach(p, g_spacks) {
        PackManifest m = { 0 };
        PackContents c;
        char sum[600];
        snprintf(m.name, sizeof m.name, "%s", spk(p, "name"));
        snprintf(m.version, sizeof m.version, "%s", spk(p, "version"));
        pack_contents(spk(p, "dir"), &c);
        pack_summary(&m, &c, sum, sizeof sum);
        cJSON *x = cJSON_CreateObject();
        cJSON_AddStringToObject(x, "name", m.name);
        cJSON_AddStringToObject(x, "version", m.version);
        cJSON_AddStringToObject(x, "source", spk(p, "source"));
        cJSON_AddStringToObject(x, "summary", sum);
        cJSON_AddNumberToObject(x, "projects", cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(p, "rules")));
        cJSON_AddItemToArray(a, x);
    }
    if (g_pack_pending[0]) {   /* fetched: what it brings, until it's accepted or not */
        char *pj = pack_file(g_pack_pending, "pack.json"), sum[600];
        PackManifest m;
        PackContents c;
        pack_manifest_parse(pj, &m);
        free(pj);
        pack_contents(g_pack_pending, &c);
        pack_summary(&m, &c, sum, sizeof sum);
        cJSON *x = cJSON_AddObjectToObject(o, "pending");
        cJSON_AddStringToObject(x, "name", m.name);
        cJSON_AddStringToObject(x, "version", m.version);
        cJSON_AddStringToObject(x, "description", m.desc);
        cJSON_AddStringToObject(x, "summary", sum);
        cJSON_AddStringToObject(x, "source", g_pack_pending_src);
    }
    cJSON_AddBoolToObject(o, "checking", g_packs_checking);
    if (g_packs_msg[0]) cJSON_AddStringToObject(o, "message", g_packs_msg);
    return o;
}

typedef struct { int n; char dir[8][1100], have[8][32], newv[8][32]; int st[8]; } SPkCheck;

static void spacks_check_deliver(void *arg)
{
    SPkCheck *c = arg;
    size_t L = 0;
    int upd = 0, bad = 0;
    g_packs_msg[0] = 0;
    for (int i = 0; i < c->n; i++) {
        cJSON *p = NULL, *x;
        cJSON_ArrayForEach(x, g_spacks) if (!strcmp(spk(x, "dir"), c->dir[i])) p = x;
        if (!p) continue;
        if (c->st[i] < 0) { bad++; continue; }
        if (c->st[i] == 1) {
            cJSON_ReplaceItemInObjectCaseSensitive(p, "version", cJSON_CreateString(c->newv[i]));
            spack_apply(p);
            L += (size_t)snprintf(g_packs_msg + L, sizeof g_packs_msg - L, "%s%s %s \xE2\x86\x92 %s", upd ? ", " : "Team packs updated: ", spk(p, "name"), c->have[i], c->newv[i]);
            upd++;
        }
    }
    if (!upd) snprintf(g_packs_msg, sizeof g_packs_msg, bad ? "Team packs: %d couldn't be reached; the rest are up to date." : "Team packs: all up to date.", bad);
    else if (L < sizeof g_packs_msg) snprintf(g_packs_msg + L, sizeof g_packs_msg - L, ".");
    fprintf(stderr, "c3code-server: %s\n", g_packs_msg);
    g_packs_checking = 0;
    free(c);
}

static void spacks_check_worker(void *arg)
{
    SPkCheck *c = arg;
    char err[300];
    for (int i = 0; i < c->n; i++) {
        c->st[i] = pack_update_check(c->dir[i], c->have[i], c->newv[i], sizeof c->newv[i], err, sizeof err);
        if (c->st[i] == 1 && !pack_update(c->dir[i])) c->st[i] = -1;
    }
    if (!pl_post_main(spacks_check_deliver, c)) free(c);
}

static void spacks_check(void)   /* in the background: a newer version of each, applied */
{
    if (g_packs_checking || !cJSON_GetArraySize(g_spacks)) return;
    SPkCheck *c = calloc(1, sizeof *c);
    const cJSON *p;
    cJSON_ArrayForEach(p, g_spacks) if (c->n < 8) {
        snprintf(c->dir[c->n], sizeof c->dir[0], "%s", spk(p, "dir"));
        snprintf(c->have[c->n], sizeof c->have[0], "%s", spk(p, "version")[0] ? spk(p, "version") : "0");
        c->n++;
    }
    g_packs_checking = 1;
    g_packs_checked = (long long)time(NULL);
    pl_thread_start(spacks_check_worker, c);
}

static int spack_top(const HThread *t, char *top, size_t cap)
{
    const char *base = t->wt_main[0] ? t->wt_main : t->folder;
    if (!git_toplevel(base, top, cap)) snprintf(top, cap, "%s", base);
    return top[0] != 0;
}

/* ---- the board (work/board_core, work/board_rules, roadmap 3g-2): the cards by column, the backlog, moving a card, the task
 * batch. Each move and refusal as the desktop says it. ---- */

static HThread *by_uid(const char *uid) { for (int i = 0; i < g_nt; i++) if (!strcmp(g_t[i]->uid, uid)) return g_t[i]; return NULL; }

static int board_col_of(const HThread *t)   /* work/board_rules decides; this gathers the facts */
{
    const SLoop *L = NULL;
    for (int i = 0; i < 16 && !L; i++) if (g_loops[i].used && g_loops[i].tid == t->id) L = &g_loops[i];
    int ls = L ? L->core.state : -1;
    BoardFacts f = { t->tn.appr.id != 0, ls == LCS_PAUSED || ls == LCS_STUCK, t->tn.busy, ls == LCS_STARTING || ls == LCS_RUNNING || ls == LCS_CHECKING, t->board_stage,
                     t->wt_branch[0] && t->ne > 0 };
    return board_column(&f);
}

static int board_in_project(const char *folder, const char *project)   /* "" or NULL: every project */
{
    if (!project || !*project) return 1;
    size_t n = strlen(project);
    while (n > 1 && project[n - 1] == '/') n--;
    return !strncmp(folder, project, n) && (folder[n] == 0 || folder[n] == '/');
}

static int sbatch_status(void *ctx, const char *uid)   /* for work/board_core: is the task's turn over? */
{
    (void)ctx;
    HThread *t = by_uid(uid);
    if (!t) return 3;
    if (t->tn.busy || t->tn.appr.id || !t->ne) return 0;
    return srace_failed(t) ? 2 : 1;
}

static void sbatch_pump(void)   /* start queued tasks while there's room; mark finished ones (work/board_core decides) */
{
    if (!g_sbatch.active || g_sbatch.held) return;
    batch_core_reap(&g_sbatch, sbatch_status, NULL);
    char top[1024];
    int git = git_toplevel(g_sbatch.folder, top, sizeof top);
    for (int i; (i = batch_core_next(&g_sbatch)) >= 0; ) {
        BatchTask *bt = &g_sbatch.tasks[i];
        char name[64], err[320];
        snprintf(name, sizeof name, "%.60s", bt->text);
        HThread *t = g_sbatch.worktrees && git ? worktree_thread_new(top, name, g_sbatch.agent, NULL, err, sizeof err) : NULL;
        if (!t) t = thread_new(g_sbatch.folder, NULL, g_sbatch.agent);   /* no worktree (or not asked for): a normal thread in the folder */
        if (!t) { batch_core_start_failed(&g_sbatch, i); continue; }
        batch_core_started(&g_sbatch, i, t->uid);
        thread_send(t, bt->text);
    }
    int done = 0, failed = 0;
    if (batch_core_finish(&g_sbatch, &done, &failed)) fprintf(stderr, "c3code-server: batch finished: %d done%s\n", done, failed ? ", some failed" : "");
    save_index();
}

/* ---- agent teams (work/team_core, roadmap 18b): the owner's, one at a time, as the desktop's. A hidden planner writes
 * the plan; you see it (GET /api/team), change it or not, and start it; tasks run in their own worktrees, land on the
 * team's branch, and the team's branch merges into the project at the end ---- */
static char *g_steam_plan;          /* the planner's plan, waiting to be started (NULL none) */
static char g_steam_goal[2000], g_steam_folder[1024], g_steam_err[300];
static int g_steam_planning;        /* the planner's thread, while it works */
static char *last_reply(const HThread *t);   /* (below) */

static int sexe_found(const char *cmd)   /* an agent's program: a path that's there, or a name on PATH */
{
    if (!cmd || !*cmd) return 0;
    if (strchr(cmd, '/')) return access(cmd, X_OK) == 0;
    const char *path = getenv("PATH");
    char dir[1024], full[2100];
    for (const char *p = path ? path : ""; *p;) {
        const char *e = strchr(p, ':');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        snprintf(dir, sizeof dir, "%.*s", (int)(n < sizeof dir ? n : sizeof dir - 1), p);
        snprintf(full, sizeof full, "%s/%s", dir[0] ? dir : ".", cmd);
        if (access(full, X_OK) == 0) return 1;
        p += n + (e ? 1 : 0);
    }
    return 0;
}

static int steam_agents(const char **out, const char *first)   /* the agents this server can run (first: the planner's) */
{
    static const char *names[] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };
    const char *cmds[] = { g_claude, g_codex, g_grok, g_opencode, g_cursor, g_gemini, g_qwen, g_goose, g_copilot };
    int n = 0;
    for (int i = 0; i < 9; i++) if (first && !strcmp(names[i], first)) out[n++] = names[i];
    for (int i = 0; i < 9; i++) if (!(first && !strcmp(names[i], first)) && sexe_found(cmds[i])) out[n++] = names[i];
    return n;
}

static void steam_plan_done(HThread *sc)   /* the planner answered: its plan, to see and start */
{
    sc->team_planner = 0;
    g_steam_planning = 0;
    char *rep = last_reply(sc);
    static Team probe;
    memset(&probe, 0, sizeof probe);
    const char *ag[9];
    int na = steam_agents(ag, sc->agent);
    free(g_steam_plan);
    g_steam_err[0] = 0;
    if (team_plan_parse(&probe, rep, ag, na, g_steam_err, sizeof g_steam_err)) { g_steam_plan = team_plan_text(&probe); free(rep); }
    else g_steam_plan = rep;   /* as it said it: for you to fix */
    fprintf(stderr, "c3code-server: the agent team's plan is ready%s%s\n", g_steam_err[0] ? ": " : "", g_steam_err);
}

static int steam_status(void *ctx, const char *uid) { return sbatch_status(ctx, uid); }   /* the same question as a batch's */
static void steam_pump(void);

static void steam_judge_done(HThread *sc)   /* a race step's judge answered: its pick lands */
{
    int i = sc->team_judge - 1;
    sc->team_judge = 0;
    if (!g_steam.active || i < 0 || i >= g_steam.n || g_steam.t[i].state != TK_JUDGING) return;
    char *rep = last_reply(sc);
    team_judged(&g_steam, i, rep);
    free(rep);
    fprintf(stderr, "c3code-server: the agent team's race step \"%s\": %s\n", g_steam.t[i].key, g_steam.t[i].note);
    steam_pump();
}

static void steam_pump(void)
{
    if (!g_steam.active) return;
    int changed = team_reap(&g_steam, steam_status, NULL);
    for (int i; (i = team_next(&g_steam)) >= 0; ) {
        TeamTask *k = &g_steam.t[i];
        char err[400];
        char *pr = team_task_begin(&g_steam, i, '/', (unsigned long)(pl_now_ms() % 100000) + (unsigned long)i, err, sizeof err);
        changed++;
        if (!pr) continue;
        int na = team_attempts(&g_steam, i), started = 0;
        for (int a = 0; a < na; a++) {   /* one thread, or a race step's one per agent */
            const char *ag = team_attempt_agent(&g_steam, i, a);
            HThread *t = thread_new(team_attempt_path(&g_steam, i, a), NULL, ag);
            if (!t) continue;
            snprintf(t->wt_main, sizeof t->wt_main, "%s", g_steam.folder);
            snprintf(t->wt_branch, sizeof t->wt_branch, "%s", na > 1 ? k->a[a].branch : k->branch);
            snprintf(t->wt_base, sizeof t->wt_base, "%s", g_steam.branch);   /* its changes: against the team's branch */
            if (na > 1) snprintf(t->title, sizeof t->title, "Team \xC2\xB7 %s (%s): %.150s", k->key, ag, k->title);
            else snprintf(t->title, sizeof t->title, "Team \xC2\xB7 %s: %.150s", k->key, k->title);
            char info[400];
            if (na > 1) snprintf(info, sizeof info, "An agent team's race step (\"%s\"): %d agents try it, each in its own worktree; a judge picks one, and its work lands on the team's %s.", k->key, na, g_steam.branch);
            else snprintf(info, sizeof info, "An agent team's task (\"%s\"), on branch %s from the team's %s: c3code commits it and merges it there when it's done.", k->key, k->branch, g_steam.branch);
            add_entry(t, "info", info, 1);
            team_attempt_started(&g_steam, i, a, t->uid);
            thread_send(t, pr);
            started++;
        }
        if (!started) team_task_failed(&g_steam, i, "couldn't start its thread");
        free(pr);
    }
    int jt = team_judging(&g_steam);
    int judge_busy = 0;
    for (int q = 0; q < g_nt; q++) judge_busy |= g_t[q]->team_judge != 0;
    if (jt >= 0 && !judge_busy) {   /* a race step's attempts are in: a hidden read-only judge compares them (work/race_core) */
        char *pr = team_judge_prompt(&g_steam, jt);
        const char *jag = sexe_found(g_claude) ? "claude" : g_steam.t[jt].agent;
        HThread *sc = pr ? thread_new(g_steam.folder, !strcmp(jag, "claude") ? "plan" : NULL, jag) : NULL;
        if (sc) {
            sc->judge_of = -1;   /* a helper: not listed, not saved */
            sc->team_judge = jt + 1;
            snprintf(sc->title, sizeof sc->title, "Agent team judge");
            g_steam.t[jt].judge_asked = 1;
            if (!thread_send(sc, pr)) { sc->team_judge = 0; g_steam.t[jt].judge_asked = 0; }
            changed++;
        }
        free(pr);
    }
    if (team_settled(&g_steam) && !g_steam.held) {   /* all of it done (or stopped by failures): the merge */
        for (int i = 0; i < g_steam.n; i++)   /* their threads: a record now, not worktrees */
            for (int a = 0; a < team_attempts(&g_steam, i); a++) {
                HThread *t = by_uid(team_attempts(&g_steam, i) > 1 ? g_steam.t[i].a[a].uid : g_steam.t[i].uid);
                if (t) t->wt_branch[0] = t->wt_main[0] = t->wt_base[0] = 0;
            }
        team_finish(&g_steam);
        fprintf(stderr, "c3code-server: the agent team finished: %s\n", g_steam.note);
        changed++;
    }
    if (changed) save_index();
}

static cJSON *steam_json(void)
{
    cJSON *o = cJSON_CreateObject();
    if (g_steam_plan || g_steam_planning) {
        cJSON *p = cJSON_AddObjectToObject(o, "plan");
        cJSON_AddStringToObject(p, "goal", g_steam_goal);
        cJSON_AddBoolToObject(p, "planning", g_steam_planning != 0);
        cJSON_AddStringToObject(p, "text", g_steam_plan ? g_steam_plan : "");
        if (g_steam_err[0]) cJSON_AddStringToObject(p, "error", g_steam_err);
    }
    cJSON *t = team_to_json(&g_steam);
    if (t) {
        char *g = team_graph(&g_steam, 1);
        cJSON_AddStringToObject(t, "graph", g);
        free(g);
        cJSON_AddStringToObject(t, "status", g_steam.active ? (g_steam.held ? "held" : "running") : "finished");
        cJSON *ids = cJSON_GetObjectItemCaseSensitive(t, "tasks"), *x;
        cJSON_ArrayForEach(x, ids) {   /* each task's thread here (by its id) */
            const HThread *h = by_uid(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "uid")));
            if (h) cJSON_AddNumberToObject(x, "thread", h->id);
        }
        cJSON_AddItemToObject(o, "team", t);
    }
    return o;
}

static const char *sbatch_state(void) { return !g_sbatch.active ? "none" : g_sbatch.held ? "held" : "running"; }

static cJSON *board_json(const char *project)
{
    cJSON *o = cJSON_CreateObject(), *cols = cJSON_AddArrayToObject(o, "columns"), *cards = cJSON_AddArrayToObject(o, "cards"), *c;
    for (int k = 0; k < BC_COUNT; k++) cJSON_AddItemToArray(cols, cJSON_CreateString(board_col_name(k)));
    int i = 0;
    const cJSON *b;
    cJSON_ArrayForEach(b, g_backlog) {   /* the backlog, as you added it */
        const char *f = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(b, "folder"));
        if (board_in_project(f ? f : "", project)) {
            c = cJSON_Duplicate(b, 1);
            cJSON_AddStringToObject(c, "kind", "backlog");
            cJSON_AddNumberToObject(c, "col", BC_BACKLOG);
            cJSON_AddNumberToObject(c, "index", i);
            cJSON_AddItemToArray(cards, c);
        }
        i++;
    }
    for (i = 0; g_sbatch.active && i < g_sbatch.n; i++)   /* the batch's tasks not started yet */
        if (g_sbatch.tasks[i].state == BT_QUEUED && board_in_project(g_sbatch.folder, project)) {
            c = cJSON_CreateObject();
            cJSON_AddStringToObject(c, "kind", "queued");
            cJSON_AddNumberToObject(c, "col", BC_QUEUED);
            cJSON_AddNumberToObject(c, "index", i);
            cJSON_AddStringToObject(c, "text", g_sbatch.tasks[i].text);
            cJSON_AddStringToObject(c, "folder", g_sbatch.folder);
            cJSON_AddItemToArray(cards, c);
        }
    BoardThread *bt = calloc((size_t)(g_nt ? g_nt : 1), sizeof *bt);   /* the threads: newest first, the recent Done ones */
    int n = 0;
    for (i = 0; i < g_nt; i++) {
        HThread *t = g_t[i];
        if (t->judge_of || !t->ne || !board_in_project(t->wt_main[0] ? t->wt_main : t->folder, project)) continue;
        bt[n++] = (BoardThread){ t->id, board_col_of(t), t->updated / 1000 };
    }
    n = board_pick_threads(bt, n, pl_now_ms() / 1000);
    for (i = 0; i < n; i++) {
        HThread *t = by_id(bt[i].id);
        c = cJSON_CreateObject();
        cJSON_AddStringToObject(c, "kind", "thread");
        cJSON_AddNumberToObject(c, "col", bt[i].col);
        cJSON_AddNumberToObject(c, "id", t->id);
        cJSON_AddStringToObject(c, "text", t->title);
        cJSON_AddStringToObject(c, "agent", agent_name(t));
        cJSON_AddStringToObject(c, "folder", t->folder);
        if (t->wt_branch[0]) cJSON_AddStringToObject(c, "branch", t->wt_branch);
        cJSON_AddItemToArray(cards, c);
    }
    free(bt);
    int q, r, d, f;
    batch_core_counts(&g_sbatch, &q, &r, &d, &f);
    c = cJSON_AddObjectToObject(o, "batch");
    cJSON_AddStringToObject(c, "state", sbatch_state());
    cJSON_AddNumberToObject(c, "queued", q);
    cJSON_AddNumberToObject(c, "running", r);
    cJSON_AddNumberToObject(c, "done", d);
    cJSON_AddNumberToObject(c, "failed", f);
    cJSON_AddNumberToObject(c, "parallel", g_sbatch.parallel);
    cJSON_AddStringToObject(c, "folder", g_sbatch.folder);
    cJSON_AddStringToObject(c, "agent", g_sbatch.agent);
    return o;
}

static int board_col_parse(const cJSON *v)   /* a column: its number or its name ("needs you", "review") */
{
    if (cJSON_IsNumber(v)) return v->valueint;
    for (int k = 0; cJSON_IsString(v) && k < BC_COUNT; k++) if (!strcasecmp(v->valuestring, board_col_name(k))) return k;
    return -1;
}

/* move a card: start a backlog card (in its own worktree, in git), set a thread's stage; 1 if done, msg either way */
static int board_move(const cJSON *in, char *msg, size_t cap, int *started)   /* started: the new thread's id, when a backlog card started (thread 1 is a thread too) */
{
    *started = 0;
    const char *kind = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "kind")), *why;
    int to = board_col_parse(cJSON_GetObjectItemCaseSensitive(in, "col"));
    int idx = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "index")), id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "id"));
    msg[0] = 0;
    if (!kind) { snprintf(msg, cap, "which card? (kind: backlog, queued or thread)"); return 0; }
    HThread *t = !strcmp(kind, "thread") ? by_id(id) : NULL;
    int k = !strcmp(kind, "backlog") ? BK_BACKLOG : !strcmp(kind, "thread") ? BK_THREAD : BK_QUEUED;
    if (k == BK_BACKLOG && !cJSON_GetArrayItem(g_backlog, idx)) { snprintf(msg, cap, "no such backlog card"); return 0; }
    if (k == BK_THREAD && !t) { snprintf(msg, cap, "no such thread"); return 0; }
    int act = board_move_rule(k, k == BK_THREAD ? board_col_of(t) : k == BK_BACKLOG ? BC_BACKLOG : BC_QUEUED, to, &why);
    if (act == BM_REFUSE) { snprintf(msg, cap, "%s", why); return 0; }
    if (act == BM_NOTHING) { snprintf(msg, cap, "It's there already."); return 1; }
    if (act == BM_START) {
        const char *agent = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "agent"));
        const cJSON *it = cJSON_GetArrayItem(g_backlog, idx);
        const char *folder = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "folder")), *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "text"));
        char name[64], err[320], top[1024];
        snprintf(name, sizeof name, "%.60s", text ? text : "task");
        char *nl = strchr(name, '\n');
        if (nl) *nl = 0;
        HThread *n = folder && git_toplevel(folder, top, sizeof top) ? worktree_thread_new(top, name, agent ? agent : "claude", NULL, err, sizeof err) : NULL;   /* git: its own worktree */
        if (!n) n = thread_new(folder ? folder : "", NULL, agent ? agent : "claude");
        if (!n) { snprintf(msg, cap, "couldn't start it: that folder doesn't exist on this computer, or the agent is unknown"); return 0; }
        char lin[40] = "";
        { const char *li = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "linear")); if (li) snprintf(lin, sizeof lin, "%s", li); }   /* (a card from Linear, roadmap 119) */
        BacklogCard card;
        backlog_take(g_backlog, idx, &card);   /* off the backlog, started */
        thread_send(n, card.text);
        free(card.text);
        if (lin[0]) slin_card_started(n, lin);
        save_index();
        snprintf(msg, cap, "Started%s: thread %d.", n->wt_branch[0] ? " in its own worktree" : "", n->id);
        *started = n->id;
        return 1;
    }
    t->board_stage = act == BM_REVIEW ? BOARD_STAGE_REVIEW : BOARD_STAGE_DONE;
    if (act == BM_DONE) slin_card_done(t);   /* its Linear issue Done, with a summary (roadmap 119) */
    save_index();
    snprintf(msg, cap, "Moved to %s.", board_col_name(to));
    return 1;
}

static void turn_changes(HThread *t)   /* what the turn changed, as the desktop says it (git/git_core) */
{
    char after[48], line[120];
    if (t->turn_ckpt[0] && git_turn_summary(t->folder, t->turn_ckpt, after, line, sizeof line) > 0) add_entry(t, "changes", line, 1);
}

static void sset_model(HThread *t, const char *mo)   /* the agent's own model, as /api/thread/model sets it: in place for Claude Code's running session, else from the next message */
{
    if (t->proc && !t->local_ep[0] && t->tn.kind == TK_CLAUDE && turn_set_model(&t->tn, mo, t->tn.live_effort)) snprintf(t->model, sizeof t->model, "%s", mo);
    else {
        snprintf(t->model, sizeof t->model, "%s", mo);
        if (t->proc && !t->tn.busy) { pl_proc_kill(t->proc); pl_proc_finish(t->proc, 2000); t->proc = NULL; turn_closed(&t->tn); }   /* the next message starts it on that model */
    }
    t->ev_known = 0;
}
static cJSON *g_routing;   /* the owner's model routing (roadmap 134): {agent: {quick, deep}}, <data>/routing.json */
static cJSON *srouting(void)
{
    if (g_routing) return g_routing;
    char p[1100];
    snprintf(p, sizeof p, "%s/routing.json", g_data);
    char *s = pl_read_file(p, NULL);
    g_routing = s ? cJSON_Parse(s) : NULL;
    free(s);
    if (!cJSON_IsObject(g_routing)) { cJSON_Delete(g_routing); g_routing = cJSON_CreateObject(); }
    return g_routing;
}
static void sroute_apply(HThread *t, int deep, const char *why)   /* the routed model for the work, said (a no-op when none is set for its agent, or on a local model) */
{
    const char *m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(srouting(), t->agent), deep ? "deep" : "quick"));
    if (!m || !*m || t->local_ep[0] || !strcmp(t->model, m)) return;
    sset_model(t, m);
    char line[240];
    snprintf(line, sizeof line, "Model routing: %.96s for %.120s.", m, why);
    add_entry(t, "info", line, 1);
}

static void sresend_back(void *arg)   /* (main loop, after the turn's end is through) the thread's own model again */
{
    HThread *t = by_id((int)(intptr_t)arg);
    if (!t || !t->model_back_set || t->tn.busy) return;
    t->model_back_set = 0;
    sset_model(t, t->model_back);
    char m[300];
    snprintf(m, sizeof m, "Back to %.120s for your next message.", t->model[0] ? t->model : "the agent's own default model");
    add_entry(t, "info", m, 1);
    save_index();
}

static void safter_turn_done(HThread *a, int failed)   /* a turn ended (roadmap 127): what waited for it goes, or waits on (work/sched_core's rule, the desktop's) */
{
    char m[400];
    for (int i = 0; i < g_nt; i++) {
        HThread *b = g_t[i];
        if (b == a || !b->after_msg || b->after_go || strcmp(b->after_uid, a->uid)) continue;
        if (sched_after_verdict(0, failed) == SA_WAIT) {
            snprintf(m, sizeof m, "Still waiting: \"%.120s\" ended with an error. This goes when its next turn ends well (or send it yourself).", a->title);
            add_entry(b, "info", m, 1);
            b->ev_known = 0;
            continue;
        }
        snprintf(m, sizeof m, "\"%.120s\" finished its turn, so the queued message went.", a->title);
        add_entry(b, "info", m, 1);
        b->after_uid[0] = 0;
        if (b->tn.busy) b->after_go = 1;   /* sent when this one's turn ends */
        else { char *msg = b->after_msg; b->after_msg = NULL; b->done_rounds = 0; b->task_failed = 0; if (!thread_send(b, msg)) add_entry(b, "error", "Couldn't reach the agent to send the queued message.", 1); free(msg); }
        b->ev_known = 0;
    }
    if (a->after_go && a->after_msg && !a->tn.busy) {   /* this one's own, held for its turn to end */
        char *msg = a->after_msg;
        a->after_msg = NULL;
        a->after_go = 0;
        if (!thread_send(a, msg)) add_entry(a, "error", "Couldn't reach the agent to send the queued message.", 1);
        free(msg);
    }
}

static void sk_done(void *c, int failed, const char *why, double cost, double secs)
{
    HThread *t = c;
    turn_changes(t);
    sloop_turn_done(t, failed);   /* a loop's iteration ended: its check, then the core decides */
    if (t->race_id) srace_turn_done(t);   /* a race's attempt ended: its time stops */
    char m[200];
    if (why && !strcmp(why, "the agent stopped")) {   /* how, if its process ended by itself (roadmap 32) */
        add_entry(t, "error", t->exit_msg ? t->exit_msg : "The agent stopped before finishing the turn.", 1);
        if (t->exit_hint) add_entry(t, "info", t->exit_hint, 1);
    }
    else if (t->tn.kind == TK_CLAUDE && why && !strcmp(why, "didn't start")) ;   /* (its words and the fix are said: roadmap 84b) */
    else if (t->tn.kind == TK_CLAUDE) {
        t->cost += cost;
        sbudget_add(t, cost);   /* the project's day (roadmap 136) */
        snprintf(m, sizeof m, "%s in %.1fs \xC2\xB7 $%.4f%s%.96s", failed ? "Stopped" : "Done", secs, cost, t->tn.ran_on[0] ? " \xC2\xB7 on " : "", t->tn.ran_on);   /* (the model it went on with: roadmap 90b) */
        add_entry(t, "result", m, 1);
        char bw[300];   /* its spending limit (roadmap 108): the warning at 80%, the limit reached, once each */
        tb_check(&t->budget, t->cost, bw, sizeof bw);
        if (bw[0]) add_entry(t, "info", bw, 1);
    } else if (t->tn.kind == TK_CODEX) add_entry(t, "result", !failed ? "Done" : why && !strcmp(why, "interrupted") ? "Interrupted" : "The turn failed", 1);
    else {
        if (failed && t->tn.last_error[0]) { char em[500]; snprintf(em, sizeof em, "%s error: %.400s", agent_name(t), t->tn.last_error); add_entry(t, "error", em, 1); }
        add_entry(t, "result", !failed ? "Done" : why && !strcmp(why, "cancelled") ? "Interrupted" : "The turn ended early", 1);
    }
    if (t->judge_of > 0) srace_judge_done(t);   /* a race's judge answered */
    if (t->handoff_of > 0) shandoff_done(t);   /* a handoff's writer answered */
    if (t->gate_of > 0) sgate_done(t);   /* the review gate's reviewer answered */
    if (t->review_of[0]) sfindings_reviewed(t);   /* a cross-agent review: its findings */
    if (t->tighten_of > 0) stighten_done(t);   /* a request, tightened to the plain-language rules */
    else if (!t->judge_of && !t->team_planner && !t->team_judge) ste_after_turn(t, failed);   /* the checker, on its reply */
    if (t->team_planner) steam_plan_done(t);   /* an agent team's planner answered */
    if (t->team_judge) steam_judge_done(t);   /* a race step's judge answered */
    if (!failed) smem_first_turn(t);   /* its first turn: a related earlier thread? */
    if (g_sbatch.active) sbatch_pump();   /* a batch task may have finished (its result's in): the next one starts */
    if (g_steam.active) steam_pump();   /* an agent team's task may have finished: it lands, the next ones start */
    if (t->model_back_set) pl_post_main(sresend_back, (void *)(intptr_t)t->id);   /* "Resend with": that turn only (roadmap 128) */
    if (!failed && !t->judge_of && !t->team_planner && !t->team_judge && !t->tighten_of && !t->gate_of && !t->handoff_of) sproj_run(t, 1, NULL);   /* the project's after-turn commands (roadmap 135) */
    shook_turn_end(t, failed);   /* the project's webhook (roadmap 136) */
    safter_turn_done(t, failed);   /* messages waiting for this turn (roadmap 127) */
    save_index();
}
static void srp_reset(HThread *t) { for (int i = 0; i < t->rp_n; i++) free(t->rp_lines[i]); t->rp_n = 0; t->rp_bytes = 0; }   /* a new turn (roadmap 138) */
static void srp_add(HThread *t, const char *line)   /* one line of the turn's steps; 8 MB a turn at most */
{
    size_t n = strlen(line);
    if (t->rp_bytes + n > (8u << 20)) return;
    if (t->rp_n == t->rp_cap) { int nc = t->rp_cap ? t->rp_cap * 2 : 32; char **v = realloc(t->rp_lines, (size_t)nc * sizeof *v); if (!v) return; t->rp_lines = v; t->rp_cap = nc; }
    char *c = malloc(n + 1);
    if (!c) return;
    memcpy(c, line, n + 1);
    t->rp_lines[t->rp_n++] = c;
    t->rp_bytes += n;
}
static void sk_step(void *c, const TurnToolStep *st)   /* an edit's diff, under its step (the TUI and the page render it); the step for the replay (roadmap 138) */
{
    HThread *t = c;
    if (st->status == TS_START) {   /* (c3's tool event: its name as work/turn_steps knows it; the title as its detail) */
        const char *k = st->kind ? st->kind : "", *nm = !strcmp(k, "command") ? "shell" : !strcmp(k, "edit") ? "edit" : !strcmp(k, "read") ? "read" : !strcmp(k, "write") ? "write" : *k ? k : "tool";
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "c3", "tool");
        cJSON_AddStringToObject(o, "name", nm);
        const char *ti = st->title ? st->title : "", *sp = strchr(ti, ' ');   /* ("Shell npm test", "Edit update src/app.js", "Read src/app.js": the verb is the step's word) */
        const char *rest = sp ? sp + 1 : ti, *last = strrchr(ti, ' ');
        if (!strcmp(nm, "shell")) cJSON_AddStringToObject(o, "body", st->body && *st->body && strcmp(st->lang ? st->lang : "", "diff") ? st->body : rest);   /* the command, as Claude Code's Bash */
        else {
            if (*ti) cJSON_AddStringToObject(o, "detail", !strcmp(nm, "edit") || !strcmp(nm, "read") || !strcmp(nm, "write") ? (last ? last + 1 : ti) : rest);
            if (st->body) cJSON_AddStringToObject(o, "body", st->body);
        }
        if (!strcmp(nm, "shell")) cJSON_AddStringToObject(o, "lang", "sh");
        else if (st->lang) cJSON_AddStringToObject(o, "lang", st->lang);
        char *js = cJSON_PrintUnformatted(o);
        cJSON_Delete(o);
        if (js) { srp_add(t, js); cJSON_free(js); }
    } else if ((st->status == TS_DONE || st->status == TS_FAILED) && st->body && *st->body) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "c3", "tool_result");
        cJSON_AddStringToObject(o, "text", st->body);
        char *js = cJSON_PrintUnformatted(o);
        cJSON_Delete(o);
        if (js) { srp_add(t, js); cJSON_free(js); }
    }
    if (st->status != TS_START || !st->body || !st->lang || strcmp(st->lang, "diff")) return;
    add_entry(c, "diff", st->body, 1);
}
static void sk_plan(void *c, const char *lines) { add_entry(c, "plan", lines, 1); }   /* the agent's checklist */
static void sk_notice(void *c, const char *x) { add_entry(c, "info", x, 1); }
static void sk_credential(void *c, long long expires, int signed_out);
static void sk_account(void *c, const char *x) { add_entry(c, "info", x, 1); }
static void sk_switched(void *c, int what, int ok, const char *x)   /* a model or a mode switched in place, or refused: then back to what the session uses (roadmap 55b, 57b) */
{
    HThread *t = c;
    add_entry(t, ok ? "info" : "error", x, 1);
    if (!ok && what == 1) { snprintf(t->model, sizeof t->model, "%s", t->tn.live_model); save_index(); }
    if (!ok && what == 3 && t->tn.live_mode[0]) { snprintf(t->mode, sizeof t->mode, "%s", t->tn.live_mode); save_index(); }
    t->ev_known = 0;
}   /* which account (roadmap 53b), as its session starts */   /* "Couldn't resume...: a new thread" (the engine recovered) */

static void sk_error(void *c, const char *x)
{
    HThread *t = c;
    char m[1000];   /* (an error code's words, with Claude Code's own: roadmap 53b) */
    const char *nm = t->tn.kind == TK_CODEX ? "Codex" : agent_name(t);
    if (!strncmp(x, nm, strlen(nm)) || !strncmp(x, "The model this thread", 21)) snprintf(m, sizeof m, "%.990s", x);   /* it names the agent already */
    else snprintf(m, sizeof m, "%s: %.900s", nm, x);
    add_entry(t, "error", m, 1);
}

static void on_agent_line_main(void *arg)
{
    LinePost *lp = arg;
    HThread *t = by_id(lp->id);
    if (t && t->gen == lp->gen) {
        if (lp->line[0] == '{') t->lines_seen = 1;
        if (t->tn.kind == TK_CLAUDE && lp->line[0] == '{' && (strstr(lp->line, "\"tool_use\"") || strstr(lp->line, "\"tool_result\""))) srp_add(t, lp->line);   /* its steps, for the replay (roadmap 138) */
        turn_line(&t->tn, lp->line);
    }
    free(lp);
}

static void on_agent_line(void *ctx, const char *line)   /* the reader thread: partial-message deltas stay here */
{
    if (strstr(line, "\"type\":\"stream_event\"")) return;
    size_t n = strlen(line);
    LinePost *lp = malloc(sizeof *lp + n + 1);
    lp->id = (int)((long)ctx >> 16); lp->gen = (int)((long)ctx & 0xFFFF);
    memcpy(lp->line, line, n + 1);
    if (!pl_post_main(on_agent_line_main, lp)) free(lp);
}

typedef struct { int id, gen; } DonePost;
static void on_agent_done_main(void *arg)
{
    DonePost *d = arg;
    HThread *t = by_id(d->id);
    if (t && t->gen == d->gen && t->proc) {
        int code = pl_proc_finish(t->proc, 2000);
        t->proc = NULL;
        free(t->exit_msg);
        t->exit_msg = NULL;
        t->exit_hint = NULL;
        if (t->tn.busy) {   /* how it ended, from its exit code and stderr (work/agent_health), for the thread and the trace */
            char errp[1100];
            path_of(errp, sizeof errp, t, ".stderr");
            size_t n = 0;
            char *err = pl_read_file(errp, &n);
            if (err && n > 16384) memmove(err, err + n - 16384, 16385);   /* its last 16 KB */
            t->exit_msg = agent_exit_message(agent_name(t), t->lines_seen, code, err);
            t->exit_hint = agent_exit_hint(t->exit_msg, agent_signin(t));
            free(err);
        }
        turn_closed_why(&t->tn, t->exit_msg);   /* a turn in progress ends as an error (sk_done) */
        side_end(t);   /* (roadmap 87b) */
    }
    free(d);
}
static void on_agent_done(void *ctx) { DonePost *d = malloc(sizeof *d); d->id = (int)((long)ctx >> 16); d->gen = (int)((long)ctx & 0xFFFF); if (!pl_post_main(on_agent_done_main, d)) free(d); }

/* ---- traces (roadmap 21): each turn as an OpenTelemetry span (work/trace, built by the engine), a line of OTLP/JSON in
 * <data>/traces/YYYY-MM-DD.jsonl. <data>/traces.json: whether ("record", on unless turned off) and whether with the
 * prompts, outputs and tool arguments ("content", off unless turned on: they can hold code and secrets) ---- */
static int g_trace_on = 1, g_trace_content = 0;
static char g_hostname[64];

static void strace_load(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/traces.json", g_data);
    char *s = pl_read_file(p, NULL);
    cJSON *o = s ? cJSON_Parse(s) : NULL;
    if (o) {
        const cJSON *r = cJSON_GetObjectItemCaseSensitive(o, "record"), *c = cJSON_GetObjectItemCaseSensitive(o, "content");
        if (cJSON_IsBool(r)) g_trace_on = cJSON_IsTrue(r);
        if (cJSON_IsBool(c)) g_trace_content = cJSON_IsTrue(c);
    }
    cJSON_Delete(o);
    free(s);
    if (gethostname(g_hostname, sizeof g_hostname - 1)) snprintf(g_hostname, sizeof g_hostname, "%s", "localhost");
}

/* ---- a project's test command (roadmap 113): the owner's, by the repository's top folder, in <data>/tests.json; run after
 * a turn that changed files where the repository has no definition of done, as the desktop does ---- */
static cJSON *g_tests;

static void stests_load(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/tests.json", g_data);
    char *s = pl_read_file(p, NULL);
    g_tests = s ? cJSON_Parse(s) : NULL;
    free(s);
    if (!cJSON_IsObject(g_tests)) { cJSON_Delete(g_tests); g_tests = cJSON_CreateObject(); }
}

static void stests_known(HThread *t)   /* its key, once (git) */
{
    if (t->tests_known) return;
    t->tests_known = 1;
    if (!git_toplevel(t->folder, t->tests_top, sizeof t->tests_top)) snprintf(t->tests_top, sizeof t->tests_top, "%s", t->folder);
}

static const char *stests_guess(HThread *t) { stests_known(t); return ns_test_guess(t->tests_top); }   /* the likely command, from the project's files as they are now */

static const char *stests_get(HThread *t)   /* its test command; NULL none */
{
    stests_known(t);
    const char *c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(g_tests, t->tests_top));
    return c && *c ? c : NULL;
}

static void stests_set(HThread *t, const char *cmd)
{
    stests_known(t);
    cJSON_DeleteItemFromObjectCaseSensitive(g_tests, t->tests_top);
    if (cmd && *cmd) cJSON_AddStringToObject(g_tests, t->tests_top, cmd);
    char p[1100];
    snprintf(p, sizeof p, "%s/tests.json", g_data);
    char *s = cJSON_Print(g_tests);
    if (s) pl_write_file(p, s, strlen(s));
    free(s);
}

static void strace_save(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/traces.json", g_data);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "record", g_trace_on);
    cJSON_AddBoolToObject(o, "content", g_trace_content);
    char *s = cJSON_Print(o);
    pl_write_file(p, s, strlen(s));
    free(s);
    cJSON_Delete(o);
}

/* ---- trace export (roadmap 22b): where the traces go (work/trace_export), the owner's; <data>/trace_export.json. Keys
 * sealed in the system's keyring (pl_protect), or named as an environment variable ("env:NAME", set where the server
 * starts: for a machine without a keyring); never kept plain. Sent in the background from the trace files ---- */
static TraceExportCfg g_stx;
static TraceExportState g_stxs;
static volatile int g_stx_busy;

static void stx_path(char *out, size_t cap) { snprintf(out, cap, "%s/trace_export.json", g_data); }
static void stx_load(void)
{
    char p[1100], err[300];
    stx_path(p, sizeof p);
    char *s = pl_read_file(p, NULL);
    if (s && !trace_export_parse(&g_stx, s, err, sizeof err)) fprintf(stderr, "c3code-server: trace_export.json: %s\n", err);
    free(s);
}
static void stx_save(void)
{
    char p[1100];
    stx_path(p, sizeof p);
    cJSON *o = trace_export_to_json(&g_stx);
    char *s = cJSON_Print(o);
    pl_write_file(p, s, strlen(s));
    free(s);
    cJSON_Delete(o);
}
static char *stx_unseal(void *ctx, const char *sealed)
{
    (void)ctx;
    if (!strncmp(sealed, "env:", 4)) { const char *v = getenv(sealed + 4); return v && *v ? strdup(v) : NULL; }
    return pl_unprotect(sealed);
}

typedef struct { TraceExportCfg cfg; TraceExportState st; } StxJob;
static void stx_done(void *arg) { StxJob *j = arg; g_stxs = j->st; free(j); g_stx_busy = 0; }
static void stx_worker(void *arg)
{
    StxJob *j = arg;
    char dir[1100];
    snprintf(dir, sizeof dir, "%s/traces", g_data);
    for (int i = 0; i < 20 && trace_export_step(dir, &j->cfg, stx_unseal, NULL, &j->st, pl_now_ms(), 2u << 20); i++) {}
    if (!pl_post_main(stx_done, j)) stx_done(j);
}
static void stx_tick(void)   /* (the main loop) every few seconds, unless a batch is on its way */
{
    static unsigned long long last;
    unsigned long long now = pl_now_ms(), every = getenv("C3CODE_TRACE_EXPORT_MS") ? (unsigned long long)atoi(getenv("C3CODE_TRACE_EXPORT_MS")) : 3000;
    if (g_stx_busy || now - last < every || now < g_stxs.next_ms || !trace_export_any(&g_stx)) return;
    last = now;
    g_stx_busy = 1;
    StxJob *j = malloc(sizeof *j);
    j->cfg = g_stx;
    j->st = g_stxs;
    pl_thread_start(stx_worker, j);
}

static cJSON *stx_dest_json(const TraceDest *d)   /* what's set, the key only as how it's kept */
{
    cJSON *o = cJSON_CreateObject();
    char where[600];
    static const char *const kinds[] = { "off", "langfuse", "langsmith", "collector" };
    trace_dest_describe(d, where, sizeof where);
    cJSON_AddStringToObject(o, "kind", kinds[d->kind >= 0 && d->kind <= 3 ? d->kind : 0]);
    cJSON_AddStringToObject(o, "where", where);
    if (d->region[0]) cJSON_AddStringToObject(o, "region", d->region);
    if (d->url[0]) cJSON_AddStringToObject(o, "url", d->url);
    if (d->public_key[0]) cJSON_AddStringToObject(o, "public_key", d->public_key);
    if (d->project[0]) cJSON_AddStringToObject(o, "project", d->project);
    if (d->headers[0]) cJSON_AddStringToObject(o, "headers", d->headers);
    cJSON_AddStringToObject(o, "key", !d->sealed[0] ? "none" : !strncmp(d->sealed, "env:", 4) ? d->sealed : "sealed");
    return o;
}

/* a destination from a request: {"kind", "region", "url", "public_key", "project", "headers", "key" (sealed here) or
 * "key_env"}; a key not given: the one it had, if it's the same kind. 0: err */
static int stx_from_request(const cJSON *in, const TraceDest *was, TraceDest *d, char *err, size_t cap)
{
    memset(d, 0, sizeof *d);
    const char *k = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "kind"));
    d->kind = !k || !strcmp(k, "off") ? TX_OFF : !strcmp(k, "langfuse") ? TX_LANGFUSE : !strcmp(k, "langsmith") ? TX_LANGSMITH : !strcmp(k, "collector") ? TX_COLLECTOR : -1;
    if (d->kind < 0) { snprintf(err, cap, "kind: off, langfuse, langsmith or collector"); return 0; }
    if (d->kind == TX_OFF) return 1;
    const char *f[] = { "region", "url", "public_key", "project", "headers" };
    char *dst[] = { d->region, d->url, d->public_key, d->project, d->headers };
    size_t cp[] = { sizeof d->region, sizeof d->url, sizeof d->public_key, sizeof d->project, sizeof d->headers };
    for (int i = 0; i < 5; i++) { const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, f[i])); snprintf(dst[i], cp[i], "%s", v ? v : ""); }
    if (d->kind == TX_COLLECTOR) d->region[0] = 0;
    else if (!d->region[0]) snprintf(d->region, sizeof d->region, "%s", d->kind == TX_LANGFUSE ? "eu" : "us");
    size_t n = strlen(d->url);
    while (n && d->url[n - 1] == '/') d->url[--n] = 0;
    const char *key = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "key")), *env = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "key_env"));
    if (env && *env) {
        for (const char *c = env; *c; c++) if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_')) { snprintf(err, cap, "key_env: an environment variable's name (A-Z, 0-9, _)"); return 0; }
        if (!getenv(env)) { snprintf(err, cap, "%s isn't set where c3code-server runs: set it, and start the server again", env); return 0; }
        snprintf(d->sealed, sizeof d->sealed, "env:%s", env);
    } else if (key && *key) {
        char *sealed = pl_protect(key);
        if (!sealed) { snprintf(err, cap, "There's no keyring on this machine (secret-tool and the Secret Service, or the macOS Keychain), so the key can't be kept sealed here; "
                                          "c3code doesn't keep keys plain. Put it in an environment variable where the server starts, and give its name: \"key_env\""); return 0; }
        snprintf(d->sealed, sizeof d->sealed, "%s", sealed);
        free(sealed);
    } else if (was && was->kind == d->kind) snprintf(d->sealed, sizeof d->sealed, "%s", was->sealed);   /* (the key it had) */
    return trace_dest_valid(d, err, cap);
}

static void sk_trace(void *c, const char *json)   /* a turn's span, to the day's file */
{
    (void)c;
    char rel[64], p[1200], dir[1100];
    trace_day_file(pl_wall_ms(), rel, sizeof rel);
    snprintf(dir, sizeof dir, "%s/traces", g_data);
    pl_make_dir(dir);
    snprintf(p, sizeof p, "%s/%s", g_data, rel);
    FILE *f = fopen(p, "a");
    if (!f) return;
    fprintf(f, "%s\n", json);
    fclose(f);
}

/* ---- local models and the privacy policy (work/local_models, roadmap 20b): the endpoints (the owner's, in
 * <data>/local_models.json), a thread on one, the project's .c3code/privacy.json held where an agent starts ---- */
static LocalEndpoints g_local;

static void slocal_load(void)
{
    char p[1100], err[300];
    snprintf(p, sizeof p, "%s/local_models.json", g_data);
    char *s = pl_read_file(p, NULL);
    if (!local_parse(&g_local, s, err, sizeof err)) { local_defaults(&g_local); fprintf(stderr, "c3code-server: local_models.json: %s\n", err); }
    free(s);
}

static void slocal_save(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/local_models.json", g_data);
    cJSON *a = local_to_json(&g_local);
    char *s = cJSON_Print(a);
    pl_write_file(p, s, strlen(s));
    free(s);
    cJSON_Delete(a);
}

/* may it start, and how: 0 it may not (said in the thread) */
static int slocal_plan(HThread *t, const LocalEndpoint **ep, LocalLaunch *ll)
{
    *ep = NULL;
    memset(ll, 0, sizeof *ll);
    PrivacyPolicy pp;
    int pg = privacy_load(t->folder, &pp);
    char why[600];
    if (pg < 0) { snprintf(why, sizeof why, "This project's privacy policy can't be read, so nothing was started: %s", pp.error); add_entry(t, "error", why, 1); return 0; }
    if (!t->local_ep[0] && pg == 1 && pp.local_only && pp.use_ep[0] && local_find(&g_local, pp.use_ep)) {   /* the policy names the local model to use */
        snprintf(t->local_ep, sizeof t->local_ep, "%s", pp.use_ep);
        if (pp.use_model[0]) snprintf(t->model, sizeof t->model, "%s", pp.use_model);
        snprintf(why, sizeof why, "This project's privacy policy keeps it on local models: %s on %s.", t->model[0] ? t->model : "the default model", t->local_ep);
        add_entry(t, "info", why, 1);
    }
    if (t->local_ep[0] && !(*ep = local_find(&g_local, t->local_ep))) {
        snprintf(why, sizeof why, "The local model endpoint \"%s\" isn't set up on this server (POST /api/local/add), so nothing was started.", t->local_ep);
        add_entry(t, "error", why, 1);
        return 0;
    }
    if (!privacy_allows(&pp, t->agent, *ep, why, sizeof why)) { add_entry(t, "error", why, 1); return 0; }
    if (*ep && !local_launch(t->agent, *ep, t->model, ll, why, sizeof why)) { add_entry(t, "error", why, 1); return 0; }
    return 1;
}

static void sk_account_switch(void *c) { ((HThread *)c)->allow_switch = 1; }   /* another account's conversation: sending again goes on with it (roadmap 163; the fix says so) */
static int agent_start(HThread *t)
{
    char args[3000], cmd[6000], errp[1100], err[120];   /* room for the MCP servers, the sandbox, a local model too */
    const LocalEndpoint *lep;
    LocalLaunch ll;
    if (!slocal_plan(t, &lep, &ll)) return 0;
    t->plain_sent = 0;   /* a new agent hasn't had the plain-language rules */
    SandboxPolicy sbp;   /* the project's sandbox policy (work/sandbox_policy): the agent's own sandbox, or none, said plainly */
    SandboxPlan sb = { 0 };
    int sbgot = sandbox_load(t->folder, &sbp);
    t->sandbox = -1;
    if (sbgot < 0) { char m[260]; snprintf(m, sizeof m, ".c3code/sandbox.json can't be used: %s", sbp.error); add_entry(t, "error", m, 1); }
    if (sbgot == 1) {
        sandbox_plan(&sbp, is_codex(t) ? SBA_CODEX : !strcmp(t->agent, "claude") || !t->agent[0] ? SBA_CLAUDE : SBA_OTHER, 0, &sb);
        if (sb.refuse) { add_entry(t, "error", sb.describe, 1); return 0; }   /* strict: not unprotected */
        t->sandbox = sb.level;
    }
    if (is_codex(t)) {   /* engine/agent_cmd: the project's MCP servers as -c overrides, the sandbox, app-server */
        char *mj = smcp(t->folder, NULL, 0);   /* the project's MCP servers, the team packs' too */
        AgentCmd ac = { .mcp_json = mj };   /* (the sandbox and a local model: in its thread's config, roadmap 161) */
        int ok = agent_cmd_codex(&ac, args, sizeof args);
        free(mj);
        if (!ok) { add_entry(t, "error", "Codex's command line would be too long (its MCP servers?), so it wasn't started.", 1); return 0; }
        snprintf(cmd, sizeof cmd, "\"%s\" %s", g_codex, args);
    }
    else if (!strcmp(t->agent, "grok")) snprintf(cmd, sizeof cmd, "\"%s\" --no-auto-update agent stdio", g_grok);
    else if (!strcmp(t->agent, "opencode")) snprintf(cmd, sizeof cmd, "\"%s\" acp", g_opencode);
    else if (!strcmp(t->agent, "cursor")) snprintf(cmd, sizeof cmd, "\"%s\" acp", g_cursor);
    else if (!strcmp(t->agent, "gemini")) snprintf(cmd, sizeof cmd, "\"%s\" --acp", g_gemini);
    else if (!strcmp(t->agent, "qwen")) snprintf(cmd, sizeof cmd, "\"%s\" --acp", g_qwen);
    else if (!strcmp(t->agent, "goose")) snprintf(cmd, sizeof cmd, "\"%s\" acp", g_goose);
    else if (!strcmp(t->agent, "copilot")) snprintf(cmd, sizeof cmd, "\"%s\" --acp", g_copilot);
    else {   /* engine/agent_cmd: as the desktop builds it (the project's MCP servers included) */
        char mcpp[1200], cset[600], cmp[100], cs2[600];
        compact_choice_settings(t->compact, cmp, sizeof cmp);   /* where it compacts (roadmap 86b), with the sandbox's, and Fast (89b) */
        agent_cmd_join_settings(cs2, sizeof cs2, sb.settings, cmp);
        agent_cmd_join_settings(cset, sizeof cset, cs2, fast_claude_settings(t->fast));
        char *probe = smcp(t->folder, mcpp, sizeof mcpp);   /* the project's MCP servers, the team packs' too */
        AgentCmd ac = { .mode = t->mode, .session = t->session[0] ? t->session : NULL, .fork_from = t->fork_from[0] ? t->fork_from : NULL, .fork_at = t->fork_at[0] ? t->fork_at : NULL, .fork_drops = t->fork_drops[0] ? t->fork_drops : NULL, .mcp_path = probe && mcpp[0] ? mcpp : NULL, .sandbox_args = sb.args[0] ? sb.args : NULL, .settings = cset, .add_dirs = t->repos[0] ? t->repos : NULL,   /* (the sandbox's and where it compacts, in its one --settings: roadmap 86; its other repositories, 101) */
                        .model = t->model[0] ? t->model : NULL, .fallback = g_fallback[0] ? g_fallback : NULL, .allow_switch = t->allow_switch };   /* (another model when its fails: roadmap 90b) */
        free(probe);
        if (!agent_cmd_claude(&ac, args, sizeof args)) { add_entry(t, "error", "Claude's command line would be too long, so it wasn't started.", 1); return 0; }
        t->allow_switch = 0;   /* (once: roadmap 163) */
        snprintf(cmd, sizeof cmd, "\"%s\" %s", g_claude, args);
        setenv("CLAUDE_CODE_STARTUP_FAILURE_RESULTS", "1", 1);   /* why it didn't start, said as a result (roadmap 84b) */
        setenv("CLAUDE_CODE_ENABLE_SDK_FILE_CHECKPOINTING", "1", 1);   /* its own checkpoints of the files it changes: a rewind without git puts them back (roadmap 71b) */
    }
    path_of(errp, sizeof errp, t, ".stderr");
    t->gen = (t->gen + 1) & 0xFFFF;
    t->lines_seen = 0;
    TurnSink sink = { .ctx = t, .account_switch = sk_account_switch, .write = sk_write, .session = sk_session, .text = sk_text, .tool = sk_tool, .thought = sk_thought, .tool_error = sk_tool_error,
                      .approval = sk_approval, .approval_gone = sk_approval_gone, .ask = sk_ask, .ask_gone = sk_ask_gone, .mode = sk_mode, .limit = sk_limit, .retry = sk_retry, .said = sk_said, .tasks = sk_tasks, .mcp = sk_mcp, .turn_done = sk_done, .error = sk_error, .step = sk_step, .plan = sk_plan, .notice = sk_notice, .trace = sk_trace, .account = sk_account, .credential = sk_credential, .switched = sk_switched, .mcp_fix = sk_mcp_fix, .task_output = sk_task_output, .context = sk_context, .hooks = sk_hooks, .permissions = sk_perms, .rewind_files = sk_rewind_files, .changes = sk_changes, .goal = sk_goal, .goal_failed = sk_goal_failed, .agent_turn = sk_agent_turn, .claude_models = sk_claude_models, .turn_ids = sk_turn_ids, .rewind_result = sk_rewind_result, .ext_import = sk_ext_import, .skill_set = sk_skill_set, .steer_failed = sk_steer_failed, .fill = sk_fill, .side = sk_side, .cwd = sk_cwd, .steer_state = sk_steer_state, .fast_state = sk_fast_state, .git = sk_git };
    side_end(t);   /* (a question on the side: the new session starts with none before it, roadmap 87b) */
    turn_free(&t->tn);
    t->mcp_trouble = 0;   /* a new session: its MCP servers say again how they started (roadmap 45b) */
    t->nmcp_bad = 0; t->mcp_link_srv[0] = t->mcp_link[0] = 0;
    turn_init(&t->tn, is_codex(t) ? TK_CODEX : is_acp(t) ? TK_ACP : TK_CLAUDE, t->folder, t->mode, t->session, !strcmp(t->agent, "cursor") ? "cursor_login" : NULL, sink);
    char *mcp = smcp(t->folder, NULL, 0);   /* the project's MCP servers (.mcp.json at the repository's top, as the desktop reads it), the team packs' too */
    char ntop[1024];
    int cx_ro = !strcmp(t->mode, "read-only") || !strcmp(t->mode, "plan");   /* Codex: the sandbox policy's sandbox (not over a read-only mode) and network, a local model, in its thread (roadmap 161) */
    char *cxe = is_codex(t) ? codex_extra_join(sbgot == 1 ? sb.cx_config : NULL, ll.cx_config) : NULL;
    TurnOpts topts = { .cx_extra = cxe, .sandbox = is_codex(t) && sbgot == 1 && sb.cx_sandbox[0] && !cx_ro ? sb.cx_sandbox : NULL, .model = is_codex(t) && ll.cx_model[0] ? ll.cx_model : NULL,
                       .name = agent_name(t), .mcp_json = mcp, .add_dirs = is_codex(t) && t->repos[0] ? t->repos : NULL,   /* (Codex: its writable roots and skills' folders, roadmap 101) */ .agent_changes = !git_toplevel(t->folder, ntop, sizeof ntop),   /* (no git: its changes from itself, roadmap 76b) */ .fork_from = !t->session[0] && t->fork_from[0] ? t->fork_from : NULL,   /* (a rewind the agent remembers, roadmap 67b) */
                       .fork_at = t->fork_at[0] ? t->fork_at : NULL, .revert_before = t->fork_revert[0] ? t->fork_revert : NULL,
                       .codex_plan = is_codex(t) && !strcmp(t->mode, "plan"),   /* (Codex's Plan mode, roadmap 80b) */
                       .fast = !strcmp(t->agent, "claude") || is_codex(t) ? t->fast : FAST_AGENT,   /* (Codex: its tier with each turn, roadmap 89b) */
                       .fallback_hint = !strcmp(t->agent, "claude") && !g_fallback[0] ? "Its model failed. Another model can take a turn whose model fails: \"If the model fails\" beside the model on the remote page, or \"Another model when Claude's fails\" in c3 tui's Ctrl+K." : NULL };   /* (roadmap 90b) */   /* (Codex: its tier with each turn, roadmap 89b) */
    turn_set_options(&t->tn, &topts);
    free(cxe);
    turn_seed_uuid(&t->tn, t->cl_uuid);
    turn_session_model(&t->tn, t->model, "");   /* what it starts with: a switch in place is from it (roadmap 55b) */
    turn_session_mode(&t->tn, t->mode);   /* (roadmap 57b) */
    free(mcp);
    turn_trace_on(&t->tn, g_trace_on, g_trace_content, t->agent, t->uid, t->folder, C3_VERSION, g_hostname);
    char *saved[8] = { 0 };   /* a local model's environment: set for the agent as it starts, then as it was */
    for (int i = 0; i < ll.nenv; i++) { const char *o = getenv(ll.name[i]); saved[i] = o ? strdup(o) : NULL; setenv(ll.name[i], ll.value[i], 1); }
    t->proc = pl_proc_start(cmd, t->folder, errp, on_agent_line, on_agent_done, (void *)(((long)t->id << 16) | t->gen), err, sizeof err);
    for (int i = 0; i < ll.nenv; i++) { if (saved[i]) setenv(ll.name[i], saved[i], 1); else unsetenv(ll.name[i]); free(saved[i]); }
    if (lep && t->proc) {
        char m[600];
        snprintf(m, sizeof m, "On a local model: %s on %s (%s)%s.", t->model[0] ? t->model : "its default model", lep->name, lep->url,
                 local_host_private(lep->url, NULL) ? ": the conversation stays on your network" : "");
        add_entry(t, "info", m, 1);
    }
    if (!t->proc) { char m[1400]; snprintf(m, sizeof m, "Couldn't start %s (%s): is it installed? (%.900s)", agent_name(t), err, cmd); add_entry(t, "error", m, 1); return 0; }
    turn_opened(&t->tn);
    if (sbgot == 1) add_entry(t, "info", sb.describe, 1);   /* what protects this session */
    return 1;
}

static const char *splain_folder(const HThread *t) { return t->wt_main[0] ? t->wt_main : t->folder; }
static int splain_project(const HThread *t) { int l = PL_OFF; char err[200]; plain_project_load(splain_folder(t), &l, err, sizeof err); return l; }
static int splain_level(const HThread *t)   /* the level it's at: its own, else its project's; c3code's helpers none */
{
    if (t->judge_of || t->team_planner || t->team_judge || t->tighten_of) return PL_OFF;
    return plain_level_for(t->plain_own ? t->plain_own - 1 : PL_INHERIT, splain_project(t));
}

static int thread_send(HThread *t, const char *shown)
{
    if (t->setup_running) {   /* its worktree's setup first (roadmap 135): the message waits for it */
        if (t->nsetup_msg < 4) t->setup_msg[t->nsetup_msg++] = strdup(shown);
        return 1;
    }
    char bref[300];
    if (tb_refuses(&t->budget, t->cost, bref, sizeof bref)) { add_entry(t, "error", bref, 1); t->ev_known = 0; return 0; }   /* its spending limit reached (roadmap 108): nothing more is sent until it's raised */
    t->declined = 0;
    t->fix_entry = 0;   /* (you moved on: roadmap 109) */
    t->nnext = 0; t->next_gen++;   /* (and what to do next, roadmap 111) */
    add_entry(t, "user", shown, 1);
    char top[1024], commit[48];   /* the files as they were when this turn started: what a rewind goes back to */
    if (git_toplevel(t->folder, top, sizeof top) && git_checkpoint(t->folder, commit)) { add_entry(t, "checkpoint", commit, 1); snprintf(t->turn_ckpt, sizeof t->turn_ckpt, "%s", commit); }
    else t->turn_ckpt[0] = 0;
    char *with_carry = NULL;   /* a rewound thread: the earlier conversation goes with this message (the transcript shows yours) */
    if (t->carry) {
        size_t L = strlen(t->carry) + strlen(shown) + 4;
        with_carry = malloc(L);
        snprintf(with_carry, L, "%s\n\n%s", t->carry, shown);
        free(t->carry);
        t->carry = NULL;
    }
    const char *text = with_carry ? with_carry : shown;
    if (t->fork_from[0] && t->rw_carry && !t->rw_msg) t->rw_msg = strdup(shown);   /* a rewind's fork: the message, kept, in case it starts afresh (roadmap 67b) */
    if (!t->title[0]) { snprintf(t->title, sizeof t->title, "%.80s", shown); for (char *c = t->title; *c; c++) if (*c == '\n') *c = ' '; }
    if (t->repos_restart && t->proc && !t->tn.busy) { pl_proc_kill(t->proc); pl_proc_finish(t->proc, 2000); t->proc = NULL; turn_closed(&t->tn); }   /* its other repositories changed: it resumes with them (roadmap 101) */
    if (!t->proc || !t->tn.busy) t->repos_restart = 0;
    if (!t->proc && !agent_start(t)) { free(with_carry); return 0; }
    char *with_repos = NULL;   /* another agent: told them, with the first message after they're set (roadmap 101) */
    if (t->repos[0] && !t->repos_told && !repos_need_restart(t->agent) && (with_repos = repos_first_note(t->repos, text))) text = with_repos;
    char *with_plain = NULL;   /* the plain-language mode: its rules (or a reminder) before it; not for c3code's helpers, whose answers it reads */
    int plain = splain_level(t);
    if (plain > PL_OFF) { with_plain = plain_wrap(plain, t->plain_sent != plain + 1, text); text = with_plain; }
    if (!t->tn.busy) srp_reset(t);   /* a new turn: its steps from here (roadmap 138; a message sent while it works is the same turn's) */
    int ok = turn_send(&t->tn, text);   /* now, or when the session is ready (engine/turn) */
    if (ok && plain > PL_OFF) t->plain_sent = plain + 1;
    if (ok && with_repos) t->repos_told = 1;
    save_index();
    free(with_carry);
    free(with_repos);
    free(with_plain);
    return ok;
}

static void thread_stop(HThread *t) { if (t->proc) turn_stop(&t->tn); }

static HThread *thread_new(const char *folder, const char *mode, const char *agent)
{
    static const char *known[] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot", NULL };
    int ok = !agent || !*agent;
    for (int k = 0; known[k] && !ok; k++) ok = !strcmp(agent, known[k]);
    if (!ok) return NULL;
    struct stat st;
    if (g_nt == 512 || !folder || stat(folder, &st) || !S_ISDIR(st.st_mode)) return NULL;
    HThread *t = calloc(1, sizeof *t);
    t->id = g_next_id++;
    unsigned char r[6];
    pl_random(r, sizeof r);
    snprintf(t->uid, sizeof t->uid, "s%lld%02x%02x%02x", (long long)time(NULL), r[0], r[1], r[2]);
    snprintf(t->folder, sizeof t->folder, "%s", folder);
    snprintf(t->agent, sizeof t->agent, "%s", agent && *agent ? agent : "claude");
    snprintf(t->mode, sizeof t->mode, "%s", mode && *mode ? mode : is_codex(t) ? "on-request" : "acceptEdits");
    snprintf(t->owner, sizeof t->owner, "%s", g_actor[0] ? g_actor : g_owner_name);   /* whoever started it */
    t->updated = (long long)time(NULL);
    g_t[g_nt++] = t;
    save_index();
    return t;
}

/* ---- handoffs (work/handoff_core, roadmap 17): a helper reads the thread and writes the four parts; c3code adds the
 * links (the thread, on this server, and its commits) and keeps it ---- */

static int shandoff_visible(const SHandoff *h)   /* the admin; its author; who it's for; who can see its thread */
{
    if (g_admin || !strcasecmp(h->author, g_actor) || (h->recipient[0] && !strcasecmp(h->recipient, g_actor))) return 1;
    const HThread *t = by_uid(h->thread_uid);
    return t && share_visible(t->share, is_owner(t), g_admin);
}

static cJSON *shandoffs_json(int for_people)   /* for_people: the ones the asker may see, newest first; else all, to save */
{
    cJSON *a = cJSON_CreateArray();
    for (int i = for_people ? g_nho - 1 : 0; for_people ? i >= 0 : i < g_nho; i += for_people ? -1 : 1) {
        const SHandoff *h = &g_ho[i];
        if (for_people && !shandoff_visible(h)) continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", h->id);
        cJSON_AddStringToObject(o, "title", h->title);
        cJSON_AddStringToObject(o, "author", h->author);
        cJSON_AddStringToObject(o, "for", h->recipient);
        cJSON_AddNumberToObject(o, "made", (double)h->made);
        if (for_people) { const HThread *t = by_uid(h->thread_uid); if (t) cJSON_AddNumberToObject(o, "thread", t->id); }
        else { cJSON_AddStringToObject(o, "file", h->file); if (h->thread_uid[0]) cJSON_AddStringToObject(o, "thread_uid", h->thread_uid); }
        cJSON_AddItemToArray(a, o);
    }
    return a;
}

static SHandoff *shandoff_keep(const Handoff *hd, const char *md, const HThread *t)   /* into <data>/handoffs, and the index */
{
    if (g_nho >= MAX_HANDOFFS) memmove(g_ho, g_ho + 1, sizeof g_ho[0] * --g_nho);   /* the oldest makes room (its file stays) */
    SHandoff *h = &g_ho[g_nho];
    memset(h, 0, sizeof *h);
    h->id = g_next_ho++;
    snprintf(h->title, sizeof h->title, "%s", hd->title);
    snprintf(h->author, sizeof h->author, "%s", hd->author);
    snprintf(h->recipient, sizeof h->recipient, "%s", hd->recipient);
    if (t) snprintf(h->thread_uid, sizeof h->thread_uid, "%s", t->uid);
    h->made = (long long)time(NULL);
    char name[160], dir[1100], p[1400];
    handoff_file_name(hd, name, sizeof name);
    snprintf(h->file, sizeof h->file, "%d-%s", h->id, name);
    snprintf(dir, sizeof dir, "%s/handoffs", g_data);
    pl_make_dir(dir);
    snprintf(p, sizeof p, "%s/%s", dir, h->file);
    if (!pl_write_file(p, md, strlen(md))) return NULL;
    g_nho++;
    save_index();
    return h;
}

static char *last_reply(const HThread *t)   /* what the agent said in the last turn (a new string) */
{
    size_t cap = 1, len = 0;
    int from = 0;
    for (int i = t->ne - 1; i >= 0; i--) if (!strcmp(t->e[i].role, "user")) { from = i; break; }
    for (int i = from; i < t->ne; i++) if (!strcmp(t->e[i].role, "assistant")) cap += strlen(t->e[i].text) + 1;
    char *r = malloc(cap);
    r[0] = 0;
    for (int i = from; i < t->ne; i++) if (!strcmp(t->e[i].role, "assistant")) len += (size_t)snprintf(r + len, cap - len, "%s\n", t->e[i].text);
    return r;
}

static void shandoff_fill(Handoff *h, const HThread *t, const char *author, const char *recipient, const char *host)
{
    char date[16];
    time_t now = time(NULL);
    strftime(date, sizeof date, "%Y-%m-%d", localtime(&now));
    handoff_init(h, t->title, author, recipient, date, t->wt_main[0] ? t->wt_main : t->folder);
    char link[300] = "";
    if (host && *host) snprintf(link, sizeof link, "http://%.200s/?t=%d", host, t->id);   /* on this server (your token goes after it) */
    handoff_add_thread(h, t->id, t->title, t->wt_branch, link);
    const HThread *rel = t->related ? by_id(t->related) : NULL;   /* the earlier thread it went on from */
    if (rel) { if (host && *host) snprintf(link, sizeof link, "http://%.200s/?t=%d", host, rel->id); handoff_add_thread(h, rel->id, rel->title, rel->wt_branch, link); }
    long long made = 0;
    if (sscanf(t->uid, "s%10lld", &made) != 1) made = 0;   /* its uid starts with when it was made (then 6 hex digits) */
    handoff_commits(h, t->folder, t->wt_base, made);
}

static char g_ho_host[128];   /* how the last asker reached the server: the handoff's links */

static void shandoff_done(HThread *sc)   /* the writer answered: the handoff, kept, and said in the thread */
{
    HThread *t = by_id(sc->handoff_of);
    sc->handoff_of = 0;
    if (!t) return;
    char *rep = last_reply(sc);
    Handoff h;
    shandoff_fill(&h, t, sc->handoff_by, sc->handoff_for, g_ho_host);
    char *md = handoff_compose(&h, rep);
    SHandoff *k = shandoff_keep(&h, md, t);
    char m[400];
    if (!k) snprintf(m, sizeof m, "The handoff couldn't be saved (in %.300s/handoffs).", g_data);
    else if (h.recipient[0]) snprintf(m, sizeof m, "\xF0\x9F\x93\x9D %s wrote a handoff for %s: \"%s\" (handoff %d, in Handoffs).", h.author, h.recipient, h.title, k->id);
    else snprintf(m, sizeof m, "\xF0\x9F\x93\x9D %s wrote a handoff: \"%s\" (handoff %d, in Handoffs).", h.author, h.title, k->id);
    add_entry(t, "info", m, 1);
    t->ev_known = 0;
    free(md);
    free(rep);
}

static void stighten_done(HThread *sc)   /* its answer: the request tightened or sharpened, for the thread's composer (GET /api/plain/tighten, /api/sharpen) */
{
    HThread *t = by_id(sc->tighten_of);
    sc->tighten_of = -1;   /* (a helper still, until it goes) */
    if (!t) return;
    char *rep = last_reply(sc);
    free(t->tightened);
    t->tightened = NULL;
    if (rep) sharpen_brief_clean(rep);
    if (rep && *rep) {
        t->tightened = rep;
        t->tighten_state = 2;
    } else { free(rep); t->tighten_state = 3; }
    t->ev_known = 0;
}

static int stighten_start(HThread *t, const char *text, int brief, char *err, size_t cap)   /* brief: 1 the sharpener's brief (roadmap 112), 2 project notes (text: the whole request, roadmap 118), 0 plain language */
{
    if (t->tighten_state == 1) { snprintf(err, cap, t->tighten_brief == 2 ? "It's looking for project notes already" : t->tighten_brief ? "It's sharpening a request already" : "It's tightening a request already"); return 0; }
    if (!text || strlen(text) < 8) { snprintf(err, cap, "Type a request first (text)"); return 0; }
    PrivacyPolicy pp;
    int local_only = privacy_load(t->folder, &pp) == 1 && pp.local_only;
    const char *ag = sexe_found(g_claude) && !t->local_ep[0] && !local_only ? "claude" : t->agent;   /* Claude rewrites, read-only, when it's here (as it plans); a thread on a local model, on it */
    HThread *sc = thread_new(t->folder, !strcmp(ag, "claude") ? "plan" : NULL, ag);
    if (!sc) { snprintf(err, cap, "couldn't start the helper"); return 0; }
    sc->judge_of = -1;   /* a helper: not listed, not saved */
    sc->tighten_of = t->id;
    if (!strcmp(ag, t->agent)) { snprintf(sc->model, sizeof sc->model, "%s", t->model); snprintf(sc->local_ep, sizeof sc->local_ep, "%s", t->local_ep); }   /* (on its thread's model) */
    snprintf(sc->title, sizeof sc->title, brief == 2 ? "Project notes for thread %d" : brief ? "Sharpening for thread %d" : "Tightening for thread %d", t->id);
    int l = splain_level(t);
    char *pr = brief == 2 ? strdup(text) : brief ? sharpen_brief_prompt(text) : plain_tighten_prompt(l > PL_OFF ? l : PL_STANDARD, text);
    int ok = pr && thread_send(sc, pr);
    free(pr);
    if (!ok) { sc->tighten_of = 0; snprintf(err, cap, "couldn't reach the agent"); return 0; }
    free(t->tightened);
    t->tightened = NULL;
    t->tighten_state = 1;
    t->tighten_brief = brief;
    return 1;
}

/* ---- the plain-language checker (roadmap 26b): after each turn in the mode, its reply's score; the worst sentences
 * back to the agent (the owner's setting, <data>/plain.json: off unless turned on; standard or strict; at most twice a
 * request); a dictionary the owner provides ---- */
static int g_ste_handback;
static char g_ste_dict_path[1024];
static SteDict g_ste_dict;
#define STE_HANDBACKS 2

static void ste_settings_load(void)
{
    char p[1100], err[300];
    snprintf(p, sizeof p, "%s/plain.json", g_data);
    char *s = pl_read_file(p, NULL);
    cJSON *o = s ? cJSON_Parse(s) : NULL;
    free(s);
    g_ste_handback = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "handback"));
    const char *d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "dictionary"));
    ste_dict_free(&g_ste_dict);
    g_ste_dict_path[0] = 0;
    if (d && *d) { if (ste_dict_load(&g_ste_dict, d, err, sizeof err)) snprintf(g_ste_dict_path, sizeof g_ste_dict_path, "%s", d); else fprintf(stderr, "c3code-server: plain.json: %s\n", err); }
    cJSON_Delete(o);
}
static void ste_settings_save(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/plain.json", g_data);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "handback", g_ste_handback);
    if (g_ste_dict_path[0]) cJSON_AddStringToObject(o, "dictionary", g_ste_dict_path);
    char *s = cJSON_Print(o);
    pl_write_file(p, s, strlen(s));
    free(s);
    cJSON_Delete(o);
}

static int sloop_running_on(const HThread *t)
{
    for (int i = 0; i < 16; i++) if (g_loops[i].used && g_loops[i].tid == t->id && g_loops[i].core.state == LCS_RUNNING) return 1;
    return 0;
}

typedef struct { int id; char *msg; } SteBack;
static void ste_send_back(void *arg)   /* (after the turn's end has run its course) */
{
    SteBack *b = arg;
    HThread *t = by_id(b->id);
    if (t && !t->tn.busy) {
        add_entry(t, "info", "The checker handed the worst sentences back to the agent to rewrite.", 1);
        thread_send(t, b->msg);
    }
    free(b->msg);
    free(b);
}

static void ste_after_turn(HThread *t, int failed)   /* (sk_done) */
{
    if (!t->ste_handback_sent) t->ste_handbacks = 0;   /* this turn answered a request of yours */
    t->ste_handback_sent = 0;
    int l = splain_level(t);
    if (failed || l <= PL_OFF || t->race_id || sloop_running_on(t)) return;
    char *text = last_reply(t);
    if (!text) return;
    SteReport r;
    ste_check(text, l, g_ste_dict.n ? &g_ste_dict : NULL, &r);
    int marked = 0;
    for (int i = 0; i < r.ns; i++) marked += r.s[i].nmarks > 0;
    t->ste_score = r.score;
    t->ste_total = r.ns;
    t->ste_marked = marked;
    char *back = g_ste_handback && l >= PL_STANDARD && t->ste_handbacks < STE_HANDBACKS ? ste_handback(text, &r, 3) : NULL;
    if (back) {
        t->ste_handbacks++;
        t->ste_handback_sent = 1;
        SteBack *b = malloc(sizeof *b);
        b->id = t->id;
        b->msg = back;
        if (!pl_post_main(ste_send_back, b)) ste_send_back(b);
    }
    ste_report_free(&r);
    free(text);
}

/* ---- does plain language help? (roadmap 27b): one task twice on the thread's agent, in two worktrees, the mode off and
 * on; when both have settled, work/plain_trial's report (GET /api/plain/trial) ---- */
#define STRIALS 8
typedef struct { int used, id, base_tid, tid[2], level, quiet, reported, held; char *task, *report; } STrial;   /* held: interrupted by a restart, for you to go on with */
static STrial g_strials[STRIALS];
static int g_strial_seq;

static void strial_side(HThread *t, int level, PtSide *s)   /* what c3code measures of one side */
{
    memset(s, 0, sizeof *s);
    s->level = level;
    for (int i = 0; i < t->ne; i++) if (!strcmp(t->e[i].role, "user")) s->turns++;
    s->cost = t->cost;
    s->has_cost = t->cost > 0;
    s->done = t->done_state == 1 ? 1 : t->done_state == 2 ? 0 : -1;
    s->done_rounds = t->done_rounds;
    int code;
    const char *base = t->wt_base[0] ? t->wt_base : "HEAD";
    char *o = git_run(t->folder, NULL, &code, "diff --shortstat %s", base), *u = git_run(t->folder, NULL, &code, "ls-files --others --exclude-standard");
    race_stats_parse(o, u, &s->files, &s->add, &s->del);
    free(o);
    char *ns = git_run(t->folder, NULL, &code, "diff --name-status %s", base);
    for (char *line = ns; line && *line; ) {   /* the risk rules, a file at a time */
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        char *tab = strchr(line, '\t');
        if (tab && !strchr(tab + 1, '"')) {
            char *d = line[0] == 'D' ? NULL : git_run(t->folder, NULL, &code, "diff %s -- \"%s\"", base, tab + 1);
            for (int f = risk_flags(tab + 1, d, line[0] == 'D', NULL, 0); f; f &= f - 1) s->risks++;
            free(d);
        }
        line = nl ? nl + 1 : NULL;
    }
    free(ns);
    for (char *line = u; line && *line; ) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        if (*line) for (int f = risk_flags(line, NULL, 0, NULL, 0); f; f &= f - 1) s->risks++;
        line = nl ? nl + 1 : NULL;
    }
    free(u);
    char *text = last_reply(t);
    if (text) {
        SteReport r;
        ste_check(text, level > PL_OFF ? level : PL_STANDARD, g_ste_dict.n ? &g_ste_dict : NULL, &r);
        s->score = r.score;
        s->sentences = r.ns;
        for (int i = 0; i < r.ns; i++) { s->marked += r.s[i].nmarks > 0; s->words += r.s[i].words; }
        ste_report_free(&r);
        free(text);
    }
}

static void strial_report(STrial *T)
{
    HThread *a = by_id(T->tid[0]), *b = by_id(T->tid[1]), *base = by_id(T->base_tid);
    if (!a || !b) { T->reported = 1; free(T->report); T->report = strdup("A side of the trial is gone: there's nothing to compare."); return; }
    PtSide off, on;
    strial_side(a, T->level, &off);
    strial_side(b, T->level, &on);
    off.level = PL_OFF;
    on.level = T->level;
    free(T->report);
    T->report = plain_trial_report(T->task, &off, &on);
    T->reported = 1;
    if (base) { char m[200]; snprintf(m, sizeof m, "Plain trial %d: the report is ready (GET /api/plain/trial, or Plain language: the trial's report).", T->id); add_entry(base, "info", m, 1); base->ev_known = 0; }
    T->held = 0;
    save_index();
}

static cJSON *strials_save(void)
{
    cJSON *a = cJSON_CreateArray();
    for (int i = 0; i < STRIALS; i++) {
        const STrial *T = &g_strials[i];
        if (!T->used) continue;
        const HThread *b = by_id(T->base_tid), *x = by_id(T->tid[0]), *y = by_id(T->tid[1]);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", T->id);
        cJSON_AddStringToObject(o, "base", b ? b->uid : "");
        cJSON_AddStringToObject(o, "off", x ? x->uid : "");
        cJSON_AddStringToObject(o, "on", y ? y->uid : "");
        cJSON_AddStringToObject(o, "level", plain_level_name(T->level));
        cJSON_AddStringToObject(o, "task", T->task ? T->task : "");
        if (T->reported) cJSON_AddBoolToObject(o, "reported", 1);
        if (T->report) cJSON_AddStringToObject(o, "report", T->report);
        cJSON_AddItemToArray(a, o);
    }
    return a;
}

static void strials_load(const cJSON *a)   /* back: a report kept; one not yet made is held (its sides were cut off) */
{
    const cJSON *o;
    cJSON_ArrayForEach(o, a) {
        STrial *T = NULL;
        for (int i = 0; i < STRIALS && !T; i++) if (!g_strials[i].used) T = &g_strials[i];
        int id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "id"));
        if (!T || id <= 0) continue;
        memset(T, 0, sizeof *T);
        HThread *b = by_uid(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "base"))), *x = by_uid(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "off"))),
                *y = by_uid(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "on")));
        T->used = 1; T->id = id;
        if (id > g_strial_seq) g_strial_seq = id;
        T->base_tid = b ? b->id : 0; T->tid[0] = x ? x->id : 0; T->tid[1] = y ? y->id : 0;
        int l = plain_level_parse(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "level")));
        T->level = l > PL_OFF ? l : PL_STANDARD;
        const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "task"));
        T->task = strdup(v ? v : "");
        v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "report"));
        T->report = v ? strdup(v) : NULL;
        T->reported = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "reported"));
        if (x) x->plain_trial = id;
        if (y) y->plain_trial = id;
        if (!T->reported) {
            T->held = 1;
            if (b) {
                char m[400];
                snprintf(m, sizeof m, "Plain trial %d was under way when the server stopped: it's held. Go on (both sides are told to carry on, and the report comes when they've settled), "
                                      "or have the report as things stand (Plain language: the trial's report).", id);
                add_entry(b, "info", m, 1);
            }
        }
    }
}


static int strial_settled(const HThread *t) { return t && !t->tn.busy && t->ne && !t->done_running && !t->done_sending && !t->ste_handback_sent; }
/* ---- Claude Code's sign-in (roadmap 32): `claude auth status` at start and once a day; from a week before it ends,
 * said in /api/me (as "notice") and /api/agent_health, so c3 tui and the remote page say it, and on the server's stderr ---- */
static AhAuth g_auth;
static int g_auth_read, g_auth_busy, g_auth_said = -1;
static time_t g_auth_checked;
static void sauth_changed(void)   /* said on stderr once per change */
{
    char msg[400];
    int st = agent_auth_state(&g_auth, (long long)time(NULL), msg, sizeof msg);
    if (st != g_auth_said && msg[0]) fprintf(stderr, "c3code-server: %s\n", msg);
    g_auth_said = st;
}
static void sauth_deliver(void *arg)
{
    char *out = arg;
    AhAuth was = g_auth;
    g_auth_read = agent_auth_parse(out, &g_auth);
    if (g_auth_read && !g_auth.expires && was.expires && g_auth.logged_in > 0) g_auth.expires = was.expires;   /* (a date its turns gave stays: roadmap 53b) */
    sauth_changed();
    g_auth_busy = 0;
    free(out);
}
static void sk_credential(void *c, long long expires, int signed_out)   /* Claude Code's turns say when its sign-in ends, or that it's signed out (roadmap 53b) */
{
    (void)c;
    if (signed_out) { g_auth.logged_in = 0; g_auth_read = 1; }
    else if (expires) { g_auth.logged_in = 1; g_auth.expires = expires; g_auth_read = 1; }
    else if (g_auth_read && g_auth.logged_in == 0) g_auth.logged_in = 1;   /* it answered: signed in again */
    else return;
    sauth_changed();
}
static void sauth_worker(void *arg)
{
    (void)arg;
    char cmd[1200];
    int code = 0;
    snprintf(cmd, sizeof cmd, "\"%s\" auth status", g_claude);
    char *o = pl_run(cmd, NULL, NULL, 16384, 20000, &code);
    if (!pl_post_main(sauth_deliver, o ? o : calloc(1, 1))) free(o);
}
static void sauth_check(void)
{
    if (g_auth_busy || !g_claude[0]) return;
    g_auth_busy = 1;
    g_auth_checked = time(NULL);
    pl_thread_start(sauth_worker, NULL);
}
static int sauth_notice(char *msg, size_t cap)   /* AH_*, and what to say (now) */
{
    if (cap) msg[0] = 0;
    return g_auth_read ? agent_auth_state(&g_auth, (long long)time(NULL), msg, cap) : AH_UNKNOWN;
}
static cJSON *sauth_json(void)
{
    static const char *k[] = { "unknown", "fine", "soon", "ended", "signed_out" };
    char msg[400];
    int st = sauth_notice(msg, sizeof msg);
    cJSON *o = cJSON_CreateObject(), *c = cJSON_AddObjectToObject(o, "claude");
    cJSON_AddStringToObject(c, "state", k[st]);
    cJSON_AddStringToObject(c, "message", msg);
    cJSON_AddNumberToObject(c, "expires", (double)g_auth.expires);
    cJSON_AddNumberToObject(o, "checked", (double)g_auth_checked);
    return o;
}

/* ---- signing an agent in (roadmap 52b): the agents run here, where no browser opens. Claude Code: its manual link, whose
 * page shows a code to paste back (POST /api/signin/code); Codex: its device code, typed at its page. GET /api/signin says
 * where it's at, so the remote page and c3 tui show the link and the code; ten minutes at most ---- */
static SignIn g_ssi;
static PlProc *g_ssi_proc;
static int g_ssi_agent = -1, g_ssi_gen, g_ssi_state;   /* 0 Claude Code, 1 Codex; state: 0 none, 1 starting, 2 waiting for you, 3 done, 4 failed */
static time_t g_ssi_started;
typedef struct { int gen; char *line; } SsiLine;
static void ssi_write(void) { if (g_ssi_proc && g_ssi.out[0]) pl_proc_write(g_ssi_proc, g_ssi.out, strlen(g_ssi.out)); }
static void ssi_event(int ev)
{
    ssi_write();
    if (ev == SI_URL) g_ssi_state = 2;
    else if (ev == SI_DONE || ev == SI_FAILED) {
        g_ssi_state = ev == SI_DONE ? 3 : 4;
        fprintf(stderr, "c3code-server: %s\n", g_ssi.words);
        if (g_ssi_proc) { pl_proc_kill(g_ssi_proc); pl_proc_finish(g_ssi_proc, 2000); g_ssi_proc = NULL; }
        g_ssi_gen++;
        if (g_ssi_agent == 0) sauth_check();   /* its sign-in's state, now */
    }
}
static void ssi_line_main(void *arg)
{
    SsiLine *l = arg;
    if (l->gen == g_ssi_gen && g_ssi_state && g_ssi_state < 3) ssi_event(si_line(&g_ssi, l->line));
    free(l->line);
    free(l);
}
static void ssi_on_line(void *ctx, const char *line)
{
    SsiLine *l = malloc(sizeof *l);
    l->gen = (int)(intptr_t)ctx;
    l->line = strdup(line);
    if (!pl_post_main(ssi_line_main, l)) { free(l->line); free(l); }
}
static void ssi_end_main(void *arg) { if ((int)(intptr_t)arg == g_ssi_gen && g_ssi_state && g_ssi_state < 3) ssi_event(si_gave_up(&g_ssi, 0)); }
static void ssi_on_done(void *ctx) { pl_post_main(ssi_end_main, ctx); }
static void ssi_tick(void)   /* (the main loop) ten minutes at most */
{
    long most = getenv("C3CODE_SIGNIN_MS") ? atol(getenv("C3CODE_SIGNIN_MS")) / 1000 : 600;
    if (g_ssi_state && g_ssi_state < 3 && time(NULL) - g_ssi_started > most) ssi_event(si_gave_up(&g_ssi, 1));
}
static int ssi_start(int agent, char *err, size_t cap)
{
    if (g_ssi_state && g_ssi_state < 3) return 1;   /* one at a time: the one under way */
    char cmd[1200];
    if (agent == 0) snprintf(cmd, sizeof cmd, "\"%s\" -p --input-format stream-json --output-format stream-json --verbose", g_claude);
    else snprintf(cmd, sizeof cmd, "\"%s\" app-server", g_codex);
    g_ssi_gen++;
    si_start_remote(&g_ssi, agent == 1, C3_VERSION);
    g_ssi_proc = pl_proc_start(cmd, NULL, NULL, ssi_on_line, ssi_on_done, (void *)(intptr_t)g_ssi_gen, err, cap);
    if (!g_ssi_proc) return 0;
    g_ssi_agent = agent;
    g_ssi_state = 1;
    g_ssi_started = time(NULL);
    ssi_write();
    return 1;
}
/* ---- how much of each plan is used (roadmap 58b): Claude Code and Codex asked, each in a short process of its own ---- */
static PlanAsk g_sp[2];
static PlProc *g_sp_proc[2];
static int g_sp_state[2], g_sp_gen[2];   /* 0 not asked, 1 asking, 2 said, 3 couldn't say */
static time_t g_sp_at[2];
typedef struct { int k, gen; char *line; } SpLine;
static void sp_end(int k, int st)
{
    g_sp_state[k] = st;
    g_sp_at[k] = time(NULL);
    if (g_sp_proc[k]) { pl_proc_kill(g_sp_proc[k]); pl_proc_finish(g_sp_proc[k], 2000); g_sp_proc[k] = NULL; }
    g_sp_gen[k]++;
}
static void sp_line_main(void *arg)
{
    SpLine *l = arg;
    int k = l->k;
    if (l->gen == g_sp_gen[k] && g_sp_state[k] == 1) {
        int r = pu_line(&g_sp[k], l->line);
        if (g_sp[k].out[0] && g_sp_proc[k]) pl_proc_write(g_sp_proc[k], g_sp[k].out, strlen(g_sp[k].out));
        if (r != PU_NONE) sp_end(k, r == PU_DONE ? 2 : 3);
    }
    free(l->line);
    free(l);
}
static void sp_on_line(void *ctx, const char *line)
{
    SpLine *l = malloc(sizeof *l);
    if (!l) return;
    l->k = (int)((intptr_t)ctx >> 16); l->gen = (int)((intptr_t)ctx & 0xFFFF); l->line = strdup(line);
    if (!pl_post_main(sp_line_main, l)) { free(l->line); free(l); }
}
static void sp_end_main(void *arg) { int k = (int)((intptr_t)arg >> 16), gen = (int)((intptr_t)arg & 0xFFFF); if (gen == g_sp_gen[k] && g_sp_state[k] == 1) { snprintf(g_sp[k].words, sizeof g_sp[k].words, "%s stopped before it said how much of your plan is used.", k ? "Codex" : "Claude Code"); sp_end(k, 3); } }
static void sp_on_done(void *ctx) { pl_post_main(sp_end_main, ctx); }
static void sp_ask(void)   /* both, unless they're being asked or said so in the last minute */
{
    for (int k = 0; k < 2; k++) {
        if (g_sp_state[k] == 1 || (g_sp_state[k] >= 2 && time(NULL) - g_sp_at[k] < 60)) continue;
        char cmd[1200], err[300];
        if (k == 0) snprintf(cmd, sizeof cmd, "\"%s\" -p --input-format stream-json --output-format stream-json --verbose", g_claude);
        else snprintf(cmd, sizeof cmd, "\"%s\" app-server", g_codex);
        g_sp_gen[k] = (g_sp_gen[k] + 1) & 0xFFFF;
        pu_start(&g_sp[k], k, C3_VERSION, (long long)time(NULL));
        g_sp_proc[k] = pl_proc_start(cmd, NULL, NULL, sp_on_line, sp_on_done, (void *)(((intptr_t)k << 16) | g_sp_gen[k]), err, sizeof err);
        if (!g_sp_proc[k]) { snprintf(g_sp[k].words, sizeof g_sp[k].words, "%s couldn't be started (%s).", k ? "Codex" : "Claude Code", err); g_sp_state[k] = 3; g_sp_at[k] = time(NULL); continue; }
        g_sp_state[k] = 1;
        g_sp_at[k] = time(NULL);
        pl_proc_write(g_sp_proc[k], g_sp[k].out, strlen(g_sp[k].out));
    }
}
static void sp_tick(void)   /* (the main loop) 25 seconds at most */
{
    for (int k = 0; k < 2; k++) if (g_sp_state[k] == 1 && time(NULL) - g_sp_at[k] > 25) { snprintf(g_sp[k].words, sizeof g_sp[k].words, "%s didn't say how much of your plan is used (no answer within 25 seconds).", k ? "Codex" : "Claude Code"); sp_end(k, 3); }
}
static cJSON *sp_json(void)
{
    static const char *st[] = { "none", "asking", "said", "failed" };
    cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "plans");
    int asking = 0;
    for (int k = 0; k < 2; k++) {
        cJSON *x = cJSON_CreateObject();
        cJSON_AddStringToObject(x, "agent", k ? "codex" : "claude");
        cJSON_AddStringToObject(x, "state", st[g_sp_state[k]]);
        if (g_sp_state[k] >= 2) cJSON_AddStringToObject(x, "words", g_sp[k].words);
        cJSON_AddItemToArray(a, x);
        asking |= g_sp_state[k] == 1;
    }
    cJSON_AddBoolToObject(o, "asking", asking);
    return o;
}
static cJSON *ssi_json(void)
{
    static const char *k[] = { "none", "starting", "waiting", "done", "failed" };
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "state", k[g_ssi_state]);
    if (g_ssi_agent >= 0) cJSON_AddStringToObject(o, "agent", g_ssi_agent ? "codex" : "claude");
    if (g_ssi_state >= 2 && g_ssi.url[0]) cJSON_AddStringToObject(o, "url", g_ssi.url);
    if (g_ssi.code[0] && g_ssi_state == 2) cJSON_AddStringToObject(o, "code", g_ssi.code);   /* Codex: what to type at its page */
    cJSON_AddBoolToObject(o, "needs_code", g_ssi_state == 2 && g_ssi.needs_code);           /* Claude Code: the code its page shows, to paste here */
    if (g_ssi_state >= 3) cJSON_AddStringToObject(o, "words", g_ssi.words);
    return o;
}

static void stick_threads(void)   /* (the main loop) each second: an MCP server being signed in (roadmap 54b) */
{
    static time_t last;
    time_t now = time(NULL);
    if (now == last) return;
    last = now;
    for (int i = 0; i < g_nt; i++) if (g_t[i] && g_t[i]->proc) turn_tick(&g_t[i]->tn);
    for (int i = 0; i < g_nt; i++) {   /* a rule forgotten (roadmap 83b): Claude Code asked again, to see it gone */
        HThread *t = g_t[i];
        if (!t || !t->rf_file[0] || !t->rf_next || now < t->rf_next) continue;
        t->rf_next = 0;
        if (t->proc && turn_permissions(&t->tn)) t->perms_asked = now;
        else t->rf_file[0] = 0;
    }
}

static void srewind_tick(void)   /* (the main loop) a rewind's fork refused: its session goes, and the message goes again with the conversation so far (roadmap 67b) */
{
    for (int i = 0; i < g_nt; i++) {
        HThread *t = g_t[i];
        if (!t || !t->rw_afresh) continue;
        t->rw_afresh = 0;
        if (t->proc) { pl_proc_kill(t->proc); pl_proc_finish(t->proc, 2000); t->proc = NULL; turn_closed(&t->tn); }
        t->session[0] = 0;
        free(t->carry);
        t->carry = t->rw_carry;
        t->rw_carry = NULL;
        char *msg = t->rw_msg;
        t->rw_msg = NULL;
        if (msg) thread_send(t, msg);
        free(msg);
        save_index();
    }
}
static void strial_tick(void)   /* (the main loop) both sides quiet for a few seconds: the report */
{
    static unsigned long long last;
    unsigned long long now = pl_now_ms();
    if (now - last < 1000) return;
    last = now;
    for (int i = 0; i < STRIALS; i++) {
        STrial *T = &g_strials[i];
        if (!T->used || T->reported || T->held) continue;
        T->quiet = strial_settled(by_id(T->tid[0])) && strial_settled(by_id(T->tid[1])) ? T->quiet + 1 : 0;
        if (T->quiet >= 4) strial_report(T);
    }
}

static int strial_start(HThread *base, const char *task, int level, char *err, size_t cap)   /* the trial's number, or 0 */
{
    char top[1024];
    if (!task || !*task) { snprintf(err, cap, "the task (text)"); return 0; }
    if (!git_toplevel(base->wt_main[0] ? base->wt_main : base->folder, top, sizeof top)) { snprintf(err, cap, "this folder isn't in a git repository"); return 0; }
    STrial *T = NULL;
    for (int i = 0; i < STRIALS && !T; i++) if (!g_strials[i].used) T = &g_strials[i];
    if (!T) { int old = 0; for (int i = 1; i < STRIALS; i++) if (g_strials[i].id < g_strials[old].id) old = i; T = &g_strials[old]; free(T->task); free(T->report); }
    memset(T, 0, sizeof *T);
    T->used = 1; T->id = ++g_strial_seq; T->base_tid = base->id; T->level = level;
    T->task = strdup(task);
    for (int k = 0; k < 2; k++) {
        char name[80], e2[320];
        snprintf(name, sizeof name, "plain trial %d %s", T->id, k ? "on" : "off");
        HThread *t = worktree_thread_new(top, name, base->agent, NULL, e2, sizeof e2);
        if (!t) { snprintf(err, cap, "%s", e2); T->used = 0; free(T->task); return 0; }
        t->plain_own = k ? level + 1 : PL_OFF + 1;   /* its own level, over the project's */
        t->plain_trial = T->id;
        snprintf(t->model, sizeof t->model, "%s", base->model);
        snprintf(t->local_ep, sizeof t->local_ep, "%s", base->local_ep);
        T->tid[k] = t->id;
        thread_send(t, task);
        snprintf(t->title, sizeof t->title, "Plain trial %d (%s): %.120s", T->id, k ? plain_level_name(level) : "off", task);
        save_index();
    }
    char m[300];
    snprintf(m, sizeof m, "Plain trial %d: the task twice on %s, the mode off and %s. The report comes when both have settled.", T->id, agent_name(base), plain_level_name(level));
    add_entry(base, "info", m, 1);
    return T->id;
}

static int shandoff_start(HThread *t, const char *recipient, const char *host, char *err, size_t cap)
{
    for (int i = 0; i < g_nt; i++) if (g_t[i]->handoff_of == t->id) { snprintf(err, cap, "A handoff for this thread is being written already"); return 0; }
    if (!t->ne) { snprintf(err, cap, "Nothing to hand off yet: the thread is empty"); return 0; }
    const char *nwhy = NULL;
    if (recipient && *recipient && !person_name_ok(recipient, &nwhy)) { snprintf(err, cap, "%s", nwhy ? nwhy : "That isn't a name"); return 0; }
    HThread *sc = thread_new(t->folder, !strcmp(t->agent, "claude") ? "plan" : NULL, t->agent);   /* read-only, where the agent has it */
    if (!sc) { snprintf(err, cap, "couldn't start the handoff's writer"); return 0; }
    sc->judge_of = -1;   /* a helper: not listed, not saved */
    sc->handoff_of = t->id;
    snprintf(sc->handoff_for, sizeof sc->handoff_for, "%s", recipient ? recipient : "");
    snprintf(sc->handoff_by, sizeof sc->handoff_by, "%s", g_actor[0] ? g_actor : g_owner_name);
    snprintf(sc->title, sizeof sc->title, "Handoff of thread %d", t->id);
    snprintf(g_ho_host, sizeof g_ho_host, "%s", host ? host : "");
    save_index();
    Handoff h;
    shandoff_fill(&h, t, sc->handoff_by, sc->handoff_for, host);
    char *md = thread_markdown(t), *pr = handoff_prompt(&h, md);
    int ok = thread_send(sc, pr);
    free(pr);
    free(md);
    if (!ok) { sc->handoff_of = 0; snprintf(err, cap, "couldn't reach the agent to write it"); return 0; }
    return 1;
}

/* ---- the agent doctor (work/agent_doctor, roadmap 129): each agent it's set up with, git, gh, its data folder; on a worker ---- */

static struct { int running; long long at; char *md; } g_doc;

static void sdoc_put(char **b, size_t *l, size_t *c, const char *s)
{
    size_t n = strlen(s);
    if (*l + n + 1 > *c) { size_t nc = *c ? *c * 2 : 4096; while (nc < *l + n + 1) nc *= 2; char *nb = realloc(*b, nc); if (!nb) return; *b = nb; *c = nc; }
    memcpy(*b + *l, s, n + 1);
    *l += n;
}

static void sdoc_agent(char **b, size_t *l, size_t *c, const char *name, const char *flag, const char *path, int kind, const char *args, const char *auth)
{
    char line[1600], full[1024], ver[200] = "";
    snprintf(line, sizeof line, "### %s\n\n", name);
    sdoc_put(b, l, c, line);
    int found = strchr(path, '/') ? (access(path, X_OK) == 0 && snprintf(full, sizeof full, "%s", path) > 0) : pl_find_program(path, full, sizeof full);
    if (!found) { snprintf(line, sizeof line, "- **Not found.** c3code-server looks for `%s` on the PATH (or where %s says).\n\n", path, flag); sdoc_put(b, l, c, line); return; }
    char cmd[1200];
    snprintf(cmd, sizeof cmd, "\"%s\" --version", full);
    ad_version(cmd, ver, sizeof ver);
    snprintf(line, sizeof line, "- Found: `%s`\n- Version: %s\n", full, ver[0] ? ver : "(it didn't say)");
    sdoc_put(b, l, c, line);
    if (!kind) { sdoc_put(b, l, c, "- Handshake: not tried (Claude Code can only be checked with a real turn, which costs tokens)\n\n"); return; }
    AdProbe r;
    snprintf(cmd, sizeof cmd, "\"%s\" %s", full, args);
    ad_probe(kind, cmd, auth, g_data, 0, &r);
    char hs[1400];
    ad_lines(kind, &r, hs, sizeof hs);
    sdoc_put(b, l, c, hs);
    ad_probe_free(&r);
}

static void sdoc_deliver(void *arg) { free(g_doc.md); g_doc.md = arg; g_doc.running = 0; g_doc.at = (long long)time(NULL); }

static void sdoc_worker(void *arg)
{
    (void)arg;
    char *b = NULL, line[1400];
    size_t l = 0, c = 0;
    sdoc_put(&b, &l, &c, "# Agent doctor\n\nWhat c3code-server finds on this computer. Nothing here costs tokens.\n\n");
    sdoc_agent(&b, &l, &c, "Claude Code", "--claude", g_claude, 0, "", "");
    sdoc_agent(&b, &l, &c, "Codex", "--codex", g_codex, AD_CODEX, "app-server", "");
    sdoc_agent(&b, &l, &c, "Grok", "--grok", g_grok, AD_ACP, "--no-auto-update agent stdio", "");
    sdoc_agent(&b, &l, &c, "OpenCode", "--opencode", g_opencode, AD_ACP, "acp", "");
    sdoc_agent(&b, &l, &c, "Cursor", "--cursor", g_cursor, AD_ACP, "acp", "cursor_login");
    sdoc_agent(&b, &l, &c, "Gemini", "--gemini", g_gemini, AD_ACP, "--acp", "");
    sdoc_agent(&b, &l, &c, "Qwen Code", "--qwen", g_qwen, AD_ACP, "--acp", "");
    sdoc_agent(&b, &l, &c, "Goose", "--goose", g_goose, AD_ACP, "acp", "");
    sdoc_agent(&b, &l, &c, "Copilot", "--copilot", g_copilot, AD_ACP, "--acp", "");
    sdoc_put(&b, &l, &c, "### Tools\n\n");
    char path[1024];
    int code;
    if (pl_find_program("git", path, sizeof path)) {
        char cmd[1100], v[200];
        snprintf(cmd, sizeof cmd, "\"%s\" --version", path);
        ad_version(cmd, v, sizeof v);
        snprintf(line, sizeof line, "- git: %s (`%s`)\n", v, path);
    } else snprintf(line, sizeof line, "- git: **not found**: checkpoints, undo, worktrees and review need it\n");
    sdoc_put(&b, &l, &c, line);
    char *o = pl_run("gh auth status", NULL, NULL, 8192, 15000, &code);
    if (!o) sdoc_put(&b, &l, &c, "- GitHub CLI (gh): **not found**: pull requests, CI checks and issues need it\n");
    else sdoc_put(&b, &l, &c, code == 0 ? "- GitHub CLI (gh): signed in\n" : "- GitHub CLI (gh): found, but **not signed in** (run `gh auth login`)\n");
    free(o);
    char probe[1200];
    snprintf(probe, sizeof probe, "%s/doctor-write-test.tmp", g_data);
    int wr = pl_write_file(probe, "ok", 2);
    pl_delete_file(probe);
    snprintf(line, sizeof line, "- Data folder: `%.1000s` (%s)\n", g_data, wr ? "writable" : "**not writable**: threads and settings can't be saved");
    sdoc_put(&b, &l, &c, line);
    snprintf(probe, sizeof probe, "%s/doctor.md", g_data);
    if (b) pl_write_file(probe, b, strlen(b));   /* (for bug reports, and the checks) */
    if (!pl_post_main(sdoc_deliver, b)) free(b);
}

/* ---- the changes across projects (roadmap 125): each folder once, by its latest thread; git away from the main loop ---- */

typedef struct { int tid; char folder[1024], branch[120]; int files, add, del, spec_done, spec_total; } SOvRow;
typedef struct { int n; SOvRow *r; } SOvScan;
static struct { int scanning, n; long long at; SOvRow *r; } g_ov;

static void sov_count(SOvRow *r)   /* (worker) the desktop's counting: diff against HEAD, files not tracked yet, the branch, the spec */
{
    int code = 1;
    char *chk = git_run(r->folder, NULL, &code, "rev-parse --is-inside-work-tree");
    int repo = chk && code == 0 && !strncmp(chk, "true", 4);
    free(chk);
    if (!repo) return;
    char *o = git_run(r->folder, NULL, &code, "diff HEAD --shortstat");
    if (o && code == 0) git_shortstat_parse(o, &r->files, &r->add, &r->del);
    free(o);
    char *u = git_run(r->folder, NULL, &code, "ls-files --others --exclude-standard");
    for (char *c = u; c && code == 0 && *c; c++) if (*c == '\n') r->files++;
    free(u);
    char *b = git_run(r->folder, NULL, &code, "rev-parse --abbrev-ref HEAD");
    if (b && code == 0) { char *nl = strpbrk(b, "\r\n"); if (nl) *nl = 0; snprintf(r->branch, sizeof r->branch, "%s", b); }
    free(b);
    char top[1024], sp[1100];
    if (!git_toplevel(r->folder, top, sizeof top)) snprintf(top, sizeof top, "%s", r->folder);
    snprintf(sp, sizeof sp, "%s/SPEC.md", top);
    char *md = pl_read_file(sp, NULL);
    if (md) { SpecInfo si; spec_parse(md, &si); r->spec_done = si.done; r->spec_total = si.total; free(md); }
}

static void sov_deliver(void *arg)   /* main loop: the folders with something to commit */
{
    SOvScan *sc = arg;
    free(g_ov.r);
    g_ov.r = malloc(sizeof(SOvRow) * (size_t)(sc->n ? sc->n : 1));
    g_ov.n = 0;
    for (int i = 0; g_ov.r && i < sc->n; i++) if (sc->r[i].files) g_ov.r[g_ov.n++] = sc->r[i];
    g_ov.scanning = 0;
    g_ov.at = (long long)time(NULL);
    free(sc->r);
    free(sc);
}

static void sov_worker(void *arg)
{
    SOvScan *sc = arg;
    for (int i = 0; i < sc->n; i++) sov_count(&sc->r[i]);
    if (!pl_post_main(sov_deliver, sc)) { free(sc->r); free(sc); }
}

static void sov_scan(void)   /* each folder once, by its latest thread (helpers left out) */
{
    if (g_ov.scanning) return;
    SOvScan *sc = calloc(1, sizeof *sc);
    sc->r = calloc((size_t)g_nt + 1, sizeof *sc->r);
    for (int i = 0; sc->r && i < g_nt; i++) {
        HThread *x = g_t[i];
        if (x->judge_of || x->aside || x->tighten_of || x->team_planner || x->team_judge || !x->folder[0]) continue;
        int k;
        for (k = 0; k < sc->n; k++) if (!strcmp(sc->r[k].folder, x->folder)) break;
        if (k == sc->n) { sc->r[sc->n].tid = x->id; snprintf(sc->r[sc->n].folder, sizeof sc->r[sc->n].folder, "%s", x->folder); sc->n++; }
        else { HThread *o = by_id(sc->r[k].tid); if (o && x->updated >= o->updated) sc->r[k].tid = x->id; }
    }
    g_ov.scanning = 1;
    pl_thread_start(sov_worker, sc);
}

/* ---- a branch's CI checks (work/ci_checks, roadmap 105): gh, away from the main loop; said in the thread ---- */

typedef struct { int tid; char folder[1024], gh[1024], summary[800]; char *fix; } SCi;

static void sci_deliver(void *arg)   /* main loop */
{
    SCi *c = arg;
    HThread *t = by_id(c->tid);
    if (t) {
        t->ci_asking = 0;
        free(t->ci_fix);
        t->ci_fix = c->fix;   /* (NULL: nothing failing to hand over) */
        c->fix = NULL;
        snprintf(t->ci_last, sizeof t->ci_last, "%.290s", c->summary);
        add_entry(t, "info", c->summary, 1);
        if (t->ci_fix) add_entry(t, "info", "The failing checks can go to the agent: \"Ask the agent to fix the failing checks\".", 1);
        t->ev_known = 0;
        save_index();
    }
    free(c->fix);
    free(c);
}

static void sci_worker(void *arg)
{
    SCi *c = arg;
    CiResult r;
    int code = 0;
    char cmd[1200], *out = NULL;
    if (c->gh[0]) { snprintf(cmd, sizeof cmd, "\"%s\" pr checks --json name,state,bucket,link", c->gh); out = pl_run(cmd, c->folder, NULL, 1u << 20, 60000, &code); }
    ci_parse(out, &r);
    ci_summary(&r, out, c->summary, sizeof c->summary);
    char *logs[2] = { NULL, NULL };
    for (int k = 0; k < r.nruns && r.fail; k++) {   /* the failed runs' logs, their ends */
        snprintf(cmd, sizeof cmd, "\"%s\" run view %s --log-failed", c->gh, r.runs[k]);
        char *o = pl_run(cmd, c->folder, NULL, 1u << 20, 60000, &code);
        if (o) { logs[k] = tu_tail_lines(o, 60); free(o); }
    }
    c->fix = ci_fix_message(&r, logs);
    free(logs[0]); free(logs[1]);
    free(out);
    if (!pl_post_main(sci_deliver, c)) { free(c->fix); free(c); }
}

/* ---- other people's pull requests (work/pull_reqs, roadmap 107): gh, away from the main loop ---- */

enum { SPR_LIST, SPR_VIEW, SPR_CHECKOUT };
typedef struct { int tid, kind, number, code; char folder[1024], gh[1024]; char *out, *out2, *msg; } SPr;

static void spr_deliver(void *arg)   /* main loop */
{
    SPr *c = arg;
    HThread *t = by_id(c->tid);
    if (t && c->kind == SPR_LIST) { free(t->prs_out); t->prs_out = c->out ? c->out : strdup(""); c->out = NULL; t->prs_at = (long long)time(NULL); t->prs_asking = 0; }
    else if (t && c->kind == SPR_VIEW) { free(t->prv_view); free(t->prv_lines); t->prv_view = c->out; t->prv_lines = c->out2; c->out = c->out2 = NULL; t->prv_number = c->number; t->prv_asking = 0; }
    else if (t && c->kind == SPR_CHECKOUT) {   /* the new thread on its branch: then the request, if there's one */
        char m[400];
        if (c->code == 0) {
            snprintf(m, sizeof m, "On pull request #%d's branch.", c->number);
            add_entry(t, "info", m, 1);
            if (c->msg) thread_send(t, c->msg);
        } else {
            char w[260] = "";
            snprintf(w, sizeof w, "%.250s", c->out && *c->out ? c->out : "gh failed");
            for (char *x = w; *x; x++) if (*x == '\n' || *x == '\r') *x = ' ';
            snprintf(m, sizeof m, "Couldn't check out pull request #%d: %s", c->number, w);
            add_entry(t, "error", m, 1);
        }
        t->ev_known = 0;
        save_index();
    }
    free(c->out); free(c->out2); free(c->msg);
    free(c);
}

static void spr_worker(void *arg)
{
    SPr *c = arg;
    char cmd[1300];
    int code = 0;
    if (!c->gh[0]) { c->code = -1; c->out = NULL; }
    else if (c->kind == SPR_LIST) { snprintf(cmd, sizeof cmd, "\"%s\" pr list --json number,title,author,headRefName,isDraft,reviewDecision,url --limit 50", c->gh); c->out = pl_run(cmd, c->folder, NULL, 1u << 20, 60000, &code); }
    else if (c->kind == SPR_VIEW) {
        snprintf(cmd, sizeof cmd, "\"%s\" pr view %d --json number,title,body,url,comments,reviews", c->gh, c->number);
        c->out = pl_run(cmd, c->folder, NULL, 1u << 20, 60000, &code);
        snprintf(cmd, sizeof cmd, "\"%s\" api repos/{owner}/{repo}/pulls/%d/comments", c->gh, c->number);   /* comments on lines */
        c->out2 = pl_run(cmd, c->folder, NULL, 1u << 20, 60000, &code);
    } else { snprintf(cmd, sizeof cmd, "\"%s\" pr checkout %d --force", c->gh, c->number); c->out = pl_run(cmd, c->folder, NULL, 1u << 16, 120000, &c->code); }
    if (!pl_post_main(spr_deliver, c)) { free(c->out); free(c->out2); free(c->msg); free(c); }
}

static void spr_start(HThread *t, int kind, int number, const char *msg)
{
    SPr *c = calloc(1, sizeof *c);
    c->tid = t->id; c->kind = kind; c->number = number;
    c->msg = msg ? strdup(msg) : NULL;
    snprintf(c->folder, sizeof c->folder, "%s", t->folder);
    if (!pl_find_program("gh", c->gh, sizeof c->gh)) c->gh[0] = 0;
    pl_thread_start(spr_worker, c);
}

/* ---- your saved prompts (work/saved_prompts, roadmap 104): <data>/prompts.md, as the desktop keeps its own ---- */

static int sprompts_load(SavedPrompt *out, int max)   /* read each time: the owner's edits count at once */
{
    char p[1100];
    snprintf(p, sizeof p, "%s/prompts.md", g_data);
    char *all = pl_read_file(p, NULL);
    if (!all) {   /* first use: the starter set, as the desktop writes it */
        FILE *f = fopen(p, "wb");
        if (f) { fputs(sp_starter(), f); fclose(f); }
        return sp_parse(sp_starter(), out, max);
    }
    int n = sp_parse(all, out, max);
    free(all);
    return n;
}

static char *sprompt_value(const char *name, void *ctx)   /* a placeholder's value for this thread (core/placeholders), or NULL: left as written */
{
    const HThread *t = ctx;
    if (!strcmp(name, "folder")) return strdup(t->folder);
    if (!strcmp(name, "date")) { time_t now = time(NULL); char d[40]; strftime(d, sizeof d, "%Y-%m-%d", localtime(&now)); return strdup(d); }
    if (!strcmp(name, "branch")) { char b[200]; return strdup(git_current_branch(t->folder, b, sizeof b) && b[0] ? b : "(no git branch)"); }
    if (!strcmp(name, "changes")) {
        int code = 0;
        char *v = git_run(t->folder, NULL, &code, "diff HEAD --stat");
        if (!v || !*v || code) { free(v); return strdup("(no uncommitted changes)"); }
        size_t L = strlen(v);
        while (L && (v[L - 1] == '\n' || v[L - 1] == '\r')) v[--L] = 0;
        return v;
    }
    if (!strcmp(name, "last_error")) {
        for (int i = t->ne - 1; i >= 0; i--) if (!strcmp(t->e[i].role, "error")) return strdup(t->e[i].text);
        return strdup("(no recent error in this thread)");
    }
    return NULL;   /* {{clipboard}} is the person's own: as written */
}

/* ---- phone notifications (work/push_req, roadmap 115): when a thread needs you, finishes or fails, or an automation has
 * something to say, a push through ntfy or a Telegram bot, as the desktop sends them. The owner's settings in
 * <data>/notify.json, written for the owner alone (Telegram's token is kept there in the clear). Sent away from the main
 * loop. ---- */
static struct { int service, needs, done, failed, autos, quiet_urgent; char ntfy[512], tg_token[200], tg_chat[64], tg_api[200], quiet[16]; } g_nf = { 0, 1, 1, 1, 1, 1, "", "", "", "", "" };
static int g_nf_held_done, g_nf_held_fail, g_nf_held_needs;   /* (roadmap 117) held in quiet hours, for the digest after them */
static time_t g_nf_checked;
static struct { int state; char said[300]; } g_nf_test;   /* the last test: 0 none, 1 sending, 2 sent, 3 it couldn't (said says why) */

static void snotify_load(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/notify.json", g_data);
    char *s = pl_read_file(p, NULL);
    cJSON *o = s ? cJSON_Parse(s) : NULL;
    free(s);
    const char *sv = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "service")), *v;
    g_nf.service = sv && !strcmp(sv, "ntfy") ? 1 : sv && !strcmp(sv, "telegram") ? 2 : 0;
#define NS(k, f) if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)))) snprintf(g_nf.f, sizeof g_nf.f, "%s", v)
    NS("ntfy", ntfy); NS("telegram_token", tg_token); NS("telegram_chat", tg_chat); NS("telegram_api", tg_api);
#undef NS
#define NB(k, f) { const cJSON *b = cJSON_GetObjectItemCaseSensitive(o, k); if (cJSON_IsBool(b)) g_nf.f = cJSON_IsTrue(b); }
    NB("needs", needs); NB("finished", done); NB("failed", failed); NB("automations", autos); NB("quiet_urgent", quiet_urgent);
#undef NB
    if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "quiet"))) && quiet_hours_valid(v)) snprintf(g_nf.quiet, sizeof g_nf.quiet, "%s", v);
    cJSON_Delete(o);
}

static int write_private(const char *p, const char *s)   /* the owner's alone (0600) from the start, then into place */
{
    char tmp[1200];
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return 0;
    size_t n = s ? strlen(s) : 0;
    int ok = s && write(fd, s, n) == (ssize_t)n;
    close(fd);
    if (ok) { chmod(tmp, 0600); ok = rename(tmp, p) == 0; } else unlink(tmp);
    return ok;
}

static void snotify_save(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/notify.json", g_data);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "service", g_nf.service == 1 ? "ntfy" : g_nf.service == 2 ? "telegram" : "off");
    cJSON_AddStringToObject(o, "ntfy", g_nf.ntfy);
    if (g_nf.tg_token[0]) cJSON_AddStringToObject(o, "telegram_token", g_nf.tg_token);
    cJSON_AddStringToObject(o, "telegram_chat", g_nf.tg_chat);
    if (g_nf.tg_api[0]) cJSON_AddStringToObject(o, "telegram_api", g_nf.tg_api);
    cJSON_AddBoolToObject(o, "needs", g_nf.needs); cJSON_AddBoolToObject(o, "finished", g_nf.done); cJSON_AddBoolToObject(o, "failed", g_nf.failed); cJSON_AddBoolToObject(o, "automations", g_nf.autos);
    cJSON_AddStringToObject(o, "quiet", g_nf.quiet); cJSON_AddBoolToObject(o, "quiet_urgent", g_nf.quiet_urgent);
    char *s = cJSON_Print(o);
    write_private(p, s);   /* (the owner's alone, from the start: the token) */
    free(s);
    cJSON_Delete(o);
}

typedef struct { int service, test; char ntfy[512], tg_token[200], tg_chat[64], tg_api[200]; char *title, *msg, *tags; char said[300]; } SPush;

static void snotify_test_said(void *arg) { SPush *j = arg; g_nf_test.state = strncmp(j->said, "Sent", 4) ? 3 : 2; snprintf(g_nf_test.said, sizeof g_nf_test.said, "%s", j->said); free(j); }

static void snotify_worker(void *arg)
{
    SPush *j = arg;
    PushReq r;
    int ok = j->service == 1 ? push_ntfy(j->ntfy, j->title, j->msg, j->tags, &r) : j->service == 2 ? push_telegram(j->tg_api, j->tg_token, j->tg_chat, j->title, j->msg, &r) : 0;
    if (!ok) snprintf(j->said, sizeof j->said, "%s", j->service == 1 ? "ntfy's address isn't one (https://ntfy.sh/your-topic)." : j->service == 2 ? "Telegram needs the bot's token and the chat's id." : "Phone notifications are off.");
    else {
        int st = 0;
        char err[200] = "";
        char *resp = pl_https_request("POST", r.url, r.headers, r.body, &st, err, sizeof err);
        if (resp && st >= 200 && st < 300) snprintf(j->said, sizeof j->said, "Sent.");
        else if (resp) snprintf(j->said, sizeof j->said, "%s answered %d.", j->service == 1 ? "ntfy" : "Telegram", st);
        else snprintf(j->said, sizeof j->said, "Couldn't reach %s: %.200s", j->service == 1 ? "ntfy" : "Telegram", err[0] ? err : "no answer");
        free(resp);
        push_req_free(&r);
    }
    memset(j->tg_token, 0, sizeof j->tg_token);
    free(j->title); free(j->msg); free(j->tags);
    if (j->test) { if (!pl_post_main(snotify_test_said, j)) free(j); }
    else free(j);
}

static int snotify_minute(void) { time_t now = time(NULL); struct tm tm; localtime_r(&now, &tm); return tm.tm_hour * 60 + tm.tm_min; }

static void snotify_send(const char *title, const char *msg, const char *tags, int test)
{
    if (!g_nf.service) return;
    int urgent = tags && !strcmp(tags, PUSH_TAG_NEEDS);
    if (!test && g_nf.quiet[0] && quiet_hours_now(g_nf.quiet, snotify_minute()) && !(urgent && g_nf.quiet_urgent)) {   /* quiet hours (roadmap 117): held for the digest */
        if (urgent) g_nf_held_needs++; else if (tags && !strcmp(tags, PUSH_TAG_FAILED)) g_nf_held_fail++; else g_nf_held_done++;
        return;
    }
    SPush *j = calloc(1, sizeof *j);
    j->service = g_nf.service;
    j->test = test;
    snprintf(j->ntfy, sizeof j->ntfy, "%s", g_nf.ntfy);
    snprintf(j->tg_token, sizeof j->tg_token, "%s", g_nf.tg_token);
    snprintf(j->tg_chat, sizeof j->tg_chat, "%s", g_nf.tg_chat);
    snprintf(j->tg_api, sizeof j->tg_api, "%s", g_nf.tg_api);
    j->title = strdup(title); j->msg = strdup(msg); j->tags = strdup(tags ? tags : "");
    pl_thread_start(snotify_worker, j);
}

static void snotify_needs(HThread *t, const char *what, const char *detail)   /* it needs you (or an automation has something to say) */
{
    if (t->judge_of || !g_nf.needs) return;
    char title[300], msg[700];
    push_words_title(t->title, title, sizeof title);
    push_words_needs(agent_name(t), what, detail, msg, sizeof msg);
    snotify_send(title, msg, PUSH_TAG_NEEDS, 0);
}

static void snotify_turn(HThread *t)   /* a turn ended: finished, or failed (it ended on an error) */
{
    if (t->judge_of) return;
    int failed = t->ne > 0 && !strcmp(t->e[t->ne - 1].role, "error");
    if ((failed && !g_nf.failed) || (!failed && !g_nf.done)) return;
    char title[300], msg[300];
    push_words_title(t->title, title, sizeof title);
    push_words_turn(agent_name(t), failed, msg, sizeof msg);
    snotify_send(title, msg, failed ? PUSH_TAG_FAILED : PUSH_TAG_DONE, 0);
}

static void snotify_tick(void)   /* quiet hours over: what was held, in one (looked at every 15 seconds) */
{
    time_t now = time(NULL);
    if (now - g_nf_checked < 15) return;
    g_nf_checked = now;
    if (!(g_nf_held_done + g_nf_held_fail + g_nf_held_needs)) return;
    if (g_nf.service && g_nf.quiet[0] && quiet_hours_now(g_nf.quiet, snotify_minute())) return;
    if (g_nf.service) {
        char msg[200];
        push_words_digest(g_nf_held_done, g_nf_held_fail, g_nf_held_needs, msg, sizeof msg);
        snotify_send("c3code: a digest", msg, PUSH_TAG_DIGEST, 0);
    }
    g_nf_held_done = g_nf_held_fail = g_nf_held_needs = 0;
}

static cJSON *snotify_json(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "service", g_nf.service == 1 ? "ntfy" : g_nf.service == 2 ? "telegram" : "off");
    cJSON_AddStringToObject(o, "ntfy", g_nf.ntfy);
    cJSON_AddBoolToObject(o, "telegram_token_set", g_nf.tg_token[0] != 0);   /* (never the token itself) */
    cJSON_AddStringToObject(o, "telegram_chat", g_nf.tg_chat);
    cJSON_AddBoolToObject(o, "needs", g_nf.needs); cJSON_AddBoolToObject(o, "finished", g_nf.done); cJSON_AddBoolToObject(o, "failed", g_nf.failed); cJSON_AddBoolToObject(o, "automations", g_nf.autos);
    cJSON_AddStringToObject(o, "quiet", g_nf.quiet);   /* (roadmap 117) */
    cJSON_AddBoolToObject(o, "quiet_urgent", g_nf.quiet_urgent);
    if (g_nf.quiet[0]) cJSON_AddBoolToObject(o, "quiet_now", quiet_hours_now(g_nf.quiet, snotify_minute()));
    { int h = g_nf_held_done + g_nf_held_fail + g_nf_held_needs; if (h) cJSON_AddNumberToObject(o, "held", h); }
    char p[1100];
    snprintf(p, sizeof p, "%s/notify.json", g_data);
    cJSON_AddStringToObject(o, "file", p);
    if (g_nf_test.state) { cJSON *x = cJSON_AddObjectToObject(o, "test"); cJSON_AddStringToObject(x, "state", g_nf_test.state == 1 ? "sending" : g_nf_test.state == 2 ? "sent" : "failed"); if (g_nf_test.state > 1) cJSON_AddStringToObject(x, "said", g_nf_test.said); }
    return o;
}

/* ---- Linear (work/linear_api, roadmap 116): the owner's personal key in <data>/linear.json (0600, in the clear, never
 * sent back); your open issues; a thread started from one (In Progress); its pull request attached (In Review) when it's
 * opened from here. The calls block: each on a worker, the answers on the main loop. ---- */
static struct { char key[200], name[120], err[300]; int checking; char *issues; char team[40]; time_t issues_at; int asking, importing; char imported[300]; } g_lin;   /* (importing, imported: the board's import, roadmap 119) */

static void slin_conn(LinearConn *c)
{
    memset(c, 0, sizeof *c);
    snprintf(c->key, sizeof c->key, "%s", g_lin.key);
    const char *u = getenv("C3CODE_LINEAR_URL");   /* (tests: the stand-in) */
    snprintf(c->url, sizeof c->url, "%s", u && *u ? u : "");
}

static cJSON *slin_links(void)   /* what's been sent to Linear from a spec (roadmap 122): {"spec:<top>|<item>": "ENG-60"}, in <data>/linear_links.json */
{
    static cJSON *links;
    if (!links) {
        char p[1100];
        snprintf(p, sizeof p, "%s/linear_links.json", g_data);
        char *s = pl_read_file(p, NULL);
        links = s ? cJSON_Parse(s) : NULL;
        free(s);
        if (!cJSON_IsObject(links)) { cJSON_Delete(links); links = cJSON_CreateObject(); }
    }
    return links;
}

static void slin_links_save(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/linear_links.json", g_data);
    char *s = cJSON_Print(slin_links());
    if (s) pl_write_file(p, s, strlen(s));
    free(s);
}

static void slin_save(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/linear.json", g_data);
    if (!g_lin.key[0]) { unlink(p); return; }
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "key", g_lin.key);
    cJSON_AddStringToObject(o, "name", g_lin.name);
    char *s = cJSON_Print(o);
    write_private(p, s);
    free(s);
    cJSON_Delete(o);
}

static void slin_load(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/linear.json", g_data);
    char *s = pl_read_file(p, NULL);
    cJSON *o = s ? cJSON_Parse(s) : NULL;
    free(s);
    const char *k = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "key")), *n = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "name"));
    snprintf(g_lin.key, sizeof g_lin.key, "%s", k ? k : "");
    snprintf(g_lin.name, sizeof g_lin.name, "%s", n ? n : "");
    cJSON_Delete(o);
}

typedef struct { int kind, tid; LinearConn c; char ident[40], team[40], arg[600], name[120], err[300]; char *text, *out; int ok; } SLin;
enum { SLIN_CHECK, SLIN_ISSUES, SLIN_START, SLIN_PR, SLIN_IMPORT, SLIN_MOVE, SLIN_DONE, SLIN_SPEC_SEND, SLIN_SUBSPEC, SLIN_GH2LIN, SLIN_LIN2GH };   /* (GH2LIN, LIN2GH: roadmap 140) */

static void slin_deliver(void *arg)   /* main loop */
{
    SLin *j = arg;
    HThread *t = j->tid ? by_id(j->tid) : NULL;
    if (j->kind == SLIN_CHECK) {
        g_lin.checking = 0;
        if (j->ok) { snprintf(g_lin.key, sizeof g_lin.key, "%s", j->c.key); snprintf(g_lin.name, sizeof g_lin.name, "%s", j->name); g_lin.err[0] = 0; free(g_lin.issues); g_lin.issues = NULL; slin_save(); }
        else snprintf(g_lin.err, sizeof g_lin.err, "Linear didn't take that key: %.240s", j->err[0] ? j->err : "no answer");
    } else if (j->kind == SLIN_ISSUES) {
        g_lin.asking = 0;
        free(g_lin.issues);
        g_lin.issues = j->out;   /* (the list as JSON, or NULL with g_lin.err) */
        j->out = NULL;
        g_lin.issues_at = time(NULL);
        snprintf(g_lin.team, sizeof g_lin.team, "%s", j->team);
        if (!g_lin.issues) snprintf(g_lin.err, sizeof g_lin.err, "Couldn't list Linear's issues: %.240s", j->err[0] ? j->err : "no answer"); else g_lin.err[0] = 0;
    } else if (j->kind == SLIN_START && t) {
        char m[400];
        if (!j->text) { snprintf(m, sizeof m, "Linear: couldn't read %s (%.240s).", j->ident, j->err[0] ? j->err : "no answer"); add_entry(t, "error", m, 1); }
        else {
            if (j->name[0]) snprintf(t->title, sizeof t->title, "%s: %.150s", j->ident, j->name);
            thread_send(t, j->text);
            snprintf(m, sizeof m, j->ok ? "Linear: %s is In Progress." : "Linear: couldn't move %s to In Progress (%.240s).", j->ident, j->err);
            add_entry(t, "info", m, 1);
        }
        t->ev_known = 0;
        save_index();
    } else if (j->kind == SLIN_IMPORT) {   /* the issues as backlog cards, each once (roadmap 119) */
        g_lin.importing = 0;
        cJSON *arr = j->out ? cJSON_Parse(j->out) : NULL, *is;
        int added = 0;
        cJSON_ArrayForEach(is, arr) {
            const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(is, "identifier")), *url = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(is, "url"));
            if (!id) continue;
            int have = backlog_has_linear(g_backlog, id);   /* already on the board, or a thread's */
            for (int i = 0; i < g_nt && !have; i++) have = !strcmp(g_t[i]->linear_id, id);
            if (have) continue;
            char *task = linear_task_text(is);
            cJSON *card = backlog_add(&g_backlog, task ? task : id, j->arg);
            cJSON_AddStringToObject(card, "linear", id);
            if (url) cJSON_AddStringToObject(card, "url", url);
            free(task);
            added++;
        }
        cJSON_Delete(arr);
        if (!j->out) snprintf(g_lin.imported, sizeof g_lin.imported, "Couldn't import from Linear: %.240s", j->err[0] ? j->err : "no answer");
        else snprintf(g_lin.imported, sizeof g_lin.imported, "Imported %d Linear issue%s into the board's backlog.", added, added == 1 ? "" : "s");
        save_index();
    } else if (j->kind == SLIN_SPEC_SEND) {   /* the spec's open items sent (roadmap 122): the new links kept; said as the desktop says it */
        cJSON *nl = j->out ? cJSON_Parse(j->out) : NULL, *l;
        int n = 0;
        cJSON_ArrayForEach(l, nl) if (cJSON_IsString(l)) { cJSON_DeleteItemFromObjectCaseSensitive(slin_links(), l->string); cJSON_AddStringToObject(slin_links(), l->string, l->valuestring); n++; }
        cJSON_Delete(nl);
        if (n) slin_links_save();
        if (t) {
            char m[400];
            if (j->err[0] && !n) snprintf(m, sizeof m, "Linear: %.300s", j->err);
            else snprintf(m, sizeof m, "Linear: %d new issue%s in %s from the spec%s", n, n == 1 ? "" : "s", j->team, n ? "" : " (everything was copied before)");
            add_entry(t, j->err[0] && !n ? "error" : "info", m, 1);
            t->ev_known = 0;
        }
    } else if (j->kind == SLIN_GH2LIN) {   /* the repository's GitHub issues copied (roadmap 140): the new links kept; said */
        cJSON *nl = j->out ? cJSON_Parse(j->out) : NULL, *l;
        int n = 0;
        cJSON_ArrayForEach(l, nl) if (cJSON_IsString(l)) { cJSON_DeleteItemFromObjectCaseSensitive(slin_links(), l->string); cJSON_AddStringToObject(slin_links(), l->string, l->valuestring); n++; }
        cJSON_Delete(nl);
        if (n) slin_links_save();
        if (t) {
            char m[500];
            if (j->err[0] && !n) snprintf(m, sizeof m, "Linear: %.400s", j->err);
            else if (!n) snprintf(m, sizeof m, "Nothing new to copy: every open GitHub issue is in Linear already.");
            else snprintf(m, sizeof m, "Copied %d GitHub issue%s to Linear (team %s), each linked back.%s%.200s", n, n == 1 ? "" : "s", j->team, j->err[0] ? " Not all of them: " : "", j->err[0] ? j->err : "");
            add_entry(t, j->err[0] && !n ? "error" : "info", m, 1);
            t->ev_known = 0;
        }
    } else if (j->kind == SLIN_LIN2GH && t) {   /* a Linear issue copied to GitHub (roadmap 140) */
        char m[700];
        if (!j->ok) snprintf(m, sizeof m, "Couldn't copy %s to GitHub: %.400s", j->ident, j->err[0] ? j->err : "no answer");
        else snprintf(m, sizeof m, "Copied %s to GitHub: %.500s%s", j->ident, j->name, j->err[0] ? " (it isn't linked on the Linear issue: Linear said no)" : " (linked on the Linear issue)");
        add_entry(t, j->ok ? "info" : "error", m, 1);
        t->ev_known = 0;
    } else if (j->kind == SLIN_SUBSPEC && t) {   /* an issue's sub-issues into the spec (roadmap 122) */
        char m[400];
        cJSON *is = j->out ? cJSON_Parse(j->out) : NULL;
        if (!is) snprintf(m, sizeof m, "Linear: couldn't read %s (%.240s).", j->ident, j->err[0] ? j->err : "no answer");
        else {
            char p[1100];
            sspec_path(t, p, sizeof p);
            char *md = pl_read_file(p, NULL);
            int added = 0;
            char *out = linear_spec_add_children(md, is, &added);
            if (added && out) pl_write_file(p, out, strlen(out));
            snprintf(m, sizeof m, "SPEC.md: %d sub-issue%s of %s added%s.", added, added == 1 ? "" : "s", j->ident, added ? "" : " (they were there already, or it has none)");
            free(md); free(out);
        }
        cJSON_Delete(is);
        add_entry(t, is || j->out ? "info" : "error", m, 1);
        t->ev_known = 0;
    } else if ((j->kind == SLIN_MOVE || j->kind == SLIN_DONE) && t) {
        char m[400];
        if (j->kind == SLIN_MOVE) snprintf(m, sizeof m, j->ok ? "Linear: %s is In Progress." : "Linear: couldn't move %s to In Progress (%.240s).", j->ident, j->err);
        else snprintf(m, sizeof m, j->ok ? "Linear: %s is Done (with a summary comment)." : "Linear: couldn't mark %s Done (%.240s).", j->ident, j->err);
        add_entry(t, j->ok ? "info" : "error", m, 1);
        t->ev_known = 0;
    } else if (j->kind == SLIN_PR && t) {
        char m[900];
        snprintf(m, sizeof m, j->ok ? "Linear: %s has the pull request (%.600s) and is In Review." : "Linear: couldn't update %s (%.240s).", j->ident, j->ok ? j->arg : j->err);
        add_entry(t, j->ok ? "info" : "error", m, 1);
        t->ev_known = 0;
    }
    free(j->text); free(j->out);
    memset(j->c.key, 0, sizeof j->c.key);
    free(j);
}

static void slin_worker(void *arg)
{
    SLin *j = arg;
    if (j->kind == SLIN_CHECK) j->ok = linear_viewer(&j->c, j->name, sizeof j->name, j->err, sizeof j->err);
    else if (j->kind == SLIN_ISSUES) { cJSON *a = linear_issues(&j->c, j->team[0] ? j->team : NULL, j->err, sizeof j->err); if (a) j->out = cJSON_PrintUnformatted(a); cJSON_Delete(a); }
    else if (j->kind == SLIN_START) {
        cJSON *is = linear_issue(&j->c, j->ident, j->err, sizeof j->err);
        if (is) {
            j->text = linear_task_text(is);
            const char *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(is, "title"));
            snprintf(j->name, sizeof j->name, "%s", ti ? ti : "");
            j->ok = linear_move(&j->c, j->ident, "In Progress", "started", j->err, sizeof j->err);
            cJSON_Delete(is);
        }
    } else if (j->kind == SLIN_SPEC_SEND) {   /* each open item not sent before (j->text: the spec; j->out in: the keys sent) */
        char (*items)[400] = malloc(sizeof(char[400]) * 60);
        int n = items ? spec_open_items(j->text, items, 60) : 0;
        cJSON *sent = j->out ? cJSON_Parse(j->out) : NULL, *nl = cJSON_CreateObject();
        free(j->out);
        j->out = NULL;
        for (int i = 0; i < n; i++) {
            char key[1200];
            snprintf(key, sizeof key, "spec:%s|%s", j->arg, items[i]);
            if (cJSON_GetObjectItemCaseSensitive(sent, key) || linear_spec_item_from_linear(items[i])) continue;   /* (one from Linear stays there) */
            char d[800];
            snprintf(d, sizeof d, "From the project spec (SPEC.md) in %.600s.", j->arg);
            char *id = linear_create(&j->c, j->team, items[i], d, j->err, sizeof j->err);
            if (id) { cJSON_AddStringToObject(nl, key, id); free(id); }
        }
        j->out = cJSON_PrintUnformatted(nl);
        cJSON_Delete(nl); cJSON_Delete(sent); free(items);
    }
    else if (j->kind == SLIN_GH2LIN) {   /* the repository's open GitHub issues, each once, into the team (j->arg: the folder; j->text: what's been copied) */
        char gh[1100], cmd[1300];
        int code = 1;
        char *o = NULL;
        if (pl_find_program("gh", gh, sizeof gh)) { snprintf(cmd, sizeof cmd, "'%s' issue list --state open --limit 50 --json number,title,body,url", gh); o = pl_run(cmd, j->arg, NULL, 4u << 20, 60000, &code); }
        cJSON *arr = code == 0 && o ? cJSON_Parse(o) : NULL, *it, *sent = j->text ? cJSON_Parse(j->text) : NULL, *nl = cJSON_CreateObject();
        free(o);
        if (!cJSON_IsArray(arr)) snprintf(j->err, sizeof j->err, "couldn't list GitHub issues (gh, signed in, in a GitHub repository)");
        cJSON_ArrayForEach(it, arr) {
            const char *url = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "url")), *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "title")),
                       *bo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "body"));
            char key[600];
            snprintf(key, sizeof key, "gh:%.590s", url ? url : "");
            if (!url || cJSON_GetObjectItemCaseSensitive(sent, key)) continue;   /* copied before */
            size_t cap = (bo ? strlen(bo) : 0) + strlen(url) + 64;
            char *d = malloc(cap);
            if (!d) continue;
            snprintf(d, cap, "%s\n\nFrom GitHub: %s", bo ? bo : "", url);   /* (the desktop's words) */
            char *id = linear_create(&j->c, j->team, ti ? ti : url, d, j->err, sizeof j->err);
            free(d);
            if (id) { cJSON_AddStringToObject(nl, key, id); free(id); }
        }
        free(j->out);
        j->out = cJSON_PrintUnformatted(nl);
        cJSON_Delete(nl); cJSON_Delete(sent); cJSON_Delete(arr);
    } else if (j->kind == SLIN_LIN2GH) {   /* one Linear issue as a GitHub issue, "ENG-42: title"; the link on the Linear issue (j->arg: the folder) */
        cJSON *is = linear_issue(&j->c, j->ident, j->err, sizeof j->err);
        char gh[1100];
        if (is && !pl_find_program("gh", gh, sizeof gh)) snprintf(j->err, sizeof j->err, "gh isn't installed here");
        else if (is) {
            const char *de = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(is, "description")), *u = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(is, "url")),
                       *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(is, "title"));
            char bodyf[1200];
            snprintf(bodyf, sizeof bodyf, "%s/lin2gh-%d-%d.txt", g_data, (int)getpid(), j->tid);
            size_t cap = (de ? strlen(de) : 0) + 700;
            char *b = malloc(cap);
            if (b) { snprintf(b, cap, "%s\n\nFrom Linear: %s", de ? de : "", u ? u : j->ident); pl_write_file(bodyf, b, strlen(b)); free(b); }
            char title[600], qt[1300];   /* "ENG-42: title", quoted for the shell: '...' with each ' as '\'' */
            snprintf(title, sizeof title, "%s: %.500s", j->ident, ti ? ti : j->ident);
            size_t k = 0;
            qt[k++] = '\'';
            for (const char *p = title; *p && k + 6 < sizeof qt; p++) { if (*p == '\'') { memcpy(qt + k, "'\\''", 4); k += 4; } else qt[k++] = *p; }
            qt[k++] = '\''; qt[k] = 0;
            char cmd[3000];
            snprintf(cmd, sizeof cmd, "'%s' issue create --title %s --body-file '%s'", gh, qt, bodyf);
            int code = 1;
            char *o = pl_run(cmd, j->arg, NULL, 1u << 16, 60000, &code);
            unlink(bodyf);
            char *url = o ? strstr(o, "https://") : NULL;
            if (code == 0 && url) {
                char *e = strpbrk(url, "\r\n ");
                if (e) *e = 0;
                snprintf(j->name, sizeof j->name, "%.118s", url);
                j->ok = 1;
                if (!linear_attach(&j->c, j->ident, url, "GitHub issue", j->err, sizeof j->err)) {} else j->err[0] = 0;
            } else snprintf(j->err, sizeof j->err, "gh couldn't create it: %.240s", o && *o ? o : "no answer (signed in? a GitHub repository?)");
            free(o);
        }
        cJSON_Delete(is);
    }
    else if (j->kind == SLIN_SUBSPEC) { cJSON *is = linear_issue(&j->c, j->ident, j->err, sizeof j->err); if (is) j->out = cJSON_PrintUnformatted(is); cJSON_Delete(is); }
    else if (j->kind == SLIN_IMPORT) { cJSON *a = linear_issues(&j->c, j->team[0] ? j->team : NULL, j->err, sizeof j->err); if (a) j->out = cJSON_PrintUnformatted(a); cJSON_Delete(a); }
    else if (j->kind == SLIN_MOVE) j->ok = linear_move(&j->c, j->ident, "In Progress", "started", j->err, sizeof j->err);
    else if (j->kind == SLIN_DONE) { j->ok = linear_move(&j->c, j->ident, "Done", "completed", j->err, sizeof j->err); if (j->ok && j->text) linear_comment(&j->c, j->ident, j->text, j->err, sizeof j->err); }
    else if (j->kind == SLIN_PR) {
        char title[120];
        snprintf(title, sizeof title, "Pull request");
        j->ok = linear_attach(&j->c, j->ident, j->arg, title, j->err, sizeof j->err) && linear_move(&j->c, j->ident, "In Review", "started", j->err, sizeof j->err);
    }
    if (!pl_post_main(slin_deliver, j)) { free(j->text); free(j->out); free(j); }
}

static void slin_start(int kind, int tid, const char *key, const char *ident, const char *team, const char *arg)
{
    SLin *j = calloc(1, sizeof *j);
    j->kind = kind;
    j->tid = tid;
    slin_conn(&j->c);
    if (key) snprintf(j->c.key, sizeof j->c.key, "%s", key);
    snprintf(j->ident, sizeof j->ident, "%s", ident ? ident : "");
    snprintf(j->team, sizeof j->team, "%s", team ? team : "");
    snprintf(j->arg, sizeof j->arg, "%s", arg ? arg : "");
    pl_thread_start(slin_worker, j);
}

static void slin_pr(HThread *t, const char *url) { if (g_lin.key[0]) slin_start(SLIN_PR, t->id, NULL, t->linear_id, NULL, url); }

static void slin_card_started(HThread *t, const char *ident)
{
    snprintf(t->linear_id, sizeof t->linear_id, "%s", ident);
    save_index();
    if (g_lin.key[0]) slin_start(SLIN_MOVE, t->id, NULL, ident, NULL, NULL);
}

static void slin_card_done(HThread *t)   /* Done, with what the last answer said */
{
    if (!t->linear_id[0] || !g_lin.key[0]) return;
    char *rep = last_reply(t);
    SLin *j = calloc(1, sizeof *j);
    j->kind = SLIN_DONE;
    j->tid = t->id;
    slin_conn(&j->c);
    snprintf(j->ident, sizeof j->ident, "%s", t->linear_id);
    j->text = linear_done_comment(t->wt_branch[0] ? t->wt_branch : NULL, rep);
    free(rep);
    pl_thread_start(slin_worker, j);
}

static cJSON *slin_json(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "connected", g_lin.key[0] != 0);
    if (g_lin.name[0]) cJSON_AddStringToObject(o, "name", g_lin.name);
    if (g_lin.checking) cJSON_AddBoolToObject(o, "checking", 1);
    if (g_lin.err[0]) cJSON_AddStringToObject(o, "error", g_lin.err);
    if (g_lin.importing) cJSON_AddBoolToObject(o, "importing", 1);   /* (roadmap 119) */
    if (g_lin.imported[0]) cJSON_AddStringToObject(o, "imported", g_lin.imported);
    char p[1100];
    snprintf(p, sizeof p, "%s/linear.json", g_data);
    cJSON_AddStringToObject(o, "file", p);
    return o;
}

/* ---- scheduled automations (work/automations_core, roadmap 114): <data>/automations.md, in the desktop's format, run
 * on their schedule here, the machine that stays on; the last runs in <data>/automations.json. A quiet result is set
 * aside; the rest need you. ---- */
#define SAUTO_MAX 32
static cJSON *g_auto_runs;   /* {name: {"last": when, "result": "...", "thread": uid}} */
static time_t g_auto_checked;

static void sautos_runs_save(void)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/automations.json", g_data);
    char *s = cJSON_Print(g_auto_runs);
    if (s) pl_write_file(p, s, strlen(s));
    free(s);
}

static cJSON *sautos_rec(const char *name)   /* its record (made when there's none) */
{
    if (!g_auto_runs) {
        char p[1100];
        snprintf(p, sizeof p, "%s/automations.json", g_data);
        char *s = pl_read_file(p, NULL);
        g_auto_runs = s ? cJSON_Parse(s) : NULL;
        free(s);
        if (!cJSON_IsObject(g_auto_runs)) { cJSON_Delete(g_auto_runs); g_auto_runs = cJSON_CreateObject(); }
    }
    cJSON *r = cJSON_GetObjectItemCaseSensitive(g_auto_runs, name);
    if (!cJSON_IsObject(r)) { cJSON_DeleteItemFromObjectCaseSensitive(g_auto_runs, name); r = cJSON_AddObjectToObject(g_auto_runs, name); }
    return r;
}

static void sautos_set(const char *name, const char *key, const char *str, double num)
{
    cJSON *r = sautos_rec(name);
    cJSON_DeleteItemFromObjectCaseSensitive(r, key);
    if (str) cJSON_AddStringToObject(r, key, str); else cJSON_AddNumberToObject(r, key, num);
    sautos_runs_save();
}

static char *sautos_path(char *p, size_t cap) { snprintf(p, cap, "%s/automations.md", g_data); return p; }

static int sautos_load(Automation *a, int max)   /* read each time: the owner's edits count at once; a file that isn't there yet starts as the desktop's */
{
    char p[1100];
    char *all = pl_read_file(sautos_path(p, sizeof p), NULL);
    if (!all) {
        FILE *f = fopen(p, "wb");
        if (f) { fputs(automations_defaults, f); fclose(f); }
        return automations_parse(automations_defaults, a, max);
    }
    int n = automations_parse(all, a, max);
    free(all);
    return n;
}

static const char *sauto_wrong(const Automation *a)   /* why it can't run ("" it can) */
{
    static char w[700];
    struct stat st;
    static const char *known[] = { "", "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot", NULL };
    int ok = 0;
    for (int k = 0; known[k] && !ok; k++) ok = !strcmp(a->agent, known[k]);
    if (!sched_valid(a->schedule)) snprintf(w, sizeof w, "Its schedule isn't one: \"%.40s\" (daily 09:00, weekdays 09:00, every 2h, every 30m, hourly).", a->schedule);
    else if (!a->folder[0] || stat(a->folder, &st) || !S_ISDIR(st.st_mode)) snprintf(w, sizeof w, "Its folder isn't one here: \"%.500s\".", a->folder);
    else if (!ok) snprintf(w, sizeof w, "Its agent isn't one c3code-server runs: \"%s\".", a->agent);
    else if (!a->recipe[0] && (!a->prompt || !*a->prompt)) snprintf(w, sizeof w, "It has no prompt (after its ---).");
    else w[0] = 0;
    return w;
}

static HThread *sauto_run(const Automation *a, char *err, size_t cap)   /* a new thread in its folder, with its prompt */
{
    const char *why = sauto_wrong(a);
    if (*why) { snprintf(err, cap, "%s", why); return NULL; }
    char *body = NULL;
    if (a->recipe[0]) {   /* one of your saved prompts */
        SavedPrompt sp[64];
        int nsp = sprompts_load(sp, 64);
        for (int i = 0; i < nsp && !body; i++) if (!strcasecmp(sp[i].name, a->recipe)) body = strdup(sp[i].body);
        sp_free(sp, nsp);
        if (!body) { snprintf(err, cap, "Its recipe isn't one of your saved prompts (prompts.md): \"%s\".", a->recipe); return NULL; }
    }
    char actor[40];
    snprintf(actor, sizeof actor, "%s", g_actor);
    g_actor[0] = 0;   /* (the owner's) */
    HThread *t = thread_new(a->folder, NULL, a->agent[0] ? a->agent : "claude");
    snprintf(g_actor, sizeof g_actor, "%s", actor);
    if (!t) { free(body); snprintf(err, cap, "Couldn't start a thread there."); return NULL; }
    char *filled = ph_expand(body ? body : a->prompt, sprompt_value, t), *msg = automations_message(filled ? filled : body ? body : a->prompt, a->name);
    free(filled);
    free(body);
    snprintf(t->auto_name, sizeof t->auto_name, "%s", a->name);
    int ok = msg && thread_send(t, msg);
    free(msg);
    char date[32];
    time_t now = time(NULL);
    strftime(date, sizeof date, "%d %b %H:%M", localtime(&now));
    snprintf(t->title, sizeof t->title, "\xE2\x8F\xB0 %.60s (%s)", a->name, date);   /* after sending: sending names the thread */
    sautos_set(a->name, "last", NULL, (double)now);
    sautos_set(a->name, "thread", t->uid, 0);
    sautos_set(a->name, "result", ok ? "running" : "failed", 0);
    if (!ok) { t->auto_name[0] = 0; add_entry(t, "error", "The automation couldn't reach the agent.", 1); }
    t->ev_known = 0;
    save_index();
    return t;
}

static void sautos_tick(void)   /* what's due now: twice a minute */
{
    time_t now = time(NULL);
    if (now - g_auto_checked < 30) return;
    g_auto_checked = now;
    cJSON_Delete(g_auto_runs);   /* (read again: the owner's edits count) */
    g_auto_runs = NULL;
    Automation a[SAUTO_MAX];
    int n = sautos_load(a, SAUTO_MAX);
    for (int i = 0; i < n; i++) {
        if (!a[i].enabled || !sched_valid(a[i].schedule)) continue;
        double last = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(sautos_rec(a[i].name), "last"));
        if (last != last || last <= 0) { sautos_set(a[i].name, "last", NULL, (double)now); continue; }   /* first seen: its first slot comes later */
        if (!sched_due(a[i].schedule, (time_t)last, now)) continue;
        char err[700];
        if (!sauto_run(&a[i], err, sizeof err)) { sautos_set(a[i].name, "last", NULL, (double)now); sautos_set(a[i].name, "result", err, 0); }
    }
    automations_free(a, n);
}

static void sauto_turn_done(HThread *t)   /* its turn ended: a quiet result is set aside; the rest need you */
{
    char name[96];
    snprintf(name, sizeof name, "%s", t->auto_name);
    t->auto_name[0] = 0;
    char *rep = last_reply(t);
    int quiet = automations_quiet(rep), failed = !rep || !*rep;
    free(rep);
    sautos_set(name, "result", quiet ? "nothing to report" : failed ? "failed" : "reported", 0);
    if (quiet) { add_entry(t, "info", "Nothing to report: set aside.", 1); t->aside = 1; }
    else {
        add_entry(t, "info", failed ? "The automation didn't finish: worth a look." : "Automation finished: worth a look.", 1);
        t->auto_look = 1;
        if (g_nf.autos) { char what[200], *r2 = last_reply(t); snprintf(what, sizeof what, "automation finished: %.120s", name); snotify_needs(t, what, r2 && *r2 ? r2 : NULL); free(r2); }   /* (roadmap 115) */
    }
    t->ev_known = 0;
    save_index();
}

static cJSON *sautos_json(void)   /* the list, for /api/automations */
{
    Automation a[SAUTO_MAX];
    int n = sautos_load(a, SAUTO_MAX);
    time_t now = time(NULL);
    cJSON *o = cJSON_CreateObject(), *arr = cJSON_AddArrayToObject(o, "automations");
    char p[1100];
    cJSON_AddStringToObject(o, "file", sautos_path(p, sizeof p));
    for (int i = 0; i < n; i++) {
        cJSON *x = cJSON_CreateObject(), *r = sautos_rec(a[i].name);
        cJSON_AddStringToObject(x, "name", a[i].name);
        cJSON_AddStringToObject(x, "folder", a[i].folder);
        cJSON_AddStringToObject(x, "agent", a[i].agent[0] ? a[i].agent : "claude");
        cJSON_AddStringToObject(x, "schedule", a[i].schedule);
        if (a[i].recipe[0]) cJSON_AddStringToObject(x, "recipe", a[i].recipe);
        cJSON_AddBoolToObject(x, "enabled", a[i].enabled);
        const char *why = sauto_wrong(&a[i]);
        if (*why) cJSON_AddStringToObject(x, "wrong", why);
        double last = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(r, "last"));
        const char *res = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "result")), *tu = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "thread"));
        if (res) { cJSON_AddNumberToObject(x, "last_run", last == last ? last : 0); cJSON_AddStringToObject(x, "last_result", res); }
        { const HThread *lt = tu ? by_uid(tu) : NULL; if (lt) cJSON_AddNumberToObject(x, "thread", lt->id); }
        if (a[i].enabled && !*why) { time_t nx = sched_next_run(a[i].schedule, last == last && last > 0 ? (time_t)last : now, now); if (nx) cJSON_AddNumberToObject(x, "next_run", (double)nx); }
        cJSON_AddItemToArray(arr, x);
    }
    automations_free(a, n);
    return o;
}

static int g_md_thoughts;   /* the agent's reasoning in the markdown: asked for (roadmap 103) */
typedef struct { char *b; size_t len, cap; } SMd;
static void smd_add(SMd *m, const char *s)
{
    size_t n = strlen(s);
    if (m->len + n + 1 > m->cap) { size_t nc = m->cap ? m->cap * 2 : 8192; while (nc < m->len + n + 1) nc *= 2; char *nb = realloc(m->b, nc); if (!nb) return; m->b = nb; m->cap = nc; }
    memcpy(m->b + m->len, s, n + 1);
    m->len += n;
}
static void smd_when(long long at, char *out, size_t cap)
{
    time_t tt = (time_t)at;
    struct tm tmv;
    if (!at || !localtime_r(&tt, &tmv)) { out[0] = 0; return; }
    strftime(out, cap, "%Y-%m-%d %H:%M", &tmv);
}
static char *thread_export_md(const HThread *t, int thoughts)   /* the whole conversation, in the desktop's export's shape (roadmap 126) */
{
    SMd m = { 0 };
    char line[1400], when[40];
    smd_when((long long)time(NULL), when, sizeof when);
    snprintf(line, sizeof line, "# %s\n\n*%s \xC2\xB7 %s \xC2\xB7 exported %s*\n\n", t->title[0] ? t->title : "Thread", agent_name(t), t->folder, when);
    smd_add(&m, line);
    int agent_open = 0;   /* the agent's heading is written: its next replies and steps go under it */
    for (int i = 0; i < t->ne; i++) {
        const Entry *e = &t->e[i];
        if (!strcmp(e->role, "checkpoint") || !strcmp(e->role, "turn_ids")) continue;   /* (bookkeeping) */
        int mine = !e->who[0] || !strcmp(e->who, g_actor);
        if (!strcmp(e->role, "user")) {
            smd_when(e->at, when, sizeof when);
            snprintf(line, sizeof line, "### %.40s%s%s\n\n", mine ? "You" : e->who, when[0] ? " \xC2\xB7 " : "", when);
            smd_add(&m, line); smd_add(&m, e->text); smd_add(&m, "\n\n");
            agent_open = 0;
            continue;
        }
        if (!strcmp(e->role, "comment")) {
            snprintf(line, sizeof line, "**\xF0\x9F\x92\xAC %.40s** (comment): ", mine ? "You" : e->who);
            smd_add(&m, line); smd_add(&m, e->text); smd_add(&m, "\n\n");
            continue;
        }
        if (!strcmp(e->role, "assistant") || !strcmp(e->role, "tool") || !strcmp(e->role, "thought") || !strcmp(e->role, "cmd_output")) {
            if (!strcmp(e->role, "thought") && !thoughts) continue;
            if (!agent_open) { snprintf(line, sizeof line, "### %s\n\n", agent_name(t)); smd_add(&m, line); agent_open = 1; }
            if (!strcmp(e->role, "assistant")) { smd_add(&m, e->text); smd_add(&m, "\n\n"); }
            else if (!strcmp(e->role, "tool")) { smd_add(&m, "- **"); smd_add(&m, e->text); smd_add(&m, "**\n\n"); }
            else if (!strcmp(e->role, "cmd_output")) { smd_add(&m, "**What the command said:**\n\n```\n"); smd_add(&m, e->text); smd_add(&m, "\n```\n\n"); }
            else {   /* its reasoning: a quote */
                smd_add(&m, "> **Thinking:** ");
                for (const char *l = e->text; *l; ) {
                    const char *nl = strchr(l, '\n');
                    size_t L = nl ? (size_t)(nl - l) : strlen(l);
                    snprintf(line, sizeof line, "%.*s%s", (int)(L < 1300 ? L : 1300), l, nl ? "\n> " : "");
                    smd_add(&m, line);
                    l = nl ? nl + 1 : l + L;
                }
                smd_add(&m, "\n\n");
            }
            continue;
        }
        if (!strcmp(e->role, "error")) { smd_add(&m, "**Error:** "); smd_add(&m, e->text); smd_add(&m, "\n\n"); continue; }
        smd_add(&m, "*"); smd_add(&m, e->text);   /* what c3code said: the turn's end, what changed, a note */
        if (!mine) { snprintf(line, sizeof line, " (%.40s)", e->who); smd_add(&m, line); }
        smd_add(&m, "*\n\n");
    }
    return m.b ? m.b : strdup("");
}

static char *thread_markdown(const HThread *t)   /* the last 40 entries, in the shape the page renders */
{
    size_t cap = 4096, len = 0;
    char *b = malloc(cap);
    b[0] = 0;
    int from = t->ne;
    for (int k = 0; from > 0 && k < 40; ) { from--; if (g_md_thoughts || strcmp(t->e[from].role, "thought")) k++; }   /* (its reasoning, hidden, isn't one of them) */
    for (int i = from; i < t->ne; i++) {
        const Entry *e = &t->e[i];
        if (!strcmp(e->role, "checkpoint") || !strcmp(e->role, "turn_ids")) continue;
        if (!strcmp(e->role, "thought")) {   /* its reasoning (roadmap 103): a quote, as the desktop's export writes it */
            if (!g_md_thoughts) continue;
            size_t need = len + strlen(e->text) * 2 + 64;
            if (need > cap) { cap = need * 2; b = realloc(b, cap); }
            len += (size_t)snprintf(b + len, cap - len, "> **Thinking:** ");
            for (const char *l = e->text; *l; ) {
                const char *nl = strchr(l, '\n');
                int L = nl ? (int)(nl - l) : (int)strlen(l);
                len += (size_t)snprintf(b + len, cap - len, "%.*s%s", L, l, nl ? "\n> " : "");
                l = nl ? nl + 1 : l + L;
            }
            len += (size_t)snprintf(b + len, cap - len, "\n\n");
            continue;
        }   /* bookkeeping (a turn's starting point; the agent's own ids for it, roadmap 67b), not conversation */
        char by[64] = "";
        int other = e->who[0] && strcmp(e->who, g_actor);   /* someone else did it */
        if (!strcmp(e->role, "comment")) {   /* a teammate's comment */
            size_t need = len + strlen(e->text) + 96;
            if (need > cap) { cap = need * 2; b = realloc(b, cap); }
            len += (size_t)snprintf(b + len, cap - len, "**\xF0\x9F\x92\xAC %s** (comment): %s\n\n", other ? e->who : "You", e->text);
            continue;
        }
        if (!strcmp(e->role, "user") && other) { snprintf(by, sizeof by, "**%.40s**\n\n", e->who); }
        if (!strcmp(e->role, "info") && other) {   /* "Approved" ... by whom */
            size_t need = len + strlen(e->text) + 96;
            if (need > cap) { cap = need * 2; b = realloc(b, cap); }
            len += (size_t)snprintf(b + len, cap - len, "*%s (%s)*\n\n", e->text, e->who);
            continue;
        }
        const char *pre = by[0] ? by : !strcmp(e->role, "user") ? "**You**\n\n" : !strcmp(e->role, "tool") ? "- **" : !strcmp(e->role, "result") || !strcmp(e->role, "info") ? "*" : !strcmp(e->role, "error") ? "**Error:** " : !strcmp(e->role, "cmd_output") ? "**What the command said:**\n\n" : "";
        const char *post = !strcmp(e->role, "tool") ? "**" : !strcmp(e->role, "result") || !strcmp(e->role, "info") ? "*" : "";
        size_t need = len + strlen(e->text) + 64;
        if (need > cap) { cap = need * 2; b = realloc(b, cap); }
        if (!strcmp(e->role, "side_q")) {   /* a question on the side (roadmap 87b): set apart, as asked */
            need = len + strlen(e->text) + 120;
            if (need > cap) { cap = need * 2; b = realloc(b, cap); }
            len += (size_t)snprintf(b + len, cap - len, "**On the side** \xC2\xB7 *%s asked: %s*\n\n", other ? e->who : "You", e->text);
        } else if (!strcmp(e->role, "side") || !strcmp(e->role, "side_fail")) {   /* its answer, or why there isn't one */
            need = len + strlen(e->text) + 120;
            if (need > cap) { cap = need * 2; b = realloc(b, cap); }
            if (!strcmp(e->role, "side")) len += (size_t)snprintf(b + len, cap - len, "**On the side, %s answered:**\n\n%s\n\n", side_who(t), e->text);   /* (Codex's too, roadmap 94) */
            else len += (size_t)snprintf(b + len, cap - len, "**On the side, no answer:** %s\n\n", e->text);
        } else if (!strcmp(e->role, "diff")) {   /* an edit's diff, fenced, to render as one */
            need = len + strlen(e->text) + 32;
            if (need > cap) { cap = need * 2; b = realloc(b, cap); }
            len += (size_t)snprintf(b + len, cap - len, "```diff\n%s\n```\n\n", e->text);
        } else if (!strcmp(e->role, "plan")) {   /* the agent's checklist: "x " done, "> " now, "  " to do */
            need = len + strlen(e->text) * 2 + 64;
            if (need > cap) { cap = need * 2; b = realloc(b, cap); }
            len += (size_t)snprintf(b + len, cap - len, "**Plan**\n\n");
            for (const char *l = e->text; *l; ) {
                const char *nl = strchr(l, '\n');
                int L = nl ? (int)(nl - l) : (int)strlen(l);
                if (L >= 2) len += (size_t)snprintf(b + len, cap - len, "- [%c] %.*s%s\n", l[0] == 'x' ? 'x' : ' ', L - 2, l + 2, l[0] == '>' ? " *(now)*" : "");
                l = nl ? nl + 1 : l + L;
            }
            len += (size_t)snprintf(b + len, cap - len, "\n");
        } else if (!strcmp(e->role, "changes")) {   /* what the turn changed */
            need = len + strlen(e->text) + 16;
            if (need > cap) { cap = need * 2; b = realloc(b, cap); }
            len += (size_t)snprintf(b + len, cap - len, "*%s*\n\n", e->text);
        } else if (!strcmp(e->role, "tool")) {   /* "- **Read** `src/app.js`" */
            const char *sp = strchr(e->text, ' ');
            len += (size_t)snprintf(b + len, cap - len, "- **%.*s** `%s`\n\n", sp ? (int)(sp - e->text) : (int)strlen(e->text), e->text, sp ? sp + 1 : "");
        } else len += (size_t)snprintf(b + len, cap - len, "%s%s%s\n\n", pre, e->text, post);
    }
    return b;
}

/* ---------- the API (same as the Windows app's remote page, plus nothing it lacks) ---------- */

typedef struct { HttpReq r; char *body, *resp; size_t resp_len; PlSem *done; char who[40]; int admin; char pack_tmp[1100], pack_err[300]; } Job;   /* pack_*: a team pack fetched on the connection's thread (git takes seconds) */   /* who: who asked (admin: the server's owner) */
static char *reply(int status, cJSON *o, size_t *n) { char *s = cJSON_PrintUnformatted(o); char *r = http_response(status, "application/json; charset=utf-8", s, strlen(s), n); free(s); cJSON_Delete(o); return r; }
static char *err_reply(int status, const char *m, size_t *n) { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "error", m); return reply(status, o, n); }
static char *ok_reply(size_t *n) { cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", 1); return reply(200, o, n); }

static void api_main(void *arg)
{
    Job *j = arg;
    const HttpReq *r = &j->r;
    cJSON *in = j->body ? cJSON_Parse(j->body) : NULL;
    char q[24];
    int id = http_query_get(r->query, "id", q, sizeof q) ? atoi(q) : in ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "id")) : 0;
    HThread *t = id ? by_id(id) : NULL;
    snprintf(g_actor, sizeof g_actor, "%s", j->who);   /* who's asking (work/share_core): every entry they make carries it */
    g_admin = j->admin;
    static const char *k_owner_only[] = { "/api/board", "/api/backlog", "/api/batch", "/api/races", "/api/plugins/reload", "/api/spending", "/api/people", "/api/packs", "/api/team", "/api/local/", "/api/traces", "/api/trace_export", "/api/trace_view", "/api/trace_local", "/api/plain/settings", "/api/signin", "/api/plans", "/api/automations", "/api/notify", "/api/linear", "/api/doctor", "/api/routing", "/api/loops/triage/board", "/api/loops/triage/fix", "/api/loops/triage/label", NULL };
    int owner_only = !strcmp(r->path, "/api/plugins") && strcmp(r->method, "POST");
    for (int k = 0; k_owner_only[k] && !owner_only; k++) owner_only = !strncmp(r->path, k_owner_only[k], strlen(k_owner_only[k]));
    const char *why = NULL;
    int refused = 0;
    if (owner_only && !g_admin) { j->resp = err_reply(403, "Only the server's owner can do that here.", &j->resp_len); refused = 1; }
    else if (t && !owner_only && strcmp(r->path, "/api/new")) {   /* a thread's: what its sharing lets them do */
        int act = !strncmp(r->path, "/api/mirror/", 12) ? SA_MANAGE   /* a desktop's own: pushing and pulling */
                : !strcmp(r->method, "POST") ? (!strcmp(r->path, "/api/approve") || !strcmp(r->path, "/api/review_gate/answer") || !strcmp(r->path, "/api/ask/answer") ? SA_APPROVE : !strcmp(r->path, "/api/comment") || !strcmp(r->path, "/api/handoff") ? SA_COMMENT : !strcmp(r->path, "/api/share") || !strcmp(r->path, "/api/permissions/forget") || !strcmp(r->path, "/api/thread/repos") || !strcmp(r->path, "/api/thread/budget") || !strcmp(r->path, "/api/tests") || !strcmp(r->path, "/api/project_context") || !strcmp(r->path, "/api/project_settings") || !strcmp(r->path, "/api/procs") || !strcmp(r->path, "/api/procs/act") ? SA_MANAGE : SA_SEND) : SA_READ;   /* (a rule forgotten changes a settings file on this computer, roadmap 83b: whose thread it is) */
        static const char *k_on_mirror[] = { "/api/thread", "/api/outline", "/api/comment", "/api/send", "/api/stop", "/api/approve", "/api/share", "/api/mirror/", "/api/takeover", NULL };
        int fits = !t->mirror;
        for (int k = 0; k_on_mirror[k] && !fits; k++) fits = !strncmp(r->path, k_on_mirror[k], strlen(k_on_mirror[k])) && (r->path[strlen(k_on_mirror[k])] == 0 || k_on_mirror[k][strlen(k_on_mirror[k]) - 1] == '/');
        if (!fits && share_visible(t->share, is_owner(t), g_admin)) { j->resp = err_reply(400, "That's a desktop's thread: do that on the desktop, or take it over here.", &j->resp_len); refused = 1; }
        else if (!share_allows(t->share, is_owner(t), g_admin, act, &why)) {
            j->resp = share_visible(t->share, is_owner(t), g_admin) ? err_reply(403, why, &j->resp_len) : err_reply(404, "no such thread", &j->resp_len);   /* not theirs to see: not there */
            refused = 1;
        }
    }
    if (refused) ;
    else if (!strcmp(r->path, "/api/me")) {   /* who you are here */
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "name", g_actor);
        cJSON_AddBoolToObject(o, "admin", g_admin);
        char nmsg[400];
        if (sauth_notice(nmsg, sizeof nmsg) >= AH_SOON) cJSON_AddStringToObject(o, "notice", nmsg);   /* the sign-in, from a week before it ends (roadmap 32) */
        const AgentLimit *rl = slim_reached();
        if (rl) { char lm[400]; al_words(rl, (long long)time(NULL), lm, sizeof lm); cJSON_AddStringToObject(o, "limit", lm); }   /* a usage limit reached (roadmap 42b) */
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/signin/code") && !strcmp(r->method, "POST")) {   /* Claude Code's code, pasted back (roadmap 52b) */
        const char *c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "code"));
        if (!c || !si_code(&g_ssi, c)) j->resp = err_reply(400, "No sign-in is waiting for a code.", &j->resp_len);
        else { g_ssi_state = 2; ssi_write(); j->resp = reply(200, ssi_json(), &j->resp_len); }
    } else if (!strcmp(r->path, "/api/claude/fallback")) {   /* another model when Claude's fails (roadmap 90b): GET what's set and the models to choose; POST {"fallback": a model, or ""} (the owner's) */
        const cJSON *fv = in ? cJSON_GetObjectItemCaseSensitive(in, "fallback") : NULL;
        if (!strcmp(r->method, "POST") && !g_admin) j->resp = err_reply(403, "Only the server's owner can do that here.", &j->resp_len);
        else if (!strcmp(r->method, "POST") && (!cJSON_IsString(fv) || strlen(fv->valuestring) >= sizeof g_fallback || strpbrk(fv->valuestring, " \"\\'&|<>;"))) j->resp = err_reply(400, "fallback: one of Claude Code's models (\"sonnet\"...), or \"\" for none.", &j->resp_len);
        else {
            if (!strcmp(r->method, "POST") && strcmp(fv->valuestring, g_fallback)) {
                snprintf(g_fallback, sizeof g_fallback, "%s", fv->valuestring);
                save_index();
            }
            cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "models");
            cJSON_AddStringToObject(o, "fallback", g_fallback);
            ClModel l[CM_MAX];
            int n = g_claude_models ? cm_parse(g_claude_models, l, CM_MAX, NULL) : 0;
            static const char *const k_builtin[][2] = { { "opus", "Opus" }, { "sonnet", "Sonnet" }, { "haiku", "Haiku" } };   /* (until a session has said its own) */
            char said[400], nm[96];
            snprintf(nm, sizeof nm, "%s", g_fallback);
            for (int k = 0; k < (n ? n : 3); k++) if (!strcmp(n ? l[k].value : k_builtin[k][0], g_fallback)) snprintf(nm, sizeof nm, "%s", n ? l[k].name : k_builtin[k][1]);
            if (!g_fallback[0]) snprintf(said, sizeof said, "No other model when Claude's fails: a turn whose model is unavailable or overloaded stops. Each Claude Code session takes this when it next starts.");
            else snprintf(said, sizeof said, "When Claude's model fails (unavailable, not allowed, overloaded), a turn goes on with %s. Each Claude Code session takes this when it next starts.", nm);
            cJSON_AddStringToObject(o, "said", said);
            for (int k = 0; k < (n ? n : 3); k++) {
                cJSON *x = cJSON_CreateObject();
                cJSON_AddStringToObject(x, "value", n ? l[k].value : k_builtin[k][0]);
                cJSON_AddStringToObject(x, "name", n ? l[k].name : k_builtin[k][1]);
                cJSON_AddItemToArray(a, x);
            }
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/plans")) {   /* how much of each plan is used (roadmap 58b): asked when you look (both agents, a minute at most between), said once they answer */
        sp_ask();
        j->resp = reply(200, sp_json(), &j->resp_len);
    } else if (!strcmp(r->path, "/api/signin")) {   /* signing an agent in (roadmap 52b); POST {"agent":"claude"|"codex"} starts it */
        char e[300] = "";
        const char *a = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "agent"));
        if (!strcmp(r->method, "POST") && (!a || (strcmp(a, "claude") && strcmp(a, "codex")))) j->resp = err_reply(400, "Which agent? \"claude\" or \"codex\".", &j->resp_len);
        else if (!strcmp(r->method, "POST") && !ssi_start(!strcmp(a, "codex"), e, sizeof e)) { char m[400]; snprintf(m, sizeof m, "Couldn't start the agent to sign in (%s).", e); j->resp = err_reply(500, m, &j->resp_len); }
        else j->resp = reply(200, ssi_json(), &j->resp_len);
    } else if (!strcmp(r->path, "/api/agent_health")) {   /* the agents' sign-ins (roadmap 32); POST: check again now */
        if (!strcmp(r->method, "POST")) sauth_check();
        cJSON *hj = sauth_json();
        cJSON_AddItemToObject(hj, "limits", slim_json());   /* the agents' usage limits they've warned of or reached (roadmap 42b) */
        j->resp = reply(200, hj, &j->resp_len);
    } else if (!strncmp(r->path, "/api/people", 11)) {   /* the server's owner: the team (work/share_core) */
        const char *nm = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "name")) : NULL;
        const char *pwhy = NULL;
        if (!strcmp(r->path, "/api/people") && strcmp(r->method, "POST")) {
            cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "people");
            cJSON_AddStringToObject(o, "owner", g_owner_name);
            for (int k = 0; k < g_npeople; k++) cJSON_AddItemToArray(a, cJSON_CreateString(g_people[k].name));
            j->resp = reply(200, o, &j->resp_len);
        } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/people/add")) {
            unsigned char rnd[16];
            pl_random(rnd, sizeof rnd);
            int k = nm && !strcasecmp(nm, g_owner_name) ? (pwhy = "That's the server's owner's name.", -1) : people_add(g_people, &g_npeople, PEOPLE_MAX, nm, rnd, &pwhy);
            if (k < 0) j->resp = err_reply(400, pwhy, &j->resp_len);
            else {
                people_save();
                cJSON *o = cJSON_CreateObject();
                char link[200];
                snprintf(link, sizeof link, "http://<this server>:%d/?t=%s", g_port, g_people[k].token);
                cJSON_AddStringToObject(o, "name", g_people[k].name);
                cJSON_AddStringToObject(o, "token", g_people[k].token);   /* shown once: theirs to keep */
                cJSON_AddStringToObject(o, "link", link);
                j->resp = reply(200, o, &j->resp_len);
            }
        } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/people/remove")) {
            if (!people_remove(g_people, &g_npeople, nm)) j->resp = err_reply(404, "no one by that name", &j->resp_len);
            else { people_save(); j->resp = ok_reply(&j->resp_len); }   /* their token stops working */
        } else j->resp = err_reply(404, "no such endpoint", &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/mirror/new")) {   /* a desktop publishes a thread: its mirror here */
        const char *title = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "title")) : NULL, *agent = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "agent")) : NULL;
        const char *folder = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "folder")) : NULL;
        HThread *n = thread_new("/", NULL, "claude");   /* no agent runs here: the desktop's does */
        if (!n) j->resp = err_reply(500, "couldn't make it", &j->resp_len);
        else {
            n->mirror = 1;
            snprintf(n->title, sizeof n->title, "%.180s", title && *title ? title : "A desktop thread");
            snprintf(n->folder, sizeof n->folder, "%s", folder ? folder : "");   /* on the desktop's computer */
            if (agent) snprintf(n->agent, sizeof n->agent, "%.15s", agent);
            n->updated = (long long)time(NULL);
            save_index();
            cJSON *o = cJSON_CreateObject();
            cJSON_AddNumberToObject(o, "id", n->id);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strncmp(r->path, "/api/packs", 10)) {   /* team packs: the server's owner's (work/pack_core) */
        const char *nm = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "name")) : NULL;
        char m[700] = "";
        int code = 200;
        if (!strcmp(r->path, "/api/packs") && strcmp(r->method, "POST")) ;
        else if (strcmp(r->method, "POST")) { code = 405; snprintf(m, sizeof m, "POST, please"); }
        else if (!strcmp(r->path, "/api/packs/fetch")) {   /* fetched (on the connection's thread): what it brings, to accept or not */
            char *pj = j->pack_err[0] ? NULL : pack_file(j->pack_tmp, "pack.json");
            PackManifest pm;
            const cJSON *p;
            int dup = 0;
            if (j->pack_err[0]) { code = 400; snprintf(m, sizeof m, "%s", j->pack_err); }
            else if (!pack_manifest_parse(pj, &pm)) { code = 400; snprintf(m, sizeof m, "It isn't a team pack: %s.", pj ? pm.error : "there's no pack.json at its top"); pack_remove_dir(j->pack_tmp); }
            else {
                cJSON_ArrayForEach(p, g_spacks) dup |= !strcasecmp(spk(p, "name"), pm.name);
                if (dup) { code = 409; snprintf(m, sizeof m, "%s is added already: update it instead.", pm.name); pack_remove_dir(j->pack_tmp); }
                else {
                    if (g_pack_pending[0]) pack_remove_dir(g_pack_pending);   /* one waits at a time */
                    snprintf(g_pack_pending, sizeof g_pack_pending, "%s", j->pack_tmp);
                    cJSON *pb = cJSON_Parse(j->body ? j->body : "");
                    snprintf(g_pack_pending_src, sizeof g_pack_pending_src, "%s", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(pb, "source")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(pb, "source")) : "");
                    cJSON_Delete(pb);
                }
            }
            free(pj);
        } else if (!strcmp(r->path, "/api/packs/accept") || !strcmp(r->path, "/api/packs/reject")) {
            if (!g_pack_pending[0]) { code = 409; snprintf(m, sizeof m, "No team pack is waiting: fetch one first."); }
            else if (!strcmp(r->path, "/api/packs/reject")) { pack_remove_dir(g_pack_pending); g_pack_pending[0] = 0; snprintf(m, sizeof m, "Not added."); }
            else {
                char *pj = pack_file(g_pack_pending, "pack.json"), slug[80], fin[1200];
                PackManifest pm;
                pack_manifest_parse(pj, &pm);
                free(pj);
                pack_slug(pm.name, slug, sizeof slug);
                snprintf(fin, sizeof fin, "%s/packs/%s", g_data, slug);
                if (rename(g_pack_pending, fin)) { code = 409; snprintf(m, sizeof m, "Couldn't keep it (a folder named %s is in the packs folder already?).", slug); }
                else {
                    if (!g_spacks) g_spacks = cJSON_CreateArray();
                    cJSON *e = cJSON_CreateObject();
                    cJSON_AddStringToObject(e, "name", pm.name);
                    cJSON_AddStringToObject(e, "version", pm.version);
                    cJSON_AddStringToObject(e, "source", g_pack_pending_src);
                    cJSON_AddStringToObject(e, "dir", fin);
                    cJSON_AddArrayToObject(e, "rules");
                    cJSON_AddItemToArray(g_spacks, e);
                    g_pack_pending[0] = 0;
                    spack_apply(e);
                    snprintf(m, sizeof m, "Team pack added: %s %s.", pm.name, pm.version);
                }
            }
        } else if (!strcmp(r->path, "/api/packs/update")) {
            if (!cJSON_GetArraySize(g_spacks)) { code = 409; snprintf(m, sizeof m, "No team packs yet."); }
            else { spacks_check(); snprintf(m, sizeof m, "Looking for newer team packs\xE2\x80\xA6"); }
        } else if (!strcmp(r->path, "/api/packs/rules")) {   /* a pack's rules in this thread's project */
            HThread *rt = in ? by_id((int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "id"))) : NULL;
            char top[1024];
            cJSON *p, *pick = NULL;
            if (!rt || !spack_top(rt, top, sizeof top)) { code = 400; snprintf(m, sizeof m, "Which thread's project? (id)"); }
            else {
                cJSON_ArrayForEach(p, g_spacks) {
                    if (pick || (nm && strcasecmp(spk(p, "name"), nm))) continue;
                    char *ru = pack_file(spk(p, "dir"), "AGENTS.md");
                    int in_it = 0;
                    const cJSON *x;
                    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(p, "rules")) in_it |= cJSON_IsString(x) && !strcmp(x->valuestring, top);
                    if (ru && *ru && !in_it) pick = p;
                    free(ru);
                }
                if (!pick) { code = 409; snprintf(m, sizeof m, "No team pack has rules this project hasn't taken yet."); }
                else {
                    cJSON_AddItemToArray(cJSON_GetObjectItemCaseSensitive(pick, "rules"), cJSON_CreateString(top));
                    spack_apply(pick);
                    snprintf(m, sizeof m, "The %s team pack's rules are in this project's AGENTS.md now (CLAUDE.md imports it), and they follow the pack's updates.", spk(pick, "name"));
                    add_entry(rt, "info", m, 1);
                }
            }
        } else if (!strcmp(r->path, "/api/packs/remove")) {
            int idx = -1, i = 0;
            cJSON *p, *found = NULL;
            cJSON_ArrayForEach(p, g_spacks) { if (idx < 0 && nm && !strcasecmp(spk(p, "name"), nm)) { idx = i; found = p; } i++; }
            if (!found) { code = 404; snprintf(m, sizeof m, "No team pack by that name."); }
            else {
                const cJSON *x;
                cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(found, "rules")) if (cJSON_IsString(x)) pack_rules_apply(x->valuestring, spk(found, "name"), NULL, NULL);
                pack_remove_dir(spk(found, "dir"));
                snprintf(m, sizeof m, "Team pack removed: %s.", spk(found, "name"));
                cJSON_DeleteItemFromArray(g_spacks, idx);
                splugins_load();
                save_index();
            }
        } else { code = 404; snprintf(m, sizeof m, "no such endpoint"); }
        if (code != 200) j->resp = err_reply(code, m, &j->resp_len);
        else { cJSON *o = spacks_json(); if (m[0]) cJSON_AddStringToObject(o, "said", m); j->resp = reply(200, o, &j->resp_len); }
    } else if (!strcmp(r->path, "/api/procs") || !strcmp(r->path, "/api/procs/act")) {   /* background processes (roadmap 139): GET this thread's (with ?n=, one's output); POST {id, command}; act {id, n, act} */
        char nb[16] = "";
        const cJSON *cmdv = cJSON_GetObjectItemCaseSensitive(in, "command"), *nv = cJSON_GetObjectItemCaseSensitive(in, "n"), *av = cJSON_GetObjectItemCaseSensitive(in, "act");
        int want = cJSON_IsNumber(nv) ? nv->valueint : http_query_get(r->query, "n", nb, sizeof nb) ? atoi(nb) : 0;
        SBp *b = want && t ? sbp_by_n(want, t->id) : NULL;
        char err[200] = "";
        if (!t) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else if (t->mirror) j->resp = err_reply(400, "That's a desktop's thread: start it on the desktop.", &j->resp_len);
        else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/procs")) {
            const char *c = cJSON_IsString(cmdv) ? cmdv->valuestring : "";
            while (*c == ' ') c++;
            int slot = -1;
            for (int i = 0; i < MAX_SBP && slot < 0; i++) if (!g_sbp[i].used) slot = i;
            for (int i = 0; i < MAX_SBP && slot < 0; i++) if (!g_sbp[i].running) slot = i;   /* (one that exited makes room) */
            if (!*c || strlen(c) >= sizeof g_sbp[0].cmd || strchr(c, '\n')) j->resp = err_reply(400, "command: one line, what you'd type in a terminal there (npm run dev).", &j->resp_len);
            else if (slot < 0) j->resp = err_reply(409, "Too many background processes: stop one first.", &j->resp_len);
            else {
                SBp *nbp = &g_sbp[slot];
                if (nbp->used) { if (nbp->pp) { pl_proc_finish(nbp->pp, 1000); nbp->pp = NULL; } free(nbp->buf); pthread_mutex_destroy(&nbp->mu); }
                int g = nbp->gen;
                memset(nbp, 0, sizeof *nbp);
                nbp->gen = g;
                pthread_mutex_init(&nbp->mu, NULL);
                nbp->used = 1;
                nbp->n = ++g_sbp_seq;
                nbp->tid = t->id;
                snprintf(nbp->cmd, sizeof nbp->cmd, "%s", c);
                snprintf(nbp->folder, sizeof nbp->folder, "%s", t->folder);
                if (!sbp_launch(nbp, err, sizeof err)) { char m[400]; snprintf(m, sizeof m, "Couldn't start it: %s", err[0] ? err : "the shell didn't start"); nbp->used = 0; j->resp = err_reply(500, m, &j->resp_len); }
                else {
                    char m[1200];
                    snprintf(m, sizeof m, "Started a background process: `%.900s`.", nbp->cmd);
                    add_entry(t, "info", m, 1);
                    t->ev_known = 0;
                    cJSON *o = cJSON_CreateObject();
                    cJSON_AddNumberToObject(o, "n", nbp->n);
                    j->resp = reply(200, o, &j->resp_len);
                }
            }
        } else if (!strcmp(r->path, "/api/procs/act")) {
            const char *a = cJSON_GetStringValue(av);
            if (!b) j->resp = err_reply(404, "no such background process in this thread", &j->resp_len);
            else if (!a || (strcmp(a, "stop") && strcmp(a, "restart") && strcmp(a, "send"))) j->resp = err_reply(400, "act: stop, restart or send", &j->resp_len);
            else if (!strcmp(a, "stop")) { if (b->running) sbp_halt(b); j->resp = reply(200, cJSON_CreateObject(), &j->resp_len); }
            else if (!strcmp(a, "restart")) {
                if (b->pp) { pl_proc_kill(b->pp); b->code = pl_proc_finish(b->pp, 3000); b->pp = NULL; b->running = 0; }   /* (its end isn't said: it starts again) */
                if (!sbp_launch(b, err, sizeof err)) { char m[400]; snprintf(m, sizeof m, "Couldn't start it again: %s", err[0] ? err : "the shell didn't start"); j->resp = err_reply(500, m, &j->resp_len); }
                else { char m[1200]; snprintf(m, sizeof m, "Started `%.900s` again.", b->cmd); add_entry(t, "info", m, 1); t->ev_known = 0; j->resp = reply(200, cJSON_CreateObject(), &j->resp_len); }
            } else {   /* its last 150 lines go with your next message, in the desktop's words */
                int cut = 0;
                char *tail = sbp_tail(b, 150, &cut);
                size_t cap = (tail ? strlen(tail) : 0) + strlen(b->cmd) + 300;
                char *x = malloc(cap);
                if (x) snprintf(x, cap, "Output of the background process `%s` (%s, last %s lines):\n```\n%s\n```", b->cmd, b->running ? "still running" : "exited", cut ? "150" : "all", tail ? tail : "");
                free(tail);
                if (x && t->carry) { size_t L = strlen(t->carry) + strlen(x) + 3; char *y = malloc(L); if (y) { snprintf(y, L, "%s\n\n%s", t->carry, x); free(x); x = y; } }
                if (x) { free(t->carry); t->carry = x; }
                char m[1200];
                snprintf(m, sizeof m, "The output of `%.900s` goes to the agent with your next message.", b->cmd);
                add_entry(t, "info", m, 1);
                t->ev_known = 0;
                j->resp = reply(200, cJSON_CreateObject(), &j->resp_len);
            }
        } else {
            cJSON *o = cJSON_CreateObject(), *arr = cJSON_AddArrayToObject(o, "procs");
            for (int i = 0; i < MAX_SBP; i++) {
                SBp *x = &g_sbp[i];
                if (!x->used || x->tid != t->id) continue;
                cJSON *e = cJSON_CreateObject();
                cJSON_AddNumberToObject(e, "n", x->n);
                cJSON_AddStringToObject(e, "command", x->cmd);
                cJSON_AddStringToObject(e, "folder", x->folder);
                cJSON_AddBoolToObject(e, "running", x->running);
                if (!x->running) cJSON_AddNumberToObject(e, "code", x->code);
                cJSON_AddNumberToObject(e, "seconds", (double)((x->running ? time(NULL) : x->ended) - x->started));
                cJSON_AddItemToArray(arr, e);
            }
            if (want) {
                if (!b) { cJSON_Delete(o); o = NULL; j->resp = err_reply(404, "no such background process in this thread", &j->resp_len); }
                else { char *tail = sbp_tail(b, 0, NULL); cJSON_AddStringToObject(o, "output", tail ? tail : ""); free(tail); }
            }
            if (o) j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/replay")) {   /* the last turn, step by step (roadmap 138): the desktop's replay */
        if (!t) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else {
            int last_user = -1;
            for (int i = t->ne - 1; i >= 0 && last_user < 0; i--) if (!strcmp(t->e[i].role, "user")) last_user = i;
            TurnStep *st = NULL;
            int ns = t->rp_n ? turn_steps(t->rp_lines, 0, t->rp_n, &st) : 0;
            if (!ns && last_user >= 0) {   /* (after a restart: its steps from the thread, without what came back) */
                st = calloc((size_t)(t->ne - last_user) + 1, sizeof *st);
                for (int i = last_user + 1; st && i < t->ne; i++) {
                    if (!strcmp(t->e[i].role, "tool")) {
                        const char *x = t->e[i].text, *sp = strchr(x, ' ');
                        size_t wl = sp ? (size_t)(sp - x) : strlen(x);
                        TurnStep *s = &st[ns++];
                        s->kind = (wl == 4 && !strncmp(x, "Read", 4)) ? STEP_READ : ((wl == 4 && !strncmp(x, "Edit", 4)) || (wl == 6 && !strncmp(x, "Edited", 6))) ? STEP_EDIT
                                : ((wl == 5 && !strncmp(x, "Write", 5)) || (wl == 5 && !strncmp(x, "Wrote", 5))) ? STEP_WRITE : ((wl == 3 && !strncmp(x, "Ran", 3)) || (wl == 4 && !strncmp(x, "Bash", 4))) ? STEP_COMMAND : STEP_OTHER;
                        s->name = strdup(x);
                        if (sp && s->kind != STEP_OTHER) s->path = strdup(sp + 1);
                    } else if (!strcmp(t->e[i].role, "diff") && ns && !st[ns - 1].body) { st[ns - 1].body = strdup(t->e[i].text); st[ns - 1].lang = strdup("diff"); }
                }
            }
            if (last_user < 0 && !ns) j->resp = err_reply(400, "No turn to replay in this thread yet.", &j->resp_len);
            else if (!ns) j->resp = err_reply(400, "That turn has no steps to replay: the agent only answered.", &j->resp_len);
            else {
                cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "steps");
                cJSON_AddStringToObject(o, "title", t->title);
                for (int i = 0; i < ns; i++) {
                    const TurnStep *s = &st[i];
                    cJSON *x = cJSON_CreateObject();
                    int k = s->kind;
                    cJSON_AddStringToObject(x, "kind", k == STEP_READ ? "read" : k == STEP_EDIT ? "edit" : k == STEP_WRITE ? "write" : k == STEP_COMMAND ? "command" : "other");
                    cJSON_AddStringToObject(x, "word", k == STEP_READ ? "Read" : k == STEP_EDIT ? "Edited" : k == STEP_WRITE ? "Wrote" : k == STEP_COMMAND ? "Ran" : "Used");   /* (the desktop's words) */
                    cJSON_AddStringToObject(x, "name", s->name ? s->name : "");
                    cJSON_AddStringToObject(x, "path", s->path ? s->path : "");
                    cJSON_AddStringToObject(x, "body", s->body ? s->body : "");
                    cJSON_AddStringToObject(x, "lang", s->lang ? s->lang : "");
                    cJSON_AddStringToObject(x, "result", s->result ? s->result : "");
                    if (s->parent) cJSON_AddBoolToObject(x, "subagent", 1);
                    cJSON_AddItemToArray(a, x);
                }
                cJSON_AddBoolToObject(o, "undo", t->turn_ckpt[0] && !t->tn.busy);
                cJSON_AddBoolToObject(o, "busy", t->tn.busy != 0);
                j->resp = reply(200, o, &j->resp_len);
            }
            turn_steps_free(st, ns);
        }
    } else if (!strcmp(r->path, "/api/share_page")) {   /* the conversation as one web page (roadmap 137): the desktop's, from the export's Markdown */
        if (!t) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else {
            char *md = thread_export_md(t, 0), file[400];
            char *html = share_page_html(t->title, agent_name(t), t->model, t->folder, md, NULL);
            free(md);
            share_page_file(t->title, file, sizeof file);
            if (!html) j->resp = err_reply(500, "couldn't make the page", &j->resp_len);
            else {
                cJSON *o = cJSON_CreateObject();
                cJSON_AddStringToObject(o, "file", file);
                cJSON_AddStringToObject(o, "html", html);
                free(html);
                j->resp = reply(200, o, &j->resp_len);
            }
        }
    } else if (!strcmp(r->path, "/api/export")) {   /* the whole conversation as Markdown (roadmap 126): its file name and the text */
        char th[8] = "";
        if (!t) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else {
            char *md = thread_export_md(t, http_query_get(r->query, "thoughts", th, sizeof th) && th[0] == '1');
            char file[100];
            size_t k = 0;
            for (const char *c = t->title; *c && k < 80; c++) file[k++] = strchr("\\/:*?\"<>|\r\n\t", *c) ? '_' : *c;   /* (as the desktop names it) */
            if (t->title[k] && ((unsigned char)t->title[k] & 0xC0) == 0x80) {   /* cut inside a character: back to its start */
                while (k && ((unsigned char)file[k - 1] & 0xC0) == 0x80) k--;
                if (k) k--;
            }
            file[k] = 0;
            if (!k) snprintf(file, sizeof file, "thread");
            strcat(file, ".md");
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "file", file);
            cJSON_AddStringToObject(o, "markdown", md);
            free(md);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/routing")) {   /* model routing (roadmap 134, the owner's): GET it; POST {agent, quick, deep} ("" its own default) */
        if (!strcmp(r->method, "POST")) {
            const char *ag = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "agent")), *qk = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "quick")), *dp = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "deep"));
            static const char *const k_ag[] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot", NULL };
            int known = 0;
            for (int k = 0; ag && k_ag[k]; k++) if (!strcmp(ag, k_ag[k])) known = 1;
            if (!known || (qk && strlen(qk) > 95) || (dp && strlen(dp) > 95)) { j->resp = err_reply(400, "{\"agent\": \"claude\", \"codex\"..., \"quick\", \"deep\": model names (\"\" its own default)}", &j->resp_len); goto routing_done; }
            cJSON *e = cJSON_CreateObject();
            if (qk && *qk) cJSON_AddStringToObject(e, "quick", qk);
            if (dp && *dp) cJSON_AddStringToObject(e, "deep", dp);
            cJSON_DeleteItemFromObjectCaseSensitive(srouting(), ag);
            if (e->child) cJSON_AddItemToObject(srouting(), ag, e); else cJSON_Delete(e);
            char p[1100], *js = cJSON_Print(srouting());
            snprintf(p, sizeof p, "%s/routing.json", g_data);
            if (js) pl_write_file(p, js, strlen(js));
            free(js);
        }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddItemToObject(o, "routing", cJSON_Duplicate(srouting(), 1));
        j->resp = reply(200, o, &j->resp_len);
        routing_done:;
    } else if (!strcmp(r->path, "/api/doctor")) {   /* the agent doctor (roadmap 129, the owner's): POST runs it; GET says it, `running` until it's done */
        if (!strcmp(r->method, "POST") && !g_doc.running) { g_doc.running = 1; pl_thread_start(sdoc_worker, NULL); }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddBoolToObject(o, "running", g_doc.running);
        if (g_doc.md) { cJSON_AddStringToObject(o, "markdown", g_doc.md); cJSON_AddNumberToObject(o, "at", (double)g_doc.at); }
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/overview")) {   /* the changes across projects (roadmap 125): looked at on a worker; again after a minute, or refresh=1 */
        char rq[8] = "";
        int again = http_query_get(r->query, "refresh", rq, sizeof rq) && rq[0] == '1';
        if (again || (!g_ov.scanning && (!g_ov.at || (long long)time(NULL) - g_ov.at > 60))) sov_scan();
        cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "rows");
        cJSON_AddBoolToObject(o, "scanning", g_ov.scanning);
        int order[512], n = 0;
        for (int i = 0; i < g_ov.n && n < 512; i++) {   /* the ones the person can see, most recent first */
            HThread *x = by_id(g_ov.r[i].tid);
            if (!x || !share_visible(x->share, is_owner(x), g_admin)) continue;
            int k = n++;
            while (k > 0 && by_id(g_ov.r[order[k - 1]].tid)->updated < x->updated) { order[k] = order[k - 1]; k--; }
            order[k] = i;
        }
        for (int oi = 0; oi < n; oi++) {
            const SOvRow *rw = &g_ov.r[order[oi]];
            HThread *x = by_id(rw->tid);
            cJSON *row = cJSON_CreateObject();
            cJSON_AddStringToObject(row, "folder", rw->folder);
            cJSON_AddNumberToObject(row, "thread", x->id);
            cJSON_AddStringToObject(row, "title", x->title[0] ? x->title : "New thread");
            cJSON_AddBoolToObject(row, "busy", x->tn.busy);
            cJSON_AddStringToObject(row, "branch", rw->branch);
            cJSON_AddNumberToObject(row, "files", rw->files);
            cJSON_AddNumberToObject(row, "added", rw->add);
            cJSON_AddNumberToObject(row, "removed", rw->del);
            if (rw->spec_total) { cJSON_AddNumberToObject(row, "spec_done", rw->spec_done); cJSON_AddNumberToObject(row, "spec_total", rw->spec_total); }
            if (x->ci_last[0]) cJSON_AddStringToObject(row, "ci", x->ci_last);
            cJSON_AddItemToArray(a, row);
        }
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/history")) {   /* your past messages, in every thread you can see (roadmap 133; the desktop's Ctrl+R): newest first, each once */
        char hq[200] = "";
        http_query_get(r->query, "q", hq, sizeof hq);
        typedef struct { const char *text; long long at; int tid; } HHit;
        int nh = 0, ch = 256;
        HHit *h = malloc(sizeof *h * (size_t)ch);
        for (int i = 0; h && i < g_nt; i++) {
            HThread *x = g_t[i];
            if (x->judge_of || x->aside || x->tighten_of || x->team_planner || x->team_judge) continue;
            if (!share_visible(x->share, is_owner(x), g_admin)) continue;
            for (int e = 0; e < x->ne; e++) {
                const Entry *en = &x->e[e];
                if (strcmp(en->role, "user") || !en->text[0] || (en->who[0] && strcmp(en->who, g_actor))) continue;   /* (yours: what you sent) */
                if (hq[0] && !convo_find(en->text, hq, NULL)) continue;
                if (nh == ch) { ch *= 2; HHit *nb = realloc(h, sizeof *h * (size_t)ch); if (!nb) break; h = nb; }
                h[nh++] = (HHit){ en->text, en->at ? en->at : x->updated - (x->ne - e), x->id };
            }
        }
        for (int a1 = 1; a1 < nh; a1++) { HHit v = h[a1]; int b1 = a1; while (b1 > 0 && h[b1 - 1].at < v.at) { h[b1] = h[b1 - 1]; b1--; } h[b1] = v; }   /* newest first */
        cJSON *o = cJSON_CreateObject(), *arr = cJSON_AddArrayToObject(o, "messages");
        int out = 0;
        for (int k = 0; k < nh && out < 250; k++) {
            int dup = 0;
            for (int q2 = 0; q2 < k && !dup; q2++) dup = !strcmp(h[q2].text, h[k].text);
            if (dup) continue;
            HThread *x = by_id(h[k].tid);
            cJSON *m = cJSON_CreateObject();
            cJSON_AddStringToObject(m, "text", h[k].text);
            cJSON_AddNumberToObject(m, "thread", h[k].tid);
            cJSON_AddStringToObject(m, "title", x && x->title[0] ? x->title : "New thread");
            cJSON_AddNumberToObject(m, "at", (double)h[k].at);
            cJSON_AddItemToArray(arr, m);
            out++;
        }
        free(h);
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/search")) {   /* search inside conversations (work/convo_search, roadmap 124): the threads you can see that say it */
        char sq_[200] = "";
        http_query_get(r->query, "q", sq_, sizeof sq_);
        size_t qc = 0;
        for (const char *c = sq_; *c; c++) if (((unsigned char)*c & 0xC0) != 0x80) qc++;
        if (qc < 3) j->resp = err_reply(400, "Three or more characters to search for: ?q=", &j->resp_len);
        else {
            cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "threads");
            for (int i = g_nt - 1; i >= 0; i--) {
                HThread *x = g_t[i];
                if (x->judge_of || x->aside || x->tighten_of || x->team_planner || x->team_judge) continue;   /* (helpers, and what's set aside) */
                if (!share_visible(x->share, is_owner(x), g_admin)) continue;
                int hits = 0, first = -1;
                char sn[600] = "";
                for (int e = 0; e < x->ne; e++) {
                    if (!strcmp(x->e[e].role, "turn_ids")) continue;   /* (c3code's own) */
                    size_t at = 0;
                    int h = convo_find(x->e[e].text, sq_, &at);
                    if (!h) continue;
                    if (first < 0) { first = e; convo_snippet(x->e[e].text, at, sn, sizeof sn); }
                    hits += h;
                }
                if (!hits) continue;
                cJSON *hit = cJSON_CreateObject();
                cJSON_AddNumberToObject(hit, "id", x->id);
                cJSON_AddStringToObject(hit, "title", x->title[0] ? x->title : "New thread");
                cJSON_AddStringToObject(hit, "agent", agent_name(x));
                cJSON_AddNumberToObject(hit, "hits", hits);
                cJSON_AddStringToObject(hit, "snippet", sn);
                cJSON_AddNumberToObject(hit, "entry", first);
                cJSON_AddItemToArray(a, hit);
            }
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/away")) {   /* while you were away (work/away_digest, roadmap 123): since you last looked (peek=1: without counting this as looking), the last one's span again (again=1, as the desktop's command), or ?since= */
        static struct { char who[40]; long long at, prev; } seen[64];   /* per person: when they last looked; the span that look began at */
        static int nseen;
        long long now = (long long)time(NULL), since;
        int k = 0;
        while (k < nseen && strcmp(seen[k].who, g_actor)) k++;
        char sq[32] = "", pk[8] = "", ag[8] = "";
        int peek = http_query_get(r->query, "peek", pk, sizeof pk) && pk[0] == '1', again = http_query_get(r->query, "again", ag, sizeof ag) && ag[0] == '1';
        if (http_query_get(r->query, "since", sq, sizeof sq) && sq[0]) since = atoll(sq);
        else if (k < nseen && (again ? seen[k].prev : seen[k].at)) since = again ? seen[k].prev : seen[k].at;
        else since = now - 8 * 3600;   /* (never looked: the last eight hours, as the desktop) */
        if (since > now) since = now;
        if (!peek && !again && !sq[0]) {   /* looked: the next time is since now */
            if (k == nseen && nseen < 64) { snprintf(seen[nseen].who, sizeof seen[nseen].who, "%s", g_actor); nseen++; }
            if (k < nseen) { seen[k].prev = since; seen[k].at = now; }
        }
        AwayThread *at = calloc((size_t)g_nt + 1, sizeof *at);
        char ***lines = calloc((size_t)g_nt + 1, sizeof *lines);
        int na = 0;
        for (int i = 0; at && lines && i < g_nt; i++) {
            HThread *x = g_t[i];
            if (x->judge_of || x->aside || x->tighten_of || x->team_planner || x->team_judge) continue;   /* (helpers, and what's set aside) */
            if (!share_visible(x->share, is_owner(x), g_admin)) continue;
            AwayThread *a = &at[na];
            a->title = x->title[0] ? x->title : "New thread";
            a->agent = agent_name(x);
            if (x->tn.ask.id) { a->waits = AWAY_QUESTION; a->what = x->tn.ask.message ? x->tn.ask.message : ""; }
            else if (x->tn.appr.id) { a->waits = x->tn.appr.file ? AWAY_EDIT : AWAY_RUN; a->what = x->tn.appr.text ? x->tn.appr.text : ""; }
            int nl = 0;
            for (int e = 0; e < x->ne; e++) if (x->e[e].at >= since) nl++;
            if (!a->waits && !nl) continue;
            lines[na] = calloc((size_t)nl + 1, sizeof(char *));
            nl = 0;
            for (int e = 0; lines[na] && e < x->ne; e++) {   /* its entries since then, as the desktop's log says them */
                const Entry *en = &x->e[e];
                if (en->at < since) continue;
                const char *c3 = !strcmp(en->role, "result") ? "done" : !strcmp(en->role, "changes") ? "changes" : !strcmp(en->role, "error") ? "error" : NULL;
                if (!c3) continue;
                cJSON *o = cJSON_CreateObject();
                cJSON_AddStringToObject(o, "c3", c3);
                if (strcmp(c3, "done")) cJSON_AddStringToObject(o, "text", en->text);
                cJSON_AddNumberToObject(o, "c3ts", (double)en->at);
                lines[na][nl++] = cJSON_PrintUnformatted(o);
                cJSON_Delete(o);
            }
            a->lines = (const char *const *)lines[na];
            a->nlines = nl;
            na++;
        }
        AwayCounts c;
        char *md = away_digest(at, na, since, now, NULL, &c);
        for (int i = 0; i < na; i++) { for (int e = 0; lines[i] && e < at[i].nlines; e++) free(lines[i][e]); free(lines[i]); }
        free(at); free(lines);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "since", (double)since);
        cJSON_AddNumberToObject(o, "minutes", (double)((now - since) / 60));
        cJSON_AddNumberToObject(o, "needs", c.needs);
        cJSON_AddNumberToObject(o, "finished", c.finished);
        cJSON_AddNumberToObject(o, "problems", c.problems);
        cJSON_AddStringToObject(o, "markdown", md ? md : "Nothing happened while you were away.");
        cJSON_AddBoolToObject(o, "nothing", md == NULL);
        free(md);
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/threads")) {
        cJSON *a = cJSON_CreateArray();
        for (int i = g_nt - 1; i >= 0; i--) {
            HThread *x = g_t[i];
            if (x->judge_of) continue;   /* a race's judge: a helper, not a thread of yours */
            if (!share_visible(x->share, is_owner(x), g_admin)) continue;   /* not shared with them */
            if (x->aside) continue;   /* an automation's quiet result (roadmap 114): set aside */
            cJSON *o = cJSON_CreateObject();
            cJSON_AddNumberToObject(o, "id", x->id);
            cJSON_AddStringToObject(o, "owner", x->owner);
            cJSON_AddStringToObject(o, "share", share_level_name(x->share));
            cJSON_AddBoolToObject(o, "mine", is_owner(x));
            cJSON_AddStringToObject(o, "title", x->title[0] ? x->title : "New thread");
            if (x->repos[0]) cJSON_AddNumberToObject(o, "repos", repos_count(x->repos));   /* its other repositories, how many (roadmap 101) */
            cJSON_AddStringToObject(o, "agent", agent_name(x));
            if (x->local_ep[0]) cJSON_AddStringToObject(o, "local", x->local_ep);   /* on a local model (work/local_models) */
            if (x->model[0]) cJSON_AddStringToObject(o, "model", x->model);
            cJSON_AddStringToObject(o, "folder", x->folder);
            cJSON_AddStringToObject(o, "mode", x->mode);   /* (it follows the agent's, when it says: roadmap 40b) */
            cJSON_AddBoolToObject(o, "busy", x->tn.busy);
            if (x->retry_line && x->tn.busy) cJSON_AddStringToObject(o, "retrying", x->retry_line);   /* (roadmap 42b) */
            { char rw[300]; if (running_words(x, rw, sizeof rw)) cJSON_AddStringToObject(o, "running", rw); }   /* (roadmap 66b) */
            if (x->session_lost) cJSON_AddBoolToObject(o, "lost", 1);   /* (roadmap 43b) */
            { int nb = 0; for (int k = 0; k < x->tn.tasks.n; k++) nb += x->tn.tasks.t[k].state == AT_RUNNING && x->tn.tasks.t[k].background; if (nb) cJSON_AddNumberToObject(o, "background", nb); }   /* (roadmap 44b) */
            if (x->task_failed) cJSON_AddBoolToObject(o, "task_failed", 1);
            if (x->mcp_trouble) cJSON_AddBoolToObject(o, "mcp_trouble", 1);
            context_fill_json(o, x);   /* how full (roadmap 85b) */
            if (x->git_did[0]) { cJSON *g = cJSON_AddObjectToObject(o, "git_did"); cJSON_AddStringToObject(g, "words", x->git_did); cJSON_AddNumberToObject(g, "at", (double)x->git_did_at); }   /* what Claude Code last did to the repository, for c3 tui's status line (roadmap 91b) */
            if (x->declined > 0 && x->declined <= x->ne) { cJSON *dq = cJSON_AddObjectToObject(o, "declined"); cJSON_AddNumberToObject(dq, "entry", x->declined - 1); cJSON_AddStringToObject(dq, "text", x->e[x->declined - 1].text); }   /* (roadmap 72b) */
            cJSON_AddBoolToObject(o, "waiting", x->tn.appr.id != NULL || x->tn.ask.id != NULL || x->gate_state == 2);   /* an approval, an MCP server's question, or the review gate */
            if (x->auto_look) cJSON_AddBoolToObject(o, "auto_look", 1);   /* an automation's result worth a look (roadmap 114) */
            cJSON_AddNumberToObject(o, "done", x->done_state);   /* the definition of done: 0 none, 1 met, 2 not */
            cJSON_AddNumberToObject(o, "sandbox", x->sandbox);   /* -1 no policy; 0 none, 1 partial, 2 enforced */
            cJSON_AddStringToObject(o, "kind", project_kind(x->folder));   /* Node.js, Python... (work/onboarding): for the welcome */
            cJSON_AddNumberToObject(o, "updated", (double)x->updated);
            cJSON_AddItemToArray(a, o);
        }
        j->resp = reply(200, a, &j->resp_len);
    } else if (!strcmp(r->path, "/api/traces")) {   /* the owner's: whether turns are traced, with content or not; the days kept */
        if (!strcmp(r->method, "POST")) {
            const cJSON *rec = cJSON_GetObjectItemCaseSensitive(in, "record"), *con = cJSON_GetObjectItemCaseSensitive(in, "content");
            if (cJSON_IsBool(rec)) g_trace_on = cJSON_IsTrue(rec);
            if (cJSON_IsBool(con)) g_trace_content = cJSON_IsTrue(con);
            strace_save();
            for (int i = 0; i < g_nt; i++) if (g_t[i]->tn.trace || g_trace_on)   /* agents running now: from their next turn */
                turn_trace_on(&g_t[i]->tn, g_trace_on, g_trace_content, g_t[i]->agent, g_t[i]->uid, g_t[i]->folder, C3_VERSION, g_hostname);
        }
        cJSON *o = cJSON_CreateObject(), *days = cJSON_AddArrayToObject(o, "days");
        cJSON_AddBoolToObject(o, "record", g_trace_on);
        cJSON_AddBoolToObject(o, "content", g_trace_content);
        char dir[1100], **names = NULL;
        snprintf(dir, sizeof dir, "%s/traces", g_data);
        int nn = pl_list_dir(dir, 0, &names);
        for (int k = 0; k < nn; k++) {
            size_t L = strlen(names[k]);
            if (L > 6 && !strcmp(names[k] + L - 6, ".jsonl")) cJSON_AddItemToArray(days, cJSON_CreateString(names[k]));
            free(names[k]);
        }
        free(names);
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strncmp(r->path, "/api/trace_local", 16)) {   /* the owner's: a tracing tool on the server's machine (work/trace_local): what it takes, is it running, traces to it */
        const char *tool = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "tool")) : NULL, *given = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "url")) : NULL;
        const TraceLocalTool *tl = trace_local_find(tool);
        if (!strcmp(r->path, "/api/trace_local") && strcmp(r->method, "POST")) {
            cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "tools");
            for (int k = 0; k < trace_local_count(); k++) {
                const TraceLocalTool *x = trace_local_at(k);
                cJSON *e = cJSON_CreateObject();
                char *g = trace_local_guide(x);
                cJSON_AddStringToObject(e, "id", x->id);
                cJSON_AddStringToObject(e, "name", x->name);
                cJSON_AddStringToObject(e, "base", x->base);
                cJSON_AddBoolToObject(e, "keys", x->kind == TX_LANGFUSE);
                cJSON_AddStringToObject(e, "guide", g);
                free(g);
                cJSON_AddItemToArray(a, e);
            }
            j->resp = reply(200, o, &j->resp_len);
        } else if (!tl) j->resp = err_reply(400, "tool: langfuse, jaeger or phoenix", &j->resp_len);
        else if (!strcmp(r->path, "/api/trace_local/check")) {
            char msg[900];
            int ok = trace_local_check(tl, given, msg, sizeof msg);
            cJSON *o = cJSON_CreateObject();
            cJSON_AddBoolToObject(o, "ok", ok);
            cJSON_AddStringToObject(o, "message", msg);
            j->resp = reply(200, o, &j->resp_len);
        } else if (!strcmp(r->path, "/api/trace_local/use")) {   /* the preset (its keys: Langfuse's), for everything or a project; then is it running */
            TraceDest pre, d;
            char err[600] = "";
            if (!trace_local_preset(tl, given, &pre)) j->resp = err_reply(400, "url: an address (http://localhost:...)", &j->resp_len);
            else {
                cJSON *req = cJSON_CreateObject();
                cJSON_AddStringToObject(req, "kind", pre.kind == TX_LANGFUSE ? "langfuse" : "collector");
                if (pre.region[0]) cJSON_AddStringToObject(req, "region", pre.region);
                cJSON_AddStringToObject(req, "url", pre.url);
                const char *keys[] = { "public_key", "key", "key_env" };
                for (int k = 0; k < 3; k++) { const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, keys[k])); if (v) cJSON_AddStringToObject(req, keys[k], v); }
                const char *folder = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "folder"));
                if (folder && !*folder) folder = NULL;
                int was_any = trace_export_any(&g_stx);
                int ok = stx_from_request(req, folder ? trace_dest_own(&g_stx, folder) : &g_stx.all, &d, err, sizeof err);
                cJSON_Delete(req);
                if (ok && folder && !trace_dest_set_project(&g_stx, folder, &d)) { ok = 0; snprintf(err, sizeof err, "there's no room for another project's own setting"); }
                else if (ok && !folder) g_stx.all = d;
                memset(&d, 0, sizeof d);
                if (!ok) j->resp = err_reply(400, err, &j->resp_len);
                else {
                    if (!was_any) { char dir[1100]; snprintf(dir, sizeof dir, "%s/traces", g_data); pl_make_dir(dir); trace_cursor_to_end(dir); }
                    memset(&g_stxs, 0, sizeof g_stxs);
                    stx_save();
                    char chk[900], msg[1200];
                    int up = trace_local_check(tl, given, chk, sizeof chk);
                    snprintf(msg, sizeof msg, "Traces go to %s on the server's machine from now on. %s", tl->name, chk);
                    cJSON *o = cJSON_CreateObject();
                    cJSON_AddBoolToObject(o, "ok", 1);
                    cJSON_AddBoolToObject(o, "running", up);
                    cJSON_AddStringToObject(o, "message", msg);
                    j->resp = reply(200, o, &j->resp_len);
                }
            }
        } else j->resp = err_reply(404, "no such thing", &j->resp_len);
    } else if (!strncmp(r->path, "/api/trace_view", 15) && strcmp(r->method, "POST")) {   /* the owner's: the recorded turns (work/trace_view); one with its steps */
        char dir[1100], tq[400], tid[40] = "";
        snprintf(dir, sizeof dir, "%s/traces", g_data);
        TvFilter f;
        memset(&f, 0, sizeof f);
        if (http_query_get(r->query, "agent", tq, sizeof tq)) snprintf(f.agent, sizeof f.agent, "%.31s", tq);
        if (http_query_get(r->query, "project", tq, sizeof tq)) snprintf(f.project, sizeof f.project, "%s", tq);
        if (http_query_get(r->query, "day", tq, sizeof tq)) snprintf(f.day, sizeof f.day, "%.10s", tq);
        f.failed_only = http_query_get(r->query, "failed", tq, sizeof tq) && (tq[0] == '1' || tq[0] == 't');
        int limit = http_query_get(r->query, "limit", tq, sizeof tq) ? atoi(tq) : 200;
        if (limit < 1 || limit > 3000) limit = 200;
        TvList l;
        if (!strcmp(r->path, "/api/trace_view/turn")) {   /* ?trace=<its id>&day=<its day>: the turn, its steps, its prompt and reply if recorded */
            http_query_get(r->query, "trace", tid, sizeof tid);
            tv_load(dir, &f, 3000, &l);
            int k = 0;
            while (k < l.n && strcmp(l.t[k].trace_id, tid)) k++;
            if (k == l.n) j->resp = err_reply(404, "no such turn", &j->resp_len);
            else {
                TvList one = { &l.t[k], 1, 1, 0 };
                cJSON *o = tv_to_json(&one, 1);
                char *tl = tv_timeline(&l.t[k], 40);
                cJSON *t0 = cJSON_DetachItemFromArray(cJSON_GetObjectItemCaseSensitive(o, "turns"), 0);
                cJSON_AddStringToObject(t0, "timeline", tl);
                free(tl);
                cJSON_Delete(o);
                j->resp = reply(200, t0, &j->resp_len);
            }
        } else {   /* the list (newest first, up to limit), the totals, and what the filters can be */
            tv_load(dir, &f, limit, &l);
            cJSON *o = tv_to_json(&l, 0), *fa = cJSON_AddObjectToObject(o, "facets"), *a;
            TvList all;
            tv_load(dir, NULL, 3000, &all);
            char (*ag)[32] = calloc(64, 32), (*pr)[400] = calloc(64, 400), (*dy)[11] = calloc(60, 11);
            int na = tv_agents(&all, ag, 64), np = tv_projects(&all, pr, 64), nd = tv_days(dir, dy, 60);
            a = cJSON_AddArrayToObject(fa, "agents"); for (int k = 0; k < na; k++) cJSON_AddItemToArray(a, cJSON_CreateString(ag[k]));
            a = cJSON_AddArrayToObject(fa, "projects"); for (int k = 0; k < np; k++) cJSON_AddItemToArray(a, cJSON_CreateString(pr[k]));
            a = cJSON_AddArrayToObject(fa, "days"); for (int k = 0; k < nd; k++) cJSON_AddItemToArray(a, cJSON_CreateString(dy[k]));
            free(ag); free(pr); free(dy);
            tv_list_free(&all);
            j->resp = reply(200, o, &j->resp_len);
        }
        tv_list_free(&l);
    } else if (!strncmp(r->path, "/api/trace_export", 17)) {   /* the owner's: where traces go, for everything or a project; a test trace */
        char fq[700] = "", err[600] = "";
        const char *folder = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "folder")) : NULL;
        if (!folder && http_query_get(r->query, "folder", fq, sizeof fq) && fq[0]) folder = fq;
        if (folder && !*folder) folder = NULL;
        const TraceDest *eff = folder ? trace_dest_for(&g_stx, folder) : &g_stx.all;
        if (!strcmp(r->path, "/api/trace_export/test") && !strcmp(r->method, "POST")) {
            char msg[1200];
            TraceDest d = *eff;
            char *secret = d.sealed[0] ? stx_unseal(NULL, d.sealed) : NULL;
            int ok = d.kind != TX_OFF && trace_export_test(&d, secret, C3_VERSION, g_hostname, msg, sizeof msg);
            if (d.kind == TX_OFF) snprintf(msg, sizeof msg, "Traces aren't sent anywhere%s: choose where first.", folder ? " from this project" : "");
            if (secret) { memset(secret, 0, strlen(secret)); free(secret); }
            memset(&d, 0, sizeof d);
            cJSON *o = cJSON_CreateObject();
            cJSON_AddBoolToObject(o, "ok", ok);
            cJSON_AddStringToObject(o, "message", msg);
            j->resp = reply(200, o, &j->resp_len);
        } else if (!strcmp(r->path, "/api/trace_export") && !strcmp(r->method, "POST")) {
            int was_any = trace_export_any(&g_stx), ok = 1;
            if (folder && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "inherit"))) trace_dest_set_project(&g_stx, folder, NULL);   /* as for everything */
            else {
                TraceDest d;
                ok = stx_from_request(in, folder ? trace_dest_own(&g_stx, folder) : &g_stx.all, &d, err, sizeof err);
                if (ok && folder && !trace_dest_set_project(&g_stx, folder, &d)) { ok = 0; snprintf(err, sizeof err, "there's no room for another project's own setting"); }
                else if (ok && !folder) g_stx.all = d;
                memset(&d, 0, sizeof d);
            }
            if (!ok) j->resp = err_reply(400, err, &j->resp_len);
            else {
                if (!was_any && trace_export_any(&g_stx)) { char dir[1100]; snprintf(dir, sizeof dir, "%s/traces", g_data); pl_make_dir(dir); trace_cursor_to_end(dir); }   /* from now on */
                memset(&g_stxs, 0, sizeof g_stxs);
                stx_save();
                j->resp = ok_reply(&j->resp_len);
            }
        } else {
            cJSON *o = cJSON_CreateObject(), *pa;
            char where[600];
            trace_dest_describe(eff, where, sizeof where);
            cJSON_AddStringToObject(o, "where", where);
            cJSON_AddBoolToObject(o, "own", folder && trace_dest_own(&g_stx, folder));
            cJSON_AddItemToObject(o, "all", stx_dest_json(&g_stx.all));
            pa = cJSON_AddArrayToObject(o, "projects");
            for (int k = 0; k < g_stx.nproj; k++) { cJSON *x = stx_dest_json(&g_stx.proj[k].d); cJSON_AddStringToObject(x, "folder", g_stx.proj[k].folder); cJSON_AddItemToArray(pa, x); }
            cJSON_AddStringToObject(o, "status", g_stxs.last);
            cJSON_AddNumberToObject(o, "sent", g_stxs.sent);
            cJSON_AddNumberToObject(o, "pending", g_stxs.pending);
            cJSON_AddBoolToObject(o, "keys_refused", g_stxs.keys_refused);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/local") && strcmp(r->method, "POST")) {   /* the local model endpoints, and what each offers (asked now) */
        cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "endpoints");
        for (int i = 0; i < g_local.n; i++) {
            const LocalEndpoint *e = &g_local.e[i];
            cJSON *x = cJSON_CreateObject(), *ms = cJSON_AddArrayToObject(x, "models");
            cJSON_AddStringToObject(x, "name", e->name);
            cJSON_AddStringToObject(x, "kind", local_kind_name(e->kind));
            cJSON_AddStringToObject(x, "url", e->url);
            cJSON_AddBoolToObject(x, "local", local_host_private(e->url, NULL));
            char host[200], err[120];
            int port, https, status = 0;
            char *body = local_url_host(e->url, host, sizeof host, &port, &https) && !https ? http_request(host, port, "GET", local_models_path(e->kind), e->key[0] ? e->key : NULL, NULL, &status, err, sizeof err) : NULL;
            char (*names)[96] = calloc(32, 96);
            int nm = body && status == 200 ? local_models_parse(e->kind, body, names, 32) : 0;
            for (int k = 0; k < nm; k++) cJSON_AddItemToArray(ms, cJSON_CreateString(names[k]));
            cJSON_AddBoolToObject(x, "running", body && status == 200);
            free(names);
            free(body);
            cJSON_AddItemToArray(a, x);
        }
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->method, "POST") && (!strcmp(r->path, "/api/local/add") || !strcmp(r->path, "/api/local/remove"))) {   /* the owner's */
        char err[300];
        const char *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "name"));
        if (!strcmp(r->path, "/api/local/add")) {
            LocalEndpoint e;
            memset(&e, 0, sizeof e);
            snprintf(e.name, sizeof e.name, "%s", nm ? nm : "");
            e.kind = local_kind_parse(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "kind")));
            if (e.kind < 0) e.kind = LE_OPENAI;
            const char *u = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "url")), *k = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "key"));
            snprintf(e.url, sizeof e.url, "%s", u ? u : "");
            snprintf(e.key, sizeof e.key, "%s", k ? k : "");
            e.anthropic = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "anthropic"));
            if (!local_add(&g_local, &e, err, sizeof err)) j->resp = err_reply(400, err, &j->resp_len);
            else { slocal_save(); j->resp = ok_reply(&j->resp_len); }
        } else {
            int found = 0;
            for (int i = 0; nm && i < g_local.n; i++)
                if (!strcasecmp(g_local.e[i].name, nm)) { memmove(&g_local.e[i], &g_local.e[i + 1], sizeof g_local.e[0] * (size_t)(g_local.n - i - 1)); g_local.n--; found = 1; break; }
            cJSON *js = local_to_json(&g_local);   /* (the defaults put back) */
            char *sj = cJSON_PrintUnformatted(js);
            local_parse(&g_local, sj, err, sizeof err);
            free(sj);
            cJSON_Delete(js);
            slocal_save();
            j->resp = found ? ok_reply(&j->resp_len) : err_reply(404, "no such endpoint", &j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/new")) {
        const char *agent = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "agent")) : NULL;
        const char *folder = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "folder")) : NULL;
        const char *wtname = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "worktree")) : NULL;
        const char *mode = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "mode")) : NULL;
        char werr[320] = "";
        struct stat st;
        HThread *n = wtname && folder ? worktree_thread_new(folder, wtname, agent, mode, werr, sizeof werr) : thread_new(folder, mode, agent);   /* its own branch and folder (git/git_core) */
        const char *nmodel = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "model")) : NULL, *nlocal = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "local")) : NULL;
        if (n && nmodel) snprintf(n->model, sizeof n->model, "%s", nmodel);
        if (n && nlocal) snprintf(n->local_ep, sizeof n->local_ep, "%s", nlocal);
        if (!n && werr[0]) j->resp = err_reply(400, werr, &j->resp_len);
        else if (!n) j->resp = err_reply(400, folder && !stat(folder, &st) && S_ISDIR(st.st_mode) ? "unknown agent: claude, codex, grok, opencode, cursor, gemini, qwen, goose or copilot"
                                                                                                  : "that folder doesn't exist on this computer", &j->resp_len);
        else { cJSON *o = cJSON_CreateObject(); cJSON_AddNumberToObject(o, "id", n->id); if (n->wt_branch[0]) { cJSON_AddStringToObject(o, "branch", n->wt_branch); cJSON_AddStringToObject(o, "folder", n->folder); } j->resp = reply(200, o, &j->resp_len); }
    } else if (!strcmp(r->path, "/api/spending")) {   /* the last 30 days, by day, agent and project (work/usage_line) */
        enum { DAYS = 30, AG = 12, PJ = 64 };
        static double day[DAYS][AG], cell[DAYS][AG][PJ], ctok[DAYS][AG][PJ];   /* (cell, ctok: the CSV's rows, roadmap 130) */
        double agent_tot[AG] = { 0 }, proj_tot[PJ] = { 0 }, total = 0;
        char agents[AG][24], projs[PJ][64];
        int na = 0, np = 0;
        memset(day, 0, sizeof day);
        memset(cell, 0, sizeof cell);
        memset(ctok, 0, sizeof ctok);
        long long now = (long long)time(NULL);
        for (int i = 0; i < g_nt; i++) {
            HThread *x = g_t[i];
            const char *an = agent_name(x), *base = strrchr(x->folder, '/') ? strrchr(x->folder, '/') + 1 : x->folder;
            int a = 0, pj = 0;
            while (a < na && strcmp(agents[a], an)) a++;
            if (a == na) { if (na == AG) continue; snprintf(agents[na++], sizeof agents[0], "%s", an); }
            while (pj < np && strcmp(projs[pj], base)) pj++;
            if (pj == np) {   /* long names: cut; past the last but one, "(other projects)" (it was the last one's name: roadmap 130) */
                if (np == PJ - 1) snprintf(projs[np++], sizeof projs[0], "(other projects)");
                else if (np < PJ - 1) snprintf(projs[np++], sizeof projs[0], "%.63s", base);
                if (pj >= PJ - 1) pj = PJ - 1;
            }
            char p[1300];
            snprintf(p, sizeof p, "%s/%s.turns.jsonl", g_data, x->uid);
            char *all = pl_read_file(p, NULL);
            for (char *ln = all; ln && *ln; ) {
                char *nl = strchr(ln, '\n');
                if (nl) *nl = 0;
                double c, tk;
                long long ts;
                if (usage_line(ln, &c, &tk, &ts) && ts >= 0) {
                    int ago = usage_days_between(ts, now);
                    if (ago >= 0 && ago < DAYS) { day[ago][a] += c; agent_tot[a] += c; proj_tot[pj] += c; total += c; cell[ago][a][pj] += c; ctok[ago][a][pj] += tk; }
                }
                if (!nl) break;
                ln = nl + 1;
            }
            free(all);
        }
        cJSON *o = cJSON_CreateObject(), *d = cJSON_AddArrayToObject(o, "days"), *ag = cJSON_AddObjectToObject(o, "agents"), *pr = cJSON_AddObjectToObject(o, "projects");
        for (int k = 0; k < DAYS; k++) {   /* oldest first */
            int ago = DAYS - 1 - k;
            time_t when = (time_t)(now - (long long)ago * 86400);
            char date[16];
            strftime(date, sizeof date, "%Y-%m-%d", localtime(&when));
            cJSON *e = cJSON_CreateObject(), *by = cJSON_AddObjectToObject(e, "agents");
            cJSON_AddStringToObject(e, "date", date);
            for (int a = 0; a < na; a++) if (day[ago][a] > 0) cJSON_AddNumberToObject(by, agents[a], day[ago][a]);
            cJSON_AddItemToArray(d, e);
        }
        for (int a = 0; a < na; a++) cJSON_AddNumberToObject(ag, agents[a], agent_tot[a]);
        for (int pj = 0; pj < np; pj++) if (proj_tot[pj] > 0) cJSON_AddNumberToObject(pr, projs[pj], proj_tot[pj]);
        cJSON_AddNumberToObject(o, "total", total);
        cJSON *rows = cJSON_AddArrayToObject(o, "rows");   /* each day, agent and project: the desktop's CSV's rows (roadmap 130), oldest first */
        for (int k = 0; k < DAYS; k++) {
            int ago = DAYS - 1 - k;
            time_t when = (time_t)(now - (long long)ago * 86400);
            char date[16];
            strftime(date, sizeof date, "%Y-%m-%d", localtime(&when));
            for (int a = 0; a < na; a++)
                for (int pj = 0; pj < np; pj++) {
                    if (cell[ago][a][pj] <= 0 && ctok[ago][a][pj] <= 0) continue;
                    cJSON *rw = cJSON_CreateObject();
                    cJSON_AddStringToObject(rw, "date", date);
                    cJSON_AddStringToObject(rw, "agent", agents[a]);
                    cJSON_AddStringToObject(rw, "project", projs[pj]);
                    cJSON_AddNumberToObject(rw, "cost", cell[ago][a][pj]);
                    cJSON_AddNumberToObject(rw, "tokens", ctok[ago][a][pj]);
                    cJSON_AddItemToArray(rows, rw);
                }
        }
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/loops") && strcmp(r->method, "POST")) {   /* every loop (work/loop_core) */
        cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "loops");
        for (int i = 0; i < 16; i++) if (g_loops[i].used) cJSON_AddItemToArray(a, sloop_json(&g_loops[i]));
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/loops/report") || !strcmp(r->path, "/api/loops/back")) {   /* a goal's report; going back to one of its checkpoints */
        char lq[24];
        int lid = http_query_get(r->query, "loop", lq, sizeof lq) ? atoi(lq) : in ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "loop")) : 0;
        SLoop *L = sloop_by_id(lid);
        HThread *lt = L ? by_id(L->tid) : NULL;
        if (!L || !L->gc || !lt || !share_visible(lt->share, is_owner(lt), g_admin)) j->resp = err_reply(404, "no such goal", &j->resp_len);
        else if (!strcmp(r->path, "/api/loops/report")) {
            sgoal_write_report(L);
            char p[1200];
            sgoal_report_path(L, p, sizeof p);
            char *md = pl_read_file(p, NULL);
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "markdown", md ? md : "");
            free(md);
            j->resp = reply(200, o, &j->resp_len);
        } else if (strcmp(r->method, "POST") || !share_allows(lt->share, is_owner(lt), g_admin, SA_SEND, NULL)) j->resp = err_reply(403, "Going back is for whoever can send in its thread.", &j->resp_len);
        else if (sloop_active(L)) j->resp = err_reply(409, "Pause the goal first.", &j->resp_len);
        else {
            int k = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "checkpoint")) - 1;
            char err[300], m[300];
            if (!goal_rollback(L->gc, lt->folder, k, err, sizeof err)) j->resp = err_reply(400, err, &j->resp_len);
            else {
                snprintf(m, sizeof m, "Back at checkpoint %d (%s, turn %d). Resume the goal to go on from there.", k + 1, L->gc->cp[k].sha, L->gc->cp[k].iter);
                add_entry(lt, "info", m, 1);
                lt->ev_known = 0;
                sgoal_write_report(L);
                save_index();
                j->resp = reply(200, sloop_json(L), &j->resp_len);
            }
        }
    } else if (!strcmp(r->method, "POST") && (!strcmp(r->path, "/api/loops/pause") || !strcmp(r->path, "/api/loops/stop"))) {
        SLoop *L = in ? sloop_by_id((int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "loop"))) : NULL;
        if (!L) j->resp = err_reply(404, "no such loop", &j->resp_len);
        else {
            if (!strcmp(r->path, "/api/loops/stop")) { if (sloop_active(L) || L->core.state == LCS_PAUSED) { L->awaiting = 0; sloop_finish(L, LCS_STOPPED, "stopped by you"); } }
            else sloop_pause_resume(L);   /* pause, or resume (approving UPER's plan) */
            j->resp = reply(200, sloop_json(L), &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/board")) {   /* the cards by column (work/board_core), one project or all */
        char proj[1024];
        j->resp = reply(200, board_json(http_query_get(r->query, "project", proj, sizeof proj) ? proj : NULL), &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strncmp(r->path, "/api/backlog", 12)) {   /* add, edit, remove a backlog card */
        const char *text = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "text")) : NULL, *folder = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "folder")) : NULL;
        int idx = in ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "index")) : -1, ok;
        if (!strcmp(r->path, "/api/backlog")) {
            HThread *ft = folder ? NULL : by_id(id);   /* no folder: the thread's project */
            ok = text && *text && (folder || ft);
            if (ok) backlog_add(&g_backlog, text, folder ? folder : ft->wt_main[0] ? ft->wt_main : ft->folder);
        } else if (!strcmp(r->path, "/api/backlog/edit")) ok = backlog_edit(g_backlog, idx, text);
        else if (!strcmp(r->path, "/api/backlog/remove")) ok = backlog_remove(g_backlog, idx);
        else ok = -1;
        if (ok == -1) j->resp = err_reply(404, "no such endpoint", &j->resp_len);
        else if (!ok) j->resp = err_reply(400, !strcmp(r->path, "/api/backlog") ? "the task and its folder (or a thread's id), please" : "no such backlog card (or no text)", &j->resp_len);
        else { save_index(); j->resp = reply(200, board_json(NULL), &j->resp_len); }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/board/move")) {
        char m[400];
        int started = 0, ok = in ? board_move(in, m, sizeof m, &started) : 0;
        if (!ok) j->resp = err_reply(409, m[0] ? m : "which card, and where?", &j->resp_len);
        else { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "message", m); if (started) cJSON_AddNumberToObject(o, "thread", started); j->resp = reply(200, o, &j->resp_len); }
    } else if (!strncmp(r->path, "/api/team", 9) && (!r->path[9] || r->path[9] == '/')) {   /* an agent team: plan, start, stop, resume, finish */
        const char *m = NULL;
        int code = 200;
        if (!strcmp(r->path, "/api/team") && strcmp(r->method, "POST")) { j->resp = reply(200, steam_json(), &j->resp_len); goto team_done; }
        if (strcmp(r->method, "POST")) { code = 405; m = "POST"; }
        else if (!strcmp(r->path, "/api/team/plan")) {
            const char *goal = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "goal")), *folder = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "folder"));
            const char *plan = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "plan"));
            HThread *ft = folder ? NULL : by_id(id);
            char top[1024];
            const char *where = folder ? folder : ft ? (ft->wt_main[0] ? ft->wt_main : ft->folder) : NULL;
            if (g_steam.active) { code = 409; m = "An agent team is running already: one at a time."; }
            else if (g_steam_planning) { code = 409; m = "The planner is still at work."; }
            else if (!goal || !*goal) { code = 400; m = "goal: what the team is to do"; }
            else if (!where || !git_toplevel(where, top, sizeof top)) { code = 400; m = "An agent team needs a git repository (folder, or a thread's id): each task gets its own worktree."; }
            else {
                snprintf(g_steam_goal, sizeof g_steam_goal, "%s", goal);
                snprintf(g_steam_folder, sizeof g_steam_folder, "%s", top);
                free(g_steam_plan);
                g_steam_plan = NULL;
                g_steam_err[0] = 0;
                if (plan) g_steam_plan = strdup(plan);   /* your own plan: no planner */
                else {
                    const char *agent = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "agent"));
                    const char *ag[9];
                    int na = steam_agents(ag, agent ? agent : sexe_found(g_claude) || !ft ? "claude" : ft->agent);   /* Claude plans, read-only, when it's here */
                    HThread *sc = thread_new(top, !strcmp(ag[0], "claude") ? "plan" : NULL, ag[0]);
                    if (!sc) { code = 400; m = "couldn't start the planner"; }
                    else {
                        sc->judge_of = -1;   /* a helper: not listed, not saved */
                        sc->team_planner = 1;
                        snprintf(sc->title, sizeof sc->title, "Agent team planner");
                        char *pr = team_plan_prompt(goal, ag, na);
                        g_steam_planning = thread_send(sc, pr) ? sc->id : 0;
                        free(pr);
                        if (!g_steam_planning) { code = 500; m = "couldn't reach the agent to plan it"; }
                    }
                }
            }
        } else if (!strcmp(r->path, "/api/team/start")) {
            const char *plan = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "plan"));
            const cJSON *pp = cJSON_GetObjectItemCaseSensitive(in, "parallel");
            char err[400];
            const char *ag[9];
            int na = steam_agents(ag, "claude");
            if (g_steam.active) { code = 409; m = "An agent team is running already: one at a time."; }
            else if (!plan && !g_steam_plan) { code = 409; m = "No plan yet: POST /api/team/plan first."; }
            else if (!team_plan_parse(&g_steam, plan ? plan : g_steam_plan, ag, na, err, sizeof err)
                     || !team_start(&g_steam, g_steam_folder, g_steam_goal, cJSON_IsNumber(pp) && pp->valueint >= 1 ? (pp->valueint > 6 ? 6 : pp->valueint) : 2, '/',
                                    (unsigned long)(pl_now_ms() % 100000), err, sizeof err)) { code = 400; snprintf(g_steam_err, sizeof g_steam_err, "%.299s", err); m = g_steam_err; }
            else { free(g_steam_plan); g_steam_plan = NULL; g_steam_err[0] = 0; steam_pump(); save_index(); }
        } else if (!strcmp(r->path, "/api/team/discard")) {
            if (g_steam.active) { code = 409; m = "The team is running: stop it, then merge what landed."; }
            else { free(g_steam_plan); g_steam_plan = NULL; g_steam_err[0] = 0; team_clear(&g_steam); save_index(); }
        } else if (!g_steam.active) { code = 409; m = "No agent team is running."; }
        else if (!strcmp(r->path, "/api/team/stop")) { team_stop(&g_steam); save_index(); }
        else if (!strcmp(r->path, "/api/team/resume")) { team_resume(&g_steam); steam_pump(); save_index(); }
        else if (!strcmp(r->path, "/api/team/finish")) {
            if (team_running(&g_steam)) { code = 409; m = "Some tasks are still running: stop the team and wait for them, then merge."; }
            else { team_finish(&g_steam); save_index(); }
        } else { code = 404; m = "no such endpoint"; }
        if (m) j->resp = err_reply(code, m, &j->resp_len);
        else j->resp = reply(code, steam_json(), &j->resp_len);
    team_done:;
    } else if (!strcmp(r->method, "POST") && !strncmp(r->path, "/api/batch", 10)) {   /* a task batch: start, stop, resume */
        const char *m = NULL;
        int code = 200;
        if (!strcmp(r->path, "/api/batch")) {
            const char *tasks = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "tasks")) : NULL, *folder = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "folder")) : NULL;
            const char *agent = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "agent")) : NULL;
            HThread *ft = folder ? NULL : by_id(id);
            int nq, nr;
            batch_core_counts(&g_sbatch, &nq, &nr, NULL, NULL);
            if (g_sbatch.active && (nq || nr)) { code = 409; m = "A task batch is already running. Stop it first."; }
            else if (!folder && !ft) { code = 400; m = "where? (folder, or a thread's id)"; }
            else {
                BatchCore nb = { 0 };
                if (!tasks || batch_core_set_lines(&nb, tasks) < 1) { code = 400; m = "the tasks, one per line, please"; batch_core_clear(&nb); }
                else {
                    batch_core_clear(&g_sbatch);
                    g_sbatch = nb;
                    snprintf(g_sbatch.folder, sizeof g_sbatch.folder, "%s", folder ? folder : ft->wt_main[0] ? ft->wt_main : ft->folder);
                    snprintf(g_sbatch.agent, sizeof g_sbatch.agent, "%s", agent ? agent : ft ? ft->agent : "claude");
                    const cJSON *pp = cJSON_GetObjectItemCaseSensitive(in, "parallel");
                    g_sbatch.parallel = cJSON_IsNumber(pp) && pp->valueint >= 1 ? (pp->valueint > 8 ? 8 : pp->valueint) : 2;
                    g_sbatch.worktrees = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(in, "worktrees"));   /* each task in its own worktree, in git */
                    g_sbatch.active = 1;
                    sbatch_pump();
                }
            }
        } else if (!strcmp(r->path, "/api/batch/stop")) {
            if (!g_sbatch.active) { code = 409; m = "No task batch is running."; }
            else { batch_core_stop(&g_sbatch); g_sbatch.held = 0; sbatch_pump(); }   /* running turns finish; nothing new starts */
        } else if (!strcmp(r->path, "/api/batch/resume")) {
            if (!g_sbatch.active || !g_sbatch.held) { code = 409; m = "No held task batch to resume."; }
            else { g_sbatch.held = 0; sbatch_pump(); }
        } else { code = 404; m = "no such endpoint"; }
        if (m) j->resp = err_reply(code, m, &j->resp_len);
        else { cJSON *o = board_json(NULL); j->resp = reply(200, o, &j->resp_len); }
    } else if (!strcmp(r->path, "/api/plugins") && strcmp(r->method, "POST")) {   /* what's loaded, and what isn't and why */
        j->resp = reply(200, splugins_json(), &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/plugins/reload")) {
        splugins_load();
        j->resp = reply(200, splugins_json(), &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/plugins/run")) {   /* a command: trust first, then in the background */
        char m[2400];
        HThread *pt = in && cJSON_GetObjectItemCaseSensitive(in, "id") ? by_id(id) : NULL;
        int st = in ? splug_run(pt, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "plugin")), (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "command")),
                                cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "trust")), m, sizeof m) : 0;
        if (st == 2) { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "error", m); cJSON_AddBoolToObject(o, "needs_trust", 1); j->resp = reply(409, o, &j->resp_len); }
        else if (!st) j->resp = err_reply(400, in ? m : "which plugin, which command?", &j->resp_len);
        else { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "message", m); j->resp = reply(200, o, &j->resp_len); }
    } else if (!strcmp(r->path, "/api/linear")) {   /* Linear (roadmap 116): GET whether it's connected, as whom; POST {key} checks it with Linear and keeps it ("" forgets it) */
        if (!strcmp(r->method, "POST")) {
            const char *k = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "key"));
            if (!k) { j->resp = err_reply(400, "The key: {\"key\": \"lin_api_...\"}, or \"\" to forget it.", &j->resp_len); goto lin_done; }
            if (!*k) { g_lin.key[0] = g_lin.name[0] = g_lin.err[0] = 0; free(g_lin.issues); g_lin.issues = NULL; slin_save(); }
            else if (strlen(k) >= sizeof g_lin.key || strpbrk(k, " \r\n\t")) { j->resp = err_reply(400, "That isn't a Linear key.", &j->resp_len); goto lin_done; }
            else { g_lin.checking = 1; g_lin.err[0] = 0; slin_start(SLIN_CHECK, 0, k, NULL, NULL, NULL); }
        }
        j->resp = reply(!strcmp(r->method, "POST") && g_lin.checking ? 202 : 200, slin_json(), &j->resp_len);
        lin_done:;
    } else if (!strcmp(r->path, "/api/linear/issues")) {   /* your open issues ({team}: a team's), asked of Linear, again after a minute */
        char tm[40] = "", rq[8] = "";
        http_query_get(r->query, "team", tm, sizeof tm);
        int again = http_query_get(r->query, "refresh", rq, sizeof rq) && rq[0] == '1';
        if (!g_lin.key[0]) j->resp = err_reply(409, "Linear isn't connected: POST /api/linear {key} first.", &j->resp_len);
        else {
            if (!g_lin.asking && (!g_lin.issues || again || strcmp(tm, g_lin.team) || time(NULL) - g_lin.issues_at > 60)) { g_lin.asking = 1; free(g_lin.issues); g_lin.issues = NULL; slin_start(SLIN_ISSUES, 0, NULL, NULL, tm, NULL); }
            cJSON *o = cJSON_CreateObject();
            if (g_lin.asking) cJSON_AddBoolToObject(o, "asking", 1);
            else if (!g_lin.issues) cJSON_AddStringToObject(o, "error", g_lin.err);
            else {
                cJSON *src = cJSON_Parse(g_lin.issues), *a = cJSON_AddArrayToObject(o, "issues"), *x;
                cJSON_ArrayForEach(x, src) {
                    cJSON *y = cJSON_CreateObject();
                    const char *v;
#define LS(k) if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, k)))) cJSON_AddStringToObject(y, k, v)
                    LS("identifier"); LS("title"); LS("url");
#undef LS
                    if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(x, "state"), "name")))) cJSON_AddStringToObject(y, "state", v);
                    if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(x, "team"), "key")))) cJSON_AddStringToObject(y, "team", v);
                    cJSON_AddItemToArray(a, y);
                }
                cJSON_Delete(src);
                if (g_lin.team[0]) cJSON_AddStringToObject(o, "team", g_lin.team);
            }
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && (!strcmp(r->path, "/api/linear/spec_send") || !strcmp(r->path, "/api/linear/spec_add") || !strcmp(r->path, "/api/linear/done"))) {   /* Linear and the spec; a thread's issue Done (roadmap 122) */
        HThread *lt = by_id(id);
        const char *tm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "team")), *is = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "issue"));
        if (!g_lin.key[0]) j->resp = err_reply(409, "Linear isn't connected: POST /api/linear {key} first.", &j->resp_len);
        else if (!lt) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else if (!strcmp(r->path, "/api/linear/done")) {
            if (!lt->linear_id[0]) j->resp = err_reply(409, "This thread isn't on a Linear issue.", &j->resp_len);
            else { slin_card_done(lt); cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "issue", lt->linear_id); j->resp = reply(202, o, &j->resp_len); }
        } else if (!strcmp(r->path, "/api/linear/spec_add")) {
            int good = is && *is && strlen(is) < 40;
            for (const char *c = is; good && *c; c++) good = isalnum((unsigned char)*c) || *c == '-' || *c == '_';
            if (!good) j->resp = err_reply(400, "Which issue: {\"issue\": \"ENG-42\"}.", &j->resp_len);
            else { slin_start(SLIN_SUBSPEC, lt->id, NULL, is, NULL, NULL); cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "adding", 1); j->resp = reply(202, o, &j->resp_len); }
        } else {
            SpecInfo si;
            char sp[1100], top[1024];
            if (!tm || !*tm || strlen(tm) > 20) j->resp = err_reply(400, "Which team: {\"team\": \"ENG\"} (its key).", &j->resp_len);
            else if (!sspec_read(lt, &si, sp, sizeof sp) || !si.total) j->resp = err_reply(409, "This project has no SPEC.md with items yet.", &j->resp_len);
            else {
                if (!git_toplevel(lt->folder, top, sizeof top)) snprintf(top, sizeof top, "%s", lt->folder);
                SLin *jj = calloc(1, sizeof *jj);
                jj->kind = SLIN_SPEC_SEND;
                jj->tid = lt->id;
                slin_conn(&jj->c);
                snprintf(jj->team, sizeof jj->team, "%s", tm);
                snprintf(jj->arg, sizeof jj->arg, "%.590s", top);
                jj->text = pl_read_file(sp, NULL);
                jj->out = cJSON_PrintUnformatted(slin_links());   /* (what's been sent, for the worker to leave) */
                pl_thread_start(slin_worker, jj);
                cJSON *o = cJSON_CreateObject();
                cJSON_AddBoolToObject(o, "sending", 1);
                j->resp = reply(202, o, &j->resp_len);
            }
        }
    } else if (!strcmp(r->method, "POST") && (!strcmp(r->path, "/api/linear/gh2lin") || !strcmp(r->path, "/api/linear/lin2gh"))) {   /* GitHub and Linear (roadmap 140): {id, team}; {id, issue} */
        HThread *lt = by_id(id);
        const char *tm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "team")), *is = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "issue"));
        int gh2 = !strcmp(r->path, "/api/linear/gh2lin"), good = is && *is && strlen(is) < 40;
        for (const char *c = is; good && *c; c++) good = isalnum((unsigned char)*c) || *c == '-' || *c == '_';
        if (!g_lin.key[0]) j->resp = err_reply(409, "Linear isn't connected: POST /api/linear {key} first.", &j->resp_len);
        else if (!lt) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else if (gh2 && (!tm || !*tm || strlen(tm) > 20)) j->resp = err_reply(400, "Which team: {\"team\": \"ENG\"} (its key).", &j->resp_len);
        else if (!gh2 && !good) j->resp = err_reply(400, "Which issue: {\"issue\": \"ENG-42\"}.", &j->resp_len);
        else {
            char top[1024];
            if (!git_toplevel(lt->folder, top, sizeof top)) snprintf(top, sizeof top, "%s", lt->folder);
            SLin *jj = calloc(1, sizeof *jj);
            jj->kind = gh2 ? SLIN_GH2LIN : SLIN_LIN2GH;
            jj->tid = lt->id;
            slin_conn(&jj->c);
            if (gh2) { snprintf(jj->team, sizeof jj->team, "%s", tm); jj->text = cJSON_PrintUnformatted(slin_links()); }
            else snprintf(jj->ident, sizeof jj->ident, "%s", is);
            snprintf(jj->arg, sizeof jj->arg, "%.590s", top);
            add_entry(lt, "info", gh2 ? "Copying this repository's open GitHub issues to Linear\xE2\x80\xA6" : "Copying the Linear issue to GitHub\xE2\x80\xA6", 1);
            lt->ev_known = 0;
            pl_thread_start(slin_worker, jj);
            cJSON *o = cJSON_CreateObject();
            cJSON_AddBoolToObject(o, "copying", 1);
            j->resp = reply(202, o, &j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/linear/import")) {   /* {folder, team}: your issues (or a team's) as backlog cards there, each once (roadmap 119); GET /api/linear says how many */
        const char *fo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "folder")), *tm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "team"));
        struct stat st;
        if (!g_lin.key[0]) j->resp = err_reply(409, "Linear isn't connected: POST /api/linear {key} first.", &j->resp_len);
        else if (!fo || stat(fo, &st) || !S_ISDIR(st.st_mode)) j->resp = err_reply(400, "The folder the cards work in: one here.", &j->resp_len);
        else if (g_lin.importing) j->resp = err_reply(409, "It's importing already.", &j->resp_len);
        else {
            g_lin.importing = 1;
            g_lin.imported[0] = 0;
            slin_start(SLIN_IMPORT, 0, NULL, NULL, tm && strlen(tm) < 40 ? tm : NULL, fo);
            cJSON *o = slin_json();
            j->resp = reply(202, o, &j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/linear/start")) {   /* {issue, folder, agent}: a thread there with the issue as its task; the issue In Progress */
        const char *is = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "issue")), *fo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "folder")), *ag = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "agent"));
        int good = is && *is && strlen(is) < 40;
        for (const char *c = is; good && *c; c++) good = isalnum((unsigned char)*c) || *c == '-' || *c == '_';
        if (!g_lin.key[0]) j->resp = err_reply(409, "Linear isn't connected: POST /api/linear {key} first.", &j->resp_len);
        else if (!good) j->resp = err_reply(400, "Which issue: {\"issue\": \"ENG-42\", \"folder\": ...}.", &j->resp_len);
        else {
            HThread *nt = thread_new(fo, NULL, ag);
            if (!nt) j->resp = err_reply(400, "Couldn't start a thread there: is the folder one here, and the agent one c3code-server runs?", &j->resp_len);
            else {
                snprintf(nt->linear_id, sizeof nt->linear_id, "%s", is);
                snprintf(nt->title, sizeof nt->title, "%s", is);
                add_entry(nt, "info", "Reading the issue from Linear\xE2\x80\xA6", 1);
                save_index();
                slin_start(SLIN_START, nt->id, NULL, is, NULL, NULL);
                cJSON *o = cJSON_CreateObject();
                cJSON_AddNumberToObject(o, "thread", nt->id);
                j->resp = reply(202, o, &j->resp_len);
            }
        }
    } else if (!strcmp(r->path, "/api/notify")) {   /* phone notifications (roadmap 115): GET them (never the token); POST sets them */
        if (!strcmp(r->method, "POST")) {
            const char *sv = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "service")), *v;
            if (sv && strcmp(sv, "off") && strcmp(sv, "ntfy") && strcmp(sv, "telegram")) { j->resp = err_reply(400, "The service: off, ntfy or telegram.", &j->resp_len); goto nf_done; }
            if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "ntfy"))) && *v && strncmp(v, "https://", 8) && strncmp(v, "http://", 7)) { j->resp = err_reply(400, "ntfy's address: https://ntfy.sh/your-topic, or your own server's.", &j->resp_len); goto nf_done; }
            if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "quiet"))) && *v && !quiet_hours_valid(v)) { j->resp = err_reply(400, "Quiet hours: from-to in 24-hour time, as 22:00-08:00; \"\" for none.", &j->resp_len); goto nf_done; }
            if (v) snprintf(g_nf.quiet, sizeof g_nf.quiet, "%s", v);
            if (sv) g_nf.service = !strcmp(sv, "ntfy") ? 1 : !strcmp(sv, "telegram") ? 2 : 0;
#define NS(k, f) if ((v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, k)))) snprintf(g_nf.f, sizeof g_nf.f, "%s", v)
            NS("ntfy", ntfy); NS("telegram_token", tg_token); NS("telegram_chat", tg_chat);
#undef NS
#define NB(k, f) { const cJSON *b = cJSON_GetObjectItemCaseSensitive(in, k); if (cJSON_IsBool(b)) g_nf.f = cJSON_IsTrue(b); }
            NB("needs", needs); NB("finished", done); NB("failed", failed); NB("automations", autos); NB("quiet_urgent", quiet_urgent);
#undef NB
            snotify_save();
        }
        j->resp = reply(200, snotify_json(), &j->resp_len);
        nf_done:;
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/notify/test")) {   /* one sent now; GET /api/notify says how it went */
        if (!g_nf.service) j->resp = err_reply(409, "Phone notifications are off: choose ntfy or Telegram first.", &j->resp_len);
        else {
            g_nf_test.state = 1;
            g_nf_test.said[0] = 0;
            snotify_send("c3code: a test", "Phone notifications from c3code-server work.", PUSH_TAG_DONE, 1);
            j->resp = reply(202, snotify_json(), &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/automations") && strcmp(r->method, "POST")) {   /* the scheduled automations (roadmap 114): each, how it last went, when next */
        j->resp = reply(200, sautos_json(), &j->resp_len);
    } else if (!strcmp(r->method, "POST") && (!strcmp(r->path, "/api/automations/run") || !strcmp(r->path, "/api/automations/enable"))) {   /* {name}: run it now; {name, on}: turned off or on, in the file */
        const char *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "name"));
        const cJSON *on = cJSON_GetObjectItemCaseSensitive(in, "on");
        Automation a[SAUTO_MAX];
        int n = sautos_load(a, SAUTO_MAX), k = -1;
        for (int i = 0; nm && i < n && k < 0; i++) if (!strcmp(a[i].name, nm)) k = i;
        if (k < 0) j->resp = err_reply(404, "No automation by that name (GET /api/automations).", &j->resp_len);
        else if (!strcmp(r->path, "/api/automations/run")) {
            char err[700];
            HThread *nt = sauto_run(&a[k], err, sizeof err);
            if (!nt) j->resp = err_reply(409, err, &j->resp_len);
            else { cJSON *o = cJSON_CreateObject(); cJSON_AddNumberToObject(o, "thread", nt->id); j->resp = reply(200, o, &j->resp_len); }
        } else if (!cJSON_IsBool(on)) j->resp = err_reply(400, "On or off: {\"name\": ..., \"on\": true}.", &j->resp_len);
        else {
            char p[1100];
            char *all = pl_read_file(sautos_path(p, sizeof p), NULL), *nw = all ? automations_set_enabled(all, nm, cJSON_IsTrue(on)) : NULL;
            if (!nw || !pl_write_file(p, nw, strlen(nw))) j->resp = err_reply(500, "Couldn't change automations.md.", &j->resp_len);
            else {
                if (cJSON_IsTrue(on)) sautos_set(nm, "last", NULL, (double)time(NULL));   /* back on: from its next slot, not a missed one */
                j->resp = reply(200, sautos_json(), &j->resp_len);
            }
            free(all); free(nw);
        }
        automations_free(a, n);
    } else if (!strcmp(r->path, "/api/races") && strcmp(r->method, "POST")) {   /* every race (work/race_core), newest first */
        cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "races");
        for (int k = g_race_seq; k > 0; k--) { SRace *R = srace_by_id(k); if (R) cJSON_AddItemToArray(a, srace_json(R)); }
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->method, "POST") && (!strcmp(r->path, "/api/races/judge") || !strcmp(r->path, "/api/races/pick") || !strcmp(r->path, "/api/races/resume"))) {
        SRace *R = in ? srace_by_id((int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "race"))) : NULL;
        char m[800] = "";
        if (!R) j->resp = err_reply(404, "no such race", &j->resp_len);
        else if (!strcmp(r->path, "/api/races/judge")) j->resp = srace_judge(R, m, sizeof m) ? reply(200, srace_json(R), &j->resp_len) : err_reply(409, m, &j->resp_len);
        else if (!strcmp(r->path, "/api/races/resume")) j->resp = srace_resume(R, m, sizeof m) ? reply(200, srace_json(R), &j->resp_len) : err_reply(409, m, &j->resp_len);   /* after a restart: go on */
        else {
            const cJSON *at = cJSON_GetObjectItemCaseSensitive(in, "attempt");
            int ok = cJSON_IsNumber(at) && srace_pick(R, at->valueint, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "discard_others")), m, sizeof m);
            if (!ok) j->resp = err_reply(409, m[0] ? m : "which attempt? (attempt: from 0)", &j->resp_len);
            else { cJSON *o = srace_json(R); cJSON_AddStringToObject(o, "message", m); j->resp = reply(200, o, &j->resp_len); }
        }
    } else if (!strncmp(r->path, "/api/handoffs", 13)) {   /* the handoffs you may read; one; one from a desktop; take one out */
        char hq[24];
        int hid = http_query_get(r->query, "h", hq, sizeof hq) ? atoi(hq) : in ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "h")) : 0;
        SHandoff *h = NULL;
        for (int k = 0; k < g_nho && !h; k++) if (g_ho[k].id == hid && shandoff_visible(&g_ho[k])) h = &g_ho[k];
        if (!strcmp(r->path, "/api/handoffs") && strcmp(r->method, "POST")) {
            cJSON *o = cJSON_CreateObject();
            cJSON_AddItemToObject(o, "handoffs", shandoffs_json(1));
            j->resp = reply(200, o, &j->resp_len);
        } else if (!strcmp(r->path, "/api/handoffs/get")) {
            char p[1400];
            if (h) snprintf(p, sizeof p, "%s/handoffs/%s", g_data, h->file);
            char *md = h ? pl_read_file(p, NULL) : NULL;
            if (!md) j->resp = err_reply(404, "no such handoff", &j->resp_len);
            else {
                cJSON *o = cJSON_CreateObject();
                cJSON_AddNumberToObject(o, "id", h->id);
                cJSON_AddStringToObject(o, "title", h->title);
                cJSON_AddStringToObject(o, "author", h->author);
                cJSON_AddStringToObject(o, "for", h->recipient);
                cJSON_AddStringToObject(o, "markdown", md);
                free(md);
                j->resp = reply(200, o, &j->resp_len);
            }
        } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/handoffs/add")) {   /* written on a desktop, for the team */
            const char *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "title")), *rc = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "for")),
                       *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "markdown"));
            int mid = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "mirror"));
            HThread *mt = mid ? by_id(mid) : NULL;
            if (mt && (!mt->mirror || !is_owner(mt))) mt = NULL;   /* its mirror here, if it's theirs */
            if (!md || !*md) j->resp = err_reply(400, "markdown: the handoff", &j->resp_len);
            else {
                Handoff hd;
                handoff_init(&hd, ti, g_actor[0] ? g_actor : g_owner_name, rc, "", "");
                time_t now = time(NULL);
                strftime(hd.date, sizeof hd.date, "%Y-%m-%d", localtime(&now));
                SHandoff *k = shandoff_keep(&hd, md, mt);
                if (!k) j->resp = err_reply(500, "couldn't save it", &j->resp_len);
                else {
                    if (mt) {
                        char m[400];
                        snprintf(m, sizeof m, "\xF0\x9F\x93\x9D %s wrote a handoff%s%s: \"%s\" (handoff %d, in Handoffs).", hd.author, hd.recipient[0] ? " for " : "", hd.recipient, hd.title, k->id);
                        add_entry(mt, "info", m, 1);
                        mt->ev_known = 0;
                    }
                    cJSON *o = cJSON_CreateObject();
                    cJSON_AddNumberToObject(o, "h", k->id);
                    j->resp = reply(200, o, &j->resp_len);
                }
            }
        } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/handoffs/remove")) {
            if (!h) j->resp = err_reply(404, "no such handoff", &j->resp_len);
            else if (!g_admin && strcasecmp(h->author, g_actor)) j->resp = err_reply(403, "Only its author (or the server's owner) can take it out.", &j->resp_len);
            else {
                char p[1400];
                snprintf(p, sizeof p, "%s/handoffs/%s", g_data, h->file);
                pl_delete_file(p);
                int k = (int)(h - g_ho);
                memmove(g_ho + k, g_ho + k + 1, sizeof g_ho[0] * (size_t)(g_nho - k - 1));
                g_nho--;
                save_index();
                j->resp = ok_reply(&j->resp_len);
            }
        } else j->resp = err_reply(404, "not found", &j->resp_len);
    } else if (!strcmp(r->path, "/api/plain/settings")) {   /* the owner's: hand the worst sentences back; a dictionary (a path on the server) */
        char err[300] = "";
        int bad = 0;
        if (!strcmp(r->method, "POST")) {
            const cJSON *hb = cJSON_GetObjectItemCaseSensitive(in, "handback"), *dc = cJSON_GetObjectItemCaseSensitive(in, "dictionary");
            if (cJSON_IsBool(hb)) g_ste_handback = cJSON_IsTrue(hb);
            if (cJSON_IsString(dc)) {
                SteDict nd;
                if (!dc->valuestring[0]) { ste_dict_free(&g_ste_dict); g_ste_dict_path[0] = 0; }
                else if (ste_dict_load(&nd, dc->valuestring, err, sizeof err)) { ste_dict_free(&g_ste_dict); g_ste_dict = nd; snprintf(g_ste_dict_path, sizeof g_ste_dict_path, "%s", dc->valuestring); }
                else bad = 1;
            }
            ste_settings_save();
        }
        if (bad) j->resp = err_reply(400, err, &j->resp_len);
        else {
            cJSON *o = cJSON_CreateObject();
            cJSON_AddBoolToObject(o, "handback", g_ste_handback);
            cJSON_AddStringToObject(o, "dictionary", g_ste_dict_path);
            cJSON_AddNumberToObject(o, "words", g_ste_dict.n);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/held")) {   /* what a restart held that you can go on with (roadmap 33): races (the owner's), trials (threads you can send in) */
        cJSON *o = cJSON_CreateObject(), *ra = cJSON_AddArrayToObject(o, "races"), *ta = cJSON_AddArrayToObject(o, "trials");
        for (int k = g_race_seq; k > 0 && g_admin; k--) {
            SRace *R = srace_by_id(k);
            int cut = 0;
            for (int i = 0; R && i < R->n; i++) if (!R->e[i].gone && R->e[i].interrupted) cut++;
            if (!cut) continue;
            cJSON *x = cJSON_CreateObject();
            cJSON_AddNumberToObject(x, "race", R->id);
            cJSON_AddStringToObject(x, "task", R->task ? R->task : "");
            cJSON_AddNumberToObject(x, "interrupted", cut);
            cJSON_AddNumberToObject(x, "attempts", R->n);
            cJSON_AddItemToArray(ra, x);
        }
        for (int i = 0; i < STRIALS; i++) {
            STrial *T = &g_strials[i];
            HThread *bt = T->used && T->held ? by_id(T->base_tid) : NULL;
            if (!T->used || !T->held || (bt && !share_allows(bt->share, is_owner(bt), g_admin, SA_SEND, NULL))) continue;
            cJSON *x = cJSON_CreateObject();
            cJSON_AddNumberToObject(x, "trial", T->id);
            cJSON_AddStringToObject(x, "task", T->task ? T->task : "");
            cJSON_AddStringToObject(x, "level", plain_level_name(T->level));
            cJSON_AddItemToArray(ta, x);
        }
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/plain/trial/resume")) {   /* a held trial: go on ("go_on"), or the report as things stand ("report") */
        STrial *T = NULL;
        int want = in ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "trial")) : 0;
        for (int i = 0; i < STRIALS; i++) if (g_strials[i].used && g_strials[i].id == want) T = &g_strials[i];
        const char *how = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "how")) : NULL;
        HThread *bt = T ? by_id(T->base_tid) : NULL;
        if (!T || (bt && !share_visible(bt->share, is_owner(bt), g_admin))) j->resp = err_reply(404, "no such trial", &j->resp_len);
        else if (bt && !share_allows(bt->share, is_owner(bt), g_admin, SA_SEND, NULL)) j->resp = err_reply(403, "Going on with a trial is for whoever can send in its thread.", &j->resp_len);
        else if (!T->held) j->resp = err_reply(409, T->reported ? "Its report is made already." : "It isn't held: it's running.", &j->resp_len);
        else if (how && strcmp(how, "go_on") && strcmp(how, "report")) j->resp = err_reply(400, "how: go_on or report", &j->resp_len);
        else {
            if (how && !strcmp(how, "report")) strial_report(T);
            else {
                T->held = 0;
                T->quiet = 0;
                for (int k = 0; k < 2; k++) { HThread *x = by_id(T->tid[k]); if (x && !x->tn.busy) thread_send(x, k_go_on); }
                save_index();
            }
            cJSON *o = cJSON_CreateObject();
            cJSON_AddNumberToObject(o, "trial", T->id);
            cJSON_AddStringToObject(o, "state", T->reported ? "done" : T->held ? "held" : "running");
            if (T->report) cJSON_AddStringToObject(o, "report", T->report);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/plain/trial") && strcmp(r->method, "POST")) {   /* a trial's report (?trial=N; the latest if none), or how it's going */
        char tq[32] = "";
        int want = http_query_get(r->query, "trial", tq, sizeof tq) ? atoi(tq) : 0;
        STrial *T = NULL;
        for (int i = 0; i < STRIALS; i++) if (g_strials[i].used && (want ? g_strials[i].id == want : (!T || g_strials[i].id > T->id))) T = &g_strials[i];
        if (!T) j->resp = err_reply(404, "no trial", &j->resp_len);
        else {
            cJSON *o = cJSON_CreateObject();
            cJSON_AddNumberToObject(o, "trial", T->id);
            cJSON_AddStringToObject(o, "task", T->task);
            cJSON_AddStringToObject(o, "level", plain_level_name(T->level));
            cJSON_AddStringToObject(o, "state", T->reported ? "done" : T->held ? "held" : "running");
            cJSON_AddNumberToObject(o, "off", T->tid[0]);
            cJSON_AddNumberToObject(o, "on", T->tid[1]);
            if (T->report) cJSON_AddStringToObject(o, "report", T->report);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/plain/check")) {   /* the checker on the last reply (or on text you give it): the marks, the score */
        if (!t && !(in && cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "text")))) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else {
            const char *given = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "text")) : NULL, *lv = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "level")) : NULL;
            char *text = given ? strdup(given) : last_reply(t);
            int l = plain_level_parse(lv) >= 0 ? plain_level_parse(lv) : t ? splain_level(t) : PL_STANDARD;
            SteReport sr;
            ste_check(text ? text : "", l, g_ste_dict.n ? &g_ste_dict : NULL, &sr);
            cJSON *o = ste_report_json(text ? text : "", &sr);
            char *md = ste_report_md(text ? text : "", &sr, 12);
            cJSON_AddStringToObject(o, "report", md);
            free(md);
            ste_report_free(&sr);
            free(text);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!t) j->resp = err_reply(404, "no such thread", &j->resp_len);
    else if (!strcmp(r->path, "/api/commands")) {   /* the agent's own commands (Claude) or skills (Codex), as it last said them (roadmap 48b) */
        cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "commands");
        char aq0[8];
        if (!(http_query_get(r->query, "all", aq0, sizeof aq0) && aq0[0] == '1')) { SavedPrompt sp[64]; int nsp = sprompts_load(sp, 64);   /* your saved prompts first, filled for the thread (roadmap 104); not with a Codex thread's skills to turn on and off (all=1) */
          for (int i = 0; i < nsp; i++) {
              char d[200], *filled = ph_expand(sp[i].body, sprompt_value, t);
              sp_first_line(sp[i].body, d, sizeof d);
              cJSON *x = cJSON_CreateObject();
              cJSON_AddStringToObject(x, "name", sp[i].name);
              cJSON_AddStringToObject(x, "description", d);
              cJSON_AddStringToObject(x, "insert", "/");
              cJSON_AddStringToObject(x, "prompt", filled ? filled : sp[i].body);
              cJSON_AddBoolToObject(x, "saved", 1);
              cJSON_AddItemToArray(a, x);
              free(filled);
          }
          sp_free(sp, nsp); }
        cJSON_AddBoolToObject(o, "skills", t->tn.cmds.skills);
        char aq[8];
        int all = http_query_get(r->query, "all", aq, sizeof aq) && aq[0] == '1';   /* (all=1: a skill turned off too, marked, to turn it on again: roadmap 70b) */
        if (!strcmp(t->agent, "claude")) {   /* a question on the side (roadmap 87b): c3code's, as Claude Code's own /btw (Codex's list is its skills, so /btw isn't in it: typed, it's asked all the same, roadmap 94) */
            int has = 0;
            for (int i = 0; i < t->tn.cmds.n; i++) if (!strcasecmp(t->tn.cmds.c[i].name, "btw")) has = 1;
            cJSON *x = has ? NULL : cJSON_CreateObject();
            if (x) {
                cJSON_AddStringToObject(x, "name", "btw");
                cJSON_AddStringToObject(x, "description", "A question on the side, while it works: answered from the conversation, not added to it");
                cJSON_AddStringToObject(x, "hint", "<question>");
                cJSON_AddStringToObject(x, "insert", "/");
                cJSON_AddItemToArray(a, x);
            }
        }
        for (int i = 0; i < t->tn.cmds.n; i++) {
            const AcCmd *c = &t->tn.cmds.c[i];
            if (c->off && !all) continue;   /* (a Codex skill turned off isn't offered, roadmap 70a) */
            cJSON *x = cJSON_CreateObject();
            cJSON_AddStringToObject(x, "name", c->name);
            cJSON_AddStringToObject(x, "description", c->desc);
            if (c->hint[0]) cJSON_AddStringToObject(x, "hint", c->hint);
            cJSON_AddStringToObject(x, "insert", t->tn.cmds.skills ? "$" : "/");
            if (t->tn.cmds.skills) cJSON_AddBoolToObject(x, "on", !c->off);
            cJSON_AddItemToArray(a, x);
        }
        j->resp = reply(200, o, &j->resp_len);
    }
    else if (!strcmp(r->path, "/api/thread")) {
        if (t->auto_look && (g_admin || is_owner(t))) { t->auto_look = 0; t->ev_known = 0; save_index(); }   /* an automation's result, opened: seen (roadmap 114) */
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", t->id);
        cJSON_AddStringToObject(o, "title", t->title[0] ? t->title : "New thread");
        cJSON_AddBoolToObject(o, "busy", t->tn.busy);
        cJSON_AddStringToObject(o, "agent", t->agent);   /* (a message while it works, roadmap 61b) */
        if (t->retry_line && t->tn.busy) cJSON_AddStringToObject(o, "retrying", t->retry_line);   /* it retries an API error (roadmap 42b) */
        { char rw[300]; if (running_words(t, rw, sizeof rw)) cJSON_AddStringToObject(o, "running", rw); }   /* what's running now (roadmap 66b) */
        if (t->session_lost) cJSON_AddBoolToObject(o, "lost", 1);   /* its session couldn't be saved: it can't be resumed (roadmap 43b) */
        cJSON_AddItemToObject(o, "tasks", tasks_json(t));   /* its background work still running (roadmap 44b) */
        { const AtTask *fg = t->proc ? turn_foreground(&t->tn) : NULL;   /* what runs in the foreground, to send to the background (roadmap 95) */
          if (fg) { cJSON *f = cJSON_AddObjectToObject(o, "foreground"); cJSON_AddStringToObject(f, "id", fg->id); cJSON_AddStringToObject(f, "description", fg->desc); } }
        context_fill_json(o, t);   /* how full, by Claude Code's own measure (roadmap 85b) */
        if (t->side_waiting) cJSON_AddBoolToObject(o, "side_waiting", 1);   /* a question on the side being answered (roadmap 87b) */
        cJSON_AddStringToObject(o, "folder", t->folder);
        if (t->ci_fix) cJSON_AddBoolToObject(o, "ci_fix", 1);   /* failing checks to hand to the agent (roadmap 105) */
        if (t->nnext) {   /* what to do next (roadmap 111): best first, and the chip's words */
            cJSON *nx = cJSON_AddArrayToObject(o, "next");
            for (int k = 0; k < t->nnext; k++) { cJSON *it = cJSON_CreateObject(); cJSON_AddStringToObject(it, "kind", ns_kind_name(t->next[k].kind)); cJSON_AddStringToObject(it, "label", t->next[k].label); cJSON_AddItemToArray(nx, it); }
            char chip[300];
            ns_chip(t->next, t->nnext, chip, sizeof chip);
            cJSON_AddStringToObject(o, "next_chip", chip);
        }
        if (t->fix_entry > 0 && t->fix_entry <= t->ne) { char fo[220]; snprintf(fo, sizeof fo, "%.200s", t->e[t->fix_entry - 1].text); cJSON_AddStringToObject(o, "fix_offer", fo); }   /* a failed step to hand back (roadmap 109) */
        { const char *tc = stests_get(t); if (tc) cJSON_AddStringToObject(o, "test_command", tc); else if (*stests_guess(t)) cJSON_AddStringToObject(o, "test_guess", stests_guess(t)); }   /* its project's test command (roadmap 113), or the guess */
        if (t->linear_id[0]) cJSON_AddStringToObject(o, "linear", t->linear_id);   /* the Linear issue it was started from (roadmap 116) */
        if (t->review_of[0]) for (int k = 0; k < g_nt; k++) if (!strcmp(g_t[k]->uid, t->review_of)) { cJSON *rv = cJSON_AddObjectToObject(o, "review_of"); cJSON_AddNumberToObject(rv, "thread", g_t[k]->id); cJSON_AddStringToObject(rv, "title", g_t[k]->title); break; }   /* (roadmap 131) */
        if (t->after_msg) {   /* a message waiting for another thread's turn (roadmap 127) */
            cJSON *af = cJSON_AddObjectToObject(o, "after");
            cJSON_AddStringToObject(af, "text", t->after_msg);
            if (t->after_go) cJSON_AddBoolToObject(af, "go", 1);
            for (int k = 0; k < g_nt; k++) if (t->after_uid[0] && !strcmp(g_t[k]->uid, t->after_uid)) { cJSON_AddNumberToObject(af, "thread", g_t[k]->id); cJSON_AddStringToObject(af, "title", g_t[k]->title); break; }
        }
        if (t->nbm) {   /* its bookmarks, by their first line (roadmap 121) */
            cJSON *ba = cJSON_AddArrayToObject(o, "bookmarks");
            for (int k = 0; k < t->nbm; k++) {
                if (t->bm[k] < 0 || t->bm[k] >= t->ne) continue;
                char first[130];
                const char *tx = t->e[t->bm[k]].text ? t->e[t->bm[k]].text : "";
                while (*tx == '\n' || *tx == ' ' || *tx == '#') tx++;
                size_t L = strcspn(tx, "\n");
                if (L > 120) { L = 120; while (L && ((unsigned char)tx[L] & 0xC0) == 0x80) L--; }
                snprintf(first, sizeof first, "%.*s", (int)L, tx);
                cJSON *x = cJSON_CreateObject();
                cJSON_AddNumberToObject(x, "entry", t->bm[k]);
                cJSON_AddStringToObject(x, "text", first);
                cJSON_AddItemToArray(ba, x);
            }
        }
        cJSON_AddNumberToObject(o, "spent", t->cost);   /* what it's spent, and its limit (roadmap 108) */
        if (t->budget.budget > 0) { cJSON_AddNumberToObject(o, "budget", t->budget.budget); if (t->budget.hit) cJSON_AddBoolToObject(o, "budget_hit", 1); }
        if (t->ci_asking) cJSON_AddBoolToObject(o, "ci_asking", 1);
        { cJSON *ra = cJSON_AddArrayToObject(o, "repos"); char rb[sizeof t->repos]; snprintf(rb, sizeof rb, "%s", t->repos); for (char *d = strtok(rb, "\n"); d; d = strtok(NULL, "\n")) cJSON_AddItemToArray(ra, cJSON_CreateString(d)); }   /* its other repositories (roadmap 101) */
        if (t->cd_trust[0]) cJSON_AddStringToObject(o, "cd_trust", t->cd_trust);   /* the folder Claude Code asked to be trusted in (roadmap 97b) */
        if (t->proc && t->tn.kind == TK_CLAUDE && turn_steer_waiting(&t->tn)) cJSON_AddNumberToObject(o, "steer_waiting", turn_steer_waiting(&t->tn));   /* sent while it works, not yet taken in (roadmap 88b) */
        if (t->back_n) { cJSON *x = cJSON_AddObjectToObject(o, "taken_back"); cJSON_AddNumberToObject(x, "n", t->back_n); cJSON_AddStringToObject(x, "text", t->back_text); }   /* (the last taken back: for the page's message box) */
        if (t->side_n) { cJSON *x = cJSON_AddObjectToObject(o, "side_last"); cJSON_AddNumberToObject(x, "n", t->side_n); cJSON_AddBoolToObject(x, "ok", t->side_last_ok); cJSON_AddStringToObject(x, "text", t->side_last); }   /* (the last answer, to say) */
        if (!strcmp(t->agent, "claude") || is_codex(t)) { cJSON_AddNumberToObject(o, "fast", t->fast); if (t->fast_on) cJSON_AddBoolToObject(o, "fast_on", 1); }   /* Fast, chosen; and running fast (roadmap 89b) */
        if (t->git_did[0]) { cJSON *g = cJSON_AddObjectToObject(o, "git_did"); cJSON_AddStringToObject(g, "words", t->git_did); cJSON_AddNumberToObject(g, "at", (double)t->git_did_at); }   /* what Claude Code last did to the repository (roadmap 91b) */
        if (!strcmp(t->agent, "claude")) {   /* where it compacts, chosen for it, and the choices (roadmap 86b) */
            char w[60];
            compact_choice_words(t->compact, w, sizeof w);
            cJSON_AddStringToObject(o, "compact", t->compact);
            cJSON_AddStringToObject(o, "compact_words", w);
            cJSON *a = cJSON_AddArrayToObject(o, "compact_choices");
            for (int k = 0; k_compact_choices[k]; k++) {
                cJSON *x = cJSON_CreateObject();
                compact_choice_words(k_compact_choices[k], w, sizeof w);
                cJSON_AddStringToObject(x, "value", k_compact_choices[k]);
                cJSON_AddStringToObject(x, "words", w);
                cJSON_AddItemToArray(a, x);
            }
        }
        if (t->tout_text) {   /* a background task's output, as last asked (roadmap 60b) */
            cJSON *x = cJSON_AddObjectToObject(o, "task_output");
            cJSON_AddStringToObject(x, "task", t->tout_task);
            cJSON_AddBoolToObject(x, "ok", t->tout_ok);
            cJSON_AddStringToObject(x, t->tout_ok ? "output" : "error", t->tout_text);
            cJSON_AddNumberToObject(x, "total_bytes", (double)t->tout_total);
            cJSON_AddBoolToObject(x, "truncated", t->tout_trunc);
            cJSON_AddNumberToObject(x, "seq", t->tout_seq);
            { int run = 0; for (int k = 0; k < t->tn.tasks.n; k++) if (!strcmp(t->tn.tasks.t[k].id, t->tout_task) && t->tn.tasks.t[k].state == AT_RUNNING) run = 1; cJSON_AddBoolToObject(x, "running", run); }
        }
        if (t->task_failed) cJSON_AddBoolToObject(o, "task_failed", 1);
        if (t->mcp_trouble) cJSON_AddBoolToObject(o, "mcp_trouble", 1);   /* an MCP server didn't start (roadmap 45b) */
        if (t->nmcp_bad) {   /* which, and how: to fix from here (roadmap 54b) */
            cJSON *a = cJSON_AddArrayToObject(o, "mcp");
            for (int k = 0; k < t->nmcp_bad; k++) {
                cJSON *x = cJSON_CreateObject();
                cJSON_AddStringToObject(x, "name", t->mcp_bad[k]);
                cJSON_AddStringToObject(x, "state", t->mcp_bad_st[k] == MS_SIGNIN ? "needs-signin" : "failed");
                if (!strcmp(t->mcp_link_srv, t->mcp_bad[k])) cJSON_AddStringToObject(x, "link", t->mcp_link);
                cJSON_AddItemToArray(a, x);
            }
            cJSON_AddBoolToObject(o, "mcp_can_off", t->tn.kind == TK_CLAUDE);
        }
        cJSON_AddStringToObject(o, "mode", t->mode);   /* and those to switch to (roadmap 57b) */
        cJSON_AddStringToObject(o, "model", t->model);   /* and, for Claude, Claude Code's own list to pick from (roadmap 68b) */
        models_json(t, o);
        { const char *const *ms = server_modes(t); if (ms) { cJSON *a = cJSON_AddArrayToObject(o, "modes"); for (int k = 0; ms[k]; k++) cJSON_AddItemToArray(a, cJSON_CreateString(ms[k])); } }
        cJSON_AddStringToObject(o, "owner", t->owner);   /* whose, how it's shared, and what you may do (work/share_core) */
        cJSON_AddStringToObject(o, "share", share_level_name(t->share));
        cJSON_AddStringToObject(o, "share_words", share_level_words(t->share));
        { cJSON *can = cJSON_AddObjectToObject(o, "can"); int ow = is_owner(t);
          cJSON_AddBoolToObject(can, "comment", share_allows(t->share, ow, g_admin, SA_COMMENT, NULL)); cJSON_AddBoolToObject(can, "approve", share_allows(t->share, ow, g_admin, SA_APPROVE, NULL));
          cJSON_AddBoolToObject(can, "send", share_allows(t->share, ow, g_admin, SA_SEND, NULL)); cJSON_AddBoolToObject(can, "share", share_allows(t->share, ow, g_admin, SA_MANAGE, NULL)); }
        { const HThread *rt = t->related ? by_id(t->related) : NULL; if (rt) { cJSON *rl = cJSON_AddObjectToObject(o, "related"); cJSON_AddNumberToObject(rl, "thread", rt->id); cJSON_AddStringToObject(rl, "title", rt->title); } }
        { char rq[8]; g_md_thoughts = http_query_get(r->query, "reasoning", rq, sizeof rq) && rq[0] == '1'; }   /* its reasoning too, if asked (roadmap 103) */
        char *md = t->mirror ? smirror_markdown(t) : thread_markdown(t);
        g_md_thoughts = 0;
        cJSON_AddStringToObject(o, "markdown", md);
        if (t->mirror) {   /* a desktop's thread: busy and its approval as the desktop says */
            cJSON_ReplaceItemInObjectCaseSensitive(o, "busy", cJSON_CreateBool(t->mirror_busy));
            cJSON_AddBoolToObject(o, "mirror", 1);
            if (t->mirror_appr) { cJSON *ap = cJSON_AddObjectToObject(o, "approval"); cJSON_AddStringToObject(ap, "text", t->mirror_appr); cJSON_AddBoolToObject(ap, "file", 0); cJSON_AddBoolToObject(ap, "question", 0); cJSON_AddBoolToObject(ap, "always", 1); }
        }
        if (t->tn.goal.set) {   /* Codex's own goal (roadmap 77b) */
            cJSON *gq = cJSON_AddObjectToObject(o, "codex_goal");
            char gw[300];
            cJSON_AddStringToObject(gq, "objective", t->tn.goal.objective);
            cJSON_AddStringToObject(gq, "status", t->tn.goal.status);
            cJSON_AddNumberToObject(gq, "used", (double)t->tn.goal.used);
            if (t->tn.goal.budget > 0) cJSON_AddNumberToObject(gq, "budget", (double)t->tn.goal.budget);
            cg_running(&t->tn.goal, gw, sizeof gw);
            if (!gw[0]) cg_changed(&t->tn.goal, gw, sizeof gw);
            cJSON_AddStringToObject(gq, "words", gw);
        }
        if (t->declined > 0 && t->declined <= t->ne) { cJSON *dq = cJSON_AddObjectToObject(o, "declined"); cJSON_AddNumberToObject(dq, "entry", t->declined - 1); cJSON_AddStringToObject(dq, "text", t->e[t->declined - 1].text); }   /* (roadmap 72b: back in the message box) */
        if (t->wt_branch[0]) cJSON_AddStringToObject(o, "branch", t->wt_branch);   /* in its own worktree: merged or discarded from here (roadmap 150) */
        if (t->local_ep[0]) cJSON_AddStringToObject(o, "local", t->local_ep);   /* on one of the local endpoints, with "model" (roadmap 154) */
        if (t->turn_ckpt[0] && !t->tn.busy) cJSON_AddBoolToObject(o, "undo", 1);   /* the last turn's files can go back (roadmap 149) */
        if (t->redo[0] && !t->tn.busy) cJSON_AddBoolToObject(o, "redo", 1);   /* ...and an undo be undone */
        cJSON *rq = cJSON_AddArrayToObject(o, "requests");   /* your requests, for rewinding to before one */
        for (int i = 0; i < t->ne; i++) if (!strcmp(t->e[i].role, "user")) {
            cJSON *req = cJSON_CreateObject();
            cJSON_AddNumberToObject(req, "entry", i);
            cJSON_AddStringToObject(req, "text", t->e[i].text);
            cJSON_AddItemToArray(rq, req);
        }
        free(md);
        if (t->gate_state) cJSON_AddItemToObject(o, "review_gate", sgate_json(t));   /* the review gate: reviewing, or waiting for you */
        if (t->tn.ask.id) {   /* a question (roadmap 38b): an MCP server's, or Claude's own (39b); what it asks, and the form as its schema (work/mcp_ask reads it), or a link */
            cJSON *aq = cJSON_AddObjectToObject(o, "ask");
            cJSON_AddStringToObject(aq, "kind", t->tn.ask.codex_own ? "codex" : t->tn.ask.claude ? "claude" : "mcp");   /* (codex: its own questions, roadmap 80b) */
            cJSON_AddStringToObject(aq, "server", t->tn.ask.server);
            cJSON_AddStringToObject(aq, "message", t->tn.ask.message ? t->tn.ask.message : "");
            cJSON_AddBoolToObject(aq, "url_mode", t->tn.ask.url_mode);
            if (t->tn.ask.url) cJSON_AddStringToObject(aq, "url", t->tn.ask.url);
            if (t->tn.ask.schema) cJSON_AddStringToObject(aq, "schema", t->tn.ask.schema);
            if (t->tn.ask.order) cJSON_AddStringToObject(aq, "order", t->tn.ask.order);
            MaForm mf;
            mcp_ask_parse(t->tn.ask.url_mode ? NULL : t->tn.ask.schema, t->tn.ask.order, &mf);
            cJSON *fs = cJSON_AddArrayToObject(aq, "fields");
            static const char *k_types[] = { "text", "number", "integer", "boolean", "choice", "unsupported", "choices" };   /* (by MA_*) */
            for (int i = 0; i < mf.n; i++) {   /* (the fields, read: for a page that doesn't read schemas) */
                const MaField *x = &mf.f[i];
                char lab[400];
                cJSON *fo = cJSON_CreateObject(), *opts;
                mcp_ask_label(x, lab, sizeof lab);
                cJSON_AddStringToObject(fo, "name", x->name);
                cJSON_AddStringToObject(fo, "label", lab);
                cJSON_AddStringToObject(fo, "description", x->desc);
                cJSON_AddStringToObject(fo, "type", k_types[x->type]);
                cJSON_AddBoolToObject(fo, "required", x->required);
                cJSON_AddBoolToObject(fo, "other", x->other);   /* (a choice that takes your own words too) */
                if (x->type == MA_MULTI) {   /* several: how many, and the default as a list */
                    if (x->min_len >= 0) cJSON_AddNumberToObject(fo, "min", x->min_len);
                    if (x->max_len >= 0) cJSON_AddNumberToObject(fo, "max", x->max_len);
                }
                cJSON_AddStringToObject(fo, "default", x->def);
                opts = cJSON_AddArrayToObject(fo, "options");
                for (int k = 0; k < x->nopts; k++) { cJSON *op = cJSON_CreateObject(); cJSON_AddStringToObject(op, "value", x->opt[k]); cJSON_AddStringToObject(op, "label", x->opt_label[k]); cJSON_AddItemToArray(opts, op); }
                cJSON_AddItemToArray(fs, fo);
            }
            cJSON_AddBoolToObject(aq, "can_accept", mf.can_accept);
        }
        if (t->tn.appr.id) {
            cJSON *ap = cJSON_AddObjectToObject(o, "approval");
            cJSON_AddStringToObject(ap, "text", t->tn.appr.text ? t->tn.appr.text : "");
            cJSON_AddBoolToObject(ap, "file", t->tn.appr.file);
            cJSON_AddBoolToObject(ap, "question", 0);
            cJSON_AddBoolToObject(ap, "always", is_acp(t) ? t->tn.appr.opt_always[0] != 0 : t->tn.kind == TK_CLAUDE || t->tn.appr.mcp || t->tn.appr.codex_plan ? !t->tn.appr.no_always : 1);   /* (Claude: only when it suggests a rule; Codex's MCP tool: when it offers "this thread"; Codex's plan: never, roadmap 80b) */
            if (t->tn.appr.mcp) { cJSON_AddBoolToObject(ap, "mcp", 1); cJSON_AddStringToObject(ap, "always_label", "Allow for this thread"); }   /* an MCP server's tool, under Codex (roadmap 79b) */
            if (t->tn.appr.plan) {   /* Claude's plan (roadmap 40b): always is "approve, then" its mode; a deny can carry what you'd change */
                cJSON_AddBoolToObject(ap, "plan", 1);
                if (t->tn.appr.codex_plan) {   /* Codex's (80b): Implement goes back to the mode before Plan */
                    cJSON_AddBoolToObject(ap, "codex_plan", 1);
                    cJSON_AddStringToObject(ap, "plan_mode", t->mode_before_plan[0] ? t->mode_before_plan : "on-request");
                } else if (t->tn.appr.plan_mode[0]) cJSON_AddStringToObject(ap, "plan_mode", t->tn.appr.plan_mode);
            }
            if (t->tn.appr.why_kind[0]) cJSON_AddStringToObject(ap, "why", t->tn.appr.why_kind);   /* why it asks: "rule", "classifier"... */
        }
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/loops/triage") || !strcmp(r->path, "/api/loops/triage/board") || !strcmp(r->path, "/api/loops/triage/fix") || !strcmp(r->path, "/api/loops/triage/label")) {   /* the thread's last ticket triage (roadmap 141): its results, most urgent first; some onto the board */
        SLoop *L = NULL;
        for (int i = 0; t && i < 16; i++) if (g_loops[i].used && g_loops[i].tid == t->id && g_loops[i].core.kind == LCK_TRIAGE && (!L || g_loops[i].id > L->id)) L = &g_loops[i];
        if (!t) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else if (!L) j->resp = err_reply(404, "No ticket triage in this thread yet.", &j->resp_len);
        else if (!strcmp(r->method, "POST") && strcmp(r->path, "/api/loops/triage/board")) {   /* fix them (a task batch), or label them on GitHub (roadmap 142) */
            const cJSON *ids = cJSON_GetObjectItemCaseSensitive(in, "tickets"), *x;
            int fix = !strcmp(r->path, "/api/loops/triage/fix"), n = 0, nq = 0, nr = 0;
            BatchCore nb = { 0 };
            STriLabel *lj = fix ? NULL : calloc(1, sizeof *lj);
            if (fix) batch_core_counts(&g_sbatch, &nq, &nr, NULL, NULL);
            if (fix && g_sbatch.active && (nq || nr)) j->resp = err_reply(409, "A task batch is already running. Stop it first.", &j->resp_len);
            else {
                cJSON_ArrayForEach(x, ids) {
                    const char *want = cJSON_GetStringValue(x);
                    for (int i = 0; want && i < L->nresults; i++) {
                        cJSON *rj = cJSON_Parse(L->results[i]);
                        const char *rid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(rj, "id"));
                        if (!rid || strcmp(rid, want)) { cJSON_Delete(rj); continue; }
                        const char *v[5], *f[5] = { "title", "type", "priority", "area", "next" };
                        for (int k = 0; k < 5; k++) { v[k] = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(rj, f[k])); if (!v[k]) v[k] = ""; }
                        if (fix) {   /* the desktop's task, with the ticket's own text */
                            const char *orig = NULL;
                            char tag[40];
                            snprintf(tag, sizeof tag, "#%s ", rid);
                            for (int qi = 0; qi < L->core.ntickets && !orig; qi++) if (L->tickets && !strncmp(L->tickets[qi], tag, strlen(tag))) orig = L->tickets[qi];
                            size_t cap = (orig ? strlen(orig) : 0) + 1200;
                            char *task = malloc(cap);
                            if (task) {
                                snprintf(task, cap, "Fix ticket %s: %s\n\nTriage notes: %s, %s, area %s. Next step: %s\n\nThe ticket:\n%s\n\nFix it, add or update a test, and commit "
                                         "with a message that references the ticket.", rid, v[0], v[1], v[2], v[3], v[4], orig ? orig : "");
                                batch_core_add(&nb, task);
                                free(task);
                            }
                        } else if (lj && lj->n < 50) {
                            snprintf(lj->ids[lj->n], sizeof lj->ids[0], "%.20s", rid);
                            snprintf(lj->types[lj->n], sizeof lj->types[0], "%.20s", *v[1] ? v[1] : "triage");
                            snprintf(lj->prios[lj->n], sizeof lj->prios[0], "%.6s", *v[2] ? v[2] : "P2");
                            for (char *c = lj->types[lj->n]; *c; c++) if (*c == '\'') *c = ' ';
                            for (char *c = lj->prios[lj->n]; *c; c++) if (*c == '\'') *c = ' ';
                            lj->n++;
                        }
                        n++;
                        cJSON_Delete(rj);
                        break;
                    }
                }
                if (!n) { j->resp = err_reply(400, "Which tickets: {\"tickets\": [\"12\"]} (their ids).", &j->resp_len); batch_core_clear(&nb); }
                else if (fix) {
                    char top[1024], m[200];
                    int repo = git_toplevel(t->wt_main[0] ? t->wt_main : t->folder, top, sizeof top);
                    batch_core_clear(&g_sbatch);
                    g_sbatch = nb;
                    snprintf(g_sbatch.folder, sizeof g_sbatch.folder, "%s", t->wt_main[0] ? t->wt_main : t->folder);
                    snprintf(g_sbatch.agent, sizeof g_sbatch.agent, "%s", t->agent);
                    g_sbatch.parallel = 2;
                    g_sbatch.worktrees = repo;
                    g_sbatch.active = 1;
                    snprintf(m, sizeof m, "Fixing %d ticket%s: a task batch, two at a time%s.", n, n == 1 ? "" : "s", repo ? ", each in its own worktree" : "");
                    add_entry(t, "info", m, 1);
                    t->ev_known = 0;
                    sbatch_pump();
                    cJSON *o = cJSON_CreateObject();
                    cJSON_AddNumberToObject(o, "tasks", n);
                    j->resp = reply(200, o, &j->resp_len);
                } else {
                    lj->tid = t->id;
                    snprintf(lj->folder, sizeof lj->folder, "%s", t->folder);
                    add_entry(t, "info", "Labelling them on GitHub\xE2\x80\xA6", 1);
                    t->ev_known = 0;
                    pl_thread_start(striage_label_worker, lj);
                    lj = NULL;
                    cJSON *o = cJSON_CreateObject();
                    cJSON_AddNumberToObject(o, "labelling", n);
                    j->resp = reply(202, o, &j->resp_len);
                }
            }
            free(lj);
        } else if (!strcmp(r->method, "POST")) {
            const cJSON *ids = cJSON_GetObjectItemCaseSensitive(in, "tickets"), *x;
            int added = 0;
            striage_sort(L);
            cJSON_ArrayForEach(x, ids) {
                const char *want = cJSON_GetStringValue(x);
                for (int i = 0; want && i < L->nresults; i++) {
                    cJSON *rj = cJSON_Parse(L->results[i]);
                    const char *rid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(rj, "id"));
                    if (rid && !strcmp(rid, want)) {   /* the desktop's card */
                        char task[1600];
                        const char *f[6] = { "title", "type", "priority", "area", "next", NULL };
                        const char *v[5];
                        for (int k = 0; k < 5; k++) { v[k] = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(rj, f[k])); if (!v[k]) v[k] = ""; }
                        snprintf(task, sizeof task, "Fix ticket %s: %s\n\nTriage notes: %s, %s, area %s. Next step: %s\n\nFix it, add or update a test, and commit with a "
                                 "message that references the ticket.", rid, v[0], v[1], v[2], v[3], v[4]);
                        backlog_add(&g_backlog, task, t->wt_main[0] ? t->wt_main : t->folder);
                        added++;
                        cJSON_Delete(rj);
                        break;
                    }
                    cJSON_Delete(rj);
                }
            }
            if (!added) j->resp = err_reply(400, "Which tickets: {\"tickets\": [\"12\"]} (their ids).", &j->resp_len);
            else {
                save_index();
                char m[120];
                snprintf(m, sizeof m, "Added %d ticket%s to the board's backlog.", added, added == 1 ? "" : "s");
                add_entry(t, "info", m, 1);
                t->ev_known = 0;
                cJSON *o = cJSON_CreateObject();
                cJSON_AddNumberToObject(o, "added", added);
                j->resp = reply(200, o, &j->resp_len);
            }
        } else {
            striage_sort(L);
            cJSON *o = sloop_json(L), *a = cJSON_AddArrayToObject(o, "results");
            for (int i = 0; i < L->nresults; i++) { cJSON *rj = cJSON_Parse(L->results[i]); if (rj) cJSON_AddItemToArray(a, rj); }
            char *md = striage_md(L);
            cJSON_AddStringToObject(o, "markdown", md ? md : "");
            free(md);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/loops")) {   /* a loop on this thread: custom, uper or qa */
        const char *kind = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "kind")), *goal = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "goal")),
                   *check = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "check"));
        int spec = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "spec")) || (kind && !strcmp(kind, "spec"));   /* work through SPEC.md: one item per iteration, fresh each time */
        int k = !kind || !strcmp(kind, "custom") || spec ? LCK_CUSTOM : !strcmp(kind, "uper") ? LCK_UPER : !strcmp(kind, "qa") ? LCK_QA : !strcmp(kind, "goal") ? LCK_GOAL
              : !strcmp(kind, "ralph") ? LCK_RALPH : !strcmp(kind, "triage") ? LCK_TRIAGE : -1;   /* (Ralph and triage: roadmap 141) */
        char **tks = NULL;   /* a triage's tickets: pasted, or the repository's open GitHub issues (as the desktop loads them, work/triage) */
        int ntk = 0;
        char tkwhy[200] = "";
        if (k == LCK_TRIAGE && t && !t->tn.busy) {
            const char *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "tickets"));
            char *src = NULL;
            if (tx && *tx) src = strdup(tx);
            else {
                char gh[1100], cmd[1300];
                int code = 1;
                char *o = NULL;
                if (pl_find_program("gh", gh, sizeof gh)) { snprintf(cmd, sizeof cmd, "'%s' issue list --state open --limit 40 --json number,title,body", gh); o = pl_run(cmd, t->folder, NULL, 4u << 20, 60000, &code); }
                cJSON *arr = code == 0 && o ? cJSON_Parse(o) : NULL;
                const cJSON *it;
                size_t cap = 1, n = 0;
                cJSON_ArrayForEach(it, arr) { const char *bo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "body")), *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "title")); cap += (ti ? strlen(ti) : 0) + (bo ? (strlen(bo) > 1500 ? 1500 : strlen(bo)) : 0) + 40; }
                src = cJSON_IsArray(arr) ? malloc(cap) : NULL;
                if (src) {
                    src[0] = 0;
                    cJSON_ArrayForEach(it, arr) {
                        const cJSON *num = cJSON_GetObjectItemCaseSensitive(it, "number");
                        const char *bo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "body")), *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "title"));
                        n += (size_t)snprintf(src + n, cap - n, "#%d %s\n%.1500s\n---\n", cJSON_IsNumber(num) ? num->valueint : 0, ti ? ti : "", bo ? bo : "");
                    }
                }
                if (!src) snprintf(tkwhy, sizeof tkwhy, "No tickets: paste them, or run it where gh lists the repository's GitHub issues (gh, signed in, in a GitHub repository).");
                cJSON_Delete(arr);
                free(o);
            }
            if (src) ntk = triage_split(src, &tks);
            free(src);
            if (!ntk && !tkwhy[0]) snprintf(tkwhy, sizeof tkwhy, "No tickets to triage: paste them (one a line, or blocks between --- lines), or none for the repository's open GitHub issues.");
            if (!goal) goal = "";
        }
        if (k == LCK_RALPH && !goal) goal = NULL;
        SpecInfo spi;
        if (spec) { k = LCK_CUSTOM; if (!goal) goal = k_spec_loop_goal; }
        SLoop *L = NULL;
        for (int i = 0; i < 16 && !L; i++) if (!g_loops[i].used) L = &g_loops[i];   /* an unused slot; else the oldest finished loop, one holding a triage's results last (roadmap 141) */
        for (int pass = 0; pass < 2 && !L; pass++)
            for (int i = 0; i < 16; i++) if (!sloop_active(&g_loops[i]) && g_loops[i].core.state != LCS_PAUSED && (pass || !g_loops[i].nresults) && (!L || g_loops[i].id < L->id)) L = &g_loops[i];
        int busy_loop = 0;
        for (int i = 0; i < 16; i++) if (g_loops[i].used && g_loops[i].tid == t->id && (sloop_active(&g_loops[i]) || g_loops[i].core.state == LCS_PAUSED)) busy_loop = 1;
        char gerr[300] = "";
        HThread *gt = NULL;
        if (k == LCK_GOAL && goal && L && !t->tn.busy && !busy_loop) {   /* a goal: in its own worktree, from this thread's project */
            const char *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "name"));
            char wn[64];
            snprintf(wn, sizeof wn, "goal-%.40s", nm && *nm ? nm : "goal");
            gt = worktree_thread_new(t->wt_main[0] ? t->wt_main : t->folder, wn, t->agent, NULL, gerr, sizeof gerr);
        }
        if (k < 0) j->resp = err_reply(400, "kind: custom, ralph, uper, qa, triage, spec or goal", &j->resp_len);
        else if (k == LCK_TRIAGE && !ntk && !t->tn.busy && !busy_loop) j->resp = err_reply(400, tkwhy, &j->resp_len);
        else if (k == LCK_GOAL && goal && L && !t->tn.busy && !busy_loop && !gt) j->resp = err_reply(400, gerr[0] ? gerr : "A goal needs a git repository: it runs in its own worktree.", &j->resp_len);
        else if (!goal && k != LCK_QA) j->resp = err_reply(400, k == LCK_RALPH ? "a prompt, please: the same one goes each time" : "a goal, please", &j->resp_len);
        else if (k == LCK_QA && (!check || !*check)) j->resp = err_reply(400, "a QA loop needs a check: the test command", &j->resp_len);
        else if (spec && (!sspec_read(t, &spi, NULL, 0) || !spi.next_line)) j->resp = err_reply(409, spi.total ? "Every spec item is done already." : "This project has no SPEC.md with open items yet.", &j->resp_len);
        else if (t->tn.busy || busy_loop) j->resp = err_reply(409, "this thread is busy (a turn, or a loop)", &j->resp_len);
        else if (!L) j->resp = err_reply(503, "too many loops", &j->resp_len);
        else {
            if (L->used) { sloop_free_triage(L); loop_core_free(&L->core); free(L->goal); if (L->gc) { goal_free(L->gc); free(L->gc); } }
            memset(L, 0, sizeof *L);
            if (gt) t = gt;   /* (a goal runs in its own worktree's thread) */
            L->used = 1; L->id = ++g_loop_seq; L->tid = t->id;
            L->core.kind = k; L->core.last_check_code = -1; L->core.state = LCS_STARTING;
            snprintf(L->core.marker, sizeof L->core.marker, "%s", k == LCK_UPER ? "LOOP_DONE" : "LOOP_DONE");
            if (check) snprintf(L->core.check, sizeof L->core.check, "%s", check);
            const cJSON *x;
            if ((x = cJSON_GetObjectItemCaseSensitive(in, "max_iterations")) && cJSON_IsNumber(x)) L->core.max_iter = x->valueint; else L->core.max_iter = k == LCK_UPER || spec ? 30 : 10;
            if ((x = cJSON_GetObjectItemCaseSensitive(in, "max_minutes")) && cJSON_IsNumber(x)) L->core.max_minutes = x->valueint;
            if ((x = cJSON_GetObjectItemCaseSensitive(in, "max_cost")) && cJSON_IsNumber(x)) L->core.max_cost = x->valuedouble;
            if ((x = cJSON_GetObjectItemCaseSensitive(in, "stall_limit")) && cJSON_IsNumber(x)) L->core.stall_limit = x->valueint; else L->core.stall_limit = 3;
            L->core.fresh = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "fresh")) || ((spec || k == LCK_RALPH) && !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(in, "fresh")));   /* (Ralph: a fresh session each time, the desktop's default) */
            if (k == LCK_TRIAGE) { L->tickets = tks; L->core.ntickets = ntk; tks = NULL; if (!cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(in, "max_iterations"))) L->core.max_iter = (ntk + 9) / 10 + 1; }
            L->spec = spec;
            L->goal = goal ? strdup(goal) : NULL;
            L->started = (long long)(pl_now_ms() / 1000);
            L->cost_at_start = t->cost;
            if (k == LCK_GOAL) {   /* work/goal_core: its journal, checkpoints, report; a fresh session each turn; the definition of done as its check */
                const char *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "name")), *dw = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "done_when"));
                L->gc = calloc(1, sizeof *L->gc);
                goal_init(L->gc, goal, dw);
                snprintf(L->name, sizeof L->name, "%.90s", nm && *nm ? nm : goal);
                snprintf(L->core.marker, sizeof L->core.marker, "%s", k_goal_marker);
                snprintf(L->core.check, sizeof L->core.check, "the definition of done");
                L->core.fresh = 1;
                if (!cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(in, "max_iterations"))) L->core.max_iter = 100;
                if (!cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(in, "stall_limit"))) L->core.stall_limit = 4;
                snprintf(t->title, sizeof t->title, "Goal: %.150s", L->name);
                add_entry(t, "info", "Goal started, in its own worktree: a turn at a time, the project's definition of done after each, a checkpoint (a commit) after each turn that "
                                     "changed something. It stops when the agent says GOAL DONE and the checks pass, or at a cap, or when turns stop changing anything.", 1);
                sgoal_write_report(L);
                sloop_start_iter(L);
                save_index();
                j->resp = reply(200, sloop_json(L), &j->resp_len);
                goto loop_made;
            }
            char line[300];
            snprintf(line, sizeof line, "Loop started (%s)%s%s", k == LCK_UPER ? "Understand \xE2\x86\x92 Plan \xE2\x86\x92 Execute \xE2\x86\x92 Reflect" : k == LCK_QA ? "QA" : k == LCK_RALPH ? "Ralph: the same prompt, a fresh session each time" : k == LCK_TRIAGE ? "ticket triage, ten tickets a turn" : "custom",
                     check ? ": the check is " : "", check ? check : "");
            if (k == LCK_TRIAGE) { char ln[80]; snprintf(ln, sizeof ln, "Loaded %d ticket%s.", L->core.ntickets, L->core.ntickets == 1 ? "" : "s"); add_entry(t, "info", ln, 1); }
            add_entry(t, "info", spec ? "Working through the spec: one item per iteration, until every item in SPEC.md is ticked." : line, 1);
            if (k == LCK_QA) { L->core.precheck = 1; sloop_run_check(L); }   /* maybe it's green already */
            else sloop_start_iter(L);
            j->resp = reply(200, sloop_json(L), &j->resp_len);
        loop_made:;
        }
        if (tks) triage_free(tks, ntk);   /* (not taken: refused) */
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/share")) {   /* who else may watch, comment, answer, take control */
        int lv = share_level_parse(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "level")));
        if (lv < 0) j->resp = err_reply(400, "level: private, watch, comment, approve or control", &j->resp_len);
        else {
            t->share = lv;
            t->ev_known = 0;   /* its events go to the people who may see it now */
            save_index();
            char m[160];
            snprintf(m, sizeof m, lv ? "Shared: %s." : "Private again: %s.", share_level_words(lv));
            add_entry(t, "info", m, 1);
            j->resp = ok_reply(&j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/comment")) {   /* a teammate's comment: in the thread, not to the agent */
        const char *tx = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "text"));
        if (!tx || !*tx) j->resp = err_reply(400, "the comment, please", &j->resp_len);
        else {
            add_entry(t, "comment", tx, 1);
            if (t->mirror && strcmp(g_actor, t->owner)) mirror_pull_add(smq(t), MN_COMMENT, g_actor, tx);   /* to the desktop's conversation too */
            j->resp = ok_reply(&j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/comment/send")) {   /* pass a comment to the agent (the last one, unless "index") */
        const cJSON *ix = cJSON_GetObjectItemCaseSensitive(in, "index");
        int k = -1;
        for (int i = t->ne - 1; i >= 0 && k < 0; i--) if (!strcmp(t->e[i].role, "comment") && (!cJSON_IsNumber(ix) || i == ix->valueint)) k = i;
        if (k < 0) j->resp = err_reply(404, "no comment to pass on", &j->resp_len);
        else if (t->tn.busy) j->resp = err_reply(409, "The agent is busy: pass it on when the turn ends.", &j->resp_len);
        else {
            size_t n = strlen(t->e[k].text) + 120;
            char *m = malloc(n);
            snprintf(m, n, "A comment from %s on this thread:\n\n%s", t->e[k].who[0] ? t->e[k].who : "a teammate", t->e[k].text);
            thread_send(t, m);
            free(m);
            j->resp = ok_reply(&j->resp_len);
        }
    } else if (!strncmp(r->path, "/api/spec", 9)) {   /* the project's spec: how far, create it, the next item */
        SpecInfo si;
        char path[1100];
        int have = sspec_read(t, &si, path, sizeof path);
        if (!strcmp(r->path, "/api/spec/create") && !strcmp(r->method, "POST")) {
            if (!have && !pl_write_file(path, k_spec_template, strlen(k_spec_template))) { j->resp = err_reply(500, "Couldn't create SPEC.md", &j->resp_len); goto spec_done; }
            if (!have) add_entry(t, "info", "Created SPEC.md: write the goal and the requirements (a checklist), then Ctrl+K > Work on the next spec item.", 1);
            have = sspec_read(t, &si, path, sizeof path);
        } else if (!strcmp(r->path, "/api/spec/next") && !strcmp(r->method, "POST")) {
            char m[1400];
            if (!have || !si.next_line) { j->resp = err_reply(409, have ? "Every spec item is done." : "This project has no SPEC.md yet.", &j->resp_len); goto spec_done; }
            if (t->tn.busy) { j->resp = err_reply(409, "The agent is busy: send the next spec item when the turn ends.", &j->resp_len); goto spec_done; }
            spec_next_prompt(&si, m, sizeof m);
            thread_send(t, m);
        } else if (strcmp(r->path, "/api/spec")) { j->resp = err_reply(404, "no such endpoint", &j->resp_len); goto spec_done; }
        {
            cJSON *o = cJSON_CreateObject();
            cJSON_AddBoolToObject(o, "exists", have);
            cJSON_AddStringToObject(o, "path", path);
            cJSON_AddNumberToObject(o, "total", si.total);
            cJSON_AddNumberToObject(o, "done", si.done);
            if (si.next_line) cJSON_AddStringToObject(o, "next", si.next);
            j->resp = reply(200, o, &j->resp_len);
        }
      spec_done:;
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/memory/search")) {   /* the project's earlier threads about it */
        const char *mq = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "query"));
        if (!mq || !*mq) j->resp = err_reply(400, "what are you looking for?", &j->resp_len);
        else {
            int top[5], n = smem_rank(t, mq, top, 5);
            const char *titles[5];
            int ord[5];
            for (int i = 0; i < n; i++) { titles[i] = g_t[top[i]]->title; ord[i] = i; }
            char *m = mem_list(mq, titles, ord, n);   /* in the thread, as the desktop shows it */
            add_entry(t, "info", m ? m : "No earlier thread in this project matches that.", 1);
            free(m);
            if (n) t->related = g_t[top[0]]->id;   /* the best: what "give" gives */
            cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "matches");
            for (int i = 0; i < n; i++) { cJSON *x = cJSON_CreateObject(); cJSON_AddNumberToObject(x, "thread", g_t[top[i]]->id); cJSON_AddStringToObject(x, "title", titles[i]); cJSON_AddItemToArray(a, x); }
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/memory/give")) {   /* give the agent what an earlier thread found */
        const cJSON *f = cJSON_GetObjectItemCaseSensitive(in, "from");
        const HThread *o = by_id(cJSON_IsNumber(f) ? f->valueint : t->related);
        if (!o || o == t) j->resp = err_reply(404, "Which earlier thread? (search first, or from: its id)", &j->resp_len);
        else if (t->tn.busy) j->resp = err_reply(409, "The agent is busy: give it the earlier thread's notes when the turn ends.", &j->resp_len);
        else { char *d = smem_digest(o); thread_send(t, d); free(d); j->resp = reply(200, cJSON_CreateObject(), &j->resp_len); }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/races")) {   /* race agents on a task, from this thread's repository */
        const char *task = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "task"));
        char m[400] = "";
        int rid = task && *task ? srace_start(t, task, cJSON_GetObjectItemCaseSensitive(in, "agents"), m, sizeof m) : 0;
        if (!task || !*task) j->resp = err_reply(400, "the task, please", &j->resp_len);
        else if (!rid) j->resp = err_reply(400, m[0] ? m : "couldn't start the race", &j->resp_len);
        else j->resp = reply(200, srace_json(srace_by_id(rid)), &j->resp_len);
    } else if (!strcmp(r->method, "POST") && (!strcmp(r->path, "/api/worktree/merge") || !strcmp(r->path, "/api/worktree/discard"))) {
        int merge = !strcmp(r->path, "/api/worktree/merge");
        char m[700];
        int conflict = 0;
        if (!t->wt_branch[0]) j->resp = err_reply(400, "this thread isn't in a worktree", &j->resp_len);
        else if (t->tn.busy) j->resp = err_reply(409, "Wait for the turn to finish first", &j->resp_len);
        else if (merge && git_is_dirty(t->folder)) j->resp = err_reply(409, "This worktree has uncommitted changes. Commit them first, then merge again.", &j->resp_len);
        else if (merge && !git_worktree_merge(t->wt_main, t->wt_branch, m, sizeof m, &conflict)) {   /* the git core's, its words */
            add_entry(t, "error", m, 1);
            if (conflict) add_entry(t, "info", "Resolve the conflicts in your main working copy, commit, then remove this worktree.", 1);
            j->resp = err_reply(409, m, &j->resp_len);
        } else {
            if (merge) add_entry(t, "info", m, 1);
            if (t->proc) { pl_proc_kill(t->proc); pl_proc_finish(t->proc, 2000); t->proc = NULL; turn_closed(&t->tn); }
            git_worktree_remove(t->wt_main, t->folder, t->wt_branch, 1);   /* merged or discarded: its folder and branch go */
            add_entry(t, "info", merge ? "The worktree and its branch are removed; this thread's history stays." : "Discarded: the worktree and its branch are deleted.", 1);
            t->wt_branch[0] = 0;
            save_index();
            j->resp = ok_reply(&j->resp_len);
        }
    } else if (!strncmp(r->path, "/api/mirror/", 12) && !t->mirror) {
        j->resp = err_reply(400, "That thread isn't a desktop's.", &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/mirror/push")) {   /* the desktop: its conversation, working, an approval */
        const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "markdown"));
        const cJSON *ap = cJSON_GetObjectItemCaseSensitive(in, "approval");
        int busy = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "busy"));
        int changed = busy != t->mirror_busy;
        if (md && (!t->mirror_md || strcmp(md, t->mirror_md))) { free(t->mirror_md); t->mirror_md = strdup(md); changed = 1; }
        const char *at = cJSON_GetStringValue(ap);
        if (at ? !t->mirror_appr || strcmp(at, t->mirror_appr) : t->mirror_appr != NULL) { free(t->mirror_appr); t->mirror_appr = at ? strdup(at) : NULL; changed = 1; }
        t->mirror_busy = busy;
        if (changed) {
            t->updated = (long long)time(NULL);
            t->ev_known = 0;   /* the team's views follow */
            if (md) save_index();
            if (at && t->mq) t->mq->answer = -1;   /* a new request: an old answer isn't for it */
        }
        j->resp = ok_reply(&j->resp_len);
    } else if (!strcmp(r->path, "/api/mirror/pull")) {   /* the desktop: what the team did since */
        MirrorPull none;
        mirror_pull_clear(&none);
        char *js = mirror_pull_json(t->mq ? t->mq : &none);
        if (t->mq) mirror_pull_clear(t->mq);
        t->mirror_seen = t->ne;   /* in the desktop's conversation from now on */
        t->ev_known = 0;
        j->resp = http_response(200, "application/json", js, strlen(js), &j->resp_len);
        free(js);
    } else if (t->mirror && !strcmp(r->method, "POST") && (!strcmp(r->path, "/api/send") || !strcmp(r->path, "/api/stop"))) {   /* for the desktop to do */
        const char *text = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "text")) : NULL;
        int stop = !strcmp(r->path, "/api/stop");
        if (!stop && (!text || !*text)) j->resp = err_reply(400, "no text", &j->resp_len);
        else if (!mirror_pull_add(smq(t), stop ? MN_STOP : MN_SEND, g_actor, text)) j->resp = err_reply(409, "The desktop hasn't caught up yet: try again in a moment.", &j->resp_len);
        else {
            char m[300];
            snprintf(m, sizeof m, stop ? "Asked %s's desktop to stop the turn." : "Sent to %s's desktop: %.200s", t->owner, stop ? "" : text);
            add_entry(t, "info", m, 1);
            j->resp = ok_reply(&j->resp_len);
        }
    } else if (t->mirror && !strcmp(r->method, "POST") && !strcmp(r->path, "/api/approve")) {   /* the answer goes to the desktop */
        int choice = in ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "choice")) : -1;
        if (!t->mirror_appr || choice < 0 || choice > 2) j->resp = err_reply(400, "nothing to approve", &j->resp_len);
        else {
            MirrorPull *mp = smq(t);
            mp->answer = choice;
            snprintf(mp->answer_who, sizeof mp->answer_who, "%s", g_actor);
            free(t->mirror_appr);
            t->mirror_appr = NULL;   /* answered: until the desktop says otherwise */
            add_entry(t, "info", choice == 2 ? "Declined" : choice == 1 ? "Approved for the rest of this session" : "Approved", 1);
            j->resp = ok_reply(&j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/plain")) {   /* the plain-language mode (work/plain_lang): where it stands for this thread; its own level, or its project's */
        char m[600] = "";
        if (!t) { j->resp = err_reply(404, "no such thread", &j->resp_len); goto plain_done; }
        if (!strcmp(r->method, "POST")) {
            const char *lv = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "level")), *sc = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "scope"));
            int proj = sc && !strcmp(sc, "project"), inherit = lv && !strcmp(lv, "project") && !proj, l = inherit ? PL_INHERIT : plain_level_parse(lv);
            if (!inherit && l < 0) { j->resp = err_reply(400, "level: off, light, standard or strict (a thread: or \"project\")", &j->resp_len); goto plain_done; }
            if (proj) {
                if (!plain_project_save(splain_folder(t), l)) { j->resp = err_reply(500, "couldn't write .c3code/language.json", &j->resp_len); goto plain_done; }
                snprintf(m, sizeof m, "This project's plain-language mode: %s (%s). It's in .c3code/language.json: commit it to share it.", plain_level_name(l), plain_level_about(l));
            } else {
                t->plain_own = l == PL_INHERIT ? 0 : l + 1;
                int e = splain_level(t);
                snprintf(m, sizeof m, "Plain-language mode for this thread: %s%s (%s). It applies from the next message, to what c3code sends the agent and the prose it writes back; never to code.",
                         plain_level_name(e), l == PL_INHERIT ? ", as the project" : "", plain_level_about(e));
            }
            add_entry(t, "info", m, 1);
            t->ev_known = 0;
            save_index();
        }
        {
            cJSON *o = cJSON_CreateObject();
            int e = splain_level(t), pj = splain_project(t);
            cJSON_AddStringToObject(o, "thread", t->plain_own ? plain_level_name(t->plain_own - 1) : "project");
            cJSON_AddStringToObject(o, "project", plain_level_name(pj));
            cJSON_AddStringToObject(o, "level", plain_level_name(e));
            cJSON_AddStringToObject(o, "about", plain_level_about(e));
            cJSON_AddNumberToObject(o, "rules", plain_rule_count(e));
            if (t->ste_total) { cJSON *sc = cJSON_AddObjectToObject(o, "last_reply"); cJSON_AddNumberToObject(sc, "score", t->ste_score); cJSON_AddNumberToObject(sc, "sentences", t->ste_total); cJSON_AddNumberToObject(sc, "marked", t->ste_marked); }
            if (m[0]) cJSON_AddStringToObject(o, "message", m);
            j->resp = reply(200, o, &j->resp_len);
        }
        plain_done:;
    } else if (!strcmp(r->path, "/api/plain/trial")) {   /* POST {id, text, level}: the trial starts, from this thread */
        char err[400] = "";
        const char *lv = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "level"));
        int l = lv ? plain_level_parse(lv) : PL_STANDARD, tid = 0;
        if (!t) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else if (l <= PL_OFF) j->resp = err_reply(400, "level: light, standard or strict", &j->resp_len);
        else if (!(tid = strial_start(t, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "text")), l, err, sizeof err))) j->resp = err_reply(400, err, &j->resp_len);
        else { cJSON *o = cJSON_CreateObject(); cJSON_AddNumberToObject(o, "trial", tid); j->resp = reply(202, o, &j->resp_len); }
    } else if (!strcmp(r->path, "/api/plain/tighten") || !strcmp(r->path, "/api/sharpen")) {   /* what you typed, rewritten by a helper to the rules, or as a clear brief (roadmap 112); you check it before it goes */
        int brief = !strcmp(r->path, "/api/sharpen");
        if (!t) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else if (!strcmp(r->method, "POST")) {
            char m[200];
            if (!stighten_start(t, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "text")), brief, m, sizeof m)) j->resp = err_reply(409, m, &j->resp_len);
            else { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "state", "working"); j->resp = reply(202, o, &j->resp_len); }
        } else {
            cJSON *o = cJSON_CreateObject();
            int st = t->tighten_brief == brief ? t->tighten_state : 0;   /* (the other kind's isn't this one's) */
            cJSON_AddStringToObject(o, "state", st == 1 ? "working" : st == 2 ? "done" : st == 3 ? "failed" : "none");
            if (st == 2 && t->tightened) cJSON_AddStringToObject(o, "text", t->tightened);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/bookmark")) {   /* bookmarks (roadmap 121): POST {id, entry} or {id, last: true} marks or unmarks one; GET ?id=&entry= gives one whole */
        if (!strcmp(r->method, "POST")) {
            const cJSON *en = cJSON_GetObjectItemCaseSensitive(in, "entry");
            int e = cJSON_IsNumber(en) ? en->valueint : -1;
            if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "last"))) for (int k = t->ne - 1; k >= 0 && e < 0; k--) if (!strcmp(t->e[k].role, "assistant")) e = k;
            if (e < 0 || e >= t->ne) j->resp = err_reply(400, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "last")) ? "No reply to bookmark yet." : "Which message: {\"entry\": n} (the thread's entries), or {\"last\": true}.", &j->resp_len);
            else {
                int at = -1;
                for (int k = 0; k < t->nbm; k++) if (t->bm[k] == e) at = k;
                int on = at < 0;
                if (!on) { memmove(&t->bm[at], &t->bm[at + 1], (size_t)(t->nbm - at - 1) * sizeof(int)); t->nbm--; }
                else if (t->nbm < 64) t->bm[t->nbm++] = e;
                else { j->resp = err_reply(409, "64 bookmarks in this thread already: take one off first.", &j->resp_len); goto bm_done; }
                save_index();
                t->ev_known = 0;
                cJSON *o = cJSON_CreateObject();
                cJSON_AddNumberToObject(o, "entry", e);
                cJSON_AddBoolToObject(o, "marked", on);
                cJSON_AddNumberToObject(o, "count", t->nbm);
                j->resp = reply(200, o, &j->resp_len);
            }
        } else {
            char ev[16] = "";
            int e = http_query_get(r->query, "entry", ev, sizeof ev) ? atoi(ev) : -1;
            if (e < 0 || e >= t->ne) j->resp = err_reply(404, "no such entry", &j->resp_len);
            else { cJSON *o = cJSON_CreateObject(); cJSON_AddNumberToObject(o, "entry", e); cJSON_AddStringToObject(o, "role", t->e[e].role); cJSON_AddStringToObject(o, "text", t->e[e].text ? t->e[e].text : ""); j->resp = reply(200, o, &j->resp_len); }
        }
        bm_done:;
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/prompts/save")) {   /* {id, name}: the thread as one of your saved prompts (roadmap 120), as the desktop saves one as a recipe */
        const char *msgs[8];
        int k = 0;
        for (int i = 0; i < t->ne && k < 8; i++) if (!strcmp(t->e[i].role, "user") && t->e[i].text && *t->e[i].text) msgs[k++] = t->e[i].text;
        char *body = sp_steps_body(t->title, msgs, k);
        if (!body) j->resp = err_reply(409, "Nothing to save: this thread has no messages of yours.", &j->resp_len);
        else {
            const char *want = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "name"));
            SavedPrompt sp[64];
            int nsp = sprompts_load(sp, 64);   /* (the starter set written first, where there's no prompts.md) */
            char name[64], p[1100];
            sp_unique_name(sp, nsp, want && *want ? want : t->title, name, sizeof name);
            sp_free(sp, nsp);
            snprintf(p, sizeof p, "%s/prompts.md", g_data);
            char *old = pl_read_file(p, NULL);
            size_t L = (old ? strlen(old) : 0) + strlen(body) + strlen(name) + 16;
            char *all = malloc(L);
            snprintf(all, L, "%s%s\n## %s\n%s", old ? old : "", old && *old && old[strlen(old) - 1] != '\n' ? "\n" : "", name, body);
            if (!pl_write_file(p, all, strlen(all))) j->resp = err_reply(500, "Couldn't write prompts.md.", &j->resp_len);
            else {
                char m[300];
                snprintf(m, sizeof m, "Saved as the prompt \xE2\x80\x9C%s\xE2\x80\x9D: it's offered after \"/\", with {{task}} for you to fill in.", name);
                add_entry(t, "info", m, 1);
                t->ev_known = 0;
                cJSON *o = cJSON_CreateObject();
                cJSON_AddStringToObject(o, "name", name);
                j->resp = reply(200, o, &j->resp_len);
            }
            free(old); free(all);
        }
        free(body);
    } else if (!strcmp(r->path, "/api/notes")) {   /* project notes (roadmap 118): POST {id} asks a helper about the thread's last exchange; GET its state and the rules */
        if (!strcmp(r->method, "POST")) {
            char *rep2 = last_reply(t), m[200];
            const char *asked = NULL;
            for (int k = t->ne - 1; k >= 0 && !asked; k--) if (!strcmp(t->e[k].role, "user")) asked = t->e[k].text;
            if (t->tn.busy) j->resp = err_reply(409, "It's working: ask when the turn is over.", &j->resp_len);
            else if (!rep2 || !*rep2) j->resp = err_reply(409, "Nothing to learn from yet: no finished reply in this thread.", &j->resp_len);
            else {
                char top[1024], p[1100];
                if (!git_toplevel(t->folder, top, sizeof top)) snprintf(top, sizeof top, "%s", t->folder);
                snprintf(p, sizeof p, "%s/AGENTS.md", top);
                char *agents = pl_read_file(p, NULL), *pr = notes_prompt(agents, asked, rep2);
                if (!pr || !stighten_start(t, pr, 2, m, sizeof m)) j->resp = err_reply(409, pr ? m : "no memory", &j->resp_len);
                else { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "state", "working"); j->resp = reply(202, o, &j->resp_len); }
                free(agents); free(pr);
            }
            free(rep2);
        } else {
            cJSON *o = cJSON_CreateObject();
            int st = t->tighten_brief == 2 ? t->tighten_state : 0;
            cJSON_AddStringToObject(o, "state", st == 1 ? "working" : st == 2 ? "done" : st == 3 ? "failed" : "none");
            if (st == 2) {
                char rules[NOTES_MAX][NOTES_RULE];
                int n = notes_parse(t->tightened, rules, NOTES_MAX);
                cJSON *a = cJSON_AddArrayToObject(o, "rules");
                for (int k = 0; k < n; k++) cJSON_AddItemToArray(a, cJSON_CreateString(rules[k]));
            }
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/notes/keep")) {   /* {id, rule}: one rule under "## Notes" in the project's main context file (roadmap 118) */
        const char *ru = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "rule"));
        char rule[NOTES_RULE] = "";
        if (ru) { size_t a = 0, b = strlen(ru); while (ru[a] == ' ' || ru[a] == '-') a++; while (b > a && (ru[b - 1] == ' ' || ru[b - 1] == '\n')) b--; if (b - a < sizeof rule) snprintf(rule, sizeof rule, "%.*s", (int)(b - a), ru + a); }
        if (!rule[0] || strpbrk(rule, "\r\n")) j->resp = err_reply(400, "The rule: one line, at most 400 characters: {\"rule\": \"Run npm run lint before committing.\"}.", &j->resp_len);
        else {
            char top[1024], pa[1100], pc[1100];
            struct stat st;
            if (!git_toplevel(t->folder, top, sizeof top)) snprintf(top, sizeof top, "%s", t->folder);
            snprintf(pa, sizeof pa, "%s/AGENTS.md", top);
            snprintf(pc, sizeof pc, "%s/CLAUDE.md", top);
            int cm = notes_claude_main(stat(pa, &st) == 0, stat(pc, &st) == 0);
            const char *path = cm ? pc : pa;
            char *cur = pl_read_file(path, NULL), *out = notes_add(cur, rule);
            if (!out || !pl_write_file(path, out, strlen(out))) j->resp = err_reply(500, "Couldn't write the project's context file.", &j->resp_len);
            else {
                char m[600];
                snprintf(m, sizeof m, "Remembered for this project (%s): %s", cm ? "CLAUDE.md" : "AGENTS.md", rule);
                add_entry(t, "info", m, 1);
                t->ev_known = 0;
                cJSON *o = cJSON_CreateObject();
                cJSON_AddStringToObject(o, "file", path);
                j->resp = reply(200, o, &j->resp_len);
            }
            free(cur); free(out);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/handoff")) {   /* write a handoff of this thread (work/handoff_core) */
        const char *rc = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "for"));
        char m[200];
        if (!t) j->resp = err_reply(404, "no such thread", &j->resp_len);
        else if (!shandoff_start(t, rc, r->host, m, sizeof m)) j->resp = err_reply(409, m, &j->resp_len);
        else { cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "writing", 1); j->resp = reply(202, o, &j->resp_len); }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/thread/model")) {   /* a thread's model: one of an endpoint's ("local"), or the agent's own */
        const char *lo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "local")), *mo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "model"));
        PrivacyPolicy pp;
        char mwhy[600] = "";
        int pg = privacy_load(t->folder, &pp);
        const LocalEndpoint *e = lo && *lo ? local_find(&g_local, lo) : NULL;
        if (lo && *lo && !e) j->resp = err_reply(404, "no such local endpoint (GET /api/local)", &j->resp_len);
        else if (pg < 0) j->resp = err_reply(400, pp.error, &j->resp_len);
        else if ((e && !local_agent_ok(t->agent, e, mwhy, sizeof mwhy)) || !privacy_allows(&pp, t->agent, e, mwhy, sizeof mwhy)) j->resp = err_reply(409, mwhy, &j->resp_len);   /* said where you pick */
        else if (t->proc && !e && !t->local_ep[0] && t->tn.kind == TK_CLAUDE && turn_set_model(&t->tn, mo ? mo : "", t->tn.live_effort)) {   /* Claude Code's running session: in place (roadmap 55b), its answer said in the thread */
            snprintf(t->model, sizeof t->model, "%s", mo ? mo : "");
            if (t->tn.busy) add_entry(t, "info", "Switching the model when this turn ends, in place: no restart.", 1);
            t->ev_known = 0;
            save_index();
            j->resp = ok_reply(&j->resp_len);
        }
        else if (t->tn.busy) j->resp = err_reply(409, "It's working: change its model when the turn is over.", &j->resp_len);
        else {
            snprintf(t->local_ep, sizeof t->local_ep, "%s", e ? e->name : "");
            snprintf(t->model, sizeof t->model, "%s", mo ? mo : "");
            if (t->proc) { pl_proc_kill(t->proc); pl_proc_finish(t->proc, 2000); t->proc = NULL; turn_closed(&t->tn); }   /* the next message starts it on the model chosen */
            char m[600];
            if (e) snprintf(m, sizeof m, "This thread now uses %s on %s (%s)%s. It takes effect from the next message.", t->model[0] ? t->model : "the default model", e->name, e->url,
                            local_host_private(e->url, NULL) ? ": nothing leaves your network" : "");
            else snprintf(m, sizeof m, "This thread now uses %s.", t->model[0] ? t->model : "the agent's own default model");
            add_entry(t, "info", m, 1);
            t->ev_known = 0;
            save_index();
            j->resp = ok_reply(&j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/takeover")) {   /* continue a desktop's thread here, as a thread of yours */
        const char *folder = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "folder")), *agent = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "agent"));
        struct stat st;
        if (!t->mirror) j->resp = err_reply(400, "Only a desktop's thread can be taken over: this one runs here already.", &j->resp_len);
        else if (!folder || stat(folder, &st) || !S_ISDIR(st.st_mode)) j->resp = err_reply(400, "Where? (folder: the project, on this computer)", &j->resp_len);
        else {
            HThread *n = thread_new(folder, NULL, agent ? agent : "claude");
            if (!n) j->resp = err_reply(400, "unknown agent: claude, codex, grok, opencode, cursor, gemini, qwen, goose or copilot", &j->resp_len);
            else {
                char *md = smirror_markdown(t), *pr = mirror_takeover_prompt(t->owner, t->title, md);
                snprintf(n->title, sizeof n->title, "%.180s", t->title);
                thread_send(n, pr);
                free(pr);
                free(md);
                MirrorPull *mp = smq(t);
                snprintf(mp->took_who, sizeof mp->took_who, "%s", g_actor);
                mp->took_thread = n->id;
                char m[300];
                snprintf(m, sizeof m, "%s took this over on the team server: it goes on there (thread %d).", g_actor, n->id);
                add_entry(t, "info", m, 1);
                save_index();
                cJSON *o = cJSON_CreateObject();
                cJSON_AddNumberToObject(o, "id", n->id);
                j->resp = reply(200, o, &j->resp_len);
            }
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/walk")) {   /* the agent walks you through its last turn's changes (roadmap 133: the desktop's request) */
        char bwhy[300];
        if (t->tn.busy) j->resp = err_reply(409, "It's working: ask when the turn is over.", &j->resp_len);
        else if (tb_refuses(&t->budget, t->cost, bwhy, sizeof bwhy)) j->resp = err_reply(409, bwhy, &j->resp_len);
        else { t->done_rounds = 0; t->task_failed = 0; j->resp = thread_send(t, explain_walk_prompt()) ? ok_reply(&j->resp_len) : err_reply(500, "couldn't reach the agent", &j->resp_len); }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/new_like")) {   /* a thread like this one (roadmap 133): its folder, agent, model and mode */
        HThread *n = thread_new(t->folder, t->mode, t->agent);
        if (!n) j->resp = err_reply(500, "couldn't open a thread", &j->resp_len);
        else {
            snprintf(n->model, sizeof n->model, "%s", t->model);
            save_index();
            cJSON *o = cJSON_CreateObject();
            cJSON_AddNumberToObject(o, "thread", n->id);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/project_settings")) {   /* the project's settings (roadmap 135, part 1): GET; POST {id, setup, copy, after_turn, quiet, before_commit} (those given) */
        char key[1100];
        sproj_key(t->folder, t->wt_main, key, sizeof key);
        const cJSON *wh0 = cJSON_GetObjectItemCaseSensitive(in, "webhook"), *bu0 = cJSON_GetObjectItemCaseSensitive(in, "budget");   /* (roadmap 136: checked before anything changes) */
        const char *u0 = cJSON_IsString(wh0) ? wh0->valuestring : "";
        while (*u0 == ' ') u0++;
        double v0 = cJSON_IsNumber(bu0) ? bu0->valuedouble : cJSON_IsString(bu0) ? atof(bu0->valuestring) : 0;
        if (!strcmp(r->method, "POST") && *u0 && (strlen(u0) >= 1000 || (strncmp(u0, "http://", 7) && strncmp(u0, "https://", 8)) || strpbrk(u0, " '\"\\"))) j->resp = err_reply(400, "The webhook is an http:// or https:// address.", &j->resp_len);
        else if (!strcmp(r->method, "POST") && (v0 < 0 || v0 != v0 || v0 > 1e6)) j->resp = err_reply(400, "The daily budget is an amount in dollars (0: none).", &j->resp_len);
        else {
        if (!strcmp(r->method, "POST")) {
            static const char *const k_f[] = { "setup", "copy", "after_turn", "before_commit", NULL };
            cJSON *o2 = cJSON_GetObjectItemCaseSensitive(sprojects(), key);
            if (!cJSON_IsObject(o2)) { cJSON_DeleteItemFromObjectCaseSensitive(sprojects(), key); o2 = cJSON_AddObjectToObject(sprojects(), key); }
            for (int k = 0; k_f[k]; k++) {
                const cJSON *v = cJSON_GetObjectItemCaseSensitive(in, k_f[k]);
                if (!cJSON_IsString(v)) continue;
                cJSON_DeleteItemFromObjectCaseSensitive(o2, k_f[k]);
                if (*v->valuestring && strlen(v->valuestring) < 8000) cJSON_AddStringToObject(o2, k_f[k], v->valuestring);
            }
            const cJSON *wh = cJSON_GetObjectItemCaseSensitive(in, "webhook"), *bu = cJSON_GetObjectItemCaseSensitive(in, "budget");   /* (roadmap 136) */
            if (cJSON_IsString(wh)) {
                const char *u = wh->valuestring;
                while (*u == ' ') u++;
                cJSON_DeleteItemFromObjectCaseSensitive(o2, "webhook");
                if (*u && strlen(u) < 1000 && (!strncmp(u, "http://", 7) || !strncmp(u, "https://", 8)) && !strpbrk(u, " '\"\\")) cJSON_AddStringToObject(o2, "webhook", u);

            }
            if (cJSON_IsString(bu) || cJSON_IsNumber(bu)) {
                double v = cJSON_IsNumber(bu) ? bu->valuedouble : atof(bu->valuestring);
                cJSON_DeleteItemFromObjectCaseSensitive(o2, "budget");
                if (v > 0 && v <= 1e6) { char bs[40]; snprintf(bs, sizeof bs, "%.2f", v); cJSON_AddStringToObject(o2, "budget", bs); }
            }
            const cJSON *qv = cJSON_GetObjectItemCaseSensitive(in, "quiet");
            if (cJSON_IsBool(qv)) { cJSON_DeleteItemFromObjectCaseSensitive(o2, "quiet"); if (cJSON_IsTrue(qv)) cJSON_AddStringToObject(o2, "quiet", "1"); }
            char p[1100], *js = cJSON_Print(sprojects());
            snprintf(p, sizeof p, "%s/projects.json", g_data);
            if (js) pl_write_file(p, js, strlen(js));
            free(js);
            add_entry(t, "info", "Saved the project's settings.", 1);
            t->ev_known = 0;
        }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "project", key);
        static const char *const k_f2[] = { "setup", "copy", "after_turn", "before_commit", NULL };
        for (int k = 0; k_f2[k]; k++) { const char *v = sproj_get(key, k_f2[k]); cJSON_AddStringToObject(o, k_f2[k], v ? v : ""); }
        cJSON_AddBoolToObject(o, "quiet", sproj_get(key, "quiet") != NULL);
        const char *wv = sproj_get(key, "webhook"), *bv = sproj_get(key, "budget");
        cJSON_AddStringToObject(o, "webhook", wv ? wv : "");
        cJSON_AddStringToObject(o, "budget", bv ? bv : "");
        cJSON_AddNumberToObject(o, "spent_today", sday_spent(key));
        j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/project_context")) {   /* the project's AGENTS.md (roadmap 132): read; saved (CLAUDE.md importing it), CLAUDE.md's moved in, or drafted by an agent */
        char top[1024], ap[1100], cp[1100];
        const char *base = t->wt_main[0] ? t->wt_main : t->folder;
        if (!git_toplevel(base, top, sizeof top)) snprintf(top, sizeof top, "%s", base);
        snprintf(ap, sizeof ap, "%s/AGENTS.md", top);
        snprintf(cp, sizeof cp, "%s/CLAUDE.md", top);
        const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "text"));
        if (!strcmp(r->method, "POST") && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "draft"))) {   /* a thread of its own, with this thread's agent */
            HThread *n = thread_new(top, NULL, t->agent);
            if (!n) j->resp = err_reply(500, "couldn't open a thread", &j->resp_len);
            else {
                int sent = thread_send(n, notes_draft_prompt());
                snprintf(n->title, sizeof n->title, "Draft AGENTS.md");
                save_index();
                cJSON *o = cJSON_CreateObject();
                cJSON_AddNumberToObject(o, "thread", n->id);
                j->resp = sent ? reply(200, o, &j->resp_len) : (cJSON_Delete(o), err_reply(500, "couldn't reach the agent", &j->resp_len));
            }
            goto ctx_done;
        }
        if (!strcmp(r->method, "POST") && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "move"))) {   /* CLAUDE.md held the content: into AGENTS.md (after what's there), CLAUDE.md importing it */
            char *cl = pl_read_file(cp, NULL), *ag = pl_read_file(ap, NULL);
            if (!cl || !*cl || strstr(cl, "@AGENTS.md")) j->resp = err_reply(409, "CLAUDE.md has nothing of its own to move (it isn't there, or imports AGENTS.md already).", &j->resp_len);
            else {
                size_t cap = strlen(cl) + (ag ? strlen(ag) : 0) + 8;
                char *both = malloc(cap);
                if (both) snprintf(both, cap, "%s%s%s", ag && *ag ? ag : "", ag && *ag ? (ag[strlen(ag) - 1] == '\n' ? "\n" : "\n\n") : "", cl);
                if (both && pl_write_file(ap, both, strlen(both)) && pl_write_file(cp, "@AGENTS.md\n", 11)) {
                    add_entry(t, "info", "Moved CLAUDE.md's content into AGENTS.md; CLAUDE.md now imports it, so every agent reads the same instructions.", 1);
                    t->ev_known = 0;
                    j->resp = ok_reply(&j->resp_len);
                } else j->resp = err_reply(500, "couldn't write AGENTS.md or CLAUDE.md", &j->resp_len);
                free(both);
            }
            free(cl); free(ag);
            goto ctx_done;
        }
        if (!strcmp(r->method, "POST")) {
            if (!text || strlen(text) > 200000) { j->resp = err_reply(400, "{\"text\": the file, 200 kB at most}", &j->resp_len); goto ctx_done; }
            int imp = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "import"));
            if (!pl_write_file(ap, text, strlen(text))) { j->resp = err_reply(500, "couldn't write AGENTS.md", &j->resp_len); goto ctx_done; }
            if (imp) { char *cl = pl_read_file(cp, NULL), *o = notes_claude_import(cl); if (o) pl_write_file(cp, o, strlen(o)); free(o); free(cl); }
            add_entry(t, "info", imp ? "Saved the project's AGENTS.md (CLAUDE.md imports it, so every agent reads the same instructions)." : "Saved the project's AGENTS.md.", 1);
            t->ev_known = 0;
        }
        {   /* what it is now */
            char *ag = pl_read_file(ap, NULL), *cl = pl_read_file(cp, NULL), w[300];
            int n = notes_lines(ag ? ag : "");
            notes_length_words(n, w, sizeof w);
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "path", ap);
            cJSON_AddBoolToObject(o, "exists", ag != NULL);
            cJSON_AddStringToObject(o, "text", ag ? ag : "");
            cJSON_AddNumberToObject(o, "lines", n);
            cJSON_AddStringToObject(o, "length", w);
            cJSON_AddStringToObject(o, "claude", !cl ? "none" : strstr(cl, "@AGENTS.md") ? "imports" : *cl ? "own" : "none");
            free(ag); free(cl);
            j->resp = reply(200, o, &j->resp_len);
        }
        ctx_done:;
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/crossreview")) {   /* another agent reviews this thread's last turn (roadmap 131): a read-only thread beside it */
        const char *ag = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "agent"));
        static const char *const k_ag[] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot", NULL };
        int known = 0;
        for (int k = 0; ag && k_ag[k]; k++) if (!strcmp(ag, k_ag[k])) known = 1;
        int ck = -1;
        for (int k = t->ne - 1; k >= 0; k--) if (!strcmp(t->e[k].role, "checkpoint")) { ck = k; break; }
        if (!known) j->resp = err_reply(400, "Which agent reviews it: {\"agent\": \"claude\", \"codex\"...}.", &j->resp_len);
        else if (t->tn.busy) j->resp = err_reply(409, "It's working: ask for a review when the turn is over.", &j->resp_len);
        else if (!t->turn_ckpt[0] || ck < 0) j->resp = err_reply(409, "There's no turn of its to review yet (or its folder isn't a git repository).", &j->resp_len);
        else {
            char now[48] = "", *diff = NULL;
            int code = 1;
            if (git_checkpoint(t->folder, now)) diff = git_run(t->folder, NULL, &code, "diff --no-color %s %s", t->turn_ckpt, now);   /* before the turn against now, new files included */
            if (!diff || code != 0 || !*diff) { free(diff); j->resp = err_reply(409, "Nothing to review: the files are as they were before that turn.", &j->resp_len); }
            else {
                const char *task = NULL;
                for (int k = ck; k >= 0; k--) if (!strcmp(t->e[k].role, "user")) { task = t->e[k].text; break; }
                char *prompt = xr_request(agent_name(t), task, diff);
                free(diff);
                if (prompt) { char *both = rf_prompt_also(prompt, 0); free(prompt); prompt = both; }   /* (and as findings) */
                HThread *n = prompt ? thread_new(t->folder, !strcmp(ag, "claude") ? "plan" : !strcmp(ag, "codex") ? "read-only" : NULL, ag) : NULL;
                if (!n) { free(prompt); j->resp = err_reply(500, "couldn't open the review thread", &j->resp_len); }
                else {
                    snprintf(n->review_of, sizeof n->review_of, "%s", t->uid);
                    sroute_apply(n, 1, "the review");   /* (model routing, roadmap 134) */
                    int sent = thread_send(n, prompt);
                    free(prompt);
                    snprintf(n->title, sizeof n->title, "Review: %.180s", t->title);   /* (after the first message names it, as the desktop) */
                    char m[300];
                    snprintf(m, sizeof m, "%s reviews this turn's changes, read-only: \"%.180s\".", agent_name(n), n->title);
                    add_entry(t, "info", m, 1);
                    t->ev_known = 0;
                    save_index();
                    cJSON *o = cJSON_CreateObject();
                    cJSON_AddNumberToObject(o, "thread", n->id);
                    j->resp = sent ? reply(200, o, &j->resp_len) : (cJSON_Delete(o), err_reply(500, "couldn't reach the reviewing agent", &j->resp_len));
                }
            }
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/crossreview/back")) {   /* the review's feedback to the thread it reviewed (roadmap 131) */
        HThread *orig = NULL;
        for (int k = 0; t->review_of[0] && k < g_nt; k++) if (!strcmp(g_t[k]->uid, t->review_of)) orig = g_t[k];
        int lu = -1;
        for (int k = t->ne - 1; k >= 0; k--) if (!strcmp(t->e[k].role, "user")) { lu = k; break; }
        size_t fl = 0;
        for (int k = lu + 1; k < t->ne; k++) if (!strcmp(t->e[k].role, "assistant")) fl += strlen(t->e[k].text) + 2;
        char bwhy[300];
        if (!orig) j->resp = err_reply(409, t->review_of[0] ? "The thread it reviewed is gone." : "This thread isn't a review.", &j->resp_len);
        else if (t->tn.busy) j->resp = err_reply(409, "The review is still going: send it back when it's done.", &j->resp_len);
        else if (!fl) j->resp = err_reply(409, "The review hasn't said anything yet.", &j->resp_len);
        else if (orig->tn.busy) j->resp = err_reply(409, "That thread is working: send the feedback when it's done.", &j->resp_len);
        else if (tb_refuses(&orig->budget, orig->cost, bwhy, sizeof bwhy)) j->resp = err_reply(409, bwhy, &j->resp_len);
        else {
            char *fb = malloc(fl + 1);
            size_t o2 = 0;
            for (int k = lu + 1; fb && k < t->ne; k++) if (!strcmp(t->e[k].role, "assistant")) { size_t n2 = strlen(t->e[k].text); if (o2) { memcpy(fb + o2, "\n\n", 2); o2 += 2; } memcpy(fb + o2, t->e[k].text, n2); o2 += n2; }
            if (fb) fb[o2] = 0;
            int found = 0, none = 0;   /* findings go as a list; prose goes as it was said */
            if (fb) {
                RfReview rv;
                rf_parse(fb, &rv);
                found = rv.n;
                none = !rv.n && !rv.text;
                if (rv.n) { free(fb); fb = rf_markdown(&rv); }
                rf_free(&rv);
            }
            if (none) { free(fb); j->resp = err_reply(409, "The review found nothing to send.", &j->resp_len); }
            else {
                char *msg = fb ? xr_feedback(agent_name(t), fb) : NULL;
                free(fb);
                orig->done_rounds = 0; orig->task_failed = 0;
                int sent = msg && thread_send(orig, msg);
                free(msg);
                if (sent && found) { rf_json_sent(orig->findings); save_index(); }
                cJSON *o = cJSON_CreateObject();
                cJSON_AddNumberToObject(o, "thread", orig->id);
                j->resp = sent ? reply(200, o, &j->resp_len) : (cJSON_Delete(o), err_reply(500, "couldn't reach the agent", &j->resp_len));
            }
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/resend")) {   /* your last message again, with another model for that turn only (roadmap 128) */
        const char *mo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "model"));
        int last = -1;
        for (int k = t->ne - 1; k >= 0; k--) if (!strcmp(t->e[k].role, "user")) { last = k; break; }
        char bwhy[300];
        if (!mo || !*mo || strlen(mo) >= sizeof t->model) j->resp = err_reply(400, "Which model: {\"model\": ...} (one of the thread's).", &j->resp_len);
        else if (t->tn.busy) j->resp = err_reply(409, "It's working: resend when the turn is over.", &j->resp_len);
        else if (last < 0) j->resp = err_reply(409, "There's no message of yours to send again yet.", &j->resp_len);
        else if (t->local_ep[0]) j->resp = err_reply(409, "This thread runs on a local model: pick its model instead.", &j->resp_len);
        else if (tb_refuses(&t->budget, t->cost, bwhy, sizeof bwhy)) j->resp = err_reply(409, bwhy, &j->resp_len);
        else {
            char *text = strdup(t->e[last].text), m[300];
            if (!t->model_back_set) { snprintf(t->model_back, sizeof t->model_back, "%s", t->model); t->model_back_set = 1; }   /* (the thread's own: kept once) */
            sset_model(t, mo);
            snprintf(m, sizeof m, "Your last message again, with %.120s for this turn only.", mo);
            add_entry(t, "info", m, 1);
            save_index();
            t->done_rounds = 0; t->task_failed = 0;
            j->resp = thread_send(t, text) ? ok_reply(&j->resp_len) : err_reply(500, "couldn't reach the agent", &j->resp_len);
            free(text);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/after")) {   /* a message that waits for another thread's turn (roadmap 127): {id, after, text}, or {id, cancel} */
        const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "text"));
        HThread *a = by_id((int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "after")));
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "cancel"))) {
            if (!t->after_msg) j->resp = err_reply(409, "Nothing is waiting here.", &j->resp_len);
            else {
                cJSON *o = cJSON_CreateObject();
                cJSON_AddStringToObject(o, "text", t->after_msg);   /* (back to you) */
                free(t->after_msg); t->after_msg = NULL; t->after_uid[0] = 0; t->after_go = 0;
                add_entry(t, "info", "The queued message was cancelled.", 1);
                t->ev_known = 0;
                save_index();
                j->resp = reply(200, o, &j->resp_len);
            }
        }
        else if (!text || !*text) j->resp = err_reply(400, "Nothing to send: {\"text\": ...}.", &j->resp_len);
        else if (!a || a == t || a->judge_of || a->tighten_of || a->team_planner || a->team_judge || !share_visible(a->share, is_owner(a), g_admin)) j->resp = err_reply(400, "Which thread to wait for: another one of yours ({\"after\": its id}).", &j->resp_len);
        else if (t->after_msg) j->resp = err_reply(409, "A message is waiting here already: cancel it first.", &j->resp_len);
        else {
            char m[400];
            snprintf(t->after_uid, sizeof t->after_uid, "%s", a->uid);
            t->after_msg = strdup(text);
            t->after_go = 0;
            snprintf(m, sizeof m, "Queued: it goes when \"%.120s\" finishes its turn.", a->title);
            add_entry(t, "info", m, 1);
            t->ev_known = 0;
            save_index();
            j->resp = ok_reply(&j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/send")) {
        char bwhy[300];
        const char *text = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "text")) : NULL;
        if (!text || !*text) j->resp = err_reply(400, "no text", &j->resp_len);
        else if (!strncasecmp(text, "/btw", 4) && (!text[4] || text[4] == ' ' || text[4] == '\n' || text[4] == '\t')) {   /* a question on the side (roadmap 87b): never a message */
            char swhy[200];
            int sr = side_ask(t, text + 4, swhy, sizeof swhy);
            if (!sr) j->resp = err_reply(400, swhy, &j->resp_len);
            else { cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", 1); cJSON_AddBoolToObject(o, "side", 1); if (sr == 2) cJSON_AddBoolToObject(o, "waits", 1); j->resp = reply(200, o, &j->resp_len); }
        }
        else if (!strcmp(t->agent, "claude") && cd_is(text)) {   /* Claude Code moved to another folder (roadmap 97b): never a message */
            char cwhy[300];
            if (!cd_ask(t, text + 3, 0, cwhy, sizeof cwhy)) j->resp = err_reply(400, cwhy, &j->resp_len);
            else { cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", 1); cJSON_AddBoolToObject(o, "cd", 1); j->resp = reply(200, o, &j->resp_len); }
        }
        else if (!strcmp(t->agent, "claude") && status_is(text)) {   /* Claude Code's status (roadmap 96b): never a message */
            char swhy[200];
            if (!status_ask(t, swhy, sizeof swhy)) j->resp = err_reply(400, swhy, &j->resp_len);
            else { cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", 1); cJSON_AddBoolToObject(o, "status", 1); j->resp = reply(200, o, &j->resp_len); }
        }
        else if (t->tn.busy && t->proc && turn_steer(&t->tn, text)) {   /* a message while it works (roadmap 61b): into the running turn */
            add_entry(t, "user", text, 1);
            add_entry(t, "info", "Sent while it works: it takes it at its next step.", 1);
            cJSON *o = cJSON_CreateObject();
            cJSON_AddBoolToObject(o, "ok", 1);
            cJSON_AddBoolToObject(o, "while_working", 1);
            j->resp = reply(200, o, &j->resp_len);
        }
        else if (t->tn.busy) j->resp = err_reply(409, "the agent is still working: wait, or stop it", &j->resp_len);
        else if (tb_refuses(&t->budget, t->cost, bwhy, sizeof bwhy)) j->resp = err_reply(409, bwhy, &j->resp_len);   /* its spending limit reached (roadmap 108) */
        else { t->done_rounds = 0; t->task_failed = 0; j->resp = thread_send(t, text) ? ok_reply(&j->resp_len) : err_reply(500, "couldn't reach the agent", &j->resp_len); }   /* you wrote: the fix rounds start again */
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/stop")) { thread_stop(t); j->resp = ok_reply(&j->resp_len); }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/mcp_fix")) {   /* an MCP server fixed from here (roadmap 54b): what is signin, restart, off or callback (with url) */
        const char *sv = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "server")), *wh = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "what")),
                   *url = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "url"));
        int w = wh && !strcmp(wh, "signin") ? MCPF_SIGNIN : wh && !strcmp(wh, "restart") ? MCPF_RESTART : wh && !strcmp(wh, "off") ? MCPF_OFF : wh && !strcmp(wh, "callback") ? 9 : 0;
        if (!sv || !w) j->resp = err_reply(400, "Which server, and what: signin, restart, off or callback (with url).", &j->resp_len);
        else if (!t->proc) j->resp = err_reply(409, "Its session isn't running: send a message first.", &j->resp_len);
        else if (w == 9 ? !turn_mcp_callback(&t->tn, sv, url) : !turn_mcp_fix(&t->tn, sv, w)) j->resp = err_reply(400, w == 9 ? "Only Claude Code takes the address back, with a url." : "This agent can't do that from here.", &j->resp_len);
        else { t->ev_known = 0; j->resp = ok_reply(&j->resp_len); }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/cwd")) {   /* Claude Code moved to another folder (roadmap 97b): path, or trust (the folder it asked about); the thread says the answer */
        char cwhy[300];
        const char *pa = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "path"));
        int tr = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "trust"));
        if (!cd_ask(t, pa, tr, cwhy, sizeof cwhy)) j->resp = err_reply(strcmp(t->agent, "claude") || (!tr && !(pa && *pa)) ? 400 : 409, cwhy, &j->resp_len);
        else j->resp = ok_reply(&j->resp_len);
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/status")) {   /* Claude Code's status (roadmap 96b): the thread says it when it answers */
        char swhy[200];
        if (!status_ask(t, swhy, sizeof swhy)) j->resp = err_reply(strcmp(t->agent, "claude") ? 400 : 409, swhy, &j->resp_len);
        else j->resp = ok_reply(&j->resp_len);
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/background")) {   /* sent to the background (roadmap 95): what runs in the foreground (task: that one); the thread says the answer */
        const char *task = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "task"));
        if (!t->proc || !turn_background(&t->tn, task)) j->resp = err_reply(409, "Nothing is running in the foreground to send to the background.", &j->resp_len);
        else { t->ev_known = 0; j->resp = ok_reply(&j->resp_len); }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/stop_task")) {   /* one background task (roadmap 56b): its end says it stopped */
        const char *task = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "task"));
        if (!task || !turn_stop_task(&t->tn, task)) j->resp = err_reply(400, "That background task isn't running.", &j->resp_len);
        else { t->ev_known = 0; j->resp = ok_reply(&j->resp_len); }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/task_output")) {   /* a background task's output (roadmap 60b): asked; the thread's "task_output" has the answer */
        const char *task = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "task"));
        if (!task || !*task) j->resp = err_reply(400, "Which task: its id, as the thread's tasks say.", &j->resp_len);
        else if (!t->proc) j->resp = err_reply(409, "Its session isn't running.", &j->resp_len);
        else if (!turn_task_output(&t->tn, task)) j->resp = err_reply(400, "Only Claude Code shows a background task's output.", &j->resp_len);
        else j->resp = ok_reply(&j->resp_len);
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/thread/mode")) {   /* the mode (roadmap 57b): in place in a running session, else from its next start */
        const char *mo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "mode"));
        int k = -1;
        const char *const *ms = server_modes(t);
        for (int i = 0; ms && mo && ms[i]; i++) if (!strcmp(ms[i], mo)) k = i;
        if (!ms) j->resp = err_reply(400, "This agent has modes of its own: c3code doesn't switch them here.", &j->resp_len);
        else if (k < 0) j->resp = err_reply(400, is_codex(t) ? "Which mode: untrusted, on-request, never, read-only or plan." : "Which mode: default, acceptEdits, plan, bypassPermissions or auto.", &j->resp_len);
        else if (!strcmp(t->mode, mo)) j->resp = ok_reply(&j->resp_len);
        else {
            if (is_codex(t) && !strcmp(mo, "plan")) snprintf(t->mode_before_plan, sizeof t->mode_before_plan, "%s", t->mode);   /* what Implement goes back to (roadmap 80b) */
            else t->mode_before_plan[0] = 0;
            snprintf(t->mode, sizeof t->mode, "%s", mo);
            int never = !strcmp(mo, "never"), ro = !strcmp(mo, "read-only") || !strcmp(mo, "plan");
            const char *lb = is_codex(t) ? mo : !strcmp(mo, "acceptEdits") ? "accept edits" : !strcmp(mo, "bypassPermissions") ? "bypass permissions" : mo;
            if (t->proc && turn_set_mode(&t->tn, mo, never ? "never" : !strcmp(mo, "untrusted") ? "untrusted" : "on-request", never ? "danger-full-access" : ro ? "read-only" : "workspace-write", lb)) {
                if (t->tn.busy && !is_codex(t)) add_entry(t, "info", "Switching the mode when this turn ends, in place: no restart.", 1);
            } else {
                char m[200];
                snprintf(m, sizeof m, "This thread works in %s mode from its next message.", lb);
                add_entry(t, "info", m, 1);
            }
            t->ev_known = 0;
            save_index();
            j->resp = ok_reply(&j->resp_len);
        }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/thread/unsteer")) {   /* a message sent while Claude Code works, taken back while it waits (roadmap 88b); what happens comes in the thread */
        if (strcmp(t->agent, "claude")) j->resp = err_reply(400, "Only Claude Code's messages sent while it works can be taken back: Codex takes them in at once.", &j->resp_len);
        else if (!t->proc || !turn_unsteer(&t->tn)) j->resp = err_reply(409, "Nothing to take back: Claude Code has taken in every message sent while it works, or one is being taken back.", &j->resp_len);
        else { t->ev_known = 0; j->resp = ok_reply(&j->resp_len); }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/thread/side")) {   /* a question on the side, to Claude Code (roadmap 87b): {question}; its answer comes in the thread */
        const char *sq = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "question"));
        char swhy[200];
        int r2 = side_ask(t, sq ? sq : "", swhy, sizeof swhy);
        if (!r2) j->resp = err_reply(400, swhy, &j->resp_len);
        else { cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", 1); if (r2 == 2) cJSON_AddBoolToObject(o, "waits", 1); j->resp = reply(200, o, &j->resp_len); }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/thread/fast")) {   /* Fast, chosen (roadmap 89b): Codex's next turn asks for its tier; Claude Code's session resumes with it */
        const cJSON *fv = cJSON_GetObjectItemCaseSensitive(in, "fast");
        int sel = cJSON_IsBool(fv) ? (cJSON_IsTrue(fv) ? FAST_ON : FAST_OFF) : cJSON_IsNumber(fv) ? fv->valueint : -1;
        int claude = !strcmp(t->agent, "claude"), codex = is_codex(t);
        if (!claude && !codex) j->resp = err_reply(400, "Fast is Claude Code's and Codex's.", &j->resp_len);
        else if (!fast_choice_valid(sel)) j->resp = err_reply(400, "fast: true or false (or 0: left to the agent, 1: Fast, 2: off).", &j->resp_len);
        else if (sel == t->fast) j->resp = ok_reply(&j->resp_len);
        else if (claude && t->proc && t->tn.busy) j->resp = err_reply(409, "It's working: turn Fast on or off when the turn is over.", &j->resp_len);
        else {
            char m[400];
            int run = t->proc != NULL;
            t->fast = sel;
            fast_choice_words(codex, sel, run, 0, NULL, m, sizeof m);
            if (run) turn_set_fast(&t->tn, sel);   /* (Codex: its next turn asks for the tier; either: what it says is said again) */
            if (claude && run) { pl_proc_kill(t->proc); pl_proc_finish(t->proc, 2000); t->proc = NULL; turn_closed(&t->tn); t->fast_on = 0; }   /* given only as a session starts, so it resumes with it */
            add_entry(t, "info", m, 1);
            t->ev_known = 0;
            save_index();
            j->resp = ok_reply(&j->resp_len);
        }
    }
    else if (!strcmp(r->path, "/api/prs") && strcmp(r->method, "POST")) {   /* the thread's repository's open pull requests (roadmap 107): asked of gh, again after a minute */
        char rq[8];
        int again = http_query_get(r->query, "refresh", rq, sizeof rq) && rq[0] == '1';
        if (!t->prs_asking && (!t->prs_out || again || (long long)time(NULL) - t->prs_at > 60)) { t->prs_asking = 1; spr_start(t, SPR_LIST, 0, NULL); }
        cJSON *o = cJSON_CreateObject();
        if (t->prs_asking && !t->prs_out) cJSON_AddBoolToObject(o, "asking", 1);
        else {
            PrRow rows[50];
            int n = pr_parse_list(t->prs_out, rows, 50);
            if (n < 0) { char w[300]; snprintf(w, sizeof w, "Couldn't list pull requests: %.240s", t->prs_out && *t->prs_out ? t->prs_out : "is the GitHub CLI (gh) installed and signed in?"); for (char *x = w; *x; x++) if (*x == '\n' || *x == '\r') *x = ' '; cJSON_AddStringToObject(o, "error", w); }
            cJSON *a = cJSON_AddArrayToObject(o, "prs");
            for (int k = 0; k < n; k++) {
                cJSON *x = cJSON_CreateObject();
                cJSON_AddNumberToObject(x, "number", rows[k].number);
                cJSON_AddStringToObject(x, "title", rows[k].title);
                cJSON_AddStringToObject(x, "author", rows[k].author);
                cJSON_AddStringToObject(x, "branch", rows[k].branch);
                cJSON_AddStringToObject(x, "review", pr_decision_words(rows[k].decision));
                if (rows[k].draft) cJSON_AddBoolToObject(x, "draft", 1);
                cJSON_AddItemToArray(a, x);
            }
            if (t->prs_asking) cJSON_AddBoolToObject(o, "asking", 1);   /* (asked again: this is the last answer) */
        }
        j->resp = reply(200, o, &j->resp_len);
    }
    else if (!strcmp(r->path, "/api/prs/view")) {   /* one pull request: its description and review comments (roadmap 107) */
        char nq[16];
        int num = http_query_get(r->query, "number", nq, sizeof nq) ? atoi(nq) : 0;
        if (num <= 0) j->resp = err_reply(400, "Which pull request? Its number, please.", &j->resp_len);
        else {
            if (!t->prv_asking && t->prv_number != num) { t->prv_asking = 1; t->prv_number = 0; spr_start(t, SPR_VIEW, num, NULL); }
            cJSON *o = cJSON_CreateObject();
            if (t->prv_asking || t->prv_number != num) cJSON_AddBoolToObject(o, "asking", 1);
            else {
                cJSON *v = t->prv_view ? cJSON_Parse(t->prv_view) : NULL;
                cJSON_AddNumberToObject(o, "number", num);
                if (!v) { char w[300]; snprintf(w, sizeof w, "Couldn't read pull request #%d: %.200s", num, t->prv_view && *t->prv_view ? t->prv_view : "is the GitHub CLI (gh) installed and signed in?"); cJSON_AddStringToObject(o, "error", w); }
                else {
                    const char *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(v, "title")), *bo = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(v, "body"));
                    cJSON_AddStringToObject(o, "title", ti ? ti : "");
                    cJSON_AddStringToObject(o, "body", bo ? bo : "");
                    int nt = 0;
                    char *tasks = pr_tasks(t->prv_view, t->prv_lines, &nt);
                    cJSON_AddStringToObject(o, "comments", tasks ? tasks : "");
                    cJSON_AddNumberToObject(o, "ncomments", nt);
                    free(tasks);
                }
                cJSON_Delete(v);
            }
            j->resp = reply(200, o, &j->resp_len);
        }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/prs/thread")) {   /* a thread on its branch, in a worktree of its own: check it out, review it, or address its review comments (roadmap 107) */
        int num = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "number"));
        const char *kind = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "kind"));
        int k = !kind ? -1 : !strcmp(kind, "checkout") ? 0 : !strcmp(kind, "review") ? 1 : !strcmp(kind, "address") ? 2 : -1;
        PrRow rows[50];
        int n = t->prs_out ? pr_parse_list(t->prs_out, rows, 50) : -1, at = -1;
        for (int pq = 0; pq < n; pq++) if (rows[pq].number == num) at = pq;
        char *tasks = k == 2 && t->prv_number == num ? pr_tasks(t->prv_view, t->prv_lines, NULL) : NULL;
        char werr[320] = "", name[40];
        if (k < 0) j->resp = err_reply(400, "Which: {\"number\": N, \"kind\": \"checkout\", \"review\" or \"address\"}.", &j->resp_len);
        else if (at < 0) j->resp = err_reply(400, "That pull request isn't in the list: list them first.", &j->resp_len);
        else if (k == 2 && !tasks) j->resp = err_reply(409, "It has no review comments to address (or they haven't been read yet).", &j->resp_len);
        else {
            snprintf(name, sizeof name, "pr %d%s", num, k == 1 ? " review" : k == 2 ? " fixes" : "");
            const char *ro = !strcmp(t->agent, "claude") ? "plan" : is_codex(t) ? "read-only" : NULL;   /* a review reads; it doesn't change files */
            HThread *w = worktree_thread_new(t->wt_main[0] ? t->wt_main : t->folder, name, t->agent, k == 1 ? ro : NULL, werr, sizeof werr);
            if (!w) j->resp = err_reply(400, werr[0] ? werr : "It couldn't be started.", &j->resp_len);
            else {
                snprintf(w->title, sizeof w->title, "PR #%d%s: %.150s", num, k == 1 ? " review" : k == 2 ? " fixes" : "", rows[at].title);
                char *msg = k == 1 ? pr_review_request(num, rows[at].title, rows[at].author) : k == 2 ? pr_address_request(num, rows[at].title, tasks) : NULL;
                spr_start(w, SPR_CHECKOUT, num, msg);
                free(msg);
                save_index();
                cJSON *o = cJSON_CreateObject();
                cJSON_AddNumberToObject(o, "id", w->id);
                j->resp = reply(200, o, &j->resp_len);
            }
        }
        free(tasks);
    }
    else if (!strcmp(r->path, "/api/insights")) {   /* cost and cache for this thread (roadmap 110): every turn's tokens, from its record, in the desktop's words */
        char p[1300];
        snprintf(p, sizeof p, "%s/%s.turns.jsonl", g_data, t->uid);
        char *all = pl_read_file(p, NULL);
        int cap = 16, n = 0;
        TurnUsage *tu = calloc((size_t)cap, sizeof *tu);
        char **whens = calloc((size_t)cap, sizeof *whens), **models = calloc((size_t)cap, sizeof *models);
        for (char *ln = all; ln && *ln; ) {
            char *nl = strchr(ln, '\n');
            if (nl) *nl = 0;
            cJSON *x = cJSON_Parse(ln);
            if (x && cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "c3"))) {
                if (n == cap) { cap *= 2; tu = realloc(tu, (size_t)cap * sizeof *tu); whens = realloc(whens, (size_t)cap * sizeof *whens); models = realloc(models, (size_t)cap * sizeof *models); }
                const cJSON *a = cJSON_GetObjectItemCaseSensitive(x, "in"), *b = cJSON_GetObjectItemCaseSensitive(x, "cached"), *c = cJSON_GetObjectItemCaseSensitive(x, "cache_write"),
                            *d = cJSON_GetObjectItemCaseSensitive(x, "out"), *co = cJSON_GetObjectItemCaseSensitive(x, "cost"), *tk = cJSON_GetObjectItemCaseSensitive(x, "tokens"), *ts = cJSON_GetObjectItemCaseSensitive(x, "c3ts");
                tu[n].in = cJSON_IsNumber(a) ? a->valuedouble : cJSON_IsNumber(tk) ? tk->valuedouble : 0;
                tu[n].cached = cJSON_IsNumber(b) ? b->valuedouble : -1;   /* (-1: not recorded) */
                tu[n].cache_write = cJSON_IsNumber(c) ? c->valuedouble : 0;
                tu[n].out = cJSON_IsNumber(d) ? d->valuedouble : 0;
                tu[n].cost = cJSON_IsNumber(co) ? co->valuedouble : 0;
                char w[40] = "";
                if (cJSON_IsNumber(ts)) { time_t tt = (time_t)ts->valuedouble; struct tm tmv; localtime_r(&tt, &tmv); strftime(w, sizeof w, "%Y-%m-%d %H:%M", &tmv); }
                whens[n] = strdup(w);
                const char *mv = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "model"));
                models[n] = strdup(mv ? mv : "");
                n++;
            }
            cJSON_Delete(x);
            if (!nl) break;
            ln = nl + 1;
        }
        free(all);
        double share = t->ctx_window > 0 ? t->ctx_used / t->ctx_window : 0;
        char *md = usage_report(t->title[0] ? t->title : "New thread", tu, (const char *const *)whens, (const char *const *)models, n, share);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "markdown", md ? md : "");
        j->resp = reply(200, o, &j->resp_len);
        free(md);
        for (int k = 0; k < n; k++) { free(whens[k]); free(models[k]); }
        free(whens); free(models); free(tu);
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/next")) {   /* what to do next (roadmap 111): {id, kind} does one of them */
        int kind = ns_kind(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "kind"))), have = 0;
        for (int k = 0; k < t->nnext; k++) if (t->next[k].kind == kind) have = 1;
        char m[1400];
        m[0] = 0;
        if (kind < 0) j->resp = err_reply(400, "Which one: ci, tests, risk, commit or spec?", &j->resp_len);
        else if (!have) j->resp = err_reply(409, "That isn't due now.", &j->resp_len);
        else if (t->proc && t->tn.busy) j->resp = err_reply(409, "It's working: do this when the turn is over.", &j->resp_len);
        else if (kind == NS_RISK) j->resp = err_reply(409, "Review the changes: that's yours to do.", &j->resp_len);
        else {
            char *owned = NULL;
            if (kind == NS_CI) { if (t->ci_fix) { owned = t->ci_fix; t->ci_fix = NULL; } else snprintf(m, sizeof m, "Check this branch's CI and fix the failing checks."); }
            else if (kind == NS_TESTS) { const char *tc = stests_get(t); ns_test_message(tc ? tc : stests_guess(t), m, sizeof m); }   /* (its own test command, roadmap 113, or the guess) */
            else if (kind == NS_COMMIT) snprintf(m, sizeof m, "Commit these changes with a clear message, push the branch and open a pull request.");
            else if (kind == NS_SPEC) { SpecInfo si; if (sspec_read(t, &si, NULL, 0) && si.next_line) spec_next_prompt(&si, m, sizeof m); }
            if (!owned && !m[0]) j->resp = err_reply(409, "That isn't due now.", &j->resp_len);
            else {
                int ok = thread_send(t, owned ? owned : m);
                if (owned && !ok) t->ci_fix = owned; else free(owned);
                j->resp = ok ? ok_reply(&j->resp_len) : err_reply(500, "It couldn't be sent to the agent.", &j->resp_len);
            }
        }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/fix")) {   /* "Ask the agent to fix this" (roadmap 109): the last failed step, quoted, as the next message */
        if (t->fix_entry <= 0 || t->fix_entry > t->ne) j->resp = err_reply(409, "Nothing failed since your last message.", &j->resp_len);
        else if (t->proc && t->tn.busy) j->resp = err_reply(409, "It's working: ask it to fix this when the turn is over.", &j->resp_len);
        else {
            char *m = as_fix_request(t->e[t->fix_entry - 1].text);
            int ok = m && thread_send(t, m);
            free(m);
            j->resp = ok ? ok_reply(&j->resp_len) : err_reply(500, "It couldn't be sent to the agent.", &j->resp_len);
        }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/ci")) {   /* its branch's pull request's CI checks (roadmap 105): asked, said in the thread when gh answers */
        if (t->ci_asking) j->resp = err_reply(409, "CI is being checked already: the thread says when it's done.", &j->resp_len);
        else {
            SCi *c = calloc(1, sizeof *c);
            c->tid = t->id;
            snprintf(c->folder, sizeof c->folder, "%s", t->folder);
            if (!pl_find_program("gh", c->gh, sizeof c->gh)) c->gh[0] = 0;   /* (none: said as gh's absence) */
            t->ci_asking = 1;
            add_entry(t, "info", "Checking CI for this branch\xE2\x80\xA6", 1);
            t->ev_known = 0;
            pl_thread_start(sci_worker, c);
            j->resp = ok_reply(&j->resp_len);
        }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/ci/fix")) {   /* the failing checks, with their logs, to the agent (roadmap 105) */
        if (!t->ci_fix) j->resp = err_reply(409, "Nothing failing to hand over: check CI first.", &j->resp_len);
        else if (t->proc && t->tn.busy) j->resp = err_reply(409, "It's working: ask it to fix the failing checks when this turn is over.", &j->resp_len);
        else {
            char *m = t->ci_fix;
            t->ci_fix = NULL;
            int ok = thread_send(t, m);
            if (!ok) t->ci_fix = m; else free(m);
            j->resp = ok ? ok_reply(&j->resp_len) : err_reply(500, "It couldn't be sent to the agent.", &j->resp_len);
        }
    }
    else if (!strcmp(r->path, "/api/tests")) {   /* its project's test command (roadmap 113): GET it (or the guess); POST {id, command} sets it, "" none */
        const cJSON *cv = cJSON_GetObjectItemCaseSensitive(in, "command");
        if (!strcmp(r->method, "POST") && !cJSON_IsString(cv)) j->resp = err_reply(400, "The command: {\"command\": \"npm test\"}, or \"\" for none.", &j->resp_len);
        else if (!strcmp(r->method, "POST") && (strlen(cv->valuestring) > 500 || strpbrk(cv->valuestring, "\r\n"))) j->resp = err_reply(400, "One line, at most 500 characters.", &j->resp_len);
        else {
            if (!strcmp(r->method, "POST")) {
                char c[512];
                size_t a = 0, b = strlen(cv->valuestring);
                while (cv->valuestring[a] == ' ' || cv->valuestring[a] == '\t') a++;
                while (b > a && (cv->valuestring[b - 1] == ' ' || cv->valuestring[b - 1] == '\t')) b--;
                snprintf(c, sizeof c, "%.*s", (int)(b - a), cv->valuestring + a);
                stests_set(t, c);
                char m[1000];
                if (c[0]) snprintf(m, sizeof m, "The test command for %.300s is now %s: it runs after a turn that changes files.", t->tests_top, c);
                else snprintf(m, sizeof m, "%.300s has no test command now.", t->tests_top);
                add_entry(t, "info", m, 1);
                t->ev_known = 0;
            }
            const char *tc = stests_get(t);
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "command", tc ? tc : "");
            cJSON_AddStringToObject(o, "guess", stests_guess(t));
            cJSON_AddStringToObject(o, "folder", t->tests_top);
            if (done_load(t->tests_top, &(DoneDef){ 0 }) == 1) cJSON_AddBoolToObject(o, "done_json", 1);   /* (the definition of done goes first) */
            j->resp = reply(200, o, &j->resp_len);
        }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/thread/budget")) {   /* its spending limit (roadmap 108): {id, budget} in dollars, 0 none; whoever may manage it */
        const cJSON *bv = cJSON_GetObjectItemCaseSensitive(in, "budget");
        if (!cJSON_IsNumber(bv) || bv->valuedouble < 0) j->resp = err_reply(400, "The limit, in dollars: {\"budget\": 10}, or 0 for none.", &j->resp_len);
        else {
            char m[200];
            tb_set(&t->budget, bv->valuedouble, t->cost, m, sizeof m);
            add_entry(t, "info", m, 1);
            t->ev_known = 0;
            save_index();
            j->resp = ok_reply(&j->resp_len);
        }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/thread/repos")) {   /* its other repositories (roadmap 101): {id, add} or {id, remove}; they widen what its agent can write, so whoever may manage it */
        const char *add = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "add")), *rm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "remove"));
        char rwhy[300] = "", m[1400];
        struct stat st;
        if (!add == !rm) j->resp = err_reply(400, "Which: {\"add\": a folder} or {\"remove\": one of its other repositories}.", &j->resp_len);
        else if (add && (stat(add, &st) || !S_ISDIR(st.st_mode))) { snprintf(rwhy, sizeof rwhy, "%.200s doesn't exist on this computer, so it wasn't added.", add); j->resp = err_reply(400, rwhy, &j->resp_len); }
        else if (add && !repos_add(t->repos, sizeof t->repos, t->folder, add, rwhy, sizeof rwhy)) j->resp = err_reply(400, rwhy, &j->resp_len);
        else if (rm && !repos_remove(t->repos, sizeof t->repos, rm)) { snprintf(rwhy, sizeof rwhy, "This thread doesn't work in %.200s.", rm); j->resp = err_reply(400, rwhy, &j->resp_len); }
        else {
            int run = t->proc != NULL;
            repos_said(add != NULL, add ? add : rm, t->agent, run, m, sizeof m);
            if (run && repos_need_restart(t->agent)) {   /* --add-dir, Codex's thread config: given as its session starts, so it resumes with them */
                if (!t->tn.busy) { pl_proc_kill(t->proc); pl_proc_finish(t->proc, 2000); t->proc = NULL; turn_closed(&t->tn); }
                else t->repos_restart = 1;   /* (when this turn is over) */
            }
            t->repos_told = 0;   /* (another agent: told again) */
            add_entry(t, "info", m, 1);
            t->ev_known = 0;
            save_index();
            j->resp = ok_reply(&j->resp_len);
        }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/thread/compact")) {   /* where Claude Code compacts (roadmap 86b): off and on in the running session; a window as it resumes */
        const char *cv = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "compact"));
        int on, how = cv ? compact_choice_change(t->compact, cv, &on) : 0;
        if (strcmp(t->agent, "claude")) j->resp = err_reply(400, "Only Claude Code's threads choose where it compacts.", &j->resp_len);
        else if (!cv || !compact_choice_valid(cv)) j->resp = err_reply(400, "Which: \"\" (Claude Code's own setting), a window in tokens (at least 100000), \"auto\" or \"off\".", &j->resp_len);
        else if (!strcmp(t->compact, cv)) j->resp = ok_reply(&j->resp_len);
        else if (how == 2 && t->proc && t->tn.busy) j->resp = err_reply(409, "It's working: choose its window when the turn is over.", &j->resp_len);
        else {
            char now[60], m[400];
            compact_choice_words(cv, now, sizeof now);
            snprintf(t->compact, sizeof t->compact, "%s", cv);
            if (how == 1 && t->proc && turn_set_autocompact(&t->tn, on))   /* at once */
                snprintf(m, sizeof m, on ? "Auto-compact is on again for this thread: Claude Code compacts by itself when it's nearly full."
                                         : "Auto-compact is off for this thread now: Claude Code won't compact by itself (Compact still does).");
            else if (how == 2 && t->proc) {   /* a window: given only as a session starts, so it resumes with it */
                pl_proc_kill(t->proc); pl_proc_finish(t->proc, 2000); t->proc = NULL; turn_closed(&t->tn);
                snprintf(m, sizeof m, "Where Claude Code compacts: %s. Its session resumes with it on your next message.", now);
            } else snprintf(m, sizeof m, "Where Claude Code compacts: %s, from your next message.", now);
            add_entry(t, "info", m, 1);
            t->ev_known = 0;
            save_index();
            j->resp = ok_reply(&j->resp_len);
        }
    }
    else if (!strcmp(r->path, "/api/actions")) { cJSON *o = cJSON_CreateObject(); cJSON_AddArrayToObject(o, "actions"); j->resp = reply(200, o, &j->resp_len); }   /* none here yet */
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/ask/answer")) {   /* a question, an MCP server's or Claude's: {action: accept|decline|cancel, content: {name: value; several: [values]}} (roadmap 38b, 39b) */
        const char *action = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "action"));
        const cJSON *content = cJSON_GetObjectItemCaseSensitive(in, "content");
        if (!t->tn.ask.id) j->resp = err_reply(409, "Nothing asks here.", &j->resp_len);
        else if (!action || (strcmp(action, "accept") && strcmp(action, "decline") && strcmp(action, "cancel"))) j->resp = err_reply(400, "action: accept, decline or cancel", &j->resp_len);
        else {
            char mwhy[300] = "", *norm = NULL;
            if (!strcmp(action, "accept") && !t->tn.ask.url_mode) {   /* checked here too, and its values as their types */
                MaForm mf;
                mcp_ask_parse(t->tn.ask.schema, t->tn.ask.order, &mf);
                char vb[MA_MAX_FIELDS][1024];
                const char *vals[MA_MAX_FIELDS];
                for (int i = 0; i < mf.n; i++) {
                    const cJSON *v = cJSON_GetObjectItemCaseSensitive(content, mf.f[i].name), *e;
                    if (cJSON_IsArray(v)) {   /* several (roadmap 39b): one per line, as work/mcp_ask reads them */
                        size_t k = 0;
                        vb[i][0] = 0;
                        cJSON_ArrayForEach(e, v) if (cJSON_IsString(e) && k + strlen(e->valuestring) + 2 < sizeof vb[i]) k += (size_t)snprintf(vb[i] + k, sizeof vb[i] - k, "%s%s", k ? "\n" : "", e->valuestring);
                    } else if (cJSON_IsString(v)) snprintf(vb[i], sizeof vb[i], "%s", v->valuestring);
                    else if (cJSON_IsBool(v)) snprintf(vb[i], sizeof vb[i], "%s", cJSON_IsTrue(v) ? "true" : "false");
                    else if (cJSON_IsNumber(v)) snprintf(vb[i], sizeof vb[i], "%.17g", v->valuedouble);
                    else vb[i][0] = 0;
                    vals[i] = vb[i];
                }
                if (!mf.can_accept) snprintf(mwhy, sizeof mwhy, "It asks for something c3code can't show: decline or cancel.");
                else if (mcp_ask_check(&mf, vals, mwhy, sizeof mwhy) < 0) { mwhy[0] = 0; norm = mcp_ask_content(&mf, vals); }
            }
            if (mwhy[0]) j->resp = err_reply(400, mwhy, &j->resp_len);
            else {
                int cl = t->tn.ask.claude, cx = t->tn.ask.codex_own;
                turn_ask_answer(&t->tn, action, norm);
                if (cx) add_entry(t, "info", !strcmp(action, "accept") ? "Sent your answers to Codex." : !strcmp(action, "decline") ? "Declined Codex's questions." : "Dismissed Codex's questions.", 1);   /* (roadmap 80b) */
                else if (cl) add_entry(t, "info", !strcmp(action, "accept") ? "Sent your answers to Claude." : !strcmp(action, "decline") ? "Declined Claude's questions." : "Dismissed Claude's questions.", 1);
                else add_entry(t, "info", !strcmp(action, "accept") ? "Sent the answer to the MCP server." : !strcmp(action, "decline") ? "Declined the MCP server's question." : "Dismissed the MCP server's question.", 1);
                j->resp = ok_reply(&j->resp_len);
            }
            free(norm);
        }
    }
    else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/approve")) {
        int choice = in ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "choice")) : -1;
        if (!t->tn.appr.id || choice < 0 || choice > 2) j->resp = err_reply(400, "nothing to approve", &j->resp_len);
        else if (t->tn.appr.codex_plan) {   /* Codex's plan (roadmap 80b): Implement, back to the mode before Plan, and "Implement the plan."; or keep planning, your words sent */
            const char *msg = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "message")) : NULL;
            turn_answer_why(&t->tn, choice, NULL);   /* (it only clears: nothing to tell Codex) */
            if (choice == 2) {
                if (msg && *msg) { add_entry(t, "info", "Kept planning: your words go to Codex.", 1); thread_send(t, msg); }
                else add_entry(t, "info", "Kept planning: Codex stays in Plan mode. Write what you'd change, and it plans again.", 1);
            } else {
                char b[24], m[120];
                snprintf(b, sizeof b, "%s", t->mode_before_plan[0] && strcmp(t->mode_before_plan, "plan") ? t->mode_before_plan : "on-request");
                snprintf(t->mode, sizeof t->mode, "%s", b);
                t->mode_before_plan[0] = 0;
                int never = !strcmp(b, "never"), ro = !strcmp(b, "read-only");
                turn_set_mode(&t->tn, b, never ? "never" : !strcmp(b, "untrusted") ? "untrusted" : "on-request", never ? "danger-full-access" : ro ? "read-only" : "workspace-write", b);
                snprintf(m, sizeof m, "Implementing the plan: back to %s mode.", b);
                add_entry(t, "info", m, 1);
                t->done_rounds = 0; t->task_failed = 0;
                thread_send(t, "Implement the plan.");
            }
            t->ev_known = 0;
            save_index();
            j->resp = ok_reply(&j->resp_len);
        }
        else {
            int claude = t->tn.kind == TK_CLAUDE, mcp = t->tn.appr.mcp, plain_allow = (claude || mcp) && choice == 1 && t->tn.appr.no_always, plan = claude && t->tn.appr.plan;
            const char *msg = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "message")) : NULL;   /* a deny's why, in your words (roadmap 40b) */
            char said[800], pm[24];
            snprintf(pm, sizeof pm, "%s", t->tn.appr.plan_mode);
            if (plan && choice == 2 && !(msg && *msg)) msg = "The user wants to keep planning before you start. Ask what they'd change.";
            turn_answer_why(&t->tn, choice, msg);   /* the agent's own answer for the choice (engine/turn) */
            if (plan) {
                if (choice == 2) snprintf(said, sizeof said, "Sent the plan back to keep planning: %.600s", msg);
                else if (choice == 1 && pm[0]) snprintf(said, sizeof said, "Plan approved; Claude Code will work in %s mode from here.", pm);
                else snprintf(said, sizeof said, "Plan approved.");
                add_entry(t, "info", said, 1);
            } else add_entry(t, "info", choice == 2 ? "Declined" : choice == 1 && !plain_allow ? (claude ? "Approved, and Claude Code's own rule for it added" : mcp ? "Approved: Codex won't ask again for this tool in this thread" : "Approved for the rest of this session") : "Approved", 1);
            j->resp = ok_reply(&j->resp_len);
        }
    }
    else if (!strcmp(r->path, "/api/changes")) {   /* review (git/review_core): what changed in the thread's folder */
        RvChange *c = NULL;
        int n = review_changes(t->folder, &c);
        cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "files");
        cJSON_AddBoolToObject(o, "repo", n >= 0);
        for (int i = 0; i < n; i++) {
            cJSON *f = cJSON_CreateObject();
            char stc[3] = { c[i].x, c[i].y, 0 };
            cJSON_AddStringToObject(f, "path", c[i].path);
            cJSON_AddStringToObject(f, "status", stc);
            cJSON_AddNumberToObject(f, "add", c[i].add);
            cJSON_AddNumberToObject(f, "del", c[i].del);
            cJSON_AddBoolToObject(f, "untracked", c[i].untracked);
            cJSON_AddBoolToObject(f, "binary", c[i].binary);
            cJSON_AddItemToArray(a, f);
        }
        free(c);
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->method, "POST") && (!strcmp(r->path, "/api/undo") || !strcmp(r->path, "/api/redo"))) {   /* the last turn's files, or the undo undone */
        int redo = !strcmp(r->path, "/api/redo");
        const char *to = redo ? t->redo : t->turn_ckpt;
        char nredo[48] = "", err[200] = "", m[300];
        int removed = 0;
        if (t->tn.busy) j->resp = err_reply(409, "the agent is working: wait, or stop it", &j->resp_len);
        else if (!to[0]) j->resp = err_reply(400, redo ? "nothing to redo" : "nothing to undo: no turn started from a checkpoint", &j->resp_len);
        else if (!git_restore(t->folder, to, nredo, &removed, err, sizeof err)) {
            snprintf(m, sizeof m, "Couldn't %s: %s", redo ? "redo" : "undo", err);
            add_entry(t, "error", m, 1);
            j->resp = err_reply(500, m, &j->resp_len);
        } else {
            if (removed) snprintf(m, sizeof m, "%s: files are back to how they were%s (%d new file%s removed).", redo ? "Redone" : "Undone",
                                  redo ? " before the undo" : " before that turn", removed, removed == 1 ? "" : "s");
            else snprintf(m, sizeof m, "%s: files are back to how they were%s.", redo ? "Redone" : "Undone", redo ? " before the undo" : " before that turn");
            add_entry(t, "info", m, 1);   /* (the desktop's words) */
            if (redo) t->redo[0] = 0; else snprintf(t->redo, sizeof t->redo, "%s", nredo);
            j->resp = ok_reply(&j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/rewind")) {   /* back to before a request (work/rewind) */
        int at = in ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "entry")) : -1;
        int u = -1;
        for (int i = at < t->ne ? at : t->ne - 1; i >= 0; i--) if (!strcmp(t->e[i].role, "user")) { u = i; break; }
        if (t->tn.busy) j->resp = err_reply(409, "the agent is working: wait, or stop it", &j->resp_len);
        else if (u < 0) j->resp = err_reply(400, "no request there to rewind to", &j->resp_len);
        else {
            const char *commit = NULL;
            for (int i = u + 1; i < t->ne && strcmp(t->e[i].role, "user"); i++) if (!strcmp(t->e[i].role, "checkpoint")) { commit = t->e[i].text; break; }
            char err[200] = "", redo[48] = "";
            int removed = 0, restored = commit && git_restore(t->folder, commit, redo, &removed, err, sizeof err);
            HThread *n = thread_new(t->folder, t->mode, t->agent);
            if (!n) j->resp = err_reply(500, "couldn't make the thread", &j->resp_len);
            else {
                snprintf(n->title, sizeof n->title, "Rewound: %.180s", t->title);
                char **lines = calloc((size_t)(u + 1), sizeof *lines);   /* the conversation before it, as log lines for rewind_context */
                int nl = 0;
                for (int i = 0; i < u; i++) {
                    if (strcmp(t->e[i].role, "checkpoint")) add_entry(n, t->e[i].role, t->e[i].text, 1);
                    if (!strcmp(t->e[i].role, "user") || !strcmp(t->e[i].role, "assistant")) {
                        cJSON *o = cJSON_CreateObject();
                        cJSON_AddStringToObject(o, "c3", !strcmp(t->e[i].role, "user") ? "user" : "text");
                        cJSON_AddStringToObject(o, "text", t->e[i].text);
                        lines[nl++] = cJSON_PrintUnformatted(o);
                        cJSON_Delete(o);
                    }
                }
                char *ctx = rewind_context(lines, nl, 24000), *carry = NULL;
                for (int i = 0; i < nl; i++) free(lines[i]);
                free(lines);
                if (ctx) {
                    size_t L = strlen(ctx) + 100;
                    carry = malloc(L);
                    snprintf(carry, L, "Earlier in this conversation (for context; the files are as they were then):\n\n%s", ctx);
                    free(ctx);
                }
                RewindPoint rp;   /* the agent's own ids for that turn (roadmap 67b) */
                int got = srw_point(t, u, &rp);
                int own = got && rp.session[0] && ((is_codex(t) && rp.turn[0]) || (!strcmp(t->agent, "claude") && rp.before[0]));
                int files_back = !commit && got && rp.prompt[0] && in && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "files")) && t->proc && t->tn.kind == TK_CLAUDE
                                 && turn_rewind_files(&t->tn, rp.prompt, 0);   /* Claude Code's own checkpoints (roadmap 71b): its answer, in the new thread */
                if (files_back) t->rwf_new = n->id;
                if (own) {   /* the agent goes on from its own session, up to there; the conversation so far only if it can't */
                    snprintf(n->fork_from, sizeof n->fork_from, "%s", rp.session);
                    snprintf(n->fork_at, sizeof n->fork_at, "%s", is_codex(t) ? "" : rp.before);
                    snprintf(n->fork_drops, sizeof n->fork_drops, "%s", is_codex(t) ? "" : rp.prompt);
                    snprintf(n->fork_revert, sizeof n->fork_revert, "%s", is_codex(t) ? rp.turn : "");
                    n->rw_carry = carry;
                } else n->carry = carry;
                rewind_free(&rp);
                char rm[600];
                snprintf(rm, sizeof rm, "%s %s", restored ? "Rewound to before your request: the files are back as they were then." : commit ? "Rewound the conversation; the files couldn't be put back." : files_back ? "Rewound to before your request: Claude Code is putting back the files it changed." : "Rewound the conversation (no checkpoint: the files weren't changed).",
                         own ? (is_codex(t) ? "Codex goes on from its own thread, up to there. Change the request, or send it as it is." : "Claude Code goes on from its own session, up to there. Change the request, or send it as it is.")
                             : "The agent starts afresh, with the conversation so far. Change the request, or send it as it is.");
                add_entry(n, "info", rm, 1);
                save_index();
                cJSON *o = cJSON_CreateObject();
                cJSON_AddNumberToObject(o, "id", n->id);
                cJSON_AddStringToObject(o, "request", t->e[u].text);
                cJSON_AddBoolToObject(o, "restored", restored);
                if (!restored && err[0]) cJSON_AddStringToObject(o, "error", err);
                if (files_back) cJSON_AddBoolToObject(o, "files_back", 1);
                j->resp = reply(200, o, &j->resp_len);
            }
        }
    } else if (!strcmp(r->path, "/api/outline")) {   /* the outline (work/outline), from the entries as log lines */
        char **lines = calloc((size_t)(t->ne + 1), sizeof *lines);
        int nl = 0;
        for (int i = 0; i < t->ne; i++) {
            const char *role = t->e[i].role, *c3 = !strcmp(role, "user") ? "user" : !strcmp(role, "assistant") ? "text" : !strcmp(role, "error") ? "error" : !strcmp(role, "info") ? "info" : !strcmp(role, "plan_review") ? "plan_review" : !strcmp(role, "cmd_output") ? "command_output" : NULL;
            if (!c3 || !t->e[i].text) continue;
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "c3", c3);
            cJSON_AddStringToObject(o, "text", t->e[i].text);
            lines[nl++] = cJSON_PrintUnformatted(o);
            cJSON_Delete(o);
        }
        static OutlineTurn ot[400];
        int n = outline_build(lines, nl, ot, 400);
        for (int i = 0; i < nl; i++) free(lines[i]);
        free(lines);
        char *md = n ? outline_markdown(ot, n) : strdup("*Nothing to outline yet: no requests in this thread.*");
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "markdown", md);
        free(md);
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/codex_goal")) {   /* Codex's own goal (roadmap 77b): {"id", "objective", "budget"} gives it one; {"id", "action": "pause"|"resume"|"clear"} */
        const char *ob = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "objective")), *ac = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "action"));
        long long bud = (long long)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "budget"));
        int ok = 0;
        if (!is_codex(t)) j->resp = err_reply(400, "only a Codex thread has Codex's own goal", &j->resp_len);
        else if (!t->proc) j->resp = err_reply(409, "Codex's session isn't running: send a message first", &j->resp_len);
        else {
            if (ob && *ob) ok = turn_goal_set(&t->tn, ob, bud > 0 ? bud : 0);
            else if (ac && !strcmp(ac, "pause")) ok = turn_goal_status(&t->tn, "paused");
            else if (ac && !strcmp(ac, "resume")) ok = turn_goal_status(&t->tn, "active");
            else if (ac && !strcmp(ac, "clear")) ok = turn_goal_clear(&t->tn);
            if (!ok) j->resp = err_reply(409, ob ? "Codex is still answering about its goal" : "no goal to do that to, or Codex is still answering about it", &j->resp_len);
            else {
                if (ob) { char m[900]; snprintf(m, sizeof m, "Gave Codex a goal: %.800s", ob); add_entry(t, "info", m, 1); t->ev_known = 0; }
                j->resp = ok_reply(&j->resp_len);
            }
        }
    } else if (!strcmp(r->path, "/api/review")) {   /* Codex reviews the changes (roadmap 75b): GET its choices; POST {"id", "choice"} starts it, as the thread's turn */
        char top[1024], base[200] = "main", sha[64] = "", subj[200] = "";
        int code = 1, repo = is_codex(t) && git_toplevel(t->folder, top, sizeof top);
        if (repo) {
            char *o = git_run(t->folder, NULL, &code, "rev-parse --abbrev-ref origin/HEAD");   /* the default branch: origin's */
            if (o && code == 0) { size_t L = strlen(o); while (L && (o[L - 1] == '\n' || o[L - 1] == '\r')) o[--L] = 0; const char *sl = strchr(o, '/'); if (sl && sl[1]) snprintf(base, sizeof base, "%.190s", sl + 1); }
            free(o);
            o = git_run(t->folder, NULL, &code, "log -1 --format=%%H%%x09%%s");   /* the last commit, and its subject */
            if (o && code == 0) { size_t L = strlen(o); while (L && (o[L - 1] == '\n' || o[L - 1] == '\r')) o[--L] = 0; char *tb = strchr(o, '\t'); if (tb && tb - o == 40) { *tb = 0; snprintf(sha, sizeof sha, "%s", o); snprintf(subj, sizeof subj, "%.190s", tb + 1); } }
            free(o);
        }
        if (!is_codex(t)) j->resp = err_reply(400, "only a Codex thread has Codex's own review", &j->resp_len);
        else if (!strcmp(r->method, "GET")) {   /* (in a folder that isn't a repository too: Codex says why it can't, as on the desktop) */
            cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "choices"), *x;
            char lb[300];
            x = cJSON_CreateObject(); cJSON_AddStringToObject(x, "label", "What's not committed"); cJSON_AddItemToArray(a, x);
            snprintf(lb, sizeof lb, "This branch against %s", base);
            x = cJSON_CreateObject(); cJSON_AddStringToObject(x, "label", lb); cJSON_AddItemToArray(a, x);
            if (sha[0]) { snprintf(lb, sizeof lb, "The last commit: %.200s", subj); x = cJSON_CreateObject(); cJSON_AddStringToObject(x, "label", lb); cJSON_AddItemToArray(a, x); }
            j->resp = reply(200, o, &j->resp_len);
        } else {
            int ch = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "choice"));
            char what[300];
            if (ch == 0) snprintf(what, sizeof what, "what's not committed");
            else if (ch == 1) snprintf(what, sizeof what, "this branch against %s", base);
            else snprintf(what, sizeof what, "the last commit (%.7s: %.200s)", sha, subj);
            if (ch < 0 || ch > 2 || (ch == 2 && !sha[0])) j->resp = err_reply(400, "no such choice (GET /api/review)", &j->resp_len);
            else if (!t->proc || !turn_review(&t->tn, ch == 0 ? "uncommittedChanges" : ch == 1 ? "baseBranch" : "commit", ch == 1 ? base : ch == 2 ? sha : NULL, ch == 2 ? subj : NULL, what))
                j->resp = err_reply(409, "Codex's session isn't running, or it's working: send a message first, or wait", &j->resp_len);
            else {
                char m[400];
                snprintf(m, sizeof m, "Asked Codex to review %s.", what);
                add_entry(t, "info", m, 1);
                t->ev_known = 0;
                j->resp = ok_reply(&j->resp_len);
            }
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/permissions/forget")) {   /* a rule Claude Code keeps, forgotten (roadmap 83b): {"id", "behavior", "source", "rule"} as GET /api/permissions lists it; taken out of its file, and the thread says when it's gone */
        const char *be = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "behavior")), *so = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "source")),
                   *ru = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "rule"));
        int listed = 0;
        char *kj = t->perms_json ? se_kept_rules(t->perms_json, NULL, NULL) : NULL;
        cJSON *kept = kj ? cJSON_Parse(kj) : NULL, *x;
        free(kj);
        cJSON_ArrayForEach(x, kept) {
            const char *b = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "behavior")), *sc = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "source")), *rl = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "rule"));
            if (be && so && ru && b && sc && rl && !strcmp(b, be) && !strcmp(sc, so) && !strcmp(rl, ru)) listed = 1;
        }
        cJSON_Delete(kept);
        char cwd[1100], user[1100], file[1400], fwhy[400];
        const char *cd = getenv("CLAUDE_CONFIG_DIR"), *home = getenv("HOME");
        if (cd && *cd) snprintf(user, sizeof user, "%s", cd);
        else snprintf(user, sizeof user, "%s/.claude", home ? home : "");
        if (!se_original_cwd(t->perms_json, cwd, sizeof cwd)) snprintf(cwd, sizeof cwd, "%s", t->folder);
        if (t->tn.kind != TK_CLAUDE && strcmp(t->agent, "claude")) j->resp = err_reply(400, "only Claude Code keeps rules in its settings files", &j->resp_len);
        else if (!t->proc) j->resp = err_reply(409, "Claude Code's session isn't running: send a message first, then forget a rule", &j->resp_len);
        else if (!listed) j->resp = err_reply(404, "no such rule kept in a settings file (GET /api/permissions)", &j->resp_len);
        else if (t->rf_file[0]) j->resp = err_reply(409, "a rule is being forgotten: wait a moment", &j->resp_len);
        else if (!se_settings_file(so, cwd, user, file, sizeof file)) j->resp = err_reply(400, "that rule isn't kept in a file c3code changes", &j->resp_len);
        else if (se_forget_rule(file, be, ru, fwhy, sizeof fwhy) != 1) {
            char m[2400];
            se_couldnt_words(m, sizeof m, ru, fwhy, file);
            add_entry(t, "error", m, 1);
            t->ev_known = 0;
            j->resp = err_reply(409, m, &j->resp_len);
        } else {
            snprintf(t->rf_beh, sizeof t->rf_beh, "%s", be);
            snprintf(t->rf_src, sizeof t->rf_src, "%s", so);
            snprintf(t->rf_rule, sizeof t->rf_rule, "%s", ru);
            snprintf(t->rf_file, sizeof t->rf_file, "%s", file);
            t->rf_tries = 0;
            t->rf_next = time(NULL) + 2;   /* (Claude Code reads the file again within a second or two) */
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "file", file);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/skill")) {   /* a Codex skill turned off or on (roadmap 70b): {"id", "name", "enabled"}; what took effect is said in the thread */
        const char *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "name"));
        int k = nm ? ac_find(&t->tn.cmds, nm) : -1;
        if (!is_codex(t) || !t->tn.cmds.skills) j->resp = err_reply(400, "only a Codex thread's skills turn off or on", &j->resp_len);
        else if (k < 0) j->resp = err_reply(404, "no such skill (GET /api/commands?all=1)", &j->resp_len);
        else if (!turn_skill_set(&t->tn, t->tn.cmds.c[k].name, t->tn.cmds.c[k].path, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "enabled")))) j->resp = err_reply(409, "Codex's session isn't running, or it's still answering the last one", &j->resp_len);
        else j->resp = ok_reply(&j->resp_len);
    } else if (!strcmp(r->method, "GET") && !strcmp(r->path, "/api/setup_from_claude")) {   /* what Codex finds of Claude Code's setup (roadmap 69b): asked; asked again shortly, its items */
        cJSON *o = cJSON_CreateObject();
        if (!is_codex(t)) cJSON_AddStringToObject(o, "error", "Only a Codex thread takes on Claude Code's setup.");
        else if (!t->proc) cJSON_AddStringToObject(o, "error", "Codex's session isn't running: send a message first, then set it up.");
        else if (t->ei_at >= t->ei_asked && t->ei_at && time(NULL) - t->ei_at <= 60 && (t->ei_found || t->ei_why)) {
            if (t->ei_why) { char m[600]; snprintf(m, sizeof m, "Codex couldn't say what it finds of Claude Code's setup (%.400s).", t->ei_why); cJSON_AddStringToObject(o, "error", m); }
            else {
                EiItem it[EI_MAX];
                int n = ei_parse(t->ei_found, it, EI_MAX);
                cJSON *a = cJSON_AddArrayToObject(o, "items");
                for (int i = 0; i < n; i++) { cJSON *x = cJSON_CreateObject(); cJSON_AddStringToObject(x, "kind", it[i].kind); cJSON_AddStringToObject(x, "label", it[i].label); cJSON_AddBoolToObject(x, "chosen", it[i].chosen); cJSON_AddItemToArray(a, x); }
            }
        } else {
            if (time(NULL) - t->ei_asked > 3 && turn_ext_detect(&t->tn)) t->ei_asked = time(NULL);
            cJSON_AddBoolToObject(o, "asking", 1);
        }
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/setup_from_claude")) {   /* the chosen ones, brought over (roadmap 69b): {"id", "chosen": [the items' places]} */
        const cJSON *ch = cJSON_GetObjectItemCaseSensitive(in, "chosen"), *x;
        EiItem it[EI_MAX];
        int n = t->ei_found ? ei_parse(t->ei_found, it, EI_MAX) : 0;
        for (int i = 0; i < n; i++) it[i].chosen = 0;
        cJSON_ArrayForEach(x, ch) if (cJSON_IsNumber(x) && x->valueint >= 0 && x->valueint < n) it[x->valueint].chosen = 1;
        char *p = n ? ei_import_params(t->ei_found, it, n) : NULL;
        if (!is_codex(t) || !n) j->resp = err_reply(400, "ask what Codex finds first (GET /api/setup_from_claude)", &j->resp_len);
        else if (!p) j->resp = err_reply(400, "nothing was chosen", &j->resp_len);
        else if (!turn_ext_import(&t->tn, p)) j->resp = err_reply(409, "Codex's session isn't running: send a message first, then set it up", &j->resp_len);
        else { add_entry(t, "info", "Codex is bringing Claude Code's setup over\xE2\x80\xA6", 1); t->ev_known = 0; j->resp = ok_reply(&j->resp_len); }
        free(p);
    } else if (!strcmp(r->path, "/api/rewind_files")) {   /* a rewind's files (roadmap 71b): which would go back, as the question says it; Claude Code is asked (a dry run), and asked again shortly, its answer */
        char es[24] = "";
        int at = http_query_get(r->query, "entry", es, sizeof es) ? atoi(es) : -1, u = -1;
        for (int i = at < t->ne ? at : t->ne - 1; i >= 0; i--) if (!strcmp(t->e[i].role, "user")) { u = i; break; }
        const char *commit = NULL;
        for (int i = u + 1; u >= 0 && i < t->ne && strcmp(t->e[i].role, "user"); i++) if (!strcmp(t->e[i].role, "checkpoint")) { commit = t->e[i].text; break; }
        RewindPoint rp;
        int got = u >= 0 && srw_point(t, u, &rp);
        cJSON *o = cJSON_CreateObject();
        if (u < 0) cJSON_AddStringToObject(o, "words", "No request there to rewind to.");
        else if (commit) { cJSON_AddStringToObject(o, "words", "The folder's files go back to how they were then."); cJSON_AddBoolToObject(o, "checkpoint", 1); }
        else if (!got || !rp.prompt[0] || strcmp(t->agent, "claude") || (!t->proc && !agent_start(t)))
            cJSON_AddStringToObject(o, "words", "No checkpoint was taken at that turn, so only the conversation is rewound: the files stay as they are.");
        else if (t->rwf_words && t->rwf_entry == u && t->rwf_at >= t->rwf_asked && time(NULL) - t->rwf_at <= 30) {
            char w[1600];
            snprintf(w, sizeof w, t->rwf_can ? "%s Only the files Claude Code changed itself go back: what you or other programs changed doesn't." : "%s Only the conversation is rewound.", t->rwf_words);
            cJSON_AddStringToObject(o, "words", w);
            cJSON_AddBoolToObject(o, "can", t->rwf_can && strncmp(t->rwf_words, "Claude Code changed no files", 28));
        } else {
            if ((t->rwf_entry != u || time(NULL) - t->rwf_asked > 3) && turn_rewind_files(&t->tn, rp.prompt, 1)) { t->rwf_asked = time(NULL); t->rwf_entry = u; }
            cJSON_AddBoolToObject(o, "asking", 1);
        }
        if (got) rewind_free(&rp);
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/permissions")) {   /* what the agent may do here (roadmap 65b): the agent is asked; asked again shortly, its answer */
        cJSON *o = cJSON_CreateObject();
        if (!t->proc || (t->tn.kind != TK_CLAUDE && t->tn.kind != TK_CODEX)) cJSON_AddStringToObject(o, "markdown", t->proc ? "This agent doesn't say what it may do." : "Its session isn't running: send a message first, then ask what it may do.");
        else if (t->perms_md && time(NULL) - t->perms_at <= 10 && t->perms_at >= t->perms_asked) {
            cJSON_AddStringToObject(o, "markdown", t->perms_md);
            int ses = 0, fix = 0;
            char *kj = t->tn.kind == TK_CLAUDE && t->perms_json ? se_kept_rules(t->perms_json, &ses, &fix) : NULL;   /* the rules it keeps in a file, to forget (roadmap 83b) */
            if (kj) {
                cJSON_AddItemToObject(o, "rules", cJSON_Parse(kj));
                cJSON_AddNumberToObject(o, "session_only", ses);
                cJSON_AddNumberToObject(o, "fixed", fix);
                free(kj);
            }
        }
        else {
            if (time(NULL) - t->perms_asked > 3 && turn_permissions(&t->tn)) t->perms_asked = time(NULL);
            cJSON_AddBoolToObject(o, "asking", 1);
        }
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/hooks")) {   /* which hooks run (roadmap 62b): the agent is asked; asked again shortly, its list */
        cJSON *o = cJSON_CreateObject();
        if (!t->proc || (t->tn.kind != TK_CLAUDE && t->tn.kind != TK_CODEX)) cJSON_AddStringToObject(o, "markdown", t->proc ? "This agent doesn't list its hooks." : "Its session isn't running: send a message first, then ask which hooks run.");
        else if (t->hooks_md && time(NULL) - t->hooks_at <= 10 && t->hooks_at >= t->hooks_asked) cJSON_AddStringToObject(o, "markdown", t->hooks_md);
        else {
            if (time(NULL) - t->hooks_asked > 3 && turn_hooks(&t->tn)) t->hooks_asked = time(NULL);
            cJSON_AddBoolToObject(o, "asking", 1);
        }
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/context") && t->proc && t->tn.kind == TK_CLAUDE && t->ctx_md && time(NULL) - t->ctx_at <= 10) {   /* Claude Code's own count, just asked (roadmap 59b) */
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "markdown", t->ctx_md);
        cJSON_AddBoolToObject(o, "own", 1);
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/context")) {   /* what's in the agent's context, as far as c3code knows (work/context_report); with Claude Code's session running, it's asked: "asking", and again shortly gives its own */
        int asking = 0, cant = t->proc && t->tn.kind == TK_CLAUDE && t->ctx_why && time(NULL) - t->ctx_at <= 10;
        if (t->proc && t->tn.kind == TK_CLAUDE && !cant) {
            if (time(NULL) - t->ctx_asked > 3) { turn_context(&t->tn); t->ctx_asked = time(NULL); }
            asking = 1;
        }
        CtxReport cr;
        memset(&cr, 0, sizeof cr);
        const char *a = t->agent;
        int ak = !a[0] || !strcmp(a, "claude") ? CA_CLAUDE : !strcmp(a, "codex") ? CA_CODEX : !strcmp(a, "gemini") ? CA_GEMINI : !strcmp(a, "copilot") ? CA_COPILOT : !strcmp(a, "cursor") ? CA_CURSOR : CA_OTHER;
        const char *pf[8], *uf[4];
        int nu, np = context_instruction_files(ak, pf, 8, uf, 4, &nu);
        char top[1024], p[1700];
        if (!git_toplevel(t->folder, top, sizeof top)) snprintf(top, sizeof top, "%s", t->folder);
        for (int i = 0; i < np; i++) { snprintf(p, sizeof p, "%s/%s", top, pf[i]); size_t n = 0; char *b = pl_read_file(p, &n); if (b) context_add(&cr, CK_INSTRUCTIONS, pf[i], p, n, 0); free(b); }
        const char *home = getenv("HOME");
        for (int i = 0; i < nu && home; i++) {
            char name[96];
            snprintf(p, sizeof p, "%s/%s", home, uf[i]);
            snprintf(name, sizeof name, "~/%s (yours, every project)", uf[i]);
            size_t n = 0; char *b = pl_read_file(p, &n);
            if (b) context_add(&cr, CK_INSTRUCTIONS, name, p, n, 0);
            free(b);
        }
        size_t said = 0;
        for (int i = 0; i < t->ne; i++) if (t->e[i].text && (!strcmp(t->e[i].role, "user") || !strcmp(t->e[i].role, "assistant"))) said += strlen(t->e[i].text);
        if (said) context_add(&cr, CK_CONVERSATION, "Your messages and its replies", NULL, said, 0);
        if (t->carry) context_add(&cr, CK_ADDED, "Context carried from a rewind (goes with your next message)", NULL, strlen(t->carry), 0);
        char *md = context_markdown(&cr);
        if (cant) {
            size_t L = strlen(md) + strlen(t->ctx_why) + 200;
            char *w = malloc(L);
            if (w) { snprintf(w, L, "Claude Code couldn't say (%s), so this is c3code's estimate.\n\n%s", t->ctx_why, md); free(md); md = w; }
        }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "markdown", md);
        if (asking) cJSON_AddBoolToObject(o, "asking", 1);   /* (Claude Code is asked: again in a moment, for its own count) */
        free(md);
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/explain")) {   /* the last turn's changes, explained (work/explain): nothing invented */
        int from = 0;
        for (int i = t->ne - 1; i >= 0; i--) if (!strcmp(t->e[i].role, "user")) { from = i + 1; break; }
        const char **edited = calloc((size_t)(t->ne + 1), sizeof *edited), **texts = calloc((size_t)(t->ne + 1), sizeof *texts);
        int ne = 0, nt = 0;
        for (int i = from; i < t->ne; i++) {   /* what it said; what its tools touched (a tool entry ends with the file) */
            if (!t->e[i].text) continue;
            if (!strcmp(t->e[i].role, "assistant")) texts[nt++] = t->e[i].text;
            else if (!strcmp(t->e[i].role, "tool")) edited[ne++] = t->e[i].text;
        }
        RvChange *c = NULL;
        int n = review_changes(t->folder, &c);
        char *md;
        if (n < 0) md = strdup("This thread's folder isn't in a git repository, so c3code can't see what changed.");
        else {
            if (n > 60) n = 60;
            ExplainChange *ch = calloc((size_t)(n ? n : 1), sizeof *ch);
            char **diffs = calloc((size_t)(n ? n : 1), sizeof *diffs);
            for (int i = 0; i < n; i++) {
                diffs[i] = c[i].binary ? NULL : review_diff(t->folder, c[i].path);
                ch[i] = (ExplainChange){ c[i].path, c[i].add, c[i].del, c[i].untracked, c[i].x == 'D' || c[i].y == 'D', diffs[i] };
            }
            Explanation ex;
            explain_build(ch, n, edited, ne, texts, nt, &ex);
            md = explain_markdown(&ex);
            explain_free(&ex);
            for (int i = 0; i < n; i++) free(diffs[i]);
            free(diffs); free(ch);
        }
        free(c); free(edited); free(texts);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "markdown", md);
        free(md);
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/diff")) {
        char path[600];
        char *d = http_query_get(r->query, "path", path, sizeof path) ? review_diff(t->folder, path) : NULL;
        if (!d) j->resp = err_reply(400, "no diff for that path", &j->resp_len);
        else {
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "diff", d);
            char line[16];   /* &line=N: which row of this diff shows that line, -1 none (roadmap 166) */
            if (http_query_get(r->query, "line", line, sizeof line)) cJSON_AddNumberToObject(o, "row", rf_diff_row(d, atoi(line)));
            free(d);
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/findings")) {   /* a review's findings (roadmap 166): GET the list; POST {"id", "index", "state"} */
        const cJSON *i = in ? cJSON_GetObjectItemCaseSensitive(in, "index") : NULL;
        int st = rf_state_of(in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "state")) : NULL);
        int post = !strcmp(r->method, "POST");
        if (post && st != RF_OPEN && st != RF_RESOLVED && st != RF_DISMISSED) j->resp = err_reply(400, "state: open, resolved or dismissed", &j->resp_len);
        else if (post && (!cJSON_IsNumber(i) || !rf_json_set_state(t->findings, i->valueint, st))) j->resp = err_reply(404, "no such finding", &j->resp_len);
        else {
            if (post) save_index();
            const cJSON *list = cJSON_GetObjectItemCaseSensitive(t->findings, "findings");
            cJSON *o = cJSON_CreateObject();
            cJSON_AddItemToObject(o, "findings", list ? cJSON_Duplicate(list, 1) : cJSON_CreateArray());
            j->resp = reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->path, "/api/review_gate")) {   /* the review gate: its switch for the thread's project (the owner's), and where it stands */
        char top[1024];
        const cJSON *on = in ? cJSON_GetObjectItemCaseSensitive(in, "on") : NULL;
        if (!strcmp(r->method, "POST") && !cJSON_IsBool(on)) j->resp = err_reply(400, "on: true or false", &j->resp_len);
        else if (!strcmp(r->method, "POST") && !g_admin) j->resp = err_reply(403, "Only the server's owner turns the review gate on or off.", &j->resp_len);
        else if (!strcmp(r->method, "POST") && !git_toplevel(t->folder, top, sizeof top)) j->resp = err_reply(400, "This thread isn't in a git repository.", &j->resp_len);
        else {
            if (!strcmp(r->method, "POST")) {
                sgate_set(t, cJSON_IsTrue(on));
                add_entry(t, "info", cJSON_IsTrue(on) ? "Review gate: on for this project: another agent reviews the changes before each commit." : "Review gate: off for this project.", 1);
                t->ev_known = 0;
            }
            j->resp = reply(200, sgate_json(t), &j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/review_gate/answer")) {   /* commit anyway, send the findings to the agent, or neither */
        char m[200];
        if (!sgate_answer(t, review_gate_choice(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "choice"))), m, sizeof m)) j->resp = err_reply(409, m, &j->resp_len);
        else j->resp = reply(200, sgate_json(t), &j->resp_len);
    } else if (!strcmp(r->path, "/api/commit/draft")) {   /* the message's first draft (git/git_core) */
        char *d = git_commit_draft(t->folder, t->title, 0);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "message", d ? d : "");
        free(d);
        j->resp = reply(200, o, &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/commit") && in && cJSON_GetObjectItemCaseSensitive(in, "action")) {   /* commit, + push, + pull request */
        const char *act = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "action")), *msg = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "message"));
        const char *before = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, "before_commit"));
        char pk[1100];
        sproj_key(t->folder, t->wt_main, pk, sizeof pk);
        if (!before || !*before) before = sproj_get(pk, "before_commit");   /* the project's (roadmap 135), when the request names none */
        int a = act && !strcmp(act, "commit") ? GF_COMMIT : act && !strcmp(act, "push") ? GF_PUSH : act && !strcmp(act, "pr") ? GF_PR : 0;
        char top[1024];
        if (!a) j->resp = err_reply(400, "action: commit, push or pr", &j->resp_len);
        else if (t->tn.busy) j->resp = err_reply(409, "the agent is working in this folder: wait, or stop it", &j->resp_len);
        else if (t->committing) j->resp = err_reply(409, "A commit is already under way.", &j->resp_len);
        else if (!git_toplevel(t->folder, top, sizeof top)) j->resp = err_reply(400, "not a git repository", &j->resp_len);
        else {
            int dirty = git_is_dirty(t->folder);
            if (a == GF_COMMIT && !dirty) j->resp = err_reply(409, "Nothing to commit.", &j->resp_len);
            else {
                SFlow *f = calloc(1, sizeof *f);
                f->tid = t->id;
                snprintf(f->folder, sizeof f->folder, "%s", t->folder);
                f->msg = msg && *msg ? strdup(msg) : git_commit_draft(t->folder, t->title, 0);   /* no message: the draft */
                f->before = before && *before ? strdup(before) : NULL;
                int have_gh = a == GF_PR && pl_find_program("gh", f->gh, sizeof f->gh);
                f->rq = (GitFlowReq){ f->msg, f->before, have_gh ? f->gh : NULL, a, !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(in, "stage_all")), !dirty };   /* clean: a worktree's branch, ready */
                int reviewing = sgate_on(t) && sgate_start(t, f);   /* the review gate: it waits for another agent's review */
                if (!reviewing) sflow_go(t, f);
                cJSON *o = cJSON_CreateObject();
                cJSON_AddBoolToObject(o, "started", 1);
                if (reviewing) cJSON_AddBoolToObject(o, "review", 1);
                j->resp = reply(202, o, &j->resp_len);
            }
        }
    } else if (!strcmp(r->method, "POST") && (!strcmp(r->path, "/api/revert") || !strcmp(r->path, "/api/commit"))) {
        char err[200] = "";
        int revert = !strcmp(r->path, "/api/revert");
        const char *what = in ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(in, revert ? "path" : "message")) : NULL;
        if (t->tn.busy) j->resp = err_reply(409, "the agent is working in this folder: wait, or stop it", &j->resp_len);
        else if (!revert && sgate_on(t)) {   /* a project with the review gate: the commit is reviewed first, as the flow's is */
            if (t->committing) j->resp = err_reply(409, "A commit is already under way.", &j->resp_len);
            else if (!git_is_dirty(t->folder)) j->resp = err_reply(409, "Nothing to commit.", &j->resp_len);
            else {
                SFlow *f = calloc(1, sizeof *f);
                f->tid = t->id;
                snprintf(f->folder, sizeof f->folder, "%s", t->folder);
                f->msg = what && *what ? strdup(what) : git_commit_draft(t->folder, t->title, 0);
                f->rq = (GitFlowReq){ f->msg, NULL, NULL, GF_COMMIT, 1, 0 };
                int reviewing = sgate_start(t, f);
                if (!reviewing) sflow_go(t, f);
                cJSON *o = cJSON_CreateObject();
                cJSON_AddBoolToObject(o, "started", 1);
                if (reviewing) cJSON_AddBoolToObject(o, "review", 1);
                j->resp = reply(202, o, &j->resp_len);
            }
        }
        else if (revert ? review_revert(t->folder, what, err, sizeof err) : review_commit(t->folder, what, err, sizeof err)) j->resp = ok_reply(&j->resp_len);
        else j->resp = err_reply(400, err[0] ? err : "it didn't work", &j->resp_len);
    }
    else j->resp = err_reply(404, "unknown request", &j->resp_len);
    cJSON_Delete(in);
    g_actor[0] = 0;   /* the agent's from here, until the next request */
    g_admin = 0;
    pl_sem_post(j->done);
}

typedef struct { char token[96], who[40]; int found; PlSem *done; } WhoJob;
static void who_main(void *arg)   /* main thread: whose token is it? (g_people is the main thread's) */
{
    WhoJob *w = arg;
    int i = people_find(g_people, g_npeople, w->token);
    if (i >= 0) { snprintf(w->who, sizeof w->who, "%s", g_people[i].name); w->found = 1; }
    pl_sem_post(w->done);
}

static int person_of(const char *token, char *who, size_t cap)   /* a teammate's token: 1 and their name */
{
    if (!token || !*token) return 0;
    WhoJob w = { { 0 }, { 0 }, 0, pl_sem_new() };
    snprintf(w.token, sizeof w.token, "%s", token);
    if (pl_post_main(who_main, &w)) pl_sem_wait(w.done);
    pl_sem_free(w.done);
    if (w.found) snprintf(who, cap, "%s", w.who);
    return w.found;
}

static void client(void *arg)
{
    PlSock *c = arg;
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap + 1);
    HttpReq r;
    int st = 0;
    while (st == 0) {
        if (len == cap) { if (cap >= (2u << 20)) { st = -1; break; } cap *= 2; buf = realloc(buf, cap + 1); }
        int n = pl_sock_recv(c, buf + len, (int)(cap - len), 5000);
        if (n <= 0) { st = -1; break; }
        len += (size_t)n;
        st = http_parse(buf, len, &r);
    }
    char *resp = NULL, qt[96];
    size_t rl = 0;
    if (st == 1) {
        const char *given = r.token[0] ? r.token : (http_query_get(r.query, "t", qt, sizeof qt) ? qt : "");
        int admin = http_token_equal(given, g_token), ok = admin;   /* the server's owner */
        char who[40] = "";
        if (admin) snprintf(who, sizeof who, "%s", g_owner_name);
        else ok = person_of(given, who, sizeof who);   /* a teammate (work/share_core) */
        if (!strcmp(r.path, "/") || !strcmp(r.path, "/index.html"))
            resp = ok ? http_response(200, "text/html; charset=utf-8", k_remote_page, sizeof k_remote_page - 1, &rl)
                      : http_response(401, "text/plain; charset=utf-8", "Open the link c3code-server printed: it carries the access token.\n", 66, &rl);
        else if (!ok) resp = err_reply(401, "wrong or missing access token", &rl);
        else if (!strcmp(r.path, "/api/events")) { stream_events(c, who, admin); free(buf); pl_sock_close(c); return; }   /* live, until it closes */
        else if (!strncmp(r.path, "/api/", 5)) {
            Job *j = calloc(1, sizeof *j);
            j->r = r;
            j->r.body = NULL;
            if (r.body_len) { j->body = malloc(r.body_len + 1); memcpy(j->body, r.body, r.body_len); j->body[r.body_len] = 0; }
            j->done = pl_sem_new();
            snprintf(j->who, sizeof j->who, "%s", who);
            j->admin = admin;
            if (admin && !strcmp(r.path, "/api/packs/fetch") && !strcmp(r.method, "POST")) {   /* the clone, here: not on the main thread */
                cJSON *pb = j->body ? cJSON_Parse(j->body) : NULL;
                const char *src = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(pb, "source"));
                char pd[1000];
                snprintf(pd, sizeof pd, "%.990s/packs", g_data);
                pl_make_dir(pd);
                snprintf(j->pack_tmp, sizeof j->pack_tmp, "%s/_new-%llu", pd, (unsigned long long)pl_now_ms());
                if (!src || !*src) snprintf(j->pack_err, sizeof j->pack_err, "Where is it? (source: a git repository's address)");
                else if (!pack_fetch(src, j->pack_tmp, j->pack_err, sizeof j->pack_err)) pack_remove_dir(j->pack_tmp);
                cJSON_Delete(pb);
            }
            if (pl_post_main(api_main, j)) { pl_sem_wait(j->done); resp = j->resp; rl = j->resp_len; }
            pl_sem_free(j->done);
            free(j->body);
            free(j);
        } else resp = err_reply(404, "not found", &rl);
    } else if (len) resp = http_response(400, "text/plain", "bad request", 11, &rl);
    if (resp) { pl_sock_send(c, resp, rl); free(resp); }
    free(buf);
    pl_sock_close(c);
}

/* ---- the definition of done (work/done_checks): after a turn, when the repository changed since the checks last ran ---- */

typedef struct { int id; char folder[1024], print[65]; DoneDef def; DoneResult r[DONE_MAX]; int failed; } DoneJob;
static int thread_send(HThread *t, const char *text);

static void repo_print(const char *folder, char *out)   /* the uncommitted state, as a hash: did anything change? */
{
    int code;
    size_t len = 0, len2 = 0;
    char *st = pl_run_len("git status --porcelain=v1 -z --untracked-files=all", folder, NULL, 8u << 20, 30000, &code, &len);
    char *ns = pl_run_len("git diff HEAD --numstat", folder, NULL, 8u << 20, 30000, &code, &len2);
    size_t L = len + len2;
    char *both = malloc(L + 1);
    if (st) memcpy(both, st, len);
    if (ns) memcpy(both + len, ns, len2);
    sha256_hex(both, L, out);
    free(both); free(st); free(ns);
}

static void done_deliver(void *arg)   /* main thread: into the conversation, the thread's state, and maybe back to the agent */
{
    DoneJob *j = arg;
    HThread *t = NULL;
    for (int i = 0; i < g_nt; i++) if (g_t[i]->id == j->id) t = g_t[i];
    if (t) {
        t->done_running = 0;
        snprintf(t->done_print, sizeof t->done_print, "%s", j->print);
        if (t->done_legacy) {   /* the test command (roadmap 113): as the desktop says it; "Ask the agent to fix this" picks a failure up */
            char *w = done_command_words(&j->def, j->r);
            add_entry(t, j->failed ? "error" : "info", w ? w : j->failed ? "Tests failed" : "Tests passed", 1);
            if (j->failed) t->fix_entry = t->ne;   /* (it can go back to the agent: "Ask the agent to fix this", roadmap 109) */
            free(w);
            t->done_state = j->failed ? 2 : 1;
            t->ev_known = 0;
            done_results_free(j->r, j->def.n);
            free(j);
            return;
        }
        char *sum = done_summary(&j->def, j->r);
        size_t cap = strlen(sum) + 64;
        for (int i = 0; i < j->def.n; i++) if (j->r[i].code) cap += strlen(j->r[i].tail) + 80;
        char *m = malloc(cap);
        size_t len = (size_t)snprintf(m, cap, "%s %s", j->failed ? "Not done yet:" : "Done:", sum);
        for (int i = 0; i < j->def.n; i++) if (j->r[i].code) len += (size_t)snprintf(m + len, cap - len, "\n\n%s (exit %d):\n%s", j->def.c[i].name, j->r[i].code, j->r[i].tail);
        add_entry(t, j->failed ? "error" : "info", m, 1);
        free(m);
        free(sum);
        t->done_state = j->failed ? 2 : 1;
        if (j->failed && t->done_rounds < j->def.fix_rounds && !t->tn.busy) {   /* back to the agent, on its own */
            t->done_rounds++;
            char note[120];
            snprintf(note, sizeof note, "Handing the failures back to the agent (round %d of %d).", t->done_rounds, j->def.fix_rounds);
            add_entry(t, "info", note, 1);
            char *rep = done_report(&j->def, j->r);
            t->done_sending = 1;
            thread_send(t, rep);
            t->done_sending = 0;
            free(rep);
        }
        t->ev_known = 0;   /* tell the stream: its done state changed */
    }
    done_results_free(j->r, j->def.n);
    free(j);
}

static void done_worker(void *arg) { DoneJob *j = arg; j->failed = done_run(j->folder, &j->def, "%s", j->r); pl_post_main(done_deliver, j); }

static void done_after_turn(HThread *t)
{
    if (t->done_running) return;
    DoneJob *j = calloc(1, sizeof *j);
    j->id = t->id;
    if (!git_toplevel(t->folder, j->folder, sizeof j->folder)) { free(j); return; }
    int legacy = 0;
    if (done_load(j->folder, &j->def) != 1) {   /* no definition of done: the project's test command, if it has one (roadmap 113) */
        const char *cmd = stests_get(t);
        if (!cmd) { free(j); return; }
        int code;
        char *st = git_run(j->folder, NULL, &code, "--no-optional-locks status --porcelain");
        int changed = st && *st;
        free(st);
        if (!changed) { free(j); return; }   /* (after a turn that changed files, as the desktop runs it) */
        done_from_command(&j->def, cmd);
        legacy = 1;
    }
    repo_print(j->folder, j->print);
    if (!strcmp(j->print, t->done_print)) { free(j); return; }   /* nothing changed since the checks last ran */
    t->done_running = 1;
    t->done_legacy = legacy;
    pl_thread_start(done_worker, j);
}

/* ---- what to do next (work/next_steps, roadmap 111): after a turn, from what's known; git away from the main loop ---- */

typedef struct { int tid, gen; char folder[1024]; NsFacts f; } SNext;

static void snext_deliver(void *arg)   /* main loop */
{
    SNext *x = arg;
    HThread *t = by_id(x->tid);
    if (t && t->next_gen == x->gen && !t->tn.busy) {
        t->nnext = ns_list(&x->f, t->next, 5);
        if (t->nnext) t->ev_known = 0;
    }
    free(x);
}

static void snext_worker(void *arg)
{
    SNext *x = arg;
    char top[1024];
    int code;
    if (git_toplevel(x->folder, top, sizeof top)) {
        char *st = git_run(top, NULL, &code, "--no-optional-locks status --porcelain");
        for (char *c = st; c && *c; c++) if (*c == '\n') x->f.changed++;
        free(st);
        if (x->f.changed) {   /* the risk rules on what changed: the first reason */
            char *ns = git_run(top, NULL, &code, "diff --name-status HEAD"), *u = git_run(top, NULL, &code, "ls-files --others --exclude-standard");
            for (char *line = ns; line && *line && !x->f.risk_why[0]; ) {
                char *nl = strchr(line, '\n');
                if (nl) *nl = 0;
                char *tab = strchr(line, '\t');
                if (tab && !strchr(tab + 1, '"')) {
                    char *d = line[0] == 'D' ? NULL : git_run(top, NULL, &code, "diff HEAD -- \"%s\"", tab + 1);
                    risk_flags(tab + 1, d, line[0] == 'D', x->f.risk_why, sizeof x->f.risk_why);
                    free(d);
                }
                line = nl ? nl + 1 : NULL;
            }
            for (char *line = u; line && *line && !x->f.risk_why[0]; ) {
                char *nl = strchr(line, '\n');
                if (nl) *nl = 0;
                if (*line) risk_flags(line, NULL, 0, x->f.risk_why, sizeof x->f.risk_why);
                line = nl ? nl + 1 : NULL;
            }
            free(ns); free(u);
        }
        if (!x->f.test_cmd[0]) snprintf(x->f.test_cmd, sizeof x->f.test_cmd, "%s", ns_test_guess(top));
    } else if (!x->f.test_cmd[0]) snprintf(x->f.test_cmd, sizeof x->f.test_cmd, "%s", ns_test_guess(x->folder));
    if (!pl_post_main(snext_deliver, x)) free(x);
}

static void next_after_turn(HThread *t)
{
    t->nnext = 0;
    t->next_gen++;
    for (int i = 0; i < 16; i++) if (g_loops[i].used && g_loops[i].tid == t->id && sloop_active(&g_loops[i])) return;   /* a loop decides what's next */
    SNext *x = calloc(1, sizeof *x);
    x->tid = t->id;
    x->gen = t->next_gen;
    snprintf(x->folder, sizeof x->folder, "%s", t->folder);
    x->f.ci_failing = t->ci_fix != NULL;
    x->f.worktree = t->wt_branch[0] != 0;
    { const char *tc = stests_get(t); if (tc) snprintf(x->f.test_cmd, sizeof x->f.test_cmd, "%.119s", tc); }   /* the project's own test command (roadmap 113), over the guess */
    const char *cmds[64];
    int nc = 0, from = 0;
    for (int i = t->ne - 1; i >= 0; i--) if (!strcmp(t->e[i].role, "user")) { from = i + 1; break; }
    for (int i = from; i < t->ne && nc < 64; i++) if (!strcmp(t->e[i].role, "tool")) cmds[nc++] = t->e[i].text;
    x->f.untested = !ns_ran_tests(cmds, nc);
    SpecInfo si;
    if (sspec_read(t, &si, NULL, 0) && si.next_line) snprintf(x->f.spec_next, sizeof x->f.spec_next, "%.199s", si.next);
    pl_thread_start(snext_worker, x);
}

static void record_turn(HThread *t, double cost)   /* one line per turn, in work/usage_line's format: the spending history; its tokens too, in the desktop's record's names (roadmap 110) */
{
    char p[1300], line[600], mq[120] = "";
    snprintf(p, sizeof p, "%s/%s.turns.jsonl", g_data, t->uid);
    const char *mdl = t->model[0] ? t->model : t->tn.tr_model;
    for (size_t i = 0, k = 0; mdl && mdl[i] && k + 2 < sizeof mq; i++) if (mdl[i] != '"' && mdl[i] != '\\' && (unsigned char)mdl[i] >= 32) mq[k++] = mdl[i], mq[k] = 0;
    if (t->tn.u_has)
        snprintf(line, sizeof line, "{\"c3\":\"done\",\"cost\":%.6f,\"tokens\":%.0f,\"in\":%.0f,\"cached\":%.0f,\"cache_write\":%.0f,\"out\":%.0f,\"model\":\"%s\",\"c3ts\":%lld}\n",
                 cost > 0 ? cost : 0, t->tn.u_in + t->tn.u_cached + t->tn.u_cw + t->tn.u_out, t->tn.u_in, t->tn.u_cached, t->tn.u_cw, t->tn.u_out, mq, (long long)time(NULL));
    else snprintf(line, sizeof line, "{\"c3\":\"done\",\"cost\":%.6f,\"tokens\":0,\"model\":\"%s\",\"c3ts\":%lld}\n", cost > 0 ? cost : 0, mq, (long long)time(NULL));
    t->tn.u_has = 0;
    FILE *f = fopen(p, "ab");
    if (f) { fputs(line, f); fclose(f); }
}

static void publish_changes(void)   /* compare each thread with what the stream last said; publish the difference */
{
    for (int i = 0; i < g_nt; i++) {
        HThread *t = g_t[i];
        int waiting = t->tn.appr.id != NULL || t->tn.ask.id != NULL || t->gate_state == 2;   /* an approval, an MCP server's question, or the review gate's */
        const char *title = t->title[0] ? t->title : "New thread";
        if (t->ev_busy && !t->tn.busy) { record_turn(t, t->cost - t->ev_cost); t->ev_cost = t->cost; done_after_turn(t); next_after_turn(t); if (t->auto_name[0]) sauto_turn_done(t); else snotify_turn(t); }   /* a turn just ended (even when something said as it ended, as Fast is, has the thread republished) */
        if (!t->ev_known) t->ev_cost = t->cost;
        char rw[300];
        running_words(t, rw, sizeof rw);   /* (what's running now changes it too, each second a step's time goes on: roadmap 66b) */
        if (!t->ev_known || t->ev_busy != t->tn.busy || t->ev_wait != waiting || strcmp(t->ev_title, title) || strcmp(t->ev_running, rw)) {
            snprintf(t->ev_running, sizeof t->ev_running, "%s", rw);
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "type", "thread");
            cJSON_AddNumberToObject(o, "id", t->id);
            cJSON_AddStringToObject(o, "owner", t->owner);   /* who may see it (stream_events filters) */
            cJSON_AddNumberToObject(o, "share", t->share);
            cJSON_AddStringToObject(o, "title", title);
            cJSON_AddStringToObject(o, "agent", agent_name(t));
            cJSON_AddBoolToObject(o, "busy", t->tn.busy);
            cJSON_AddBoolToObject(o, "waiting", waiting);
            cJSON_AddNumberToObject(o, "done", t->done_state);
            if (t->retry_line && t->tn.busy) cJSON_AddStringToObject(o, "retrying", t->retry_line);
            if (rw[0]) cJSON_AddStringToObject(o, "running", rw);
            if (t->session_lost) cJSON_AddBoolToObject(o, "lost", 1);
            if (t->task_failed) cJSON_AddBoolToObject(o, "task_failed", 1);
            if (t->mcp_trouble) cJSON_AddBoolToObject(o, "mcp_trouble", 1);
            char *s = cJSON_PrintUnformatted(o);
            sse_publish(g_hub, s);
            free(s);
            cJSON_Delete(o);
            if (waiting && !t->ev_wait && t->tn.appr.id) {   /* what it's asking */
                o = cJSON_CreateObject();
                cJSON_AddStringToObject(o, "type", "approval");
                cJSON_AddNumberToObject(o, "id", t->id);
                cJSON_AddStringToObject(o, "owner", t->owner);
                cJSON_AddNumberToObject(o, "share", t->share);
                cJSON_AddStringToObject(o, "text", t->tn.appr.text ? t->tn.appr.text : "");
                cJSON_AddBoolToObject(o, "file", t->tn.appr.file);
                s = cJSON_PrintUnformatted(o);
                sse_publish(g_hub, s);
                free(s);
                cJSON_Delete(o);
            }
            if (!t->ev_started || t->ev_ne > t->ne) { t->ev_ne = t->ne; t->ev_started = 1; }   /* a new thread, or entries taken back: its entries from here on (not each time it's said again: an entry that came with it would be lost) */
            t->ev_known = 1;
            t->ev_busy = t->tn.busy;
            if (waiting && !t->ev_wait) snotify_needs(t, t->tn.appr.id ? "needs your approval" : t->tn.ask.id ? "has a question for you" : "needs you", t->gate_state == 2 ? "the review gate" : NULL);   /* (roadmap 115) */
            t->ev_wait = waiting;
            snprintf(t->ev_title, sizeof t->ev_title, "%s", title);
        }
        for (; t->ev_ne < t->ne; t->ev_ne++) {   /* new conversation entries */
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "type", "entry");
            cJSON_AddNumberToObject(o, "id", t->id);
            cJSON_AddStringToObject(o, "owner", t->owner);
            cJSON_AddNumberToObject(o, "share", t->share);
            if (t->e[t->ev_ne].who[0]) cJSON_AddStringToObject(o, "who", t->e[t->ev_ne].who);
            cJSON_AddStringToObject(o, "role", t->e[t->ev_ne].role);
            cJSON_AddStringToObject(o, "text", t->e[t->ev_ne].text ? t->e[t->ev_ne].text : "");
            char *s = cJSON_PrintUnformatted(o);
            sse_publish(g_hub, s);
            free(s);
            cJSON_Delete(o);
        }
    }
}

static int event_for(const char *ev, const char *who, int admin)   /* may this person see it? (a thread's: its sharing) */
{
    if (admin) return 1;
    const char *js = strstr(ev, "data: ");
    cJSON *o = js ? cJSON_Parse(js + 6) : NULL;
    const char *owner = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "owner"));
    int ok = !owner || share_visible((int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "share")), !strcmp(owner, who), 0);
    cJSON_Delete(o);
    return ok;
}

static void stream_events(PlSock *c, const char *who, int admin)   /* GET /api/events: open until the client goes; a heartbeat when it's quiet; only what this person may see */
{
    static const char head[] = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: keep-alive\r\n\r\n";
    SseSub *sub = sse_subscribe(g_hub);
    if (!sub) { size_t rl; char *r = err_reply(503, "too many live connections", &rl); pl_sock_send(c, r, rl); free(r); return; }
    static const char ready[] = "data: {\"type\":\"ready\"}\n\n", lostm[] = "data: {\"type\":\"lost\"}\n\n";
    int ok = pl_sock_send(c, head, sizeof head - 1) && pl_sock_send(c, ready, sizeof ready - 1);
    while (ok && g_run) {
        int lost = 0;
        char *ev = sse_take(sub, 15000, &lost);
        if (lost) ok = pl_sock_send(c, lostm, sizeof lostm - 1);   /* it fell behind: re-read the state */
        if (ok && ev && !event_for(ev, who, admin)) { free(ev); continue; }   /* not shared with them */
        if (ok) ok = ev ? pl_sock_send(c, ev, strlen(ev)) : pl_sock_send(c, ": ping\n\n", 8);
        free(ev);
    }
    sse_unsubscribe(g_hub, sub);
}

static void accept_loop(void *arg) { (void)arg; PlSock *c; while (g_run && (c = pl_tcp_accept(g_listener))) pl_thread_start(client, c); }
static volatile sig_atomic_t g_stop_sig, g_stop_pid;
static void on_signal(int s, siginfo_t *si, void *uc) { (void)uc; g_stop_sig = s; g_stop_pid = si ? si->si_pid : 0; g_run = 0; }   /* (who asked it to stop: said as it stops) */

int main(int argc, char **argv)
{
    const char *home = getenv("HOME");
    snprintf(g_data, sizeof g_data, "%s/.c3code-server", home ? home : ".");
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) g_port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--token") && i + 1 < argc) snprintf(g_token, sizeof g_token, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--data") && i + 1 < argc) snprintf(g_data, sizeof g_data, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--claude") && i + 1 < argc) snprintf(g_claude, sizeof g_claude, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--codex") && i + 1 < argc) snprintf(g_codex, sizeof g_codex, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--grok") && i + 1 < argc) snprintf(g_grok, sizeof g_grok, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--gemini") && i + 1 < argc) snprintf(g_gemini, sizeof g_gemini, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--qwen") && i + 1 < argc) snprintf(g_qwen, sizeof g_qwen, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--goose") && i + 1 < argc) snprintf(g_goose, sizeof g_goose, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--copilot") && i + 1 < argc) snprintf(g_copilot, sizeof g_copilot, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--opencode") && i + 1 < argc) snprintf(g_opencode, sizeof g_opencode, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--cursor") && i + 1 < argc) snprintf(g_cursor, sizeof g_cursor, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--lan")) g_lan = 1;
        else if (!strcmp(argv[i], "--name") && i + 1 < argc) snprintf(g_owner_name, sizeof g_owner_name, "%.39s", argv[++i]);   /* the owner's name, as the team sees it */
        else { fprintf(stderr, "usage: c3code-server [--port 8765] [--lan] [--token T] [--name NAME] [--data DIR] [--claude PATH] [--codex PATH]\n"
                        "                     [--grok PATH] [--opencode PATH] [--cursor PATH]\n"); return 2; }
    }
    char p[1100];
    snprintf(p, sizeof p, "%s/threads", g_data);
    mkdir(g_data, 0700);
    mkdir(p, 0700);
    snprintf(p, sizeof p, "%s/token", g_data);
    if (!g_token[0]) {   /* the same token across restarts, so links keep working */
        char *saved = pl_read_file(p, NULL);
        if (saved && strlen(saved) >= 16) snprintf(g_token, sizeof g_token, "%.64s", strtok(saved, "\r\n"));
        free(saved);
        if (!g_token[0]) {
            unsigned char r[16];
            pl_random(r, sizeof r);
            for (int i = 0; i < 16; i++) snprintf(g_token + i * 2, 3, "%02x", r[i]);
            pl_write_file(p, g_token, strlen(g_token));
            chmod(p, 0600);
        }
    }
    people_load();   /* <data>/people.json */
    slocal_load();   /* <data>/local_models.json */
    claude_models_load();   /* <data>/claude_models.json (roadmap 68b) */
    strace_load();   /* <data>/traces.json */
    stests_load();   /* <data>/tests.json */
    snotify_load();   /* <data>/notify.json */
    slin_load();   /* <data>/linear.json */
    sgate_load();   /* <data>/review_gate.json */
    stx_load();      /* <data>/trace_export.json */
    ste_settings_load();   /* <data>/plain.json */
    load_all();
    splugins_load();   /* <data>/plugins */
    g_hub = sse_hub_new();
    for (int i = 0; i < g_nt; i++) {   /* what's there already isn't news */
        HThread *t = g_t[i];
        t->ev_known = 1; t->ev_busy = t->tn.busy; t->ev_wait = t->tn.appr.id != NULL || t->tn.ask.id != NULL; t->ev_ne = t->ne; t->ev_cost = t->cost;
        snprintf(t->ev_title, sizeof t->ev_title, "%s", t->title[0] ? t->title : "New thread");
    }
    char err[160];
    g_listener = pl_tcp_listen(g_port, g_lan, err, sizeof err);
    if (!g_listener) { fprintf(stderr, "c3code-server: %s\n", err); return 1; }
    { struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_sigaction = on_signal; sa.sa_flags = SA_SIGINFO; sigemptyset(&sa.sa_mask); sigaction(SIGINT, &sa, NULL); sigaction(SIGTERM, &sa, NULL); }
    signal(SIGPIPE, SIG_IGN);
    char lan[64] = "";
    printf("c3code-server: %d thread%s, data in %s\n", g_nt, g_nt == 1 ? "" : "s", g_data);
    printf("  http://127.0.0.1:%d/?t=%s\n", g_port, g_token);
    if (g_lan && pl_lan_address(lan, sizeof lan)) printf("  http://%s:%d/?t=%s\n", lan, g_port, g_token);
    printf("Keep the link private. No encryption: across the internet, use a private network (Tailscale, WireGuard).\n");
    fflush(stdout);
    pl_thread_start(accept_loop, NULL);
    while (g_run) { pl_run_posted(); ssi_tick(); sp_tick(); stick_threads(); sgoals_tick(); stx_tick(); strial_tick(); srewind_tick(); sautos_tick(); snotify_tick(); publish_changes(); if (time(NULL) - g_auth_checked > 86400) sauth_check();   /* the sign-in: once a day */ if (g_spacks && time(NULL) - g_packs_checked > 86400) spacks_check();   /* team packs: once a day */ struct timespec ts = { 0, 15 * 1000000 }; nanosleep(&ts, NULL); }
    for (int i = 0; i < g_nt; i++) if (g_t[i]->proc) { pl_proc_kill(g_t[i]->proc); pl_proc_finish(g_t[i]->proc, 2000); g_t[i]->proc = NULL; }
    sbp_stop_all();   /* the background processes go with it (roadmap 139) */
    save_index();
    pl_sock_close(g_listener);
    if (g_stop_sig) printf("c3code-server: stopped (%s from process %d)\n", g_stop_sig == SIGINT ? "SIGINT" : "SIGTERM", (int)g_stop_pid); else printf("c3code-server: stopped\n");
    return 0;
}
