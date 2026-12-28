/* c3code tui: the main screen (see main_screen.h). */
#include "tui/main_screen.h"
#include "tui/md_term.h"
#include "tui/keymap.h"
#include "work/onboarding.h"
#include "work/intent.h"
#include "work/mcp_ask.h"
#include "text/wcwidth.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <strings.h>
#include <time.h>

enum { F_SIDEBAR, F_COMPOSER, F_CONVERSATION };
enum { C_NEW = 1, C_STOP, C_SIDEBAR, C_THEME, C_NEXT_WAITING, C_APPROVAL, C_QUIT, C_REVIEW, C_SPENDING, C_HELP, C_REWIND, C_CONTEXT, C_OUTLINE, C_INTENT, C_UNDO, C_REDO, C_LOOPS, C_LOOP_START, C_RACES, C_RACE_START, C_BOARD, C_SPEC, C_SPEC_NEXT, C_SPEC_LOOP, C_MEM_SEARCH, C_MEM_GIVE, C_PUSH, C_PR, C_PLUGINS, C_PLUGINS_RELOAD, C_SHARE, C_COMMENT, C_COMMENT_SEND, C_PERSON_ADD, C_TAKEOVER, C_PACK_ADD, C_PACKS, C_PACK_UPDATE, C_PACK_RULES, C_PACK_REMOVE, C_HANDOFF, C_HANDOFFS, C_TEAM, C_GOAL, C_LOCAL, C_TRACES, C_TX, C_TV, C_TL, C_PL_THREAD, C_PL_PROJECT, C_PL_TIGHTEN, C_PL_CHECK, C_PL_HANDBACK, C_PL_TRIAL, C_PL_TRIAL_REPORT, C_GATE, C_GATE_ANSWER, C_AGENT_CMDS, C_SIGNIN_CLAUDE, C_SIGNIN_CODEX, C_STOP_TASK, C_USE_MODEL, C_MCP_FIX, C_MODE, C_TASK_OUT, C_HOOKS, C_PERMS, C_SETUP, C_SKILLS, C_CODEX_REVIEW, C_CODEX_GOAL, C_CODEX_GOAL_ACT, C_FORGET_RULE, C_COMPACT, C_SIDE, C_UNSTEER, C_FAST, C_FALLBACK, C_TO_BG, C_CL_STATUS, C_CD, C_CD_TRUST, C_REPO_ADD, C_REPO_REMOVE, C_REASONING, C_CI, C_CI_FIX, C_PRS, C_BUDGET, C_FIX, C_INSIGHTS, C_NEXT, C_SHARPEN, C_UNSHARPEN, C_TESTS, C_AUTOS, C_NOTIFY, C_LINEAR, C_NOTES, C_LIN_IMPORT, C_SP_SAVE, C_BM_LAST, C_BM_LIST, C_LIN_SPEC_SEND, C_LIN_SPEC_ADD, C_LIN_DONE, C_AWAY, C_SEARCH, C_OVERVIEW, C_EXPORT, C_AFTER, C_AFTER_CANCEL, C_RESEND, C_DOCTOR, C_SPEND_CSV, C_XREVIEW, C_XREVIEW_BACK, C_PCTX, C_PCTX_DRAFT, C_HISTORY, C_NEW_LIKE, C_WALK, C_ROUTING, C_PSET, C_SHARE_PAGE, C_REPLAY, C_BP_START, C_BP_LIST, C_GH2LIN, C_LIN2GH, C_TRIAGE, C_RALPH, C_TRIAGE_START, C_TRI_FIX, C_TRI_LABEL, C_WT_MERGE, C_WT_DISCARD, C_PEOPLE, C_HO_REMOVE, C_LOCAL_ADD, C_LOCAL_REMOVE, C_HEALTH, C_FINDINGS, C_SUGGEST = 200, C_PLUGIN = 300 };   /* (room for the commands before them) */   /* C_PLUGIN + i: a plugin's command */
static const struct { const char *label; int cmd, action; } k_cmd_defs[] = {   /* the palette: hints from the keymap */
    { "New thread", C_NEW, A_NEW }, { "Stop this turn", C_STOP, A_STOP }, { "Answer the approval", C_APPROVAL, A_APPROVAL },
    { "The agent's own commands and skills\xE2\x80\xA6", C_AGENT_CMDS, -1 }, { "Sign in to Claude Code (on the server)\xE2\x80\xA6", C_SIGNIN_CLAUDE, -1 }, { "Sign in to Codex (on the server)\xE2\x80\xA6", C_SIGNIN_CODEX, -1 }, { "Stop a background task\xE2\x80\xA6", C_STOP_TASK, -1 }, { "Use another model on this thread\xE2\x80\xA6", C_USE_MODEL, -1 }, { "Fix an MCP server\xE2\x80\xA6", C_MCP_FIX, -1 }, { "Switch this thread's mode\xE2\x80\xA6", C_MODE, -1 }, { "Show a background task's output\xE2\x80\xA6", C_TASK_OUT, -1 }, { "Which hooks run here?", C_HOOKS, -1 }, { "What may the agent do here?", C_PERMS, -1 }, { "Forget a rule Claude Code keeps\xE2\x80\xA6", C_FORGET_RULE, -1 }, { "Where Claude Code compacts\xE2\x80\xA6", C_COMPACT, -1 }, { "Ask on the side\xE2\x80\xA6", C_SIDE, -1 }, { "Take back the message sent while it works", C_UNSTEER, -1 }, { "Turn Fast on or off", C_FAST, -1 }, { "Another model when Claude's fails\xE2\x80\xA6", C_FALLBACK, -1 }, { "Send to background (what Claude Code runs now)", C_TO_BG, -1 }, { "Claude Code's status", C_CL_STATUS, -1 }, { "Move this thread to another folder\xE2\x80\xA6", C_CD, -1 }, { "Trust the folder Claude Code asked about", C_CD_TRUST, -1 }, { "Work in another repository too\xE2\x80\xA6", C_REPO_ADD, -1 }, { "Remove one of this thread's other repositories\xE2\x80\xA6", C_REPO_REMOVE, -1 }, { "Show or hide the agent's reasoning", C_REASONING, -1 }, { "Check CI for this branch", C_CI, -1 }, { "Ask the agent to fix the failing checks", C_CI_FIX, -1 }, { "Pull requests\xE2\x80\xA6", C_PRS, -1 }, { "Limit this thread's spending\xE2\x80\xA6", C_BUDGET, -1 }, { "Ask the agent to fix the last error", C_FIX, -1 }, { "Cost and cache for this thread", C_INSIGHTS, -1 }, { "What to do next\xE2\x80\xA6", C_NEXT, -1 }, { "Set Codex up like Claude Code\xE2\x80\xA6", C_SETUP, -1 }, { "Turn a Codex skill off or on\xE2\x80\xA6", C_SKILLS, -1 }, { "Have Codex review the changes\xE2\x80\xA6", C_CODEX_REVIEW, -1 }, { "Give Codex a goal\xE2\x80\xA6", C_CODEX_GOAL, -1 }, { "Pause, resume or clear Codex's goal\xE2\x80\xA6", C_CODEX_GOAL_ACT, -1 },
    { "Next thread that needs you", C_NEXT_WAITING, A_NEXT_WAITING }, { "Show or hide the threads", C_SIDEBAR, A_SIDEBAR },
    { "Review the changes", C_REVIEW, A_REVIEW }, { "Review findings\xE2\x80\xA6", C_FINDINGS, -1 }, { "What's in the context?", C_CONTEXT, -1 }, { "Outline of this thread", C_OUTLINE, -1 }, { "Undo the last turn\xE2\x80\xA6", C_UNDO, -1 }, { "Redo the undo", C_REDO, -1 },
    { "Loops", C_LOOPS, -1 }, { "Start a loop on this thread\xE2\x80\xA6", C_LOOP_START, -1 }, { "Work toward a goal\xE2\x80\xA6", C_GOAL, -1 }, { "Local models: use one on this thread\xE2\x80\xA6", C_LOCAL, -1 }, { "Traces\xE2\x80\xA6", C_TRACES, -1 }, { "Trace export: send them to\xE2\x80\xA6", C_TX, -1 }, { "Traces: the viewer", C_TV, -1 }, { "Traces: run a tracing tool locally\xE2\x80\xA6", C_TL, -1 },
    { "Plain language: for this thread\xE2\x80\xA6", C_PL_THREAD, -1 }, { "Plain language: for this project\xE2\x80\xA6", C_PL_PROJECT, -1 }, { "Tighten this to plain language (STE)", C_PL_TIGHTEN, -1 }, { "Sharpen this prompt: a clear brief", C_SHARPEN, -1 }, { "Restore my original prompt", C_UNSHARPEN, -1 }, { "Set the test command\xE2\x80\xA6", C_TESTS, -1 }, { "Automations", C_AUTOS, -1 }, { "Phone notifications\xE2\x80\xA6", C_NOTIFY, -1 }, { "Linear issues\xE2\x80\xA6", C_LINEAR, -1 }, { "Import Linear issues to the board\xE2\x80\xA6", C_LIN_IMPORT, -1 }, { "Suggest project notes from this thread", C_NOTES, -1 }, { "Save this thread as a prompt\xE2\x80\xA6", C_SP_SAVE, -1 }, { "Bookmark the last reply", C_BM_LAST, -1 }, { "Bookmarks\xE2\x80\xA6", C_BM_LIST, -1 }, { "Send the spec's open items to Linear\xE2\x80\xA6", C_LIN_SPEC_SEND, -1 }, { "Add a Linear issue's sub-issues to the spec\xE2\x80\xA6", C_LIN_SPEC_ADD, -1 }, { "Mark the Linear issue Done", C_LIN_DONE, -1 }, { "What happened while I was away", C_AWAY, -1 }, { "Search inside conversations\xE2\x80\xA6", C_SEARCH, -1 }, { "Changes across projects\xE2\x80\xA6", C_OVERVIEW, -1 }, { "Export this thread to Markdown\xE2\x80\xA6", C_EXPORT, -1 }, { "Send this after another thread's turn\xE2\x80\xA6", C_AFTER, -1 }, { "Cancel the queued message", C_AFTER_CANCEL, -1 }, { "Resend my last message with another model\xE2\x80\xA6", C_RESEND, -1 }, { "Agent doctor", C_DOCTOR, -1 }, { "Export the spending as CSV\xE2\x80\xA6", C_SPEND_CSV, -1 }, { "Ask another agent to review the last turn\xE2\x80\xA6", C_XREVIEW, -1 }, { "Send the review back", C_XREVIEW_BACK, -1 }, { "Project context (AGENTS.md)", C_PCTX, -1 }, { "Have the agent draft AGENTS.md", C_PCTX_DRAFT, -1 }, { "Search your past messages\xE2\x80\xA6", C_HISTORY, -1 }, { "New thread like this one", C_NEW_LIKE, -1 }, { "Ask the agent to walk me through its changes", C_WALK, -1 }, { "Model routing\xE2\x80\xA6", C_ROUTING, -1 }, { "Project settings\xE2\x80\xA6", C_PSET, -1 }, { "Export this thread as a web page\xE2\x80\xA6", C_SHARE_PAGE, -1 }, { "Replay the last turn", C_REPLAY, -1 }, { "Start a background process\xE2\x80\xA6", C_BP_START, -1 }, { "Background processes", C_BP_LIST, -1 }, { "Copy GitHub issues to Linear\xE2\x80\xA6", C_GH2LIN, -1 }, { "Copy a Linear issue to GitHub\xE2\x80\xA6", C_LIN2GH, -1 }, { "Ticket triage results", C_TRIAGE, -1 }, { "Start a Ralph loop\xE2\x80\xA6", C_RALPH, -1 }, { "Triage tickets\xE2\x80\xA6", C_TRIAGE_START, -1 }, { "Fix triaged tickets\xE2\x80\xA6", C_TRI_FIX, -1 }, { "Label triaged tickets on GitHub\xE2\x80\xA6", C_TRI_LABEL, -1 }, { "Merge this worktree into its project", C_WT_MERGE, -1 }, { "Discard this worktree\xE2\x80\xA6", C_WT_DISCARD, -1 }, { "People on this server\xE2\x80\xA6", C_PEOPLE, -1 }, { "Remove a handoff\xE2\x80\xA6", C_HO_REMOVE, -1 }, { "Local models: add an endpoint\xE2\x80\xA6", C_LOCAL_ADD, -1 }, { "Local models: remove an endpoint\xE2\x80\xA6", C_LOCAL_REMOVE, -1 }, { "Usage limits and sign-in", C_HEALTH, -1 },
    { "Plain language: check the last reply", C_PL_CHECK, -1 }, { "Plain language: hand back the worst sentences (or not)", C_PL_HANDBACK, -1 },
    { "Plain language: does it help? Try what you typed both ways", C_PL_TRIAL, -1 }, { "Plain language: the trial's report", C_PL_TRIAL_REPORT, -1 },
    { "Review gate: on or off for this project", C_GATE, -1 }, { "Review gate: answer it (commit anyway, send the findings, or neither)\xE2\x80\xA6", C_GATE_ANSWER, -1 },
    { "Board", C_BOARD, -1 },
    { "Project spec (SPEC.md)", C_SPEC, -1 }, { "Work on the next spec item", C_SPEC_NEXT, -1 }, { "Work through the spec (loop)", C_SPEC_LOOP, -1 },
    { "Share this thread\xE2\x80\xA6", C_SHARE, -1 }, { "Comment on this thread\xE2\x80\xA6", C_COMMENT, -1 },
    { "Pass the last comment to the agent", C_COMMENT_SEND, -1 }, { "Add a teammate to this server\xE2\x80\xA6", C_PERSON_ADD, -1 },
    { "Take over this thread here\xE2\x80\xA6", C_TAKEOVER, -1 }, { "Write a handoff of this thread\xE2\x80\xA6", C_HANDOFF, -1 }, { "Handoffs", C_HANDOFFS, -1 }, { "Agent team: split a goal across agents\xE2\x80\xA6", C_TEAM, -1 },
    { "Add a team pack\xE2\x80\xA6", C_PACK_ADD, -1 }, { "Team packs", C_PACKS, -1 }, { "Update team packs", C_PACK_UPDATE, -1 },
    { "Use the team's rules in this project", C_PACK_RULES, -1 }, { "Remove a team pack\xE2\x80\xA6", C_PACK_REMOVE, -1 },
    { "Plugins\xE2\x80\xA6", C_PLUGINS, -1 }, { "Reload plugins", C_PLUGINS_RELOAD, -1 },
    { "Commit and push\xE2\x80\xA6", C_PUSH, -1 }, { "Commit, push and open a pull request\xE2\x80\xA6", C_PR, -1 },
    { "Search this project's past threads\xE2\x80\xA6", C_MEM_SEARCH, -1 }, { "Give the agent what the related thread found", C_MEM_GIVE, -1 }, { "Races", C_RACES, -1 }, { "Race agents on a task\xE2\x80\xA6", C_RACE_START, -1 }, { "Rewind to before\xE2\x80\xA6", C_REWIND, -1 }, { "Spending", C_SPENDING, A_SPENDING }, { "Keys", C_HELP, A_HELP },
    { "Theme: dark, light, or high contrast", C_THEME, -1 }, { "Quit", C_QUIT, A_QUIT } };
#define NCMDS ((int)(sizeof k_cmd_defs / sizeof k_cmd_defs[0]))
static const char *k_agents[] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };
static void board_reload(MainScreen *m);
static void team_reload(MainScreen *m);
static int board_ncol(const MainScreen *m, int col);
static EngCard *board_card(MainScreen *m, int col, int row);
static const char *k_agent_names[] = { "Claude", "Codex", "Grok", "OpenCode", "Cursor", "Gemini", "Qwen Code", "Goose", "Copilot" };

struct MainScreen {
    Engine *e;
    const Theme *th;
    char folder_default[512];
    const EngThread *list; int n;
    ListItem li[256]; char right[256][48]; ListView lv;
    int cur;
    char *md; TLines lines; int lines_w; TextView view;
    TextInput in;
    int focus, sidebar;
    Palette pal; int pal_mode;   /* 0 commands, 1 choosing an agent */
    PalItem agent_items[9];
    int asking_folder; TextInput folder; char new_agent[32];
    EngApproval appr; int appr_for, appr_hidden; Modal modal;
    char status[200]; time_t status_at;
    /* review: the folder's changes, a file's diff, revert and commit */
    int review, nchg, confirming, asking_commit;
    EngChange *chg; ListItem rli[256]; char rright[256][40]; ListView rlv;
    char *diff; TLines dlines; TextView dview; TextInput commitmsg; Modal confirm; char confirm_body[700];
    int spending; EngSpending sp; int sp_ok;   /* the spending view */
    RfReview rf; int rf_sev, rf_sel; PalItem fnd_items[RF_MAX + 1]; char fnd_label[RF_MAX][160], fnd_detail[RF_MAX][200];   /* findings (roadmap 166c): the filter, the one picked (-1) */
    int explaining; TLines elines; int elines_w; char *explain_md;   /* the review's right pane: the explanation, not the diff */
    Keymap km; PalItem cmds[160 + 40]; int help; char sugg[3][220]; int ncmds;
    Intent intent; char intent_label[340];   /* a request in plain words (work/intent), pinned first in the palette */
    EngRequest *reqs; int nreqs; PalItem req_items[64]; char req_labels[64][90];   /* rewind: your requests, newest first */
    int team_view, team_tick; EngTeam tm;   /* the agent team (work/team_core): its plan or its graph, in the document view */
    PalItem lm_items[64]; char lm_labels[64][160], lm_ep[64][40], lm_model[64][96]; int nlm;   /* local models to pick from */
    int tr_rec, tr_con; char tr_title[120];   /* traces: as they were when asked */
    EngCmd ac[96]; int nac; PalItem ac_items[96]; char ac_label[96][150];   /* the agent's own commands or skills, as last asked (roadmap 48b) */
    EngBookmark bms[64]; int nbms; PalItem bm_items[64];   /* bookmarks (roadmap 121), as last asked */
    char nt[3][400]; int nnt; PalItem nt_items[3]; char nt_body[300];   /* project notes (roadmap 118), as the helper last proposed them */
    EngPast *past; int npast; PalItem past_items[100]; char past_label[100][160];   /* your past messages (roadmap 133) */
    EngProc bp[8]; int nbp, bp_n; PalItem bp_items[8]; char bp_desc[8][80];   /* background processes (roadmap 139): as listed; the one shown */
    EngStep *rp; int nrp, rp_i, rp_undo;   /* the replay (roadmap 138): the last turn's steps, the one shown in the document view */
    EngProj ps; PalItem ps_items[8]; char ps_desc[7][200], ps_body[400]; int ps_field;   /* project settings (roadmap 135): as read; the field being set */
    PalItem xr_items[9]; int rt_agent; char rt_body[300];   /* model routing (roadmap 134): the agent being set; the question */   /* the agents to review a turn (roadmap 131) */
    EngModel rsm[40]; int nrsm; PalItem rsm_items[40];   /* models to resend with (roadmap 128) */
    int af_ids[60], naf; PalItem af_items[60]; char af_label[60][220];   /* the threads to wait for (roadmap 127) */
    char *ex_md;   /* a thread's Markdown waiting for its file name (roadmap 126) */
    EngOvRow ov[40]; int nov; PalItem ov_items[40]; char ov_label[40][300], ov_detail[40][200];   /* the changes across projects (roadmap 125), as last asked */
    EngHit sh[30]; int nsh; PalItem sh_items[30]; char sh_label[30][260], sh_detail[30][200], sh_q[200];   /* conversations that say it (roadmap 124), as last asked */
    EngIssue lin[50]; int nlin; PalItem lin_items[50]; char lin_label[50][260], lin_body[400];   /* Linear's issues (roadmap 116), as last asked */
    EngNotify nf; PalItem nf_items[10]; int nf_act[10], nf_testing, nf_tick; char nf_label[10][120], nf_body[500], nf_tok[200];   /* phone notifications (roadmap 115), as last asked */
    EngAuto au[32]; int nau, au_at; PalItem au_items[32], auk_items[3]; char au_right[32][220], au_file[600];   /* the server's scheduled automations (roadmap 114), as last asked */
    EngNext nx[5]; int nnx; PalItem nx_items[5];   /* what to do next (roadmap 111), as last asked */
    EngPr pr[50]; int npr, pr_at, pr_ncom; PalItem pr_items[50]; char pr_label[50][220]; PalItem prk_items[3];   /* other people's pull requests (roadmap 107): the list; the one chosen, its review comments */
    EngTask bt[12]; int nbt; PalItem bt_items[12]; char bt_label[12][260];   /* its background tasks, to stop one (roadmap 56b) */
    EngMcp mf[8]; int nmf, mf_n, mf_what[24], mf_srv[24]; PalItem mf_items[24]; char mf_label[24][200];   /* MCP servers to fix (roadmap 54b): the choices */
    char mf_wait[80], mf_body[1600]; int mf_tick;
    char mdl[8][24], md_label[8][80]; int nmd; PalItem md_items[8];
    EngCompact cmp[8]; char cmp_label[8][90]; int ncmp; PalItem cmp_items[8];   /* where Claude Code compacts (roadmap 86b) */
    EngFallback fb[16]; char fb_label[17][130]; int nfb; PalItem fb_items[17];   /* another model when Claude's fails (roadmap 90b): [0] is None */
    char rv_label[3][300]; PalItem rv_items[3]; int nrv;
    char *goal_ob; PalItem goal_items[4];   /* Codex's own goal: the objective, while its budget is asked; the budgets, or pause/resume/clear (roadmap 77b) */   /* Codex reviews the changes: what it can review (roadmap 75b) */
    EngSkill sks[32]; int nsks; char sk_label[32][300]; PalItem sk_items[32];   /* a Codex thread's skills (roadmap 70b) */
    EngRule rfs[40]; int nrfs; char rf_label[40][520]; PalItem rf_items[40];   /* the rules Claude Code keeps in a file (roadmap 83b) */
    EngSetupItem su[24]; int nsu; char su_label[26][700]; PalItem su_items[26];   /* what Codex found of Claude Code's setup (roadmap 69b) */
    EngModel ml[24]; char ml_label[25][300]; int nml; PalItem ml_items[25];   /* Claude Code's own models to pick (roadmap 68b) */
    char plans[3600]; int plans_ok, plans_asking, plans_tick;   /* how much of each plan is used, in the spending view (roadmap 58b) */
    char to_task[64], to_title[260], to_body[9000]; int to_shown, to_tick, to_seq, to_end; Modal to_modal; EngTaskOut to;   /* a background task's output, shown (roadmap 60b) */   /* the modes to switch to (roadmap 57b) */   /* a sign-in: waiting for its link, then its address pasted back */
    char tx_folder[512], tx_title[400], tx_kind[16], tx_region[16]; PalItem tx_items[8]; int tx_act[8], ntx;   /* trace export: for everything ("") or a project */
    EngTool tl[8]; int ntl, tl_i; PalItem tl_items[8];
    int pl_project, pl_tightening, pl_tick, pl_for, pl_trial_n, pl_brief; char pl_title[200], *pl_orig;   /* (pl_brief: it's the sharpener's brief, roadmap 112; pl_orig: what you typed before it) */   /* the plain-language mode: which one's level is being chosen; a request being tightened (for thread pl_for) */   /* tracing tools to run locally; the one chosen */
    int tv_view, tv_sel, tv_top, tv_failed; EngTvList tv; char tv_agent[32], tv_project[400], tv_day[11];   /* the trace viewer: the turns, what they're filtered by */
    int ask_for, ask_hidden, ask_filling, ask_fi; EngAsk ask; MaForm askf; char ask_val[MA_MAX_FIELDS][256]; Modal ask_modal; TextInput askin;   /* an MCP server's question (roadmap 38b) */
    int asking_tx, tx_nf, tx_fi; const char *tx_label[6], *tx_hint[6]; int tx_secret[6]; char tx_val[6][700]; TextInput txin;   /* ...what it needs, asked in turn */
    EngHandoff *hos; int nhos; PalItem ho_items[64]; char ho_labels[64][120];   /* the handoffs you may read, newest first */
    int decl_thread, decl_entry;   /* the declined request last put back in the message box (roadmap 72b) */
    int rewind_entry, rewinding, rewind_pending, rw_files; Modal rw_modal; char rw_body[2000];
    int undoing; Modal ud_modal;   /* "Undo the last turn?" */
    int loops_view, nlp, lsel, loops_tick, asking_goal; EngLoop *lp; TextInput goalin; char loop_kind[8];   /* loops (work/loop_core, on the server) */
    /* races (work/race_core, on the server): the view, the agents to race, the task, the winner asked about */
    int races_view, nrc, rcsel, atsel, races_tick, race_agents, agsel, asking_task, picking; EngRace *rc; TextInput taskin;
    int race_tick[9]; Modal pk_modal; char pk_body[500];
    int asking_pack; TextInput packin; int pack_asking; Modal pk_ask; char pk_text[1400];   /* a team pack: where (1) or its name (2); then "Add it?" */
    char repos_body[1400], budget_body[300], tests_body[900];   /* a thread's other repositories, for the box that asks which to stop working in (roadmap 101) */
    int asking_note; TextInput notein;   /* a comment (1), a teammate's name (2), the take-over's folder (3), who a handoff is for (4), an agent team's goal (5), Claude Code's sign-in code (6), a model's id (7), where an MCP server's sign-in ended (8) */
    char person_msg[300]; Modal person_modal; int person_shown;
    int si_poll, si_tick, si_shown; EngSignin si; char si_body[3200]; Modal si_modal;   /* signing an agent in on the server (roadmap 52b): its link, its code */
    int asking_mem; TextInput memin;   /* a search of the project's past threads (work/memory_rank, on the server) */
    int yn_on; Modal yn; char yn_title[80], yn_body[700], yn_yes[40], yn_path[64], yn_json[600], yn_done[200];   /* one question, then one call (roadmap 159) */
    EngCheckpoint gcp[64]; PalItem gcp_items[64]; char gcp_labels[64][260]; int ngcp, gcp_loop, card_edit;   /* a goal's checkpoints, to go back to; the backlog card being edited (roadmap 160) */
    char pp_names[64][40]; PalItem pp_items[64]; int npp; char lr_names[16][40]; PalItem lr_items[16]; int nlr;   /* the server's people; local endpoints, to remove */
    EngPlugCmd *pcmd; int npcmd, plug_asking; Modal pg_modal; char pg_q[2400];   /* plugins' commands (on the server), the trust question */
    int asking_flow; TextInput flowin;   /* the commit message for commit + push (+ a pull request): 1 push, 2 pr */
    /* the board (work/board_core, on the server): the cards, the chosen column and card, adding a card, a batch */
    int board_view, nbc, bcol, brow, board_tick, asking_card, asking_batch; EngCard *bc; EngBatch batch; TextInput cardin, batchin;
    int ctx_view; char *ctx_md; TLines clines; int clines_w; TextView cview; const char *doc_title;   /* a document: the context, or the outline */
    Rect r_side, r_conv, r_comp;
};

static int screen_rows_hint(const MainScreen *m);
static void rp_free(MainScreen *m)   /* the replay's steps (roadmap 138) */
{
    for (int i = 0; i < m->nrp && m->rp; i++) { free(m->rp[i].body); free(m->rp[i].result); }
    free(m->rp);
    m->rp = NULL;
    m->nrp = m->rp_i = 0;
}
static void rp_doc(MainScreen *m)   /* its step in the document view: what, where, the diff or the command, what came back */
{
    const EngStep *s = &m->rp[m->rp_i];
    size_t cap = 2000 + (s->body ? strlen(s->body) : 0) + (s->result ? strlen(s->result) : 0);
    char *md = malloc(cap);
    if (!md) return;
    size_t n = (size_t)snprintf(md, cap, "# Replay \xC2\xB7 step %d of %d\n\n**%s %s**%s\n\n", m->rp_i + 1, m->nrp, s->word, s->path, s->subagent ? " (in a subagent)" : "");
    if (s->body && n < cap) n += (size_t)snprintf(md + n, cap - n, "```%s\n%s\n```\n\n", !strcmp(s->lang, "diff") ? "diff" : "", s->body);
    if (s->result && n < cap) n += (size_t)snprintf(md + n, cap - n, "**What came back**\n\n```\n%s\n```\n\n", s->result);
    if (n < cap) snprintf(md + n, cap - n, "*\xE2\x86\x90 \xE2\x86\x92 between the steps \xC2\xB7 Esc back%s*\n", m->rp_undo ? " \xC2\xB7 \"Undo the last turn\" in Ctrl+K puts its files back" : "");
    free(m->ctx_md);
    m->ctx_md = md;
    m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
    m->ctx_view = 1; m->doc_title = "Replay";
}

static void ps_join(const char *lines, char *out, size_t cap)   /* a setting's lines on one line, " ;; " between them (roadmap 135); "none" for none */
{
    size_t n = 0;
    if (!*lines) { snprintf(out, cap, "none"); return; }
    for (const char *p = lines; *p && n + 5 < cap; p++) {
        if (*p == '\n') { if (p[1]) { memcpy(out + n, " ;; ", 4); n += 4; } }
        else if (*p != '\r') out[n++] = *p;
    }
    out[n] = 0;
}

static void ps_split(const char *in, char *out, size_t cap)   /* back to lines: " ;; " (or ";;") a line break; each line trimmed */
{
    size_t n = 0;
    const char *p = in;
    while (*p && n + 2 < cap) {
        while (*p == ' ') p++;
        const char *e = strstr(p, ";;");
        size_t l = e ? (size_t)(e - p) : strlen(p);
        while (l && p[l - 1] == ' ') l--;
        if (l && n) out[n++] = '\n';
        if (l > cap - n - 2) l = cap - n - 2;
        memcpy(out + n, p, l); n += l;
        if (!e) break;
        p = e + 2;
    }
    out[n] = 0;
}

static void say(MainScreen *m, const char *msg) { snprintf(m->status, sizeof m->status, "%.*s", (int)sizeof m->status - 1, msg); m->status_at = time(NULL); }   /* one line */
static void jstr(char *d, size_t cap, const char *v)   /* v as a JSON string, quoted */
{
    size_t k = 0;
    if (cap < 3) { if (cap) d[0] = 0; return; }
    d[k++] = '"';
    for (; v && *v && k + 3 < cap; v++) {
        unsigned char ch = (unsigned char)*v;
        if (ch == '"' || ch == '\\') { d[k++] = '\\'; d[k++] = (char)ch; }
        else if (ch >= 0x20) d[k++] = (char)ch;
    }
    d[k++] = '"';
    d[k] = 0;
}
static void yn_ask(MainScreen *m, const char *title, const char *body, const char *yes, const char *path, const char *json, const char *done)   /* asked; Yes makes the call */
{
    snprintf(m->yn_title, sizeof m->yn_title, "%s", title);
    snprintf(m->yn_body, sizeof m->yn_body, "%s", body);
    snprintf(m->yn_yes, sizeof m->yn_yes, "%s", yes);
    snprintf(m->yn_path, sizeof m->yn_path, "%s", path);
    snprintf(m->yn_json, sizeof m->yn_json, "%s", json);
    snprintf(m->yn_done, sizeof m->yn_done, "%s", done);
    m->yn = (Modal){ m->yn_title, m->yn_body, { m->yn_yes, "Cancel" }, 2, 1 };
    m->yn_on = 1;
}
static void bp_doc(MainScreen *m)   /* a background process in the document view (roadmap 139): its command, how it is, its last 300 lines */
{
    char err[200] = "", *out = NULL;
    int n = m->e->procs(m->e, m->cur, m->bp, 8, m->bp_n, &out, err, sizeof err);
    if (n < 0) { free(out); say(m, err[0] ? err : "Couldn't ask the server."); return; }
    m->nbp = n;
    const EngProc *b = NULL;
    for (int i = 0; i < n; i++) if (m->bp[i].n == m->bp_n) b = &m->bp[i];
    if (!b) { free(out); say(m, "That background process isn't there any more."); return; }
    const char *o = out ? out : "", *tail = o;
    int lines = 0;
    for (const char *q = o + strlen(o); q > o; q--) if (q[-1] == '\n' && q != o + strlen(o) && ++lines >= 300) { tail = q; break; }
    size_t cap = strlen(tail) + 2400;
    char *md = malloc(cap);
    if (md) {
        char how[80];
        if (b->running) snprintf(how, sizeof how, "running, %ds", b->seconds);
        else snprintf(how, sizeof how, "exited (code %d)", b->code);
        snprintf(md, cap, "# Background process\n\n`%s` \xC2\xB7 %s\n\n```\n%s%s```\n\n*s stop \xC2\xB7 r start again \xC2\xB7 a send its output to the agent \xC2\xB7 l look again \xC2\xB7 Esc back*\n",
                 b->command, how, *tail ? tail : "(no output yet)\n", *tail && tail[strlen(tail) - 1] != '\n' ? "\n" : "");
        free(m->ctx_md);
        m->ctx_md = md;
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 1;
        m->ctx_view = 1; m->doc_title = "Background process";
    }
    free(out);
}

static int gate_answer_open(MainScreen *m)   /* the review gate waits for you on this thread: what now? (1 if it asks) */
{
    char st[16], err[200];
    char *f = NULL;
    if (!m->cur || !m->e->review_gate || m->e->review_gate(m->e, m->cur, -1, st, sizeof st, &f, err, sizeof err) < 0 || strcmp(st, "waiting")) { free(f); return 0; }
    int n = 0;
    for (const char *p = f; p && *p; p++) if ((p == f || p[-1] == '\n') && (*p == '-' || *p == '*')) n++;
    free(f);
    static PalItem items[] = { { "Commit anyway", NULL, 1 }, { "Send the findings to the agent", NULL, 2 }, { "Neither: no commit, nothing sent", NULL, 3 } };
    if (n) snprintf(m->pl_title, sizeof m->pl_title, "Review gate: the review found %d problem%s (in the thread). What now?", n, n == 1 ? "" : "s");
    else snprintf(m->pl_title, sizeof m->pl_title, "Review gate: the review found problems, or gave no verdict (in the thread). What now?");
    palette_open(&m->pal, items, 3);
    m->pal.title = m->pl_title;
    m->pal_mode = 14;
    return 1;
}

static const EngThread *find(MainScreen *m, int id) { for (int i = 0; i < m->n; i++) if (m->list[i].id == id) return &m->list[i]; return NULL; }

static void load_list(MainScreen *m)
{
    m->list = m->e->threads(m->e, &m->n);
    if (m->n > 256) m->n = 256;
    int sel = 0;
    for (int i = 0; i < m->n; i++) {
        const EngThread *t = &m->list[i];
        if (t->waiting || t->auto_look) snprintf(m->right[i], sizeof m->right[i], "needs you");   /* (an automation's result worth a look too: roadmap 114) */
        else if (t->lost) snprintf(m->right[i], sizeof m->right[i], "can't resume");   /* (roadmap 43b) */
        else if (t->task_failed) snprintf(m->right[i], sizeof m->right[i], "task failed");   /* (roadmap 44b) */
        else if (t->mcp_trouble) snprintf(m->right[i], sizeof m->right[i], "MCP failed");   /* (roadmap 45b) */
        else if (t->busy) snprintf(m->right[i], sizeof m->right[i], "working");
        else if (t->done == 2) snprintf(m->right[i], sizeof m->right[i], "\xE2\x9C\x97 not done");   /* its checks failed */
        else if (t->done == 1) snprintf(m->right[i], sizeof m->right[i], "\xE2\x9C\x93 %s", t->agent);
        else snprintf(m->right[i], sizeof m->right[i], "%s", t->agent);
        m->li[i] = (ListItem){ t->title[0] ? t->title : "New thread", m->right[i], 0, t->waiting || t->auto_look ? 2 : t->busy ? 1 : t->done == 2 ? 3 : 0 };
        if (t->id == m->cur) sel = i;
    }
    m->lv.items = m->li;
    m->lv.n = m->n;
    m->lv.sel = sel;
    if (!m->cur && m->n) m->cur = m->list[0].id;
}

static void load_thread(MainScreen *m)   /* the conversation and any approval, from the engine */
{
    free(m->md);
    m->md = m->cur ? m->e->markdown(m->e, m->cur) : NULL;
    m->lines_w = 0;   /* re-render on the next draw */
    const EngThread *t = find(m, m->cur);
    int had = m->appr_for == m->cur;
    if (t && t->waiting && m->e->approval(m->e, m->cur, &m->appr)) {
        if (!had) m->appr_hidden = 0;   /* a new question: show it */
        m->appr_for = m->cur;
        m->ask_for = 0;
        static char then[64], pbody[2600];
        if (m->appr.plan && m->appr.codex_plan) {   /* Codex's plan (roadmap 80b): Implement, back to the mode before Plan; keep planning sends what's in the message box */
            snprintf(then, sizeof then, "Implement (%s mode)", m->appr.plan_mode[0] ? m->appr.plan_mode : "on-request");
            snprintf(pbody, sizeof pbody, "%.2000s\n\nTo keep planning instead: Esc, write what you'd change in the message box, then Ctrl+Y and Keep planning.", m->appr.text);
            m->modal = (Modal){ "Codex's plan, for you to approve", pbody, { then, "Keep planning" }, 2, 0 };
        } else if (m->appr.plan) {   /* Claude's plan (roadmap 40b): the plan is in the conversation; keep planning sends what's in the message box */
            const char *pm = m->appr.plan_mode;
            snprintf(then, sizeof then, "Approve, then %s", !strcmp(pm, "acceptEdits") ? "accept edits" : !strcmp(pm, "default") ? "ask first" : !strcmp(pm, "auto") ? "auto mode" : pm);
            snprintf(pbody, sizeof pbody, "%.2000s\n\nTo keep planning instead: Esc, write what you'd change in the message box, then Ctrl+Y and Keep planning.", m->appr.text);
            m->modal = m->appr.no_always ? (Modal){ "Claude's plan, for you to approve", pbody, { "Approve", "Keep planning" }, 2, 0 }
                                         : (Modal){ "Claude's plan, for you to approve", pbody, { "Approve", then, "Keep planning" }, 3, 0 };
        } else if (m->appr.mcp)   /* an MCP server's tool, under Codex (roadmap 79b): "always" is for this thread */
            m->modal = m->appr.no_always ? (Modal){ "Wants to run an MCP tool", m->appr.text, { "Yes", "No" }, 2, 0 }
                                         : (Modal){ "Wants to run an MCP tool", m->appr.text, { "Yes", "For this thread", "No" }, 3, 0 };
        else
        m->modal = m->appr.no_always ? (Modal){ "Needs your approval", m->appr.text, { "Yes", "No" }, 2, 0 }   /* (no "always" offered) */
                                     : (Modal){ "Needs your approval", m->appr.text, { "Yes", "Always", "No" }, 3, 0 };
    } else {
        m->appr_for = 0;
        int had_ask = m->ask_for == m->cur;
        if (t && t->waiting && m->e->ask && m->e->ask(m->e, m->cur, &m->ask)) {   /* a question: an MCP server's, or Claude's (roadmap 39b) */
            if (!had_ask) { m->ask_hidden = m->ask_filling = 0; mcp_ask_parse(m->ask.url_mode ? NULL : m->ask.schema, m->ask.order[0] ? m->ask.order : NULL, &m->askf); }
            m->ask_for = m->cur;
            static char title[120], body[3200];
            if (m->ask.codex) snprintf(title, sizeof title, "Codex asks you");
            else if (m->ask.claude) snprintf(title, sizeof title, "Claude asks you");
            else snprintf(title, sizeof title, "%s asks you", m->ask.server);
            if (m->ask.url_mode) snprintf(body, sizeof body, "%s\n\nOpen this link yourself (c3 doesn't open it):\n%s", m->ask.message, m->ask.url);
            else snprintf(body, sizeof body, "%s%s", m->ask.message, m->askf.can_accept ? "" : "\n\nIt asks for something c3 can't show: decline or cancel.");
            m->ask_modal = m->ask.url_mode ? (Modal){ title, body, { "I've done it", "Decline", "Cancel" }, 3, 0 }
                         : m->askf.can_accept ? (Modal){ title, body, { "Fill it in", "Decline", "Cancel" }, 3, 0 } : (Modal){ title, body, { "Decline", "Cancel" }, 2, 0 };
        } else m->ask_for = 0;
    }
}

static void ask_field_start(MainScreen *m)   /* the next field, with what it had (or its default) */
{
    const MaField *x = &m->askf.f[m->ask_fi];
    input_set(&m->askin, m->ask_val[m->ask_fi][0] ? m->ask_val[m->ask_fi] : x->type == MA_CHOICE || x->type == MA_MULTI ? "" : x->def);
}

/* several of a list, as typed: "1, 3" (the choices by number), and any words that aren't numbers, as your own answer;
 * into one per line, as work/mcp_ask reads them */
static void multi_from_typed(const MaField *x, char *v, size_t cap)
{
    char out[1024] = "", own[512] = "", tok[256];
    size_t lo = 0, lw = 0;
    for (const char *p = v; *p; ) {
        size_t n = strcspn(p, ",");
        const char *a = p;
        while (n && isspace((unsigned char)*a)) { a++; n--; }
        while (n && isspace((unsigned char)a[n - 1])) n--;
        snprintf(tok, sizeof tok, "%.*s", (int)(n < sizeof tok ? n : sizeof tok - 1), a);
        p += strcspn(p, ",");
        if (*p) p++;
        if (!tok[0]) continue;
        int k = atoi(tok);
        if (strspn(tok, "0123456789") == strlen(tok) && k >= 1 && k <= x->nopts) lo += (size_t)snprintf(out + lo, sizeof out - lo, "%s%s", lo ? "\n" : "", x->opt[k - 1]);
        else lw += (size_t)snprintf(own + lw, sizeof own - lw, "%s%s", lw ? ", " : "", tok);
        if (lo >= sizeof out) lo = sizeof out - 1;   /* (full: the rest left out) */
        if (lw >= sizeof own) lw = sizeof own - 1;
    }
    if (own[0]) snprintf(out + lo, sizeof out - lo, "%s%s", lo ? "\n" : "", own);
    snprintf(v, cap, "%s", out);
}

static void ask_send(MainScreen *m, const char *action)
{
    char err[300] = "", *content = NULL;
    if (!strcmp(action, "accept") && !m->ask.url_mode) {
        const char *vals[MA_MAX_FIELDS];
        for (int i = 0; i < m->askf.n; i++) {   /* a choice by its number, or yes or no by y and n */
            const MaField *x = &m->askf.f[i];
            int k = atoi(m->ask_val[i]);
            if (x->type == MA_CHOICE && k >= 1 && k <= x->nopts && strspn(m->ask_val[i], "0123456789") == strlen(m->ask_val[i])) snprintf(m->ask_val[i], sizeof m->ask_val[i], "%s", x->opt[k - 1]);
            else if (x->type == MA_MULTI && !strchr(m->ask_val[i], '\n')) multi_from_typed(x, m->ask_val[i], sizeof m->ask_val[i]);   /* (once: a second Send has them already) */
            vals[i] = m->ask_val[i];
        }
        int bad = mcp_ask_check(&m->askf, vals, err, sizeof err);
        if (bad >= 0) { say(m, err); m->ask_filling = 1; m->ask_fi = bad; ask_field_start(m); return; }   /* back to it */
        content = mcp_ask_content(&m->askf, vals);
    }
    if (m->e->ask_answer(m->e, m->cur, action, content, err, sizeof err)) say(m, !strcmp(action, "accept") ? (m->ask.codex ? "Sent to Codex." : m->ask.claude ? "Sent to Claude." : "Sent to the MCP server.") : !strcmp(action, "decline") ? "Declined." : "Dismissed.");
    else say(m, err[0] ? err : "Couldn't answer.");
    free(content);
    m->ask_for = 0;
    m->ask_filling = 0;
    memset(m->ask_val, 0, sizeof m->ask_val);
}

static const RfFinding *picked(const MainScreen *m) { return m->rf_sel >= 0 && m->rf_sel < m->rf.n ? &m->rf.f[m->rf_sel] : NULL; }

static void wrapped_add(TLines *ls, const char *text, Style st)   /* at 72 columns, by words (the view doesn't wrap) */
{
    while (*text) {
        size_t n = strcspn(text, "\n"), take = n;
        if (take > 72) { take = 72; while (take > 20 && text[take] != ' ') take--; if (take == 20) take = 72; while (take && ((unsigned char)text[take] & 0xC0) == 0x80) take--; }
        tline_add(tlines_new_line(ls), text, take, st);
        text += take;
        if (*text == ' ' || *text == '\n') text++;
    }
}

static void finding_add(MainScreen *m, const RfFinding *f)   /* the picked finding, said */
{
    char where[700];
    if (f->line) snprintf(where, sizeof where, "%s:%d \xC2\xB7 %s, %s \xC2\xB7 %s", f->file, f->line, rf_severity_name(f->severity), rf_category_name(f->category), rf_state_name(f->state));
    else snprintf(where, sizeof where, "%s \xC2\xB7 %s, %s \xC2\xB7 %s", f->file, rf_severity_name(f->severity), rf_category_name(f->category), rf_state_name(f->state));
    wrapped_add(&m->dlines, f->title, m->th->heading);
    tlines_add_text(&m->dlines, where, m->th->dim);
    wrapped_add(&m->dlines, f->explanation, m->th->text);
    if (f->replacement) {
        tlines_add_text(&m->dlines, *f->replacement ? "Suggested replacement:" : "Suggested: delete these lines.", m->th->dim);
        if (*f->replacement) tlines_add_text(&m->dlines, f->replacement, m->th->code);
    }
    tlines_add_text(&m->dlines, "d dismiss \xC2\xB7 s resolve \xC2\xB7 o reopen", m->th->dim);
}

static void diff_load(MainScreen *m)   /* the selected file's diff, coloured line by line */
{
    free(m->diff);
    m->diff = NULL;
    tlines_clear(&m->dlines);
    m->dview.top = 0;
    m->dview.follow = 0;
    const RfFinding *pick = picked(m);
    int here = pick && m->nchg > 0 && m->rlv.sel < m->nchg && !strcmp(pick->file, m->chg[m->rlv.sel].path);
    if (pick && !here) {
        finding_add(m, pick);
        tlines_add_text(&m->dlines, "This file has no uncommitted changes.", m->th->dim);
        return;
    }
    if (m->nchg <= 0 || m->rlv.sel >= m->nchg) return;
    m->diff = m->e->diff(m->e, m->cur, m->chg[m->rlv.sel].path);
    int at = here ? rf_diff_row(m->diff, pick->line) : -1, row = 0, hunk = -1;   /* rows from the first "@@" */
    if (here && at < 0) finding_add(m, pick);
    for (const char *p = m->diff ? m->diff : ""; *p; ) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        Style st = m->th->text;
        if (n >= 3 && (!strncmp(p, "+++", 3) || !strncmp(p, "---", 3))) st = m->th->dim;
        else if (n && p[0] == '+') st = m->th->ok;
        else if (n && p[0] == '-') st = m->th->err;
        else if (n >= 2 && !strncmp(p, "@@", 2)) st = m->th->accent;
        else if (n >= 5 && (!strncmp(p, "diff ", 5) || !strncmp(p, "index", 5) || !strncmp(p, "new f", 5))) st = m->th->dim;
        if (hunk < 0 && n >= 2 && !strncmp(p, "@@", 2)) hunk = row;
        int lit = at >= 0 && (hunk >= 0 ? row - hunk == at : !strstr(m->diff, "@@") && row == at);
        if (lit) { st.bg = m->th->sel.bg; m->dview.top = m->dlines.n > 5 ? m->dlines.n - 5 : 0; }
        tline_add(tlines_new_line(&m->dlines), p, n, st);
        if (lit) finding_add(m, pick);
        row++;
        if (!nl) break;
        p = nl + 1;
    }
}

static int findings_load(MainScreen *m)
{
    char err[200] = "";
    rf_free(&m->rf);
    int n = m->e->findings && m->cur ? m->e->findings(m->e, m->cur, -1, NULL, &m->rf, err, sizeof err) : -1;
    if (m->rf_sel >= m->rf.n) m->rf_sel = -1;
    return n;
}

static void review_load(MainScreen *m)   /* the folder's changes, from the engine */
{
    if (m->rf_sel >= 0) findings_load(m);
    free(m->chg);
    m->chg = NULL;
    m->nchg = m->cur ? m->e->changes(m->e, m->cur, &m->chg) : -1;
    int n = m->nchg > 256 ? 256 : m->nchg;
    for (int i = 0; i < n; i++) {
        const EngChange *c = &m->chg[i];
        if (c->binary) snprintf(m->rright[i], sizeof m->rright[i], "binary");
        else if (c->untracked) snprintf(m->rright[i], sizeof m->rright[i], "new +%d", c->add);
        else snprintf(m->rright[i], sizeof m->rright[i], "+%d \xE2\x88\x92%d", c->add, c->del);
        m->rli[i] = (ListItem){ c->path, m->rright[i], 0, c->untracked ? 1 : 0 };
    }
    m->rlv.items = m->rli;
    m->rlv.n = n > 0 ? n : 0;
    if (m->rlv.sel >= m->rlv.n) m->rlv.sel = m->rlv.n ? m->rlv.n - 1 : 0;
    diff_load(m);
}

static void findings_list(MainScreen *m)   /* by severity, as filtered; the last item changes the filter */
{
    static const char *const names[RF_EVERY + 1] = { "Show: critical only", "Show: critical and major", "Show: without trivial", "Show: all open", "Show: settled too" };
    if (!m->cur || !m->e->findings) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); return; }
    if (findings_load(m) <= 0) { say(m, "No findings here: ask for a review first."); return; }
    int k = 0;
    for (int i = 0; i < m->rf.n && i < RF_MAX; i++) {
        const RfFinding *f = &m->rf.f[i];
        if (!rf_shows(f, m->rf_sev)) continue;
        snprintf(m->fnd_label[k], sizeof m->fnd_label[k], "%s: %.130s", rf_severity_name(f->severity), f->title);
        snprintf(m->fnd_detail[k], sizeof m->fnd_detail[k], "%.150s:%d \xC2\xB7 %s", f->file, f->line, rf_state_name(f->state));
        m->fnd_items[k] = (PalItem){ m->fnd_label[k], m->fnd_detail[k], i + 1 };
        k++;
    }
    m->fnd_items[k++] = (PalItem){ names[m->rf_sev], "choose to change", RF_MAX + 1 };
    palette_open(&m->pal, m->fnd_items, k);
    m->pal.title = "Review findings";
    m->pal_mode = 70;
}

static void finding_show(MainScreen *m, int i)   /* its file, its line */
{
    m->rf_sel = i;
    m->review = 1;
    m->explaining = 0;
    m->rlv.sel = 0;
    review_load(m);
    const RfFinding *f = picked(m);
    for (int k = 0; f && k < m->nchg && k < m->rlv.n; k++)
        if (!strcmp(f->file, m->chg[k].path)) { m->rlv.sel = k; break; }
    diff_load(m);
}

static void open_thread(MainScreen *m, int id)
{
    if (id == m->cur && m->md) return;
    m->rf_sel = -1;
    m->cur = id;
    m->view.follow = 1;
    m->appr_for = 0;
    load_list(m);
    load_thread(m);
    if (m->review) review_load(m);
}

MainScreen *ms_new(Engine *e, const Theme *th, const char *folder)
{
    MainScreen *m = calloc(1, sizeof *m);
    m->e = e;
    m->th = th;
    snprintf(m->folder_default, sizeof m->folder_default, "%s", folder ? folder : ".");
    m->focus = F_COMPOSER;
    m->sidebar = 1;
    m->rf_sel = -1;
    m->rf_sev = RF_TRIVIAL;
    m->race_tick[0] = m->race_tick[1] = 1;   /* Claude and Codex, as the desktop starts */
    m->view.lines = &m->lines;
    m->view.follow = 1;
    for (int i = 0; i < 9; i++) m->agent_items[i] = (PalItem){ k_agents[i], NULL, i + 1 };
    keymap_defaults(&m->km);
    load_list(m);
    load_thread(m);
    char n[400];
    if (e->notice && e->notice(e, n, sizeof n)) say(m, n);   /* the agent's sign-in, if it ends soon (roadmap 32) */
    return m;
}

void ms_free(MainScreen *m)
{
    if (!m) return;
    free(m->md);
    rf_free(&m->rf);
    tlines_clear(&m->lines);
    input_free(&m->in);
    input_free(&m->folder);
    input_free(&m->pal.q);
    input_free(&m->commitmsg);
    free(m->chg);
    free(m->diff);
    tlines_clear(&m->dlines);
    tlines_clear(&m->elines);
    free(m->explain_md);
    free(m->reqs);
    free(m->hos);
    free(m->tm.plan);
    free(m->tm.graph);
    free(m->lp);
    free(m->rc);
    free(m->bc);
    free(m->pcmd);
    input_free(&m->goalin);
    input_free(&m->txin);
    free(m->tv.t);
    input_free(&m->taskin);
    input_free(&m->cardin);
    input_free(&m->memin);
    input_free(&m->notein);
    input_free(&m->packin);
    input_free(&m->flowin);
    input_free(&m->batchin);
    free(m->ctx_md);
    tlines_clear(&m->clines);
    free(m);
}

int ms_current(const MainScreen *m) { return m->cur; }
Keymap *ms_keymap(MainScreen *m) { return &m->km; }
void ms_notice(MainScreen *m, const char *msg) { say(m, msg); }

static void open_commands(MainScreen *m)   /* the palette, with today's keys beside each command */
{
    for (int i = 0; i < NCMDS; i++) m->cmds[i] = (PalItem){ k_cmd_defs[i].label, k_cmd_defs[i].action >= 0 ? keymap_label(&m->km, k_cmd_defs[i].action) : NULL, k_cmd_defs[i].cmd };
    int n = NCMDS;
    _Static_assert(NCMDS + 3 + 40 <= (int)(sizeof m->cmds / sizeof m->cmds[0]), "room for every command, three suggestions and 40 plugin commands");
    free(m->pcmd);   /* the plugins' commands, as the server has them now */
    m->pcmd = NULL;
    m->npcmd = m->e->plugins ? m->e->plugins(m->e, &m->pcmd, NULL, 0) : 0;
    if (m->npcmd > 40) m->npcmd = 40;
    for (int i = 0; i < m->npcmd; i++) m->cmds[n++] = (PalItem){ m->pcmd[i].title, m->pcmd[i].plugin, C_PLUGIN + i };
    const EngThread *t = find(m, m->cur);
    if (t) {   /* safe first tasks for this kind of project (work/onboarding) */
        const char *tasks[3];
        starter_tasks(t->kind, tasks);
        for (int i = 0; i < 3; i++) { snprintf(m->sugg[i], sizeof m->sugg[i], "Suggested: %s", tasks[i]); m->cmds[n++] = (PalItem){ m->sugg[i], NULL, C_SUGGEST + i }; }
    }
    m->ncmds = n;
    palette_open(&m->pal, m->cmds, n);
    m->pal_mode = 0;
}

static void json_esc(const char *in, char *out, size_t cap)   /* a string's inside, for a JSON string: quotes, backslashes and control characters escaped */
{
    size_t k = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && k + 7 < cap; p++) {
        if (*p == '"' || *p == '\\') { out[k++] = '\\'; out[k++] = (char)*p; }
        else if (*p < 0x20) k += (size_t)snprintf(out + k, cap - k, "\\u%04x", *p);
        else out[k++] = (char)*p;
    }
    out[k] = 0;
}

static void nf_open(MainScreen *m)   /* phone notifications (roadmap 115): how they're sent, when, a test */
{
    const EngNotify *n = &m->nf;
    int k = 0;
    int on = strcmp(n->service, "off") != 0;
    snprintf(m->nf_label[k], sizeof m->nf_label[k], "Send through ntfy\xE2\x80\xA6"); m->nf_items[k] = (PalItem){ m->nf_label[k], !strcmp(n->service, "ntfy") ? n->ntfy : "a topic's address", k + 1 }; m->nf_act[k++] = 1;
    snprintf(m->nf_label[k], sizeof m->nf_label[k], "Send through Telegram\xE2\x80\xA6"); m->nf_items[k] = (PalItem){ m->nf_label[k], !strcmp(n->service, "telegram") ? "now" : "a bot's token and a chat's id", k + 1 }; m->nf_act[k++] = 2;
    if (on) { snprintf(m->nf_label[k], sizeof m->nf_label[k], "Turn them off"); m->nf_items[k] = (PalItem){ m->nf_label[k], NULL, k + 1 }; m->nf_act[k++] = 3; }
    snprintf(m->nf_label[k], sizeof m->nf_label[k], "When a thread needs you: %s", n->needs ? "on" : "off"); m->nf_items[k] = (PalItem){ m->nf_label[k], NULL, k + 1 }; m->nf_act[k++] = 4;
    snprintf(m->nf_label[k], sizeof m->nf_label[k], "When a turn finishes: %s", n->finished ? "on" : "off"); m->nf_items[k] = (PalItem){ m->nf_label[k], NULL, k + 1 }; m->nf_act[k++] = 5;
    snprintf(m->nf_label[k], sizeof m->nf_label[k], "When a turn fails: %s", n->failed ? "on" : "off"); m->nf_items[k] = (PalItem){ m->nf_label[k], NULL, k + 1 }; m->nf_act[k++] = 6;
    snprintf(m->nf_label[k], sizeof m->nf_label[k], "When an automation has something to say: %s", n->autos ? "on" : "off"); m->nf_items[k] = (PalItem){ m->nf_label[k], NULL, k + 1 }; m->nf_act[k++] = 7;
    snprintf(m->nf_label[k], sizeof m->nf_label[k], "Quiet hours\xE2\x80\xA6"); m->nf_items[k] = (PalItem){ m->nf_label[k], n->quiet[0] ? n->quiet : "none: held, then one digest", k + 1 }; m->nf_act[k++] = 9;
    snprintf(m->nf_label[k], sizeof m->nf_label[k], "In quiet hours, a thread that needs you: %s", n->quiet_urgent ? "still sent" : "held too"); m->nf_items[k] = (PalItem){ m->nf_label[k], NULL, k + 1 }; m->nf_act[k++] = 10;
    if (on) { snprintf(m->nf_label[k], sizeof m->nf_label[k], "Send a test push"); m->nf_items[k] = (PalItem){ m->nf_label[k], n->test_said[0] ? n->test_said : NULL, k + 1 }; m->nf_act[k++] = 8; }
    palette_open(&m->pal, m->nf_items, k);
    m->pal.title = !strcmp(n->service, "ntfy") ? "Phone notifications: through ntfy" : !strcmp(n->service, "telegram") ? "Phone notifications: through Telegram" : "Phone notifications: off";
    m->pal_mode = 48;
}

static const char *k_agents_lc[] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };

static void palette_intent(MainScreen *m)   /* the query as a request: pinned first, if it's one c3 tui can do exactly */
{
    const char *q = m->pal.q.buf ? m->pal.q.buf : "";
    int kind = strchr(q, ' ') ? intent_parse(q, k_agents_lc, 9, NULL, 0, &m->intent) : IN_NONE;
    int ok = kind == IN_NEW_THREAD || kind == IN_REVIEW || kind == IN_OUTLINE || kind == IN_CONTEXT || kind == IN_REWIND || kind == IN_STOP || kind == IN_COMMIT;
    size_t ql = strlen(q);
    for (int i = 0; ok && i < m->ncmds; i++)   /* a command's own name, typed: that command, not a request ("stop a background task" isn't "stop") */
        if (m->cmds[i].label && strlen(m->cmds[i].label) >= ql && !strncasecmp(m->cmds[i].label, q, ql)) ok = 0;
    int n = m->ncmds;
    if (ok && n < (int)(sizeof m->cmds / sizeof m->cmds[0])) {
        snprintf(m->intent_label, sizeof m->intent_label, "\xE2\x86\x92 %s", m->intent.preview);
        m->cmds[n++] = (PalItem){ m->intent_label, "Enter does it", C_INTENT };
    }
    m->pal.pin_id = ok ? C_INTENT : 0;
    palette_set_items(&m->pal, m->cmds, n);
}

static void rw_ask(MainScreen *m)   /* "Rewind to before...?": with which files go back, as the server says (roadmap 71b: Claude Code's own checkpoints, where there's no git) */
{
    char w[1500] = "";
    m->rw_files = 0;
    if (!m->e->rewind_files || !m->e->rewind_files(m->e, m->cur, m->reqs[m->rewind_entry].entry, w, sizeof w, &m->rw_files))
        snprintf(w, sizeof w, "The files go back to how they were then, where there's a checkpoint.");
    snprintf(m->rw_body, sizeof m->rw_body, "Rewind to before \xE2\x80\x9C%.200s\xE2\x80\x9D? %s A new thread starts "
             "from there, with that request in the message box to change and send again. This thread stays as it is.", m->reqs[m->rewind_entry].text, w);
    m->rw_modal = (Modal){ "Rewind", m->rw_body, { "Rewind", "Cancel" }, 2, 1 };
    m->rewinding = 1;
}

static void do_rewind(MainScreen *m)
{
    int nid = 0;
    char request[2000] = "", err[200] = "";
    if (m->e->rewind(m->e, m->cur, m->reqs[m->rewind_entry].entry, m->rw_files, &nid, request, sizeof request, err, sizeof err)) {
        open_thread(m, nid);
        input_set(&m->in, request);
        m->focus = F_COMPOSER;
        say(m, "Rewound: change the request, or send it as it is.");
    } else say(m, err[0] ? err : "Couldn't rewind.");
}

int ms_tick(MainScreen *m)
{
    if (m->rewind_pending) { m->rewind_pending = 0; do_rewind(m); return 1; }   /* the screen already says "Rewinding..." */
    if (m->mf_wait[0] && m->asking_note != 8 && ++m->mf_tick % 4 == 0 && m->e->mcp_list) {   /* an MCP server's sign-in: its link, then its address asked for (roadmap 54b) */
        char err[300];
        EngMcp mf[8];
        int n = m->e->mcp_list(m->e, m->cur, mf, 8, NULL, err, sizeof err);
        int found = 0;
        for (int i = 0; i < n; i++) if (!strcmp(mf[i].name, m->mf_wait)) {
            found = 1;
            if (mf[i].link[0]) {
                snprintf(m->mf_body, sizeof m->mf_body, "Open this link (or the MCP server on the remote page, where it can be clicked), sign in; when your browser ends on a page that doesn't load, paste that page's address below:\n%s\n", mf[i].link);
                input_set(&m->notein, "");
                m->asking_note = 8;
                return 1;
            }
        }
        if (n >= 0 && !found) m->mf_wait[0] = 0;   /* (fixed, or gone) */
        if (m->mf_tick > 120) m->mf_wait[0] = 0;
    }
    if (m->spending && m->plans_asking && ++m->plans_tick % 4 == 0 && m->e->plans) {   /* the plans, once the agents answer (roadmap 58b) */
        m->plans_ok = m->e->plans(m->e, m->plans, sizeof m->plans, &m->plans_asking);
        if (!m->plans_asking || m->plans_tick > 160) { m->plans_asking = 0; return 1; }
    }
    if (m->to_shown && ++m->to_tick % 4 == 0 && m->e->task_output_get) {   /* a background task's output, shown: its latest; asked again while it runs (roadmap 60b) */
        char err[300];
        int changed = 0;
        if (m->e->task_output_get(m->e, m->cur, &m->to, err, sizeof err) && !strcmp(m->to.task, m->to_task) && m->to.seq != m->to_seq) {
            m->to_seq = m->to.seq;
            size_t k = 0;
            if (m->to.ok && m->to.truncated) k += (size_t)snprintf(m->to_body, sizeof m->to_body, "(The end of it: the last 8 KB of %lld KB.)\n", (m->to.total + 1023) / 1024);
            snprintf(m->to_body + k, sizeof m->to_body - k, "%s%s", m->to.ok ? "" : "Claude Code couldn't show it: ", m->to.ok && !m->to.text[0] ? "(Nothing yet.)" : m->to.text);
            size_t L = strlen(m->to_body);
            while (L && m->to_body[L - 1] == '\n') m->to_body[--L] = 0;
            int nl = 0;   /* its last 12 lines: the box fits the screen */
            for (size_t i = L; i > 0; i--) if (m->to_body[i - 1] == '\n' && ++nl == 12) { memmove(m->to_body, m->to_body + i, L - i + 1); break; }
            changed = 1;
        }
        if (!m->to.running && m->to_end < 2) { if (!m->to_end) { size_t L = strlen(m->to_title); snprintf(m->to_title + L, sizeof m->to_title - L, " (ended)"); } m->to_end++; if (m->to_end == 2) m->e->task_output(m->e, m->cur, m->to_task, err, sizeof err); }   /* once more, for its last words */
        else if (m->to.running && m->to_tick % 12 == 0) m->e->task_output(m->e, m->cur, m->to_task, err, sizeof err);
        if (changed) return 1;
    }
    if (m->si_poll && ++m->si_tick % 4 == 0 && m->e->signin) {   /* a sign-in under way (roadmap 52b): where it's at */
        char err[300];
        EngSignin si;
        if (!m->e->signin(m->e, NULL, NULL, &si, err, sizeof err)) return 0;
        const char *who = !strcmp(si.agent, "codex") ? "Codex" : "Claude Code";
        if (!strcmp(si.state, "done") || !strcmp(si.state, "failed") || !strcmp(si.state, "none")) {
            m->si_poll = 0; m->si_shown = 0;
            if (m->asking_note == 6) m->asking_note = 0;
            say(m, si.words[0] ? si.words : "The sign-in ended.");
            m->si = si;
            return 1;
        }
        if (!strcmp(si.state, "waiting") && strcmp(si.url, m->si.url)) {   /* its link (and code): once */
            m->si = si;
            if (si.needs_code) {
                snprintf(m->si_body, sizeof m->si_body, "Open this link (or Sign in on the remote page, where it can be clicked), sign in, then paste the code it shows below:\n%s\n", si.url);
                input_set(&m->notein, "");
                m->asking_note = 6;
            } else {
                snprintf(m->si_body, sizeof m->si_body, "Open %s (or see Sign in on the remote page) and type this code: %s\nc3code waits for it to finish.", si.url, si.code);
                m->si_modal = (Modal){ !strcmp(si.agent, "codex") ? "Sign in to Codex" : "Sign in to Claude Code", m->si_body, { "OK" }, 1, 0 };
                m->si_shown = 1;
            }
            (void)who;
            return 1;
        }
    }
    if (m->loops_view && ++m->loops_tick % 4 == 0 && m->e->loops) {   /* the loops move on: look again */
        free(m->lp);
        m->lp = NULL;
        m->nlp = m->e->loops(m->e, &m->lp);
        if (m->lsel >= m->nlp) m->lsel = m->nlp ? m->nlp - 1 : 0;
        return 1;
    }
    if (m->nf_testing && ++m->nf_tick % 4 == 0) {   /* a test push (roadmap 115): how it went? */
        char e2[200] = "";
        EngNotify n;
        if (!m->e->notify(m->e, NULL, &n, e2, sizeof e2)) { m->nf_testing = 0; say(m, e2[0] ? e2 : "Couldn't ask the server."); return 1; }
        if (strcmp(n.test_state, "sending")) {
            char w[400];
            m->nf_testing = 0;
            m->nf = n;
            if (!strcmp(n.test_state, "sent")) snprintf(w, sizeof w, "Sent: it should be on your phone now.");
            else snprintf(w, sizeof w, "It didn't go: %.300s", n.test_said);
            say(m, w);
            return 1;
        }
    }
    if (m->pl_tightening && ++m->pl_tick % 4 == 0) {   /* the request being tightened: back yet? */
        char *tx = NULL;
        int st = m->pl_brief ? m->e->sharpened(m->e, m->pl_for, &tx) : m->e->plain_tightened(m->e, m->pl_for, &tx);
        if (st != 1) {
            m->pl_tightening = 0;
            if (st == 2 && tx && m->cur == m->pl_for) { input_set(&m->in, tx); say(m, m->pl_brief ? "Sharpened: check it, then send (Ctrl+K > Restore my original prompt to undo)." : "Tightened to plain language: check it, then send."); }
            else if (m->pl_brief) say(m, st == 2 ? "Sharpened (it's in that thread's box)." : "Couldn't sharpen it; your text is unchanged.");
            else say(m, st == 2 ? "Tightened (it's in that thread's box)." : "Couldn't tighten it; your text is unchanged.");
            free(tx);
            return 1;
        }
    }
    if (m->board_view && ++m->board_tick % 4 == 0) { board_reload(m); return 1; }
    if (m->team_view && ++m->team_tick % 4 == 0) { int top = m->cview.top; team_reload(m); m->cview.top = top; return 1; }   /* the tasks move on: look again */   /* the cards move on: look again */
    if (m->races_view && ++m->races_tick % 4 == 0 && m->e->races) {   /* the attempts move on: look again */
        int keep = m->nrc && m->rcsel < m->nrc ? m->rc[m->rcsel].id : 0;
        free(m->rc);
        m->rc = NULL;
        m->nrc = m->e->races(m->e, &m->rc);
        m->rcsel = 0;
        for (int i = 0; i < m->nrc; i++) if (m->rc[i].id == keep) m->rcsel = i;   /* the same race stays chosen */
        return 1;
    }
    int tid = 0, f = m->e->poll(m->e, &tid);
    if (!f) { if (m->status[0] && time(NULL) - m->status_at >= 5) { m->status[0] = 0; return 1; } return 0; }   /* the status message goes after a while (at the first tick past it: one that came late never left it up) */
    if (f & ENG_CHANGED_LIST) {
        load_list(m);
        const EngThread *dt = find(m, m->cur);   /* a request the model declined (roadmap 72b): back in the message box, once, if it's empty */
        if (dt && dt->declined_entry && (m->decl_thread != m->cur || m->decl_entry != dt->declined_entry)) {
            m->decl_thread = m->cur;
            m->decl_entry = dt->declined_entry;
            if (!m->in.len) { input_set(&m->in, dt->declined); say(m, "The model declined it: your request is back in the message box, to change and send again."); }
        }
    }
    if ((f & ENG_CHANGED_THREAD) && (tid == m->cur || tid <= 0)) { load_thread(m); if (m->review) review_load(m); }
    else if (f & ENG_CHANGED_LIST) { const EngThread *t = find(m, m->cur); if (t && t->waiting && m->appr_for != m->cur) load_thread(m); }
    return 1;
}

static void step_thread(MainScreen *m, int dir)
{
    if (!m->n) return;
    int i = m->lv.sel + dir;
    if (i < 0) i = 0;
    if (i >= m->n) i = m->n - 1;
    open_thread(m, m->list[i].id);
}

static void next_waiting(MainScreen *m)
{
    for (int k = 1; k <= m->n; k++) {
        int i = (m->lv.sel + k) % m->n;
        if (m->list[i].waiting || m->list[i].lost || m->list[i].task_failed || m->list[i].mcp_trouble) { open_thread(m, m->list[i].id); return; }   /* (a session that can't be resumed needs you too: roadmap 43b) */
    }
    char n[400];
    say(m, m->e->notice && m->e->notice(m->e, n, sizeof n) ? n : "Nothing needs you right now.");   /* (no thread does, but the sign-in might) */
}

static void team_reload(MainScreen *m)   /* the team as it stands, as a document: the plan (or the planner at work), the graph */
{
    free(m->tm.plan);
    free(m->tm.graph);
    memset(&m->tm, 0, sizeof m->tm);
    if (!m->e->team || !m->e->team(m->e, &m->tm)) return;
    size_t cap = 2000 + (m->tm.plan ? strlen(m->tm.plan) : 0) + (m->tm.graph ? strlen(m->tm.graph) : 0);
    char *md = malloc(cap);
    size_t L = (size_t)snprintf(md, cap, "**Goal:** %s\n\n", m->tm.goal[0] ? m->tm.goal : "(none yet)");
    if (m->tm.has_plan && m->tm.planning) L += (size_t)snprintf(md + L, cap - L, "## Planning\xE2\x80\xA6\n\nAn agent is splitting the goal into tasks. The plan shows here when it's ready.\n\n");
    else if (m->tm.has_plan) {
        L += (size_t)snprintf(md + L, cap - L, "## The plan\n\n");
        if (m->tm.err[0]) L += (size_t)snprintf(md + L, cap - L, "**It needs a fix:** %s\n\n", m->tm.err);
        L += (size_t)snprintf(md + L, cap - L, "```text\n%s\n```\n\n", m->tm.plan ? m->tm.plan : "");
    }
    if (m->tm.has_team)
        snprintf(md + L, cap - L, "## The team: %s\n\nOn branch `%s`.\n\n```text\n%s```\n\n%s\n", m->tm.active ? (m->tm.held ? "held" : "running") : "finished", m->tm.branch,
                 m->tm.graph ? m->tm.graph : "", m->tm.note);
    free(m->ctx_md);
    m->ctx_md = md;
    m->clines_w = 0;
}

static const char *team_keys(const MainScreen *m)
{
    if (m->tm.has_team && m->tm.active) return m->tm.held ? "r resume \xC2\xB7 m merge what landed \xC2\xB7 Esc back" : "s stop starting new tasks \xC2\xB7 Esc back";
    if (m->tm.has_plan && !m->tm.planning) return "s start it \xC2\xB7 x discard it \xC2\xB7 Esc back";
    return m->tm.has_team ? "x clear it \xC2\xB7 Esc back" : "Esc back";
}

static void team_open(MainScreen *m)
{
    team_reload(m);
    m->cview.top = 0;
    m->cview.follow = 0;
    m->team_view = m->ctx_view = 1;
    m->doc_title = "Agent team";
}

/* ---- trace export (work/trace_export on the server, roadmap 22b): where traces go, for everything or a project ---- */
enum { TXA_LANGFUSE = 1, TXA_LANGSMITH, TXA_COLLECTOR, TXA_OFF, TXA_TEST, TXA_PROJECT, TXA_INHERIT };
static void tx_open(MainScreen *m)
{
    EngTraceExport x;
    if (!m->e->trace_export_get || !m->e->trace_export_get(m->e, m->tx_folder[0] ? m->tx_folder : NULL, &x)) { say(m, m->e->trace_export_get ? "Only the server's owner can set where traces go." : "Trace export needs c3code-server."); return; }
    const char *proj = m->tx_folder[0] ? strrchr(m->tx_folder, '/') : NULL;
    snprintf(m->tx_title, sizeof m->tx_title, "%s%s%s: %s%s%s", proj ? "This project (" : "Traces", proj ? proj + 1 : "", proj ? ")" : "", x.where, proj && !x.own ? ", as for everything" : "",
             x.status[0] ? " \xC2\xB7 " : "");
    size_t L = strlen(m->tx_title);
    if (x.status[0]) snprintf(m->tx_title + L, sizeof m->tx_title - L, "%s", x.status);
    static const char *const lab[] = { NULL, "Langfuse\xE2\x80\xA6", "LangSmith\xE2\x80\xA6", "An OpenTelemetry collector\xE2\x80\xA6", "Off", "Send a test trace", "For this thread's project only\xE2\x80\xA6", "As for everything" };
    int acts[8], n = 0;
    for (int a = TXA_LANGFUSE; a <= TXA_TEST; a++) acts[n++] = a;
    if (!m->tx_folder[0] && find(m, m->cur)) acts[n++] = TXA_PROJECT;
    if (m->tx_folder[0] && x.own) acts[n++] = TXA_INHERIT;
    for (int i = 0; i < n; i++) { m->tx_act[i] = acts[i]; m->tx_items[i] = (PalItem){ acts[i] == TXA_OFF && m->tx_folder[0] ? "Off for this project" : lab[acts[i]], NULL, i + 1 }; }
    m->ntx = n;
    palette_open(&m->pal, m->tx_items, n);
    m->pal.title = m->tx_title;
    m->pal_mode = 8;
}
static void tx_field(MainScreen *m, const char *label, const char *hint, int secret)
{
    m->tx_label[m->tx_nf] = label;
    m->tx_hint[m->tx_nf] = hint;
    m->tx_secret[m->tx_nf] = secret;
    m->tx_val[m->tx_nf][0] = 0;
    m->tx_nf++;
}
static void tx_form(MainScreen *m)   /* what the destination needs, asked in turn */
{
    m->tx_nf = m->tx_fi = 0;
    int own = !strcmp(m->tx_region, "own");
    if (!strcmp(m->tx_kind, "langfuse")) {
        if (own) tx_field(m, "Your Langfuse", "Its address (http://localhost:3000)", 0);
        tx_field(m, "Langfuse: public key", "pk-lf-...", 0);
        tx_field(m, "Langfuse: secret key", "sk-lf-..., kept in the server's keyring; or env:NAME, an environment variable the server starts with", 1);
    } else if (!strcmp(m->tx_kind, "langsmith")) {
        if (own) tx_field(m, "Your LangSmith", "Its address (https://langsmith.example.com)", 0);
        tx_field(m, "LangSmith: API key", "lsv2_..., kept in the server's keyring; or env:NAME, an environment variable the server starts with", 1);
        tx_field(m, "LangSmith: project", "The project traces go to (empty: LangSmith's default)", 0);
    } else {
        tx_field(m, "OpenTelemetry collector", "Its OTLP/HTTP address (http://localhost:4318)", 0);
        tx_field(m, "Collector: headers", "Ones that aren't secret, Name: value, separated by ; (or nothing)", 0);
        tx_field(m, "Collector: secret headers", "Authorization: Bearer ..., separated by ; (or nothing); or env:NAME", 1);
    }
    input_set(&m->txin, "");
    m->asking_tx = 1;
}
static void tx_submit(MainScreen *m)   /* the form filled: set it */
{
    char err[600] = "", *v[6];
    for (int i = 0; i < 6; i++) v[i] = m->tx_val[i];
    if (!strcmp(m->tx_kind, "local")) {   /* a tracing tool run locally: its preset, then is it running */
        const char *key = m->tx_nf > 2 ? v[2] : NULL;
        char msg[1200];
        m->e->trace_local_act(m->e, "use", m->tl[m->tl_i].id, v[0], m->tx_nf > 1 ? v[1] : NULL, key && strncmp(key, "env:", 4) ? key : NULL, key && !strncmp(key, "env:", 4) ? key + 4 : NULL, msg, sizeof msg);
        for (int k = 0; k < 6; k++) memset(m->tx_val[k], 0, sizeof m->tx_val[k]);
        input_set(&m->txin, "");
        m->asking_tx = 0;
        say(m, msg);
        return;
    }
    int own = !strcmp(m->tx_region, "own"), i = 0;
    EngTxSet t = { .kind = m->tx_kind, .region = m->tx_region };
    const char *key = NULL;
    if (!strcmp(m->tx_kind, "langfuse")) { if (own) t.url = v[i++]; t.public_key = v[i++]; key = v[i++]; }
    else if (!strcmp(m->tx_kind, "langsmith")) { if (own) t.url = v[i++]; key = v[i++]; t.project = v[i++]; }
    else {
        t.url = v[0]; t.headers = v[1]; key = v[2];
        for (char *c = v[1]; *c; c++) if (*c == ';') *c = '\n';
        if (strncmp(v[2], "env:", 4)) for (char *c = v[2]; *c; c++) if (*c == ';') *c = '\n';
    }
    if (key && !strncmp(key, "env:", 4)) t.key_env = key + 4; else t.key = key;
    int ok = m->e->trace_export_set(m->e, m->tx_folder[0] ? m->tx_folder : NULL, &t, err, sizeof err);
    for (int k = 0; k < 6; k++) memset(m->tx_val[k], 0, sizeof m->tx_val[k]);
    input_set(&m->txin, "");
    m->asking_tx = 0;
    if (!ok) { say(m, err[0] ? err : "Couldn't set it."); return; }
    EngTraceExport x;
    char msg[500];
    if (m->e->trace_export_get(m->e, m->tx_folder[0] ? m->tx_folder : NULL, &x)) snprintf(msg, sizeof msg, "Traces go to %s from now on. Send a test trace to check.", x.where);
    else snprintf(msg, sizeof msg, "Set.");
    say(m, msg);
}

static void run_command(MainScreen *m, int c, int *quit)
{
    char err[200] = "";
    switch (c) {
    case C_NEW: palette_open(&m->pal, m->agent_items, 9); m->pal.title = "Which agent?"; m->pal_mode = 1; break;
    case C_STOP: if (m->cur && m->e->stop(m->e, m->cur, err, sizeof err)) say(m, "Stopping the turn."); else say(m, err[0] ? err : "No thread to stop."); break;
    case C_SIDEBAR: m->sidebar = !m->sidebar; break;
    case C_THEME: m->th = theme_get(!strcmp(m->th->name, "dark") ? "light" : !strcmp(m->th->name, "light") ? "contrast" : "dark"); m->lines_w = 0; say(m, m->th->name); break;   /* dark, light, contrast */
    case C_NEXT_WAITING: next_waiting(m); break;
    case C_APPROVAL: if (m->appr_for == m->cur && m->cur) m->appr_hidden = 0; else if (!gate_answer_open(m)) say(m, "This thread isn't waiting for you."); break;
    case C_QUIT: *quit = 1; break;
    case C_HELP: m->help = 1; break;
    case C_LOOPS:
        free(m->lp);
        m->lp = NULL;
        m->nlp = m->e->loops ? m->e->loops(m->e, &m->lp) : 0;
        m->lsel = m->nlp ? m->nlp - 1 : 0;
        m->loops_view = 1;
        break;
    case C_PACK_ADD: case C_PACK_REMOVE:   /* where it is; which one */
        if (!m->e->packs) { say(m, "Team packs need c3code-server."); break; }
        input_set(&m->packin, "");
        m->asking_pack = c == C_PACK_ADD ? 1 : 2;
        break;
    case C_PACKS: case C_PACK_UPDATE: case C_PACK_RULES: {
        if (!m->e->packs || (c == C_PACK_RULES && !m->cur)) { say(m, m->e->packs ? "Open a thread in the project first." : "Team packs need c3code-server."); break; }
        int ok = m->e->packs(m->e, c == C_PACKS ? "list" : c == C_PACK_UPDATE ? "update" : "rules", NULL, c == C_PACK_RULES ? m->cur : 0, m->pk_text, sizeof m->pk_text);
        if (c == C_PACKS && ok) { m->pk_ask = (Modal){ "Team packs", m->pk_text, { "OK" }, 1, 0 }; m->pack_asking = 2; }
        else say(m, m->pk_text[0] ? m->pk_text : ok ? "Done." : "Couldn't do that.");
        break;
    }
    case C_SHARE: {   /* who else may watch, comment, answer approvals, take control */
        static const PalItem levels[] = { { "Private: only you", NULL, 1 }, { "Watch: the team can watch", NULL, 2 }, { "Comment: watch and comment", NULL, 3 },
                                          { "Approve: watch, comment and answer approvals", NULL, 4 }, { "Control: everything but sharing it", NULL, 5 } };
        if (!m->cur || !m->e->share) { say(m, m->cur ? "Sharing needs c3code-server." : "Open a thread first."); break; }
        palette_open(&m->pal, levels, 5);
        m->pal.title = "Share this thread";
        m->pal_mode = 4;
        break;
    }
    case C_CODEX_GOAL: {   /* Codex's own goal (roadmap 77b): from the message box, then a token budget */
        if (!m->cur || !m->e->codex_goal) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->in.buf || !m->in.len) { say(m, "Type the goal in the message box first, then give it to Codex."); break; }
        free(m->goal_ob);
        size_t gl = strlen(m->in.buf) + 1;
        m->goal_ob = malloc(gl);
        if (m->goal_ob) memcpy(m->goal_ob, m->in.buf, gl);
        static const char *const bl[] = { "No token budget", "Up to 100,000 tokens", "Up to 500,000 tokens", "Up to 2,000,000 tokens" };
        for (int i = 0; i < 4; i++) m->goal_items[i] = (PalItem){ bl[i], NULL, i + 1 };
        palette_open(&m->pal, m->goal_items, 4);
        m->pal.title = "Codex's goal: a token budget";
        m->pal_mode = 25;
        break;
    }
    case C_CODEX_GOAL_ACT: {
        if (!m->cur || !m->e->codex_goal) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        static const char *const al[] = { "Pause it", "Resume it", "Clear it" };
        for (int i = 0; i < 3; i++) m->goal_items[i] = (PalItem){ al[i], NULL, i + 1 };
        palette_open(&m->pal, m->goal_items, 3);
        m->pal.title = "Codex's goal";
        m->pal_mode = 26;
        break;
    }
    case C_CODEX_REVIEW: {   /* Codex reviews the changes (roadmap 75b): what to review, then it's the thread's turn */
        if (!m->cur || !m->e->review_choices) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int n = m->e->review_choices(m->e, m->cur, m->rv_label, 3, err, sizeof err);
        if (n <= 0) { say(m, n < 0 && err[0] ? err : "Codex has nothing to review here."); break; }
        m->nrv = n;
        for (int i = 0; i < n; i++) m->rv_items[i] = (PalItem){ m->rv_label[i], NULL, i + 1 };
        palette_open(&m->pal, m->rv_items, n);
        m->pal.title = "Have Codex review";
        m->pal_mode = 24;
        break;
    }
    case C_FORGET_RULE: {   /* a rule Claude Code keeps, forgotten (roadmap 83b): those kept in a file, what each does and where; one chosen is taken out */
        if (!m->cur || !m->e->kept_rules) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int ses = 0, n = m->e->kept_rules(m->e, m->cur, m->rfs, 40, &ses, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, ses ? "Claude Code keeps no rules in a settings file here; those for this session only end with it." : "Claude Code keeps no rules in a settings file here."); break; }
        m->nrfs = n;
        for (int i = 0; i < n; i++) {
            const char *b = m->rfs[i].behavior;
            snprintf(m->rf_label[i], sizeof m->rf_label[i], "%s: %.400s \xC2\xB7 %s", !strcmp(b, "allow") ? "Allowed" : !strcmp(b, "ask") ? "Asks first" : "Never allowed", m->rfs[i].rule, m->rfs[i].where);
            m->rf_items[i] = (PalItem){ m->rf_label[i], NULL, i + 1 };
        }
        palette_open(&m->pal, m->rf_items, n);
        m->pal.title = "Forget a rule Claude Code keeps";
        m->pal_mode = 27;
        break;
    }
    case C_SKILLS: {   /* a Codex skill turned off or on (roadmap 70b): its skills, each with whether it's on; one chosen goes the other way */
        if (!m->cur || !m->e->skills) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int n = m->e->skills(m->e, m->cur, m->sks, 32, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "This thread's agent has no skills to turn off or on (Codex's, once its session has started)."); break; }
        m->nsks = n;
        for (int i = 0; i < n; i++) {
            snprintf(m->sk_label[i], sizeof m->sk_label[i], "%.60s (%s) \xC2\xB7 %.200s", m->sks[i].name, m->sks[i].on ? "on: turn it off" : "off: turn it on", m->sks[i].desc);
            m->sk_items[i] = (PalItem){ m->sk_label[i], NULL, i + 1 };
        }
        palette_open(&m->pal, m->sk_items, n);
        m->pal.title = "Turn a Codex skill off or on";
        m->pal_mode = 23;
        break;
    }
    case C_SETUP: {   /* Codex takes on Claude Code's setup (roadmap 69b): what it finds, then how much of it to bring over */
        if (!m->cur || !m->e->setup_items) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        say(m, "Asking Codex what it finds\xE2\x80\xA6");
        int n = m->e->setup_items(m->e, m->cur, m->su, 24, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "Codex found nothing of Claude Code's setup to bring over, here or in your home."); break; }
        m->nsu = n;
        int k = 0, nc = 0;
        for (int i = 0; i < n; i++) nc += m->su[i].chosen;
        snprintf(m->su_label[k], sizeof m->su_label[k], "Bring over %d of %d (all but past conversations)", nc, n); m->su_items[k] = (PalItem){ m->su_label[k], NULL, 1 }; k++;
        snprintf(m->su_label[k], sizeof m->su_label[k], "Bring over all %d", n); m->su_items[k] = (PalItem){ m->su_label[k], NULL, 2 }; k++;
        for (int i = 0; i < n && k < 26; i++) { snprintf(m->su_label[k], sizeof m->su_label[k], "Only: %.600s", m->su[i].label); m->su_items[k] = (PalItem){ m->su_label[k], NULL, 3 + i }; k++; }
        palette_open(&m->pal, m->su_items, k);
        m->pal.title = "Set Codex up like Claude Code";
        m->pal_mode = 22;
        break;
    }
    case C_USE_MODEL: {   /* the agent's own model (roadmap 55b): Claude Code's own list to pick from, when it's said one (68b); else by its id. Its running session switches in place */
        if (!m->cur || !m->e->thread_model) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        char curm[96] = "";
        int n = m->e->models ? m->e->models(m->e, m->cur, m->ml, 24, curm, sizeof curm, err, sizeof err) : 0;
        if (n <= 0) { input_set(&m->notein, ""); m->asking_note = 7; break; }
        m->nml = n;
        for (int i = 0; i < n; i++) {
            snprintf(m->ml_label[i], sizeof m->ml_label[i], "%s%s%s%s", m->ml[i].name, m->ml[i].desc[0] ? " \xC2\xB7 " : "", m->ml[i].desc, !strcmp(m->ml[i].value, curm) ? " (now)" : "");
            m->ml_items[i] = (PalItem){ m->ml_label[i], NULL, i + 1 };
        }
        snprintf(m->ml_label[n], sizeof m->ml_label[n], "Another model, by its id\xE2\x80\xA6");
        m->ml_items[n] = (PalItem){ m->ml_label[n], NULL, n + 1 };
        palette_open(&m->pal, m->ml_items, n + 1);
        m->pal.title = "Use another model on this thread";
        m->pal_mode = 21;
        break;
    }
    case C_SIGNIN_CLAUDE: case C_SIGNIN_CODEX: {   /* sign the server's agent in (roadmap 52b): its link and code, shown as they come */
        if (!m->e->signin) { say(m, "Signing in needs c3code-server."); break; }
        if (!m->e->signin(m->e, c == C_SIGNIN_CODEX ? "codex" : "claude", NULL, &m->si, err, sizeof err)) { say(m, err[0] ? err : "Couldn't start signing in."); break; }
        m->si_poll = 1;
        m->si_tick = 0;
        say(m, c == C_SIGNIN_CODEX ? "Signing in to Codex\xE2\x80\xA6" : "Signing in to Claude Code\xE2\x80\xA6");
        break;
    }
    case C_COMMENT: case C_PERSON_ADD: case C_TAKEOVER:
        if (!m->e->comment || (c != C_PERSON_ADD && !m->cur)) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        input_set(&m->notein, "");
        m->asking_note = c == C_COMMENT ? 1 : c == C_PERSON_ADD ? 2 : 3;
        break;
    case C_HANDOFF:   /* who it's for: then a helper writes it, in the background */
        if (!m->cur || !m->e->handoff) { say(m, m->cur ? "Handoffs need c3code-server." : "Open a thread first."); break; }
        input_set(&m->notein, "");
        m->asking_note = 4;
        break;
    case C_TEAM:   /* the agent team there is, or a goal for a new one */
        if (!m->e->team) { say(m, "Agent teams need c3code-server."); break; }
        team_reload(m);
        if ((m->tm.has_team && m->tm.active) || m->tm.has_plan) { team_open(m); break; }
        if (!m->cur) { say(m, "Open a thread in the project first."); break; }
        input_set(&m->notein, "");
        m->asking_note = 5;
        break;
    case C_WT_MERGE: case C_WT_DISCARD: {   /* a worktree thread, merged into its project or discarded (roadmap 159) */
        char js[40];
        if (!m->cur || !m->e->act) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        snprintf(js, sizeof js, "{\"id\":%d}", m->cur);
        if (c == C_WT_MERGE) yn_ask(m, "Merge this worktree", "Its branch is merged into the project; then the worktree and its branch are removed. This thread's history stays.", "Merge it", "/api/worktree/merge", js, "Merged: the thread says what happened.");
        else yn_ask(m, "Discard this worktree", "Its changes and its branch are deleted. This thread's history stays.", "Discard it", "/api/worktree/discard", js, "Discarded: the worktree and its branch are deleted.");
        break;
    }
    case C_PEOPLE: {   /* the server's people (the owner's): one chosen, removed (roadmap 159) */
        if (!m->e->people || !m->e->act) { say(m, "That needs c3code-server."); break; }
        int n = m->e->people(m->e, m->pp_names, 64);
        if (n < 0) { say(m, "Only the server's owner sees its people."); break; }
        if (!n) { say(m, "No one else yet. Ctrl+K > Add a teammate to this server"); break; }
        for (int i = 0; i < n; i++) m->pp_items[i] = (PalItem){ m->pp_names[i], NULL, i + 1 };
        m->npp = n;
        palette_open(&m->pal, m->pp_items, n);
        m->pal.title = "People on this server: remove whom?";
        m->pal_mode = 61;
        break;
    }
    case C_LOCAL_ADD:   /* a local model endpoint (roadmap 159): its name, kind and address, a key if it needs one */
        if (!m->e->act) { say(m, "Local models need c3code-server."); break; }
        input_set(&m->notein, "");
        m->asking_note = 36;
        break;
    case C_LOCAL_REMOVE: {
        if (!m->e->local_list || !m->e->act) { say(m, "Local models need c3code-server."); break; }
        EngLocal *ls = NULL;
        int n = m->e->local_list(m->e, &ls);
        m->nlr = 0;
        for (int i = 0; i < n && m->nlr < 16; i++, m->nlr++) { snprintf(m->lr_names[m->nlr], sizeof m->lr_names[0], "%s", ls[i].name); m->lr_items[m->nlr] = (PalItem){ m->lr_names[m->nlr], NULL, m->nlr + 1 }; }
        free(ls);
        if (!m->nlr) { say(m, "No local model endpoints."); break; }
        palette_open(&m->pal, m->lr_items, m->nlr);
        m->pal.title = "Remove which endpoint?";
        m->pal_mode = 63;
        break;
    }
    case C_HANDOFFS: case C_HO_REMOVE: {   /* the ones you may read: pick one to read it (or to remove it, roadmap 159) */
        if (!m->e->handoffs || (c == C_HO_REMOVE && !m->e->act)) { say(m, "Handoffs need c3code-server."); break; }
        free(m->hos);
        m->hos = NULL;
        m->nhos = m->e->handoffs(m->e, &m->hos);
        if (m->nhos <= 0) { say(m, "No handoffs yet. Ctrl+K > Write a handoff of this thread"); break; }
        int k = 0;
        for (int i = 0; i < m->nhos && k < 64; i++, k++) {
            const EngHandoff *h = &m->hos[i];
            if (h->recipient[0]) snprintf(m->ho_labels[k], sizeof m->ho_labels[k], "%.70s (%.20s for %.20s)", h->title, h->author, h->recipient);
            else snprintf(m->ho_labels[k], sizeof m->ho_labels[k], "%.80s (by %.20s)", h->title, h->author);
            m->ho_items[k] = (PalItem){ m->ho_labels[k], NULL, i + 1 };
        }
        palette_open(&m->pal, m->ho_items, k);
        m->pal.title = c == C_HO_REMOVE ? "Remove which handoff?" : "Read which handoff?";
        m->pal_mode = c == C_HO_REMOVE ? 62 : 5;
        break;
    }
    case C_COMMENT_SEND:
        if (!m->cur || !m->e->comment_send) break;
        say(m, m->e->comment_send(m->e, m->cur, err, sizeof err) ? "Passed the last comment to the agent." : err[0] ? err : "Couldn't pass it on.");
        break;
    case C_PLUGINS: case C_PLUGINS_RELOAD: {   /* what's loaded (and not, and why); read the folder again */
        if (!m->e->plugins) { say(m, "Plugins need c3code-server."); break; }
        EngPlugCmd *tmp = NULL;
        if (c == C_PLUGINS_RELOAD && !m->e->plugins_reload(m->e, err, sizeof err)) { say(m, err[0] ? err : "Couldn't reload them."); break; }
        m->e->plugins(m->e, &tmp, m->pg_q, sizeof m->pg_q);
        free(tmp);
        if (c == C_PLUGINS_RELOAD) { say(m, "Plugins reloaded."); break; }
        m->pg_modal = (Modal){ "Plugins", m->pg_q, { "OK" }, 1, 0 };   /* what's loaded, and what isn't and why */
        m->plug_asking = -1;
        break;
    }
    case C_PUSH: case C_PR: {   /* commit, push (+ a pull request) on the server: the draft first, yours to change */
        if (!m->cur || !m->e->commit_flow) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        char *d = m->e->commit_draft(m->e, m->cur);
        if (d && !strstr(d, "\n- ")) {   /* nothing to commit: the branch as it is */
            say(m, m->e->commit_flow(m->e, m->cur, c == C_PR ? "pr" : "push", NULL, err, sizeof err) ? (c == C_PR ? "Pushing and opening a pull request\xE2\x80\xA6" : "Pushing\xE2\x80\xA6") : err[0] ? err : "Couldn't do that.");
        } else {
            input_set(&m->flowin, d ? d : "");
            m->asking_flow = c == C_PR ? 2 : 1;
        }
        free(d);
        break;
    }
    case C_SPEC: case C_SPEC_NEXT: case C_SPEC_LOOP: case C_MEM_SEARCH: case C_MEM_GIVE: {   /* the spec and memory (on the server) */
        char msg[600], nx[400] = "";
        int tot = 0, dn = 0, r;
        if (!m->cur || !m->e->spec) { say(m, m->cur ? "The spec and memory need c3code-server." : "Open a thread in the project first."); break; }
        if (c == C_SPEC) {
            r = m->e->spec(m->e, m->cur, &tot, &dn, nx, sizeof nx);
            if (r == 0 && m->e->spec_act(m->e, m->cur, "create", err, sizeof err)) say(m, "Created SPEC.md at the repository's top: write the goal and a checklist, then Ctrl+K > Work on the next spec item.");
            else if (r == 1 && nx[0]) { snprintf(msg, sizeof msg, "SPEC.md: %d of %d done. Next: %s", dn, tot, nx); say(m, msg); }
            else if (r == 1) { snprintf(msg, sizeof msg, "SPEC.md: all %d done.", tot); say(m, msg); }
            else say(m, err[0] ? err : "Couldn't read the spec.");
        } else if (c == C_SPEC_NEXT) say(m, m->e->spec_act(m->e, m->cur, "next", err, sizeof err) ? "Sent the next spec item." : err[0] ? err : "Couldn't send it.");
        else if (c == C_SPEC_LOOP) say(m, m->e->loop_start(m->e, m->cur, "spec", NULL, NULL, err, sizeof err) ? "Working through the spec: one item per iteration, until every item is ticked." : err[0] ? err : "Couldn't start it.");
        else if (c == C_MEM_SEARCH) { input_set(&m->memin, ""); m->asking_mem = 1; }
        else say(m, m->e->mem_give(m->e, m->cur, err, sizeof err) ? "Gave the agent what the earlier thread found." : err[0] ? err : "Couldn't give it.");
        break;
    }
    case C_BOARD:
        if (!m->e->board) { say(m, "The board needs c3code-server."); break; }
        board_reload(m);
        m->board_view = 1;
        if (m->brow >= board_ncol(m, m->bcol)) m->brow = 0;
        break;
    case C_RACES:
        free(m->rc);
        m->rc = NULL;
        m->nrc = m->e->races ? m->e->races(m->e, &m->rc) : 0;
        m->rcsel = 0;   /* the newest */
        m->atsel = 0;
        m->races_view = 1;
        break;
    case C_RACE_START:   /* which agents, then the task (as the desktop asks) */
        if (!m->cur || !m->e->race_start) { say(m, "Open a thread in the repository first."); break; }
        m->race_agents = 1;
        m->agsel = 0;
        break;
    case C_LOCAL: {   /* what each endpoint offers: pick one (or the agent's own models) */
        if (!m->cur || !m->e->local_list) { say(m, m->cur ? "Local models need c3code-server." : "Open a thread first."); break; }
        EngLocal *ls = NULL;
        int n = m->e->local_list(m->e, &ls), k = 0;
        for (int i = 0; i < n && k < 63; i++)
            for (int j = 0; j < ls[i].nmodels && k < 63; j++, k++) {
                snprintf(m->lm_ep[k], sizeof m->lm_ep[k], "%s", ls[i].name);
                snprintf(m->lm_model[k], sizeof m->lm_model[k], "%s", ls[i].models[j]);
                snprintf(m->lm_labels[k], sizeof m->lm_labels[k], "%.40s/%.90s%s", ls[i].name, ls[i].models[j], ls[i].local ? "" : " (not on your network)");
                m->lm_items[k] = (PalItem){ m->lm_labels[k], NULL, k + 1 };
            }
        free(ls);
        if (!k) { say(m, "No local model is running (Ollama on 11434, LM Studio on 1234, or yours: POST /api/local/add)."); break; }
        m->lm_ep[k][0] = 0;   /* the last: the agent's own */
        m->lm_model[k][0] = 0;
        snprintf(m->lm_labels[k], sizeof m->lm_labels[k], "The agent's own models (the cloud)");
        m->lm_items[k] = (PalItem){ m->lm_labels[k], NULL, k + 1 };
        m->nlm = k + 1;
        palette_open(&m->pal, m->lm_items, m->nlm);
        m->pal.title = "Which model?";
        m->pal_mode = 6;
        break;
    }
    case C_PL_THREAD: case C_PL_PROJECT: {   /* the plain-language mode: the levels (a thread's own, or back to its project's) */
        char th_l[32] = "", pj_l[32] = "", lv[32] = "";
        if (!m->cur || !m->e->plain_get) { say(m, m->cur ? "The plain-language mode needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->plain_get(m->e, m->cur, th_l, pj_l, lv, sizeof lv)) { say(m, "Couldn't ask the server."); break; }
        m->pl_project = c == C_PL_PROJECT;
        static PalItem items[5];
        static char inh[80];
        int n = 0;
        if (!m->pl_project) { snprintf(inh, sizeof inh, "As the project (%s)", pj_l); items[n++] = (PalItem){ inh, NULL, 100 }; }
        items[n++] = (PalItem){ "Off", NULL, 1 };
        items[n++] = (PalItem){ "Light: short sentences, one instruction each, the active voice, one word for one thing", NULL, 2 };
        items[n++] = (PalItem){ "Standard: about 80% of STE (10 rules)", NULL, 3 };
        items[n++] = (PalItem){ "Strict: 14 rules", NULL, 4 };
        if (m->pl_project) snprintf(m->pl_title, sizeof m->pl_title, "Plain language for this project (now: %s; in .c3code/language.json)", pj_l);
        else snprintf(m->pl_title, sizeof m->pl_title, "Plain language for this thread (now: %s%s)", lv, !strcmp(th_l, "project") ? ", as the project" : "");
        palette_open(&m->pal, items, n);
        m->pal.title = m->pl_title;
        m->pal_mode = 12;
        break;
    }
    case C_HEALTH: {   /* Claude Code's sign-in, checked again, and the usage limits (roadmap 160), in the document view */
        if (!m->e->health) { say(m, "That needs c3code-server."); break; }
        char *md = m->e->health(m->e);
        if (!md) { say(m, "Couldn't ask the server."); break; }
        free(m->ctx_md);
        m->ctx_md = md;
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0; m->ctx_view = 1; m->doc_title = "Usage limits and sign-in";
        break;
    }
    case C_PL_CHECK: {   /* the last reply's marks, in the document view */
        if (!m->cur || !m->e->plain_check) { say(m, m->cur ? "This needs c3code-server." : "Open a thread first."); break; }
        char *md = m->e->plain_check(m->e, m->cur);
        if (!md) { say(m, "Couldn't check it."); break; }
        free(m->ctx_md);
        m->ctx_md = md;
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0; m->ctx_view = 1; m->doc_title = "Plain-language check";
        break;
    }
    case C_PL_TRIAL: {   /* what you typed, twice on the thread's agent: the mode off, and at a level */
        if (!m->cur || !m->e->plain_trial_start) { say(m, m->cur ? "This needs c3code-server." : "Open a thread first."); break; }
        if (!m->in.buf || m->in.len < 4) { say(m, "Type the task first, then try it both ways."); break; }
        static PalItem lv[] = { { "Light (4 rules)", NULL, 1 }, { "Standard (10 rules)", NULL, 2 }, { "Strict (14 rules)", NULL, 3 } };
        palette_open(&m->pal, lv, 3);
        m->pal.title = "Does plain language help? The level for the side with the mode";
        m->pal_mode = 13;
        break;
    }
    case C_GATE: {   /* the review gate: switched, for the thread's project (the owner's) */
        if (!m->cur || !m->e->review_gate) { say(m, m->cur ? "This needs c3code-server." : "Open a thread first."); break; }
        int on = m->e->review_gate(m->e, m->cur, -1, NULL, 0, NULL, err, sizeof err);
        if (on >= 0) on = m->e->review_gate(m->e, m->cur, !on, NULL, 0, NULL, err, sizeof err);
        if (on < 0) { say(m, err[0] ? err : "Couldn't."); break; }
        say(m, on ? "Review gate: on for this project: another agent reviews the changes before each commit." : "Review gate: off for this project.");
        break;
    }
    case C_GATE_ANSWER: if (!gate_answer_open(m)) say(m, "Nothing here waits for the review gate."); break;
    case C_PL_TRIAL_REPORT: {
        char *rep = NULL;
        int n = 0, st = m->e->plain_trial_get ? m->e->plain_trial_get(m->e, 0, &n, &rep) : 0;
        if (!st) { say(m, "There's no trial yet (Plain language: does it help?)."); break; }
        if (st == 1) { char msg[120]; snprintf(msg, sizeof msg, "Plain trial %d is still running: the report comes when both sides have settled.", n); say(m, msg); break; }
        if (st == 3) {   /* held: the server restarted while it ran */
            static PalItem items[] = { { "Go on: both sides carry on, then the report", NULL, 1 }, { "The report now, as things stand", NULL, 2 } };
            snprintf(m->pl_title, sizeof m->pl_title, "Plain trial %d was cut off by a restart. What now?", n);
            palette_open(&m->pal, items, 2);
            m->pal.title = m->pl_title;
            m->pal_mode = 15;
            m->pl_trial_n = n;
            break;
        }
        free(m->ctx_md);
        m->ctx_md = rep;
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0; m->ctx_view = 1; m->doc_title = "Does plain language help?";
        break;
    }
    case C_PL_HANDBACK: {   /* the owner's: switched */
        int now = 0;
        if (!m->e->plain_settings || !m->e->plain_settings(m->e, -1, &now, err, sizeof err) || !m->e->plain_settings(m->e, !now, &now, err, sizeof err)) { say(m, err[0] ? err : "This needs c3code-server."); break; }
        say(m, now ? "In standard or strict, the worst sentences go back to the agent to rewrite, at most twice a request." : "The worst sentences aren't handed back now.");
        break;
    }
    case C_PL_TIGHTEN: {   /* what you typed, rewritten to the rules by a helper; it comes back into the box for you to check */
        if (!m->cur || !m->e->plain_tighten) { say(m, m->cur ? "This needs c3code-server." : "Open a thread first."); break; }
        if (!m->in.buf || m->in.len < 8) { say(m, "Type a request first, then tighten it."); break; }
        if (!m->e->plain_tighten(m->e, m->cur, m->in.buf, err, sizeof err)) { say(m, err[0] ? err : "Couldn't."); break; }
        m->pl_tightening = 1;
        m->pl_brief = 0;
        m->pl_for = m->cur;
        say(m, "Tightening it to plain language\xE2\x80\xA6");
        break;
    }
    case C_SHARPEN: {   /* the prompt sharpener (roadmap 112): what you typed, rewritten by a helper as a clear brief; back in the box to check */
        if (!m->cur || !m->e->sharpen) { say(m, m->cur ? "This needs c3code-server." : "Open a thread first."); break; }
        if (!m->in.buf || m->in.len < 8) { say(m, "Type a request first, then sharpen it into a clear brief."); break; }
        if (m->pl_tightening) { say(m, "It's rewriting a request already."); break; }
        if (!m->e->sharpen(m->e, m->cur, m->in.buf, err, sizeof err)) { say(m, err[0] ? err : "Couldn't."); break; }
        free(m->pl_orig);
        { size_t n = strlen(m->in.buf) + 1; m->pl_orig = malloc(n); if (m->pl_orig) memcpy(m->pl_orig, m->in.buf, n); }   /* (no strdup in C11) */
        m->pl_tightening = 1;
        m->pl_brief = 1;
        m->pl_for = m->cur;
        say(m, "Sharpening the prompt\xE2\x80\xA6");
        break;
    }
    case C_UNSHARPEN: {   /* your own words back */
        if (!m->pl_orig) { say(m, "There's nothing sharpened to undo."); break; }
        input_set(&m->in, m->pl_orig);
        say(m, "Your original prompt is back.");
        break;
    }
    case C_TL:   /* which tool */
        if (!m->e->trace_local || !(m->ntl = m->e->trace_local(m->e, m->tl, 8))) { say(m, m->e->trace_local ? "Only the server's owner can set where traces go." : "This needs c3code-server."); break; }
        for (int i = 0; i < m->ntl; i++) m->tl_items[i] = (PalItem){ m->tl[i].name, NULL, i + 1 };
        palette_open(&m->pal, m->tl_items, m->ntl);
        m->pal.title = "A tracing tool on the server's machine";
        m->pal_mode = 10;
        break;
    case C_TV:   /* the recorded turns, newest first (on the server: the owner's) */
        if (!m->e->trace_view) { say(m, "The trace viewer needs c3code-server."); break; }
        free(m->tv.t);
        if (m->e->trace_view(m->e, m->tv_agent, m->tv_project, m->tv_day, m->tv_failed, &m->tv) < 0) { memset(&m->tv, 0, sizeof m->tv); say(m, "Only the server's owner can see the traces."); break; }
        if (m->tv_sel >= m->tv.n) m->tv_sel = m->tv.n ? m->tv.n - 1 : 0;
        m->tv_view = 1;
        break;
    case C_TX:   /* where traces go: for everything (a project's from there) */
        m->tx_folder[0] = 0;
        tx_open(m);
        break;
    case C_AGENT_CMDS: {   /* the agent's own commands (Claude) or skills (Codex): one chosen goes in the message box (roadmap 48b) */
        if (!m->cur || !m->e->commands) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int n = m->e->commands(m->e, m->cur, m->ac, 96, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "The agent hasn't said its commands yet: they come once its session starts."); break; }
        m->nac = n;
        for (int i = 0; i < n; i++) {
            snprintf(m->ac_label[i], sizeof m->ac_label[i], "%s%s%s%s", m->ac[i].insert, m->ac[i].name, m->ac[i].hint[0] ? " " : "", m->ac[i].hint);
            m->ac_items[i] = (PalItem){ m->ac_label[i], m->ac[i].desc, i + 1 };
        }
        palette_open(&m->pal, m->ac_items, n);
        int k = 0, nsaved;
        while (k < n && m->ac[k].saved) k++;   /* (your saved prompts first: roadmap 104) */
        nsaved = k;
        m->pal.title = k == n ? "Your saved prompts" : m->ac[k].insert[0] == '$' ? (nsaved ? "Your saved prompts and Codex's skills" : "Codex's skills") : (nsaved ? "Your saved prompts and the agent's commands" : "Claude Code's commands");
        m->pal_mode = 16;
        break;
    }
    case C_MODE: {   /* the thread's mode (roadmap 57b): in place in a running session */
        if (!m->cur || !m->e->modes) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        char curm[24];
        int n = m->e->modes(m->e, m->cur, m->mdl, 8, curm, sizeof curm, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "This agent has modes of its own: c3code doesn't switch them here."); break; }
        m->nmd = n;
        for (int i = 0; i < n; i++) {
            const char *w = !strcmp(m->mdl[i], "acceptEdits") ? "accept edits" : !strcmp(m->mdl[i], "bypassPermissions") ? "bypass permissions" : m->mdl[i];
            snprintf(m->md_label[i], sizeof m->md_label[i], "%s%s", w, !strcmp(m->mdl[i], curm) ? " (now)" : "");
            m->md_items[i] = (PalItem){ m->md_label[i], NULL, i + 1 };
        }
        palette_open(&m->pal, m->md_items, n);
        m->pal.title = "Switch this thread's mode";
        m->pal_mode = 19;
        break;
    }
    case C_SIDE:   /* a question on the side (roadmap 87b): "/btw " in the message box; the server asks it, and its answer comes in the thread */
        if (!m->cur) { say(m, "Open a thread first."); break; }
        input_set(&m->in, "/btw ");
        m->focus = F_COMPOSER;
        { const EngThread *st = find(m, m->cur); char w[200];   /* (Codex's too, roadmap 94) */
          snprintf(w, sizeof w, "Type the question after /btw: %s answers it on the side, while it works, and it isn't added to the conversation.", st && !strcasecmp(st->agent, "codex") ? "Codex" : "Claude Code");
          say(m, w); }
        break;
    case C_UNSTEER:   /* a message sent while Claude Code works, taken back while it waits (roadmap 88b): what happens comes in the thread */
        if (!m->cur || !m->e->unsteer) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->unsteer(m->e, m->cur, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        say(m, "Taking it back: the thread says whether Claude Code had taken it in.");
        break;
    case C_TO_BG:   /* sent to the background (roadmap 95): what Claude Code runs in the foreground; the thread says when it's there */
        if (!m->cur || !m->e->to_background) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->to_background(m->e, m->cur, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        say(m, "Sending it to the background: the thread says when Claude Code has.");
        break;
    case C_CL_STATUS:   /* Claude Code's status (roadmap 96b): its own /status; the thread says it */
        if (!m->cur || !m->e->claude_status) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->claude_status(m->e, m->cur, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        say(m, "Asking Claude Code for its status: the thread says it.");
        break;
    case C_CD:   /* Claude Code moved to another folder (roadmap 97b): "/cd " in the message box; the server asks it, and the thread says the answer */
        if (!m->cur) { say(m, "Open a thread first."); break; }
        input_set(&m->in, "/cd ");
        m->focus = F_COMPOSER;
        say(m, "Type the folder after /cd: Claude Code moves there, and the thread with it.");
        break;
    case C_FIX:   /* "Ask the agent to fix this" (roadmap 109): the last failed step, quoted, as your next message */
        if (!m->cur || !m->e->fix) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->fix(m->e, m->cur, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        say(m, "Sent: the error, for the agent to fix.");
        break;
    case C_BUDGET: {   /* a thread's spending limit (roadmap 108): asked for; the thread says what it is now */
        double lim = 0, sp = 0;
        if (!m->cur || !m->e->budget) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->budget(m->e, m->cur, -1, &lim, &sp, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        snprintf(m->budget_body, sizeof m->budget_body, "$%.2f spent%s. In dollars: a warning at 80%%; at the limit nothing more is sent until it's raised. 0 or empty: no limit. Enter to set it, Esc to cancel", sp, lim > 0 ? "" : ", no limit now");
        char cur[32] = "";
        if (lim > 0) snprintf(cur, sizeof cur, "%.2f", lim);
        input_set(&m->notein, cur);
        m->asking_note = 11;
        break;
    }
    case C_TESTS: {   /* its project's test command (roadmap 113): asked for, starting from what it is or the guess */
        char cmd[512] = "", guess[160] = "";
        if (!m->cur || !m->e->tests) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->tests(m->e, m->cur, NULL, cmd, sizeof cmd, guess, sizeof guess, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        snprintf(m->tests_body, sizeof m->tests_body, "It runs after a turn that changes files, where the repository has no .c3code/done.json, and the thread says how it went.%s%s%s Empty: none. Enter to set it, Esc to cancel",
                 cmd[0] ? "" : guess[0] ? " A guess from the project's files: " : " There's none now.", cmd[0] ? "" : guess, cmd[0] || !guess[0] ? "" : ".");
        input_set(&m->notein, cmd[0] ? cmd : guess);
        m->asking_note = 12;
        break;
    }
    case C_BM_LAST: {   /* bookmarks (roadmap 121): the last reply marked, or its mark taken off */
        int on = 0;
        if (!m->cur || !m->e->bookmark) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->bookmark(m->e, m->cur, -1, &on, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        say(m, on ? "Bookmarked: Ctrl+K > Bookmarks\xE2\x80\xA6 shows it." : "Its bookmark is taken off.");
        break;
    }
    case C_BM_LIST: {   /* the thread's bookmarks, by their first line; one chosen shown whole */
        if (!m->cur || !m->e->bookmarks) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int n = m->e->bookmarks(m->e, m->cur, m->bms, 64);
        if (n < 0) { say(m, "Couldn't ask the server."); break; }
        if (!n) { say(m, "No bookmarks here yet: Ctrl+K > Bookmark the last reply marks one."); break; }
        m->nbms = n;
        for (int i = 0; i < n; i++) m->bm_items[i] = (PalItem){ m->bms[i].text, NULL, i + 1 };
        palette_open(&m->pal, m->bm_items, n);
        m->pal.title = "Bookmarks";
        m->pal_mode = 51;
        break;
    }
    case C_SP_SAVE: {   /* the thread as a saved prompt (roadmap 120): its name asked */
        const EngThread *ct = find(m, m->cur);
        if (!ct || !m->e->prompts_save) { say(m, ct ? "That needs c3code-server." : "Open a thread first."); break; }
        snprintf(m->nt_body, sizeof m->nt_body, "Its name: your messages here become its steps, under {{task}}, offered after \"/\" with your other saved prompts. Enter to save it, Esc to cancel");
        input_set(&m->notein, ct->title);
        m->asking_note = 21;
        break;
    }
    case C_PSET: {   /* the project's settings (roadmap 135): each with what it is now; one picked is set, or all shown */
        if (!m->cur || !m->e->proj_settings) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->proj_settings(m->e, m->cur, -1, NULL, &m->ps, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        static const char *const lab[8] = { "Set up a new worktree", "Copy into a new worktree", "After each turn", "Before a commit", "Webhook when a turn ends", "Daily budget", "Say only failures after a turn", "Show them all" };
        for (int i = 0; i < 4; i++) ps_join(m->ps.f[i], m->ps_desc[i], sizeof m->ps_desc[i]);
        snprintf(m->ps_desc[4], sizeof m->ps_desc[4], "%.190s", m->ps.webhook[0] ? m->ps.webhook : "none");   /* (roadmap 136) */
        if (m->ps.budget[0]) snprintf(m->ps_desc[5], sizeof m->ps_desc[5], "$%s a day; $%.2f spent today", m->ps.budget, m->ps.spent_today);
        else snprintf(m->ps_desc[5], sizeof m->ps_desc[5], "none; $%.2f spent today", m->ps.spent_today);
        snprintf(m->ps_desc[6], sizeof m->ps_desc[6], "%s", m->ps.quiet ? "on" : "off");
        for (int i = 0; i < 8; i++) m->ps_items[i] = (PalItem){ lab[i], i < 7 ? m->ps_desc[i] : NULL, i + 1 };
        palette_open(&m->pal, m->ps_items, 8);
        m->pal.title = "Project settings: which one?";
        m->pal_mode = 59;
        break;
    }
    case C_ROUTING: {   /* model routing (roadmap 134): which agent, then its quick and deep models */
        if (!m->e->routing) { say(m, "That needs c3code-server."); break; }
        static const char *const names[9] = { "Claude Code", "Codex", "Grok", "OpenCode", "Cursor", "Gemini", "Qwen Code", "Goose", "Copilot" };
        for (int i = 0; i < 9; i++) m->xr_items[i] = (PalItem){ names[i], NULL, i + 1 };
        palette_open(&m->pal, m->xr_items, 9);
        m->pal.title = "Model routing: which agent?";
        m->pal_mode = 58;
        break;
    }
    case C_HISTORY: {   /* your past messages (roadmap 133): one picked goes into the message box */
        if (!m->e->history) { say(m, "That needs c3code-server."); break; }
        if (!m->past) m->past = calloc(100, sizeof *m->past);
        int n = m->past ? m->e->history(m->e, m->past, 100, err, sizeof err) : -1;
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "Nothing sent yet."); break; }
        m->npast = n;
        for (int i = 0; i < n; i++) {
            size_t k = 0;
            for (const char *ch = m->past[i].text; *ch && *ch != '\n' && k + 1 < sizeof m->past_label[i]; ch++) m->past_label[i][k++] = *ch;
            m->past_label[i][k] = 0;
            m->past_items[i] = (PalItem){ m->past_label[i], m->past[i].title, i + 1 };
        }
        palette_open(&m->pal, m->past_items, n);
        m->pal.title = "Your past messages: one into the message box";
        m->pal_mode = 57;
        break;
    }
    case C_NEW_LIKE: case C_WALK: {   /* a thread like this one; the walk-through (roadmap 133) */
        if (!m->cur || !m->e->thread_act) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int nt = 0;
        if (!m->e->thread_act(m->e, m->cur, c == C_NEW_LIKE ? 0 : 1, &nt, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (c == C_NEW_LIKE && nt) { open_thread(m, nt); say(m, "A new thread like that one: same folder, agent, model and mode."); }
        else say(m, "Asked the agent to walk you through its changes.");
        break;
    }
    case C_PCTX: case C_PCTX_DRAFT: {   /* the project's AGENTS.md (roadmap 132): shown in the document view; or drafted by the agent */
        if (!m->cur || !m->e->context_md) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (c == C_PCTX_DRAFT) {
            int nt = 0;
            m->e->context_md(m->e, m->cur, 1, &nt, err, sizeof err);
            if (!nt) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
            open_thread(m, nt);
            say(m, "The agent drafts AGENTS.md in a thread of its own.");
            break;
        }
        char *md = m->e->context_md(m->e, m->cur, 0, NULL, err, sizeof err);
        if (!md) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        free(m->ctx_md);
        m->ctx_md = md;
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
        m->ctx_view = 1; m->doc_title = "Project context (AGENTS.md)";
        break;
    }
    case C_XREVIEW: {   /* another agent reviews this thread's last turn (roadmap 131): which agent */
        if (!m->cur || !m->e->crossreview) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        static const char *const names[9] = { "Claude Code", "Codex", "Grok", "OpenCode", "Cursor", "Gemini", "Qwen Code", "Goose", "Copilot" };
        for (int i = 0; i < 9; i++) m->xr_items[i] = (PalItem){ names[i], NULL, i + 1 };
        palette_open(&m->pal, m->xr_items, 9);
        m->pal.title = "Which agent reviews the last turn? (read-only, beside it)";
        m->pal_mode = 56;
        break;
    }
    case C_XREVIEW_BACK: {   /* the review's feedback to the thread it reviewed (roadmap 131) */
        if (!m->cur || !m->e->crossreview) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int orig = 0;
        if (!m->e->crossreview(m->e, m->cur, NULL, 1, &orig, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (orig) open_thread(m, orig);
        say(m, "The review went back to the thread it reviewed, to fix.");
        break;
    }
    case C_SPEND_CSV: {   /* the last 30 days as the desktop's CSV (roadmap 130): the file's name asked, written where c3 tui runs */
        if (!m->e->spending_csv) { say(m, "That needs c3code-server."); break; }
        char *csv = m->e->spending_csv(m->e, err, sizeof err);
        if (!csv) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        free(m->ex_md);
        m->ex_md = csv;   /* (written as the export is) */
        input_set(&m->notein, "c3code-spending.csv");
        m->asking_note = 27;
        break;
    }
    case C_DOCTOR: {   /* the agent doctor on the server (roadmap 129): its report, in the document view */
        if (!m->e->doctor) { say(m, "That needs c3code-server."); break; }
        say(m, "Agent doctor: checking the server's agents\xE2\x80\xA6");
        char *md = m->e->doctor(m->e, err, sizeof err);
        if (!md) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        free(m->ctx_md);
        m->ctx_md = md;
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
        m->ctx_view = 1; m->doc_title = "Agent doctor";
        say(m, "Agent doctor: done (kept as doctor.md in the server's data folder).");
        break;
    }
    case C_RESEND: {   /* your last message again, another model for that turn only (roadmap 128): the thread's models, or its name asked */
        if (!m->cur || !m->e->resend) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        char curm[96] = "";
        int n = m->e->models ? m->e->models(m->e, m->cur, m->rsm, 40, curm, sizeof curm, err, sizeof err) : 0;
        m->nrsm = 0;
        for (int i = 0; i < n; i++) if (strcmp(m->rsm[i].value, curm)) { m->rsm[m->nrsm] = m->rsm[i]; m->nrsm++; }
        if (m->nrsm <= 0) { input_set(&m->notein, ""); m->asking_note = 26; break; }
        for (int i = 0; i < m->nrsm; i++) m->rsm_items[i] = (PalItem){ m->rsm[i].name, m->rsm[i].desc, i + 1 };
        palette_open(&m->pal, m->rsm_items, m->nrsm);
        m->pal.title = "Resend your last message with which model? (this turn only)";
        m->pal_mode = 55;
        break;
    }
    case C_AFTER: {   /* the message box's text, sent when another thread's turn ends well (roadmap 127): which thread */
        if (!m->cur || !m->e->after) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->in.buf || !*m->in.buf) { say(m, "Type the message first, then this: it waits in this thread."); break; }
        m->naf = 0;
        for (int i = 0; i < m->n && m->naf < 60; i++) {
            if (m->list[i].id == m->cur) continue;
            snprintf(m->af_label[m->naf], sizeof m->af_label[m->naf], "%.180s%s", m->list[i].title, m->list[i].busy ? "  (working)" : "");
            m->af_ids[m->naf] = m->list[i].id;
            m->af_items[m->naf] = (PalItem){ m->af_label[m->naf], NULL, m->naf + 1 };
            m->naf++;
        }
        if (!m->naf) { say(m, "There's no other thread to wait for."); break; }
        palette_open(&m->pal, m->af_items, m->naf);
        m->pal.title = "Send it after which thread's turn?";
        m->pal_mode = 54;
        break;
    }
    case C_AFTER_CANCEL: {   /* the queued message back in the message box (roadmap 127) */
        if (!m->cur || !m->e->after) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        char back[4000] = "";
        if (!m->e->after(m->e, m->cur, -1, NULL, back, sizeof back, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (back[0] && (!m->in.buf || !*m->in.buf)) input_set(&m->in, back);
        say(m, "The queued message is back in the message box.");
        break;
    }
    case C_BP_START: {   /* a background process (roadmap 139): its command asked */
        if (!m->cur || !m->e->proc_start) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        input_set(&m->notein, "");
        m->asking_note = 31;
        break;
    }
    case C_BP_LIST: {   /* the thread's background processes (roadmap 139): one picked, its output in the document view */
        if (!m->cur || !m->e->procs) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int n = m->e->procs(m->e, m->cur, m->bp, 8, 0, NULL, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "No background processes in this thread: \"Start a background process\xE2\x80\xA6\" in Ctrl+K."); break; }
        m->nbp = n;
        for (int i = 0; i < n; i++) {
            if (m->bp[i].running) snprintf(m->bp_desc[i], sizeof m->bp_desc[i], "running, %ds", m->bp[i].seconds);
            else snprintf(m->bp_desc[i], sizeof m->bp_desc[i], "exited (code %d)", m->bp[i].code);
            m->bp_items[i] = (PalItem){ m->bp[i].command, m->bp_desc[i], i + 1 };
        }
        palette_open(&m->pal, m->bp_items, n);
        m->pal.title = "Background processes: which one?";
        m->pal_mode = 60;
        break;
    }
    case C_REPLAY: {   /* the last turn, step by step (roadmap 138): the document view, a step at a time */
        if (!m->cur || !m->e->replay) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        rp_free(m);
        int n = m->e->replay(m->e, m->cur, &m->rp, &m->rp_undo, err, sizeof err);
        if (n <= 0) { rp_free(m); say(m, err[0] ? err : "Couldn't ask the server."); break; }
        m->nrp = n;
        m->rp_i = 0;
        rp_doc(m);
        break;
    }
    case C_SHARE_PAGE: {   /* the thread as one web page (roadmap 137): as the Markdown export, the file name asked */
        if (!m->cur || !m->e->share_page) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        char file[400] = "";
        char *pg = m->e->share_page(m->e, m->cur, file, sizeof file);
        if (!pg) { say(m, "Couldn't ask the server."); break; }
        free(m->ex_md);
        m->ex_md = pg;
        input_set(&m->notein, file);
        m->asking_note = 30;
        break;
    }
    case C_EXPORT: {   /* the thread as Markdown (roadmap 126): the file name asked (the server's, from the title), written where c3 tui runs */
        if (!m->cur || !m->e->export_md) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        char file[120] = "";
        char *md = m->e->export_md(m->e, m->cur, file, sizeof file);
        if (!md) { say(m, "Couldn't ask the server."); break; }
        free(m->ex_md);
        m->ex_md = md;
        input_set(&m->notein, file);
        m->asking_note = 25;
        break;
    }
    case C_OVERVIEW: {   /* the changes across projects (roadmap 125): each folder with work not committed; one opens its thread */
        if (!m->e->overview) { say(m, "That needs c3code-server."); break; }
        say(m, "Looking at your projects\xE2\x80\xA6");
        int n = m->e->overview(m->e, m->ov, 40, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "Nothing waiting: every project's work is committed."); break; }
        m->nov = n;
        for (int i = 0; i < n; i++) {
            const EngOvRow *o = &m->ov[i];
            char sp[40] = "";
            if (o->spec_total) snprintf(sp, sizeof sp, " \xC2\xB7 spec %d of %d", o->spec_done, o->spec_total);
            snprintf(m->ov_label[i], sizeof m->ov_label[i], "%.120s%s  \xE2\x80\x94 %.60s \xC2\xB7 %d file%s, +%d \xE2\x88\x92%d%s", o->title, o->busy ? " (working)" : "", o->branch[0] ? o->branch : "?", o->files, o->files == 1 ? "" : "s", o->add, o->del, sp);
            snprintf(m->ov_detail[i], sizeof m->ov_detail[i], "%.190s", o->ci[0] ? o->ci : o->folder);
            m->ov_items[i] = (PalItem){ m->ov_label[i], m->ov_detail[i], i + 1 };
        }
        palette_open(&m->pal, m->ov_items, n);
        m->pal.title = "Changes not committed yet: one to open";
        m->pal_mode = 53;
        break;
    }
    case C_SEARCH: {   /* search inside conversations (roadmap 124): the words asked for, then the threads that say them */
        if (!m->e->search) { say(m, "That needs c3code-server."); break; }
        input_set(&m->notein, m->sh_q);
        m->asking_note = 24;
        break;
    }
    case C_AWAY: {   /* while you were away (roadmap 123): the last one's span to now, in the document view */
        if (!m->e->away) { say(m, "That needs c3code-server."); break; }
        int nothing = 0;
        char *md = m->e->away(m->e, &nothing);
        if (!md) { say(m, "Couldn't ask the server."); break; }
        if (nothing) { say(m, "Nothing happened while you were away."); free(md); break; }
        free(m->ctx_md);
        m->ctx_md = md;
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
        m->ctx_view = 1; m->doc_title = "While you were away";
        break;
    }
    case C_TRI_FIX: case C_TRI_LABEL: {   /* a triage's tickets fixed (a task batch) or labelled on GitHub (roadmap 142): their ids asked */
        if (!m->cur || !m->e->triage_act) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        input_set(&m->notein, "");
        m->asking_note = c == C_TRI_FIX ? 34 : 35;
        break;
    }
    case C_RALPH: case C_TRIAGE_START: {   /* the two kinds of loop straight away (roadmap 141), as the desktop's own commands */
        if (!m->cur || !m->e->loop_start) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        snprintf(m->loop_kind, sizeof m->loop_kind, "%s", c == C_RALPH ? "ralph" : "triage");
        input_set(&m->goalin, "");
        m->asking_goal = 1;
        break;
    }
    case C_TRIAGE: {   /* the thread's last ticket triage (roadmap 141): the table, most urgent first, in the document view */
        if (!m->cur || !m->e->triage) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        char *md = m->e->triage(m->e, m->cur, err, sizeof err);
        if (!md) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        free(m->ctx_md);
        m->ctx_md = md;
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
        m->ctx_view = 1; m->doc_title = "Ticket triage";
        break;
    }
    case C_GH2LIN: case C_LIN2GH: {   /* GitHub and Linear (roadmap 140): a team, or an issue, asked; what happens is said in the thread */
        if (!m->cur || !m->e->linear_spec) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        snprintf(m->lin_body, sizeof m->lin_body, c == C_GH2LIN ? "This repository's open GitHub issues as Linear issues, each once, linked back: which team? Its key, as ENG. Enter to copy, Esc to cancel" : "A Linear issue as an issue here on GitHub, linked both ways: which issue? As ENG-42. Enter to copy, Esc to cancel");
        input_set(&m->notein, "");
        m->asking_note = c == C_GH2LIN ? 32 : 33;
        break;
    }
    case C_LIN_SPEC_SEND: case C_LIN_SPEC_ADD: case C_LIN_DONE: {   /* Linear and the spec; this thread's issue Done (roadmap 122): what happens is said in the thread */
        if (!m->cur || !m->e->linear_spec) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (c == C_LIN_DONE) { if (m->e->linear_spec(m->e, m->cur, 2, NULL, err, sizeof err)) say(m, "Marking it Done in Linear\xE2\x80\xA6"); else say(m, err[0] ? err : "Couldn't ask the server."); break; }
        snprintf(m->lin_body, sizeof m->lin_body, c == C_LIN_SPEC_SEND ? "SPEC.md's open items as new Linear issues, each once (ones from Linear stay there): which team? Its key, as ENG. Enter to send, Esc to cancel" : "A Linear issue's sub-issues as SPEC.md items, ticked when done: which issue? As ENG-42. Enter to add, Esc to cancel");
        input_set(&m->notein, "");
        m->asking_note = c == C_LIN_SPEC_SEND ? 22 : 23;
        break;
    }
    case C_LIN_IMPORT: {   /* Linear's issues into the board (roadmap 119): a team's, or yours; cards in this thread's folder */
        if (!m->cur || !m->e->linear_import) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first: the cards work in its folder."); break; }
        snprintf(m->lin_body, sizeof m->lin_body, "Linear's issues as cards in the board's backlog, in this thread's folder, each once: a team's (its key, as ENG), or empty for yours. Enter to import, Esc to cancel");
        input_set(&m->notein, "");
        m->asking_note = 19;
        break;
    }
    case C_NOTES: {   /* project notes (roadmap 118): a helper's rules from the last exchange; one chosen, edited if you like, kept */
        if (!m->cur || !m->e->notes) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        say(m, "Looking for project notes worth keeping\xE2\x80\xA6");
        int n = m->e->notes(m->e, m->cur, m->nt, 3, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "Nothing new worth keeping this time."); break; }
        m->nnt = n;
        for (int i = 0; i < n; i++) m->nt_items[i] = (PalItem){ m->nt[i], NULL, i + 1 };
        palette_open(&m->pal, m->nt_items, n);
        m->pal.title = "Project notes: one to keep in AGENTS.md";
        m->pal_mode = 50;
        break;
    }
    case C_LINEAR: {   /* Linear (roadmap 116): its key asked for once; then your issues, one started in this thread's folder */
        if (!m->e->linear) { say(m, "That needs c3code-server."); break; }
        char who[120] = "";
        int con = m->e->linear(m->e, NULL, who, sizeof who, err, sizeof err);
        if (con < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!con) {
            snprintf(m->lin_body, sizeof m->lin_body, "Linear: a personal API key (Linear: Settings, Security & access). It's kept on the server for its owner alone, as it is. Enter to connect, Esc to cancel");
            input_set(&m->notein, "");
            m->asking_note = 16;
            break;
        }
        if (!m->cur) { say(m, "Open a thread first: an issue starts in its folder."); break; }
        say(m, "Asking Linear for your issues\xE2\x80\xA6");
        int n = m->e->linear_issues(m->e, m->lin, 50, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "No open issues of yours in Linear."); break; }
        m->nlin = n;
        for (int i = 0; i < n; i++) { snprintf(m->lin_label[i], sizeof m->lin_label[i], "%.40s  %.200s", m->lin[i].ident, m->lin[i].title); m->lin_items[i] = (PalItem){ m->lin_label[i], m->lin[i].state, i + 1 }; }
        palette_open(&m->pal, m->lin_items, n);
        m->pal.title = "Linear: start a thread on one, in this thread's folder";
        m->pal_mode = 49;
        break;
    }
    case C_NOTIFY: {   /* phone notifications from the server (roadmap 115) */
        if (!m->e->notify) { say(m, "That needs c3code-server."); break; }
        if (!m->e->notify(m->e, NULL, &m->nf, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        nf_open(m);
        break;
    }
    case C_AUTOS: {   /* the server's scheduled automations (roadmap 114): listed; one chosen, what to do with it */
        if (!m->e->autos) { say(m, "That needs c3code-server."); break; }
        int n = m->e->autos(m->e, m->au, 32, m->au_file, sizeof m->au_file, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { char w[800]; snprintf(w, sizeof w, "No automations yet: edit %.600s on the server (the desktop's format).", m->au_file); say(m, w); break; }
        m->nau = n;
        for (int i = 0; i < n; i++) {
            const EngAuto *a = &m->au[i];
            if (a->wrong[0]) snprintf(m->au_right[i], sizeof m->au_right[i], "%.40s \xC2\xB7 can't run", a->schedule);
            else if (!a->enabled) snprintf(m->au_right[i], sizeof m->au_right[i], "%.40s \xC2\xB7 off", a->schedule);
            else snprintf(m->au_right[i], sizeof m->au_right[i], "%.40s%s%.40s%s%.120s", a->schedule, a->next[0] ? " \xC2\xB7 next " : "", a->next, a->last[0] ? " \xC2\xB7 last " : "", a->last);
            m->au_items[i] = (PalItem){ a->name, m->au_right[i], i + 1 };
        }
        palette_open(&m->pal, m->au_items, n);
        m->pal.title = "Automations";
        m->pal_mode = 46;
        break;
    }
    case C_NEXT: {   /* what to do next after the last turn (roadmap 111): best first; one chosen is done */
        if (!m->cur || !m->e->next) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int n = m->e->next(m->e, m->cur, m->nx, 5, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "Nothing to suggest now: the next steps come after a turn."); break; }
        m->nnx = n;
        for (int i = 0; i < n; i++) m->nx_items[i] = (PalItem){ m->nx[i].label, NULL, i + 1 };
        palette_open(&m->pal, m->nx_items, n);
        m->pal.title = "What to do next";
        m->pal_mode = 45;
        break;
    }
    case C_PRS: {   /* other people's pull requests (roadmap 107): the list, then what to do with the one chosen */
        if (!m->cur || !m->e->prs) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        say(m, "Asking GitHub for the pull requests\xE2\x80\xA6");
        int n = m->e->prs(m->e, m->cur, m->pr, 50, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "No open pull requests."); break; }
        m->npr = n;
        for (int i = 0; i < n; i++) {
            snprintf(m->pr_label[i], sizeof m->pr_label[i], "#%d %s", m->pr[i].number, m->pr[i].title);
            m->pr_items[i] = (PalItem){ m->pr_label[i], m->pr[i].about, i + 1 };
        }
        palette_open(&m->pal, m->pr_items, n);
        m->pal.title = "Pull requests";
        m->pal_mode = 43;
        break;
    }
    case C_CI: case C_CI_FIX:   /* a branch's CI checks (roadmap 105): asked, or the failing ones to the agent; the thread says what happens */
        if (!m->cur || !m->e->ci) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->ci(m->e, m->cur, c == C_CI_FIX, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        say(m, c == C_CI ? "Checking CI for this branch: the thread says what GitHub answers." : "The failing checks went to the agent, with their logs.");
        break;
    case C_REASONING:   /* the agent's reasoning in the conversation (roadmap 103): kept by the server, shown when you ask, as the desktop's Show reasoning */
        m->e->show_reasoning = !m->e->show_reasoning;
        load_thread(m);
        say(m, m->e->show_reasoning ? "Showing the agent's reasoning in the conversation." : "The agent's reasoning is hidden.");
        break;
    case C_REPO_ADD: case C_REPO_REMOVE: {   /* a thread's other repositories (roadmap 101): the folder asked for; the thread says what changed */
        char now[1100] = "";
        if (!m->cur || !m->e->repos) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->repos(m->e, m->cur, NULL, NULL, now, sizeof now, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (c == C_REPO_REMOVE && !now[0]) { say(m, "This thread works only in its folder."); break; }
        if (c == C_REPO_REMOVE) {
            const char *last = strrchr(now, '\n');
            snprintf(m->repos_body, sizeof m->repos_body, "It also works in:\n%s\nWhich to stop working in? Enter to remove it, Esc to cancel", now);
            input_set(&m->notein, last ? last + 1 : now);
        } else {
            snprintf(m->repos_body, sizeof m->repos_body, "%s%s%sThe folder's full path on the server's computer: Claude Code and Codex may write there as in its folder. Enter to add it, Esc to cancel", now[0] ? "It also works in:\n" : "", now, now[0] ? "\n" : "");
            input_set(&m->notein, "");
        }
        m->asking_note = c == C_REPO_ADD ? 9 : 10;
        break;
    }
    case C_CD_TRUST:   /* ...a folder it asked to be trusted in: trusted, and it moves; the thread says it */
        if (!m->cur || !m->e->cd_trust) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->cd_trust(m->e, m->cur, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        say(m, "Trusted: Claude Code moves there, and the thread says it.");
        break;
    case C_FAST: {   /* Fast, chosen for the thread (roadmap 89b): what the agent says of it comes in the thread */
        int now = 0;
        if (!m->cur || !m->e->fast) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        if (!m->e->fast(m->e, m->cur, &now, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        say(m, now ? "Fast is on for this thread: the thread says when the agent runs fast, or why it doesn't." : "Fast is off for this thread.");
        break;
    }
    case C_FALLBACK: {   /* another model when Claude's fails (roadmap 90b): the server's, for every Claude thread there */
        if (!m->e->fallbacks) { say(m, "That needs c3code-server."); break; }
        char curf[96];
        int n = m->e->fallbacks(m->e, m->fb, 16, curf, sizeof curf, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        m->nfb = n;
        snprintf(m->fb_label[0], sizeof m->fb_label[0], "None: the turn stops%s", curf[0] ? "" : " (now)");
        m->fb_items[0] = (PalItem){ m->fb_label[0], NULL, 1 };
        for (int i = 0; i < n; i++) {
            snprintf(m->fb_label[i + 1], sizeof m->fb_label[i + 1], "Go on with %s%s", m->fb[i].name, !strcmp(m->fb[i].value, curf) ? " (now)" : "");
            m->fb_items[i + 1] = (PalItem){ m->fb_label[i + 1], NULL, i + 2 };
        }
        palette_open(&m->pal, m->fb_items, n + 1);
        m->pal.title = "Another model when Claude's fails";
        m->pal_mode = 42;
        break;
    }
    case C_COMPACT: {   /* where Claude Code compacts, chosen for the thread (roadmap 86b) */
        if (!m->cur || !m->e->compacts) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        char curc[12];
        int n = m->e->compacts(m->e, m->cur, m->cmp, 8, curc, sizeof curc, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "Only Claude Code's threads choose where it compacts."); break; }
        m->ncmp = n;
        for (int i = 0; i < n; i++) {
            snprintf(m->cmp_label[i], sizeof m->cmp_label[i], "%s%s", m->cmp[i].words, !strcmp(m->cmp[i].value, curc) ? " (now)" : "");
            if (m->cmp_label[i][0] >= 'a' && m->cmp_label[i][0] <= 'z') m->cmp_label[i][0] -= 32;
            m->cmp_items[i] = (PalItem){ m->cmp_label[i], NULL, i + 1 };
        }
        palette_open(&m->pal, m->cmp_items, n);
        m->pal.title = "Where Claude Code compacts";
        m->pal_mode = 41;
        break;
    }
    case C_MCP_FIX: {   /* an MCP server in trouble: the fixes (roadmap 54b) */
        if (!m->cur || !m->e->mcp_list) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int can_off = 0, n = m->e->mcp_list(m->e, m->cur, m->mf, 8, &can_off, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "No MCP server needs fixing in this thread."); break; }
        m->nmf = n; m->mf_n = 0;
        for (int i = 0; i < n && m->mf_n < 21; i++) {
            if (m->mf[i].link[0]) { snprintf(m->mf_label[m->mf_n], 200, "Paste where signing in to %.79s ended\xE2\x80\xA6", m->mf[i].name); m->mf_what[m->mf_n] = 4; m->mf_srv[m->mf_n++] = i; }
            if (!strcmp(m->mf[i].state, "needs-signin")) { snprintf(m->mf_label[m->mf_n], 200, "Sign in to the MCP server %.79s", m->mf[i].name); m->mf_what[m->mf_n] = 1; m->mf_srv[m->mf_n++] = i; }
            snprintf(m->mf_label[m->mf_n], 200, "Start the MCP server %.79s again", m->mf[i].name); m->mf_what[m->mf_n] = 2; m->mf_srv[m->mf_n++] = i;
            if (can_off) { snprintf(m->mf_label[m->mf_n], 200, "Turn the MCP server %.79s off for this session", m->mf[i].name); m->mf_what[m->mf_n] = 3; m->mf_srv[m->mf_n++] = i; }
        }
        for (int i = 0; i < m->mf_n; i++) m->mf_items[i] = (PalItem){ m->mf_label[i], NULL, i + 1 };
        palette_open(&m->pal, m->mf_items, m->mf_n);
        m->pal.title = "Fix an MCP server";
        m->pal_mode = 18;
        break;
    }
    case C_TASK_OUT: {   /* its background tasks: one chosen, its output shown, asked again while it runs (roadmap 60b) */
        if (!m->cur || !m->e->bg_tasks || !m->e->task_output) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int n = m->e->bg_tasks(m->e, m->cur, m->bt, 12, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        { int o = 0; for (int i = 0; i < n; i++) if (strcmp(m->bt[i].kind, "Codex subagent") && strcmp(m->bt[i].kind, "Codex command")) m->bt[o++] = m->bt[i]; n = o; }   /* (a Codex subagent has no output file: roadmap 93; nor a Codex command, 98) */
        if (!n) { say(m, "No background task is running in this thread."); break; }
        m->nbt = n;
        for (int i = 0; i < n; i++) {
            snprintf(m->bt_label[i], sizeof m->bt_label[i], "%s%s%s", m->bt[i].desc, m->bt[i].kind[0] ? " \xC2\xB7 " : "", m->bt[i].kind);
            m->bt_items[i] = (PalItem){ m->bt_label[i], "Enter shows its output", i + 1 };
        }
        palette_open(&m->pal, m->bt_items, n);
        m->pal.title = "Show a background task's output";
        m->pal_mode = 20;
        break;
    }
    case C_STOP_TASK: {   /* its background tasks: one chosen is stopped, and its end says so (roadmap 56b) */
        if (!m->cur || !m->e->bg_tasks) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        int n = m->e->bg_tasks(m->e, m->cur, m->bt, 12, err, sizeof err);
        if (n < 0) { say(m, err[0] ? err : "Couldn't ask the server."); break; }
        if (!n) { say(m, "No background task is running in this thread."); break; }
        m->nbt = n;
        for (int i = 0; i < n; i++) {
            snprintf(m->bt_label[i], sizeof m->bt_label[i], "%s%s%s%s", m->bt[i].desc, m->bt[i].kind[0] ? " \xC2\xB7 " : "", m->bt[i].kind, m->bt[i].stopping ? " \xC2\xB7 stopping\xE2\x80\xA6" : "");
            m->bt_items[i] = (PalItem){ m->bt_label[i], m->bt[i].stopping ? "already stopping" : "Enter stops it", i + 1 };
        }
        palette_open(&m->pal, m->bt_items, n);
        m->pal.title = "Stop a background task";
        m->pal_mode = 17;
        break;
    }
    case C_TRACES: {   /* each turn as an OpenTelemetry span, on the server (the owner's): recorded or not, with content or not */
        int rec = 0, con = 0, days = 0;
        if (!m->e->traces || !m->e->traces(m->e, -1, -1, &rec, &con, &days, err, sizeof err)) { say(m, m->e->traces ? (err[0] ? err : "Couldn't ask the server.") : "Traces need c3code-server."); break; }
        static PalItem tr_items[2];
        tr_items[0] = (PalItem){ rec ? "Stop recording turns" : "Record each turn", NULL, 1 };
        tr_items[1] = (PalItem){ con ? "Leave out prompts and outputs" : "Include prompts and outputs (they can hold code and secrets)", NULL, 2 };
        m->tr_rec = rec;
        m->tr_con = con;
        palette_open(&m->pal, tr_items, 2);
        snprintf(m->tr_title, sizeof m->tr_title, "Traces: %s, %s; %d day%s kept", rec ? "recorded" : "not recorded", con ? "with content" : "without content", days, days == 1 ? "" : "s");
        m->pal.title = m->tr_title;
        m->pal_mode = 7;
        break;
    }
    case C_GOAL:   /* a goal (work/goal_core): its objective; it runs in its own worktree, from this thread's project */
        if (!m->cur || !m->e->loop_start) { say(m, m->cur ? "Goals need c3code-server." : "Open a thread in the project first."); break; }
        snprintf(m->loop_kind, sizeof m->loop_kind, "goal");
        input_set(&m->goalin, "");
        m->asking_goal = 1;
        break;
    case C_LOOP_START: {   /* which kind, then the goal (or, for QA, the test command) */
        static const PalItem kinds[] = { { "Custom: a goal, iterated until it's done", NULL, 1 }, { "Understand \xE2\x86\x92 Plan \xE2\x86\x92 Execute \xE2\x86\x92 Reflect", NULL, 2 },
                                         { "QA: until the tests pass", NULL, 3 }, { "Ralph: the same prompt, a fresh session each time", NULL, 4 },
                                         { "Ticket triage: pasted tickets, or the repository's GitHub issues", NULL, 5 } };   /* (4, 5: roadmap 141) */
        if (!m->cur || !m->e->loop_start) break;
        palette_open(&m->pal, kinds, 5);
        m->pal.title = "Which kind of loop?";
        m->pal_mode = 3;
        break;
    }
    case C_UNDO:   /* it asks first, as the desktop does */
        if (!m->cur || !m->e->undo) break;
        m->ud_modal = (Modal){ "Undo", "Undo the last turn? Its files go back to how they were before it; Redo brings them back.", { "Undo", "Cancel" }, 2, 1 };
        m->undoing = 1;
        break;
    case C_REDO:   /* the undo, undone: no question (it puts back what the undo replaced) */
        if (m->cur && m->e->undo && !m->e->undo(m->e, m->cur, 1, err, sizeof err)) say(m, err[0] ? err : "Couldn't redo.");
        break;
    case C_INTENT: {   /* what the request asked for */
        const EngThread *t = find(m, m->cur);
        switch (m->intent.kind) {
        case IN_NEW_THREAD: {
            int nid = 0;
            const char *agent = m->intent.agent >= 0 ? k_agents_lc[m->intent.agent] : t ? t->agent : "claude";
            char lc[40];
            snprintf(lc, sizeof lc, "%s", agent);
            for (char *ch = lc; *ch; ch++) if (*ch >= 'A' && *ch <= 'Z') *ch += 32;
            if (m->e->create(m->e, t ? t->folder : ".", lc, &nid, err, sizeof err)) { open_thread(m, nid); input_set(&m->in, m->intent.arg); m->focus = F_COMPOSER; }
            else say(m, err[0] ? err : "Couldn't start it.");
            break;
        }
        case IN_REVIEW: run_command(m, C_REVIEW, quit); if (m->review) { m->explaining = 1; free(m->explain_md); m->explain_md = m->e->explain ? m->e->explain(m->e, m->cur) : NULL; m->elines_w = 0; } break;
        case IN_OUTLINE: run_command(m, C_OUTLINE, quit); break;
        case IN_CONTEXT: run_command(m, C_CONTEXT, quit); break;
        case IN_STOP: run_command(m, C_STOP, quit); break;
        case IN_REWIND: {   /* before the last request: asked first */
            free(m->reqs);
            m->reqs = NULL;
            m->nreqs = m->cur && m->e->requests ? m->e->requests(m->e, m->cur, &m->reqs) : 0;
            if (m->nreqs <= 0) { say(m, "Nothing to rewind to yet."); break; }
            m->rewind_entry = m->nreqs - 1;
            rw_ask(m);
            break;
        }
        case IN_COMMIT: run_command(m, C_REVIEW, quit); if (m->review && m->nchg > 0) { m->asking_commit = 1; input_set(&m->commitmsg, m->intent.arg); } break;
        }
        break;
    }
    default:
        if (c >= C_PLUGIN && c < C_PLUGIN + m->npcmd) {   /* a plugin's command: trust first (once per manifest), then on the server */
            const EngPlugCmd *pc = &m->pcmd[c - C_PLUGIN];
            int r = m->e->plugin_run(m->e, m->cur, pc->plugin, pc->index, 0, m->pg_q, sizeof m->pg_q);
            if (r == 2) { m->pg_modal = (Modal){ "A plugin", m->pg_q, { "Run it", "Cancel" }, 2, 1 }; m->plug_asking = c - C_PLUGIN + 1; }
            else say(m, m->pg_q[0] ? m->pg_q : r ? "Running\xE2\x80\xA6" : "Couldn't run it.");
        }
        break;
    case C_SUGGEST: case C_SUGGEST + 1: case C_SUGGEST + 2: {   /* a suggested task, into the composer */
        const EngThread *t = find(m, m->cur);
        const char *tasks[3];
        starter_tasks(t ? t->kind : "", tasks);
        input_set(&m->in, tasks[c - C_SUGGEST]);
        m->focus = F_COMPOSER;
        break;
    }
    case C_CONTEXT:
        free(m->ctx_md);
        m->ctx_md = m->cur && m->e->context ? m->e->context(m->e, m->cur) : NULL;
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
        m->ctx_view = 1; m->doc_title = "What's in the context";
        break;
    case C_HOOKS:   /* the same document view: which hooks run, the agent's own list (roadmap 62b) */
        if (!m->cur || !m->e->hooks) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        free(m->ctx_md);
        m->ctx_md = m->e->hooks(m->e, m->cur);
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
        m->ctx_view = 1; m->doc_title = "Which hooks run here";
        break;
    case C_INSIGHTS:   /* the same document view: every turn's tokens, cache use and cost (roadmap 110) */
        if (!m->cur || !m->e->insights) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        free(m->ctx_md);
        m->ctx_md = m->e->insights(m->e, m->cur);
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
        m->ctx_view = 1; m->doc_title = "Cost and cache";
        break;
    case C_PERMS:   /* the same document view: what the agent may do here, its own answer (roadmap 65b) */
        if (!m->cur || !m->e->permissions) { say(m, m->cur ? "That needs c3code-server." : "Open a thread first."); break; }
        free(m->ctx_md);
        m->ctx_md = m->e->permissions(m->e, m->cur);
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
        m->ctx_view = 1; m->doc_title = "What the agent may do here";
        break;
    case C_OUTLINE:   /* the same document view: the outline */
        free(m->ctx_md);
        m->ctx_md = m->cur && m->e->outline ? m->e->outline(m->e, m->cur) : NULL;
        m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
        m->ctx_view = 1; m->doc_title = "Outline";
        break;
    case C_REWIND: {   /* your requests, newest first, to pick one */
        free(m->reqs);
        m->reqs = NULL;
        m->nreqs = m->cur && m->e->requests ? m->e->requests(m->e, m->cur, &m->reqs) : 0;
        if (m->nreqs <= 0) { say(m, "Nothing to rewind to yet."); break; }
        int k = 0;
        for (int i = m->nreqs - 1; i >= 0 && k < 64; i--, k++) {
            snprintf(m->req_labels[k], sizeof m->req_labels[k], "%.85s", m->reqs[i].text);
            for (char *ch = m->req_labels[k]; *ch; ch++) if (*ch == '\n') *ch = ' ';
            m->req_items[k] = (PalItem){ m->req_labels[k], NULL, i + 1 };
        }
        palette_open(&m->pal, m->req_items, k);
        m->pal.title = "Rewind to before which request?";
        m->pal_mode = 2;
        break;
    }
    case C_SPENDING: m->sp_ok = m->e->spending && m->e->spending(m->e, &m->sp); m->spending = 1;
        m->plans_ok = m->e->plans && m->e->plans(m->e, m->plans, sizeof m->plans, &m->plans_asking); m->plans_tick = 0; break;   /* (asked: they answer in a moment, roadmap 58b) */
    case C_REVIEW: if (m->cur) { m->review = 1; m->rlv.sel = 0; m->rf_sel = -1; review_load(m); } else say(m, "Open a thread first."); break;
    case C_FINDINGS: findings_list(m); break;
    }
}

int ms_key(MainScreen *m, const TermKey *k)
{
    int quit = 0;
    char err[200] = "";
    int act = keymap_action(&m->km, k);
    if (act == A_QUIT) return 0;   /* always: even over a question */
    if (m->help) { m->help = 0; return 1; }   /* any key closes the list of keys */
    if (m->ask_for == m->cur && m->cur && m->ask_filling) {   /* an MCP server's form: one field after another */
        if (k->key == K_ESC) { m->ask_filling = 0; return 1; }   /* back to the question */
        if (input_key(&m->askin, k) == 2) {
            snprintf(m->ask_val[m->ask_fi], sizeof m->ask_val[0], "%s", m->askin.buf ? m->askin.buf : "");
            if (++m->ask_fi >= m->askf.n) ask_send(m, "accept");
            else ask_field_start(m);
        }
        return 1;
    }
    if (m->ask_for == m->cur && m->cur && !m->ask_hidden && !m->appr_for) {   /* an MCP server's question comes first */
        int r = modal_key(&m->ask_modal, k);
        if (r == -2) { m->ask_hidden = 1; say(m, "Question hidden: Alt+N to come back to it."); }
        else if (r >= 0) {
            const char *a = m->ask_modal.nb == 2 ? (r == 0 ? "decline" : "cancel") : r == 1 ? "decline" : r == 2 ? "cancel" : "accept";
            if (!strcmp(a, "accept") && !m->ask.url_mode && m->askf.n) { m->ask_filling = 1; m->ask_fi = 0; memset(m->ask_val, 0, sizeof m->ask_val); ask_field_start(m); }
            else ask_send(m, a);
        }
        return 1;
    }
    if (m->asking_tx) {   /* trace export: one field after another */
        if (k->key == K_ESC) { m->asking_tx = 0; for (int i = 0; i < 6; i++) memset(m->tx_val[i], 0, sizeof m->tx_val[i]); input_set(&m->txin, ""); return 1; }
        if (input_key(&m->txin, k) == 2) {
            snprintf(m->tx_val[m->tx_fi], sizeof m->tx_val[0], "%s", m->txin.buf ? m->txin.buf : "");
            if (m->txin.buf) memset(m->txin.buf, 0, m->txin.len);
            input_set(&m->txin, "");
            if (++m->tx_fi >= m->tx_nf) tx_submit(m);
        }
        return 1;
    }
    if (m->asking_goal) {   /* a loop's goal (or check) */
        if (k->key == K_ESC) { m->asking_goal = 0; return 1; }
        if (input_key(&m->goalin, k) == 2) {
            int qa = !strcmp(m->loop_kind, "qa");
            const char *txt = m->goalin.buf ? m->goalin.buf : "";
            char tks[4000];
            if (!strcmp(m->loop_kind, "triage")) { ps_split(txt, tks, sizeof tks); txt = tks; }   /* (" ;; " between tickets: one a line) */
            if (m->e->loop_start(m->e, m->cur, m->loop_kind, qa ? NULL : txt, qa ? txt : NULL, err, sizeof err)) {
                m->asking_goal = 0;
                run_command(m, C_LOOPS, &quit);   /* there it is */
            } else say(m, err[0] ? err : "Couldn't start the loop.");
        }
        return 1;
    }
    if (m->tv_view) {   /* the trace viewer: choose a turn, its timeline; a, p, d go round the agents, projects and days; f only what failed */
        if (k->key == K_ESC) { m->tv_view = 0; return 1; }
        if (k->key == K_UP && m->tv_sel > 0) m->tv_sel--;
        else if (k->key == K_DOWN && m->tv_sel + 1 < m->tv.n) m->tv_sel++;
        else if (k->key == K_PGUP) m->tv_sel = m->tv_sel > 10 ? m->tv_sel - 10 : 0;
        else if (k->key == K_PGDN) m->tv_sel = m->tv_sel + 10 < m->tv.n ? m->tv_sel + 10 : (m->tv.n ? m->tv.n - 1 : 0);
        else if (k->key == K_ENTER && m->tv_sel < m->tv.n && m->e->trace_turn) {   /* its timeline, in the document view */
            free(m->ctx_md);
            m->ctx_md = m->e->trace_turn(m->e, m->tv.t[m->tv_sel].trace_id, m->tv.t[m->tv_sel].day);
            if (m->ctx_md) { m->tv_view = 0; m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0; m->ctx_view = 1; m->doc_title = "Trace"; }
            else say(m, "That turn isn't there any more.");
        } else if (k->key == K_CHAR && !k->mods && (k->ch == 'a' || k->ch == 'p' || k->ch == 'd')) {   /* the next one round (then any) */
            int n = k->ch == 'a' ? m->tv.nagents : k->ch == 'p' ? m->tv.nprojects : m->tv.ndays, at = -1;
            char *cur = k->ch == 'a' ? m->tv_agent : k->ch == 'p' ? m->tv_project : m->tv_day;
            size_t cap = k->ch == 'a' ? sizeof m->tv_agent : k->ch == 'p' ? sizeof m->tv_project : sizeof m->tv_day;
            for (int i = 0; i < n; i++) if (!strcmp(cur, k->ch == 'a' ? m->tv.agents[i] : k->ch == 'p' ? m->tv.projects[i] : m->tv.days[i])) at = i;
            snprintf(cur, cap, "%s", at + 1 < n ? (k->ch == 'a' ? m->tv.agents[at + 1] : k->ch == 'p' ? m->tv.projects[at + 1] : m->tv.days[at + 1]) : "");
            m->tv_sel = 0;
            run_command(m, C_TV, &quit);
        } else if (k->key == K_CHAR && !k->mods && k->ch == 'f') { m->tv_failed = !m->tv_failed; m->tv_sel = 0; run_command(m, C_TV, &quit); }
        else if (k->key == K_CHAR && !k->mods && k->ch == 'r') run_command(m, C_TV, &quit);
        return 1;
    }
    if (m->loops_view) {   /* the loops: choose, pause or resume, stop, a new one */
        if (k->key == K_ESC) { m->loops_view = 0; return 1; }
        if (k->key == K_UP && m->lsel > 0) m->lsel--;
        else if (k->key == K_DOWN && m->lsel + 1 < m->nlp) m->lsel++;
        else if (k->key == K_CHAR && !k->mods && (k->ch == 'p' || k->ch == 's') && m->lsel < m->nlp) {
            if (!m->e->loop_act(m->e, m->lp[m->lsel].id, k->ch == 's', err, sizeof err)) say(m, err[0] ? err : "Couldn't.");
            run_command(m, C_LOOPS, &quit);
        } else if (k->key == K_CHAR && !k->mods && k->ch == 'n') { m->loops_view = 0; run_command(m, C_LOOP_START, &quit); }
        else if (k->key == K_CHAR && !k->mods && k->ch == 'b' && m->lsel < m->nlp && m->lp[m->lsel].is_goal && m->e->goal_checkpoints && m->e->act) {   /* back to a checkpoint (roadmap 160) */
            const EngLoop *L = &m->lp[m->lsel];
            if (!strcmp(L->state, "working") || !strcmp(L->state, "starting") || !strcmp(L->state, "checking")) { say(m, "Pause the goal first (p)."); return 1; }
            m->ngcp = m->e->goal_checkpoints(m->e, L->id, m->gcp, 64);
            if (!m->ngcp) { say(m, "This goal has no checkpoints yet."); return 1; }
            m->gcp_loop = L->id;
            for (int i = 0; i < m->ngcp; i++) {
                const EngCheckpoint *c = &m->gcp[i];
                char ck[40] = "";
                if (c->total > 0) snprintf(ck, sizeof ck, " \xC2\xB7 %d of %d checks", c->passed, c->total);
                snprintf(m->gcp_labels[i], sizeof m->gcp_labels[i], "%d. Turn %d \xC2\xB7 %.15s%s%s%.180s", c->n, c->turn, c->sha, ck, c->text[0] ? " \xE2\x80\x94 " : "", c->text);
                m->gcp_items[i] = (PalItem){ m->gcp_labels[i], NULL, i + 1 };
            }
            m->loops_view = 0;
            palette_open(&m->pal, m->gcp_items, m->ngcp);
            m->pal.title = "Go back to which checkpoint?";
            m->pal_mode = 64;
        }
        else if (k->key == K_CHAR && !k->mods && k->ch == 'r' && m->lsel < m->nlp && m->lp[m->lsel].is_goal && m->e->loop_report) {   /* a goal's report, in the document view */
            free(m->ctx_md);
            m->ctx_md = m->e->loop_report(m->e, m->lp[m->lsel].id);
            if (m->ctx_md) { m->loops_view = 0; m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0; m->ctx_view = 1; m->doc_title = "Goal"; }
            else say(m, "No report.");
        }
        return 1;
    }
    if (m->yn_on) {   /* one question, then one call (roadmap 159) */
        int r = modal_key(&m->yn, k);
        if (r == 0) {
            char w[400] = "";
            int ok = m->e->act(m->e, m->yn_path, m->yn_json, w, sizeof w);
            say(m, ok ? (w[0] ? w : m->yn_done) : (w[0] ? w : "Couldn't ask the server."));
        }
        if (r != -1) m->yn_on = 0;
        return 1;
    }
    if (m->plug_asking) {   /* "Run the plugin ...? It runs this on ..." */
        int r = modal_key(&m->pg_modal, k);
        if (r == 0 && m->plug_asking > 0 && m->plug_asking - 1 < m->npcmd) {
            const EngPlugCmd *pc = &m->pcmd[m->plug_asking - 1];
            char msg[400] = "";
            int ok = m->e->plugin_run(m->e, m->cur, pc->plugin, pc->index, 1, msg, sizeof msg);
            say(m, msg[0] ? msg : ok ? "Running\xE2\x80\xA6" : "Couldn't run it.");
        }
        if (r != -1) m->plug_asking = 0;
        return 1;
    }
    if (m->asking_flow) {   /* the commit message: Enter commits (and pushes, and opens the pull request) */
        if (k->key == K_ESC) { m->asking_flow = 0; return 1; }
        if (input_key(&m->flowin, k) == 2) {
            int pr = m->asking_flow == 2;
            if (m->e->commit_flow(m->e, m->cur, pr ? "pr" : "push", m->flowin.buf ? m->flowin.buf : "", err, sizeof err)) {
                say(m, pr ? "Committing, pushing and opening a pull request\xE2\x80\xA6" : "Committing and pushing\xE2\x80\xA6");
                m->asking_flow = 0;
            } else say(m, err[0] ? err : "Couldn't commit.");
        }
        return 1;
    }
    if (m->pack_asking) {   /* "Add it?" (1); the list (2) */
        int r = modal_key(&m->pk_ask, k);
        if (r != -1 && m->pack_asking == 1) {
            char msg[400] = "";
            int ok = m->e->packs(m->e, r == 0 ? "accept" : "reject", NULL, 0, msg, sizeof msg);
            say(m, msg[0] ? msg : ok ? "Done." : "Couldn't add it.");
        }
        if (r != -1) m->pack_asking = 0;
        return 1;
    }
    if (m->asking_pack) {   /* a team pack: where it is (fetched: what it brings), or which to remove */
        if (k->key == K_ESC) { m->asking_pack = 0; return 1; }
        if (input_key(&m->packin, k) == 2 && m->packin.buf && *m->packin.buf) {
            if (m->asking_pack == 1) {
                say(m, "Fetching the team pack\xE2\x80\xA6");
                if (m->e->packs(m->e, "fetch", m->packin.buf, 0, m->pk_text, sizeof m->pk_text)) { m->pk_ask = (Modal){ "A team pack", m->pk_text, { "Yes, add it", "No" }, 2, 0 }; m->pack_asking = 1; m->asking_pack = 0; }
                else say(m, m->pk_text[0] ? m->pk_text : "Couldn't fetch it.");
            } else {
                char msg[300] = "";
                if (m->e->packs(m->e, "remove", m->packin.buf, 0, msg, sizeof msg)) { say(m, msg); m->asking_pack = 0; }
                else say(m, msg[0] ? msg : "Couldn't remove it.");
            }
        }
        return 1;
    }
    if (m->si_shown) { if (modal_key(&m->si_modal, k) != -1) m->si_shown = 0; return 1; }
    if (m->to_shown) { if (k->key == K_ESC || modal_key(&m->to_modal, k) != -1) m->to_shown = 0; return 1; }   /* a background task's output (roadmap 60b) */   /* the sign-in's link and code (roadmap 52b) */
    if (m->person_shown) {   /* a teammate's link, shown once */
        if (modal_key(&m->person_modal, k) != -1) m->person_shown = 0;
        return 1;
    }
    if (m->asking_note) {   /* a comment; a teammate's name */
        if (k->key == K_ESC) { m->asking_note = 0; memset(m->nf_tok, 0, sizeof m->nf_tok); return 1; }
        if (input_key(&m->notein, k) == 2 && (m->asking_note == 4 || m->asking_note == 12 || m->asking_note == 17 || m->asking_note == 19 || m->asking_note == 28 || m->asking_note == 29 || (m->notein.buf && *m->notein.buf))) {
            if (m->asking_note == 36) {   /* a local model endpoint (roadmap 159): "name kind address [key]" */
                char nm[48] = "", kd[24] = "", url[300] = "", key[200] = "", js[1300], jn[120], ju[640], jk[420];
                int got = sscanf(m->notein.buf ? m->notein.buf : "", "%47s %23s %299s %199s", nm, kd, url, key);
                if (got < 3) say(m, "Its name, kind and address, with spaces between: as box ollama http://192.168.1.5:11434");
                else if (strcmp(kd, "ollama") && strcmp(kd, "lmstudio") && strcmp(kd, "openai")) say(m, "The kind: ollama, lmstudio or openai.");
                else {
                    char w[400] = "";
                    jstr(jn, sizeof jn, nm); jstr(ju, sizeof ju, url); jstr(jk, sizeof jk, key);
                    snprintf(js, sizeof js, "{\"name\":%s,\"kind\":\"%s\",\"url\":%s%s%s}", jn, kd, ju, got > 3 ? ",\"key\":" : "", got > 3 ? jk : "");
                    if (m->e->act(m->e, "/api/local/add", js, w, sizeof w)) { char d[200]; snprintf(d, sizeof d, "Added %s: Ctrl+K > Local models: use one on this thread", nm); say(m, d); m->asking_note = 0; }
                    else say(m, w[0] ? w : "Couldn't ask the server.");
                }
            } else
            if (m->asking_note == 21) {   /* the thread as a saved prompt (roadmap 120) */
                char saved[80] = "";
                if (m->e->prompts_save(m->e, m->cur, m->notein.buf ? m->notein.buf : "", saved, sizeof saved, err, sizeof err)) { char w[200]; m->asking_note = 0; snprintf(w, sizeof w, "Saved as the prompt \xE2\x80\x9C%s\xE2\x80\x9D: type / to use it.", saved); say(m, w); }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 26) {   /* the model's name, to resend with (roadmap 128) */
                char w[200];
                if (m->e->resend(m->e, m->cur, m->notein.buf, err, sizeof err)) { m->asking_note = 0; snprintf(w, sizeof w, "Sent again with %.120s, for this turn only.", m->notein.buf); say(m, w); }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 31) {   /* a background process's command (roadmap 139) */
                char w[1200];
                int n = m->e->proc_start(m->e, m->cur, m->notein.buf ? m->notein.buf : "", err, sizeof err);
                if (n) { m->asking_note = 0; snprintf(w, sizeof w, "Started `%.900s`: its output in \"Background processes\" (Ctrl+K).", m->notein.buf); say(m, w); }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 29) {   /* one project setting (roadmap 135) */
                static const char *const nm[5] = { "worktree setup", "files to copy", "after-turn commands", "before-commit command", "webhook" };
                char lines[1600], w[200];
                if (m->ps_field >= 4) { const char *v = m->notein.buf ? m->notein.buf : ""; while (*v == ' ') v++; snprintf(lines, sizeof lines, "%s", v); for (char *x2 = lines + strlen(lines); x2 > lines && x2[-1] == ' '; ) *--x2 = 0; }   /* (roadmap 136: one line) */
                else ps_split(m->notein.buf ? m->notein.buf : "", lines, sizeof lines);
                if (m->ps_field == 5) {   /* the daily budget (roadmap 136) */
                    if (m->e->proj_settings(m->e, m->cur, 6, lines, &m->ps, err, sizeof err)) {
                        m->asking_note = 0;
                        if (m->ps.budget[0]) snprintf(w, sizeof w, "The project's daily budget: $%s ($%.2f spent today).", m->ps.budget, m->ps.spent_today);
                        else snprintf(w, sizeof w, "The project has no daily budget now.");
                        say(m, w);
                    } else say(m, err[0] ? err : "Couldn't ask the server.");
                } else if (m->e->proj_settings(m->e, m->cur, m->ps_field == 4 ? 5 : m->ps_field, lines, &m->ps, err, sizeof err)) { m->asking_note = 0; snprintf(w, sizeof w, "Saved the project's %s%s.", nm[m->ps_field], lines[0] ? "" : ": none"); say(m, w); }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 28) {   /* model routing's two models (roadmap 134) */
                static const char *const ids[9] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };
                char q[100] = "", d[100] = "", w[300];
                const char *b2 = m->notein.buf ? m->notein.buf : "", *cm = strchr(b2, ',');
                size_t ql = cm ? (size_t)(cm - b2) : strlen(b2);
                snprintf(q, sizeof q, "%.*s", (int)(ql < 99 ? ql : 99), b2);
                if (cm) snprintf(d, sizeof d, "%.99s", cm + 1);
                for (char *x2 = q + strlen(q); x2 > q && x2[-1] == ' '; ) *--x2 = 0;
                char *dd = d; while (*dd == ' ') dd++;
                for (char *x2 = dd + strlen(dd); x2 > dd && x2[-1] == ' '; ) *--x2 = 0;
                if (m->e->routing(m->e, ids[m->rt_agent], 1, q, 0, dd, 0, err, sizeof err)) {
                    m->asking_note = 0;
                    snprintf(w, sizeof w, "Model routing for %s: quick %s, deep %s.", m->xr_items[m->rt_agent].label, q[0] ? q : "its own default", dd[0] ? dd : "its own default");
                    say(m, w);
                } else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 25 || m->asking_note == 27 || m->asking_note == 30) {   /* (30: the web page, roadmap 137) */   /* the export's file (roadmap 126), or the spending's CSV (130) */
                FILE *f = m->ex_md ? fopen(m->notein.buf, "wb") : NULL;
                if (!f) say(m, "Couldn't write that file: another name?");
                else {
                    fputs(m->ex_md, f);
                    fclose(f);
                    char w[1300];   /* where it went, whole: c3 tui's folder before a relative name (no realpath: C11, and this builds for Windows too) */
                    const char *nb = m->notein.buf;
                    int whole = nb[0] == '/' || nb[0] == '\\' || (nb[0] && nb[1] == ':');
                    snprintf(w, sizeof w, "Exported to %.600s%s%.590s", whole ? "" : m->folder_default, whole ? "" : "/", nb);
                    free(m->ex_md);
                    m->ex_md = NULL;
                    m->asking_note = 0;
                    say(m, w);
                }
            } else if (m->asking_note == 24) {   /* search inside conversations (roadmap 124) */
                snprintf(m->sh_q, sizeof m->sh_q, "%s", m->notein.buf ? m->notein.buf : "");
                int n = m->e->search(m->e, m->sh_q, m->sh, 30, err, sizeof err);
                if (n < 0) say(m, err[0] ? err : "Couldn't ask the server.");
                else if (!n) { m->asking_note = 0; say(m, "No conversation says it."); }
                else {
                    m->asking_note = 0;
                    m->nsh = n;
                    for (int i = 0; i < n; i++) {
                        snprintf(m->sh_label[i], sizeof m->sh_label[i], "%.150s  \xE2\x80\x94 %.90s", m->sh[i].title, m->sh[i].snippet);
                        snprintf(m->sh_detail[i], sizeof m->sh_detail[i], "%d time%s", m->sh[i].hits, m->sh[i].hits == 1 ? "" : "s");
                        m->sh_items[i] = (PalItem){ m->sh_label[i], m->sh_detail[i], i + 1 };
                    }
                    palette_open(&m->pal, m->sh_items, n);
                    m->pal.title = "Said in these conversations: one to open";
                    m->pal_mode = 52;
                }
            } else if (m->asking_note == 34 || m->asking_note == 35) {   /* a triage's tickets (roadmap 142) */
                char w[160];
                int n = m->e->triage_act(m->e, m->cur, m->asking_note - 34, m->notein.buf, err, sizeof err);
                if (n) { snprintf(w, sizeof w, m->asking_note == 34 ? "Fixing %d ticket%s: a task batch." : "Labelling %d issue%s on GitHub\xE2\x80\xA6", n, n == 1 ? "" : "s"); m->asking_note = 0; say(m, w); }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 32 || m->asking_note == 33) {   /* GitHub and Linear (roadmap 140) */
                if (m->e->linear_spec(m->e, m->cur, m->asking_note == 32 ? 3 : 4, m->notein.buf, err, sizeof err)) { say(m, m->asking_note == 32 ? "Copying the GitHub issues to Linear\xE2\x80\xA6" : "Copying the Linear issue to GitHub\xE2\x80\xA6"); m->asking_note = 0; }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 22 || m->asking_note == 23) {   /* Linear and the spec (roadmap 122) */
                if (m->e->linear_spec(m->e, m->cur, m->asking_note - 22, m->notein.buf, err, sizeof err)) { say(m, m->asking_note == 22 ? "Sending the spec's open items to Linear\xE2\x80\xA6" : "Asking Linear for its sub-issues\xE2\x80\xA6"); m->asking_note = 0; }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 19) {   /* Linear's issues into the board (roadmap 119) */
                const EngThread *ct = find(m, m->cur);
                char said[300] = "";
                say(m, "Importing from Linear\xE2\x80\xA6");
                if (ct && m->e->linear_import(m->e, ct->folder, m->notein.buf ? m->notein.buf : "", said, sizeof said, err, sizeof err)) { m->asking_note = 0; say(m, said[0] ? said : "Imported."); }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 18) {   /* a project note kept (roadmap 118) */
                if (m->e->notes_keep(m->e, m->cur, m->notein.buf ? m->notein.buf : "", err, sizeof err)) { m->asking_note = 0; say(m, "Remembered for this project."); }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 17) {   /* quiet hours (roadmap 117) */
                char js[200], v1[64];
                json_esc(m->notein.buf ? m->notein.buf : "", v1, sizeof v1);
                snprintf(js, sizeof js, "{\"quiet\":\"%s\"}", v1);
                if (m->e->notify(m->e, js, &m->nf, err, sizeof err)) { char w[200]; m->asking_note = 0; if (m->nf.quiet[0]) snprintf(w, sizeof w, "Quiet hours: %s. What happens in them comes as one digest after.", m->nf.quiet); else snprintf(w, sizeof w, "No quiet hours now."); say(m, w); }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 16) {   /* Linear's key (roadmap 116): checked with Linear, then kept */
                char who[120] = "";
                say(m, "Checking it with Linear\xE2\x80\xA6");
                int con = m->e->linear(m->e, m->notein.buf ? m->notein.buf : "", who, sizeof who, err, sizeof err);
                input_set(&m->notein, "");
                m->asking_note = 0;
                if (con > 0) { char w[200]; snprintf(w, sizeof w, "Connected to Linear as %.120s. Ctrl+K > Linear issues\xE2\x80\xA6 for your issues.", who); say(m, w); }
                else say(m, err[0] ? err : "Linear didn't take that key.");
            } else if (m->asking_note == 13 || m->asking_note == 15) {   /* ntfy's address; Telegram's chat, after its token (roadmap 115) */
                char js[1600], v1[1100], v2[420];
                json_esc(m->notein.buf ? m->notein.buf : "", v1, sizeof v1);
                json_esc(m->nf_tok, v2, sizeof v2);
                if (m->asking_note == 13) snprintf(js, sizeof js, "{\"service\":\"ntfy\",\"ntfy\":\"%s\"}", v1);
                else snprintf(js, sizeof js, "{\"service\":\"telegram\",\"telegram_chat\":\"%s\"%s%s%s}", v1, m->nf_tok[0] ? ",\"telegram_token\":\"" : "", m->nf_tok[0] ? v2 : "", m->nf_tok[0] ? "\"" : "");
                memset(m->nf_tok, 0, sizeof m->nf_tok);   /* (the token: gone from here) */
                memset(v2, 0, sizeof v2);
                if (m->e->notify(m->e, js, &m->nf, err, sizeof err)) { m->asking_note = 0; say(m, !strcmp(m->nf.service, "ntfy") ? "Pushes go through ntfy now. Ctrl+K > Phone notifications > Send a test." : "Pushes go through Telegram now. Ctrl+K > Phone notifications > Send a test."); }
                else say(m, err[0] ? err : "Couldn't ask the server.");
                memset(js, 0, sizeof js);
            } else if (m->asking_note == 14) {   /* Telegram's token: kept until its chat is asked */
                snprintf(m->nf_tok, sizeof m->nf_tok, "%s", m->notein.buf ? m->notein.buf : "");
                snprintf(m->nf_body, sizeof m->nf_body, "Telegram: the chat's id (a number; your own chat with the bot: ask @userinfobot). Enter to use it, Esc to cancel");
                input_set(&m->notein, m->nf.chat);
                m->asking_note = 15;
            } else if (m->asking_note == 12) {   /* its project's test command (roadmap 113) */
                char cmd[512] = "";
                if (m->e->tests(m->e, m->cur, m->notein.buf ? m->notein.buf : "", cmd, sizeof cmd, NULL, 0, err, sizeof err)) { char sm[600]; if (cmd[0]) snprintf(sm, sizeof sm, "Test command: %.500s. It runs after a turn that changes files.", cmd); else snprintf(sm, sizeof sm, "No test command now."); say(m, sm); m->asking_note = 0; }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 11) {   /* its spending limit (roadmap 108) */
                double lim = 0, sp = 0, v = atof(m->notein.buf && m->notein.buf[0] == '$' ? m->notein.buf + 1 : m->notein.buf ? m->notein.buf : "0");
                if (m->e->budget(m->e, m->cur, v > 0 ? v : 0, &lim, &sp, err, sizeof err)) { char sm[160]; if (lim > 0) snprintf(sm, sizeof sm, "Spending limit: $%.2f ($%.2f spent).", lim, sp); else snprintf(sm, sizeof sm, "No spending limit for this thread."); say(m, sm); m->asking_note = 0; }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 9 || m->asking_note == 10) {   /* a thread's other repositories (roadmap 101) */
                if (m->e->repos(m->e, m->cur, m->asking_note == 9 ? m->notein.buf : NULL, m->asking_note == 10 ? m->notein.buf : NULL, NULL, 0, err, sizeof err)) { say(m, m->asking_note == 9 ? "Added: the thread says when the agent has it." : "Removed: the thread says so."); m->asking_note = 0; }
                else say(m, err[0] ? err : "Couldn't ask the server.");
            } else if (m->asking_note == 8) {   /* where an MCP server's sign-in ended (roadmap 54b) */
                if (m->e->mcp_fix(m->e, m->cur, m->mf_wait, "callback", m->notein.buf, err, sizeof err)) { m->asking_note = 0; m->mf_wait[0] = 0; say(m, "Finishing the sign-in\xE2\x80\xA6"); }
                else say(m, err[0] ? err : "Couldn't send it.");
            } else if (m->asking_note == 7) {   /* a model's id (roadmap 55b) */
                if (m->e->thread_model(m->e, m->cur, NULL, m->notein.buf, err, sizeof err)) { m->asking_note = 0; say(m, "Switching the model\xE2\x80\xA6"); }
                else say(m, err[0] ? err : "Couldn't change the model.");
            } else if (m->asking_note == 6) {   /* the code Claude Code's page showed (roadmap 52b) */
                EngSignin si;
                if (m->e->signin(m->e, NULL, m->notein.buf, &si, err, sizeof err)) { m->asking_note = 0; say(m, "Checking the code\xE2\x80\xA6"); }
                else say(m, err[0] ? err : "Couldn't send the code.");
            } else if (m->asking_note == 5) {   /* the goal: the planner starts */
                if (m->e->team_plan(m->e, m->cur, m->notein.buf ? m->notein.buf : "", err, sizeof err)) { m->asking_note = 0; team_open(m); }
                else say(m, err[0] ? err : "Couldn't start planning.");
            } else if (m->asking_note == 4) {   /* "" is fine: whoever picks it up */
                if (m->e->handoff(m->e, m->cur, m->notein.buf ? m->notein.buf : "", err, sizeof err)) { say(m, "Writing the handoff\xE2\x80\xA6 The thread says when it's done (Ctrl+K > Handoffs)."); m->asking_note = 0; }
                else say(m, err[0] ? err : "Couldn't start writing it.");
            } else if (m->asking_note == 3) {   /* the folder: the take-over starts there, from the conversation so far */
                int n = m->e->takeover(m->e, m->cur, m->notein.buf, err, sizeof err);
                if (n) { m->asking_note = 0; open_thread(m, n); say(m, "Taken over: it goes on here, from the conversation so far."); }
                else say(m, err[0] ? err : "Couldn't take it over.");
            } else if (m->asking_note == 1) {
                if (m->e->comment(m->e, m->cur, m->notein.buf, err, sizeof err)) { say(m, "Commented."); m->asking_note = 0; }
                else say(m, err[0] ? err : "Couldn't comment.");
            } else {
                char tok[64];
                if (m->e->person_add(m->e, m->notein.buf, tok, sizeof tok, err, sizeof err)) {
                    snprintf(m->person_msg, sizeof m->person_msg, "%s's token (shown once: give it to them): %s\n\nThey connect with: c3 connect http://<this server's address>/?t=%s",
                             m->notein.buf, tok, tok);
                    m->person_modal = (Modal){ "A teammate added", m->person_msg, { "OK" }, 1, 0 };
                    m->person_shown = 1;
                    m->asking_note = 0;
                } else say(m, err[0] ? err : "Couldn't add them.");
            }
        }
        return 1;
    }
    if (m->asking_mem) {   /* what to look for in the project's past threads */
        if (k->key == K_ESC) { m->asking_mem = 0; return 1; }
        if (input_key(&m->memin, k) == 2 && m->memin.buf && *m->memin.buf) {
            int n = m->e->mem_search(m->e, m->cur, m->memin.buf, err, sizeof err);
            char msg[200];
            if (n > 0) snprintf(msg, sizeof msg, "%d earlier thread%s found (in the thread). Ctrl+K > Give the agent what the related thread found", n, n == 1 ? "" : "s");
            else snprintf(msg, sizeof msg, "%s", n == 0 ? "No earlier thread in this project matches that." : err[0] ? err : "Couldn't search.");
            say(m, msg);
            m->asking_mem = 0;
        }
        return 1;
    }
    if (m->asking_card || m->asking_batch) {   /* a backlog card's task; a batch's tasks, one per line */
        TextInput *in = m->asking_card ? &m->cardin : &m->batchin;
        if (k->key == K_ESC) { m->asking_card = m->asking_batch = 0; return 1; }
        if (input_key(in, k) == 2) {
            const char *txt = in->buf ? in->buf : "";
            int ok;
            if (m->asking_card == 2) {   /* the card's new text (roadmap 160) */
                char js[1400], jt[1300];
                jstr(jt, sizeof jt, txt);
                snprintf(js, sizeof js, "{\"index\":%d,\"text\":%s}", m->card_edit, jt);
                ok = m->e->act(m->e, "/api/backlog/edit", js, err, sizeof err);
            } else ok = m->asking_card ? m->e->backlog_add(m->e, m->cur, txt, err, sizeof err) : m->e->batch_start(m->e, m->cur, txt, 2, err, sizeof err);
            if (ok) { say(m, m->asking_card == 2 ? "The card is changed." : m->asking_card ? "Added to the backlog." : "The batch is running: two tasks at a time."); m->asking_card = m->asking_batch = 0; board_reload(m); }
            else say(m, err[0] ? err : "Couldn't do that.");
        }
        return 1;
    }
    if (m->board_view) {   /* the board: a column, a card, moving it */
        EngCard *c = board_card(m, m->bcol, m->brow);
        if (k->key == K_ESC) { m->board_view = 0; return 1; }
        if (k->key == K_LEFT && m->bcol > 0) { m->bcol--; m->brow = 0; }
        else if (k->key == K_RIGHT && m->bcol < 5) { m->bcol++; m->brow = 0; }
        else if (k->key == K_UP && m->brow > 0) m->brow--;
        else if (k->key == K_DOWN && m->brow + 1 < board_ncol(m, m->bcol)) m->brow++;
        else if (c && ((k->key == K_CHAR && !k->mods && k->ch >= '1' && k->ch <= '6') || (k->key == K_ENTER && !strcmp(c->kind, "backlog")))) {
            int to = k->key == K_ENTER ? 2 : (int)(k->ch - '1');   /* Enter on a backlog card: start it (Working) */
            char msg[400] = "";
            const EngThread *ot = find(m, m->cur);
            const char *agent = NULL;   /* the open thread's agent, by id */
            for (int i = 0; ot && i < 9; i++) if (!strcmp(ot->agent, k_agent_names[i]) || !strcmp(ot->agent, k_agents[i])) agent = k_agents[i];
            int r = m->e->board_move(m->e, c, to, agent, msg, sizeof msg);
            say(m, msg[0] ? msg : r ? "Moved." : "It can't go there.");
            board_reload(m);
            if (r) { m->bcol = to; m->brow = 0; }
        } else if (c && k->key == K_ENTER && c->id) { m->board_view = 0; open_thread(m, c->id); }   /* its thread */
        else if (k->key == K_CHAR && !k->mods && k->ch == 'a') {
            if (!m->cur) say(m, "Open a thread in the project first: its cards go there.");
            else { input_set(&m->cardin, ""); m->asking_card = 1; }
        } else if (c && k->key == K_CHAR && !k->mods && k->ch == 'e') {   /* a backlog card's text, changed (roadmap 160) */
            if (strcmp(c->kind, "backlog")) say(m, "Only backlog cards can be edited here.");
            else if (!m->e->act) say(m, "That needs c3code-server.");
            else { input_set(&m->cardin, c->text); m->card_edit = c->index; m->asking_card = 2; }
        } else if (c && k->key == K_CHAR && !k->mods && k->ch == 'd') {
            if (strcmp(c->kind, "backlog")) say(m, "Only backlog cards can be removed here.");
            else if (m->e->backlog_remove(m->e, c->index, err, sizeof err)) { say(m, "Removed from the backlog."); board_reload(m); if (m->brow && m->brow >= board_ncol(m, m->bcol)) m->brow--; }
            else say(m, err[0] ? err : "Couldn't remove it.");
        } else if (k->key == K_CHAR && !k->mods && k->ch == 'b') {
            if (!m->cur) say(m, "Open a thread in the project first: the batch runs there.");
            else { input_set(&m->batchin, ""); m->asking_batch = 1; }
        } else if (k->key == K_CHAR && !k->mods && (k->ch == 's' || k->ch == 'r')) {
            if (m->e->batch_act(m->e, k->ch == 's' ? "stop" : "resume", err, sizeof err)) { say(m, k->ch == 's' ? "Batch stopped: running tasks finish, nothing new starts." : "Batch resumed."); board_reload(m); }
            else say(m, err[0] ? err : "Couldn't do that.");
        }
        return 1;
    }
    if (m->race_agents) {   /* tick the agents: two or more */
        int n = 0;
        for (int i = 0; i < 9; i++) n += m->race_tick[i];
        if (k->key == K_ESC) m->race_agents = 0;
        else if (k->key == K_UP && m->agsel > 0) m->agsel--;
        else if (k->key == K_DOWN && m->agsel < 8) m->agsel++;
        else if (k->key == K_CHAR && !k->mods && k->ch == ' ') m->race_tick[m->agsel] = !m->race_tick[m->agsel];
        else if (k->key == K_ENTER) {
            if (n < 2) say(m, "Tick two agents or more (Space).");
            else { m->race_agents = 0; input_set(&m->taskin, ""); m->asking_task = 1; }
        }
        return 1;
    }
    if (m->asking_task) {   /* the race's task */
        if (k->key == K_ESC) { m->asking_task = 0; return 1; }
        if (input_key(&m->taskin, k) == 2) {
            const char *ag[9];
            int n = 0;
            for (int i = 0; i < 9; i++) if (m->race_tick[i]) ag[n++] = k_agents[i];
            if (m->e->race_start(m->e, m->cur, m->taskin.buf ? m->taskin.buf : "", ag, n, err, sizeof err)) {
                m->asking_task = 0;
                run_command(m, C_RACES, &quit);   /* there it is */
            } else say(m, err[0] ? err : "Couldn't start the race.");
        }
        return 1;
    }
    if (m->picking) {   /* "Use X's result?" */
        int r = modal_key(&m->pk_modal, k);
        if ((r == 0 || r == 1) && m->rcsel < m->nrc) {
            char msg[400] = "";
            int ok = m->e->race_pick(m->e, m->rc[m->rcsel].id, m->atsel, r == 0, msg, sizeof msg);
            say(m, msg[0] ? msg : ok ? "Merged." : "Couldn't merge it.");
            run_command(m, C_RACES, &quit);
            m->atsel = m->nrc && m->rc[0].picked >= 0 ? m->rc[0].picked : 0;
        }
        if (r != -1) m->picking = 0;
        return 1;
    }
    if (m->races_view) {   /* the races: an attempt, a judge, the winner, its thread */
        EngRace *R = m->rcsel < m->nrc ? &m->rc[m->rcsel] : NULL;
        if (k->key == K_ESC) { m->races_view = 0; return 1; }
        if (k->key == K_UP && m->atsel > 0) m->atsel--;
        else if (k->key == K_DOWN && R && m->atsel + 1 < R->n) m->atsel++;
        else if (k->key == K_LEFT && m->rcsel + 1 < m->nrc) { m->rcsel++; m->atsel = 0; }   /* an older race */
        else if (k->key == K_RIGHT && m->rcsel > 0) { m->rcsel--; m->atsel = 0; }          /* a newer one */
        else if (k->key == K_CHAR && !k->mods && k->ch == 'n') { m->races_view = 0; run_command(m, C_RACE_START, &quit); }
        else if (R && k->key == K_CHAR && !k->mods && k->ch == 'g' && m->e->race_resume) {   /* after a restart: the interrupted attempts go on */
            say(m, m->e->race_resume(m->e, R->id, err, sizeof err) ? "The interrupted attempts are going on where they left off." : err[0] ? err : "Couldn't.");
            run_command(m, C_RACES, &quit);
        } else if (R && k->key == K_CHAR && !k->mods && k->ch == 'j') {
            if (m->e->race_judge(m->e, R->id, err, sizeof err)) say(m, "A judge is comparing the attempts\xE2\x80\xA6");
            else say(m, err[0] ? err : "Couldn't ask a judge.");
            run_command(m, C_RACES, &quit);
        } else if (R && m->atsel < R->n && k->key == K_CHAR && !k->mods && k->ch == 'w') {
            const EngRacer *a = &R->a[m->atsel];
            if (!strcmp(a->state, "merged") || !strcmp(a->state, "discarded")) say(m, "That attempt's worktree is gone.");
            else if (!strcmp(a->state, "working")) say(m, "That agent is still working. Pick when it's done.");
            else {
                snprintf(m->pk_body, sizeof m->pk_body, "Use %s's result? Its changes are committed in its worktree and merged back. "
                         "The other worktrees of this race can go too (their folders and branches).", a->agent);
                m->pk_modal = (Modal){ "Pick the winner", m->pk_body, { "Keep it, discard the others", "Keep it", "Cancel" }, 3, 2 };
                m->picking = 1;
            }
        } else if (R && m->atsel < R->n && k->key == K_ENTER) {   /* its thread */
            m->races_view = 0;
            open_thread(m, R->a[m->atsel].thread);
        }
        return 1;
    }
    if (m->asking_folder) {   /* step two of a new thread: where */
        if (k->key == K_ESC) { m->asking_folder = 0; return 1; }
        if (input_key(&m->folder, k) == 2) {
            int id = 0;
            if (m->e->create(m->e, m->folder.buf, m->new_agent, &id, err, sizeof err)) {
                m->asking_folder = 0;
                open_thread(m, id);
                m->focus = F_COMPOSER;
                say(m, "New thread: type what you'd like done.");
            } else say(m, err[0] ? err : "Couldn't start the thread.");
        }
        return 1;
    }
    if (m->pal.open) {
        int r = palette_key(&m->pal, k);
        if (r < 0 && m->pal.open && m->pal_mode == 0) palette_intent(m);   /* the words so far, as a request */
        if (r >= 0 && m->pal_mode == 2 && r - 1 < m->nreqs) {   /* a request chosen: ask first */
            m->rewind_entry = r - 1;
            rw_ask(m);
            m->pal_mode = 0;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 8 && r - 1 < m->ntx) {   /* trace export: what to do */
            int a = m->tx_act[r - 1];
            m->pal_mode = 0;
            if (a == TXA_LANGFUSE || a == TXA_LANGSMITH) {   /* its region first */
                static const PalItem lf[] = { { "EU", NULL, 1 }, { "US", NULL, 2 }, { "Japan", NULL, 3 }, { "HIPAA", NULL, 4 }, { "Your own\xE2\x80\xA6", NULL, 5 } };
                static const PalItem ls[] = { { "US", NULL, 1 }, { "EU", NULL, 2 }, { "APAC", NULL, 3 }, { "AWS US", NULL, 4 }, { "Your own\xE2\x80\xA6", NULL, 5 } };
                snprintf(m->tx_kind, sizeof m->tx_kind, "%s", a == TXA_LANGFUSE ? "langfuse" : "langsmith");
                palette_open(&m->pal, a == TXA_LANGFUSE ? lf : ls, 5);
                m->pal.title = a == TXA_LANGFUSE ? "Langfuse: which region?" : "LangSmith: which region?";
                m->pal_mode = 9;
            } else if (a == TXA_COLLECTOR) { snprintf(m->tx_kind, sizeof m->tx_kind, "collector"); m->tx_region[0] = 0; tx_form(m); }
            else if (a == TXA_OFF || a == TXA_INHERIT) {
                EngTxSet t = { .kind = "off", .inherit = a == TXA_INHERIT };
                if (m->e->trace_export_set(m->e, m->tx_folder[0] ? m->tx_folder : NULL, &t, err, sizeof err))
                    say(m, a == TXA_INHERIT ? "This project's traces go where everything's do." : m->tx_folder[0] ? "This project's traces aren't sent anywhere now." : "Traces aren't sent anywhere now.");
                else say(m, err[0] ? err : "Couldn't.");
            } else if (a == TXA_TEST) {
                char msg[1200];
                say(m, "Sending a test trace\xE2\x80\xA6");
                m->e->trace_export_test(m->e, m->tx_folder[0] ? m->tx_folder : NULL, msg, sizeof msg);
                say(m, msg);
            } else if (a == TXA_PROJECT) {
                const EngThread *t = find(m, m->cur);
                if (t) { snprintf(m->tx_folder, sizeof m->tx_folder, "%s", t->folder); tx_open(m); }
            }
            return 1;
        }
        if (r >= 1 && m->pal_mode == 15) {   /* a held trial: go on, or the report now */
            m->pal_mode = 0;
            if (!m->e->plain_trial_resume(m->e, m->pl_trial_n, r == 1 ? "go_on" : "report", err, sizeof err)) say(m, err[0] ? err : "Couldn't.");
            else if (r == 1) say(m, "Both sides are carrying on; the report comes when they've settled.");
            else { int quit2 = 0; run_command(m, C_PL_TRIAL_REPORT, &quit2); }
            return 1;
        }
        if (r >= 1 && m->pal_mode == 14) {   /* the review gate: what you decided */
            static const char *const ch[] = { "commit", "send", "neither" };
            static const char *const said[] = { "Committing anyway\xE2\x80\xA6", "The findings went to the agent; nothing was committed.", "Nothing was committed or sent." };
            m->pal_mode = 0;
            say(m, m->e->review_gate_answer(m->e, m->cur, ch[(r - 1) % 3], err, sizeof err) ? said[(r - 1) % 3] : err[0] ? err : "Couldn't.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 13) {   /* the trial's level: it starts */
            static const char *const lv[] = { "light", "standard", "strict" };
            m->pal_mode = 0;
            int n = m->e->plain_trial_start(m->e, m->cur, m->in.buf ? m->in.buf : "", lv[(r - 1) % 3], err, sizeof err);
            if (n) { char msg[200]; snprintf(msg, sizeof msg, "Plain trial %d started: the task twice, the mode off and %s. Plain language: the trial's report, when both have settled.", n, lv[(r - 1) % 3]); input_set(&m->in, ""); say(m, msg); }
            else say(m, err[0] ? err : "Couldn't start it.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 12) {   /* a level chosen */
            static const char *const lv[] = { "off", "light", "standard", "strict" };
            char msg[600] = "";
            m->pal_mode = 0;
            if (m->e->plain_set(m->e, m->cur, r == 100 ? "project" : lv[(r - 1) & 3], m->pl_project, msg, sizeof msg)) say(m, msg[0] ? msg : "Set.");
            else say(m, msg[0] ? msg : "Couldn't set it.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 10 && r - 1 < m->ntl) {   /* the tool: what to do with it */
            static const PalItem acts[] = { { "What it takes", NULL, 1 }, { "Check it's running", NULL, 2 }, { "Use it for traces\xE2\x80\xA6", NULL, 3 } };
            m->tl_i = r - 1;
            palette_open(&m->pal, acts, 3);
            m->pal.title = m->tl[m->tl_i].name;
            m->pal_mode = 11;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 11) {
            const EngTool *t = &m->tl[m->tl_i];
            m->pal_mode = 0;
            if (r == 1) { free(m->ctx_md); size_t gl = strlen(t->guide) + 1; m->ctx_md = malloc(gl); memcpy(m->ctx_md, t->guide, gl); m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0; m->ctx_view = 1; m->doc_title = "Guide"; }
            else if (r == 2) { char msg[1200]; say(m, "Checking\xE2\x80\xA6"); m->e->trace_local_act(m->e, "check", t->id, NULL, NULL, NULL, NULL, msg, sizeof msg); say(m, msg); }
            else {   /* its address (and Langfuse's keys), asked in turn */
                snprintf(m->tx_kind, sizeof m->tx_kind, "local");
                m->tx_nf = m->tx_fi = 0;
                tx_field(m, t->name, "Where it answers (Enter: its default)", 0);
                snprintf(m->tx_val[0], sizeof m->tx_val[0], "%s", t->base);
                if (t->keys) { tx_field(m, "Langfuse: public key", "From your Langfuse project's settings, API keys (pk-lf-...)", 0); tx_field(m, "Langfuse: secret key", "sk-lf-..., kept in the server's keyring; or env:NAME", 1); }
                input_set(&m->txin, t->base);
                m->asking_tx = 1;
            }
            return 1;
        }
        if (r >= 1 && m->pal_mode == 9) {   /* the region: then what it needs */
            static const char *const lfr[] = { "eu", "us", "jp", "hipaa", "own" }, *const lsr[] = { "us", "eu", "apac", "aws", "own" };
            snprintf(m->tx_region, sizeof m->tx_region, "%s", (!strcmp(m->tx_kind, "langfuse") ? lfr : lsr)[r - 1 < 5 ? r - 1 : 4]);
            m->pal_mode = 0;
            tx_form(m);
            return 1;
        }
        if (r >= 1 && m->pal_mode == 20 && r - 1 < m->nbt) {   /* its output, shown (roadmap 60b) */
            char fe[300];
            m->pal_mode = 0;
            snprintf(m->to_task, sizeof m->to_task, "%s", m->bt[r - 1].id);
            snprintf(m->to_title, sizeof m->to_title, "Output of %.200s", m->bt[r - 1].desc);
            if (!m->e->task_output(m->e, m->cur, m->to_task, fe, sizeof fe)) { say(m, fe[0] ? fe : "Couldn't ask the server."); return 1; }
            snprintf(m->to_body, sizeof m->to_body, "Asking Claude Code\xE2\x80\xA6");
            m->to_modal = (Modal){ m->to_title, m->to_body, { "Close" }, 1, 0 };
            m->to_shown = 1; m->to_tick = 0; m->to_seq = -1; m->to_end = 0;
            return 1;
        }
        if (r >= 1 && (m->pal_mode == 25 || m->pal_mode == 26)) {   /* Codex's own goal (roadmap 77b): given, with its budget; or paused, resumed, cleared */
            static const long long bud[] = { 0, 100000, 500000, 2000000 };
            static const char *const gact[] = { "pause", "resume", "clear" };
            char fe[300];
            int give = m->pal_mode == 25;
            m->pal_mode = 0;
            if (give && r <= 4 && m->goal_ob) {
                if (m->e->codex_goal(m->e, m->cur, m->goal_ob, bud[r - 1], NULL, fe, sizeof fe)) { input_set(&m->in, ""); say(m, "Codex works toward its goal by itself now."); }
                else say(m, fe[0] ? fe : "Couldn't ask the server.");
            } else if (!give && r <= 3) {
                if (m->e->codex_goal(m->e, m->cur, NULL, 0, gact[r - 1], fe, sizeof fe)) say(m, "Asking Codex\xE2\x80\xA6");
                else say(m, fe[0] ? fe : "Couldn't ask the server.");
            }
            free(m->goal_ob);
            m->goal_ob = NULL;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 24 && r - 1 < m->nrv) {   /* what Codex reviews (roadmap 75b): its review comes as its reply */
            char fe[300];
            m->pal_mode = 0;
            if (m->e->review(m->e, m->cur, r - 1, fe, sizeof fe)) say(m, "Codex is reviewing\xE2\x80\xA6");
            else say(m, fe[0] ? fe : "Couldn't ask the server.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 27 && r - 1 < m->nrfs) {   /* a rule taken out of its file (roadmap 83b): the thread says when Claude Code no longer has it */
            char fe[600], file[1100];
            m->pal_mode = 0;
            if (m->e->rule_forget(m->e, m->cur, &m->rfs[r - 1], file, sizeof file, fe, sizeof fe)) { snprintf(fe, sizeof fe, "Taken out of %.500s.", file); say(m, fe); }
            else say(m, fe[0] ? fe : "Couldn't ask the server.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 23 && r - 1 < m->nsks) {   /* a skill turned the other way (roadmap 70b): what took effect is said in the thread */
            char fe[300];
            m->pal_mode = 0;
            if (m->e->skill_set(m->e, m->cur, m->sks[r - 1].name, !m->sks[r - 1].on, fe, sizeof fe)) say(m, "Asking Codex\xE2\x80\xA6");
            else say(m, fe[0] ? fe : "Couldn't ask the server.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 22) {   /* how much of Claude Code's setup to bring over (roadmap 69b) */
            char fe[300];
            int ch[24], nch = 0;
            m->pal_mode = 0;
            for (int i = 0; i < m->nsu; i++) if (r == 2 || (r == 1 && m->su[i].chosen) || r == 3 + i) ch[nch++] = i;
            if (m->e->setup_import(m->e, m->cur, ch, nch, fe, sizeof fe)) say(m, "Codex is bringing it over\xE2\x80\xA6");
            else say(m, fe[0] ? fe : "Couldn't ask the server.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 21) {   /* a model chosen (roadmap 68b), or its id to type */
            char fe[300];
            m->pal_mode = 0;
            if (r - 1 >= m->nml) { input_set(&m->notein, ""); m->asking_note = 7; return 1; }
            if (m->e->thread_model(m->e, m->cur, NULL, m->ml[r - 1].value, fe, sizeof fe)) say(m, "Switching the model\xE2\x80\xA6");
            else say(m, fe[0] ? fe : "Couldn't change the model.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 42 && r - 1 <= m->nfb) {   /* another model when Claude's fails, chosen (roadmap 90b): what it means now, said */
            char fe[300], said[400];
            m->pal_mode = 0;
            if (!m->e->set_fallback(m->e, r == 1 ? "" : m->fb[r - 2].value, said, sizeof said, fe, sizeof fe)) say(m, fe[0] ? fe : "Couldn't ask the server.");
            else say(m, said[0] ? said : "Chosen.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 60 && r <= m->nbp) {   /* a background process picked (roadmap 139): its output */
            m->pal_mode = 0;
            m->bp_n = m->bp[r - 1].n;
            bp_doc(m);
            return 1;
        }
        if (r >= 1 && m->pal_mode == 59 && r <= 8) {   /* a project setting picked (roadmap 135): asked, as it is; quiet switched; or all shown */
            m->pal_mode = 0;
            char e2[300] = "";
            if (r == 7) {
                if (!m->e->proj_settings(m->e, m->cur, 4, m->ps.quiet ? "" : "1", &m->ps, e2, sizeof e2)) { say(m, e2[0] ? e2 : "Couldn't ask the server."); return 1; }
                say(m, m->ps.quiet ? "After a turn, only a failing command is said." : "After a turn, how its commands went is said.");
                return 1;
            }
            if (r == 8) {
                static const char *const lab[4] = { "Set up a new worktree", "Copy into a new worktree (from the main copy)", "After each turn", "Before a commit" };
                size_t cap = 3000 + sizeof m->ps.f;
                char *md = malloc(cap);
                if (!md) return 1;
                size_t n = (size_t)snprintf(md, cap, "# Project settings\n\n*%s*\n", m->ps.project);
                for (int i = 0; i < 4 && n < cap; i++) n += (size_t)snprintf(md + n, cap - n, "\n## %s\n\n%s%s%s\n", lab[i], m->ps.f[i][0] ? "```\n" : "", m->ps.f[i][0] ? m->ps.f[i] : "None.", m->ps.f[i][0] ? "\n```" : "");
                if (n < cap) n += (size_t)snprintf(md + n, cap - n, "\n## Webhook when a turn ends\n\n%s\n", m->ps.webhook[0] ? m->ps.webhook : "None.");
                if (n < cap && m->ps.budget[0]) n += (size_t)snprintf(md + n, cap - n, "\n## Daily budget\n\n$%s (a heads-up past it; nothing is stopped). $%.2f spent today.\n", m->ps.budget, m->ps.spent_today);
                else if (n < cap) n += (size_t)snprintf(md + n, cap - n, "\n## Daily budget\n\nNone. $%.2f spent today.\n", m->ps.spent_today);
                if (n < cap) snprintf(md + n, cap - n, "\n## After a turn, say\n\n%s\n", m->ps.quiet ? "Only a failing command." : "How the commands went.");
                free(m->ctx_md);
                m->ctx_md = md;
                m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
                m->ctx_view = 1; m->doc_title = "Project settings";
                return 1;
            }
            if (r == 5 || r == 6) {   /* the webhook, or the daily budget (roadmap 136): one line, as it is */
                m->ps_field = r - 1;
                snprintf(m->ps_body, sizeof m->ps_body, "%s", r == 5 ? "An http(s) address told when a turn here ends, Slack-style ({\"text\": ...}). Empty: none. Enter to save, Esc to cancel"
                                                                    : "Dollars a day for the project's agents: past it, a heads-up (nothing is stopped). Empty or 0: none. Enter to save, Esc to cancel");
                input_set(&m->notein, r == 5 ? m->ps.webhook : m->ps.budget);
                m->asking_note = 29;
                return 1;
            }
            static const char *const q[4] = { "Commands run in a new worktree before the agent starts, one at a time (a failure stops them, and the message waits for you)",
                                              "Files git doesn't carry, copied from the main copy into a new worktree (as .env)",
                                              "Commands run after each turn here, one at a time (a failure stops them, and is said)",
                                              "The command a commit from here must pass (when the commit names none)" };
            m->ps_field = r - 1;
            snprintf(m->ps_body, sizeof m->ps_body, "%s. More than one: \" ;; \" between them. Empty: none. Enter to save, Esc to cancel", q[r - 1]);
            char cur2[1700];
            ps_join(m->ps.f[r - 1], cur2, sizeof cur2);
            input_set(&m->notein, m->ps.f[r - 1][0] ? cur2 : "");
            m->asking_note = 29;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 58 && r <= 9) {   /* the agent whose routing is set (roadmap 134): its two models asked, as they are */
            static const char *const ids[9] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };
            m->pal_mode = 0;
            char q[100] = "", d[100] = "", e2[300] = "", cur2[220];
            if (!m->e->routing(m->e, ids[r - 1], 0, q, sizeof q, d, sizeof d, e2, sizeof e2)) { say(m, e2[0] ? e2 : "Couldn't ask the server."); return 1; }
            m->rt_agent = r - 1;
            snprintf(m->rt_body, sizeof m->rt_body, "%s: its quick model, then its deep one, with a comma (as haiku, opus; empty: its own default). The deep one reviews and plans; the quick one executes. Enter to save, Esc to cancel", m->xr_items[r - 1].label);
            snprintf(cur2, sizeof cur2, "%s%s%s", q, q[0] || d[0] ? ", " : "", d);
            input_set(&m->notein, cur2);
            m->asking_note = 28;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 57 && r - 1 < m->npast) {   /* a past message into the box (roadmap 133) */
            m->pal_mode = 0;
            input_set(&m->in, m->past[r - 1].text);
            say(m, "Your past message is in the message box: edit it, or Enter to send.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 70) {   /* a finding, or the filter (roadmap 166c) */
            m->pal_mode = 0;
            if (r == RF_MAX + 1) { m->rf_sev = m->rf_sev == RF_CRITICAL ? RF_EVERY : m->rf_sev - 1; findings_list(m); }
            else finding_show(m, r - 1);
            return 1;
        }
        if (r >= 1 && m->pal_mode == 56 && r <= 9) {   /* the reviewing agent (roadmap 131) */
            static const char *const ids[9] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };
            m->pal_mode = 0;
            char e2[300] = "";
            int rv = 0;
            if (!m->e->crossreview(m->e, m->cur, ids[r - 1], 0, &rv, e2, sizeof e2)) { say(m, e2[0] ? e2 : "Couldn't ask the server."); return 1; }
            if (rv) open_thread(m, rv);
            say(m, "The review started, read-only: \"Send the review back\" (Ctrl+K) when it's done.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 55 && r - 1 < m->nrsm) {   /* the model to resend with (roadmap 128) */
            m->pal_mode = 0;
            char e2[300] = "", w[200];
            if (!m->e->resend(m->e, m->cur, m->rsm[r - 1].value, e2, sizeof e2)) say(m, e2[0] ? e2 : "Couldn't ask the server.");
            else { snprintf(w, sizeof w, "Sent again with %.120s, for this turn only.", m->rsm[r - 1].name); say(m, w); }
            return 1;
        }
        if (r >= 1 && m->pal_mode == 54 && r - 1 < m->naf) {   /* the thread to wait for (roadmap 127): the message box's text queued */
            m->pal_mode = 0;
            char e2[300] = "", w[400];
            if (!m->e->after(m->e, m->cur, m->af_ids[r - 1], m->in.buf ? m->in.buf : "", NULL, 0, e2, sizeof e2)) { say(m, e2[0] ? e2 : "Couldn't ask the server."); return 1; }
            input_set(&m->in, "");
            snprintf(w, sizeof w, "Queued: it goes when \xE2\x80\x9C%.200s\xE2\x80\x9D finishes its turn.", m->af_label[r - 1]);
            say(m, w);
            return 1;
        }
        if (r >= 1 && m->pal_mode == 53 && r - 1 < m->nov) {   /* a folder's latest thread (roadmap 125) */
            m->pal_mode = 0;
            open_thread(m, m->ov[r - 1].thread);
            return 1;
        }
        if (r >= 1 && m->pal_mode == 52 && r - 1 < m->nsh) {   /* a conversation that says it (roadmap 124): opened, the place said */
            m->pal_mode = 0;
            const EngHit *h = &m->sh[r - 1];
            char w[800];
            open_thread(m, h->id);
            snprintf(w, sizeof w, "Said %d time%s here, first: %.600s", h->hits, h->hits == 1 ? "" : "s", h->snippet);
            say(m, w);
            return 1;
        }
        if (r >= 1 && m->pal_mode == 51 && r - 1 < m->nbms) {   /* a bookmark chosen (roadmap 121): shown whole, in the document view */
            m->pal_mode = 0;
            char *tx = m->e->bookmark_text(m->e, m->cur, m->bms[r - 1].entry);
            if (!tx) { say(m, "Couldn't ask the server."); return 1; }
            free(m->ctx_md);
            m->ctx_md = tx;
            m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0;
            m->ctx_view = 1; m->doc_title = "A bookmark in this thread";
            return 1;
        }
        if (r >= 1 && m->pal_mode == 50 && r - 1 < m->nnt) {   /* a rule chosen (roadmap 118): edited if you like, then kept */
            m->pal_mode = 0;
            snprintf(m->nt_body, sizeof m->nt_body, "A short rule for every agent working here: it goes under \"Notes\" in the project's AGENTS.md. Edit it if you like. Enter to keep it, Esc to cancel");
            input_set(&m->notein, m->nt[r - 1]);
            m->asking_note = 18;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 49 && r - 1 < m->nlin) {   /* a Linear issue chosen (roadmap 116): a thread on it, in this thread's folder */
            const EngThread *ct = find(m, m->cur);
            int th = 0;
            m->pal_mode = 0;
            if (!ct) { say(m, "Open a thread first."); return 1; }
            if (!m->e->linear_start(m->e, m->lin[r - 1].ident, ct->folder, NULL, &th, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); return 1; }
            if (th > 0) open_thread(m, th);
            char w[200];
            snprintf(w, sizeof w, "Started on %s: Linear moves it to In Progress.", m->lin[r - 1].ident);
            say(m, w);
            return 1;
        }
        if (r >= 1 && m->pal_mode == 48 && r <= 10) {   /* phone notifications (roadmap 115): one chosen */
            int na = m->nf_act[r - 1];
            m->pal_mode = 0;
            if (na == 1) { snprintf(m->nf_body, sizeof m->nf_body, "ntfy: the topic's address (https://ntfy.sh/your-topic, or your own server's). Pushes go there from the server. Enter to use it, Esc to cancel"); input_set(&m->notein, !strcmp(m->nf.service, "ntfy") ? m->nf.ntfy : ""); m->asking_note = 13; return 1; }
            if (na == 2) { snprintf(m->nf_body, sizeof m->nf_body, "Telegram: the bot's token (from @BotFather). It's kept in the server's notify.json, for its owner alone, as it is. Enter, then the chat's id; Esc to cancel"); input_set(&m->notein, ""); m->asking_note = 14; return 1; }
            if (na == 9) { snprintf(m->nf_body, sizeof m->nf_body, "Quiet hours: from-to in 24-hour time, as 22:00-08:00. What happens in them is held, then sent as one digest when they end. Empty: none. Enter to set them, Esc to cancel"); input_set(&m->notein, m->nf.quiet); m->asking_note = 17; return 1; }
            if (na == 8) {
                if (!m->e->notify_test(m->e, err, sizeof err)) say(m, err[0] ? err : "Couldn't ask the server.");
                else { m->nf_testing = 1; m->nf_tick = 0; say(m, "Sending a test\xE2\x80\xA6"); }
                return 1;
            }
            const char *set = na == 3 ? "{\"service\":\"off\"}" : na == 4 ? (m->nf.needs ? "{\"needs\":false}" : "{\"needs\":true}") : na == 5 ? (m->nf.finished ? "{\"finished\":false}" : "{\"finished\":true}")
                            : na == 6 ? (m->nf.failed ? "{\"failed\":false}" : "{\"failed\":true}") : na == 10 ? (m->nf.quiet_urgent ? "{\"quiet_urgent\":false}" : "{\"quiet_urgent\":true}")
                            : (m->nf.autos ? "{\"automations\":false}" : "{\"automations\":true}");
            if (!m->e->notify(m->e, set, &m->nf, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); return 1; }
            say(m, na == 3 ? "Phone notifications are off." : "Changed.");
            nf_open(m);
            return 1;
        }
        if (r >= 1 && m->pal_mode == 46 && r - 1 < m->nau) {   /* an automation chosen (roadmap 114): run it now, turn it off or on, its last run */
            const EngAuto *a = &m->au[r - 1];
            m->au_at = r - 1;
            m->auk_items[0] = (PalItem){ "Run it now", a->wrong[0] ? a->wrong : "a new thread in its folder", 1 };
            m->auk_items[1] = (PalItem){ a->enabled ? "Turn it off" : "Turn it on", a->enabled ? "it won't run until it's on again" : "from its next slot", 2 };
            m->auk_items[2] = (PalItem){ "Open its last run", a->last, 3 };
            palette_open(&m->pal, m->auk_items, a->thread ? 3 : 2);
            m->pal.title = a->name;
            m->pal_mode = 47;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 47 && m->au_at < m->nau) {
            const EngAuto *a = &m->au[m->au_at];
            int th = 0;
            m->pal_mode = 0;
            if (r == 3 && a->thread) { open_thread(m, a->thread); return 1; }
            if (!m->e->auto_do(m->e, a->name, r == 1 ? "run" : a->enabled ? "off" : "on", &th, err, sizeof err)) { say(m, err[0] ? err : "Couldn't ask the server."); return 1; }
            if (r == 1) { if (th > 0) open_thread(m, th); say(m, "Running it now: this is its thread."); }
            else say(m, a->enabled ? "Turned off: it won't run until it's on again." : "Turned on: it runs from its next slot.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 45 && r - 1 < m->nnx) {   /* a next step chosen (roadmap 111): a risky change opens the review; the rest go to the agent */
            m->pal_mode = 0;
            const EngNext *x = &m->nx[r - 1];
            if (!strcmp(x->kind, "risk")) { m->review = 1; m->rlv.sel = 0; review_load(m); return 1; }
            if (!m->e->next_do(m->e, m->cur, x->kind, err, sizeof err)) say(m, err[0] ? err : "Couldn't ask the server.");
            else say(m, "Sent to the agent.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 43 && r - 1 < m->npr) {   /* a pull request chosen (roadmap 107): what to do with it */
            m->pr_at = r - 1;
            m->pr_ncom = m->e->pr_comments ? m->e->pr_comments(m->e, m->cur, m->pr[r - 1].number, err, sizeof err) : -1;
            m->prk_items[0] = (PalItem){ "Check it out in a thread", m->pr[r - 1].about, 1 };
            m->prk_items[1] = (PalItem){ "Have the agent review it", "on its branch, read-only: findings with file and line", 2 };
            m->prk_items[2] = (PalItem){ "Have the agent address its review comments", m->pr_ncom > 0 ? "each one, then it commits" : "it has none yet", 3 };
            palette_open(&m->pal, m->prk_items, m->pr_ncom > 0 ? 3 : 2);
            m->pal.title = m->pr_label[r - 1];
            m->pal_mode = 44;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 44 && m->pr_at < m->npr) {   /* ...a thread on its branch: it opens; the thread says when it's there */
            static const char *const kinds[3] = { "checkout", "review", "address" };
            int id = m->e->pr_thread(m->e, m->cur, m->pr[m->pr_at].number, kinds[r - 1 < 3 ? r - 1 : 0], err, sizeof err);
            m->pal_mode = 0;
            if (!id) { say(m, err[0] ? err : "It couldn't be started."); return 1; }
            open_thread(m, id);
            say(m, r == 1 ? "A thread on its branch: the thread says when it's checked out." : "A thread on its branch: the request goes once it's checked out.");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 41 && r - 1 < m->ncmp) {   /* where it compacts, chosen (roadmap 86b): the server says how it went, in the thread */
            char fe[300];
            m->pal_mode = 0;
            if (!m->e->set_compact(m->e, m->cur, m->cmp[r - 1].value, fe, sizeof fe)) say(m, fe[0] ? fe : "Couldn't ask the server.");
            else say(m, "Choosing where Claude Code compacts\xE2\x80\xA6");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 19 && r - 1 < m->nmd) {   /* a mode chosen (roadmap 57b): the server says how it went, in the thread */
            char fe[300];
            m->pal_mode = 0;
            if (!m->e->set_mode(m->e, m->cur, m->mdl[r - 1], fe, sizeof fe)) say(m, fe[0] ? fe : "Couldn't ask the server.");
            else say(m, "Switching the mode\xE2\x80\xA6");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 18 && r - 1 < m->mf_n) {   /* an MCP server fixed (roadmap 54b) */
            char fe[300];
            int w = m->mf_what[r - 1];
            const EngMcp *x = &m->mf[m->mf_srv[r - 1]];
            m->pal_mode = 0;
            if (w == 4) {   /* its address, pasted back */
                snprintf(m->mf_wait, sizeof m->mf_wait, "%s", x->name);
                snprintf(m->mf_body, sizeof m->mf_body, "Open this link (or the MCP server on the remote page, where it can be clicked), sign in; when your browser ends on a page that doesn't load, paste that page's address below:\n%s\n", x->link);
                input_set(&m->notein, "");
                m->asking_note = 8;
                return 1;
            }
            if (!m->e->mcp_fix(m->e, m->cur, x->name, w == 1 ? "signin" : w == 2 ? "restart" : "off", NULL, fe, sizeof fe)) { say(m, fe[0] ? fe : "Couldn't ask the server."); return 1; }
            if (w == 1) { snprintf(m->mf_wait, sizeof m->mf_wait, "%s", x->name); m->mf_tick = 0; say(m, "Signing in\xE2\x80\xA6"); }
            else say(m, w == 2 ? "Starting it again\xE2\x80\xA6" : "Turning it off\xE2\x80\xA6");
            return 1;
        }
        if (r >= 1 && m->pal_mode == 17 && r - 1 < m->nbt) {   /* stop it (roadmap 56b) */
            char se[300], msg[300];
            m->pal_mode = 0;
            if (m->bt[r - 1].stopping) { say(m, "It's already stopping."); return 1; }
            if (!m->e->stop_task(m->e, m->cur, m->bt[r - 1].id, se, sizeof se)) { say(m, se[0] ? se : "Couldn't stop it."); return 1; }
            snprintf(msg, sizeof msg, "Stopping the background task: %.200s", m->bt[r - 1].desc);
            say(m, msg);
            return 1;
        }
        if (r >= 1 && m->pal_mode == 16 && r - 1 < m->nac) {   /* one of the agent's own: in the message box, for you to finish (roadmap 48b); a saved prompt, its text (104) */
            char ins[80];
            snprintf(ins, sizeof ins, "%s%s ", m->ac[r - 1].insert, m->ac[r - 1].name);
            input_set(&m->in, m->ac[r - 1].saved ? m->ac[r - 1].prompt : ins);
            m->focus = F_COMPOSER;
            m->pal_mode = 0;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 7) {   /* traces: one of the two switched */
            int rec, con, days;
            if (m->e->traces(m->e, r == 1 ? !m->tr_rec : -1, r == 2 ? !m->tr_con : -1, &rec, &con, &days, err, sizeof err))
                say(m, r == 1 ? (rec ? "Each turn is recorded as a trace." : "Turns aren't recorded now.") : (con ? "Traces include prompts, replies and tool arguments now." : "Traces leave out prompts, replies and tool arguments."));
            else say(m, err[0] ? err : "Couldn't change it.");
            m->pal_mode = 0;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 6 && r - 1 < m->nlm) {   /* a model chosen: the server says whether the policy lets it */
            int i = r - 1;
            if (m->e->thread_model(m->e, m->cur, m->lm_ep[i][0] ? m->lm_ep[i] : NULL, m->lm_ep[i][0] ? m->lm_model[i] : NULL, err, sizeof err))
                say(m, m->lm_ep[i][0] ? "On the local model, from the next message." : "On the agent's own models.");
            else say(m, err[0] ? err : "Couldn't change its model.");
            m->pal_mode = 0;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 64 && r - 1 < m->ngcp) {   /* a checkpoint chosen: asked, then gone back to (roadmap 160) */
            char q[400], js[80], done[160];
            const EngCheckpoint *c = &m->gcp[r - 1];
            snprintf(q, sizeof q, "Go back to checkpoint %d (turn %d, %.15s)? What came after it is dropped. Resume the goal to go on from there.", c->n, c->turn, c->sha);
            snprintf(js, sizeof js, "{\"loop\":%d,\"checkpoint\":%d}", m->gcp_loop, c->n);
            snprintf(done, sizeof done, "Back at checkpoint %d: its thread says so.", c->n);
            yn_ask(m, "Go back to a checkpoint", q, "Go back", "/api/loops/back", js, done);
            m->pal_mode = 0;
            return 1;
        }
        if (r >= 1 && (m->pal_mode == 61 || m->pal_mode == 62 || m->pal_mode == 63)) {   /* someone, a handoff, an endpoint: asked, then removed (roadmap 159) */
            char q[400], js[200], nm[120], done[200];
            if (m->pal_mode == 61 && r - 1 < m->npp) {
                jstr(nm, sizeof nm, m->pp_names[r - 1]);
                snprintf(q, sizeof q, "Remove %s? Their link stops working.", m->pp_names[r - 1]);
                snprintf(js, sizeof js, "{\"name\":%s}", nm);
                snprintf(done, sizeof done, "Removed %s: their link no longer works.", m->pp_names[r - 1]);
                yn_ask(m, "Remove a person", q, "Remove them", "/api/people/remove", js, done);
            } else if (m->pal_mode == 62 && r - 1 < m->nhos) {
                snprintf(q, sizeof q, "Remove the handoff \"%.200s\"? It's gone for everyone.", m->hos[r - 1].title);
                snprintf(js, sizeof js, "{\"h\":%d}", m->hos[r - 1].id);
                yn_ask(m, "Remove a handoff", q, "Remove it", "/api/handoffs/remove", js, "Handoff removed.");
            } else if (m->pal_mode == 63 && r - 1 < m->nlr) {
                jstr(nm, sizeof nm, m->lr_names[r - 1]);
                snprintf(q, sizeof q, "Remove %s? Threads on it go back to their agent's own model.", m->lr_names[r - 1]);
                snprintf(js, sizeof js, "{\"name\":%s}", nm);
                snprintf(done, sizeof done, "Removed %s.", m->lr_names[r - 1]);
                yn_ask(m, "Remove an endpoint", q, "Remove it", "/api/local/remove", js, done);
            }
            m->pal_mode = 0;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 5 && r - 1 < m->nhos) {   /* a handoff chosen: read it, in the document view */
            free(m->ctx_md);
            m->ctx_md = m->e->handoff_get(m->e, m->hos[r - 1].id);
            if (!m->ctx_md) say(m, "That handoff isn't there any more.");
            else { m->clines_w = 0; m->cview.top = 0; m->cview.follow = 0; m->ctx_view = 1; m->doc_title = "Handoff"; }
            m->pal_mode = 0;
            return 1;
        }
        if (r >= 1 && m->pal_mode == 4) {   /* a sharing level chosen */
            static const char *lv[] = { "private", "watch", "comment", "approve", "control" };
            say(m, m->e->share(m->e, m->cur, lv[r - 1], err, sizeof err) ? (r == 1 ? "Private: only you can see it." : "Shared with the team.") : err[0] ? err : "Couldn't share it.");
            m->pal_mode = 0;
            return 1;
        }
        if (r >= 0 && m->pal_mode == 3) {   /* a kind chosen: now its goal */
            snprintf(m->loop_kind, sizeof m->loop_kind, "%s", r == 2 ? "uper" : r == 3 ? "qa" : r == 4 ? "ralph" : r == 5 ? "triage" : "custom");
            input_set(&m->goalin, "");
            m->asking_goal = 1;
            m->pal_mode = 0;
            return 1;
        }
        if (r >= 0 && m->pal_mode == 1) {   /* an agent chosen: now the folder */
            snprintf(m->new_agent, sizeof m->new_agent, "%s", k_agents[r - 1]);
            const EngThread *t = find(m, m->cur);
            input_set(&m->folder, t && t->folder[0] ? t->folder : m->folder_default);
            m->asking_folder = 1;
        } else if (r >= 0) run_command(m, r, &quit);
        if (!m->pal.open && !m->asking_folder) m->pal_mode = 0;
        return !quit;
    }
    if (m->undoing) {   /* "Undo the last turn?" */
        int r = modal_key(&m->ud_modal, k);
        if (r == 0 && !m->e->undo(m->e, m->cur, 0, err, sizeof err)) say(m, err[0] ? err : "Couldn't undo.");
        if (r != -1) m->undoing = 0;
        return 1;
    }
    if (m->rewinding) {   /* "Rewind to before...?" */
        int r = modal_key(&m->rw_modal, k);
        if (r == 0) { m->rewind_pending = 1; say(m, "Rewinding\xE2\x80\xA6"); }   /* it takes a moment (the files): say so first, do it on the next tick */
        if (r != -1) m->rewinding = 0;
        return 1;
    }
    if (m->appr_for == m->cur && m->cur && !m->appr_hidden) {   /* the approval comes first */
        int r = modal_key(&m->modal, k);
        if (r == -2) { m->appr_hidden = 1; say(m, "Approval hidden: Ctrl+Y to answer it."); }
        else if (r >= 0) {
            if (m->appr.no_always && r == 1) r = 2;   /* "No" is the second of two */
            const char *why = m->appr.plan && r == 2 && m->in.buf && m->in.len ? m->in.buf : NULL;   /* a plan sent back: with your words */
            int ok = why && m->e->answer_why ? m->e->answer_why(m->e, m->cur, r, why, err, sizeof err) : m->e->answer(m->e, m->cur, r, err, sizeof err);
            if (ok) {
                say(m, m->appr.codex_plan ? (r == 2 ? (why ? "Kept planning: your words went to Codex." : "Kept planning.") : "Implementing the plan.") : m->appr.plan ? (r == 2 ? "Sent back to keep planning." : "Plan approved.") : r == 2 ? "Declined." : r == 1 ? (m->appr.mcp ? "Approved for this thread." : "Approved, always.") : "Approved.");
                if (why) input_set(&m->in, "");
                m->appr_for = 0;
            }
            else say(m, err[0] ? err : "Couldn't answer.");
        }
        return 1;
    }
    if (m->team_view) {   /* the agent team: start, stop, resume, merge, discard; it scrolls */
        const char *tact = NULL;
        if (k->key == K_ESC) { m->team_view = m->ctx_view = 0; return 1; }
        if (k->key == K_CHAR && !k->mods) {
            int running = m->tm.has_team && m->tm.active;
            if (k->ch == 's') tact = running ? (m->tm.held ? NULL : "stop") : m->tm.has_plan && !m->tm.planning ? "start" : NULL;
            else if (k->ch == 'r' && running && m->tm.held) tact = "resume";
            else if (k->ch == 'm' && running && m->tm.held) tact = "finish";
            else if (k->ch == 'x' && !running) tact = "discard";
        }
        if (tact) {
            if (m->e->team_act(m->e, tact, err, sizeof err))
                say(m, !strcmp(tact, "start") ? "The agent team started." : !strcmp(tact, "stop") ? "Nothing new starts: the running tasks finish." : !strcmp(tact, "resume") ? "The agent team goes on." : !strcmp(tact, "finish") ? "Merged what landed." : "Cleared.");
            else say(m, err[0] ? err : "Couldn't.");
            team_reload(m);
            return 1;
        }
        Rect any = { 0, 0, 200, 200 };
        textview_key(&m->cview, k, any);
        return 1;
    }
    if (m->ctx_view) {   /* the context view: Esc goes back; it scrolls */
        if (m->bp_n && m->doc_title && !strcmp(m->doc_title, "Background process") && k->key == K_CHAR && !k->mods && (k->ch == 's' || k->ch == 'r' || k->ch == 'a' || k->ch == 'l')) {   /* (roadmap 139) */
            char e2[200] = "";
            if (k->ch != 'l' && !m->e->proc_act(m->e, m->cur, m->bp_n, k->ch == 's' ? "stop" : k->ch == 'r' ? "restart" : "send", e2, sizeof e2)) { say(m, e2[0] ? e2 : "Couldn't ask the server."); return 1; }
            if (k->ch == 'a') say(m, "Its last lines go to the agent with your next message.");
            bp_doc(m);
            return 1;
        }
        if (m->rp && m->doc_title && !strcmp(m->doc_title, "Replay") && (k->key == K_LEFT || k->key == K_RIGHT)) {   /* the replay: the step before or after (roadmap 138) */
            int to = m->rp_i + (k->key == K_RIGHT ? 1 : -1);
            if (to >= 0 && to < m->nrp) { m->rp_i = to; rp_doc(m); }
            return 1;
        }
        if (k->key == K_ESC) { m->ctx_view = 0; rp_free(m); }
        else { Rect any = { 0, 0, 200, 200 }; textview_key(&m->cview, k, any); }
        return 1;
    }
    if (m->spending) {   /* the spending view: Esc goes back, r looks again */
        if (k->key == K_ESC) m->spending = 0;
        else if (k->key == K_CHAR && !k->mods && k->ch == 'r') { m->sp_ok = m->e->spending && m->e->spending(m->e, &m->sp); m->plans_ok = m->e->plans && m->e->plans(m->e, m->plans, sizeof m->plans, &m->plans_asking); }
        return 1;
    }
    if (m->review) {   /* the review: files, their diffs, revert, commit */
        if (m->asking_commit) {
            if (k->key == K_ESC) { m->asking_commit = 0; return 1; }
            if (input_key(&m->commitmsg, k) == 2 && m->commitmsg.len) {
                if (m->e->commit(m->e, m->cur, m->commitmsg.buf, err, sizeof err)) { say(m, "Committed."); input_remember(&m->commitmsg); m->asking_commit = 0; review_load(m); }
                else say(m, err[0] ? err : "Couldn't commit.");
            }
            return 1;
        }
        if (m->confirming) {
            int r = modal_key(&m->confirm, k);
            if (r == 0 && m->rlv.sel < m->nchg) {
                if (m->e->revert(m->e, m->cur, m->chg[m->rlv.sel].path, err, sizeof err)) say(m, "Put back as it was committed.");
                else say(m, err[0] ? err : "Couldn't put it back.");
                review_load(m);
            }
            if (r != -1) m->confirming = 0;
            return 1;
        }
        Rect fr = { m->r_side.w, 0, 1, screen_rows_hint(m) };
        if (k->key == K_ESC || act == A_REVIEW) { m->review = 0; return 1; }
        if (k->key == K_UP || k->key == K_DOWN || k->key == K_HOME || k->key == K_END) { int s0 = m->rlv.sel; list_key(&m->rlv, k, fr); if (m->rlv.sel != s0) { m->rf_sel = -1; diff_load(m); } return 1; }
        if (k->key == K_PGUP || k->key == K_PGDN || k->key == K_MOUSE) { textview_key(&m->dview, k, box_inner(m->r_conv)); return 1; }
        if (k->key == K_CHAR && !k->mods && k->ch == 'f') { findings_list(m); return 1; }   /* (roadmap 166c) */
        if (k->key == K_CHAR && !k->mods && picked(m) && (k->ch == 'd' || k->ch == 's' || k->ch == 'o')) {   /* dismiss, resolve, reopen it */
            rf_free(&m->rf);
            if (m->e->findings(m->e, m->cur, m->rf_sel, k->ch == 'd' ? "dismissed" : k->ch == 's' ? "resolved" : "open", &m->rf, err, sizeof err) < 0)
                say(m, err[0] ? err : "Couldn't ask the server.");
            diff_load(m);
            return 1;
        }
        if (k->key == K_CHAR && !k->mods && k->ch == 'r' && m->nchg > 0) {
            snprintf(m->confirm_body, sizeof m->confirm_body, "Put %s back as it was in the last commit? %s", m->chg[m->rlv.sel].path,
                     m->chg[m->rlv.sel].untracked ? "It's new, so it will be deleted." : "Its changes will be lost.");
            m->confirm = (Modal){ "Revert a file", m->confirm_body, { "Yes", "No" }, 2, 1 };
            m->confirming = 1;
            return 1;
        }
        if (k->key == K_CHAR && !k->mods && k->ch == 'c' && m->nchg > 0) { m->asking_commit = 1; input_set(&m->commitmsg, ""); return 1; }
        if (k->key == K_CHAR && !k->mods && k->ch == 'e') {   /* the explanation, or back to the diff */
            m->explaining = !m->explaining;
            if (m->explaining) { free(m->explain_md); m->explain_md = m->e->explain ? m->e->explain(m->e, m->cur) : NULL; m->elines_w = 0; m->dview.top = 0; }
            return 1;
        }
        if (act == A_PALETTE) { open_commands(m); return 1; }
        return 1;
    }
    switch (act) {   /* the actions, whatever keys they're on */
    case A_REVIEW: run_command(m, C_REVIEW, &quit); return 1;
    case A_PALETTE: open_commands(m); return 1;
    case A_NEW: run_command(m, C_NEW, &quit); return 1;
    case A_STOP: run_command(m, C_STOP, &quit); return 1;
    case A_SIDEBAR: run_command(m, C_SIDEBAR, &quit); return 1;
    case A_APPROVAL: run_command(m, C_APPROVAL, &quit); return 1;
    case A_NEXT_WAITING: next_waiting(m); return 1;
    case A_PREV_THREAD: step_thread(m, -1); return 1;
    case A_NEXT_THREAD: step_thread(m, 1); return 1;
    case A_HELP: m->help = 1; return 1;
    case A_SPENDING: run_command(m, C_SPENDING, &quit); return 1;
    case A_FOCUS_NEXT: m->focus = (m->focus + 1) % 3; if (m->focus == F_SIDEBAR && !(m->sidebar && m->r_side.w)) m->focus = F_COMPOSER; return 1;
    case A_FOCUS_PREV: m->focus = (m->focus + 2) % 3; if (m->focus == F_SIDEBAR && !(m->sidebar && m->r_side.w)) m->focus = F_CONVERSATION; return 1;
    default: break;
    }
    if (k->key == K_PGUP || k->key == K_PGDN) { textview_key(&m->view, k, box_inner(m->r_conv)); return 1; }
    if (k->key == K_MOUSE) {
        if (rect_has(m->r_side, k->mx, k->my)) {
            Rect in = box_inner(m->r_side);
            if (list_key(&m->lv, k, in) && k->button == MBT_LEFT && m->lv.sel < m->n) open_thread(m, m->list[m->lv.sel].id);
            m->focus = F_SIDEBAR;
        } else if (rect_has(m->r_conv, k->mx, k->my)) { textview_key(&m->view, k, box_inner(m->r_conv)); }
        else if (rect_has(m->r_comp, k->mx, k->my)) m->focus = F_COMPOSER;
        return 1;
    }
    if (m->focus == F_SIDEBAR) {
        if (k->key == K_ENTER && m->lv.sel < m->n) { open_thread(m, m->list[m->lv.sel].id); m->focus = F_COMPOSER; return 1; }
        if (list_key(&m->lv, k, box_inner(m->r_side))) { if (m->lv.sel < m->n) open_thread(m, m->list[m->lv.sel].id); return 1; }
        if (k->key == K_CHAR && !k->mods) { m->focus = F_COMPOSER; input_key(&m->in, k); }   /* typing goes to the composer */
        return 1;
    }
    if (m->focus == F_CONVERSATION) {
        if (textview_key(&m->view, k, box_inner(m->r_conv))) return 1;
        if (k->key == K_CHAR && !k->mods) { m->focus = F_COMPOSER; input_key(&m->in, k); }
        return 1;
    }
    int r = input_key(&m->in, k);   /* the composer */
    if (r == 2 && m->in.len) {
        if (!m->cur) say(m, "Start a thread first: Ctrl+N.");
        else if (m->e->send(m->e, m->cur, m->in.buf, err, sizeof err)) {
            int side = !strncasecmp(m->in.buf, "/btw", 4) && (!m->in.buf[4] || m->in.buf[4] == ' ');   /* (a question on the side, roadmap 87b) */
            input_remember(&m->in); m->view.follow = 1;
            const EngThread *st = find(m, m->cur);
            say(m, !side ? "Sent." : st && !strcasecmp(st->agent, "codex") ? "Asked on the side: Codex's answer comes in the thread, and it isn't added to the conversation." : "Asked on the side: Claude Code's answer comes in the thread, and it isn't added to the conversation.");
        }
        else say(m, err[0] ? err : "Couldn't send.");
    }
    return 1;
}

static int screen_rows_hint(const MainScreen *m) { return m->r_conv.h > 2 ? m->r_conv.h - 2 : 10; }

static const uint32_t k_agent_colours[12] = { 0xD97757, 0x10A37F, 0x9CA3AF, 0xFAB43C, 0x5A8CF0, 0x4285F4, 0x965AE6, 0xE65A78, 0x6EC8DC, 0xB5BD68, 0xDE935F, 0x81A2BE };

static void draw_spending(MainScreen *m, Screen *s, int W, int H)   /* 30 days as bars stacked by agent, the legend, the projects */
{
    const Theme *th = m->th;
    Rect r = { 0, 0, W, H - 1 };
    char t[120];
    snprintf(t, sizeof t, "Spending \xC2\xB7 last 30 days \xC2\xB7 $%.2f", m->sp_ok ? m->sp.total : 0.0);
    box_draw(s, r, t, th, 1);
    Rect in = box_inner(r);
    if (!m->sp_ok) { screen_text(s, in.x + 2, in.y + 1, "The engine couldn't say what was spent.", th->dim, in.w - 4); return; }
    double peak = 0;
    for (int d = 0; d < 30; d++) { double v = 0; for (int a = 0; a < m->sp.nagents; a++) v += m->sp.day[d][a]; if (v > peak) peak = v; }
    int pl = 0;   /* the plans' lines, under the projects (roadmap 58b): the bars make room */
    if (m->plans_ok) { pl = 2 + (m->plans_asking && !m->plans[0]); for (const char *c = m->plans; *c; c++) pl += *c == '\n'; if (m->plans[0]) pl++; }
    int ch = in.h - 8 - (m->sp.nproj > 4 ? 4 : m->sp.nproj) - pl;
    if (ch > 14) ch = 14;
    if (ch < 3) ch = 3;
    int bw = (in.w - 12) / 30;
    if (bw < 1) bw = 1;
    if (bw > 3) bw = 3;
    int x0 = in.x + 10, base = in.y + 1 + ch;   /* the bars' baseline */
    char lbl[32];
    snprintf(lbl, sizeof lbl, "$%.2f", peak);
    screen_text(s, in.x + 1, in.y + 1, lbl, th->dim, 8);
    screen_text(s, in.x + 1, base - 1, "$0", th->dim, 8);
    for (int d = 0; d < 30; d++) {
        int y = base, cum = 0;
        double sum = 0;
        for (int a = 0; a < m->sp.nagents; a++) {   /* stacked: each agent's share, rounded so the bar adds up */
            sum += m->sp.day[d][a];
            int upto = peak > 0 ? (int)(sum / peak * ch + 0.5) : 0;
            Style st = { k_agent_colours[a % 12], VT_DEFAULT, 0 };
            for (; cum < upto; cum++) screen_fill(s, x0 + d * bw, --y, bw > 1 ? bw - 1 : 1, 1, 0x2588, st);
        }
        if (!cum) screen_fill(s, x0 + d * bw, base - 1, bw > 1 ? bw - 1 : 1, 1, 0x2581, th->frame);   /* nothing that day */
    }
    screen_text(s, x0, base, m->sp.first, th->dim, 12);
    screen_text(s, x0 + 30 * bw - 10, base, m->sp.last, th->dim, 12);
    int y = base + 2, x = in.x + 2;
    for (int a = 0; a < m->sp.nagents; a++) {   /* the legend */
        char e[64];
        snprintf(e, sizeof e, "%s $%.2f", m->sp.agent[a], m->sp.agent_total[a]);
        int w = utf8_columns(e) + 4;
        if (x + w > in.x + in.w) { x = in.x + 2; y++; }
        screen_fill(s, x, y, 1, 1, 0x25A0, (Style){ k_agent_colours[a % 12], VT_DEFAULT, 0 });
        screen_text(s, x + 2, y, e, th->text, w);
        x += w + 2;
    }
    y += 2;
    if (m->sp.nproj) screen_text(s, in.x + 2, y++, "By project", th->heading, in.w - 4);
    for (int p = 0; p < m->sp.nproj && y < in.y + in.h - pl; p++, y++) {
        char v[32];
        snprintf(v, sizeof v, "$%.2f", m->sp.proj_cost[p]);
        screen_text(s, in.x + 2, y, m->sp.proj[p], th->text, 30);
        screen_text(s, in.x + 34, y, v, th->dim, 12);
    }
    if (!m->plans_ok || y + 2 >= in.y + in.h) return;   /* how much of each plan is used (roadmap 58b) */
    y++;
    screen_text(s, in.x + 2, y++, "Your plans", th->heading, in.w - 4);
    if (m->plans_asking && !m->plans[0]) screen_text(s, in.x + 2, y++, "Asking Claude Code and Codex\xE2\x80\xA6", th->dim, in.w - 4);
    for (const char *l = m->plans; *l && y < in.y + in.h; y++) {
        const char *e = strchr(l, '\n');
        size_t n = e ? (size_t)(e - l) : strlen(l);
        char line[400];
        snprintf(line, sizeof line, "%.*s", (int)(n < 399 ? n : 399), l);
        screen_text(s, in.x + 2, y, line, line[0] == '-' ? th->text : th->heading, in.w - 4);
        l += n + (e ? 1 : 0);
    }
}

static void draw_review(MainScreen *m, Screen *s, int sw, int W, int H)   /* files on the left, the diff on the right */
{
    const Theme *th = m->th;
    int fw = (W - sw) / 3 < 24 ? 24 : (W - sw) / 3 > 44 ? 44 : (W - sw) / 3;
    Rect files = { sw, 0, fw, H - 1 }, diff = { sw + fw, 0, W - sw - fw, H - 1 };
    m->r_conv = diff;
    char t[80];
    if (m->nchg < 0) snprintf(t, sizeof t, "Changes");
    else snprintf(t, sizeof t, "Changes \xC2\xB7 %d file%s", m->nchg, m->nchg == 1 ? "" : "s");
    box_draw(s, files, t, th, 1);
    Rect fi = box_inner(files);
    if (m->nchg < 0) screen_text(s, fi.x + 1, fi.y, "Not a git repository.", th->dim, fi.w - 2);
    else if (!m->nchg) screen_text(s, fi.x + 1, fi.y, "Nothing changed.", th->dim, fi.w - 2);   /* short: the list is narrow */
    list_draw(&m->rlv, s, fi, th, 1);
    box_draw(s, diff, m->explaining ? "Explanation (e: the diff)" : m->nchg > 0 && m->rlv.sel < m->nchg ? m->chg[m->rlv.sel].path : "Diff", th, 0);
    Rect di = box_inner(diff);
    di.x += 1; di.w -= 2;
    m->dview.lines = &m->dlines;
    if (m->explaining) {   /* the explanation, as Markdown, where the diff was */
        if (m->elines_w != di.w) { tlines_clear(&m->elines); const char *md = m->explain_md ? m->explain_md : "*No explanation: the engine couldn't say.*"; md_term(md, strlen(md), di.w, th, &m->elines); m->elines_w = di.w; }
        m->dview.lines = &m->elines;
        textview_draw(&m->dview, s, di, th);
        goto overlays;
    }
    if (!m->nchg) screen_text(s, di.x, di.y, "Everything is as it was in the last commit.", th->dim, di.w);   /* the full word, where there's room */
    else if (m->nchg < 0) screen_text(s, di.x, di.y, "This thread's folder isn't in a git repository, so there's nothing to review.", th->dim, di.w);
    textview_draw(&m->dview, s, di, th);
overlays:
    if (m->confirming) modal_draw(&m->confirm, s, th);
    if (m->asking_commit) {
        Modal q = { "Commit", "A message for the commit (Enter to commit, Esc to cancel):", { "Commit" }, 1, 0 };
        modal_draw(&q, s, th);
        int w = W > 70 ? 60 : W - 4;
        Rect fr = { (W - w) / 2 + 3, modal_field_y(&q, s), w - 6, 1 };
        screen_fill(s, fr.x, fr.y, fr.w, 1, ' ', th->sel_dim);
        input_draw(&m->commitmsg, s, fr, th, 1, NULL);
    }
}

static void board_reload(MainScreen *m)   /* the cards again: the same column, the card kept in range */
{
    free(m->bc);
    m->bc = NULL;
    m->nbc = m->e->board ? m->e->board(m->e, &m->bc, &m->batch) : 0;
}

static int board_ncol(const MainScreen *m, int col) { int n = 0; for (int i = 0; i < m->nbc; i++) n += m->bc[i].col == col; return n; }

static EngCard *board_card(MainScreen *m, int col, int row)   /* the row-th card in column col */
{
    for (int i = 0; i < m->nbc; i++) if (m->bc[i].col == col && row-- == 0) return &m->bc[i];
    return NULL;
}

static void draw_board(MainScreen *m, Screen *s, int W, int H)   /* six columns, the cards in each, the batch */
{
    static const char *k_cols[6] = { "Backlog", "Queued", "Working", "Needs you", "Review", "Done" };
    const Theme *th = m->th;
    char title[160];
    if (m->batch.state[0] && strcmp(m->batch.state, "none"))
        snprintf(title, sizeof title, "Board \xC2\xB7 batch %s: %d queued, %d running, %d done%s", m->batch.state, m->batch.queued, m->batch.running, m->batch.done, m->batch.failed ? ", some failed" : "");
    else snprintf(title, sizeof title, "Board");
    Rect r = { 0, 0, W, H - 1 };
    screen_fill(s, r.x, r.y, r.w, r.h, ' ', th->text);   /* over everything */
    box_draw(s, r, title, th, 1);
    Rect in = box_inner(r);
    int cw = in.w / 6;
    for (int c = 0; c < 6; c++) {
        int x = in.x + c * cw, w = c == 5 ? in.w - 5 * cw : cw;
        char head[40];
        snprintf(head, sizeof head, " %d %s (%d)", c + 1, k_cols[c], board_ncol(m, c));
        screen_text(s, x, in.y, head, c == m->bcol ? th->accent : th->dim, w - 1);
        int row = 0;
        for (int i = 0; i < m->nbc; i++) {
            const EngCard *bc = &m->bc[i];
            if (bc->col != c) continue;
            int y = in.y + 2 + row * 2;
            if (y + 1 >= in.y + in.h) break;
            int sel = c == m->bcol && row == m->brow;
            char t1[260], t2[140];
            snprintf(t1, sizeof t1, " %s", bc->text);
            for (char *q = t1; *q; q++) if (*q == '\n') *q = ' ';
            if (!strcmp(bc->kind, "thread")) snprintf(t2, sizeof t2, " %s%s%s", bc->agent, bc->branch[0] ? " \xC2\xB7 " : "", bc->branch);
            else snprintf(t2, sizeof t2, " %s", !strcmp(bc->kind, "backlog") ? "Enter starts it" : "queued in the batch");
            if (sel) screen_fill(s, x, y, w - 1, 2, ' ', th->sel);
            screen_text(s, x, y, t1, sel ? th->sel : th->text, w - 1);
            screen_text(s, x, y + 1, t2, sel ? th->sel : th->dim, w - 1);
            row++;
        }
    }
    status_draw(s, (Rect){ 0, H - 1, W, 1 }, m->status[0] && time(NULL) - m->status_at < 5 ? m->status : "Board",
                "\xE2\x86\x90\xE2\x86\x92\xE2\x86\x91\xE2\x86\x93 card \xC2\xB7 1-6 move \xC2\xB7 Enter open/start \xC2\xB7 a add \xC2\xB7 e edit \xC2\xB7 d remove \xC2\xB7 b batch \xC2\xB7 s/r stop/resume \xC2\xB7 Esc back", th);
    if (m->asking_card || m->asking_batch) {
        Modal q = { m->asking_card == 2 ? "Edit a backlog card" : m->asking_card ? "Add a card to the backlog" : "Run a task batch",
                    m->asking_card == 2 ? "The task, changed (it's sent to the agent when you start the card). Enter to save, Esc to cancel" : m->asking_card ? "The task (it's sent to the agent when you start the card). Enter to add, Esc to cancel"
                                   : "The tasks, one per line (Alt+Enter for a new line): each runs as its own thread, two at a time. Enter to start", { "OK" }, 1, 0 };
        modal_draw(&q, s, th);
        int w = W > 80 ? 70 : W - 4, h = m->asking_batch ? 5 : 1;
        Rect fr = { (W - w) / 2 + 3, H / 2 - (h > 1 ? 1 : 0), w - 6, h };
        screen_fill(s, fr.x, fr.y, fr.w, fr.h, ' ', th->sel_dim);
        input_draw(m->asking_card ? &m->cardin : &m->batchin, s, fr, th, 1, NULL);
    }
}

static void draw_races(MainScreen *m, Screen *s, int W, int H)   /* a race: its attempts, the judge's pick, why */
{
    const Theme *th = m->th;
    Rect r = { 0, 0, W, H - 1 };
    const EngRace *R = m->rcsel < m->nrc ? &m->rc[m->rcsel] : NULL;
    char title[360];
    if (R) snprintf(title, sizeof title, "Race %d of %d: %.250s", m->nrc - m->rcsel, m->nrc, R->task);
    else snprintf(title, sizeof title, "Races");
    for (char *c = title; *c; c++) if (*c == '\n') *c = ' ';
    screen_fill(s, r.x, r.y, r.w, r.h, ' ', th->text);   /* over everything */
    box_draw(s, r, title, th, 1);
    Rect in = box_inner(r);
    if (!R) screen_text(s, in.x + 2, in.y + 1, "No races yet: n races agents on a task, each in its own worktree.", th->dim, in.w - 4);
    int y = in.y;
    for (int i = 0; R && i < R->n && y < in.y + in.h - 1; i++, y++) {
        const EngRacer *a = &R->a[i];
        char nm[40], info[160], line[260];
        snprintf(nm, sizeof nm, "%s%s", R->winner == i ? "\xE2\x98\x85 " : "  ", a->agent);   /* the judge's pick */
        if (a->stats) snprintf(info, sizeof info, "%d file%s   +%d \xE2\x88\x92%d   \xC2\xB7   %dm %02ds   \xC2\xB7   $%.2f", a->files, a->files == 1 ? "" : "s", a->added, a->removed,
                               a->seconds / 60, a->seconds % 60, a->cost);
        else snprintf(info, sizeof info, "%dm %02ds   \xC2\xB7   $%.2f", a->seconds / 60, a->seconds % 60, a->cost);
        snprintf(line, sizeof line, "%-16s %-10s %s", nm, a->state, info);
        Style st = i == m->atsel ? th->sel : !strcmp(a->state, "merged") ? th->ok : !strcmp(a->state, "failed") ? th->err : !strcmp(a->state, "needs you") ? th->accent
                 : !strcmp(a->state, "discarded") ? th->dim : th->text;
        if (i == m->atsel) screen_fill(s, in.x, y, in.w, 1, ' ', th->sel);
        screen_text(s, in.x + 2, y, line, st, in.w - 4);
    }
    if (R) {   /* the judge: reading, or its pick and why */
        y++;
        char jl[700];
        if (R->judging) snprintf(jl, sizeof jl, "A judge is comparing the attempts\xE2\x80\xA6");
        else if (R->winner >= 0 && R->winner < R->n) snprintf(jl, sizeof jl, "The judge picks #%d (%s). The pick is yours: w.", R->winner + 1, R->a[R->winner].agent);
        else if (R->why[0]) snprintf(jl, sizeof jl, "The judge made %s. Compare them yourself.", R->why);
        else jl[0] = 0;
        if (jl[0] && y < in.y + in.h) screen_text(s, in.x + 2, y++, jl, R->judging ? th->dim : th->accent, in.w - 4);
        for (const char *p = R->winner >= 0 ? R->why : ""; *p && y < in.y + in.h; y++) {   /* why, line by line */
            const char *nl = strchr(p, '\n');
            int L = nl ? (int)(nl - p) : (int)strlen(p);
            char ln[600];
            snprintf(ln, sizeof ln, "%.*s", L < 599 ? L : 599, p);
            screen_text(s, in.x + 2, y, ln, th->dim, in.w - 4);
            p = nl ? nl + 1 : p + L;
        }
    }
    status_draw(s, (Rect){ 0, H - 1, W, 1 }, m->status[0] && time(NULL) - m->status_at < 5 ? m->status : "Races", "\xE2\x86\x91\xE2\x86\x93 attempt \xC2\xB7 \xE2\x86\x90\xE2\x86\x92 race \xC2\xB7 j ask a judge \xC2\xB7 g go on \xC2\xB7 w pick winner \xC2\xB7 Enter its thread \xC2\xB7 n new \xC2\xB7 Esc back", th);
    if (m->picking) modal_draw(&m->pk_modal, s, th);
}

static void draw_race_agents(MainScreen *m, Screen *s, int W, int H)   /* which agents race */
{
    const Theme *th = m->th;
    int w = W > 60 ? 50 : W - 4, h = 9 + 4;
    Rect r = { (W - w) / 2, (H - h) / 2, w, h };
    screen_fill(s, r.x, r.y, r.w, r.h, ' ', th->text);
    box_draw(s, r, "Race agents on a task", th, 1);
    Rect in = box_inner(r);
    screen_text(s, in.x + 1, in.y, "Each gets the task in its own worktree.", th->dim, in.w - 2);
    for (int i = 0; i < 9; i++) {
        char line[60];
        snprintf(line, sizeof line, "[%s] %s", m->race_tick[i] ? "x" : " ", k_agent_names[i]);
        if (i == m->agsel) screen_fill(s, in.x, in.y + 2 + i, in.w, 1, ' ', th->sel);
        screen_text(s, in.x + 2, in.y + 2 + i, line, i == m->agsel ? th->sel : th->text, in.w - 4);
    }
    status_draw(s, (Rect){ 0, H - 1, W, 1 }, "Race", "\xE2\x86\x91\xE2\x86\x93 choose \xC2\xB7 Space tick \xC2\xB7 Enter next: the task \xC2\xB7 Esc cancel", th);
}

void ms_draw(MainScreen *m, Screen *s)
{
    const Theme *th = m->th;
    int W = screen_cols(s), H = screen_rows(s);
    int sw = m->sidebar && W >= 70 ? (W / 4 < 24 ? 24 : W / 4 > 36 ? 36 : W / 4) : 0;   /* narrow: the conversation gets it all */
    int comp_rows = 1;
    for (const char *p = m->in.buf; p && *p; p++) if (*p == '\n') comp_rows++;
    if (comp_rows > 5) comp_rows = 5;
    int comph = comp_rows + 2;
    m->r_side = (Rect){ 0, 0, sw, H - 1 };
    m->r_conv = (Rect){ sw, 0, W - sw, H - 1 - comph };
    m->r_comp = (Rect){ sw, H - 1 - comph, W - sw, comph };
    if (sw) {
        char title[32];
        snprintf(title, sizeof title, "Threads %d", m->n);
        box_draw(s, m->r_side, title, th, m->focus == F_SIDEBAR);
        Rect in = box_inner(m->r_side);
        if (!m->n) screen_text(s, in.x + 1, in.y, "None yet: Ctrl+N", th->dim, in.w - 2);
        list_draw(&m->lv, s, in, th, m->focus == F_SIDEBAR);
    }
    if (m->tv_view) {   /* the recorded turns, newest first, and what they're filtered by */
        Rect r = { 0, 0, W, H - 1 };
        screen_fill(s, r.x, r.y, r.w, r.h, ' ', th->text);
        box_draw(s, r, "Traces", th, 1);
        Rect in = box_inner(r);
        const char *pb = strrchr(m->tv_project, '/');
        char fl[700];
        snprintf(fl, sizeof fl, "agent: %s  \xC2\xB7  project: %s  \xC2\xB7  day: %s  \xC2\xB7  %s", m->tv_agent[0] ? m->tv_agent : "any", m->tv_project[0] ? (pb ? pb + 1 : m->tv_project) : "any",
                 m->tv_day[0] ? m->tv_day : "any", m->tv_failed ? "only what failed" : "everything");
        screen_text(s, in.x + 2, in.y, fl, th->dim, in.w - 4);
        screen_text(s, in.x + 2, in.y + 1, m->tv.n || m->tv.totals[0] ? m->tv.totals : "", th->text, in.w - 4);
        int rows = in.h - 3;
        if (!m->tv.n) screen_text(s, in.x + 2, in.y + 3, m->tv_agent[0] || m->tv_project[0] || m->tv_day[0] || m->tv_failed ? "No turn matches these filters." : "No turns recorded yet.", th->dim, in.w - 4);
        if (m->tv_sel < m->tv_top) m->tv_top = m->tv_sel;
        if (rows > 0 && m->tv_sel >= m->tv_top + rows) m->tv_top = m->tv_sel - rows + 1;
        for (int i = m->tv_top, y = in.y + 3; i < m->tv.n && y < in.y + in.h; i++, y++) {
            Style st = i == m->tv_sel ? th->sel : m->tv.t[i].failed ? th->err : th->text;
            if (i == m->tv_sel) screen_fill(s, in.x, y, in.w, 1, ' ', th->sel);
            screen_text(s, in.x + 2, y, m->tv.t[i].line, st, in.w - 4);
        }
        status_draw(s, (Rect){ 0, H - 1, W, 1 }, "Traces", "\xE2\x86\x91\xE2\x86\x93 choose \xC2\xB7 Enter its timeline \xC2\xB7 a agent \xC2\xB7 p project \xC2\xB7 d day \xC2\xB7 f only what failed \xC2\xB7 r refresh \xC2\xB7 Esc back", th);
        return;
    }
    if (m->loops_view) {   /* every loop: its kind, state, iteration, stage, why */
        Rect r = { 0, 0, W, H - 1 };
        screen_fill(s, r.x, r.y, r.w, r.h, ' ', th->text);   /* over everything */
        box_draw(s, r, "Loops", th, 1);
        Rect in = box_inner(r);
        if (!m->nlp) screen_text(s, in.x + 2, in.y + 1, "No loops yet: n starts one on this thread.", th->dim, in.w - 4);
        for (int i = 0; i < m->nlp && i < in.h - 1; i++) {
            const EngLoop *L = &m->lp[i];
            char line[400];
            if (L->is_goal) {   /* a goal: its name, where it stands */
                char chk[40] = "", bud[40] = "";
                if (L->total > 0) snprintf(chk, sizeof chk, "  \xC2\xB7  checks %d/%d", L->passed, L->total);
                if (L->budget > 0) snprintf(bud, sizeof bud, " of $%.2f", L->budget);
                snprintf(line, sizeof line, "#%d  goal    %-8s  %.40s  \xC2\xB7  turn %d%s  \xC2\xB7  $%.2f%s  \xC2\xB7  %d milestone%s%s%.100s", L->id, L->state, L->name, L->iteration, chk, L->spent, bud,
                         L->milestones, L->milestones == 1 ? "" : "s", L->progress[0] ? "  \xC2\xB7  " : "", L->why[0] && strcmp(L->state, "working") ? L->why : L->progress);
            } else
            snprintf(line, sizeof line, "#%d  %-6s  %-8s  iteration %d%s%s%s%s", L->id, L->kind, L->state, L->iteration, L->stage[0] ? "  \xC2\xB7  " : "", L->stage,
                     L->why[0] ? "  \xC2\xB7  " : "", L->why);
            Style st = i == m->lsel ? th->sel : !strcmp(L->state, "done") ? th->ok : !strcmp(L->state, "stuck") || !strcmp(L->state, "failed") ? th->err : th->text;
            if (i == m->lsel) screen_fill(s, in.x, in.y + i, in.w, 1, ' ', th->sel);
            screen_text(s, in.x + 2, in.y + i, line, st, in.w - 4);
        }
        status_draw(s, (Rect){ 0, H - 1, W, 1 }, "Loops", "\xE2\x86\x91\xE2\x86\x93 choose \xC2\xB7 p pause/resume \xC2\xB7 s stop \xC2\xB7 r a goal's report \xC2\xB7 b back to a checkpoint \xC2\xB7 n new \xC2\xB7 Esc back", th);
        return;
    }
    if (m->races_view) { draw_races(m, s, W, H); return; }
    if (m->board_view) { draw_board(m, s, W, H); return; }
    if (m->ctx_view) {   /* a document (the context, the outline, a handoff), as Markdown: over the whole screen */
        screen_fill(s, 0, 0, W, H, ' ', STYLE_PLAIN);
        Rect r = { 0, 0, W, H - 1 };
        box_draw(s, r, m->doc_title ? m->doc_title : "", th, 1);
        Rect in = box_inner(r);
        in.x += 2; in.w -= 4;
        if (m->clines_w != in.w) { tlines_clear(&m->clines); const char *md = m->ctx_md ? m->ctx_md : "*The engine couldn't say.*"; md_term(md, strlen(md), in.w, th, &m->clines); m->clines_w = in.w; }
        m->cview.lines = &m->clines;
        textview_draw(&m->cview, s, in, th);
        status_draw(s, (Rect){ 0, H - 1, W, 1 }, (m->team_view || (m->doc_title && !strcmp(m->doc_title, "Background process"))) && m->status[0] && time(NULL) - m->status_at < 5 ? m->status : m->doc_title ? m->doc_title : "",
                    m->team_view ? team_keys(m) : "Esc back \xC2\xB7 PgUp/PgDn scroll", th);
        return;
    }
    if (m->spending) {
        draw_spending(m, s, W, H);
        status_draw(s, (Rect){ 0, H - 1, W, 1 }, "Spending", "Esc back \xC2\xB7 r refresh", m->th);
        return;
    }
    if (m->review) {
        draw_review(m, s, sw, W, H);
        char left[200];
        snprintf(left, sizeof left, "%s", m->status[0] && time(NULL) - m->status_at < 5 ? m->status : "Review");
        status_draw(s, (Rect){ 0, H - 1, W, 1 }, left, "\xE2\x86\x91\xE2\x86\x93 files \xC2\xB7 f findings \xC2\xB7 e explain \xC2\xB7 r revert \xC2\xB7 c commit \xC2\xB7 PgUp/PgDn scroll \xC2\xB7 Esc back", m->th);
        if (m->pal.open) palette_draw(&m->pal, s, m->th);
        return;
    }
    const EngThread *t = find(m, m->cur);
    char ctitle[260];
    snprintf(ctitle, sizeof ctitle, "%s%s%s", t ? (t->title[0] ? t->title : "New thread") : "c3", t ? " \xC2\xB7 " : "", t ? t->agent : "");
    box_draw(s, m->r_conv, ctitle, th, m->focus == F_CONVERSATION);
    Rect ci = box_inner(m->r_conv);
    ci.x += 1; ci.w -= 2;
    if (m->lines_w != ci.w) {   /* render the Markdown at this width */
        tlines_clear(&m->lines);
        char *welcome = NULL;
        if (t && !(m->md && *m->md)) {   /* an empty thread: where it is, and safe first tasks (work/onboarding) */
            const char *agents[2] = { t->agent, NULL };
            const char *base = strrchr(t->folder, '/') ? strrchr(t->folder, '/') + 1 : t->folder;
            welcome = welcome_markdown(agents, t->kind, base);
        }
        const char *md = m->md && *m->md ? m->md : welcome ? welcome
                                                    : "# Welcome to c3\n\nNo threads yet. Press **Ctrl+N** to start one, **Ctrl+K** for everything else.";
        md_term(md, strlen(md), ci.w, th, &m->lines);
        free(welcome);
        m->lines_w = ci.w;
    }
    textview_draw(&m->view, s, ci, th);
    char rtitle[400];   /* while it retries an API error, that's what it says (roadmap 42b) */
    if (t && t->busy && t->retrying[0]) snprintf(rtitle, sizeof rtitle, "Message \xC2\xB7 %s", t->retrying);
    else if (t && t->busy && t->running[0]) snprintf(rtitle, sizeof rtitle, "Message \xC2\xB7 %s \xC2\xB7 Enter sends it in now", t->running);   /* what's running now (roadmap 66b) */
    else snprintf(rtitle, sizeof rtitle, "Message \xC2\xB7 %s", "the agent is working \xC2\xB7 Enter sends it in now");   /* (into the running turn: roadmap 61b) */
    if (t && !t->busy && t->background) snprintf(rtitle, sizeof rtitle, "Message \xC2\xB7 %d task%s in the background", t->background, t->background == 1 ? "" : "s");   /* (roadmap 44b) */
    box_draw(s, m->r_comp, t && (t->busy || t->background) ? rtitle : "Message", th, m->focus == F_COMPOSER);
    Rect pi = box_inner(m->r_comp);
    pi.x += 1; pi.w -= 2;
    input_draw(&m->in, s, pi, th, m->focus == F_COMPOSER && !m->pal.open && !m->asking_folder, t ? "Type a message, Enter to send" : "Ctrl+N starts a thread");
    char left[420];
    if (m->status[0] && time(NULL) - m->status_at < 5) snprintf(left, sizeof left, "%s", m->status);
    else if (t) snprintf(left, sizeof left, "%s%s%s%s%s%s%s%s \xC2\xB7 %s%s%s", t->agent, t->local[0] ? " \xC2\xB7 " : "", t->local[0] ? (t->model[0] ? t->model : "default") : "", t->local[0] ? " (local)" : "", !t->mine && t->owner[0] ? " \xC2\xB7 " : "", !t->mine && t->owner[0] ? t->owner : "",
                         !t->mine && t->owner[0] ? "'s" : "", t->share[0] && strcmp(t->share, "private") ? (!strcmp(t->share, "watch") ? " \xC2\xB7 shared: watch" : !strcmp(t->share, "comment") ? " \xC2\xB7 shared: comment"
                         : !strcmp(t->share, "approve") ? " \xC2\xB7 shared: approve" : " \xC2\xB7 shared: control") : "", t->waiting ? "needs you (Ctrl+Y)" : t->busy ? "working\xE2\x80\xA6" : "ready",
                         t->waiting || t->busy ? "" : t->done == 2 ? " \xC2\xB7 \xE2\x9C\x97 not done" : t->done == 1 ? " \xC2\xB7 \xE2\x9C\x93 done" : "",
                         t->sandbox == 2 ? " \xC2\xB7 \xF0\x9F\x94\x92 sandboxed" : t->sandbox == 1 ? " \xC2\xB7 partly sandboxed" : t->sandbox == 0 ? " \xC2\xB7 not sandboxed" : "");   /* only when a policy applies */
    else snprintf(left, sizeof left, "c3");
    if (t && t->fill[0] && !(m->status[0] && time(NULL) - m->status_at < 5)) {   /* how full, by Claude Code's own measure (roadmap 85b) */
        size_t L = strlen(left);
        snprintf(left + L, sizeof left - L, " \xC2\xB7 %s%s", t->fill, t->full == 2 ? ", soon" : t->full == 1 ? " \xE2\x80\x94 getting full" : "");
    }
    if (t && t->git_did[0] && !(m->status[0] && time(NULL) - m->status_at < 5)) {   /* what Claude Code last did to the repository (roadmap 91b) */
        size_t L = strlen(left);
        snprintf(left + L, sizeof left - L, " \xC2\xB7 last: %s", t->git_did);
    }
    char hints[300];   /* from the keymap: rebind a key and the hint follows */
    snprintf(hints, sizeof hints, "%s commands \xC2\xB7 %s keys \xC2\xB7 %s new \xC2\xB7 %s review \xC2\xB7 %s focus \xC2\xB7 %s quit", keymap_label(&m->km, A_PALETTE), keymap_label(&m->km, A_HELP),
             keymap_label(&m->km, A_NEW), keymap_label(&m->km, A_REVIEW), keymap_label(&m->km, A_FOCUS_NEXT), keymap_label(&m->km, A_QUIT));
    status_draw(s, (Rect){ 0, H - 1, W, 1 }, left, hints, th);
    if (m->appr_for == m->cur && m->cur && !m->appr_hidden && !m->pal.open) modal_draw(&m->modal, s, th);
    if (m->pal.open) palette_draw(&m->pal, s, th);
    if (m->rewinding) modal_draw(&m->rw_modal, s, th);
    if (m->undoing) modal_draw(&m->ud_modal, s, th);
    if (m->plug_asking) modal_draw(&m->pg_modal, s, th);
    if (m->yn_on) modal_draw(&m->yn, s, th);
    if (m->help) {   /* every action and its key */
        int w = W > 64 ? 56 : W - 4, h = A_COUNT + 4;
        Rect r = { (W - w) / 2, (H - h) / 2 > 0 ? (H - h) / 2 : 0, w, h };
        screen_fill(s, r.x, r.y, r.w, r.h, ' ', th->text);
        box_draw(s, r, "Keys", th, 1);
        for (int a = 0; a < A_COUNT && r.y + 2 + a < r.y + r.h - 1; a++) {
            screen_text(s, r.x + 3, r.y + 2 + a, keymap_describe(a), th->text, w - 20);
            screen_text(s, r.x + w - 16, r.y + 2 + a, keymap_label(&m->km, a), th->accent, 14);
        }
    }
    if (m->ask_for == m->cur && m->cur && !m->ask_hidden && !m->ask_filling && !m->appr_for && !m->pal.open) modal_draw(&m->ask_modal, s, th);
    if (m->ask_for == m->cur && m->cur && m->ask_filling && m->ask_fi < m->askf.n) {   /* the form's field: what it is, and its choices */
        const MaField *x = &m->askf.f[m->ask_fi];
        static char lab[400], hint[1600];
        mcp_ask_label(x, lab, sizeof lab);
        size_t L = (size_t)snprintf(hint, sizeof hint, "%s%s", x->desc, x->desc[0] ? " " : "");
        if (x->type == MA_CHOICE || x->type == MA_MULTI) {
            for (int k2 = 0; k2 < x->nopts && L < sizeof hint - 140; k2++) L += (size_t)snprintf(hint + L, sizeof hint - L, "%s%d %s", k2 ? ", " : x->type == MA_MULTI ? "Type the numbers, with commas between: " : "Type the number: ", k2 + 1, x->opt_label[k2]);
            if (x->other && L < sizeof hint - 60) L += (size_t)snprintf(hint + L, sizeof hint - L, x->type == MA_MULTI ? ". Your own words too, after them" : ". Or type your own words");
        }
        else if (x->type == MA_BOOL) snprintf(hint + L, sizeof hint - L, "y or n");
        snprintf(hint + strlen(hint), sizeof hint - strlen(hint), " (Enter: next; Esc: back)");
        Modal q = { lab, hint, { m->ask_fi + 1 < m->askf.n ? "Next" : "Send" }, 1, 0 };
        modal_draw(&q, s, th);
        int w = W > 70 ? 60 : W - 4;
        Rect fr = { (W - w) / 2 + 3, modal_field_y(&q, s), w - 6, 1 };
        screen_fill(s, fr.x, fr.y, fr.w, 1, ' ', th->sel_dim);
        input_draw(&m->askin, s, fr, th, 1, NULL);
    }
    if (m->asking_tx && m->tx_fi < m->tx_nf) {   /* trace export's fields: a key isn't shown */
        Modal q = { m->tx_label[m->tx_fi], m->tx_hint[m->tx_fi], { "Next" }, 1, 0 };
        modal_draw(&q, s, th);
        int w = W > 70 ? 60 : W - 4;
        Rect fr = { (W - w) / 2 + 3, modal_field_y(&q, s), w - 6, 1 };
        screen_fill(s, fr.x, fr.y, fr.w, 1, ' ', th->sel_dim);
        if (m->tx_secret[m->tx_fi] && !(m->txin.buf && !strncmp(m->txin.buf, "env:", 4))) {
            char dots[80];
            size_t n = m->txin.len < sizeof dots - 1 ? m->txin.len : sizeof dots - 1;
            memset(dots, '*', n);
            dots[n] = 0;
            screen_text(s, fr.x, fr.y, dots, th->text, fr.w);
        } else input_draw(&m->txin, s, fr, th, 1, NULL);
    }
    if (m->asking_goal) {   /* the loop's goal, or QA's test command */
        int qa = !strcmp(m->loop_kind, "qa");
        int gl = !strcmp(m->loop_kind, "goal"), tr = !strcmp(m->loop_kind, "triage"), ra = !strcmp(m->loop_kind, "ralph");
        Modal q = { gl ? "Work toward a goal" : tr ? "Triage tickets" : ra ? "Start a Ralph loop" : "New loop", tr ? "The tickets, \" ;; \" between them; empty: the repository's open GitHub issues (Enter to start, Esc to cancel)"
                    : ra ? "The prompt: the same one goes each time, in a fresh session (Enter to start, Esc to cancel)" : qa ? "The test command, run after each iteration (Enter to start, Esc to cancel)"
                    : gl ? "The goal: it runs in its own worktree, turn after turn, until the project's definition of done passes (Enter to start, Esc to cancel)" : "The goal (Enter to start, Esc to cancel)", { "Start" }, 1, 0 };
        modal_draw(&q, s, th);
        int w = W > 70 ? 60 : W - 4;
        Rect fr = { (W - w) / 2 + 3, modal_field_y(&q, s), w - 6, 1 };
        screen_fill(s, fr.x, fr.y, fr.w, 1, ' ', th->sel_dim);
        input_draw(&m->goalin, s, fr, th, 1, NULL);
    }
    if (m->race_agents) draw_race_agents(m, s, W, H);
    if (m->asking_flow) {   /* the commit message (drafted): a box of its own, the hint above the message */
        int w = W > 84 ? 76 : W - 4, h = H > 20 ? 14 : H - 4;
        Rect r = { (W - w) / 2, (H - h) / 2, w, h };
        screen_fill(s, r.x, r.y, r.w, r.h, ' ', th->text);
        box_draw(s, r, m->asking_flow == 2 ? "Commit, push and open a pull request" : "Commit and push", th, 1);
        Rect in = box_inner(r);
        screen_text(s, in.x + 1, in.y, "The message (drafted from the thread and the files). Alt+Enter: a new line.", th->dim, in.w - 2);
        screen_text(s, in.x + 1, in.y + in.h - 1, "Enter: go \xC2\xB7 Esc: cancel", th->dim, in.w - 2);
        Rect fr = { in.x + 1, in.y + 2, in.w - 2, in.h - 4 };
        screen_fill(s, fr.x, fr.y, fr.w, fr.h, ' ', th->sel_dim);
        input_draw(&m->flowin, s, fr, th, 1, NULL);
    }
    if (m->asking_note) {   /* a comment, a teammate's name */
        Modal q = { m->asking_note == 36 ? "Add a local model endpoint" : m->asking_note == 34 ? "Fix triaged tickets" : m->asking_note == 35 ? "Label triaged tickets on GitHub" : m->asking_note == 32 ? "Copy GitHub issues to Linear" : m->asking_note == 33 ? "Copy a Linear issue to GitHub" : m->asking_note == 31 ? "Start a background process" : m->asking_note == 30 ? "Export this thread as a web page" : m->asking_note == 29 ? "Project settings" : m->asking_note == 28 ? "Model routing" : m->asking_note == 27 ? "Export the spending as CSV" : m->asking_note == 26 ? "Resend with another model" : m->asking_note == 25 ? "Export this thread to Markdown" : m->asking_note == 24 ? "Search inside conversations" : m->asking_note == 22 ? "Send the spec to Linear" : m->asking_note == 23 ? "Linear sub-issues into the spec" : m->asking_note == 21 ? "Save this thread as a prompt" : m->asking_note == 19 ? "Import Linear issues to the board" : m->asking_note == 18 ? "Remember this for the project" : m->asking_note == 17 ? "Phone notifications: quiet hours" : m->asking_note == 16 ? "Connect to Linear" : m->asking_note == 13 ? "Phone notifications: ntfy" : m->asking_note == 14 || m->asking_note == 15 ? "Phone notifications: Telegram" : m->asking_note == 12 ? "Test command for this project" : m->asking_note == 11 ? "Spending limit for this thread" : m->asking_note == 9 ? "Work in another repository too" : m->asking_note == 10 ? "Remove one of this thread's other repositories" : m->asking_note == 1 ? "Comment on this thread" : m->asking_note == 2 ? "Add a teammate to this server" : m->asking_note == 4 ? "Write a handoff" : m->asking_note == 5 ? "Agent team" : m->asking_note == 6 ? "Sign in to Claude Code" : m->asking_note == 7 ? "Use another model" : m->asking_note == 8 ? "Sign in to an MCP server" : "Take over this thread here",
                    m->asking_note == 18 || m->asking_note == 21 ? m->nt_body : m->asking_note == 36 ? "Its name, kind (ollama, lmstudio or openai) and address, with spaces between, and its key after if it needs one: as box ollama http://192.168.1.5:11434. Enter to add it, Esc to cancel" : m->asking_note == 34 ? "Which tickets: their ids (as 12, 15), or all. Each a task in a batch, two at a time, each in its own worktree. Enter to start, Esc to cancel" : m->asking_note == 35 ? "Which tickets: their GitHub issue numbers (as 12, 15), or all. Each gets its type and priority as labels, with gh. Enter to label them, Esc to cancel" : m->asking_note == 31 ? "A dev server, a watcher or a long build, in this thread's folder: its command (as npm run dev). It keeps running until you stop it, or c3code-server stops. Enter to start it, Esc to cancel" : m->asking_note == 30 ? "One web page to share (code coloured, no scripts, light and dark, only the folder's name), written where c3 tui runs: its name. Enter to write it, Esc to cancel" : m->asking_note == 29 ? m->ps_body : m->asking_note == 28 ? m->rt_body : m->asking_note == 27 ? "The last 30 days, by day, agent and project (the desktop's columns), written where c3 tui runs: its name. Enter to write it, Esc to cancel" : m->asking_note == 26 ? "Your last message again with another model, for this turn only: its name (as sonnet). Enter to send, Esc to cancel" : m->asking_note == 25 ? "The whole conversation as a Markdown file, written where c3 tui runs: its name. Enter to write it, Esc to cancel" : m->asking_note == 24 ? "The words to find in every thread's conversation (three or more characters). Enter to search, Esc to cancel" : m->asking_note == 16 || m->asking_note == 19 || m->asking_note == 22 || m->asking_note == 23 || m->asking_note == 32 || m->asking_note == 33 ? m->lin_body : (m->asking_note >= 13 && m->asking_note <= 15) || m->asking_note == 17 ? m->nf_body : m->asking_note == 12 ? m->tests_body : m->asking_note == 11 ? m->budget_body
                    : m->asking_note == 9 || m->asking_note == 10 ? m->repos_body
                    : m->asking_note == 6 ? m->si_body
                    : m->asking_note == 8 ? m->mf_body
                    : m->asking_note == 7 ? "The model's id: opus, sonnet, haiku, a full one such as claude-sonnet-5-5, or empty for the agent's default. Claude Code's running session switches in place. Enter to switch, Esc to cancel"
                    : m->asking_note == 1 ? "Your comment: in the thread, for the team (not sent to the agent). Enter to post, Esc to cancel"
                    : m->asking_note == 5 ? "The goal: an agent plans it as tasks for the agents here, each in its own worktree; you see the plan first. Enter to plan it, Esc to cancel"
                    : m->asking_note == 4 ? "Who's it for? A teammate's name, or nothing for whoever picks it up (you, next week). Enter to write it, Esc to cancel"
                    : m->asking_note == 2 ? "Their name, as the team will see it. Enter to add (you'll get their token), Esc to cancel"
                                          : "It's a desktop's thread: it goes on here, as yours. The project's folder on the server's computer? Enter to go, Esc to cancel", { "OK" }, 1, 0 };
        modal_draw(&q, s, th);
        int w = W > 70 ? 60 : W - 4;
        Rect fr = { (W - w) / 2 + 3, modal_field_y(&q, s), w - 6, 1 };
        if (m->asking_note == 6 || m->asking_note == 8 || m->asking_note == 9 || m->asking_note == 10 || m->asking_note >= 11) {   /* a long text (the sign-in's link): the box's last free row, as modal_draw sizes it */
            int lines = 1 + (w > 6 ? (int)utf8_columns(q.body) / (w - 6) : 0);
            for (const char *b = q.body; (b = strchr(b, '\n')); b++) lines++;
            int h = lines + 5;
            fr.y = (H - h) / 2 + h - 3;
        }
        screen_fill(s, fr.x, fr.y, fr.w, 1, ' ', th->sel_dim);
        if (m->asking_note == 14 || m->asking_note == 16) {   /* Telegram's token, Linear's key: masked */
            char dots[80];
            size_t n = m->notein.len < sizeof dots - 1 ? m->notein.len : sizeof dots - 1;
            memset(dots, '*', n);
            dots[n] = 0;
            screen_text(s, fr.x, fr.y, dots, th->text, fr.w);
        } else input_draw(&m->notein, s, fr, th, 1, NULL);
    }
    if (m->person_shown) modal_draw(&m->person_modal, s, th);
    if (m->si_shown) modal_draw(&m->si_modal, s, th);
    if (m->to_shown) modal_draw(&m->to_modal, s, th);
    if (m->asking_pack) {   /* where the pack is; which to remove */
        Modal q = { m->asking_pack == 1 ? "Add a team pack" : "Remove a team pack",
                    m->asking_pack == 1 ? "Where it is: a git repository's address (or its folder on the server's computer). Enter to fetch, Esc to cancel"
                                        : "Its name. Its plugins and rules go. Enter to remove, Esc to cancel", { "OK" }, 1, 0 };
        modal_draw(&q, s, th);
        int w = W > 70 ? 60 : W - 4;
        Rect fr = { (W - w) / 2 + 3, modal_field_y(&q, s), w - 6, 1 };
        screen_fill(s, fr.x, fr.y, fr.w, 1, ' ', th->sel_dim);
        input_draw(&m->packin, s, fr, th, 1, NULL);
    }
    if (m->pack_asking) modal_draw(&m->pk_ask, s, th);
    if (m->asking_mem) {   /* the search */
        Modal q = { "Search this project's past threads", "What are you looking for? (their messages and answers are searched; Enter to search, Esc to cancel)", { "Search" }, 1, 0 };
        modal_draw(&q, s, th);
        int w = W > 70 ? 60 : W - 4;
        Rect fr = { (W - w) / 2 + 3, modal_field_y(&q, s), w - 6, 1 };
        screen_fill(s, fr.x, fr.y, fr.w, 1, ' ', th->sel_dim);
        input_draw(&m->memin, s, fr, th, 1, NULL);
    }
    if (m->asking_task) {   /* the race's task */
        Modal q = { "Race agents on a task", "The task: each agent gets it in its own worktree (Enter to start, Esc to cancel)", { "Start" }, 1, 0 };
        modal_draw(&q, s, th);
        int w = W > 70 ? 60 : W - 4;
        Rect fr = { (W - w) / 2 + 3, modal_field_y(&q, s), w - 6, 1 };
        screen_fill(s, fr.x, fr.y, fr.w, 1, ' ', th->sel_dim);
        input_draw(&m->taskin, s, fr, th, 1, NULL);
    }
    if (m->asking_folder) {
        Modal q = { "New thread", "Which folder? (Enter to start, Esc to cancel)", { "Start" }, 1, 0 };
        modal_draw(&q, s, th);
        int w = W > 70 ? 60 : W - 4;
        Rect fr = { (W - w) / 2 + 3, modal_field_y(&q, s), w - 6, 1 };
        screen_fill(s, fr.x, fr.y, fr.w, 1, ' ', th->sel_dim);
        input_draw(&m->folder, s, fr, th, 1, NULL);
    }
}
