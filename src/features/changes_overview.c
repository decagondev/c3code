/* c3code: features/changes_overview.c. Every project folder with work not committed yet, in one window: its latest
 * thread, the files and lines changed, unresolved review comments, the last CI result; open, review or commit from
 * there. The numbers come from git in the background. */
#include "app/c3.h"
static BOOL ov_acc_item(HWND h, int i, AccItem *o);   /* (screen readers; below) */

#define MAX_OV 64
typedef struct { int tid; wchar_t folder[MAX_PATH]; int files, add, del, comments, spec_done, spec_total; BOOL busy; char branch[80], ci[120], title[160]; } OvRow;
static OvRow g_ov[MAX_OV];
static int g_nov, g_ov_scanning;
static HWND g_ovwin, g_ov_list, g_ov_btn[4], g_ov_status;
enum { OB_OPEN = 451, OB_REVIEW, OB_COMMIT, OB_REFRESH };

typedef struct { int n; OvRow rows[MAX_OV]; } OvScan;

static void ov_count(const wchar_t *top, OvRow *r)   /* the background thread: files, lines, branch */
{
    DWORD code;
    char *chk = gitf(top, &code, NULL, L"rev-parse --is-inside-work-tree");   /* not a repository: nothing to count */
    BOOL repo = chk && code == 0 && !strncmp(chk, "true", 4);
    free(chk);
    if (!repo) return;
    char *o = gitf(top, &code, NULL, L"diff HEAD --shortstat");
    if (o && code == 0) {
        const char *p;
        if ((p = strstr(o, " file"))) { const char *q = p; while (q > o && q[-1] >= '0' && q[-1] <= '9') q--; r->files = atoi(q); }
        if ((p = strstr(o, " insertion"))) { const char *q = p; while (q > o && q[-1] >= '0' && q[-1] <= '9') q--; r->add = atoi(q); }
        if ((p = strstr(o, " deletion"))) { const char *q = p; while (q > o && q[-1] >= '0' && q[-1] <= '9') q--; r->del = atoi(q); }
    }
    free(o);
    char *u = gitf(top, &code, NULL, L"ls-files --others --exclude-standard");
    for (char *c = u; c && code == 0 && *c; c++) if (*c == '\n') r->files++;   /* only what git answered, never its errors */
    free(u);
    SpecInfo si;
    if (spec_read(top, &si)) { r->spec_done = si.done; r->spec_total = si.total; }
    char *b = gitf(top, &code, NULL, L"rev-parse --abbrev-ref HEAD");
    if (b && code == 0) { char *nl = strpbrk(b, "\r\n"); if (nl) *nl = 0; snprintf(r->branch, sizeof r->branch, "%s", b); }
    free(b);
}

static void ov_deliver(void *arg)   /* main thread: the folders with something to commit */
{
    OvScan *s = arg;
    g_nov = 0;
    for (int i = 0; i < s->n; i++) if (s->rows[i].files) g_ov[g_nov++] = s->rows[i];
    for (int i = 0; i < g_nov; i++) {   /* the review comments and CI result, from the threads as they are now */
        Thread *t = thread_by_id(g_ov[i].tid);
        if (!t) continue;
        g_ov[i].busy = t->session.busy;
        g_ov[i].comments = 0;
        for (int k = 0; k < g_nthreads; k++) if (!_wcsicmp(WT(g_threads[k]->folder), g_ov[i].folder)) g_ov[i].comments += rn_count(g_threads[k], NULL);
    }
    free(s);
    g_ov_scanning = 0;
    if (!g_ovwin) return;
    SendMessageW(g_ov_list, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < g_nov; i++) SendMessageW(g_ov_list, LB_ADDSTRING, 0, (LPARAM)L"");
    if (g_nov) SendMessageW(g_ov_list, LB_SETCURSEL, 0, 0);
    wchar_t st[160];
    if (g_nov) _snwprintf(st, 159, L"%d folder%ls with changes not committed yet", g_nov, g_nov == 1 ? L"" : L"s");
    else wcscpy(st, L"Nothing waiting: every project's work is committed.");
    SetWindowTextW(g_ov_status, st);
}

static void ov_worker(void *arg)
{
    OvScan *s = arg;
    for (int i = 0; i < s->n; i++) ov_count(s->rows[i].folder, &s->rows[i]);
    if (!pl_post_main(ov_deliver, s)) free(s);
}

static void ov_scan(void)   /* each git folder once (its latest thread), counted in the background */
{
    if (g_ov_scanning) return;
    OvScan *s = calloc(1, sizeof *s);
    for (int i = 0; i < g_nthreads && s->n < MAX_OV; i++) {
        Thread *t = g_threads[i];
        if (t->archived || t->scratch_for) continue;   /* git_repo is only known once a thread is shown: the worker asks git */
        int k;
        for (k = 0; k < s->n; k++) if (!_wcsicmp(s->rows[k].folder, WT(t->folder))) break;
        if (k == s->n) { s->rows[s->n].tid = t->id; wcsncpy(s->rows[s->n].folder, WT(t->folder), MAX_PATH - 1); s->n++; }
        else { Thread *o = thread_by_id(s->rows[k].tid); if (o && t->updated > o->updated) s->rows[k].tid = t->id; }
    }
    for (int k = 0; k < s->n; k++) {
        Thread *t = thread_by_id(s->rows[k].tid);
        if (t) { u8_set(s->rows[k].title, sizeof s->rows[k].title, t->title); u8_set(s->rows[k].ci, sizeof s->rows[k].ci, t->ci_summary); }
    }
    g_ov_scanning = 1;
    if (g_ov_status) SetWindowTextW(g_ov_status, L"Looking at your projects\x2026");
    pl_thread_start(ov_worker, s);
}

static int ov_sel(void) { return (int)SendMessageW(g_ov_list, LB_GETCURSEL, 0, 0); }

static LRESULT CALLBACK ov_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), x = S(12);
        static const int bw[4] = { 110, 90, 90, 90 };
        for (int k = 0; k < 4; k++) { MoveWindow(g_ov_btn[k], x, S(10), S(bw[k]), S(32), TRUE); x += S(bw[k]) + S(8); }
        MoveWindow(g_ov_status, x + S(8), S(16), W - x - S(20), S(22), TRUE);
        MoveWindow(g_ov_list, S(12), S(52), W - S(24), H - S(64), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLORSTATIC: { HDC dc = (HDC)wp; SetTextColor(dc, C_DIM); SetBkColor(dc, C_BG); return (LRESULT)g_br_bg; }
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(52); return TRUE;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        if ((int)d->itemID < 0 || (int)d->itemID >= g_nov) return FALSE;
        const OvRow *r = &g_ov[d->itemID];
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        RECT a = d->rcItem; a.left += S(14); a.bottom = a.top + S(26); a.top += S(4);
        wchar_t *wt = utf8_to_wide(r->title), line[400];
        _snwprintf(line, 399, L"%ls%ls", r->busy ? L"\x25CF  " : L"", wt ? wt : L"");
        free(wt);
        draw_text(d->hDC, line, &a, g_ui_bold, r->busy ? C_ACCENT : C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        RECT b = d->rcItem; b.left += S(14); b.top += S(26);
        wchar_t *wb = utf8_to_wide(r->branch), *wc = utf8_to_wide(r->ci);
        wchar_t spec[40] = L"";
        if (r->spec_total) _snwprintf(spec, 39, L"  \x00B7  spec %d/%d", r->spec_done, r->spec_total);
        _snwprintf(line, 399, L"%ls  \x00B7  %ls  \x00B7  %d file%ls  +%d \x2212%d%ls%ls%ls%ls%ls", r->folder, wb && *wb ? wb : L"?", r->files, r->files == 1 ? L"" : L"s",
                   r->add, r->del, spec, r->comments ? L"  \x00B7  " : L"", r->comments ? L"review comments open" : L"", wc && *wc ? L"  \x00B7  " : L"", wc ? wc : L"");
        line[399] = 0;
        free(wb); free(wc);
        draw_text(d->hDC, line, &b, g_ui_font, C_DIM, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
        return TRUE;
    }
    case WM_COMMAND: {
        int i = ov_sel();
        Thread *t = i >= 0 && i < g_nov ? thread_by_id(g_ov[i].tid) : NULL;
        if ((HWND)lp == g_ov_list && HIWORD(wp) == LBN_DBLCLK && t) { review_open(t); return 0; }
        switch (LOWORD(wp)) {
        case OB_OPEN: if (t) { thread_select(t); SetForegroundWindow(g_hwnd); } break;
        case OB_REVIEW: if (t) review_open(t); break;
        case OB_COMMIT: if (t) commit_ask(t); break;
        case OB_REFRESH: ov_scan(); break;
        }
        return 0;
    }
    case WM_ACTIVATE: if (LOWORD(wp) != WA_INACTIVE) ov_scan(); return 0;   /* fresh numbers whenever you come back to it */
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_ovwin = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void changes_overview_open(void)
{
    if (!g_ovwin) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc; wc.lpfnWndProc = ov_proc; wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW); wc.lpszClassName = L"C3Overview";
        RegisterClassExW(&wc);
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_ovwin = CreateWindowExW(0, L"C3Overview", L"Changes across your projects", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(60), pr.top + S(60),
                                  S(980), S(460), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_ovwin);
        static const wchar_t *labels[4] = { L"Open thread", L"Review", L"Commit\x2026", L"Refresh" };
        for (int k = 0; k < 4; k++) {
            g_ov_btn[k] = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_ovwin, (HMENU)(INT_PTR)(OB_OPEN + k), GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(g_ov_btn[k], button_proc, 70 + k, 0);
        }
        g_ov_status = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, g_ovwin, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_ov_status, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        g_ov_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
                                    0, 0, 10, 10, g_ovwin, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_ov_list, L"Changes in progress", ov_acc_item);
        dark_control(g_ov_list);
        RECT rc;
        GetClientRect(g_ovwin, &rc);
        SendMessageW(g_ovwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
    }
    ShowWindow(g_ovwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_ovwin);
    ov_scan();
}

/* the overview, for anyone who saves its result (tests, scripts): a summary line per folder */
static void cmd_ov_run(Thread *t) { (void)t; changes_overview_open(); }
CMD(k_cmd_overview, 50, L"Changes across your projects", L"every folder with work not committed yet: review or commit from one place", NULL, NULL, NULL, NULL, cmd_ov_run)
static void mi_ov_run(const MenuCtx *c) { (void)c; changes_overview_open(); }
MENU_ITEM(k_mi_overview, MENU_SETTINGS, 106, L"Changes across your projects\x2026", NULL, NULL, NULL, NULL, mi_ov_run)

static BOOL ov_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): a thread's change, where it stands */
{
    (void)h;
    if (i < 0 || i >= g_nov) return FALSE;
    const OvRow *r = &g_ov[i];
    _snwprintf(o->name, 399, L"%ls%ls", WT(r->title), r->busy ? L", working" : L"");
    _snwprintf(o->desc, 399, L"%ls; branch %ls; %d file%ls, %d added, %d removed%ls%ls%ls", r->folder, r->branch[0] ? WT(r->branch) : L"?", r->files, r->files == 1 ? L"" : L"s",
               r->add, r->del, r->comments ? L"; review comments open" : L"", r->ci[0] ? L"; " : L"", WT(r->ci));
    if (r->spec_total) { size_t n = wcslen(o->desc); _snwprintf(o->desc + n, 399 - n, L"; spec %d of %d", r->spec_done, r->spec_total); }
    return TRUE;
}
