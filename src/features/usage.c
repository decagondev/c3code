#include "app/c3.h"
#include "work/usage_line.h"

/* this file's own functions */
static int days_ago(long long ts);
static void usage_show_deliver(void *x);
static void usage_worker(void *arg);
static void fmt_tok(double k, char *out, size_t n);
static int cmp_usage(const void *a, const void *b);
static void usage_show(UsageJob *u);

/* c3code: features/usage.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- usage overview (built from the logs, in the background) ---------- */

#define WM_APP_USAGE (WM_APP + 11)


static HWND g_usagewin, g_usageedit;

static int days_ago(long long ts)
{
    time_t now = time(NULL), tt = (time_t)ts;
    struct tm a = *localtime(&now), b = *localtime(&tt);
    a.tm_hour = a.tm_min = a.tm_sec = 0;
    b.tm_hour = b.tm_min = b.tm_sec = 0;
    a.tm_isdst = b.tm_isdst = -1;
    return (int)((mktime(&a) - mktime(&b) + 43200) / 86400);
}


static void usage_show_deliver(void *x) { usage_show((UsageJob *)x); }   /* on the main thread (platform/pl_post_main) */

static void usage_worker(void *arg)   /* a background thread (platform/pl_thread_start) */
{
    UsageJob *u = arg;
    for (int i = 0; i < u->n; i++) {
        UsageThread *ut = &u->th[i];
        char *all = read_file(ut->path, NULL);
        for (char *p = all; p && *p; ) {
            char *nl = strchr(p, '\n');
            if (nl) *nl = 0;
            double cost, tok;
            long long ts;
            if (usage_line(p, &cost, &tok, &ts)) {   /* a turn's end (work/usage_line) */
                int pv = ut->provider >= 0 && ut->provider < PROV_COUNT ? ut->provider : 0;
                int ago = ts >= 0 ? days_ago(ts) : -1;
                if (ago < 0) u->undated = TRUE;
                ut->cost += cost;
                ut->tokens += tok;
                ut->turns++;
                u->cost[2][pv] += cost; u->tokens[2][pv] += tok; u->turns[2]++;
                if (ago >= 0 && ago < 7) { u->cost[1][pv] += cost; u->tokens[1][pv] += tok; u->turns[1]++; }
                if (ago == 0) { u->cost[0][pv] += cost; u->tokens[0][pv] += tok; u->turns[0]++; }
                if (ago >= 0 && ago < 14) { u->day_cost[ago] += cost; u->day_tokens[ago] += tok; }
            }
            if (!nl) break;
            p = nl + 1;
        }
        free(all);
    }
    UsageJob *u2 = malloc(sizeof *u2);   /* the same, once the agents say how much of each plan is used (roadmap 58a) */
    if (u2) { *u2 = *u; u2->th = malloc((size_t)(u->n ? u->n : 1) * sizeof *u->th); if (u2->th) memcpy(u2->th, u->th, (size_t)u->n * sizeof *u->th); else { free(u2); u2 = NULL; } }
    if (!pl_post_main(usage_show_deliver, u)) { free(u->th); free(u); }
    if (!u2) return;
    u2->plans = 1;
    plan_usage_sync(PROV_CLAUDE, u2->plan[0], sizeof u2->plan[0]);
    plan_usage_sync(PROV_CODEX, u2->plan[1], sizeof u2->plan[1]);
    if (!pl_post_main(usage_show_deliver, u2)) { free(u2->th); free(u2); }
    return;
}

void usage_open(void)
{
    UsageJob *u = calloc(1, sizeof *u);
    u->th = calloc(g_nthreads ? g_nthreads : 1, sizeof(UsageThread));
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        UsageThread *ut = &u->th[u->n++];
        ut->tid = t->id;
        ut->provider = t->provider;
        wcsncpy(ut->title, WT(t->title), 127);
        if (t->log) fflush(t->log);
        thread_log_path(t, ut->path);
    }
    pl_thread_start(usage_worker, u);
}

static void fmt_tok(double k, char *out, size_t n)
{
    if (k >= 1e6) snprintf(out, n, "%.1fM", k / 1e6);
    else if (k >= 1000) snprintf(out, n, "%.1fk", k / 1000);
    else snprintf(out, n, "%.0f", k);
}

static int cmp_usage(const void *a, const void *b)
{
    const UsageThread *x = a, *y = b;
    return (y->tokens > x->tokens) - (y->tokens < x->tokens);
}

LRESULT CALLBACK report_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        HWND e = GetWindow(h, GW_CHILD);
        if (e) MoveWindow(e, S(12), S(8), LOWORD(lp) - S(16), HIWORD(lp) - S(12), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(h, &rc);
        FillRect((HDC)wp, &rc, g_br_bg);
        return 1;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: if (h == g_usagewin) g_usagewin = g_usageedit = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void usage_show(UsageJob *u)
{
    if (u->plans && !g_usagewin) { free(u->th); free(u); return; }   /* (closed meanwhile: not opened again) */
    char *b = NULL;
    size_t l = 0, c = 0;
    char line[512], a[3][32], k[3][32];
    md_add(&b, &l, &c, "# Usage\n\n|  | Today | Last 7 days | All time |\n|---|---|---|---|\n");
    for (int pv = 0; pv < PROV_COUNT; pv++) {   /* rows only for agents you've actually used */
        if (u->cost[2][pv] > 0 || pv == PROV_CLAUDE) {
            for (int i = 0; i < 3; i++) snprintf(a[i], 32, "$%.2f", u->cost[i][pv]);
            snprintf(line, sizeof line, "| %s cost (estimated) | %s | %s | %s |\n", k_prov_names_a[pv], a[0], a[1], a[2]);
            md_add(&b, &l, &c, line);
        }
        if (u->tokens[2][pv] > 0 || pv == PROV_CLAUDE || pv == PROV_CODEX) {
            for (int i = 0; i < 3; i++) fmt_tok(u->tokens[i][pv], k[i], 32);
            snprintf(line, sizeof line, "| %s tokens | %s | %s | %s |\n", k_prov_names_a[pv], k[0], k[1], k[2]);
            md_add(&b, &l, &c, line);
        }
    }
    snprintf(line, sizeof line, "| Turns | %d | %d | %d |\n\n", u->turns[0], u->turns[1], u->turns[2]);
    md_add(&b, &l, &c, line);

    md_add(&b, &l, &c, "## Last 14 days\n\n```\n");
    double peak = 0;
    for (int d = 0; d < 14; d++) if (u->day_tokens[d] > peak) peak = u->day_tokens[d];
    for (int d = 13; d >= 0; d--) {
        time_t when = time(NULL) - (time_t)d * 86400;
        char day[32], tk[32], bar[3 * 24 + 1];
        strftime(day, sizeof day, "%a %d %b", localtime(&when));
        int w = peak > 0 ? (int)(u->day_tokens[d] * 24 / peak + 0.5) : 0;
        if (u->day_tokens[d] > 0 && w == 0) w = 1;
        for (int i = 0; i < w; i++) memcpy(bar + 3 * i, "\xE2\x96\x88", 3);   /* full block */
        bar[3 * w] = 0;
        fmt_tok(u->day_tokens[d], tk, sizeof tk);
        snprintf(line, sizeof line, "%-10s  %-24s%s  %8s tok   $%.2f\n", day, bar, w < 24 ? "" : "", tk, u->day_cost[d]);
        /* pad the bar column by characters, not bytes */
        char padded[512];
        snprintf(padded, sizeof padded, "%-10s  %s%*s  %8s tok   $%.2f\n", day, bar, 24 - w, "", tk, u->day_cost[d]);
        md_add(&b, &l, &c, padded);
        (void)line;
    }
    md_add(&b, &l, &c, "```\n\n## Threads (all time)\n\n| Thread | Agent | Turns | Tokens | Cost |\n|---|---|---|---|---|\n");
    qsort(u->th, u->n, sizeof *u->th, cmp_usage);
    int shown = 0;
    for (int i = 0; i < u->n && shown < 15; i++) {
        UsageThread *ut = &u->th[i];
        if (!ut->turns) continue;
        char *title = wide_to_utf8(ut->title), tk[32];
        for (char *q = title; q && *q; q++) if (*q == '|') *q = '/';
        fmt_tok(ut->tokens, tk, sizeof tk);
        snprintf(a[0], 32, "$%.2f", ut->cost);
        snprintf(line, sizeof line, "| %.60s | %s | %d | %s | %s |\n", title ? title : "", k_prov_names_a[ut->provider],
                 ut->turns, ut->tokens > 0 ? tk : "-", ut->cost > 0 ? a[0] : "-");
        md_add(&b, &l, &c, line);
        free(title);
        shown++;
    }
    if (!shown) md_add(&b, &l, &c, "| No turns yet | | | | |\n");
    md_add(&b, &l, &c, "\n*Claude costs are Claude Code's own estimates: on a subscription plan they show what the API would have "
                       "charged, not what you pay. Codex reports tokens only; Grok and OpenCode report cost when the agent provides it.");
    if (u->undated) md_add(&b, &l, &c, " Turns from before timestamps were added have no date, so they only count in All time.");
    md_add(&b, &l, &c, "*\n");
    md_add(&b, &l, &c, "\n## Your plans\n\n");   /* how much of each is used, as the agents say (roadmap 58a) */
    if (!u->plans) md_add(&b, &l, &c, "Asking Claude Code and Codex\xE2\x80\xA6\n");
    else for (int k = 0; k < 2; k++) { if (u->plan[k][0]) { md_add(&b, &l, &c, u->plan[k]); md_add(&b, &l, &c, "\n\n"); } }

    if (!g_usagewin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = report_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            wc.lpszClassName = L"C3Report";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_usagewin = CreateWindowExW(0, L"C3Report", L"Usage \x2014 c3code", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(80),
                                     pr.top + S(50), S(860), S(760), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_usagewin);
        g_usageedit = CreateWindowExW(0, MSFTEDIT_CLASS, NULL, WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL |
                                      WS_VSCROLL | ES_NOOLEDRAGDROP | ES_NOHIDESEL, 0, 0, 10, 10, g_usagewin, NULL,
                                      GetModuleHandleW(NULL), NULL);
        SendMessageW(g_usageedit, EM_SETBKGNDCOLOR, 0, C_BG);
        SendMessageW(g_usageedit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(10), S(20)));
        dark_control(g_usageedit);
        SetWindowSubclass(g_usageedit, diffedit_proc, 1, 0);   /* Esc closes */
        RECT rc;
        GetClientRect(g_usagewin, &rc);
        MoveWindow(g_usageedit, S(12), S(8), rc.right - S(16), rc.bottom - S(12), FALSE);
    }
    HWND keep = g_output;
    g_output = g_usageedit;
    out_begin();
    SetWindowTextW(g_usageedit, L"");
    SendMessageW(g_usageedit, EM_SETZOOM, g_zoom, 100);
    render_markdown(b ? b : "", 0);
    g_out_at_bottom = FALSE;
    g_out_sel.cpMin = g_out_sel.cpMax = 0;
    out_end();
    SendMessageW(g_usageedit, WM_VSCROLL, SB_TOP, 0);
    g_output = keep;
    free(b);
    int update = u->plans;
    free(u->th);
    free(u);
    if (update) return;   /* (the plans, added to the window that's open: it stays where it is) */
    ShowWindow(g_usagewin, SW_SHOWNORMAL);
    SetForegroundWindow(g_usagewin);
    SetFocus(g_usageedit);
}
