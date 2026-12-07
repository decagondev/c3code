#include "work/away_digest.h"
#include "app/c3.h"

/* this file's own functions */
static void cmd_digest_run(Thread *t);

/* c3code: features/digest.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- "while you were away": what happened since you last looked ---------- */

void digest_show(time_t since, BOOL automatic)   /* (the digest itself: work/away_digest, roadmap 123) */
{
    AwayThread *at = calloc(g_nthreads ? g_nthreads : 1, sizeof *at);
    char **stor = calloc(g_nthreads ? g_nthreads : 1, sizeof *stor), ***vv = calloc(g_nthreads ? g_nthreads : 1, sizeof *vv), **titles = calloc(g_nthreads ? g_nthreads : 1, sizeof *titles);
    int na = 0;
    for (int i = 0; at && stor && vv && titles && i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (t->archived || t->updated < since) continue;
        AwayThread *a = &at[na];
        titles[na] = xstrdup(t->title);
        a->title = titles[na];
        a->agent = k_prov_names_a[t->provider];
        if (t->session.approval_id) { a->waits = t->session.q_kind ? AWAY_QUESTION : t->session.approval_file ? AWAY_EDIT : AWAY_RUN; a->what = t->session.approval_text ? t->session.approval_text : ""; }
        int n = 0;
        vv[na] = log_lines(t, &n, &stor[na]);
        a->lines = (const char *const *)vv[na];
        a->nlines = n;
        a->spent = t->cost_total - t->cost_at_away;
        na++;
    }
    AwayCounts k;
    char *md = away_digest(at, na, (long long)since, (long long)time(NULL), "Ctrl+Shift+A opens the approval inbox; Ctrl+J goes through them.", &k);
    for (int i = 0; i < na; i++) { free(vv[i]); free(stor[i]); free(titles[i]); }
    free(at); free(stor); free(vv); free(titles);
    if (!md) {
        if (!automatic) { wcscpy(g_flash, L"Nothing happened while you were away"); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); }
        return;
    }
    if (!g_digwin) {
        WNDCLASSEXW wc = { 0 };
        if (!GetClassInfoExW(GetModuleHandleW(NULL), L"C3Report", &wc)) {
            memset(&wc, 0, sizeof wc);
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = report_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.lpszClassName = L"C3Report";
            RegisterClassExW(&wc);
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_digwin = CreateWindowExW(0, L"C3Report", L"While you were away \x2014 c3code", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(160), pr.top + S(80),
                                   S(760), S(560), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_digwin);
        g_digedit = CreateWindowExW(0, MSFTEDIT_CLASS, NULL, WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | ES_NOOLEDRAGDROP,
                                    0, 0, 10, 10, g_digwin, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_digedit, EM_SETBKGNDCOLOR, 0, C_BG);
        SendMessageW(g_digedit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(10), S(20)));
        dark_control(g_digedit);
        SetWindowSubclass(g_digedit, diffedit_proc, 1, 0);
        RECT rc;
        GetClientRect(g_digwin, &rc);
        MoveWindow(g_digedit, S(12), S(8), rc.right - S(16), rc.bottom - S(12), FALSE);
    }
    HWND keep = g_output;
    g_output = g_digedit;
    out_begin();
    SetWindowTextW(g_digedit, L"");
    SendMessageW(g_digedit, EM_SETZOOM, g_zoom, 100);
    render_markdown(md, 0);
    g_out_at_bottom = FALSE;
    g_out_sel.cpMin = g_out_sel.cpMax = 0;
    out_end();
    SendMessageW(g_digedit, WM_VSCROLL, SB_TOP, 0);
    g_output = keep;
    free(md);
    ShowWindow(g_digwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_digwin);
}

void away_changed(BOOL active)
{
    if (!active) {   /* leaving: remember when, and what each thread had spent */
        if (!g_away_since) { g_away_since = time(NULL); for (int i = 0; i < g_nthreads; i++) g_threads[i]->cost_at_away = g_threads[i]->cost_total; }
        return;
    }
    if (!g_away_since) return;
    time_t since = g_away_since;
    g_away_since = 0;
    const char *env = getenv("C3CODE_AWAY_SECS");
    int need = env ? atoi(env) : 10 * 60;   /* ten minutes away is "away" */
    if (time(NULL) - since >= need) { g_last_digest_since = since; digest_show(since, TRUE); }
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static void cmd_digest_run(Thread *t) { (void)t; digest_show(g_last_digest_since ? g_last_digest_since : time(NULL) - 8 * 3600, FALSE); }
CMD(k_cmd_digest, 53, L"What happened while I was away", NULL, NULL, NULL, NULL, NULL, cmd_digest_run)
