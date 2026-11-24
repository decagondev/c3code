#include "app/c3.h"

/* this file's own functions */
static LRESULT CALLBACK ld_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static HWND ld_label(HWND p, const wchar_t *text, int x, int y, int w);
static HWND ld_edit(HWND p, int x, int y, int w, int hgt, BOOL multi, const wchar_t *text);
static BOOL cmd_loop_ralph_when(Thread *t);
static void cmd_loop_ralph_run(Thread *t);
static BOOL cmd_loop_new_when(Thread *t);
static void cmd_loop_new_run(Thread *t);
static BOOL cmd_loop_uper_when(Thread *t);
static void cmd_loop_uper_run(Thread *t);
static BOOL cmd_loop_qa_when(Thread *t);
static void cmd_loop_qa_run(Thread *t);
static BOOL cmd_loop_triage_when(Thread *t);
static void cmd_loop_triage_run(Thread *t);
static void mi_loop_run(const MenuCtx *c);

/* c3code: ui/loop_dialog.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- the loop dialog ---------- */

static HWND g_ld, g_ld_kind, g_ld_prov, g_ld_goal, g_ld_check, g_ld_iter, g_ld_stall, g_ld_fresh, g_ld_wt, g_ld_name;
static int g_ld_go;

static LoopForm g_lf_form;

char *edit_text_utf8(HWND e)
{
    int n = GetWindowTextLengthW(e);
    wchar_t *w = malloc(((size_t)n + 1) * sizeof(wchar_t));
    GetWindowTextW(e, w, n + 1);
    char *u = wide_to_utf8(w);
    free(w);
    return u ? u : xstrdup("");
}

static LRESULT CALLBACK ld_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_panel); return 1; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_PANEL); return (LRESULT)g_br_panel;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND:
        if ((HWND)lp == g_ld_kind && HIWORD(wp) == CBN_SELCHANGE) {   /* Ralph: fresh sessions are the point */
            int k = (int)SendMessageW(g_ld_kind, CB_GETCURSEL, 0, 0);
            if (k == LK_RALPH) SendMessageW(g_ld_fresh, BM_SETCHECK, BST_CHECKED, 0);
            return 0;
        }
        if (LOWORD(wp) == 1) {
            LoopForm *f = &g_lf_form;
            f->kind = (int)SendMessageW(g_ld_kind, CB_GETCURSEL, 0, 0);
            f->provider = (int)SendMessageW(g_ld_prov, CB_GETCURSEL, 0, 0);
            free(f->goal); free(f->check);
            f->goal = edit_text_utf8(g_ld_goal);
            f->check = edit_text_utf8(g_ld_check);
            wchar_t nb[16];
            GetWindowTextW(g_ld_iter, nb, 16); f->iter = _wtoi(nb);
            GetWindowTextW(g_ld_stall, nb, 16); f->stall = _wtoi(nb);
            GetWindowTextW(g_ld_name, f->name, 96);
            f->fresh = SendMessageW(g_ld_fresh, BM_GETCHECK, 0, 0) == BST_CHECKED;
            f->wt = SendMessageW(g_ld_wt, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (!f->name[0]) { MessageBoxW(h, L"Give the loop a short name.", APP_TITLE, MB_ICONINFORMATION); return 0; }
            g_ld_go = 1;
            DestroyWindow(h);
        } else if (LOWORD(wp) == 9) { g_ld_go = 0; DestroyWindow(h); }
        return 0;
    case WM_CLOSE: g_ld_go = 0; DestroyWindow(h); return 0;
    case WM_DESTROY: g_ld = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static HWND ld_label(HWND p, const wchar_t *text, int x, int y, int w)
{
    HWND l = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE, x, y, w, S(20), p, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(l, WM_SETFONT, (WPARAM)g_small_font, TRUE);
    return l;
}

static HWND ld_edit(HWND p, int x, int y, int w, int hgt, BOOL multi, const wchar_t *text)
{
    HWND e = CreateWindowExW(0, L"EDIT", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | (multi ? WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN : ES_AUTOHSCROLL),
                             x, y, w, hgt, p, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(e, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    return e;
}

void loop_dialog(Thread *base, int kind)
{
    if (!base || g_ld) return;
    static BOOL reg;
    if (!reg) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = ld_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3LoopDlg";
        RegisterClassExW(&wc);
        reg = TRUE;
    }
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int w = S(700), hgt = S(560);
    g_ld = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C3LoopDlg", L"Start a loop", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                           pr.left + (pr.right - pr.left - w) / 2, pr.top + S(50), w, hgt, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_ld);
    RECT rc;
    GetClientRect(g_ld, &rc);
    int x = S(16), cw = rc.right - S(32), y = S(12);
    ld_label(g_ld, L"Kind of loop", x, y, S(200));
    ld_label(g_ld, L"Agent", x + S(330), y, S(200));
    y += S(20);
    g_ld_kind = CreateWindowExW(0, L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, x, y, S(310), S(200), g_ld, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_ld_kind, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    for (int k = 0; k < LK_GOAL; k++) SendMessageW(g_ld_kind, CB_ADDSTRING, 0, (LPARAM)k_loop_kinds[k]);
    SendMessageW(g_ld_kind, CB_SETCURSEL, kind, 0);
    g_ld_prov = CreateWindowExW(0, L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, x + S(330), y, S(180), S(200), g_ld, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_ld_prov, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    for (int pv = 0; pv < PROV_COUNT; pv++) SendMessageW(g_ld_prov, CB_ADDSTRING, 0, (LPARAM)k_prov_names[pv]);
    SendMessageW(g_ld_prov, CB_SETCURSEL, base->provider, 0);
    y += S(40);
    ld_label(g_ld, L"Name", x, y, S(200));
    y += S(20);
    g_ld_name = ld_edit(g_ld, x, y, cw, S(26), FALSE, L"");
    y += S(36);
    ld_label(g_ld, L"The goal  \x00B7  QA: acceptance criteria (or leave empty, with a test command)  \x00B7  Triage: paste tickets (or empty: GitHub issues)", x, y, cw);
    y += S(20);
    g_ld_goal = ld_edit(g_ld, x, y, cw, S(150), TRUE, L"");
    y += S(160);
    ld_label(g_ld, L"Check command after each iteration (optional; \"done\" needs it to pass)", x, y, cw);
    y += S(20);
    g_ld_check = ld_edit(g_ld, x, y, cw, S(26), FALSE, L"");
    y += S(38);
    ld_label(g_ld, L"At most this many iterations", x, y, S(220));
    ld_label(g_ld, L"Stop after this many without changes", x + S(330), y, S(300));
    y += S(20);
    g_ld_iter = ld_edit(g_ld, x, y, S(80), S(26), FALSE, L"20");
    g_ld_stall = ld_edit(g_ld, x + S(330), y, S(80), S(26), FALSE, L"3");
    y += S(38);
    g_ld_fresh = CreateWindowExW(0, L"BUTTON", L"A fresh session each iteration (state lives in files, not the conversation)", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                 x, y, cw, S(22), g_ld, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_ld_fresh, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    SendMessageW(g_ld_fresh, BM_SETCHECK, kind == LK_RALPH ? BST_CHECKED : BST_UNCHECKED, 0);
    y += S(26);
    g_ld_wt = CreateWindowExW(0, L"BUTTON", base->git_repo ? L"In its own worktree (your main copy stays untouched)" : L"In its own worktree (needs a git repository)",
                              WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | (base->git_repo ? 0 : WS_DISABLED), x, y, cw, S(22), g_ld, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_ld_wt, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    static const wchar_t *labels[2] = { L"Cancel", L"Start the loop" };
    static const int ids[2] = { 9, 1 }, widths[2] = { 90, 140 };
    int bx = rc.right - S(16);
    for (int k = 1; k >= 0; k--) {
        bx -= S(widths[k]);
        HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, bx, rc.bottom - S(52), S(widths[k]), S(36), g_ld,
                                 (HMENU)(INT_PTR)ids[k], GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(b, button_proc, 90 + k, 0);
        bx -= S(8);
    }
    g_ld_go = 0;
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(g_ld, SW_SHOW);
    SetFocus(g_ld_name);
    MSG m;
    while (g_ld && GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { g_ld_go = 0; DestroyWindow(g_ld); break; }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    if (!g_ld_go) return;
    LoopForm *f = &g_lf_form;
    loop_start(f->kind, base->wt_main[0] ? WT(base->wt_main) : WT(base->folder), f->provider, f->goal, f->check, f->iter > 0 ? f->iter : 20,
               f->stall > 0 ? f->stall : 3, f->fresh, f->wt, f->name);
    loop_board_open();
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static BOOL cmd_loop_ralph_when(Thread *t) { return !!(t); }
static void cmd_loop_ralph_run(Thread *t) { (void)t; if (t) loop_dialog(t, LK_RALPH); }
CMD(k_cmd_loop_ralph, 55, L"Start a Ralph loop\x2026", L"PROMPT.md + fix_plan.md, a fresh session each iteration", NULL, NULL, NULL, cmd_loop_ralph_when, cmd_loop_ralph_run)

static BOOL cmd_loop_new_when(Thread *t) { return !!(t); }
static void cmd_loop_new_run(Thread *t) { (void)t; if (t) loop_dialog(t, LK_CUSTOM); }
CMD(k_cmd_loop_new, 56, L"Start a loop\x2026", L"repeat a prompt until done, with a check", NULL, NULL, NULL, cmd_loop_new_when, cmd_loop_new_run)

static BOOL cmd_loop_uper_when(Thread *t) { return !!(t); }
static void cmd_loop_uper_run(Thread *t) { (void)t; if (t) loop_dialog(t, LK_UPER); }
CMD(k_cmd_loop_uper, 57, L"Understand \x2192 Plan \x2192 Execute \x2192 Reflect\x2026", L"a staged loop for big tasks", NULL, NULL, NULL, cmd_loop_uper_when, cmd_loop_uper_run)

static BOOL cmd_loop_qa_when(Thread *t) { return !!(t); }
static void cmd_loop_qa_run(Thread *t) { (void)t; if (t) loop_dialog(t, LK_QA); }
CMD(k_cmd_loop_qa, 58, L"Start a QA loop\x2026", L"fix until the tests pass, or check acceptance criteria", NULL, NULL, NULL, cmd_loop_qa_when, cmd_loop_qa_run)

static BOOL cmd_loop_triage_when(Thread *t) { return !!(t); }
static void cmd_loop_triage_run(Thread *t) { (void)t; if (t) loop_dialog(t, LK_TRIAGE); }
CMD(k_cmd_loop_triage, 59, L"Triage tickets\x2026", L"pasted tickets or GitHub issues", NULL, NULL, NULL, cmd_loop_triage_when, cmd_loop_triage_run)

/* ---- its menu items (ui/menus.h) ---- */

static void mi_loop_run(const MenuCtx *c) { if (c->t) loop_dialog(c->t, LK_RALPH); }
MENU_ITEM(k_mi_loop, MENU_PROJECT, 30, L"Start a loop here\x2026", NULL, NULL, NULL, NULL, mi_loop_run)
