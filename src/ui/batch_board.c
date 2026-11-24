/* c3code: ui/batch_board.c. The task batch's board and its dialog; running the batch is work/batches.c. */
#include "app/c3.h"

static void batch_board_refresh(void);
static void batch_status(const BatchTask *bt, wchar_t *out, int cap, COLORREF *col);
static LRESULT CALLBACK batch_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static LRESULT CALLBACK bd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static const wchar_t *cmd_batch_label(Thread *t);
static void cmd_batch_run(Thread *t);
static const wchar_t *mi_batch_label(const MenuCtx *c);
static void mi_batch_run(const MenuCtx *c);
static BOOL cmd_batch_resume_when(Thread *t);
static void cmd_batch_resume_run(Thread *t);

static HWND g_batchwin, g_batch_list;
static HWND g_bd, g_bd_edit, g_bd_prov, g_bd_par, g_bd_wt;
static int g_bd_go;
static char *g_bd_text;

static void batch_board_refresh(void) { if (g_batch_list) InvalidateRect(g_batch_list, NULL, FALSE); }

static void batch_status(const BatchTask *bt, wchar_t *out, int cap, COLORREF *col)
{
    Thread *t = bt->uid[0] ? thread_by_uid(bt->uid) : NULL;
    *col = C_DIM;
    switch (bt->state) {
    case BT_QUEUED: wcscpy(out, L"Queued"); break;
    case BT_STOPPED: wcscpy(out, L"Not started"); break;
    case BT_FAILED: wcscpy(out, L"Failed"); *col = C_ERROR; break;
    case BT_RUNNING:
        if (t && t->session.approval_id) { wcscpy(out, L"Needs you"); *col = C_ATTENTION; }
        else { wcscpy(out, L"Working\x2026"); *col = C_GREEN; }
        break;
    case BT_DONE: {
        wcscpy(out, L"Done");
        *col = C_TEXT;
        if (t) {   /* with the turn's change summary, if it made one */
            int n = 0;
            char *storage = NULL, **v = log_lines(t, &n, &storage);
            for (int i = n - 1; i >= 0; i--)
                if (strstr(v[i], "\"c3\":\"changes\"")) {
                    cJSON *j = cJSON_Parse(v[i]);
                    if (j && jstr(j, "text")) { wchar_t *w = utf8_to_wide(jstr(j, "text")); _snwprintf(out, cap - 1, L"Done \x00B7 %ls", w ? w : L""); out[cap - 1] = 0; free(w); }
                    cJSON_Delete(j);
                    break;
                }
            free(v);
            free(storage);
        }
        break;
    }
    }
}

static BOOL batch_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): a task and where it stands */
{
    (void)h;
    if (i < 0 || i >= g_batch.n) return FALSE;
    const BatchTask *bt = &g_batch.tasks[i];
    COLORREF col;
    wchar_t *wt = utf8_to_wide(bt->text);
    _snwprintf(o->name, 399, L"%ls", wt ? wt : L"");
    free(wt);
    batch_status(bt, o->desc, 399, &col);
    return TRUE;
}

static LRESULT CALLBACK batch_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE:
        MoveWindow(g_batch_list, S(12), S(52), LOWORD(lp) - S(24), HIWORD(lp) - S(64), TRUE);
        MoveWindow(GetDlgItem(h, 1), LOWORD(lp) - S(12) - S(170), S(10), S(170), S(32), TRUE);
        return 0;
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        int done = 0, run = 0;
        for (int i = 0; i < g_batch.n; i++) { if (g_batch.tasks[i].state == BT_DONE) done++; if (g_batch.tasks[i].state == BT_RUNNING) run++; }
        wchar_t head[200];
        _snwprintf(head, 199, L"%d task%ls  \x00B7  %d done  \x00B7  %d running  \x00B7  %ls, %d at a time%ls", g_batch.n, g_batch.n == 1 ? L"" : L"s",
                   done, run, k_prov_names[g_batch.provider], g_batch.parallel, g_batch.worktrees ? L", each in its own worktree" : L"");
        head[199] = 0;
        RECT cr;
        GetClientRect(h, &cr);
        RECT band = { 0, 0, cr.right - S(12) - S(176), S(50) };   /* repainted every second: clear it first */
        FillRect(dc, &band, g_br_bg);
        RECT hr = { S(14), S(10), band.right, S(42) };
        draw_text(dc, head, &hr, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        if ((int)d->itemID < 0 || (int)d->itemID >= g_batch.n) return TRUE;
        const BatchTask *bt = &g_batch.tasks[d->itemID];
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        wchar_t st[200];
        COLORREF col;
        batch_status(bt, st, 200, &col);
        draw_dot(d->hDC, d->rcItem.left + S(14), (d->rcItem.top + d->rcItem.bottom) / 2, S(4), col, bt->state == BT_QUEUED || bt->state == BT_STOPPED);
        wchar_t *wt2 = utf8_to_wide(bt->text);
        RECT tr = { d->rcItem.left + S(30), d->rcItem.top, d->rcItem.right - S(300), d->rcItem.bottom };
        draw_text(d->hDC, wt2 ? wt2 : L"", &tr, g_ui_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        free(wt2);
        RECT sr = { d->rcItem.right - S(290), d->rcItem.top, d->rcItem.right - S(12), d->rcItem.bottom };
        draw_text(d->hDC, st, &sr, g_small_font, col, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return TRUE;
    }
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(36); return TRUE;
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_COMMAND:
        if ((HWND)lp == g_batch_list && HIWORD(wp) == LBN_DBLCLK) {   /* open the task's thread */
            int i = (int)SendMessageW(g_batch_list, LB_GETCURSEL, 0, 0);
            Thread *t = i >= 0 && i < g_batch.n ? thread_by_uid(g_batch.tasks[i].uid) : NULL;
            if (t) { if (tab_index(t) < 0 && g_ntabs < MAX_THREADS) g_tabs_list[g_ntabs++] = t; thread_select(t); SetForegroundWindow(g_hwnd); }
        }
        if (LOWORD(wp) == 1) {   /* stop: nothing new starts; running turns finish */
            batch_core_stop(&g_batch);
            batch_pump();
        }
        return 0;
    case WM_TIMER: InvalidateRect(h, NULL, FALSE); batch_board_refresh(); return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); g_batchwin = g_batch_list = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void batch_board_open(void)
{
    if (!g_batchwin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = batch_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            wc.lpszClassName = L"C3Batch";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_batchwin = CreateWindowExW(0, L"C3Batch", L"Task batch \x2014 c3code", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(120),
                                     pr.top + S(90), S(900), S(460), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_batchwin);
        g_batch_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED |
                                       LBS_NOINTEGRALHEIGHT, 0, 0, 10, 10, g_batchwin, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_batch_list, L"Tasks", batch_acc_item);
        dark_control(g_batch_list);
        HWND stop = CreateWindowExW(0, L"BUTTON", L"Stop starting new tasks", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10,
                                    g_batchwin, (HMENU)(INT_PTR)1, GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(stop, button_proc, 60, 0);
        RECT rc;
        GetClientRect(g_batchwin, &rc);
        SendMessageW(g_batchwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
        SetTimer(g_batchwin, 1, 1000, NULL);   /* statuses move on their own (working, needs you...) */
    }
    SendMessageW(g_batch_list, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < g_batch.n; i++) SendMessageW(g_batch_list, LB_ADDSTRING, 0, (LPARAM)L"");
    ShowWindow(g_batchwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_batchwin);
}

static LRESULT CALLBACK bd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_panel); return 1; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_PANEL); return (LRESULT)g_br_panel;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == 1) {
            int n = GetWindowTextLengthW(g_bd_edit);
            wchar_t *w = malloc(((size_t)n + 1) * sizeof(wchar_t));
            GetWindowTextW(g_bd_edit, w, n + 1);
            free(g_bd_text);
            g_bd_text = wide_to_utf8(w);
            free(w);
            g_bd_go = 1;
            g_batch.provider = (int)SendMessageW(g_bd_prov, CB_GETCURSEL, 0, 0);
            g_batch.parallel = (int)SendMessageW(g_bd_par, CB_GETCURSEL, 0, 0) + 1;
            g_batch.worktrees = SendMessageW(g_bd_wt, BM_GETCHECK, 0, 0) == BST_CHECKED;
            DestroyWindow(h);
        } else if (LOWORD(wp) == 9) { g_bd_go = 0; DestroyWindow(h); }
        return 0;
    case WM_CLOSE: g_bd_go = 0; DestroyWindow(h); return 0;
    case WM_DESTROY: g_bd = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void batch_open(Thread *base)
{
    if (!base) return;
    if (g_batch.active) { batch_board_open(); return; }   /* one batch at a time: show the running one */
    static BOOL reg;
    if (!reg) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = bd_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3BatchDlg";
        RegisterClassExW(&wc);
        reg = TRUE;
    }
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int w = S(660), hgt = S(470);
    g_bd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C3BatchDlg", L"Run a batch of tasks", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                           pr.left + (pr.right - pr.left - w) / 2, pr.top + S(70), w, hgt, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_bd);
    RECT rc;
    GetClientRect(g_bd, &rc);
    wchar_t lab[MAX_PATH + 80];
    _snwprintf(lab, MAX_PATH + 79, L"One task per line. Each runs as its own thread in %ls:", path_basename(base->wt_main[0] ? WT(base->wt_main) : WT(base->folder)));
    lab[MAX_PATH + 79] = 0;
    HWND l1 = CreateWindowExW(0, L"STATIC", lab, WS_CHILD | WS_VISIBLE, S(16), S(12), rc.right - S(32), S(20), g_bd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(l1, WM_SETFONT, (WPARAM)g_small_font, TRUE);
    g_bd_edit = CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                                S(16), S(36), rc.right - S(32), rc.bottom - S(36) - S(140), g_bd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_bd_edit, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    int y = rc.bottom - S(128);
    HWND l2 = CreateWindowExW(0, L"STATIC", L"Agent:", WS_CHILD | WS_VISIBLE, S(16), y + S(4), S(60), S(22), g_bd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(l2, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    g_bd_prov = CreateWindowExW(0, L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, S(80), y, S(160), S(200), g_bd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_bd_prov, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    for (int pv = 0; pv < PROV_COUNT; pv++) SendMessageW(g_bd_prov, CB_ADDSTRING, 0, (LPARAM)k_prov_names[pv]);
    SendMessageW(g_bd_prov, CB_SETCURSEL, base->provider, 0);
    HWND l3 = CreateWindowExW(0, L"STATIC", L"At a time:", WS_CHILD | WS_VISIBLE, S(270), y + S(4), S(80), S(22), g_bd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(l3, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    g_bd_par = CreateWindowExW(0, L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, S(354), y, S(70), S(200), g_bd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_bd_par, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    for (int k = 1; k <= 6; k++) { wchar_t nb[4]; _snwprintf(nb, 3, L"%d", k); nb[3] = 0; SendMessageW(g_bd_par, CB_ADDSTRING, 0, (LPARAM)nb); }
    SendMessageW(g_bd_par, CB_SETCURSEL, 1, 0);
    BOOL git = base->git_repo;
    g_bd_wt = CreateWindowExW(0, L"BUTTON", git ? L"Each in its own worktree (so they can't collide)" : L"Each in its own worktree (needs a git repository)",
                              WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | (git ? 0 : WS_DISABLED), S(16), y + S(40), rc.right - S(32), S(22), g_bd, NULL,
                              GetModuleHandleW(NULL), NULL);
    SendMessageW(g_bd_wt, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    SendMessageW(g_bd_wt, BM_SETCHECK, git ? BST_CHECKED : BST_UNCHECKED, 0);
    static const wchar_t *labels[2] = { L"Cancel", L"Start" };
    static const int ids[2] = { 9, 1 }, widths[2] = { 90, 110 };
    int x = rc.right - S(16);
    for (int k = 1; k >= 0; k--) {
        x -= S(widths[k]);
        HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x, rc.bottom - S(54), S(widths[k]), S(36),
                                 g_bd, (HMENU)(INT_PTR)ids[k], GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(b, button_proc, 70 + k, 0);
        x -= S(8);
    }
    g_bd_go = 0;
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(g_bd, SW_SHOW);
    SetFocus(g_bd_edit);
    MSG m;
    while (g_bd && GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { g_bd_go = 0; DestroyWindow(g_bd); break; }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    if (!g_bd_go || !g_bd_text) return;
    batch_core_set_lines(&g_batch, g_bd_text);   /* a new batch, one task per line (work/board_core) */
    free(g_bd_text);
    g_bd_text = NULL;
    if (!g_batch.n) return;
    snprintf(g_batch.folder, sizeof g_batch.folder, "%s", base->wt_main[0] ? base->wt_main : base->folder);
    if (g_batch.parallel < 1) g_batch.parallel = 1;
    g_batch.active = TRUE;
    batch_board_open();
    batch_pump();
}

static const wchar_t *cmd_batch_label(Thread *t) { (void)t; return g_batch.active ? L"Show the running task batch" : L"Run a batch of tasks\x2026"; }

static void cmd_batch_run(Thread *t) { (void)t; if (t) batch_open(t); }

static const wchar_t *mi_batch_label(const MenuCtx *c) { (void)c; return g_batch.active ? L"Show the running task batch" : L"Run a batch of tasks here\x2026"; }

static void mi_batch_run(const MenuCtx *c) { if (c->t) batch_open(c->t); }

static BOOL cmd_batch_resume_when(Thread *t) { (void)t; return g_batch.active && g_batch.held; }

static void cmd_batch_resume_run(Thread *t) { (void)t; g_batch.held = 0; batch_pump(); save_index(); invalidate_chrome(); }

CMD(k_cmd_batch, 20, NULL, L"several tasks, N at a time", NULL, cmd_batch_label, NULL, NULL, cmd_batch_run)
MENU_ITEM(k_mi_batch, MENU_PROJECT, 20, NULL, mi_batch_label, NULL, NULL, NULL, mi_batch_run)
CMD(k_cmd_batch_resume, 21, L"Resume the task batch", L"it was interrupted when c3code closed", NULL, NULL, NULL, cmd_batch_resume_when, cmd_batch_resume_run)

/* the batch changed (core/events.h): redraw the board if it's open */
static void batch_on_changed(const Event *e, void *ctx) { (void)e; (void)ctx; batch_board_refresh(); }
__attribute__((constructor)) static void batch_listen(void) { ev_subscribe(EV_CHANGED, batch_on_changed, NULL); }
