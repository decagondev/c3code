#include "app/c3.h"

/* c3code: app/prelude.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/*
 * c3code - a native Win32 front-end for Claude Code.
 *
 * v0.4: multiple threads. Each thread owns a `claude` child process, a RichEdit
 * transcript, a draft, a folder and a permission mode. Threads persist to
 * %APPDATA%\c3code (index.json + one .jsonl event log per thread) and resume
 * their Claude session with --resume. Transcripts are rebuilt from the log on
 * demand, which is also how they re-flow to a new window width.
 *
 * Layout: sidebar (threads grouped by state) | tab strip / top bar / transcript /
 * composer / status line.
 */
























































const wchar_t *k_prov_names[PROV_COUNT] = { L"Claude", L"Codex", L"Grok", L"OpenCode", L"Cursor", L"Gemini", L"Qwen Code", L"Goose", L"Copilot" };
const char *k_prov_names_a[PROV_COUNT] = { "Claude", "Codex", "Grok", "OpenCode", "Cursor", "Gemini", "Qwen Code", "Goose", "Copilot" };


   /* how a model change takes effect */

/* Grok Build, OpenCode and Cursor CLI speak ACP (the Agent Client Protocol) over stdio. */

const wchar_t *k_prov_bin[PROV_COUNT] = { L"claude", L"codex", L"grok", L"opencode", L"cursor-agent", L"gemini", L"qwen", L"goose", L"copilot" };
const wchar_t *k_prov_acp_args[PROV_COUNT] = { L"", L"", L"--no-auto-update agent stdio", L"acp", L"acp", L"--acp", L"--acp", L"acp", L"--acp" };   /* Gemini: see gemini_acp_flag */
const char *k_prov_auth_method[PROV_COUNT] = { NULL, NULL, NULL, NULL, "cursor_login", NULL, NULL, NULL, NULL };   /* ACP authenticate */
const char *k_prov_menu[PROV_COUNT] = {   /* the agent menu */
    "Claude Code \xE2\x80\x94 uses the `claude` CLI", "Codex \xE2\x80\x94 uses `codex app-server`", "Grok Build \xE2\x80\x94 uses `grok agent stdio` (ACP)",
    "OpenCode \xE2\x80\x94 uses `opencode acp` (ACP)", "Cursor \xE2\x80\x94 uses `agent acp` (ACP)", "Gemini CLI \xE2\x80\x94 uses `gemini --acp` (ACP)",
    "Qwen Code \xE2\x80\x94 uses `qwen --acp` (ACP)", "Goose \xE2\x80\x94 uses `goose acp` (ACP)", "GitHub Copilot \xE2\x80\x94 uses `copilot --acp` (ACP)" };
const char *k_prov_install_hint[PROV_COUNT] = {   /* when Windows can't find the agent */
    "Windows couldn't find claude. Check that claude --version works in a new terminal.",
    NULL,   /* Codex: its own, longer hint */
    "Windows couldn't find grok. Install Grok Build (npm install -g @xai-official/grok, or xAI's installer) and check that  grok --version  works in a new terminal.",
    "Windows couldn't find opencode. Install it (npm install -g opencode-ai, or OpenCode's installer) and check that  opencode --version  works in a new terminal.",
    "Windows couldn't find Cursor's CLI. Install it in PowerShell with  irm 'https://cursor.com/install?win32=true' | iex  and check that  agent --version  works in a new terminal.",
    "Windows couldn't find gemini. Install Gemini CLI (npm install -g @google/gemini-cli) and check that  gemini --version  works in a new terminal.",
    "Windows couldn't find qwen. Install Qwen Code (npm install -g @qwen-code/qwen-code) and check that  qwen --version  works in a new terminal.",
    "Windows couldn't find goose. Install Goose (Block's installer, from its website or GitHub releases) and check that  goose --version  works in a new terminal.",
    "Windows couldn't find copilot. Install the GitHub Copilot CLI (npm install -g @github/copilot) and check that  copilot --version  works in a new terminal." };
const char *k_prov_signin[PROV_COUNT] = {   /* when it says it isn't signed in */
    "Sign in first: run  claude auth login  in a terminal, then try again.",
    "Sign in first: run  codex login  in a terminal, then try again.",
    "Sign in first: run  grok  once in a terminal (it opens a browser sign-in), then try again.",
    "Sign in first: run  opencode auth login  in a terminal, then try again.",
    "Sign in first: run  agent login  in a terminal, then try again.",
    "Sign in first: run  gemini  once in a terminal and sign in (or set GEMINI_API_KEY), then try again.",
    "Sign in first: run  qwen  once in a terminal and sign in (Qwen OAuth or an API key), then try again.",
    "Set Goose up first: run  goose configure  in a terminal to choose a provider, then try again.",
    "Sign in first: run  copilot  in a terminal and use /login, then try again." };

/* Permission modes. Claude: --permission-mode values. Codex: approval policy + sandbox. */
static const wchar_t *k_modes_claude[] = { L"default", L"acceptEdits", L"plan", L"bypassPermissions", L"auto" };   /* (auto last: the saved numbers stay) */
static const wchar_t *k_mode_desc_claude[] = {
    L"default \x2014 asks you before edits and commands",
    L"acceptEdits \x2014 Claude may edit files",
    L"plan \x2014 read-only planning",
    L"bypassPermissions \x2014 allow everything (trusted folders only)",
    L"auto \x2014 a classifier reviews each action; asks you when it should",   /* roadmap 37 */
};
static const wchar_t *k_modes_codex[] = { L"ask", L"auto", L"read-only", L"full-access", L"plan" };   /* (plan last: the saved numbers stay) */
static const wchar_t *k_mode_desc_codex[] = {
    L"ask \x2014 approve each command and edit",
    L"auto \x2014 work inside the folder, ask to go beyond it",
    L"read-only \x2014 no writes; ask before running commands",
    L"full-access \x2014 no sandbox, never ask (trusted folders only)",
    L"plan \x2014 read-only planning: Codex asks, then gives a plan to approve",   /* roadmap 80 */
};
const char *k_codex_approval[] = { "untrusted", "on-request", "on-request", "never", "on-request" };
const char *k_codex_sandbox[]  = { "workspace-write", "workspace-write", "read-only", "danger-full-access", "read-only" };   /* (Plan mode alone doesn't stop changes: read-only with it, roadmap 80) */

/* Claude Code: --model takes an alias or a full model id, --effort a level. */

static const Choice k_claude_models_builtin[] = {   /* until a Claude session has said its own (roadmap 68) */
    { "",           L"Default model", L"whatever Claude Code is configured to use" },
    { "opus",       L"Opus",          L"most capable" },
    { "opus[1m]",   L"Opus 1M",       L"Opus with a 1M-token context window" },
    { "sonnet",     L"Sonnet",        L"fast and capable" },
    { "sonnet[1m]", L"Sonnet 1M",     L"Sonnet with a 1M-token context window" },
    { "haiku",      L"Haiku",         L"fastest and cheapest" },
};
const Choice *k_claude_models = k_claude_models_builtin;
int g_n_claude_models = (int)(sizeof k_claude_models_builtin / sizeof k_claude_models_builtin[0]);

/* Claude Code's own model list (roadmap 68a): its initialize answer's models, kept in index.json; the pickers list them */
ClModel g_cl[CM_MAX], g_cl_def;
int g_ncl;
char *g_claude_models_json;
static Choice g_cl_choices[CM_MAX + 1];

BOOL claude_models_set(const char *json)
{
    ClModel l[CM_MAX], d;
    int n = cm_parse(json, l, CM_MAX, &d);
    if (!n) return FALSE;
    BOOL same = g_claude_models_json && !strcmp(g_claude_models_json, json);
    for (int i = 0; i < g_n_claude_models && k_claude_models == g_cl_choices; i++) { free((void *)g_cl_choices[i].label); free((void *)g_cl_choices[i].desc); }
    memcpy(g_cl, l, sizeof l); g_cl_def = d; g_ncl = n;
    g_cl_choices[0].value = "";
    g_cl_choices[0].label = _wcsdup(L"Default model");
    g_cl_choices[0].desc = d.desc[0] ? utf8_to_wide(d.desc) : _wcsdup(L"whatever Claude Code is configured to use");
    for (int i = 0; i < n; i++) { g_cl_choices[i + 1].value = g_cl[i].value; g_cl_choices[i + 1].label = utf8_to_wide(g_cl[i].name); g_cl_choices[i + 1].desc = utf8_to_wide(g_cl[i].desc); }
    k_claude_models = g_cl_choices;
    g_n_claude_models = n + 1;
    if (!same) { free(g_claude_models_json); g_claude_models_json = _strdup(json); }
    return !same;
}

BOOL claude_effort_offered(const char *model, const char *effort)   /* the model's own effort levels, when Claude Code said them */
{
    if (!g_ncl) return TRUE;
    return cm_takes_effort(cm_find(g_cl, g_ncl, &g_cl_def, model), effort);
}
const Choice k_claude_efforts[] = {
    { "",          L"Default effort", L"the model's own default" },
    { "low",       L"Low",            L"quick answers, minimal thinking" },
    { "medium",    L"Medium",         L"balanced" },
    { "high",      L"High",           L"deeper reasoning for harder problems" },
    { "xhigh",     L"Extra high",     L"thorough, more exploration" },
    { "max",       L"Max",            L"slowest, most thinking" },
    { "ultracode", L"Ultra Code",     L"xhigh, plus Claude orchestrates multi-step workflows" },
};
const int g_n_claude_efforts = (int)(sizeof k_claude_efforts / sizeof k_claude_efforts[0]);



/* Codex: the catalogue comes from `model/list` (cached in index.json). */




BOOL cx_accepts(const CxModel *c, const char *program)
{
    for (int i = 0; c && i < c->ncyber; i++) if (!strcmp(c->cyber[i], program)) return TRUE;
    return FALSE;
}

CxModel g_cx[MAX_CX_MODELS];
int g_ncx;

/* Does any model in this account's catalogue accept the program? */
BOOL cx_any_accepts(const char *program)
{
    for (int i = 0; i < g_ncx; i++) if (cx_accepts(&g_cx[i], program)) return TRUE;
    return FALSE;
}

const CxModel *cx_find(const char *model)
{
    for (int i = 0; i < g_ncx; i++) if (!strcmp(g_cx[i].model, model)) return &g_cx[i];
    return NULL;
}
const CxModel *cx_default(void)
{
    for (int i = 0; i < g_ncx; i++) if (g_cx[i].is_default) return &g_cx[i];
    for (int i = 0; i < g_ncx; i++) if (!g_cx[i].hidden) return &g_cx[i];
    return g_ncx ? &g_cx[0] : NULL;
}

int mode_count(int prov) { return IS_ACP(prov) ? 1 : prov == PROV_CLAUDE ? 5 : 5; }   /* ACP modes come from the agent (acp_mode) */
const char *plan_mode_words(const char *mode)   /* a mode Claude Code suggests after a plan (roadmap 40a), as what it'll do */
{
    if (!mode || !*mode) return "";
    if (!strcmp(mode, "acceptEdits")) return "accept edits";
    if (!strcmp(mode, "default")) return "ask before each action";
    if (!strcmp(mode, "auto")) return "use auto mode";
    if (!strcmp(mode, "bypassPermissions")) return "skip the checks";
    if (!strcmp(mode, "plan")) return "keep planning";
    return mode;
}

int claude_mode_index(const char *id)   /* Claude Code's mode by its name: its place in the picker, or -1 */
{
    for (int i = 0; i < (int)(sizeof k_modes_claude / sizeof k_modes_claude[0]); i++) {
        char a[32];
        snprintf(a, sizeof a, "%ls", k_modes_claude[i]);
        if (id && !strcmp(id, a)) return i;
    }
    return -1;
}

const wchar_t *mode_name(int prov, int m)
{
    if (m < 0 || m >= mode_count(prov)) m = 0;
    if (IS_ACP(prov)) return L"agent";
    return prov == PROV_CODEX ? k_modes_codex[m] : k_modes_claude[m];
}
const wchar_t *mode_desc(int prov, int m)
{
    if (m < 0 || m >= mode_count(prov)) m = 0;
    if (IS_ACP(prov)) return L"the agent's own modes";
    return prov == PROV_CODEX ? k_mode_desc_codex[m] : k_mode_desc_claude[m];
}
cJSON *g_auto_runs;   /* automation name -> when it last ran (features/automations.c) */
BOOL g_remote_on, g_remote_lan;   /* remote access (features/remote.c) */
int g_remote_port = 8765;
char g_remote_token[40];
BOOL g_term_pty = TRUE;   /* the terminal uses a pseudo-console (features/terminal.c) when Windows has one; it falls back by itself */
int g_ci_watch_seconds = 60;   /* how often a watched branch's CI is asked for (features/ci_checks.c) */
BOOL (*g_remote_send)(Thread *t, const char *text);   /* features/remote_thread.c */
int (*g_packs_mcp)(char **out, int max);   /* features/packs.c: the team packs' MCP servers (core/mcp_config.c merges them) */
void (*g_goal_after_checks)(Loop *L, Thread *t, LoopCheck *c);   /* features/goal.c: a goal's checks, checkpoint and report (work/loops.c calls it) */
void (*g_goal_write_report)(Loop *L);
int g_trace_on = 1, g_trace_content = 0;   /* traces (core/traces.c): each turn recorded; prompts and outputs too only if turned on (features/traces.c) */
LocalEndpoints g_local;   /* the local model endpoints (work/local_models): features/local_models_ui.c keeps them; agents start on them */
void (*g_remote_stop)(Thread *t);
char g_last_server[300];   /* the last c3code server link (features/remote_thread.c), saved */
BOOL g_memory_suggest = TRUE;   /* related earlier threads on a thread's first message (features/memory.c) */
cJSON *g_auto_hist;   /* automations' run history (features/automations.c), saved */
char g_linear_key[600], g_linear_url[300];   /* Linear: the API key, sealed (pl_protect); an endpoint override (tests) */
cJSON *g_issue_links;   /* what was copied where: "gh:<url>" / "lin:<id>" / "spec:<folder>|<item>" -> the copy (features/linear.c) */
BOOL g_suggest_notes;   /* suggest project notes after real work (features/notes_suggest.c); off by default */
