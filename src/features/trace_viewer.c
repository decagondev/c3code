/* c3code: features/trace_viewer.c. The trace viewer (roadmap 23a): the turns recorded in the data folder's traces (work/
 * trace), newest first, each with its agent, project, how long, tokens, cost and how it ended; the one you choose as a
 * timeline of its steps (and its prompt and reply, when those were recorded); filtered by agent, project, day, or only
 * what failed; the totals of what's shown, and a CSV of it. Read by work/trace_view in the background; nothing here
 * leaves the machine. Keys: Up/Down choose, A agent, P project, D day, F only what failed, R refresh. */
#include "app/c3.h"
#include "work/trace_view.h"

#define TV_MAX 3000
static HWND g_tvwin, g_tv_btn[6];
static TvList g_tv;                    /* every turn read (newest first, up to TV_MAX) */
static int g_tv_loaded, g_tv_loading;
static int *g_tv_show, g_tv_nshow;     /* the ones the filter lets through (indexes into g_tv) */
static int g_tv_sel, g_tv_top;
static TvFilter g_tvf;
static char g_tv_days[60][11];
static int g_tv_ndays;
static BOOL g_tv_export_pending;
enum { TVB_AGENT = 901, TVB_PROJECT, TVB_DAY, TVB_FAILED, TVB_EXPORT, TVB_REFRESH };
static RECT g_tv_list;
static wchar_t g_tv_head[400];   /* the totals line, as painted (a screen reader reads it too) */
static int tv_row_h(void) { return S(44); }

static void tv_dir(char *out, size_t cap) { char *d = wide_to_utf8(g_data_dir); snprintf(out, cap, "%s\\traces", d ? d : "."); free(d); }
static const char *tv_base(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, '\\'); const char *c = a > b ? a : b; return c ? c + 1 : p; }

static void tv_labels(void)   /* the filter buttons say what they're set to */
{
    if (!g_tvwin) return;
    wchar_t w[300];
    _snwprintf(w, 299, L"Agent: %hs", g_tvf.agent[0] ? g_tvf.agent : "any"); w[299] = 0;
    SetWindowTextW(g_tv_btn[0], w);
    wchar_t *pw = utf8_to_wide(g_tvf.project[0] ? tv_base(g_tvf.project) : "any");
    _snwprintf(w, 299, L"Project: %ls", pw ? pw : L""); w[299] = 0;
    free(pw);
    SetWindowTextW(g_tv_btn[1], w);
    _snwprintf(w, 299, L"Day: %hs", g_tvf.day[0] ? g_tvf.day : "any"); w[299] = 0;
    SetWindowTextW(g_tv_btn[2], w);
    SetWindowTextW(g_tv_btn[3], g_tvf.failed_only ? L"Only what failed: on" : L"Only what failed: off");
    for (int i = 0; i < 6; i++) InvalidateRect(g_tv_btn[i], NULL, FALSE);
}

static void tv_filter(void)   /* what's shown, from what was read */
{
    free(g_tv_show);
    g_tv_show = malloc(sizeof *g_tv_show * (size_t)(g_tv.n ? g_tv.n : 1));
    g_tv_nshow = 0;
    for (int i = 0; i < g_tv.n; i++) if (tv_match(&g_tv.t[i], &g_tvf)) g_tv_show[g_tv_nshow++] = i;
    if (g_tv_sel >= g_tv_nshow) g_tv_sel = g_tv_nshow ? g_tv_nshow - 1 : 0;
    if (g_tv_top > g_tv_sel) g_tv_top = g_tv_sel;
    tv_labels();
    if (g_tvwin) InvalidateRect(g_tvwin, NULL, FALSE);
}

typedef struct { TvList l; char days[60][11]; int ndays; } TvJob;
static BOOL tv_export(void);
static void tv_deliver(void *arg)
{
    TvJob *j = arg;
    tv_list_free(&g_tv);
    g_tv = j->l;
    memcpy(g_tv_days, j->days, sizeof g_tv_days);
    g_tv_ndays = j->ndays;
    free(j);
    g_tv_loaded = 1;
    g_tv_loading = 0;
    tv_filter();
    if (g_tv_export_pending) { g_tv_export_pending = FALSE; tv_export(); }
}
static void tv_worker(void *arg)
{
    TvJob *j = arg;
    char dir[MAX_PATH * 3];
    tv_dir(dir, sizeof dir);
    tv_load(dir, NULL, TV_MAX, &j->l);
    j->ndays = tv_days(dir, j->days, 60);
    pl_post_main(tv_deliver, j);
}
static void tv_reload(void)
{
    if (g_tv_loading) return;
    g_tv_loading = 1;
    pl_thread_start(tv_worker, calloc(1, sizeof(TvJob)));
}

/* ---- the filters: a menu of what there is (the keys go round them) ---- */

static void tv_pick(int which, BOOL menu)   /* 0 agent, 1 project, 2 day */
{
    static char opts[64][400];
    int n = 0;
    if (which == 0) { char a[64][32]; int k = tv_agents(&g_tv, a, 64); for (int i = 0; i < k; i++) snprintf(opts[n++], 400, "%s", a[i]); }
    else if (which == 1) n = tv_projects(&g_tv, opts, 64);
    else for (int i = 0; i < g_tv_ndays && n < 64; i++) snprintf(opts[n++], 400, "%s", g_tv_days[i]);
    char *cur = which == 0 ? g_tvf.agent : which == 1 ? g_tvf.project : g_tvf.day;
    size_t cap = which == 0 ? sizeof g_tvf.agent : which == 1 ? sizeof g_tvf.project : sizeof g_tvf.day;
    int pick = -2;   /* -1: any */
    if (menu) {
        HMENU m = CreatePopupMenu();
        AppendMenuW(m, MF_STRING | (!cur[0] ? MF_CHECKED : 0), 1, L"Any");
        for (int i = 0; i < n; i++) { wchar_t *w = utf8_to_wide(opts[i]); AppendMenuW(m, MF_STRING | (!strcmp(cur, opts[i]) ? MF_CHECKED : 0), 10 + i, w ? w : L"?"); free(w); }
        RECT br;
        GetWindowRect(g_tv_btn[which], &br);
        SetForegroundWindow(g_tvwin);
        int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, br.left, br.bottom, 0, g_tvwin, NULL);
        DestroyMenu(m);
        if (c == 1) pick = -1; else if (c >= 10) pick = c - 10;
    } else {   /* the next one round */
        int at = -1;
        for (int i = 0; i < n; i++) if (!strcmp(cur, opts[i])) at = i;
        pick = at + 1 < n ? at + 1 : -1;
    }
    if (pick == -2) return;
    snprintf(cur, cap, "%s", pick < 0 ? "" : opts[pick]);
    g_tv_sel = g_tv_top = 0;
    tv_filter();
}

/* ---- the CSV of what's shown ---- */

static void csv_field(char *o, size_t *k, size_t cap, const char *s)
{
    if (*k + 3 >= cap) return;
    o[(*k)++] = '"';
    for (; *s && *k + 3 < cap; s++) { if (*s == '"') o[(*k)++] = '"'; o[(*k)++] = *s; }
    o[(*k)++] = '"';
    o[*k] = 0;
}

static BOOL tv_export(void)
{
    wchar_t file[MAX_PATH] = L"c3code-traces.csv";
    OPENFILENAMEW of = { 0 };
    of.lStructSize = sizeof of;
    of.hwndOwner = g_tvwin ? g_tvwin : g_hwnd;
    of.lpstrFilter = L"CSV (*.csv)\0*.csv\0All files (*.*)\0*.*\0";
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.lpstrDefExt = L"csv";
    of.lpstrTitle = L"Export the turns shown";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&of)) return FALSE;
    size_t cap = 4096 + (size_t)g_tv_nshow * 1400, k = 0;
    char *csv = malloc(cap);
    k = (size_t)snprintf(csv, cap, "start_utc,agent,model,project,thread,duration_s,in_tokens,out_tokens,cost_usd,steps,failed_steps,failed,error\n");
    for (int i = 0; i < g_tv_nshow; i++) {
        const TvTurn *t = &g_tv.t[g_tv_show[i]];
        time_t secs = (time_t)(t->start_ms / 1000);
        struct tm *tm = gmtime(&secs);
        char when[32] = "";
        if (tm) strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%SZ", tm);
        k += (size_t)snprintf(csv + k, cap - k, "%s,%s,", when, t->agent);
        csv_field(csv, &k, cap, t->model); csv[k++] = ',';
        csv_field(csv, &k, cap, t->project); csv[k++] = ',';
        k += (size_t)snprintf(csv + k, cap - k, "%s,%.3f,%lld,%lld,%.4f,%d,%d,%s,", t->thread, t->dur_ms / 1000.0, t->in_tokens, t->out_tokens, t->cost, t->nsteps, t->failed_steps, t->failed ? "yes" : "no");
        csv_field(csv, &k, cap, t->error);
        k += (size_t)snprintf(csv + k, cap - k, "\n");
    }
    char *f8 = wide_to_utf8(file);
    BOOL ok = f8 && pl_write_file(f8, csv, k);
    free(f8);
    free(csv);
    if (!ok) MessageBoxW(of.hwndOwner, L"Couldn't write that file.", APP_TITLE, MB_ICONWARNING | MB_OK);
    return ok;
}

/* ---- drawing ---- */

static void fill(HDC dc, RECT r, COLORREF c) { HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b); }
static void text8(HDC dc, const char *s, RECT r, HFONT f, COLORREF c, UINT fl) { wchar_t *w = utf8_to_wide(s); draw_text(dc, w ? w : L"", &r, f, c, fl); free(w); }

static void tv_paint(HDC dc, RECT rc)
{
    FillRect(dc, &rc, g_br_bg);
    RECT head = { S(16), S(54), rc.right - S(16), S(76) };
    if (!g_tv_loaded) { draw_text(dc, L"Reading the traces\x2026", &head, g_ui_font, C_DIM, DT_LEFT | DT_SINGLELINE); return; }
    TvList shown = { 0 };   /* (for the totals: the turns shown) */
    shown.t = malloc(sizeof *shown.t * (size_t)(g_tv_nshow ? g_tv_nshow : 1));
    for (int i = 0; i < g_tv_nshow; i++) shown.t[shown.n++] = g_tv.t[g_tv_show[i]];
    TvTotals tt;
    tv_totals(&shown, &tt);
    free(shown.t);
    char line[600], d[32], in[16], ou[16];
    tv_dur(tt.dur_ms, d, sizeof d);
    tv_tokens(tt.in_tokens, in, sizeof in);
    tv_tokens(tt.out_tokens, ou, sizeof ou);
    if (!g_tv.n) snprintf(line, sizeof line, "No turns recorded yet. Each turn is recorded as it ends (Traces: record each turn).");
    else snprintf(line, sizeof line, "%d turn%s shown, %d failed  \xC2\xB7  %d steps, %d failed  \xC2\xB7  %s  \xC2\xB7  %s in / %s out  \xC2\xB7  $%.4f%s", tt.turns, tt.turns == 1 ? "" : "s", tt.failed, tt.steps,
                  tt.failed_steps, d, in, ou, tt.cost, g_tv.more ? "  (the newest 3000)" : "");
    text8(dc, line, head, g_ui_bold, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
    utf8_to_wbuf(line, g_tv_head, 400);
    int split = rc.right * 45 / 100, rh = tv_row_h();
    g_tv_list = (RECT){ S(16), S(84), split - S(8), rc.bottom - S(30) };
    fill(dc, g_tv_list, C_PANEL);
    int vis = (g_tv_list.bottom - g_tv_list.top) / rh;
    if (g_tv_sel < g_tv_top) g_tv_top = g_tv_sel;
    if (vis > 0 && g_tv_sel >= g_tv_top + vis) g_tv_top = g_tv_sel - vis + 1;
    for (int i = g_tv_top, y = g_tv_list.top; i < g_tv_nshow && y + rh <= g_tv_list.bottom; i++, y += rh) {
        const TvTurn *t = &g_tv.t[g_tv_show[i]];
        RECT row = { g_tv_list.left, y, g_tv_list.right, y + rh };
        if (i == g_tv_sel) fill(dc, row, C_HOVER);
        RECT dot = { row.left + S(8), y + S(10), row.left + S(16), y + S(18) };
        fill(dc, dot, t->failed ? C_ERROR : t->failed_steps ? C_ATTENTION : C_GREEN);
        char when[32] = "", top[300], sub[300], tk[40] = "", c[32] = "";
        time_t secs = (time_t)(t->start_ms / 1000);
        struct tm *tm = localtime(&secs);
        if (tm) strftime(when, sizeof when, "%d %b %H:%M", tm);
        snprintf(top, sizeof top, "%s  %s  %s", when, t->agent, t->project[0] ? tv_base(t->project) : "");
        tv_dur(t->dur_ms, d, sizeof d);
        if (t->in_tokens >= 0 || t->out_tokens >= 0) { tv_tokens(t->in_tokens, in, sizeof in); tv_tokens(t->out_tokens, ou, sizeof ou); snprintf(tk, sizeof tk, "  \xC2\xB7  %s in / %s out", in, ou); }
        else if (t->total_tokens >= 0) { tv_tokens(t->total_tokens, in, sizeof in); snprintf(tk, sizeof tk, "  \xC2\xB7  %s tokens", in); }
        if (t->cost > 0) snprintf(c, sizeof c, "  \xC2\xB7  $%.4f", t->cost);
        snprintf(sub, sizeof sub, "%s%s%s  \xC2\xB7  %d step%s%s%s", d, tk, c, t->nsteps, t->nsteps == 1 ? "" : "s", t->failed ? "  \xC2\xB7  failed: " : "", t->failed ? t->error : "");
        RECT r1 = { row.left + S(24), y + S(4), row.right - S(8), y + S(22) }, r2 = { row.left + S(24), y + S(22), row.right - S(8), y + S(40) };
        text8(dc, top, r1, g_ui_font, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        text8(dc, sub, r2, g_small_font, t->failed ? C_ERROR : C_DIM, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    RECT det = { split + S(8), S(84), rc.right - S(16), rc.bottom - S(30) };
    RECT hint = { S(16), rc.bottom - S(26), rc.right - S(16), rc.bottom - S(6) };
    draw_text(dc, L"Up, Down: choose a turn  \xB7  A agent  \xB7  P project  \xB7  D day  \xB7  F only what failed  \xB7  R refresh  \xB7  nothing here leaves this machine", &hint, g_small_font, C_DIM, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (!g_tv_nshow) { text8(dc, g_tv.n ? "No turn matches these filters." : "", det, g_ui_font, C_DIM, DT_LEFT | DT_SINGLELINE); return; }
    const TvTurn *t = &g_tv.t[g_tv_show[g_tv_sel]];
    int y = det.top;
    char hl[700], when[40] = "";
    time_t secs = (time_t)(t->start_ms / 1000);
    struct tm *tm = localtime(&secs);
    if (tm) strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", tm);
    snprintf(hl, sizeof hl, "%s%s%s", t->agent, t->model[0] ? "  \xC2\xB7  " : "", t->model);
    text8(dc, hl, (RECT){ det.left, y, det.right, y + S(22) }, g_ui_bold, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS); y += S(22);
    snprintf(hl, sizeof hl, "%s  \xC2\xB7  %s%s%s", when, t->project, t->thread[0] ? "  \xC2\xB7  thread " : "", t->thread);
    text8(dc, hl, (RECT){ det.left, y, det.right, y + S(20) }, g_small_font, C_DIM, DT_LEFT | DT_SINGLELINE | DT_PATH_ELLIPSIS); y += S(20);
    tv_line(t, hl, sizeof hl);
    text8(dc, hl, (RECT){ det.left, y, det.right, y + S(20) }, g_small_font, t->failed ? C_ERROR : C_DIM, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS); y += S(30);
    /* the timeline: the turn, then each step where it fell in it */
    int nx = det.left, bx = det.left + S(130), bw = det.right - bx - S(90), rowh = S(22);
    if (bw < S(60)) bw = S(60);
    long long total = t->dur_ms > 0 ? t->dur_ms : 1;
    for (int i = -1; i < t->nsteps && y + rowh < det.bottom - S(60); i++, y += rowh) {
        const char *name = i < 0 ? "turn" : t->steps[i].name;
        long long s0 = i < 0 ? 0 : t->steps[i].start_ms, du = i < 0 ? t->dur_ms : t->steps[i].dur_ms;
        int failed = i < 0 ? t->failed : t->steps[i].failed;
        text8(dc, name, (RECT){ nx, y, bx - S(8), y + rowh }, g_small_font, i < 0 ? C_TEXT : C_DIM, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        fill(dc, (RECT){ bx, y + rowh / 2, bx + bw, y + rowh / 2 + 1 }, C_SEP);
        int a = bx + (int)(s0 * bw / total), b = bx + (int)((s0 + du) * bw / total);
        if (b < a + S(2)) b = a + S(2);
        if (b > bx + bw) b = bx + bw;
        fill(dc, (RECT){ a, y + S(5), b, y + rowh - S(5) }, failed ? C_ERROR : i < 0 ? C_ACCENT : C_TOOL);
        tv_dur(du, d, sizeof d);
        text8(dc, d, (RECT){ bx + bw + S(8), y, det.right, y + rowh }, g_small_font, failed ? C_ERROR : C_DIM, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }
    y += S(10);
    for (int k = 0; k < 2; k++) {   /* the prompt and the reply, when they were recorded */
        const char *txt = k ? t->output : t->input;
        if (!txt || y > det.bottom - S(40)) continue;
        text8(dc, k ? "Reply" : "Prompt", (RECT){ det.left, y, det.right, y + S(20) }, g_small_bold, C_TEXT, DT_LEFT | DT_SINGLELINE); y += S(20);
        char cut[1200];
        snprintf(cut, sizeof cut, "%.1100s%s", txt, strlen(txt) > 1100 ? "\xE2\x80\xA6" : "");
        RECT tr = { det.left, y, det.right, det.bottom };
        wchar_t *w = utf8_to_wide(cut);
        HFONT old = SelectObject(dc, g_small_font);
        RECT calc = tr;
        DrawTextW(dc, w ? w : L"", -1, &calc, DT_WORDBREAK | DT_CALCRECT);
        SelectObject(dc, old);
        int hgt = calc.bottom - calc.top, room = (det.bottom - y) / 2;
        if (!k && t->output) { if (hgt > room) hgt = room; } else if (hgt > det.bottom - y) hgt = det.bottom - y;
        tr.bottom = y + hgt;
        draw_text(dc, w ? w : L"", &tr, g_small_font, C_DIM, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        free(w);
        y += hgt + S(10);
    }
}

static void tv_move(int to)
{
    if (!g_tv_nshow) return;
    if (to < 0) to = 0;
    if (to >= g_tv_nshow) to = g_tv_nshow - 1;
    g_tv_sel = to;
    InvalidateRect(g_tvwin, NULL, FALSE);
    acc_event(g_tvwin, EVENT_OBJECT_FOCUS, 1 + g_tv_sel);   /* (a screen reader says the turn) */
}

/* ---- for screen readers (ui/accessible.c, roadmap 30b): the totals, the turns (the chosen one has the focus; Up and
 * Down move it), then the chosen turn's details: its timeline, prompt and reply, as text ---- */
static int tv_acc_count(HWND h) { (void)h; return 2 + g_tv_nshow; }
static BOOL tv_acc_item(HWND h, int i, AccItem *o)
{
    (void)h;
    if (i == 0) { wcscpy(o->name, g_tv_head[0] ? g_tv_head : L"Traces"); o->role = ROLE_SYSTEM_STATICTEXT; o->state = STATE_SYSTEM_READONLY; return TRUE; }
    if (i == 1 + g_tv_nshow) {
        wcscpy(o->name, L"The chosen turn");
        o->role = ROLE_SYSTEM_STATICTEXT;
        o->state = STATE_SYSTEM_READONLY;
        if (g_tv_nshow) {
            char *tl = tv_timeline(&g_tv.t[g_tv_show[g_tv_sel]], 60);
            utf8_to_wbuf(tl ? tl : "", o->desc, 2000);
            free(tl);
        }
        RECT rc;
        GetClientRect(g_tvwin, &rc);
        SetRect(&o->rc, rc.right * 45 / 100 + S(8), S(84), rc.right - S(16), rc.bottom - S(30));
        return TRUE;
    }
    int k = i - 1;
    if (k < 0 || k >= g_tv_nshow) return FALSE;
    const TvTurn *t = &g_tv.t[g_tv_show[k]];
    char when[32] = "", line[700];
    time_t secs = (time_t)(t->start_ms / 1000);
    struct tm *tm = localtime(&secs);
    if (tm) strftime(when, sizeof when, "%d %b %H:%M", tm);
    snprintf(line, sizeof line, "%s, %s%s%s%s", when, t->agent, t->project[0] ? ", " : "", t->project[0] ? tv_base(t->project) : "", t->failed ? ", failed" : "");
    utf8_to_wbuf(line, o->name, 400);
    tv_line(t, line, sizeof line);
    utf8_to_wbuf(line, o->desc, 2000);
    o->role = ROLE_SYSTEM_LISTITEM;
    o->state = STATE_SYSTEM_SELECTABLE | STATE_SYSTEM_FOCUSABLE | (k == g_tv_sel ? STATE_SYSTEM_SELECTED : 0);
    int rh = tv_row_h(), y = g_tv_list.top + (k - g_tv_top) * rh;
    SetRect(&o->rc, g_tv_list.left, y, g_tv_list.right, y + rh);
    if (k < g_tv_top || y + rh > g_tv_list.bottom) o->state |= STATE_SYSTEM_OFFSCREEN;
    wcscpy(o->action, L"Choose");
    return TRUE;
}
static int tv_acc_focus(HWND h) { return GetFocus() == h && g_tv_nshow ? 1 + g_tv_sel : -1; }
static int tv_acc_hit(HWND h, POINT p)
{
    (void)h;
    if (!PtInRect(&g_tv_list, p)) return -1;
    int k = g_tv_top + (p.y - g_tv_list.top) / tv_row_h();
    return k < g_tv_nshow ? 1 + k : -1;
}
static BOOL tv_acc_act(HWND h, int i) { if (i < 1 || i > g_tv_nshow) return FALSE; PostMessageW(h, WM_APP + 40, (WPARAM)(i - 1), 0); return TRUE; }
static const wchar_t *tv_acc_name(HWND h) { (void)h; return L"Traces"; }
static const AccSource k_tv_acc = { ROLE_SYSTEM_LIST, tv_acc_name, tv_acc_count, tv_acc_item, tv_acc_focus, tv_acc_hit, tv_acc_act, NULL };

static LRESULT CALLBACK tv_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_GETOBJECT: { LRESULT r = acc_window(h, wp, lp, &k_tv_acc); if (r) return r; break; }
    case WM_APP + 40: tv_move((int)wp); return 0;
    case WM_SIZE: {
        static const int w[6] = { 150, 220, 150, 170, 120, 90 };
        int x = S(16);
        for (int i = 0; i < 6; i++) { MoveWindow(g_tv_btn[i], x, S(12), S(w[i]), S(32), TRUE); x += S(w[i]) + S(8); }
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom), old = SelectObject(mem, bm);
        SetBkMode(mem, TRANSPARENT);
        tv_paint(mem, rc);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bm);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_KEYDOWN: {
        int vis = (g_tv_list.bottom - g_tv_list.top) / tv_row_h();
        switch (wp) {
        case VK_UP: tv_move(g_tv_sel - 1); return 0;
        case VK_DOWN: tv_move(g_tv_sel + 1); return 0;
        case VK_PRIOR: tv_move(g_tv_sel - (vis > 1 ? vis - 1 : 1)); return 0;
        case VK_NEXT: tv_move(g_tv_sel + (vis > 1 ? vis - 1 : 1)); return 0;
        case VK_HOME: tv_move(0); return 0;
        case VK_END: tv_move(g_tv_nshow - 1); return 0;
        case 'A': tv_pick(0, FALSE); return 0;
        case 'P': tv_pick(1, FALSE); return 0;
        case 'D': tv_pick(2, FALSE); return 0;
        case 'F': g_tvf.failed_only = !g_tvf.failed_only; g_tv_sel = g_tv_top = 0; tv_filter(); return 0;
        case 'R': case VK_F5: tv_reload(); return 0;
        case VK_ESCAPE: DestroyWindow(h); return 0;
        }
        break;
    }
    case WM_MOUSEWHEEL: tv_move(g_tv_sel - GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * 3); return 0;
    case WM_LBUTTONDOWN: {
        int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
        SetFocus(h);
        if (mx >= g_tv_list.left && mx < g_tv_list.right && my >= g_tv_list.top && my < g_tv_list.bottom) tv_move(g_tv_top + (my - g_tv_list.top) / tv_row_h());
        return 0;
    }
    case WM_DRAWITEM: { const DRAWITEMSTRUCT *di = (const DRAWITEMSTRUCT *)lp; if (di->CtlType == ODT_BUTTON) { draw_button(di); return TRUE; } break; }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case TVB_AGENT: tv_pick(0, TRUE); break;
        case TVB_PROJECT: tv_pick(1, TRUE); break;
        case TVB_DAY: tv_pick(2, TRUE); break;
        case TVB_FAILED: g_tvf.failed_only = !g_tvf.failed_only; g_tv_sel = g_tv_top = 0; tv_filter(); break;
        case TVB_EXPORT: tv_export(); break;
        case TVB_REFRESH: tv_reload(); break;
        }
        SetFocus(h);   /* (the keys are the window's, not a button's) */
        return 0;
    case WM_ACTIVATE: if (LOWORD(wp) != WA_INACTIVE) SetFocus(h); return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_tvwin = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void tv_open(void)
{
    if (!g_tvwin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = tv_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.lpszClassName = L"C3Traces";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_tvwin = CreateWindowExW(0, L"C3Traces", L"Traces", WS_OVERLAPPEDWINDOW, pr.left + S(60), pr.top + S(40), S(1180), S(720), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_tvwin);
        static const wchar_t *labels[6] = { L"Agent: any", L"Project: any", L"Day: any", L"Only what failed: off", L"Export CSV\x2026", L"Refresh" };
        for (int k = 0; k < 6; k++) {
            g_tv_btn[k] = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_tvwin, (HMENU)(INT_PTR)(TVB_AGENT + k), GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(g_tv_btn[k], button_proc, 120 + k, 0);
        }
        RECT rc;
        GetClientRect(g_tvwin, &rc);
        SendMessageW(g_tvwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
        tv_labels();
    }
    ShowWindow(g_tvwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_tvwin);
    SetFocus(g_tvwin);
    tv_reload();
}

/* ---- its commands ---- */

static void cmd_tv_run(Thread *t) { (void)t; tv_open(); }
CMD(k_cmd_tv, 91, L"Traces: open the viewer", L"each recorded turn as a timeline of its steps, with durations, tokens, cost and failures; filtered by agent, project or day", NULL, NULL, NULL, NULL, cmd_tv_run)
static void cmd_tv_csv_run(Thread *t) { (void)t; if (g_tv_loaded && g_tvwin) tv_export(); else { g_tv_export_pending = TRUE; tv_open(); } }
CMD(k_cmd_tv_csv, 92, L"Traces: export the turns shown as CSV\x2026", L"when, agent, model, project, how long, tokens, cost, steps and failures", NULL, NULL, NULL, NULL, cmd_tv_csv_run)
static void mi_tv_run(const MenuCtx *c) { (void)c; tv_open(); }
MENU_ITEM(k_mi_tv, MENU_SETTINGS, 118, L"Traces\x2026", NULL, NULL, NULL, NULL, mi_tv_run)
