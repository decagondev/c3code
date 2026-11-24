#include "app/c3.h"

/* this file's own functions */
static void ctx_paths(const Thread *t, wchar_t *agents, wchar_t *claude);
static int count_text_lines(const char *s);
static wchar_t *to_crlf(const char *u);
static void ctx_update_info(void);
static LRESULT CALLBACK ctxw_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static BOOL cmd_context_when(Thread *t);
static void cmd_context_run(Thread *t);
static BOOL mi_context_on(const MenuCtx *c);
static void mi_context_run(const MenuCtx *c);
static BOOL mi_remember_when(const MenuCtx *c);
static void mi_remember_run(const MenuCtx *c);

/* c3code: features/project_context.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- project context: AGENTS.md (and CLAUDE.md importing it) ---------- */

static void ctx_paths(const Thread *t, wchar_t *agents, wchar_t *claude)
{
    wchar_t top[MAX_PATH];
    const wchar_t *base = t->wt_main[0] ? WT(t->wt_main) : WT(t->folder);
    if (!git_toplevel_w(base, top)) { wcsncpy(top, base, MAX_PATH - 1); top[MAX_PATH - 1] = 0; }
    _snwprintf(agents, MAX_PATH - 1, L"%ls\\AGENTS.md", top);
    _snwprintf(claude, MAX_PATH - 1, L"%ls\\CLAUDE.md", top);
    agents[MAX_PATH - 1] = claude[MAX_PATH - 1] = 0;
}

static int count_text_lines(const char *s) { int n = s && *s ? 1 : 0; for (; s && *s; s++) if (*s == '\n' && s[1]) n++; return n; }

static wchar_t *to_crlf(const char *u)   /* for edit controls */
{
    wchar_t *w = utf8_to_wide(u ? u : "");
    size_t n = wcslen(w ? w : L""), extra = 0;
    for (size_t i = 0; i < n; i++) if (w[i] == L'\n') extra++;
    wchar_t *out = malloc((n + extra + 1) * sizeof(wchar_t)), *o = out;
    for (size_t i = 0; i < n; i++) { if (w[i] == L'\n' && (i == 0 || w[i - 1] != L'\r')) *o++ = L'\r'; *o++ = w[i]; }
    *o = 0;
    free(w);
    return out;
}

/* "Remember this": a rule appended under "## Notes" in the project's main context file. */
void remember_rule(Thread *t, const char *seed)
{
    wchar_t agents[MAX_PATH], claude[MAX_PATH], rule[600];
    ctx_paths(t, agents, claude);
    char first[500];
    first_line(seed ? seed : "", first, sizeof first, 300);
    utf8_to_wbuf(first, rule, 600);
    g_prompt_ok_label = L"Remember";
    BOOL ok = prompt_text(L"Remember this for the project", L"A short rule for every agent working here (it goes into AGENTS.md):", rule, 600);
    g_prompt_ok_label = NULL;
    if (!ok || !rule[0]) return;
    BOOL claude_main = GetFileAttributesW(agents) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(claude) != INVALID_FILE_ATTRIBUTES;
    const wchar_t *path = claude_main ? claude : agents;   /* the file that holds the content */
    char *cur = read_file(path, NULL);
    char *ur = wide_to_utf8(rule);
    size_t cap = (cur ? strlen(cur) : 0) + strlen(ur) + 64;
    char *out = malloc(cap);
    if (!cur || !*cur) snprintf(out, cap, "# Notes for coding agents\n\n## Notes\n\n- %s\n", ur);
    else if (strstr(cur, "\n## Notes")) snprintf(out, cap, "%s%s- %s\n", cur, cur[strlen(cur) - 1] == '\n' ? "" : "\n", ur);
    else snprintf(out, cap, "%s%s\n## Notes\n\n- %s\n", cur, cur[strlen(cur) - 1] == '\n' ? "" : "\n", ur);
    write_text_file(path, out);
    char line[700];
    snprintf(line, sizeof line, "Remembered for this project (%s): %s", claude_main ? "CLAUDE.md" : "AGENTS.md", ur);
    log_c3(t, "info", line);
    free(cur); free(ur); free(out);
}

static HWND g_ctxw, g_ctx_edit, g_ctx_info, g_ctx_sync;
static int g_ctx_tid;
static void ctx_update_info(void)
{
    char *u = edit_text_utf8(g_ctx_edit);
    int n = count_text_lines(u);
    free(u);
    wchar_t info[300];
    _snwprintf(info, 299, n <= 60 ? L"%d lines \x2014 short and focused: good." : n <= 300 ? L"%d lines \x2014 fine; shorter usually works better (agents follow fewer instructions more reliably)."
               : L"%d lines \x2014 long: agents follow long instruction files less reliably. Move detail into separate docs and point to them.", n);
    info[299] = 0;
    SetWindowTextW(g_ctx_info, info);
}

static LRESULT CALLBACK ctxw_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), x = S(12);
        static const int widths[3] = { 90, 250, 290 };
        for (int k = 0; k < 3; k++) { MoveWindow(GetDlgItem(h, 1 + k), x, S(10), S(widths[k]), S(32), TRUE); x += S(widths[k]) + S(8); }
        MoveWindow(g_ctx_sync, S(12), S(50), W - S(24), S(22), TRUE);
        MoveWindow(g_ctx_info, S(12), S(76), W - S(24), S(20), TRUE);
        MoveWindow(g_ctx_edit, S(12), S(100), W - S(24), H - S(112), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLOREDIT: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_PANEL); return (LRESULT)g_br_panel;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetTextColor((HDC)wp, C_DIM); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND: {
        Thread *t = thread_by_id(g_ctx_tid);
        if ((HWND)lp == g_ctx_edit && HIWORD(wp) == EN_CHANGE) { ctx_update_info(); return 0; }
        if (!t) return 0;
        wchar_t agents[MAX_PATH], claude[MAX_PATH];
        ctx_paths(t, agents, claude);
        if (LOWORD(wp) == 1) {   /* Save: AGENTS.md, and CLAUDE.md importing it */
            char *u = edit_text_utf8(g_ctx_edit);
            write_text_file(agents, u);
            free(u);
            if (SendMessageW(g_ctx_sync, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                char *cl = read_file(claude, NULL);
                if (!cl || !strstr(cl, "@AGENTS.md")) {   /* anything already in CLAUDE.md stays, after the import */
                    size_t cap = (cl ? strlen(cl) : 0) + 64;
                    char *o = malloc(cap);
                    snprintf(o, cap, "@AGENTS.md\n%s%s", cl && *cl ? "\n" : "", cl ? cl : "");
                    write_text_file(claude, o);
                    free(o);
                }
                free(cl);
            }
            log_c3(t, "info", "Saved the project's AGENTS.md (CLAUDE.md imports it, so every agent reads the same instructions).");
            DestroyWindow(h);
        } else if (LOWORD(wp) == 2) {   /* the agent drafts (or tightens) it */
            Thread *n = thread_new(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), 0, t->provider);
            if (n) {
                folder_defaults_apply(n);
                tab_open(n);
                thread_select(n);
                send_text(n, "Write (or improve) AGENTS.md at the root of this repository: the onboarding notes every coding agent reads before working here. "
                             "Study the project first. Include only what an agent can't easily infer: the exact commands to build, test, lint and run; "
                             "how the code is organised; conventions that differ from the defaults; gotchas and things never to do. Keep it under 60 lines; "
                             "point to existing docs instead of copying them. Don't change any other file.", NULL, NULL);
                u8_set(n->title, sizeof n->title, "Draft AGENTS.md");
                invalidate_chrome();
            }
            DestroyWindow(h);
        } else if (LOWORD(wp) == 3) {   /* CLAUDE.md held the content: move it into AGENTS.md */
            char *cl = read_file(claude, NULL);
            if (cl && *cl && !strstr(cl, "@AGENTS.md")) {
                wchar_t *crlf = to_crlf(cl);
                SetWindowTextW(g_ctx_edit, crlf);
                free(crlf);
                write_text_file(claude, "@AGENTS.md\n");
                SendMessageW(g_ctx_sync, BM_SETCHECK, BST_CHECKED, 0);
                SetWindowTextW(g_ctx_info, L"Moved CLAUDE.md's content here; CLAUDE.md now imports AGENTS.md. Save to write AGENTS.md.");
            }
            free(cl);
        }
        return 0;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_ctxw = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void context_manager(Thread *t)
{
    if (!t) return;
    if (g_ctxw) DestroyWindow(g_ctxw);
    static BOOL reg;
    if (!reg) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = ctxw_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
        wc.lpszClassName = L"C3Context";
        RegisterClassExW(&wc);
        reg = TRUE;
    }
    g_ctx_tid = t->id;
    wchar_t agents[MAX_PATH], claude[MAX_PATH];
    ctx_paths(t, agents, claude);
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    wchar_t title[MAX_PATH + 40];
    _snwprintf(title, MAX_PATH + 39, L"Project context \x2014 %ls", path_basename(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder)));
    title[MAX_PATH + 39] = 0;
    g_ctxw = CreateWindowExW(0, L"C3Context", title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(130), pr.top + S(60), S(860), S(640), g_hwnd, NULL,
                             GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_ctxw);
    char *cl = read_file(claude, NULL), *ag = read_file(agents, NULL);
    BOOL claude_has_content = cl && *cl && !strstr(cl, "@AGENTS.md");
    static const wchar_t *labels[3] = { L"Save", L"Have the agent draft or tighten it", L"Move CLAUDE.md's content into AGENTS.md" };
    for (int k = 0; k < 3; k++) {
        HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | (k == 2 && !claude_has_content ? WS_DISABLED : 0), 0, 0, 10, 10,
                                 g_ctxw, (HMENU)(INT_PTR)(1 + k), GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(b, button_proc, 150 + k, 0);
    }
    g_ctx_sync = CreateWindowExW(0, L"BUTTON", L"Keep CLAUDE.md importing AGENTS.md, so Claude reads the same instructions as Codex, Grok, OpenCode and Cursor",
                                 WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 0, 0, 10, 10, g_ctxw, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_ctx_sync, WM_SETFONT, (WPARAM)g_small_font, TRUE);
    SendMessageW(g_ctx_sync, BM_SETCHECK, !claude_has_content ? BST_CHECKED : BST_UNCHECKED, 0);
    g_ctx_info = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, g_ctxw, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_ctx_info, WM_SETFONT, (WPARAM)g_small_font, TRUE);
    g_ctx_edit = CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, 0, 0, 10, 10, g_ctxw, NULL,
                                 GetModuleHandleW(NULL), NULL);
    static HFONT mono;
    if (!mono) mono = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, g_mono_face);
    SendMessageW(g_ctx_edit, WM_SETFONT, (WPARAM)mono, TRUE);
    SendMessageW(g_ctx_edit, EM_SETLIMITTEXT, 0, 0);
    const char *body = ag && *ag ? ag : "";
    if (!*body && !claude_has_content) body = "# Notes for coding agents\n\n## Commands\n\n- Build: \n- Test: \n- Lint: \n\n## How the code is organised\n\n## Conventions\n\n## Never\n";
    wchar_t *crlf = to_crlf(body);
    SetWindowTextW(g_ctx_edit, crlf);
    free(crlf); free(cl); free(ag);
    RECT rc;
    GetClientRect(g_ctxw, &rc);
    SendMessageW(g_ctxw, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
    ctx_update_info();
    if (claude_has_content) SetWindowTextW(g_ctx_info, L"This project's instructions are in CLAUDE.md, which only Claude reads. Move them into AGENTS.md so every agent gets them.");
    ShowWindow(g_ctxw, SW_SHOWNORMAL);
    SetForegroundWindow(g_ctxw);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static BOOL cmd_context_when(Thread *t) { return !!(t); }
static void cmd_context_run(Thread *t) { (void)t; if (t) context_manager(t); }
CMD(k_cmd_context, 47, L"Project context (AGENTS.md)\x2026", L"the instructions every agent reads here", NULL, NULL, NULL, cmd_context_when, cmd_context_run)

/* ---- its menu items (ui/menus.h) ---- */

static BOOL mi_context_on(const MenuCtx *c) { return c->t != NULL; }
static void mi_context_run(const MenuCtx *c) { if (c->t) context_manager(c->t); }
MENU_ITEM(k_mi_context, MENU_PROJECT, 230, L"Project context (AGENTS.md)\x2026", NULL, NULL, mi_context_on, NULL, mi_context_run)

/* the transcript's menu: a rule from the selection, or the message's first line */
static BOOL mi_remember_when(const MenuCtx *c) { return c->event >= 0; }
static void mi_remember_run(const MenuCtx *c)
{
    char *seed = NULL;
    CHARRANGE cr;
    SendMessageW(c->edit, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMax > cr.cpMin && cr.cpMax - cr.cpMin < 600) {
        wchar_t *w = malloc(((size_t)(cr.cpMax - cr.cpMin) + 2) * sizeof(wchar_t));
        SendMessageW(c->edit, EM_GETSELTEXT, 0, (LPARAM)w);
        seed = wide_to_utf8(w);
        free(w);
    } else if (c->event_json) {
        cJSON *ej = cJSON_Parse(c->event_json);
        if (ej && jstr(ej, "text")) seed = xstrdup(jstr(ej, "text"));
        else if (ej) {   /* an agent's own message: its first text block */
            const cJSON *blk;
            cJSON_ArrayForEach(blk, jpath(ej, "message.content")) if (jstr(blk, "text")) { seed = xstrdup(jstr(blk, "text")); break; }
        }
        cJSON_Delete(ej);
    }
    remember_rule(c->t, seed ? seed : "");
    free(seed);
}
MENU_ITEM(k_mi_remember, MENU_TRANSCRIPT, 30, L"Remember this for the project\x2026", NULL, mi_remember_when, NULL, NULL, mi_remember_run)
