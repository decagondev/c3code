#include "app/c3.h"

/* this file's own functions */
static int loop_row(int item);
static LRESULT CALLBACK loopb_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static void cmd_loops_run(Thread *t);

/* c3code: ui/loops_board.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- the Loops board ---------- */

static int loop_row(int item)   /* list row -> loop slot */
{
    int k = -1;
    for (int i = 0; i < MAX_LOOPS; i++) if (g_loops[i].used && ++k == item) return i;
    return -1;
}

static BOOL loopb_acc_item(HWND h, int item, AccItem *o)   /* for screen readers (ui/accessible.c): what each row shows */
{
    (void)h;
    int i = loop_row(item);
    if (i < 0) return FALSE;
    Loop *L = &g_loops[i];
    Thread *t = thread_by_id(L->tid);
    wchar_t *wn = utf8_to_wide(L->name), *wy = utf8_to_wide(L->why);
    _snwprintf(o->name, 399, L"%ls, %ls loop: %ls", wn ? wn : L"", k_loop_kinds[L->kind], t && t->session.approval_id ? L"needs you" : k_loop_states[L->state]);
    _snwprintf(o->desc, 399, L"iteration %d; %ls%ls%ls%ls", L->iter,
               L->check[0] ? (L->last_check_code == 0 ? L"check passing" : L->last_check_code > 0 ? L"check failing" : L"not checked yet") : L"no check",
               L->stall ? L"; no changes last time" : L"", wy && *wy ? L"; " : L"", wy ? wy : L"");
    free(wn);
    free(wy);
    return TRUE;
}

static LRESULT CALLBACK loopb_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), x = S(12);
        static const int widths[4] = { 120, 140, 90, 110 };
        for (int k = 0; k < 4; k++) { MoveWindow(GetDlgItem(h, 1 + k), x, S(10), S(widths[k]), S(32), TRUE); x += S(widths[k]) + S(8); }
        MoveWindow(g_loop_list, S(12), S(52), W - S(24), H - S(64), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(52); return TRUE;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        int i = loop_row((int)d->itemID);
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        if (i < 0) return TRUE;
        Loop *L = &g_loops[i];
        Thread *t = thread_by_id(L->tid);
        BOOL waiting = t && t->session.approval_id;
        COLORREF col = waiting ? C_ATTENTION : loop_active(L) ? C_GREEN : L->state == LS_DONE ? C_TEXT : L->state == LS_PAUSED ? C_ATTENTION : C_ERROR;
        int y1 = d->rcItem.top + S(16), y2 = d->rcItem.top + S(36);
        draw_dot(d->hDC, d->rcItem.left + S(14), y1, S(4), col, !loop_active(L));
        wchar_t line[300], *wn = utf8_to_wide(L->name);
        _snwprintf(line, 299, L"%ls  \x00B7  %ls", wn ? wn : L"", k_loop_kinds[L->kind]);
        line[299] = 0;
        free(wn);
        RECT tr = { d->rcItem.left + S(30), d->rcItem.top + S(4), d->rcItem.right - S(260), d->rcItem.top + S(28) };
        draw_text(d->hDC, line, &tr, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DWORD secs = ((L->ended && !loop_active(L) ? L->ended : GetTickCount()) - L->started) / 1000;   /* stops when the loop does */
        wchar_t sub[400], *wy = utf8_to_wide(L->why);
        _snwprintf(sub, 399, L"iteration %d%ls  \x00B7  %lum %02lus  \x00B7  %ls%ls%ls%ls", L->iter, L->max_iter ? L"" : L"", secs / 60, secs % 60,
                   L->check[0] ? (L->last_check_code == 0 ? L"check passing" : L->last_check_code > 0 ? L"check failing" : L"not checked yet") : L"no check",
                   L->stall ? L"  \x00B7  no changes last time" : L"", wy && *wy ? L"  \x00B7  " : L"", wy ? wy : L"");
        sub[399] = 0;
        free(wy);
        RECT sr = { d->rcItem.left + S(30), d->rcItem.top + S(26), d->rcItem.right - S(12), d->rcItem.bottom - S(4) };
        draw_text(d->hDC, sub, &sr, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        wchar_t st[64];
        _snwprintf(st, 63, L"%ls", waiting ? L"Needs you" : k_loop_states[L->state]);
        st[63] = 0;
        RECT str = { d->rcItem.right - S(250), d->rcItem.top + S(4), d->rcItem.right - S(12), d->rcItem.top + S(28) };
        draw_text(d->hDC, st, &str, g_ui_bold, col, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        (void)y2;
        return TRUE;
    }
    case WM_COMMAND: {
        int i = loop_row((int)SendMessageW(g_loop_list, LB_GETCURSEL, 0, 0));
        if ((HWND)lp == g_loop_list && HIWORD(wp) == LBN_DBLCLK && i >= 0) {
            Thread *t = thread_by_id(g_loops[i].tid);
            if (t) { tab_open(t); thread_select(t); SetForegroundWindow(g_hwnd); }
            return 0;
        }
        switch (LOWORD(wp)) {
        case 1: if (g_cur) loop_dialog(g_cur, LK_CUSTOM); break;
        case 2: if (i >= 0) loop_pause_resume(&g_loops[i]); break;
        case 3: if (i >= 0 && loop_active(&g_loops[i])) { Thread *t = thread_by_id(g_loops[i].tid); if (t && t->session.busy) interrupt_turn(t); loop_finish(&g_loops[i], LS_STOPPED, "stopped by you"); } break;
        case 4: if (i >= 0) { Thread *t = thread_by_id(g_loops[i].tid); if (t) { tab_open(t); thread_select(t); SetForegroundWindow(g_hwnd); } } break;
        }
        return 0;
    }
    case WM_TIMER: if (g_loop_list) InvalidateRect(g_loop_list, NULL, FALSE); return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); g_loopwin = g_loop_list = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void loop_board_open(void)
{
    if (!g_loopwin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = loopb_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            wc.lpszClassName = L"C3Loops";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_loopwin = CreateWindowExW(0, L"C3Loops", L"Loops \x2014 c3code", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(140), pr.top + S(100),
                                    S(960), S(420), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_loopwin);
        static const wchar_t *labels[4] = { L"New loop\x2026", L"Pause / Resume", L"Stop", L"Open thread" };
        for (int k = 0; k < 4; k++) {
            HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_loopwin, (HMENU)(INT_PTR)(1 + k),
                                     GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(b, button_proc, 100 + k, 0);
        }
        g_loop_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
                                      0, 0, 10, 10, g_loopwin, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_loop_list, L"Loops", loopb_acc_item);
        dark_control(g_loop_list);
        RECT rc;
        GetClientRect(g_loopwin, &rc);
        SendMessageW(g_loopwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
        SetTimer(g_loopwin, 1, 1000, NULL);
    }
    SendMessageW(g_loop_list, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < MAX_LOOPS; i++) if (g_loops[i].used) SendMessageW(g_loop_list, LB_ADDSTRING, 0, (LPARAM)L"");
    ShowWindow(g_loopwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_loopwin);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static void cmd_loops_run(Thread *t) { (void)t; loop_board_open(); }
CMD(k_cmd_loops, 43, L"Loops", L"running and finished loops", NULL, NULL, NULL, NULL, cmd_loops_run)

/* after a restart: resume every loop it paused, in one go */
static int loops_restart_paused(void) { int n = 0; for (int i = 0; i < MAX_LOOPS; i++) n += g_loops[i].used && g_loops[i].state == LS_PAUSED && strstr(g_loops[i].why, "restarted") != NULL; return n; }
static BOOL cmd_loops_resume_when(Thread *t) { (void)t; return loops_restart_paused() > 0; }
static void cmd_loops_resume_run(Thread *t)
{
    (void)t;
    for (int i = 0; i < MAX_LOOPS; i++) {
        Loop *L = &g_loops[i];
        if (!L->used || L->state != LS_PAUSED || !strstr(L->why, "restarted")) continue;
        Thread *lt = thread_by_id(L->tid);
        if (lt && lt->offer == 5) lt->offer = 0;
        loop_pause_resume(L);
    }
    invalidate_chrome();
}
CMD(k_cmd_loops_resume, 31, L"Resume the loops the restart paused", L"they were running when c3code closed", NULL, NULL, NULL, cmd_loops_resume_when, cmd_loops_resume_run)
