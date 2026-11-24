/* c3code: features/spend_chart.c. Spending: the last 30 days as stacked bars, one colour per agent (hover a day for its
 * amounts), each agent's total, where the money went by project, and a CSV of it all. From the thread logs
 * (work/usage_line), read in the background. */
#include "app/c3.h"
#include "work/usage_line.h"

#define SP_DAYS 30
#define SP_PROJ 16
typedef struct {
    double cost[SP_DAYS][PROV_COUNT][SP_PROJ], tok[SP_DAYS][PROV_COUNT][SP_PROJ];
    char proj[SP_PROJ][64];
    int nproj;
    long long now;
    int n;
    struct { wchar_t path[MAX_PATH]; int provider, proj; } th[];
} Spend;
static Spend *g_sp;
static HWND g_spwin, g_sp_btn[2];
static int g_sp_hover = -1;
static BOOL g_sp_export_pending;   /* "Export" before the logs were read: once they are */
static BOOL sp_export(void);
static const COLORREF k_prov_color[PROV_COUNT] = { RGB(217, 119, 87), RGB(16, 163, 127), RGB(160, 160, 170), RGB(250, 180, 60), RGB(90, 140, 240),
                                                   RGB(66, 133, 244), RGB(150, 90, 230), RGB(230, 90, 120), RGB(110, 200, 220) };
enum { SB_EXPORT = 801, SB_REFRESH };

static double day_total(const Spend *s, int d, int p) { double v = 0; for (int k = 0; k < s->nproj; k++) v += s->cost[d][p][k]; return v; }

static void sp_deliver(void *arg);
static void sp_worker(void *arg)
{
    Spend *s = arg;
    for (int i = 0; i < s->n; i++) {
        char *all = read_file(s->th[i].path, NULL);
        for (char *p = all; p && *p; ) {
            char *nl = strchr(p, '\n');
            if (nl) *nl = 0;
            double cost, tok;
            long long ts;
            if (usage_line(p, &cost, &tok, &ts) && ts >= 0) {
                int ago = usage_days_between(ts, s->now);
                if (ago >= 0 && ago < SP_DAYS) { s->cost[ago][s->th[i].provider][s->th[i].proj] += cost; s->tok[ago][s->th[i].provider][s->th[i].proj] += tok; }
            }
            if (!nl) break;
            p = nl + 1;
        }
        free(all);
    }
    pl_post_main(sp_deliver, s);
}

static void sp_load(void)   /* every thread's log, by agent and project */
{
    Spend *s = calloc(1, sizeof *s + (size_t)(g_nthreads + 1) * sizeof s->th[0]);
    s->now = (long long)time(NULL);
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (t->scratch_for) continue;
        const char *f = t->wt_main[0] ? t->wt_main : t->folder;
        const char *base = strrchr(f, '\\') ? strrchr(f, '\\') + 1 : f;
        int k = 0;
        while (k < s->nproj && _stricmp(s->proj[k], base)) k++;
        if (k == s->nproj) {
            if (s->nproj < SP_PROJ - 1) { u8_set(s->proj[k], sizeof s->proj[k], base); s->nproj++; }
            else { k = SP_PROJ - 1; strcpy(s->proj[k], "(other projects)"); s->nproj = SP_PROJ; }
        }
        thread_log_path(t, s->th[s->n].path);
        s->th[s->n].provider = t->provider >= 0 && t->provider < PROV_COUNT ? t->provider : 0;
        s->th[s->n].proj = k;
        s->n++;
    }
    pl_thread_start(sp_worker, s);
}

static void sp_deliver(void *arg)
{
    free(g_sp);
    g_sp = arg;
    if (g_spwin) InvalidateRect(g_spwin, NULL, FALSE);
    if (g_sp_export_pending) { g_sp_export_pending = FALSE; sp_export(); }
}

static void day_label(int ago, char *out, size_t cap)
{
    time_t t = (time_t)(g_sp ? g_sp->now : time(NULL)) - (time_t)ago * 86400;
    strftime(out, cap, "%Y-%m-%d", localtime(&t));
}

static BOOL sp_export(void)   /* date, agent, project, cost, tokens: one row per combination that cost something */
{
    if (!g_sp) return FALSE;
    wchar_t file[MAX_PATH] = L"c3code-spending.csv";
    OPENFILENAMEW of = { 0 };
    of.lStructSize = sizeof of;
    of.hwndOwner = g_spwin ? g_spwin : g_hwnd;
    of.lpstrFilter = L"CSV (*.csv)\0*.csv\0All files (*.*)\0*.*\0";
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.lpstrDefExt = L"csv";
    of.lpstrTitle = L"Export spending";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&of)) return FALSE;
    size_t cap = 65536, len = 0;
    char *csv = malloc(cap);
    len = (size_t)snprintf(csv, cap, "date,agent,project,cost_usd,tokens\n");
    for (int d = SP_DAYS - 1; d >= 0; d--)
        for (int p = 0; p < PROV_COUNT; p++)
            for (int k = 0; k < g_sp->nproj; k++) {
                if (g_sp->cost[d][p][k] <= 0 && g_sp->tok[d][p][k] <= 0) continue;
                char day[16], line[300], proj[140];
                day_label(d, day, sizeof day);
                size_t q = 0;   /* the project as one CSV field */
                proj[q++] = '"';
                for (const char *c = g_sp->proj[k]; *c && q < sizeof proj - 3; c++) { if (*c == '"') proj[q++] = '"'; proj[q++] = *c; }
                proj[q++] = '"';
                proj[q] = 0;
                int n = snprintf(line, sizeof line, "%s,%s,%s,%.4f,%.0f\n", day, k_prov_names_a[p], proj, g_sp->cost[d][p][k], g_sp->tok[d][p][k]);
                if (len + (size_t)n + 1 > cap) { cap *= 2; csv = realloc(csv, cap); }
                memcpy(csv + len, line, (size_t)n + 1);
                len += (size_t)n;
            }
    char *f8 = wide_to_utf8(file);
    BOOL ok = f8 && pl_write_file(f8, csv, len);
    free(f8);
    free(csv);
    if (!ok) MessageBoxW(of.hwndOwner, L"Couldn't write that file.", APP_TITLE, MB_ICONWARNING | MB_OK);
    return ok;
}

static RECT g_sp_chart;   /* where the bars are */
static void sp_paint(HDC dc, RECT rc)
{
    FillRect(dc, &rc, g_br_bg);
    RECT title = { S(16), S(56), rc.right - S(16), S(80) };
    if (!g_sp) { draw_text(dc, L"Reading the logs\x2026", &title, g_ui_font, C_DIM, DT_LEFT | DT_SINGLELINE); return; }
    double total = 0, peak = 0.01, by[PROV_COUNT] = { 0 };
    for (int d = 0; d < SP_DAYS; d++) {
        double dt = 0;
        for (int p = 0; p < PROV_COUNT; p++) { double v = day_total(g_sp, d, p); by[p] += v; dt += v; }
        total += dt;
        if (dt > peak) peak = dt;
    }
    wchar_t buf[300];
    if (g_sp_hover >= 0) {   /* the day under the mouse */
        char day[16];
        day_label(g_sp_hover, day, sizeof day);
        int n = _snwprintf(buf, 299, L"%hs:", day);
        for (int p = 0; p < PROV_COUNT && n < 280; p++) { double v = day_total(g_sp, g_sp_hover, p); if (v > 0) n += _snwprintf(buf + n, 299 - n, L"  %ls $%.2f", k_prov_names[p], v); }
        if (n < 280) _snwprintf(buf + n, 299 - n, L"%ls", n < 12 ? L"  nothing" : L"");
    } else _snwprintf(buf, 299, L"Last 30 days: $%.2f", total);
    buf[299] = 0;
    draw_text(dc, buf, &title, g_ui_bold, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
    g_sp_chart = (RECT){ S(56), S(92), rc.right - S(20), S(92) + S(240) };
    RECT ax = { S(8), g_sp_chart.top - S(8), S(52), g_sp_chart.top + S(12) };
    _snwprintf(buf, 99, L"$%.2f", peak);
    draw_text(dc, buf, &ax, g_ui_font, C_DIM, DT_RIGHT | DT_SINGLELINE);
    ax.top = g_sp_chart.bottom - S(10); ax.bottom = g_sp_chart.bottom + S(10);
    draw_text(dc, L"$0", &ax, g_ui_font, C_DIM, DT_RIGHT | DT_SINGLELINE);
    HBRUSH axis = CreateSolidBrush(C_HOVER);
    RECT base = { g_sp_chart.left, g_sp_chart.bottom, g_sp_chart.right, g_sp_chart.bottom + 1 };
    FillRect(dc, &base, axis);
    DeleteObject(axis);
    int W = g_sp_chart.right - g_sp_chart.left, slot = W / SP_DAYS, bw = slot > S(6) ? slot - S(4) : slot;
    for (int d = 0; d < SP_DAYS; d++) {   /* oldest on the left */
        int x = g_sp_chart.left + (SP_DAYS - 1 - d) * slot + (slot - bw) / 2, y = g_sp_chart.bottom;
        for (int p = 0; p < PROV_COUNT; p++) {
            double v = day_total(g_sp, d, p);
            if (v <= 0) continue;
            int h = (int)(v / peak * (g_sp_chart.bottom - g_sp_chart.top));
            if (h < 1) h = 1;
            RECT r = { x, y - h, x + bw, y };
            HBRUSH b = CreateSolidBrush(k_prov_color[p]);
            FillRect(dc, &r, b);
            DeleteObject(b);
            y -= h;
        }
        if (d == g_sp_hover) { RECT hl = { x, g_sp_chart.top, x + bw, g_sp_chart.top + S(2) }; HBRUSH b = CreateSolidBrush(C_ACCENT); FillRect(dc, &hl, b); DeleteObject(b); }
        if (d % 7 == 0) { char day[16]; day_label(d, day, sizeof day); RECT lr = { x - S(30), g_sp_chart.bottom + S(4), x + bw + S(30), g_sp_chart.bottom + S(22) };
                          draw_text(dc, WT(day + 5), &lr, g_ui_font, C_DIM, DT_CENTER | DT_SINGLELINE); }
    }
    int y = g_sp_chart.bottom + S(34), x = S(16);   /* the legend: each agent's 30 days */
    for (int p = 0; p < PROV_COUNT; p++) {
        if (by[p] <= 0) continue;
        RECT sw = { x, y + S(5), x + S(12), y + S(17) };
        HBRUSH b = CreateSolidBrush(k_prov_color[p]);
        FillRect(dc, &sw, b);
        DeleteObject(b);
        _snwprintf(buf, 99, L"%ls $%.2f", k_prov_names[p], by[p]);
        RECT lr = { x + S(18), y, x + S(200), y + S(22) };
        draw_text(dc, buf, &lr, g_ui_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        x += S(150);
        if (x > rc.right - S(150)) { x = S(16); y += S(24); }
    }
    y += S(40);
    RECT ph = { S(16), y, rc.right - S(16), y + S(22) };
    draw_text(dc, L"By project", &ph, g_ui_bold, C_TEXT, DT_LEFT | DT_SINGLELINE);
    y += S(26);
    for (int k = 0; k < g_sp->nproj; k++) {   /* where the money went */
        double v = 0;
        for (int d = 0; d < SP_DAYS; d++) for (int p = 0; p < PROV_COUNT; p++) v += g_sp->cost[d][p][k];
        if (v <= 0) continue;
        RECT nr = { S(16), y, S(320), y + S(22) }, vr = { S(320), y, S(440), y + S(22) };
        draw_text(dc, WT(g_sp->proj[k]), &nr, g_ui_font, C_TEXT, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        _snwprintf(buf, 99, L"$%.2f", v);
        draw_text(dc, buf, &vr, g_ui_font, C_DIM, DT_RIGHT | DT_SINGLELINE);
        y += S(22);
        if (y > rc.bottom - S(20)) break;
    }
}

/* ---- for screen readers (ui/accessible.c, roadmap 30b): the chart as a list: the 30 days' total, each day (oldest
 * first) with what each agent spent, then each agent's total, then each project's ---- */
static int sp_acc_agents(int *which)   /* the agents that spent anything, in order */
{
    int n = 0;
    for (int p = 0; p < PROV_COUNT; p++) { double v = 0; for (int d = 0; d < SP_DAYS; d++) v += day_total(g_sp, d, p); if (v > 0) which[n++] = p; }
    return n;
}
static int sp_acc_projects(int *which)
{
    int n = 0;
    for (int k = 0; k < g_sp->nproj; k++) { double v = 0; for (int d = 0; d < SP_DAYS; d++) for (int p = 0; p < PROV_COUNT; p++) v += g_sp->cost[d][p][k]; if (v > 0) which[n++] = k; }
    return n;
}
static int sp_acc_count(HWND h) { (void)h; int a[PROV_COUNT], pj[SP_PROJ]; return g_sp ? 1 + SP_DAYS + sp_acc_agents(a) + sp_acc_projects(pj) : 1; }
static BOOL sp_acc_item(HWND h, int i, AccItem *o)
{
    RECT cr;
    GetClientRect(h, &cr);
    o->role = ROLE_SYSTEM_LISTITEM;
    o->state = STATE_SYSTEM_READONLY;
    SetRect(&o->rc, S(16), S(56), cr.right - S(16), S(80));
    if (!g_sp) { if (i) return FALSE; wcscpy(o->name, L"Reading the logs"); return TRUE; }
    if (i == 0) {
        double total = 0;
        for (int d = 0; d < SP_DAYS; d++) for (int p = 0; p < PROV_COUNT; p++) total += day_total(g_sp, d, p);
        _snwprintf(o->name, 399, L"Last 30 days: $%.2f", total);
        return TRUE;
    }
    if (i <= SP_DAYS) {   /* a day: oldest first, as the bars go */
        int d = SP_DAYS - i;
        char day[16];
        day_label(d, day, sizeof day);
        double t = 0;
        int n = 0;
        for (int p = 0; p < PROV_COUNT; p++) {
            double v = day_total(g_sp, d, p);
            if (v <= 0) continue;
            t += v;
            n += _snwprintf(o->desc + n, (size_t)(1999 - n), L"%ls%ls $%.2f", n ? L"; " : L"", k_prov_names[p], v);
        }
        _snwprintf(o->name, 399, L"%hs: $%.2f", day, t);
        int W = g_sp_chart.right - g_sp_chart.left, slot = W / SP_DAYS, x = g_sp_chart.left + (SP_DAYS - 1 - d) * slot;
        SetRect(&o->rc, x, g_sp_chart.top, x + slot, g_sp_chart.bottom);
        return TRUE;
    }
    int ag[PROV_COUNT], pj[SP_PROJ], na = sp_acc_agents(ag), np = sp_acc_projects(pj), k = i - 1 - SP_DAYS;
    if (k < na) {
        double v = 0;
        for (int d = 0; d < SP_DAYS; d++) v += day_total(g_sp, d, ag[k]);
        _snwprintf(o->name, 399, L"%ls, 30 days: $%.2f", k_prov_names[ag[k]], v);
        return TRUE;
    }
    k -= na;
    if (k >= np) return FALSE;
    double v = 0;
    for (int d = 0; d < SP_DAYS; d++) for (int p = 0; p < PROV_COUNT; p++) v += g_sp->cost[d][p][pj[k]];
    _snwprintf(o->name, 399, L"Project %ls: $%.2f", WT(g_sp->proj[pj[k]]), v);
    return TRUE;
}
static const wchar_t *sp_acc_name(HWND h) { (void)h; return L"Spending"; }
static const AccSource k_sp_acc = { ROLE_SYSTEM_LIST, sp_acc_name, sp_acc_count, sp_acc_item, NULL, NULL, NULL, NULL };

static LRESULT CALLBACK sp_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_GETOBJECT: { LRESULT r = acc_window(h, wp, lp, &k_sp_acc); if (r) return r; break; }
    case WM_SIZE: MoveWindow(g_sp_btn[0], S(16), S(12), S(140), S(32), TRUE); MoveWindow(g_sp_btn[1], S(164), S(12), S(100), S(32), TRUE); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {   /* drawn off-screen, then copied: no flicker */
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom), old = SelectObject(mem, bm);
        sp_paint(mem, rc);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bm);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp), hv = -1;
        int W = g_sp_chart.right - g_sp_chart.left, slot = W / SP_DAYS;
        if (slot > 0 && mx >= g_sp_chart.left && mx < g_sp_chart.right && my >= g_sp_chart.top && my <= g_sp_chart.bottom) hv = SP_DAYS - 1 - (mx - g_sp_chart.left) / slot;
        if (hv != g_sp_hover) { g_sp_hover = hv; InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT tme = { sizeof tme, TME_LEAVE, h, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_sp_hover >= 0) { g_sp_hover = -1; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_DRAWITEM: { const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp; if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; } break; }
    case WM_COMMAND:
        if (LOWORD(wp) == SB_EXPORT) sp_export();
        else if (LOWORD(wp) == SB_REFRESH) sp_load();
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_spwin = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void spending_open(void)
{
    if (!g_spwin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = sp_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.lpszClassName = L"C3Spending";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_spwin = CreateWindowExW(0, L"C3Spending", L"Spending", WS_OVERLAPPEDWINDOW, pr.left + S(80), pr.top + S(60), S(980), S(680), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_spwin);
        static const wchar_t *labels[2] = { L"Export CSV\x2026", L"Refresh" };
        for (int k = 0; k < 2; k++) {
            g_sp_btn[k] = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_spwin, (HMENU)(INT_PTR)(SB_EXPORT + k), GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(g_sp_btn[k], button_proc, 90 + k, 0);
        }
        RECT rc;
        GetClientRect(g_spwin, &rc);
        SendMessageW(g_spwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
    }
    ShowWindow(g_spwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_spwin);
    sp_load();
}

/* ---- its commands ---- */

static void cmd_spend_run(Thread *t) { (void)t; spending_open(); }
CMD(k_cmd_spend, 62, L"Spending", L"the last 30 days by agent and project, as a chart; export CSV", NULL, NULL, NULL, NULL, cmd_spend_run)
static void cmd_spend_csv_run(Thread *t) { (void)t; if (g_sp) sp_export(); else { g_sp_export_pending = TRUE; spending_open(); } }
CMD(k_cmd_spend_csv, 63, L"Export spending as CSV\x2026", L"date, agent, project, cost and tokens for the last 30 days", NULL, NULL, NULL, NULL, cmd_spend_csv_run)
