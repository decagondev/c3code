#include "app/c3.h"

#include "work/sandbox_policy.h"
#include "engine/agent_cmd.h"
#include "work/agent_health.h"
char g_claude_fallback[96];   /* another model for a turn whose model fails (roadmap 90a): set by features/fallback_model.c, given at launch */

/* this file's own functions */
static void deliver_line(void *arg);
static void deliver_exit(void *arg);
static void on_agent_line(void *ctx, const char *line);
static void on_agent_done(void *ctx);
static BOOL file_exists(const wchar_t *p);
static wchar_t *reg_path(HKEY root, const wchar_t *key);
static BOOL path_has(const wchar_t *list, const wchar_t *entry, size_t elen);
static void refresh_path(void);
static BOOL find_cursor_node(wchar_t *node, wchar_t *script);
static BOOL cursor_command(wchar_t *cmd, size_t cap, const wchar_t *args);
static BOOL find_known_install(int provider, wchar_t *out);
static BOOL find_codex_native(wchar_t *out);
static void agent_on_exited(Thread *t);
static char *report_startup_error(Thread *t, int code, const char *err, const wchar_t *log_path);
static DWORD WINAPI tray_remove_worker(LPVOID arg);

/* c3code: core/agent_process.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- child processes (one per thread) ---------- */




















static void deliver_line(void *arg)   /* main thread: one line from an agent, to its protocol */
{
    LinePost *lp = arg;
    Thread *t = thread_by_id(lp->tid);
    if (t) provider_ops(t->provider)->on_line(t, lp->line);   /* providers/provider_ops.c */
    free(lp);
}

static void deliver_exit(void *arg)   /* main thread: the agent's output ended */
{
    Thread *t = thread_by_id((int)(intptr_t)arg);
    if (t && t->session.agent.running) agent_on_exited(t);
}

static void on_agent_line(void *ctx, const char *line)   /* the reader thread */
{
    size_t n = strlen(line);
    LinePost *lp = malloc(sizeof *lp + n + 1);
    lp->tid = (int)(intptr_t)ctx;
    memcpy(lp->line, line, n + 1);
    if (!pl_post_main(deliver_line, lp)) free(lp);
}

static void on_agent_done(void *ctx) { pl_post_main(deliver_exit, ctx); }   /* the reader thread */




















void buffered_paint(HWND h, void (*fn)(HDC, RECT *));


static BOOL file_exists(const wchar_t *p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* Rebuild this process's PATH from the registry (machine + user), keeping any entries
 * only this process had. Installers write the registry, but a program that is already
 * running keeps its old PATH, so an agent installed while c3code was open would be
 * invisible until a restart. Children inherit the refreshed PATH. */
static wchar_t *reg_path(HKEY root, const wchar_t *key)
{
    DWORD bytes = 0;
    if (RegGetValueW(root, key, L"Path", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, NULL, NULL, &bytes) != ERROR_SUCCESS)
        return NULL;
    wchar_t *raw = malloc(bytes + sizeof(wchar_t));
    if (RegGetValueW(root, key, L"Path", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, NULL, raw, &bytes) != ERROR_SUCCESS) {
        free(raw);
        return NULL;
    }
    DWORD n = ExpandEnvironmentStringsW(raw, NULL, 0);
    wchar_t *out = malloc((n + 1) * sizeof(wchar_t));
    ExpandEnvironmentStringsW(raw, out, n + 1);
    free(raw);
    return out;
}

static BOOL path_has(const wchar_t *list, const wchar_t *entry, size_t elen)
{
    const wchar_t *p = list;
    while (p && *p) {
        const wchar_t *e = wcschr(p, L';');
        size_t n = e ? (size_t)(e - p) : wcslen(p);
        if (n == elen && !_wcsnicmp(p, entry, n)) return TRUE;
        p = e ? e + 1 : NULL;
    }
    return FALSE;
}

static void refresh_path(void)
{
    wchar_t *machine = reg_path(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment");
    wchar_t *user = reg_path(HKEY_CURRENT_USER, L"Environment");
    if (!machine && !user) return;
    DWORD cn = GetEnvironmentVariableW(L"Path", NULL, 0);
    wchar_t *cur = calloc(cn + 1, sizeof(wchar_t));
    if (cn) GetEnvironmentVariableW(L"Path", cur, cn + 1);

    size_t cap = (machine ? wcslen(machine) : 0) + (user ? wcslen(user) : 0) + wcslen(cur) + 4;
    wchar_t *out = calloc(cap, sizeof(wchar_t));
    if (machine) wcscat(out, machine);
    if (user && *user) { if (*out) wcscat(out, L";"); wcscat(out, user); }
    for (const wchar_t *p = cur; p && *p; ) {   /* keep process-only entries */
        const wchar_t *e = wcschr(p, L';');
        size_t n = e ? (size_t)(e - p) : wcslen(p);
        if (n && !path_has(out, p, n)) {
            if (*out) wcscat(out, L";");
            wcsncat(out, p, n);
        }
        p = e ? e + 1 : NULL;
    }
    SetEnvironmentVariableW(L"Path", out);
    free(out); free(cur); free(machine); free(user);
}

/* Where the official installers put the binaries, for when PATH is wrong anyway. */
/* Cursor's Windows install is %LOCALAPPDATA%\cursor-agent\versions\<version>\{node.exe,index.js} plus an
 * agent.cmd launcher that goes through PowerShell 5.1 (and has broken after updates). Run the newest
 * version's bundled Node directly, which is what the launcher does. */
static BOOL find_cursor_node(wchar_t *node, wchar_t *script)
{
    wchar_t base[MAX_PATH], pat[MAX_PATH], best[MAX_PATH] = L"";
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) return FALSE;
    _snwprintf(pat, MAX_PATH - 1, L"%ls\\cursor-agent\\versions\\*", base);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        wchar_t n[MAX_PATH], sc[MAX_PATH];
        _snwprintf(n, MAX_PATH - 1, L"%ls\\cursor-agent\\versions\\%ls\\node.exe", base, fd.cFileName);
        _snwprintf(sc, MAX_PATH - 1, L"%ls\\cursor-agent\\versions\\%ls\\index.js", base, fd.cFileName);
        n[MAX_PATH - 1] = sc[MAX_PATH - 1] = 0;
        if (!file_exists(n) || !file_exists(sc)) continue;
        if (wcscmp(fd.cFileName, best) > 0) {   /* "2026.06.19-20-24-33-…": newest sorts last */
            wcscpy(best, fd.cFileName);
            wcscpy(node, n);
            wcscpy(script, sc);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return best[0] != 0;
}

/* The command line for Cursor's CLI in ACP mode (args = "acp"). */
static BOOL cursor_command(wchar_t *cmd, size_t cap, const wchar_t *args)
{
    wchar_t exe[MAX_PATH], node[MAX_PATH], script[MAX_PATH];
    if (SearchPathW(NULL, L"cursor-agent", L".exe", MAX_PATH, exe, NULL)) {
        _snwprintf(cmd, cap - 1, L"\"%ls\" %ls", exe, args);
    } else if (find_cursor_node(node, script)) {
        _snwprintf(cmd, cap - 1, L"\"%ls\" \"%ls\" %ls", node, script, args);
    } else if (SearchPathW(NULL, L"cursor-agent", L".cmd", MAX_PATH, exe, NULL)) {
        _snwprintf(cmd, cap - 1, L"cmd.exe /d /s /c \"cursor-agent %ls\"", args);
    } else if (SearchPathW(NULL, L"agent", L".cmd", MAX_PATH, exe, NULL) && wcsstr(exe, L"cursor")) {
        _snwprintf(cmd, cap - 1, L"cmd.exe /d /s /c \"agent %ls\"", args);   /* "agent" is a generic name: only Cursor's */
    } else {
        _snwprintf(cmd, cap - 1, L"cmd.exe /d /s /c \"agent %ls\"", args);   /* let Windows report it missing */
    }
    cmd[cap - 1] = 0;
    return TRUE;
}

/* npm's Claude Code (roadmap 51): its `claude.cmd` shim runs bin\\claude.exe in the package, which npm's postinstall
 * replaced with the native binary (before that it is a stub of a few hundred bytes that only says so: not taken). */
static BOOL find_claude_npm(wchar_t *out)
{
    wchar_t roots[2][MAX_PATH], shim[MAX_PATH], *fname = NULL;
    int nroots = 0;
    if (SearchPathW(NULL, L"claude.cmd", NULL, MAX_PATH, shim, &fname) && fname) {   /* npm's prefix, from PATH */
        *fname = 0;
        _snwprintf(roots[nroots++], MAX_PATH - 1, L"%ls", shim);
    }
    wchar_t appdata[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata)))
        _snwprintf(roots[nroots++], MAX_PATH - 1, L"%ls\\npm\\", appdata);
    for (int r = 0; r < nroots; r++) {
        roots[r][MAX_PATH - 1] = 0;
        _snwprintf(out, MAX_PATH - 1, L"%lsnode_modules\\@anthropic-ai\\claude-code\\bin\\claude.exe", roots[r]);
        out[MAX_PATH - 1] = 0;
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetFileAttributesExW(out, GetFileExInfoStandard, &fa) && !(fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (fa.nFileSizeHigh || fa.nFileSizeLow > 64u << 10)) return TRUE;
    }
    return FALSE;
}

static BOOL find_known_install(int provider, wchar_t *out)
{
    wchar_t base[MAX_PATH];
    if (provider == PROV_CODEX) {
        DWORD n = GetEnvironmentVariableW(L"CODEX_INSTALL_DIR", base, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            _snwprintf(out, MAX_PATH - 1, L"%ls\\codex.exe", base);
            out[MAX_PATH - 1] = 0;
            if (file_exists(out)) return TRUE;
        }
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, base))) {
            _snwprintf(out, MAX_PATH - 1, L"%ls\\Programs\\OpenAI\\Codex\\bin\\codex.exe", base);
            out[MAX_PATH - 1] = 0;
            if (file_exists(out)) return TRUE;
        }
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROFILE, NULL, 0, base))) {
            const wchar_t *tails[] = { L".codex\\packages\\standalone\\current\\bin\\codex.exe",
                                       L".codex\\packages\\standalone\\current\\codex.exe" };
            for (int i = 0; i < 2; i++) {
                _snwprintf(out, MAX_PATH - 1, L"%ls\\%ls", base, tails[i]);
                out[MAX_PATH - 1] = 0;
                if (file_exists(out)) return TRUE;
            }
        }
    } else if (IS_ACP(provider)) {
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROFILE, NULL, 0, base))) {   /* their installers' bin folders */
            _snwprintf(out, MAX_PATH - 1, L"%ls\\.%ls\\bin\\%ls.exe", base, k_prov_bin[provider], k_prov_bin[provider]);
            out[MAX_PATH - 1] = 0;
            if (file_exists(out)) return TRUE;
        }
    } else {
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROFILE, NULL, 0, base))) {
            _snwprintf(out, MAX_PATH - 1, L"%ls\\.local\\bin\\claude.exe", base);   /* native installer */
            out[MAX_PATH - 1] = 0;
            if (file_exists(out)) return TRUE;
        }
        if (find_claude_npm(out)) return TRUE;   /* npm's (roadmap 51) */
    }
    return FALSE;
}

/* npm's `codex` is a Node.js wrapper around a native codex.exe that ships in a
 * platform package. Find that binary so we can run it directly. */
static BOOL find_codex_native(wchar_t *out)
{
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    BOOL arm = (si.wProcessorArchitecture == 12 /* PROCESSOR_ARCHITECTURE_ARM64 */);
    const wchar_t *pkg = arm ? L"codex-win32-arm64" : L"codex-win32-x64";
    const wchar_t *triple = arm ? L"aarch64-pc-windows-msvc" : L"x86_64-pc-windows-msvc";

    wchar_t roots[3][MAX_PATH];
    int nroots = 0;
    wchar_t shim[MAX_PATH], *fname = NULL;
    if (SearchPathW(NULL, L"codex.cmd", NULL, MAX_PATH, shim, &fname) && fname) {   /* npm prefix from PATH */
        *fname = 0;
        _snwprintf(roots[nroots++], MAX_PATH - 1, L"%lsnode_modules", shim);
    }
    wchar_t appdata[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata)))
        _snwprintf(roots[nroots++], MAX_PATH - 1, L"%ls\\npm\\node_modules", appdata);

    for (int r = 0; r < nroots; r++) {
        roots[r][MAX_PATH - 1] = 0;
        const wchar_t *fmts[] = {
            L"%ls\\@openai\\codex\\node_modules\\@openai\\%ls\\vendor\\%ls\\bin\\codex.exe",
            L"%ls\\@openai\\%ls\\vendor\\%ls\\bin\\codex.exe",
        };
        for (int f = 0; f < 2; f++) {
            _snwprintf(out, MAX_PATH - 1, fmts[f], roots[r], pkg, triple);
            out[MAX_PATH - 1] = 0;
            if (file_exists(out)) return TRUE;
        }
        _snwprintf(out, MAX_PATH - 1, L"%ls\\@openai\\codex\\vendor\\%ls\\bin\\codex.exe", roots[r], triple);
        out[MAX_PATH - 1] = 0;
        if (file_exists(out)) return TRUE;
    }
    return FALSE;
}

/* Gemini CLI took --experimental-acp before --acp: ask it once which it knows (its --help), then remember. */
static const wchar_t *gemini_acp_flag(const wchar_t *exe)
{
    static int known;   /* 0 unknown, 1 --acp, 2 --experimental-acp */
    if (!known) {
        char *e8 = wide_to_utf8(exe), cmd[MAX_PATH * 3 + 20];
        snprintf(cmd, sizeof cmd, "\"%s\" --help", e8 ? e8 : "gemini");
        free(e8);
        int code;
        char *o = pl_run(cmd, NULL, NULL, 1u << 18, 15000, &code);
        BOOL has_new = FALSE, has_old = o && strstr(o, "--experimental-acp");
        for (const char *p = o; p && (p = strstr(p, "--acp")); p += 5)
            if (p == o || p[-1] == ' ' || p[-1] == '\n' || p[-1] == ',' || p[-1] == '\t') has_new = TRUE;   /* not part of --experimental-acp */
        known = has_old && !has_new ? 2 : 1;
        free(o);
    }
    return known == 2 ? L"--experimental-acp" : L"--acp";
}

static const char *const k_agent_slug[PROV_COUNT] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };

/* the project's privacy policy and the thread's local model (work/local_models): may it start, and how. 0: it may not
 * (said in the thread) */
static BOOL local_plan(Thread *t, const LocalEndpoint **ep, LocalLaunch *ll)
{
    *ep = NULL;
    memset(ll, 0, sizeof *ll);
    if (!t->local_ep[0] && t->scratch_for > 0) {   /* a helper: on its thread's model */
        Thread *p = thread_by_id(t->scratch_for);
        if (p && p->local_ep[0]) { snprintf(t->local_ep, sizeof t->local_ep, "%s", p->local_ep); snprintf(t->model_sel, sizeof t->model_sel, "%s", p->model_sel); }
    }
    PrivacyPolicy pp;
    int pg = privacy_load(t->folder, &pp);
    char why[600];
    if (pg < 0) { snprintf(why, sizeof why, "This project's privacy policy can't be read, so nothing was started: %s", pp.error); log_c3(t, "error", why); return FALSE; }
    if (!t->local_ep[0] && pg == 1 && pp.local_only && pp.use_ep[0] && local_find(&g_local, pp.use_ep)) {   /* the policy names the local model to use */
        snprintf(t->local_ep, sizeof t->local_ep, "%s", pp.use_ep);
        if (pp.use_model[0]) snprintf(t->model_sel, sizeof t->model_sel, "%s", pp.use_model);
        snprintf(why, sizeof why, "This project's privacy policy keeps it on local models: %s on %s.", t->model_sel[0] ? t->model_sel : "the default model", t->local_ep);
        log_c3(t, "info", why);
    }
    if (t->local_ep[0]) {
        *ep = local_find(&g_local, t->local_ep);
        if (!*ep) { snprintf(why, sizeof why, "The local model endpoint \"%s\" isn't set up (Local models: add an endpoint...), so nothing was started.", t->local_ep); log_c3(t, "error", why); return FALSE; }
    }
    const char *slug = k_agent_slug[t->provider];
    if (!privacy_allows(&pp, slug, *ep, why, sizeof why)) { log_c3(t, "error", why); return FALSE; }
    if (*ep && !local_launch(slug, *ep, t->model_sel, ll, why, sizeof why)) { log_c3(t, "error", why); return FALSE; }
    return TRUE;
}

BOOL agent_start(Thread *t)
{
    wchar_t exe[MAX_PATH], args[2000], cmd[4096];
    const LocalEndpoint *lep;
    LocalLaunch ll;
    if (!local_plan(t, &lep, &ll)) return FALSE;
    t->plain_sent = 0;   /* a new agent hasn't had the plain-language rules */
    BOOL codex = (t->provider == PROV_CODEX), acp = IS_ACP(t->provider);
    SandboxPolicy sbp;   /* the project's sandbox policy (work/sandbox_policy): the agent's own sandbox, or none, said plainly */
    SandboxPlan sb = { 0 };
    int sbgot = sandbox_load(t->folder, &sbp);
    if (sbgot < 0) { char m[260]; snprintf(m, sizeof m, ".c3code/sandbox.json can't be used: %s", sbp.error); log_c3(t, "error", m); }
    if (sbgot == 1) {
        sandbox_plan(&sbp, codex ? SBA_CODEX : t->provider == PROV_CLAUDE ? SBA_CLAUDE : SBA_OTHER, 1, &sb);
        if (sb.refuse) { log_c3(t, "error", sb.describe); return FALSE; }   /* strict: not unprotected */
    }

    DWORD attr = GetFileAttributesW(WT(t->folder));
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        MessageBoxW(g_hwnd, L"Pick an existing project folder first.", APP_TITLE, MB_ICONWARNING);
        return FALSE;
    }

    if (codex) {
        /* JSON-RPC over stdio; resume happens in-protocol (thread/resume) */
        char a8[3000], all[4500];   /* the sandbox (engine/agent_cmd); the project's MCP servers go in its thread's config, over stdin (roadmap 78: providers/codex_engine.c) */
        AgentCmd ac = { 0 };   /* (the sandbox policy and a local model go in its thread too, not as -c: roadmap 161) */
        int fits = agent_cmd_codex(&ac, a8, sizeof a8);
        snprintf(all, sizeof all, "%s", a8);
        snprintf(t->cx_sbx, sizeof t->cx_sbx, "%s", sbgot == 1 ? sb.cx_sandbox : "");
        snprintf(t->cx_lmodel, sizeof t->cx_lmodel, "%s", ll.cx_model);
        free(t->cx_extra);
        t->cx_extra = codex_extra_join(sbgot == 1 ? sb.cx_config : NULL, ll.cx_config);
        if (!fits || strlen(all) >= 1990) { log_c3(t, "error", "Codex's command line would be too long (its MCP servers?), so it wasn't started."); return FALSE; }
        utf8_to_wbuf(all, args, 2000);
    } else if (acp) {
        /* ACP over stdio; sessions are created / loaded in-protocol */
        wcscpy(args, t->provider == PROV_GEMINI ? gemini_acp_flag(exe) : k_prov_acp_args[t->provider]);
    } else {
        char mode8[40], mcp8[MAX_PATH * 3] = "", a8[3000];   /* engine/agent_cmd: resume or fork, model, effort, folders, MCP, sandbox */
        char *m8 = wide_to_utf8(mode_name(t->provider, t->mode));
        snprintf(mode8, sizeof mode8, "%s", m8 ? m8 : "default");
        free(m8);
        wchar_t mcp[MAX_PATH];
        if (mcp_config_path_agent(WT(t->folder), mcp)) { char *p8 = wide_to_utf8(mcp); if (p8) { snprintf(mcp8, sizeof mcp8, "%s", p8); free(p8); } }
        char cset[600], cmp[100], cs2[600];   /* its one --settings: the sandbox's, where it compacts (roadmap 86), and Fast (89) */
        compact_choice_settings(t->compact_sel, cmp, sizeof cmp);
        agent_cmd_join_settings(cs2, sizeof cs2, sb.settings, cmp);
        agent_cmd_join_settings(cset, sizeof cset, cs2, fast_claude_settings(t->fast_sel));
        AgentCmd ac = { .mode = mode8, .session = t->session.id[0] ? t->session.id : NULL, .fork_from = t->fork_from[0] ? t->fork_from : NULL, .fork_at = t->fork_at[0] ? t->fork_at : NULL, .fork_drops = t->fork_drops[0] ? t->fork_drops : NULL,
                        .model = t->model_sel[0] ? t->model_sel : NULL, .effort = t->effort_sel[0] ? t->effort_sel : NULL, .add_dirs = t->extra_dirs,
                        .mcp_path = mcp8[0] ? mcp8 : NULL, .sandbox_args = sb.args[0] ? sb.args : NULL, .settings = cset, .fallback = g_claude_fallback[0] ? g_claude_fallback : NULL, .allow_switch = t->session.allow_switch };   /* (another model when its fails: roadmap 90) */
        if (!agent_cmd_claude(&ac, a8, sizeof a8) || strlen(a8) >= 1990) { log_c3(t, "error", "Claude's command line would be too long (its folders?), so it wasn't started."); return FALSE; }
        t->session.allow_switch = 0;   /* (once: roadmap 163) */
        utf8_to_wbuf(a8, args, 2000);
    }
    const wchar_t *bin = k_prov_bin[t->provider];
    refresh_path();   /* pick up installs made since c3code started */
    if (sbgot == 1) log_c3(t, "info", sb.describe);
    if (t->provider == PROV_CURSOR)
        cursor_command(cmd, 4096, args);
    else if (SearchPathW(NULL, bin, L".exe", MAX_PATH, exe, NULL) || find_known_install(t->provider, exe))
        _snwprintf(cmd, 4095, L"\"%ls\" %ls", exe, args);
    else if (codex && find_codex_native(exe)) {
        _snwprintf(cmd, 4095, L"\"%ls\" %ls", exe, args);
        SetEnvironmentVariableW(L"CODEX_MANAGED_BY_NPM", L"1");   /* what the npm wrapper sets */
    } else
        _snwprintf(cmd, 4095, L"cmd.exe /d /s /c \"%ls %ls\"", bin, args);   /* npm installs a .cmd shim */
    cmd[4095] = 0;

    char *err8 = NULL;
    {   /* every agent's stderr: out of the JSON stream, in a file read when it fails (Claude Code's too, roadmap 32) */
        wchar_t path[MAX_PATH];
        thread_log_path(t, path);
        wcscat(path, L".stderr");
        err8 = wide_to_utf8(path);
    }
    if (t->provider == PROV_CLAUDE) SetEnvironmentVariableW(L"CLAUDE_CODE_STARTUP_FAILURE_RESULTS", L"1");   /* why it didn't start, said as a result (roadmap 84a) */
    if (t->provider == PROV_CLAUDE) SetEnvironmentVariableW(L"CLAUDE_CODE_ENABLE_SDK_FILE_CHECKPOINTING", L"1");   /* its own checkpoints of the files it changes: a rewind's files where there's no git (roadmap 71a) */
    char *cmd8 = wide_to_utf8(cmd), *cwd8 = xstrdup(t->folder), perr[120];
    wchar_t *saved[8] = { 0 };   /* a local model's environment: set for the agent as it starts, then as it was */
    for (int i = 0; i < ll.nenv; i++) {
        wchar_t *wn = utf8_to_wide(ll.name[i]), *wv = utf8_to_wide(ll.value[i]);
        DWORD n = GetEnvironmentVariableW(wn, NULL, 0);
        if (n) { saved[i] = malloc((size_t)n * sizeof(wchar_t)); GetEnvironmentVariableW(wn, saved[i], n); }
        SetEnvironmentVariableW(wn, wv);
        free(wn); free(wv);
    }
    PlProc *proc = pl_proc_start(cmd8, cwd8, err8, on_agent_line, on_agent_done, (void *)(intptr_t)t->id, perr, sizeof perr);
    for (int i = 0; i < ll.nenv; i++) { wchar_t *wn = utf8_to_wide(ll.name[i]); SetEnvironmentVariableW(wn, saved[i]); free(wn); free(saved[i]); }
    if (lep) {
        char m[500];
        snprintf(m, sizeof m, "On a local model: %s on %s (%s)%s.", t->model_sel[0] ? t->model_sel : "its default model", lep->name, lep->url,
                 local_host_private(lep->url, NULL) ? ": the conversation stays on your network" : "");
        log_c3(t, "info", m);
    }
    free(cmd8); free(cwd8); free(err8);
    if (!proc) {
        char msg[200];
        snprintf(msg, sizeof msg, "Failed to start %s (%s). Is it installed and on PATH?", k_prov_names_a[t->provider], perr);
        log_c3(t, "info", msg);
        return FALSE;
    }
    t->session.agent.proc = proc;
    t->session.agent.running = TRUE;
    t->session.got_init = FALSE;
    t->session.start_failed = 0;

    char *uf = xstrdup(t->folder), *um = wide_to_utf8(mode_name(t->provider, t->mode)), msg[MAX_PATH * 3 + 96];
    char choice[160] = "";
    if (t->model_sel[0] || t->effort_sel[0])
        snprintf(choice, sizeof choice, "  \xC2\xB7  %s%s%s", t->model_sel[0] ? t->model_sel : "default model",
                 t->effort_sel[0] ? ", effort " : "", t->effort_sel);
    if (acp) { free(um); um = xstrdup(t->acp_mode[0] ? t->acp_mode : "default"); }
    snprintf(msg, sizeof msg, "%s %s in %s  \xC2\xB7  %s mode%s", k_prov_names_a[t->provider],
             t->session.id[0] ? "session resumed" : t->fork_from[0] ? "session forked" : "session started",
             uf ? uf : "?", um ? um : "?", choice);
    free(uf); free(um);
    log_c3(t, "info", msg);
    t->mcp_trouble = 0;   /* a new session: its MCP servers start again, and say how (roadmap 45a) */
    if (provider_ops(t->provider)->begin) provider_ops(t->provider)->begin(t);   /* the protocol's handshake */
    update_controls();
    invalidate_chrome();
    return TRUE;
}

void agent_stop(Thread *t)
{
    if (!t->session.agent.running) return;
    t->session.stopping = TRUE;
    pl_proc_close_input(t->session.agent.proc);
    pl_proc_kill(t->session.agent.proc);
}

/* Stop and reap synchronously (used before deleting a thread). */
void agent_kill_sync(Thread *t)
{
    if (!t->session.agent.running) return;
    agent_stop(t);
    pl_proc_finish(t->session.agent.proc, 3000);
    ZeroMemory(&t->session.agent, sizeof t->session.agent);
}

static void agent_on_exited(Thread *t)
{
    DWORD code = (DWORD)pl_proc_finish(t->session.agent.proc, 2000);
    ZeroMemory(&t->session.agent, sizeof t->session.agent);

    char msg[160];
    draft_commit(t);
    if (t->session.busy && !t->session.quiet_stop && !t->session.stopping) t->offer = 1;   /* the agent went away mid-turn */
    BOOL quiet = t->session.quiet_stop;
    t->session.quiet_stop = FALSE;
    if (quiet) turn_finished(t);
    char *how = NULL;   /* how it ended, for a turn's trace still open (roadmap 41) */
    int said = t->session.start_failed;   /* Claude Code said why it didn't start (roadmap 84a): said in the thread already */
    t->session.start_failed = 0;
    if (said && !quiet && !t->session.stopping) {
        how = xstrdup("Claude Code didn't start (it said why)");
    } else if (!quiet && !t->session.stopping && code != 0) {   /* it ended by itself, with an error: how, from its stderr (roadmap 32) */
        wchar_t path[MAX_PATH];
        thread_log_path(t, path);
        wcscat(path, L".stderr");
        size_t len = 0;
        char *err = read_file(path, &len);
        if (err && len > 16384) memmove(err, err + len - 16384, 16385);   /* its last 16 KB */
        how = report_startup_error(t, (int)code, err, path);
        free(err);
    } else if (!quiet) {
        snprintf(msg, sizeof msg, "Session ended (exit code %lu)", (unsigned long)code);
        log_c3(t, "info", msg);
    }
    if (!quiet) turn_trace_closed(&t->tn, how);   /* the turn's trace, if it's still open: written, with how it ended, as c3code-server's */
    free(how);
    clear_codex_state(t);
    if (said & AR_GONE) t->session.id[0] = 0;   /* the conversation is gone: the next message starts a new one (its words said so) */
    else if (!said && !t->session.got_init && t->session.id[0] && !t->session.stopping) {   /* (a reason other than that: it's still there) */
        log_c3(t, "info", "Couldn't resume the previous session. Your next message starts a new one.");
        t->session.id[0] = 0;
    }
    t->session.busy = FALSE;
    t->session.stopping = FALSE;
    t->session.interrupt_tick = 0;
    t->updated = now_unix();
    save_index();
    update_controls();
    invalidate_chrome();
}



void clear_codex_state(Thread *t)
{
    t->session.rpc_next = 0;
    if (provider_ops(t->provider)->reset) provider_ops(t->provider)->reset(t);   /* the protocol's own state */
    t->session.interrupt_tick = 0;
    t->session.interrupt_acked = FALSE;
    t->session.resuming = FALSE;
    free(t->session.pending_input); t->session.pending_input = NULL;
    free(t->session.pending_images); t->session.pending_images = NULL;
    free(t->item_text); t->item_text = NULL;
    free(t->session.approval_text); t->session.approval_text = NULL;
    if (t->session.approval_id) { cJSON_Delete(t->session.approval_id); t->session.approval_id = NULL; }
    if (t == g_cur) update_approval_ui();
}

/* How an agent's process ended, as one clear message (work/agent_health: the error line(s), not the stack; roadmap 32),
 * and what fixes it: the Windows causes c3code knows first, then the ones every front end knows. */
static char *report_startup_error(Thread *t, int code, const char *err, const wchar_t *log_path)   /* (the message, for the trace: the caller frees it) */
{
    char *full = agent_exit_message(k_prov_names_a[t->provider], t->session.got_init, code, err);
    if (!full) return NULL;
    log_c3(t, "error", full);
    const char *msg = strchr(full, ':') ? strchr(full, ':') + 1 : "";
    const char *hint = NULL;
    if (strstr(msg, "is not recognized as an internal or external command") && t->provider != PROV_CODEX)
        hint = k_prov_install_hint[t->provider];
    else if (strstr(msg, "is not recognized as an internal or external command"))
        hint = "Windows couldn't find codex. If you just installed it, this build re-reads PATH on every start, so "
               "check that codex --version works in a new terminal. c3code also looks in "
               "%LOCALAPPDATA%\\Programs\\OpenAI\\Codex\\bin (the official installer's folder).";
    else if (strstr(msg, "Missing optional dependency"))
        hint = "Codex's npm install is missing its native Windows binary (npm skipped the optional platform "
               "package). Reinstall it in a terminal: npm install -g @openai/codex@latest  \xE2\x80\x94 if that "
               "doesn't help, run npm uninstall -g @openai/codex first, and check that npm isn't set to skip "
               "optional dependencies (npm config get omit).";
    else if (strstr(msg, "Unsupported platform"))
        hint = "This Codex build doesn't support this version of Windows or CPU.";
    else if (agent_exit_hint(msg, NULL) && strstr(agent_exit_hint(msg, NULL), "Sign in again"))
        hint = k_prov_signin[t->provider];
    else if (strstr(msg, "(exit code 126)"))   /* installed but can't be run, whatever its words name (roadmap 165) */
        hint = agent_exit_hint(msg, NULL);
    else if (strstr(msg, "not logged in") || strstr(msg, "Not logged in") || strstr(msg, "login"))
        hint = k_prov_signin[t->provider];
    else hint = agent_exit_hint(msg, NULL);
    if (hint) log_c3(t, "info", hint);
    if (err && *err) {
        char *up = wide_to_utf8(log_path), note[MAX_PATH * 3 + 32];
        snprintf(note, sizeof note, "Full output: %s", up ? up : "");
        log_c3(t, "info", note);
        free(up);
    }
    return full;
}

BOOL agent_write_line(Thread *t, const char *json)
{
    if (!t->session.agent.proc) return FALSE;
    return pl_proc_write(t->session.agent.proc, json, strlen(json)) && pl_proc_write(t->session.agent.proc, "\n", 1);
}


BOOL g_tray_added;
int g_toast_tid;

static DWORD WINAPI tray_remove_worker(LPVOID arg)
{
    (void)arg;
    NOTIFYICONDATAW nid = { 0 };
    nid.cbSize = sizeof nid;
    nid.hWnd = g_hwnd;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    return 0;
}

/* Remove the tray icon. Shell_NotifyIcon waits for the shell's tray to answer, which never happens if
 * it's busy, restarting or missing: do it on a helper thread and give up after a moment rather than
 * hang (an exit that hangs is worse than a stale icon, which the shell clears on hover). */
void tray_remove(void)
{
    if (!g_tray_added) return;
    g_tray_added = FALSE;
    HANDLE th = CreateThread(NULL, 0, tray_remove_worker, NULL, 0, NULL);
    if (th) { WaitForSingleObject(th, 1500); CloseHandle(th); }
}

/* A desktop notification, only when the window isn't in front (otherwise the status notice is enough). */
void desktop_notify(Thread *t, const wchar_t *what, const char *detail)
{
    if (!g_notifications || !g_hwnd || GetForegroundWindow() == g_hwnd) return;
    NOTIFYICONDATAW nid = { 0 };
    nid.cbSize = sizeof nid;
    nid.hWnd = g_hwnd;
    nid.uID = 1;
    nid.uCallbackMessage = WM_APP_TRAY;
    nid.hIcon = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101), IMAGE_ICON,
                                  GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wcscpy(nid.szTip, L"c3code");
    if (!g_tray_added) {   /* the icon a notification needs; added the first time one is shown */
        nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
        g_tray_added = Shell_NotifyIconW(NIM_ADD, &nid);
        nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &nid);
    }
    nid.uFlags = NIF_INFO;
    _snwprintf(nid.szInfoTitle, 63, L"%ls %ls", WT(t->title), what);
    nid.szInfoTitle[63] = 0;
    wchar_t *d = utf8_to_wide(detail ? detail : "");
    _snwprintf(nid.szInfo, 255, L"%ls", d && *d ? d : k_prov_names[t->provider]);
    nid.szInfo[255] = 0;
    free(d);
    nid.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
    nid.hBalloonIcon = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, 0);
    g_toast_tid = t->id;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}


void set_notice(Thread *t, const wchar_t *what)
{
    if (t->scratch_for) return;
    chime();   /* optional: a short sound, even while you're in c3code */
    if (t == g_cur) return;
    g_notice_tid = t->id;
    _snwprintf(g_notice, 199, L"\x201C%ls\x201D %ls \x2014 click to open", WT(t->title), what);
    g_notice[199] = 0;
    g_notice_tick = GetTickCount();
    if (g_hwnd) InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}

void notify_done(Thread *t)
{
    set_notice(t, L"finished");
    desktop_notify(t, L"finished", "Click to open the thread");
    if (t != g_cur) t->unread = TRUE;
    if (GetForegroundWindow() != g_hwnd) {
        FLASHWINFO fi = { sizeof fi, g_hwnd, FLASHW_TRAY | FLASHW_TIMERNOFG, 0, 0 };
        FlashWindowEx(&fi);
        if (t == g_cur) t->unread = TRUE;
    }
}

/* Each result reports the cost and usage of that turn; keep a running total per thread. */
/* The latest assistant message's usage is the size of the context at that point. */
void usage_text(const Thread *t, wchar_t *out, int n, BOOL compact)
{
    wchar_t tok[32] = L"", cost[32] = L"";
    double k = t->tokens_total;
    if (k >= 1e6) _snwprintf(tok, 31, L"%.1fM%ls", k / 1e6, compact ? L" tok" : L" tokens");
    else if (k >= 1000) _snwprintf(tok, 31, L"%.1fk%ls", k / 1000, compact ? L" tok" : L" tokens");
    else if (k > 0) _snwprintf(tok, 31, L"%.0f%ls", k, compact ? L" tok" : L" tokens");
    if (t->cost_total > 0) _snwprintf(cost, 31, t->cost_total < 1 ? L"\x2248 $%.3f" : L"\x2248 $%.2f", t->cost_total);
    tok[31] = cost[31] = 0;
    if (compact && cost[0]) _snwprintf(out, n, L"%ls", cost);   /* sidebar: cost if known, else tokens */
    else if (tok[0] && cost[0]) _snwprintf(out, n, L"%ls   \x00B7   %ls", tok, cost);
    else _snwprintf(out, n, L"%ls%ls", tok, cost);
    out[n - 1] = 0;
}

/* A line of stream-json from a thread's claude process. */

BOOL agent_exe_path(int provider, wchar_t *out)   /* where c3code would start this agent from (any thread) */
{
    refresh_path();   /* as the launch does: installs made since c3code started */
    if (SearchPathW(NULL, k_prov_bin[provider], L".exe", MAX_PATH, out, NULL) || find_known_install(provider, out)) return TRUE;
    if (provider == PROV_CODEX && find_codex_native(out)) return TRUE;
    return SearchPathW(NULL, k_prov_bin[provider], L".cmd", MAX_PATH, out, NULL) != 0;   /* an npm install's shim (roadmap 51): run through cmd.exe */
}

void agent_cmdline8(const wchar_t *exe, const char *args, char *out, size_t cap)   /* how to run what agent_exe_path found, with args */
{
    char *e8 = wide_to_utf8(exe);
    size_t n = wcslen(exe);
    BOOL shim = n > 4 && (!_wcsicmp(exe + n - 4, L".cmd") || !_wcsicmp(exe + n - 4, L".bat"));
    if (shim) snprintf(out, cap, "cmd.exe /d /s /c \"\"%s\" %s\"", e8 ? e8 : "", args ? args : "");   /* (a .cmd runs only through cmd.exe) */
    else snprintf(out, cap, "\"%s\" %s", e8 ? e8 : "", args ? args : "");
    free(e8);
}
