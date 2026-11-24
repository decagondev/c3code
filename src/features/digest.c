#include "app/c3.h"

/* this file's own functions */
static void cmd_digest_run(Thread *t);

/* c3code: features/digest.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- "while you were away": what happened since you last looked ---------- */

void digest_show(time_t since, BOOL automatic)
{
    char *md = NULL;
    size_t l = 0, c = 0;
    char line[1200];
    int mins = (int)((time(NULL) - since) / 60);
    snprintf(line, sizeof line, "# While you were away (%d min)\n\n", mins);
    md_add(&md, &l, &c, line);
    int needs = 0, finished = 0, problems = 0;
    char *nb = NULL, *fb = NULL, *pb = NULL;
    size_t nl = 0, nc = 0, fl = 0, fc = 0, pl = 0, pc = 0;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (t->archived || t->updated < since) continue;
        char *title = xstrdup(t->title);
        if (t->session.approval_id) {
            char what[300];
            first_line(t->session.approval_text ? t->session.approval_text : "", what, sizeof what, 120);
            snprintf(line, sizeof line, "- **%s** (%s): %s `%s`\n", title ? title : "", k_prov_names_a[t->provider],
                     t->session.q_kind ? "has a question:" : t->session.approval_file ? "wants to edit" : "wants to run", what);
            md_add(&nb, &nl, &nc, line);
            needs++;
        }
        int n = 0, turns = 0, errors = 0;
        char *storage = NULL, **v = log_lines(t, &n, &storage), changes[300] = "", err[300] = "";
        for (int k = 0; k < n; k++) {
            const char *p = strstr(v[k], "\"c3ts\":");
            if (!p || atoll(p + 7) < (long long)since) continue;
            if (strstr(v[k], "\"c3\":\"done\"") || strstr(v[k], "\"type\":\"result\"")) turns++;   /* c3code's "done", or Claude's own result */
            if (strstr(v[k], "\"c3\":\"changes\"") || strstr(v[k], "\"c3\":\"error\"") || (strstr(v[k], "\"c3\":\"shell\"") && strstr(v[k], "\"exit\":") && !strstr(v[k], "\"exit\":0"))) {
                cJSON *j = cJSON_Parse(v[k]);
                if (j && jstr(j, "text")) {
                    if (!strcmp(jstr(j, "c3"), "changes")) snprintf(changes, sizeof changes, "%s", jstr(j, "text"));
                    else if (!strcmp(jstr(j, "c3"), "shell")) {   /* "`cmd` failed (exit 1): the last line of its output" */
                        errors++;
                        char *tl = xstrdup(jstr(j, "text")), cmdl[160];   /* the last line that has something on it */
                        size_t tlen = strlen(tl);
                        while (tlen && (tl[tlen - 1] == '\n' || tl[tlen - 1] == '\r' || tl[tlen - 1] == ' ')) tl[--tlen] = 0;
                        char *lastnl = strrchr(tl, '\n');
                        if (lastnl) memmove(tl, lastnl + 1, strlen(lastnl + 1) + 1);
                        first_line(jstr(j, "cmd") ? jstr(j, "cmd") : "", cmdl, sizeof cmdl, 60);
                        const cJSON *ex = cJSON_GetObjectItemCaseSensitive(j, "exit");
                        snprintf(err, sizeof err, "`%s` failed (exit %d): %.120s", cmdl, cJSON_IsNumber(ex) ? ex->valueint : 1, tl);
                        free(tl);
                    } else { errors++; first_line(jstr(j, "text"), err, sizeof err, 140); }
                }
                cJSON_Delete(j);
            }
        }
        free(v);
        free(storage);
        double spent = t->cost_total - t->cost_at_away;
        if (turns) {
            snprintf(line, sizeof line, "- **%s** (%s): %d turn%s%s%s", title ? title : "", k_prov_names_a[t->provider], turns, turns == 1 ? "" : "s",
                     changes[0] ? " \xC2\xB7 " : "", changes);
            md_add(&fb, &fl, &fc, line);
            if (spent >= 0.005) { snprintf(line, sizeof line, " \xC2\xB7 $%.2f", spent); md_add(&fb, &fl, &fc, line); }
            md_add(&fb, &fl, &fc, "\n");
            finished++;
        }
        if (errors) {
            snprintf(line, sizeof line, "- **%s**: %s\n", title ? title : "", err);
            md_add(&pb, &pl, &pc, line);
            problems++;
        }
        free(title);
    }
    if (!needs && !finished && !problems) {
        free(nb); free(fb); free(pb); free(md);
        if (!automatic) { wcscpy(g_flash, L"Nothing happened while you were away"); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); }
        return;
    }
    if (needs) { snprintf(line, sizeof line, "## Needs you (%d)\n\n", needs); md_add(&md, &l, &c, line); md_add(&md, &l, &c, nb); md_add(&md, &l, &c, "\nCtrl+Shift+A opens the approval inbox; Ctrl+J goes through them.\n\n"); }
    if (problems) { snprintf(line, sizeof line, "## Problems (%d)\n\n", problems); md_add(&md, &l, &c, line); md_add(&md, &l, &c, pb); md_add(&md, &l, &c, "\n"); }
    if (finished) { snprintf(line, sizeof line, "## Done (%d)\n\n", finished); md_add(&md, &l, &c, line); md_add(&md, &l, &c, fb); }
    free(nb); free(fb); free(pb);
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
