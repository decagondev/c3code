/* c3code: ui/commit_dialog.c. The commit dialog (commit, push, pull request), and a project's right-click menu.
 * The work itself is git/commit.c. */
#include "app/c3.h"

static LRESULT CALLBACK commit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static BOOL cmd_commit_when(Thread *t);
static void cmd_commit_run(Thread *t);
static BOOL mi_commit_git(const MenuCtx *c);
static void mi_commit_run(const MenuCtx *c);

static HWND g_cmt, g_cmt_edit, g_cmt_all;
static int g_cmt_action;   /* 0 cancel, 1 commit, 2 + push, 3 + push + PR */
static char *g_cmt_text;
static BOOL g_cmt_stage_all;

static LRESULT CALLBACK commit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_panel); return 1; }
    case WM_CTLCOLOREDIT: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_PANEL); return (LRESULT)g_br_panel;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) >= 1 && LOWORD(wp) <= 3) {
            int n = GetWindowTextLengthW(g_cmt_edit);
            wchar_t *w = malloc(((size_t)n + 1) * sizeof(wchar_t));
            GetWindowTextW(g_cmt_edit, w, n + 1);
            free(g_cmt_text);
            g_cmt_text = wide_to_utf8(w);
            free(w);
            char *p = g_cmt_text;   /* an empty message: don't commit */
            while (p && (*p == ' ' || *p == '\r' || *p == '\n')) p++;
            if (!p || !*p) { MessageBoxW(h, L"Write a commit message first.", APP_TITLE, MB_ICONINFORMATION); return 0; }
            g_cmt_stage_all = SendMessageW(g_cmt_all, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_cmt_action = LOWORD(wp);
            DestroyWindow(h);
        }
        else if (LOWORD(wp) == 9) { g_cmt_action = 0; DestroyWindow(h); }
        return 0;
    case WM_CLOSE: g_cmt_action = 0; DestroyWindow(h); return 0;
    case WM_DESTROY: g_cmt = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}



void commit_open(Thread *t)
{
    if (!t || g_cmt) return;
    static BOOL reg;
    if (!reg) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = commit_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3Commit";
        RegisterClassExW(&wc);
        reg = TRUE;
    }
    HWND owner = g_reviewwin && IsWindowVisible(g_reviewwin) ? g_reviewwin : g_hwnd;
    RECT pr;
    GetWindowRect(owner, &pr);
    int w = S(640), h = S(420);
    g_cmt = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C3Commit", L"Commit changes", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                            pr.left + (pr.right - pr.left - w) / 2, pr.top + S(80), w, h, owner, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_cmt);
    RECT rc;
    GetClientRect(g_cmt, &rc);
    HWND lab = CreateWindowExW(0, L"STATIC", L"Commit message (first line is the summary):", WS_CHILD | WS_VISIBLE, S(16), S(12),
                               rc.right - S(32), S(20), g_cmt, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(lab, WM_SETFONT, (WPARAM)g_small_font, TRUE);
    g_cmt_edit = CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                                 S(16), S(36), rc.right - S(32), rc.bottom - S(36) - S(100), g_cmt, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_cmt_edit, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    /* stage everything unless you've already staged a selection */
    wchar_t top[MAX_PATH];
    BOOL staged_some = FALSE;
    if (git_toplevel_w(WT(t->folder), top)) {
        DWORD code;
        char *o = gitf(top, &code, NULL, L"diff --cached --name-only");
        staged_some = o && code == 0 && *o;
        free(o);
    }
    char *draft = commit_draft(t, staged_some);
    wchar_t *wd = utf8_to_wide(draft ? draft : "");
    SetWindowTextW(g_cmt_edit, wd ? wd : L"");
    free(wd);
    free(draft);
    g_cmt_all = CreateWindowExW(0, L"BUTTON", L"Include all changes (stage everything)", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                S(16), rc.bottom - S(92), rc.right - S(32), S(22), g_cmt, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_cmt_all, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    SendMessageW(g_cmt_all, BM_SETCHECK, staged_some ? BST_UNCHECKED : BST_CHECKED, 0);
    static const wchar_t *labels[4] = { L"Cancel", L"Commit", L"Commit & push", L"Commit, push & PR" };   /* drawn by us: a literal & */
    static const int ids[4] = { 9, 1, 2, 3 }, widths[4] = { 90, 100, 140, 170 };
    int x = rc.right - S(16);
    for (int k = 3; k >= 0; k--) {
        x -= S(widths[k]);
        HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x, rc.bottom - S(54), S(widths[k]),
                                 S(36), g_cmt, (HMENU)(INT_PTR)ids[k], GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(b, button_proc, 40 + k, 0);
        x -= S(8);
    }
    g_cmt_action = 0;
    EnableWindow(owner, FALSE);
    ShowWindow(g_cmt, SW_SHOW);
    SetFocus(g_cmt_edit);
    MSG m;
    while (g_cmt && GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { g_cmt_action = 0; DestroyWindow(g_cmt); break; }
        if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN && GetKeyState(VK_CONTROL) < 0) {   /* Ctrl+Enter: Commit */
            SendMessageW(g_cmt, WM_COMMAND, MAKEWPARAM(1, BN_CLICKED), (LPARAM)GetDlgItem(g_cmt, 1));
            continue;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    if (!g_cmt_action) return;
    /* the message text was read before the window went away */
    CommitJob *j = calloc(1, sizeof *j);
    j->tid = t->id;
    j->action = g_cmt_action;
    j->stage_all = g_cmt_stage_all;
    j->msg = g_cmt_text ? g_cmt_text : xstrdup("Update files");
    { const char *bcmd = projset_get(t, "before_commit"); if (bcmd) j->before_commit = xstrdup(bcmd); }
    g_cmt_text = NULL;
    wcsncpy(j->folder, WT(t->folder), MAX_PATH - 1);
    wcscpy(g_flash, j->action == 1 ? L"Committing\x2026" : L"Committing and pushing\x2026");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    {   /* a likely secret: asked about first (git/risk_rules) */
        wchar_t top[MAX_PATH];
        char why[400];
        if (git_toplevel_w(WT(t->folder), top) && (risk_scan_changes(top, why, sizeof why) & RISK_SECRET)) {
            wchar_t q[700], *ww = utf8_to_wide(why);
            _snwprintf(q, 699, L"This change may contain a secret:\n\n%ls\n\nOnce it's pushed, it's hard to take back. Commit anyway?", ww ? ww : L"");
            q[699] = 0;
            free(ww);
            if (MessageBoxW(g_hwnd, q, L"Before committing", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) {
                free(j->msg); free(j->before_commit); free(j);
                log_c3(t, "info", "Not committed: the change may contain a secret.");
                return;
            }
        }
    }
    if (g_commit_gate && projset_get(t, "review_gate")) { g_commit_gate(t, j); return; }   /* reviewed first */
    commit_job_start(j);   /* the work itself: git/commit.c */
}


/* Right-click on a project: threads here, its git workflow, opening it, tidying. */
void project_menu(int pidx, POINT pt)
{
    if (pidx < 0 || pidx >= g_nproj) return;
    SbProject pj = g_proj[pidx];   /* the table is rebuilt on repaint */
    Thread *lt = pj.latest;
    HMENU m = CreatePopupMenu(), nw = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, L"New thread here");
    for (int pv = 0; pv < PROV_COUNT; pv++) AppendMenuW(nw, MF_STRING, 100 + pv, k_prov_names[pv]);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)nw, L"New thread here with");
    MenuCtx mc = { lt, pj.folder, -1, NULL, NULL, pt };
    menu_append(m, MENU_PROJECT, &mc, MENU_BASE_PROJECT, 0, 99);   /* the features' items (ui/menus.h) */
    recipes_load();
    if (g_nrecipes) {
        HMENU rm2 = CreatePopupMenu();
        for (int i = 0; i < g_nrecipes; i++) { wchar_t *wn = utf8_to_wide(g_recipes[i].name); AppendMenuW(rm2, MF_STRING, 300 + i, wn ? wn : L""); free(wn); }
        AppendMenuW(m, MF_POPUP, (UINT_PTR)rm2, L"Run a recipe");
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    menu_append(m, MENU_PROJECT, &mc, MENU_BASE_PROJECT, 100, 199);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 4, L"Open in VS Code");
    AppendMenuW(m, MF_STRING, 5, L"Open in a terminal");
    AppendMenuW(m, MF_STRING, 6, L"Open in Explorer");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    menu_append(m, MENU_PROJECT, &mc, MENU_BASE_PROJECT, 200, 299);
    AppendMenuW(m, MF_STRING, 7, L"Archive this project's completed threads");
    AppendMenuW(m, MF_STRING | (g_nproj > 1 ? 0 : MF_GRAYED), 8, L"Collapse the other projects");
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (menu_run(MENU_PROJECT, (UINT)cmd, MENU_BASE_PROJECT, &mc)) return;
    if (cmd == 1 || (cmd >= 100 && cmd < 100 + PROV_COUNT)) {
        thread_new_and_select();
        if (g_cur) {
            if (cmd >= 100) set_provider(g_cur, cmd - 100);
            set_thread_folder(g_cur, pj.folder);
            if (cmd >= 100) set_provider(g_cur, cmd - 100);   /* the chosen agent wins over the folder's default */
        }
    } else if (cmd >= 300 && cmd < 300 + g_nrecipes && lt) recipe_run(cmd - 300, lt);
    else if (cmd >= 4 && cmd <= 6 && lt) open_project_in(lt, cmd - 4);
    else if (cmd == 7) {
        int n = 0;
        for (int i = 0; i < g_nthreads; i++) {
            Thread *t = g_threads[i];
            wchar_t key[MAX_PATH];
            proj_key(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), key);
            if (!wcscmp(key, pj.key) && thread_section(t) == SEC_DONE && !t->pinned) {
                t->archived = TRUE;
                if (tab_index(t) >= 0) tab_close(t);
                n++;
            }
        }
        _snwprintf(g_flash, 119, L"Archived %d completed thread%ls", n, n == 1 ? L"" : L"s");
        g_flash[119] = 0;
        g_flash_tick = GetTickCount();
        save_index();
        invalidate_chrome();
    } else if (cmd == 8) {
        for (int k = 0; k < g_nproj; k++) proj_set_collapsed(g_proj[k].key, wcscmp(g_proj[k].key, pj.key) != 0);
        save_index();
        invalidate_chrome();
    }
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static BOOL cmd_commit_when(Thread *t) { return !!(t->git_repo); }
static void cmd_commit_run(Thread *t) { (void)t; if (t) commit_open(t); }
CMD(k_cmd_commit, 18, L"Commit\x2026", L"commit, push, open a pull request", NULL, NULL, NULL, cmd_commit_when, cmd_commit_run)

/* ---- its menu items (ui/menus.h) ---- */

static BOOL mi_commit_git(const MenuCtx *c) { return c->t && c->t->git_repo; }
static void mi_commit_run(const MenuCtx *c) { if (c->t) commit_open(c->t); }
MENU_ITEM(k_mi_commit, MENU_PROJECT, 120, L"Commit\x2026", NULL, NULL, mi_commit_git, NULL, mi_commit_run)

__attribute__((constructor)) static void commit_ui_hook(void) { g_commit_ui = commit_open; }   /* answers commit_ask */

void commit_open_with(Thread *t, const char *message)   /* the dialog, with your message instead of the draft (you still commit) */
{
    commit_open(t);
    if (!g_cmt_edit || !message || !*message) return;
    wchar_t *w = utf8_to_wide(message);
    if (w) { SetWindowTextW(g_cmt_edit, w); free(w); }
}
