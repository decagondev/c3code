#include "app/c3.h"
static BOOL proc_acc_item(HWND h, int i, AccItem *o);   /* (screen readers; below) */

/* this file's own functions */
static void proc_event_deliver(void *arg);
static void *proc_note(BgProc *bp, int ended);
static void proc_on_line(void *ctx, const char *line);
static void proc_on_done(void *ctx);
static BOOL proc_launch(BgProc *bp);
static void proc_release(BgProc *bp);
static void proc_event(int idx, int ended);
static int proc_sel(void);
static void proc_show_output(void);
static void procs_refresh(void);
static void proc_send_to_agent(int i);
static LRESULT CALLBACK procs_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static void cmd_proc_new_run(Thread *t);
static const wchar_t *cmd_procs_sub(Thread *t);
static void cmd_procs_run(Thread *t);

/* c3code: features/processes.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- background processes: dev servers, watchers, long builds ---------- */

#define WM_APP_PROC (WM_APP + 19)


BgProc g_procs[MAX_PROCS];
static HWND g_procwin, g_proc_list, g_proc_out;
static HFONT g_proc_font;


static void proc_event_deliver(void *arg)   /* main thread */
{
    intptr_t v = (intptr_t)arg;
    int idx = (int)(v >> 17), gen = (int)((v >> 1) & 0xFFFF), ended = (int)(v & 1);
    if (idx < 0 || idx >= MAX_PROCS || (g_procs[idx].gen & 0xFFFF) != gen) return;   /* an earlier run of this slot */
    proc_event(idx, ended);
}
static void *proc_note(BgProc *bp, int ended) { return (void *)(intptr_t)((((intptr_t)(bp - g_procs)) << 17) | ((bp->gen & 0xFFFF) << 1) | ended); }

static void proc_on_line(void *ctx, const char *line)   /* the reader thread: keep the output (the last ~256 kB) */
{
    BgProc *bp = &g_procs[(intptr_t)ctx >> 17];
    size_t n = strlen(line);
    EnterCriticalSection(&bp->lock);
    if (bp->len + n + 1 > (512u << 10)) {
        size_t keep = bp->len > (256u << 10) ? (256u << 10) : bp->len;
        memmove(bp->buf, bp->buf + bp->len - keep, keep);
        bp->len = keep;
    }
    if (bp->len + n + 2 > bp->cap) { bp->cap = (bp->len + n + 2) * 2; bp->buf = realloc(bp->buf, bp->cap); }
    memcpy(bp->buf + bp->len, line, n);
    bp->len += n;
    bp->buf[bp->len++] = '\n';
    bp->buf[bp->len] = 0;
    LeaveCriticalSection(&bp->lock);
    if (!InterlockedExchange(&bp->posted, 1)) pl_post_main(proc_event_deliver, ctx);   /* one refresh at a time */
}

static void proc_on_done(void *ctx) { pl_post_main(proc_event_deliver, (void *)((intptr_t)ctx | 1)); }   /* the reader thread */

static BOOL proc_launch(BgProc *bp)
{
    char line[1200], *folder = wide_to_utf8(bp->folder), err[80];
    snprintf(line, sizeof line, "cmd.exe /d /s /c \"%s\"", bp->cmd);
    bp->gen++;
    bp->pp = pl_proc_start(line, folder, NULL, proc_on_line, proc_on_done, proc_note(bp, 0), err, sizeof err);
    free(folder);
    if (!bp->pp) return FALSE;
    pl_proc_close_input(bp->pp);   /* nothing to type into it */
    bp->running = TRUE;
    bp->started = GetTickCount();
    bp->exit_code = 0;
    return TRUE;
}

void proc_stop(BgProc *bp) { pl_proc_kill(bp->pp); }   /* the whole tree (npm -> node -> ...) */

static void proc_release(BgProc *bp)   /* reap it */
{
    if (bp->pp) { bp->exit_code = (DWORD)pl_proc_finish(bp->pp, 3000); bp->pp = NULL; }
    bp->running = FALSE;
}





static void proc_event(int idx, int ended)   /* main thread: output arrived, or the process ended */
{
    BgProc *bp = &g_procs[idx];
    InterlockedExchange(&bp->posted, 0);
    if (ended && bp->used) {   /* reap it, and say so in the status line */
        proc_release(bp);
        wchar_t *wc = utf8_to_wide(bp->cmd);
        _snwprintf(g_flash, 119, L"%ls exited (code %ld)", wc ? wc : L"process", (long)(int)bp->exit_code);
        g_flash[119] = 0;
        free(wc);
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    }
    if (g_procwin) { if (ended) procs_refresh(); else if (proc_sel() == idx) proc_show_output(); InvalidateRect(g_proc_list, NULL, FALSE); }
}

void proc_start(const wchar_t *folder, const char *cmd)
{
    int slot = -1;
    for (int i = 0; i < MAX_PROCS; i++) if (!g_procs[i].used) { slot = i; break; }
    if (slot < 0) for (int i = 0; i < MAX_PROCS; i++) if (!g_procs[i].running) { slot = i; break; }   /* reuse an exited one */
    if (slot < 0) { wcscpy(g_flash, L"Too many background processes: stop one first"); g_flash_tick = GetTickCount(); return; }
    BgProc *bp = &g_procs[slot];
    if (bp->used) { proc_release(bp); free(bp->buf); DeleteCriticalSection(&bp->lock); }
    memset(bp, 0, sizeof *bp);
    bp->used = TRUE;
    InitializeCriticalSection(&bp->lock);
    wcsncpy(bp->folder, folder, MAX_PATH - 1);
    snprintf(bp->cmd, sizeof bp->cmd, "%s", cmd);
    if (!proc_launch(bp)) { snprintf(bp->cmd, sizeof bp->cmd, "%s", cmd); bp->exit_code = (DWORD)-1; }
    procs_panel_open();
}

static int proc_sel(void)
{
    int i = g_proc_list ? (int)SendMessageW(g_proc_list, LB_GETCURSEL, 0, 0) : -1, k = -1;
    for (int j = 0; j < MAX_PROCS; j++) if (g_procs[j].used && ++k == i) return j;
    return -1;
}

static void proc_show_output(void)
{
    int i = proc_sel();
    if (i < 0 || !g_proc_out) { if (g_proc_out) SetWindowTextW(g_proc_out, L""); return; }
    BgProc *bp = &g_procs[i];
    EnterCriticalSection(&bp->lock);
    char *copy = bp->buf ? xstrdup(bp->buf) : xstrdup("");
    LeaveCriticalSection(&bp->lock);
    char *u = console_to_utf8(copy);
    free(copy);
    size_t n = strlen(u), extra = 0;   /* the edit control wants \r\n */
    for (size_t k = 0; k < n; k++) if (u[k] == '\n' && (k == 0 || u[k - 1] != '\r')) extra++;
    char *crlf = malloc(n + extra + 1), *o = crlf;
    for (size_t k = 0; k < n; k++) { if (u[k] == '\n' && (k == 0 || u[k - 1] != '\r')) *o++ = '\r'; *o++ = u[k]; }
    *o = 0;
    free(u);
    wchar_t *w = utf8_to_wide(crlf);
    free(crlf);
    SCROLLINFO si = { sizeof si, SIF_ALL, 0, 0, 0, 0, 0 };
    GetScrollInfo(g_proc_out, SB_VERT, &si);
    BOOL at_bottom = si.nMax == 0 || si.nPos + (int)si.nPage >= si.nMax - 2;
    SetWindowTextW(g_proc_out, w ? w : L"");
    free(w);
    if (at_bottom) SendMessageW(g_proc_out, WM_VSCROLL, SB_BOTTOM, 0);   /* follow the output, unless you scrolled up */
}

static void procs_refresh(void)
{
    if (!g_proc_list) return;
    int keep = (int)SendMessageW(g_proc_list, LB_GETCURSEL, 0, 0), n = 0;
    SendMessageW(g_proc_list, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < MAX_PROCS; i++) if (g_procs[i].used) { SendMessageW(g_proc_list, LB_ADDSTRING, 0, (LPARAM)L""); n++; }
    if (n) SendMessageW(g_proc_list, LB_SETCURSEL, keep >= 0 && keep < n ? keep : n - 1, 0);
    proc_show_output();
}

/* "Send output to the agent": the last ~150 lines go with your next message, like a !command's output. */
static void proc_send_to_agent(int i)
{
    if (i < 0 || !g_cur) return;
    BgProc *bp = &g_procs[i];
    EnterCriticalSection(&bp->lock);
    char *copy = bp->buf ? xstrdup(bp->buf) : xstrdup("");
    LeaveCriticalSection(&bp->lock);
    char *u = console_to_utf8(copy);
    free(copy);
    { char *d = u; for (char *q = u; *q; q++) if (*q != '\r') *d++ = *q; *d = 0; }
    const char *tail = u;
    int lines = 0;
    for (const char *q = u + strlen(u); q > u; q--) if (q[-1] == '\n' && ++lines >= 150) { tail = q; break; }
    size_t cap = strlen(tail) + strlen(bp->cmd) + 300;
    free(g_cur->shell_ctx);
    g_cur->shell_ctx = malloc(cap);
    snprintf(g_cur->shell_ctx, cap, "Output of the background process `%s` (%s, last %s lines):\n```\n%s\n```", bp->cmd,
             bp->running ? "still running" : "exited", tail != u ? "150" : "all", tail);
    free(u);
    free(g_cur->shell_ctx_cmd);
    g_cur->shell_ctx_cmd = xstrdup(bp->cmd);
    update_attach_ui();
    SetForegroundWindow(g_hwnd);
    SetFocus(g_input);
}



static LRESULT CALLBACK procs_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), lw = S(330), x = S(12);
        static const int widths[5] = { 80, 70, 84, 190, 84 };
        for (int k = 0; k < 5; k++) { MoveWindow(GetDlgItem(h, PB_NEW + k), x, S(10), S(widths[k]), S(32), TRUE); x += S(widths[k]) + S(8); }
        MoveWindow(g_proc_list, S(12), S(52), lw, H - S(64), TRUE);
        MoveWindow(g_proc_out, S(12) + lw + S(10), S(52), W - lw - S(34), H - S(64), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(46); return TRUE;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        int idx = -1, k = -1;
        for (int j = 0; j < MAX_PROCS; j++) if (g_procs[j].used && ++k == (int)d->itemID) { idx = j; break; }
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        if (idx < 0) return TRUE;
        BgProc *bp = &g_procs[idx];
        int y1 = d->rcItem.top + S(14);
        draw_dot(d->hDC, d->rcItem.left + S(14), y1, S(4), bp->running ? C_GREEN : bp->exit_code ? C_ERROR : C_DIM, !bp->running);
        wchar_t *wc = utf8_to_wide(bp->cmd), sub[MAX_PATH + 60];
        RECT tr = { d->rcItem.left + S(28), d->rcItem.top + S(4), d->rcItem.right - S(8), d->rcItem.top + S(24) };
        draw_text(d->hDC, wc ? wc : L"", &tr, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        free(wc);
        DWORD secs = (GetTickCount() - bp->started) / 1000;
        if (bp->running) _snwprintf(sub, MAX_PATH + 59, L"%ls  \x00B7  running %lum %02lus", path_basename(bp->folder), secs / 60, secs % 60);
        else _snwprintf(sub, MAX_PATH + 59, L"%ls  \x00B7  exited (code %ld)", path_basename(bp->folder), (long)(int)bp->exit_code);
        sub[MAX_PATH + 59] = 0;
        RECT sr = { d->rcItem.left + S(28), d->rcItem.top + S(24), d->rcItem.right - S(8), d->rcItem.bottom - S(4) };
        draw_text(d->hDC, sub, &sr, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return TRUE;
    }
    case WM_COMMAND: {
        if ((HWND)lp == g_proc_list && HIWORD(wp) == LBN_SELCHANGE) { proc_show_output(); return 0; }
        int i = proc_sel();
        switch (LOWORD(wp)) {
        case PB_NEW: {
            wchar_t cmd[400] = L"";
            g_prompt_ok_label = L"Start";
            BOOL ok = prompt_text(L"Start a background process", L"A long-running command, e.g. npm run dev, or a test watcher:", cmd, 400);
            g_prompt_ok_label = NULL;
            if (ok && cmd[0] && g_cur) { char *u = wide_to_utf8(cmd); proc_start(WT(g_cur->folder), u ? u : ""); free(u); }
            return 0;
        }
        case PB_STOP: if (i >= 0) proc_stop(&g_procs[i]); return 0;
        case PB_RESTART:
            if (i >= 0) {
                BgProc *bp = &g_procs[i];
                proc_stop(bp);
                Sleep(100);
                proc_release(bp);
                EnterCriticalSection(&bp->lock);
                bp->len = 0;
                if (bp->buf) bp->buf[0] = 0;
                LeaveCriticalSection(&bp->lock);
                proc_launch(bp);
                procs_refresh();
            }
            return 0;
        case PB_SEND: proc_send_to_agent(i); return 0;
        case PB_REMOVE:
            if (i >= 0 && !g_procs[i].running) {
                proc_release(&g_procs[i]);
                free(g_procs[i].buf);
                DeleteCriticalSection(&g_procs[i].lock);
                memset(&g_procs[i], 0, sizeof g_procs[i]);
                procs_refresh();
            }
            return 0;
        }
        return 0;
    }
    case WM_TIMER: if (g_proc_list) InvalidateRect(g_proc_list, NULL, FALSE); return 0;   /* running times */
    case WM_CLOSE: DestroyWindow(h); return 0;   /* the processes keep running */
    case WM_DESTROY: KillTimer(h, 1); g_procwin = g_proc_list = g_proc_out = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void procs_panel_open(void)
{
    if (!g_procwin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = procs_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            wc.lpszClassName = L"C3Procs";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_procwin = CreateWindowExW(0, L"C3Procs", L"Background processes \x2014 c3code", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                    pr.left + S(100), pr.top + S(80), S(1100), S(560), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_procwin);
        static const wchar_t *labels[5] = { L"New\x2026", L"Stop", L"Restart", L"Send output to the agent", L"Remove" };
        for (int k = 0; k < 5; k++) {
            HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_procwin,
                                     (HMENU)(INT_PTR)(PB_NEW + k), GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(b, button_proc, 80 + k, 0);
        }
        g_proc_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
                                      0, 0, 10, 10, g_procwin, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_proc_list, L"Background processes", proc_acc_item);
        dark_control(g_proc_list);
        g_proc_out = CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
                                     0, 0, 10, 10, g_procwin, NULL, GetModuleHandleW(NULL), NULL);
        if (!g_proc_font) g_proc_font = CreateFontW(-MulDiv(9, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, g_mono_face);
        SendMessageW(g_proc_out, WM_SETFONT, (WPARAM)g_proc_font, TRUE);
        SendMessageW(g_proc_out, EM_SETLIMITTEXT, 0, 0);
        dark_control(g_proc_out);
        RECT rc;
        GetClientRect(g_procwin, &rc);
        SendMessageW(g_procwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
        SetTimer(g_procwin, 1, 1000, NULL);
    }
    procs_refresh();
    ShowWindow(g_procwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_procwin);
}

int procs_running(void) { int n = 0; for (int i = 0; i < MAX_PROCS; i++) if (g_procs[i].used && g_procs[i].running) n++; return n; }

/* ---- its commands in the palette (ui/commands.h) ---- */

static void cmd_proc_new_run(Thread *t) { (void)t; if (t) {
        wchar_t cmd[400] = L"";
        g_prompt_ok_label = L"Start";
        BOOL ok = prompt_text(L"Start a background process", L"A long-running command, e.g. npm run dev, or a test watcher:", cmd, 400);
        g_prompt_ok_label = NULL;
        if (ok && cmd[0]) { char *u = wide_to_utf8(cmd); proc_start(WT(t->folder), u ? u : ""); free(u); }
    }
}
CMD(k_cmd_proc_new, 24, L"Start a background process\x2026", L"dev server, watcher, long build", NULL, NULL, NULL, NULL, cmd_proc_new_run)

static const wchar_t *cmd_procs_sub(Thread *t) { (void)t; return procs_running() ? L"running now" : NULL; }
static void cmd_procs_run(Thread *t) { (void)t; procs_panel_open(); }
CMD(k_cmd_procs, 42, L"Background processes", NULL, NULL, NULL, cmd_procs_sub, NULL, cmd_procs_run)

static BOOL proc_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): a process, running or how it ended */
{
    (void)h;
    int idx = -1, k = -1;
    for (int j = 0; j < MAX_PROCS; j++) if (g_procs[j].used && ++k == i) { idx = j; break; }
    if (idx < 0) return FALSE;
    BgProc *bp = &g_procs[idx];
    _snwprintf(o->name, 399, L"%ls", WT(bp->cmd));
    DWORD secs = (GetTickCount() - bp->started) / 1000;
    if (bp->running) _snwprintf(o->desc, 399, L"running %lum %02lus; in %ls", secs / 60, secs % 60, path_basename(bp->folder));
    else _snwprintf(o->desc, 399, L"exited, code %ld; in %ls", (long)(int)bp->exit_code, path_basename(bp->folder));
    return TRUE;
}
