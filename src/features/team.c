/* c3code: features/team.c. Agent teams across agents (roadmap 18a): one goal split into tasks with what each waits for,
 * each given to an agent (Claude for the refactor, Codex for the tests...), each in its own worktree. A hidden read-only
 * planner (the thread's agent) writes the plan; you see it, can change it (or write it yourself), and start it. Tasks run
 * N at a time; each one's work lands on the team's branch when it's done, and the tasks after it start from there. The
 * team's window shows the live graph; at the end the team's branch merges into the project. work/team_core decides it
 * all; this runs the agents and shows it. One team at a time; it's saved, and comes back held after a restart. */
#include "app/c3.h"
#include "work/team_core.h"

static Team g_team;
static char *g_team_plan;          /* the planner's reply, waiting for you to review it ("" none) */
static char g_team_goal[2000];
static char g_team_base[40];       /* the thread the team was asked for (its uid): what it says goes there */
static int g_team_par = 2;
static HWND g_teamwin, g_team_text;

static const char *const k_team_agents[PROV_COUNT] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };

static int team_prov(const char *agent) { for (int i = 0; i < PROV_COUNT; i++) if (!strcmp(k_team_agents[i], agent)) return i; return 0; }

static int team_agents(const char **out, int prefer)   /* the agents installed here (the thread's first); how many */
{
    int n = 0;
    out[n++] = k_team_agents[prefer];
    for (int i = 0; i < PROV_COUNT; i++) {
        wchar_t p[MAX_PATH];
        if (i != prefer && agent_exe_path(i, p)) out[n++] = k_team_agents[i];
    }
    return n;
}

static void team_say(const char *what)   /* in the thread it was asked for, and the status bar */
{
    Thread *b = thread_by_uid(g_team_base);
    if (b) { log_c3(b, "info", what); if (b == g_cur) thread_render_all(b); else b->unread = TRUE; }
    wchar_t *w = utf8_to_wide(what);
    _snwprintf(g_flash, 119, L"%ls", w ? w : L"");
    g_flash[119] = 0;
    free(w);
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    invalidate_chrome();
}

/* ---- the live graph ---- */

static void team_window_refresh(void)
{
    if (!g_teamwin) return;
    char *g = team_graph(&g_team, 0), head[2600];
    int w = 0, r = 0, d = 0, f = 0;
    team_counts(&g_team, &w, &r, &d, &f);
    snprintf(head, sizeof head, "Goal: %.1500s\r\nBranch: %s (merges into %s at the end) \xC2\xB7 %d at a time%s\r\n%d waiting, %d running, %d done, %d didn't land\r\n\r\n",
             g_team.goal, g_team.branch, g_team.base[0] ? g_team.base : "the project", g_team.parallel, g_team.held && g_team.active ? " \xC2\xB7 held" : "", w, r, d, f);
    size_t cap = strlen(head) + strlen(g) * 2 + strlen(g_team.note) + 200;
    char *all = malloc(cap);
    size_t L = (size_t)snprintf(all, cap, "%s", head);
    for (const char *p = g; *p && L + 3 < cap; p++) { if (*p == '\n') all[L++] = '\r'; all[L++] = *p; }   /* the edit box wants \r\n */
    all[L] = 0;
    if (g_team.note[0]) snprintf(all + L, cap - L, "\r\n%s", g_team.note);
    wchar_t *wa = utf8_to_wide(all);
    int n = GetWindowTextLengthW(g_team_text);
    wchar_t *cur = malloc(((size_t)n + 1) * sizeof(wchar_t));
    GetWindowTextW(g_team_text, cur, n + 1);
    if (wa && wcscmp(cur, wa)) SetWindowTextW(g_team_text, wa);   /* only when it changed: no flicker, the selection stays */
    free(cur);
    free(wa);
    free(all);
    free(g);
}

static void team_pump(void);

static LRESULT CALLBACK teamwin_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_panel); return 1; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp);
        MoveWindow(g_team_text, S(12), S(12), W - S(24), H - S(76), TRUE);
        for (int k = 0; k < 3; k++) { HWND b = GetDlgItem(h, k + 1); if (b) MoveWindow(b, S(12) + k * S(200), H - S(52), S(190), S(36), TRUE); }
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == 1 && g_team.active) { team_stop(&g_team); team_say("The agent team won't start new tasks: the running ones finish. Resume it, or merge what landed."); }
        else if (LOWORD(wp) == 2 && g_team.active && g_team.held) { team_resume(&g_team); team_say("The agent team goes on."); }
        else if (LOWORD(wp) == 3 && g_team.active) {
            if (team_running(&g_team)) team_say("Some tasks are still running: stop the team and wait for them, then merge.");
            else { team_finish(&g_team); team_say(g_team.note); }
        }
        team_pump();
        return 0;
    case WM_TIMER: team_window_refresh(); return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); g_teamwin = g_team_text = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void team_window_open(void)
{
    if (!g_teamwin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = teamwin_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            wc.lpszClassName = L"C3Team";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_teamwin = CreateWindowExW(0, L"C3Team", L"Agent team \x2014 c3code", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(100), pr.top + S(80), S(900), S(480),
                                    g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_teamwin);
        g_team_text = CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, 0, 10, 10, g_teamwin,
                                      NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_team_text, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        static const wchar_t *labels[3] = { L"Stop starting new tasks", L"Resume", L"Merge what landed" };
        for (int k = 0; k < 3; k++) {
            HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_teamwin, (HMENU)(INT_PTR)(k + 1), GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(b, button_proc, 80 + k, 0);
        }
        RECT rc;
        GetClientRect(g_teamwin, &rc);
        SendMessageW(g_teamwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
        SetTimer(g_teamwin, 1, 1000, NULL);
    }
    team_window_refresh();
    ShowWindow(g_teamwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_teamwin);
}

/* ---- running it ---- */

static int team_status(void *ctx, const char *uid)   /* for work/team_core: is the task's turn over? (as a batch's) */
{
    (void)ctx;
    Thread *t = thread_by_uid(uid);
    if (!t) return 3;
    if (t->session.busy || t->session.approval_id || !t->has_messages || t->setup_running) return 0;
    agent_kill_sync(t);   /* its turn is over: its agent goes, so its worktree can go when it's done with (Windows keeps a folder in use) */
    return t->offer == 1 ? 2 : 1;
}

/* a race step's judge: a hidden read-only helper compares the attempts (work/race_core's question) */
static int g_team_judged = -1;   /* the task it judges */

static void team_judge_done(Thread *sc)
{
    int n = 0;
    char *storage = NULL, **v = log_lines(sc, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    int i = g_team_judged;
    g_team_judged = -1;
    if (g_team.active && i >= 0 && i < g_team.n && g_team.t[i].state == TK_JUDGING) {
        team_judged(&g_team, i, reply ? reply : "");
        char m[500];
        snprintf(m, sizeof m, "The agent team's race step \"%s\": %s.", g_team.t[i].key, g_team.t[i].note);
        team_say(m);
    }
    free(reply);
    sc->scratch_for = -1;
    PostMessageW(g_hwnd, WM_APP + 22, (WPARAM)sc->id, 0);
    team_pump();
}

static void team_judge_start(int i)
{
    if (g_team_judged >= 0) return;   /* one at a time */
    Thread *b = thread_by_uid(g_team_base);
    int prov = b ? b->provider : 0;
    char *pr = team_judge_prompt(&g_team, i);
    Thread *sc = pr ? thread_new(WT(g_team.folder), prov == PROV_CLAUDE || prov == PROV_CODEX ? 2 : 0, prov) : NULL;
    if (!sc) { free(pr); return; }
    sc->scratch_for = b ? b->id : -2;
    sc->scratch_done = team_judge_done;
    g_team.t[i].judge_asked = 1;
    g_team_judged = i;
    send_text(sc, pr, NULL, NULL);
    free(pr);
}

static void team_pump(void)
{
    if (!g_team.active) return;
    int changed = team_reap(&g_team, team_status, NULL);
    for (int i; (i = team_next(&g_team)) >= 0; ) {
        TeamTask *k = &g_team.t[i];
        char err[400];
        char *pr = team_task_begin(&g_team, i, '\\', GetTickCount() + (unsigned long)i, err, sizeof err);
        changed++;
        if (!pr) continue;
        int na = team_attempts(&g_team, i), started = 0;
        for (int a = 0; a < na; a++) {   /* one thread, or a race step's one per agent */
            const char *ag = team_attempt_agent(&g_team, i, a), *path = team_attempt_path(&g_team, i, a);
            Thread *t = thread_new(WT(path), 0, team_prov(ag));
            if (!t) continue;
            snprintf(t->wt_main, sizeof t->wt_main, "%s", g_team.folder);
            snprintf(t->wt_branch, sizeof t->wt_branch, "%s", na > 1 ? k->a[a].branch : k->branch);
            snprintf(t->wt_base, sizeof t->wt_base, "%s", g_team.branch);   /* its changes: against the team's branch */
            folder_defaults_apply(t);
            t->provider = team_prov(ag);
            if (g_ntabs < MAX_THREADS) g_tabs_list[g_ntabs++] = t;
            char info[400];
            if (na > 1) snprintf(info, sizeof info, "An agent team's race step (\"%s\"): %d agents try it, each in its own worktree; a judge picks one, and its work lands on the team's %s.", k->key, na, g_team.branch);
            else snprintf(info, sizeof info, "An agent team's task (\"%s\"), on branch %s from the team's %s: c3code commits it and merges it there when it's done.", k->key, k->branch, g_team.branch);
            log_c3(t, "info", info);
            team_attempt_started(&g_team, i, a, t->uid);
            send_text(t, pr, NULL, NULL);
            if (na > 1) snprintf(t->title, sizeof t->title, "Team \xC2\xB7 %s (%s): %.300s", k->key, ag, k->title);   /* (its first message would name it) */
            else snprintf(t->title, sizeof t->title, "Team \xC2\xB7 %s: %.300s", k->key, k->title);
            started++;
        }
        if (!started) team_task_failed(&g_team, i, "couldn't start its thread");
        free(pr);
    }
    int j = team_judging(&g_team);
    if (j >= 0) { team_judge_start(j); changed++; }   /* a race step's attempts are in: the judge */
    if (team_settled(&g_team) && !g_team.held) {   /* all done (or stopped by failures): the merge */
        for (int i = 0; i < g_team.n; i++) {   /* their worktrees go: the threads stay, as a record, not as worktrees */
            for (int a = 0; a < team_attempts(&g_team, i); a++) {
                Thread *t = thread_by_uid(team_attempts(&g_team, i) > 1 ? g_team.t[i].a[a].uid : g_team.t[i].uid);
                if (t) { agent_kill_sync(t); t->wt_branch[0] = t->wt_main[0] = t->wt_base[0] = 0; }   /* (an agent still in its folder keeps it there) */
            }
        }
        team_finish(&g_team);
        team_say(g_team.note);
        changed++;
    }
    if (changed) { team_window_refresh(); save_index(); invalidate_chrome(); }
}

static void CALLBACK team_timer(HWND h, UINT m, UINT_PTR id, DWORD tm) { (void)h; (void)m; (void)id; (void)tm; team_pump(); }

/* ---- the plan: reviewed (and changed) in a dialog, then started ---- */

static HWND g_td, g_td_edit, g_td_err, g_td_par;
static int g_td_go;

static int td_try(void)   /* the plan as it stands in the box: 1 started */
{
    int n = GetWindowTextLengthW(g_td_edit);
    wchar_t *w = malloc(((size_t)n + 1) * sizeof(wchar_t));
    GetWindowTextW(g_td_edit, w, n + 1);
    char *text = wide_to_utf8(w), err[400];
    free(w);
    Thread *b = thread_by_uid(g_team_base);
    const char *ag[PROV_COUNT];
    int na = team_agents(ag, b ? b->provider : 0);
    int par = (int)SendMessageW(g_td_par, CB_GETCURSEL, 0, 0) + 1;
    int ok = team_plan_parse(&g_team, text ? text : "", ag, na, err, sizeof err);
    if (ok) {
        const char *folder = b ? (b->wt_main[0] ? b->wt_main : b->folder) : "";
        ok = team_start(&g_team, folder, g_team_goal, par, '\\', GetTickCount(), err, sizeof err);
    }
    free(text);
    if (!ok) { wchar_t *we = utf8_to_wide(err); SetWindowTextW(g_td_err, we ? we : L""); free(we); return 0; }
    g_team_par = par;
    return 1;
}

static LRESULT CALLBACK td_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_panel); return 1; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_CTLCOLORSTATIC: SetTextColor((HDC)wp, (HWND)lp == g_td_err ? RGB(0xE0, 0x6C, 0x6C) : C_TEXT); SetBkColor((HDC)wp, C_PANEL); return (LRESULT)g_br_panel;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == 1) { if (td_try()) { g_td_go = 1; DestroyWindow(h); } }
        else if (LOWORD(wp) == 9) { g_td_go = 0; DestroyWindow(h); }
        return 0;
    case WM_CLOSE: g_td_go = 0; DestroyWindow(h); return 0;
    case WM_DESTROY: g_td = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void team_review(void)   /* the plan, to change and start */
{
    if (g_team.active) { team_window_open(); return; }
    if (!g_team_plan) return;
    static BOOL reg;
    if (!reg) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = td_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3TeamDlg";
        RegisterClassExW(&wc);
        reg = TRUE;
    }
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int w = S(760), hgt = S(560);
    g_td = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C3TeamDlg", L"The agent team's plan", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                           pr.left + (pr.right - pr.left - w) / 2, pr.top + S(60), w, hgt, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_td);
    RECT rc;
    GetClientRect(g_td, &rc);
    HWND l1 = CreateWindowExW(0, L"STATIC", L"Each task: \"## name: title\", then \"agent:\", \"after:\" (the tasks it needs first) and what to do. Change it as you like. Ctrl+Enter starts it.",
                              WS_CHILD | WS_VISIBLE, S(16), S(10), rc.right - S(32), S(36), g_td, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(l1, WM_SETFONT, (WPARAM)g_small_font, TRUE);
    g_td_edit = CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                                S(16), S(50), rc.right - S(32), rc.bottom - S(50) - S(130), g_td, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_td_edit, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    {   /* the plan, with \r\n for the box */
        size_t L = strlen(g_team_plan), k = 0;
        char *crlf = malloc(L * 2 + 1);
        for (size_t i = 0; i < L; i++) { if (g_team_plan[i] == '\n' && (i == 0 || g_team_plan[i - 1] != '\r')) crlf[k++] = '\r'; crlf[k++] = g_team_plan[i]; }
        crlf[k] = 0;
        wchar_t *wp = utf8_to_wide(crlf);
        SetWindowTextW(g_td_edit, wp ? wp : L"");
        free(wp);
        free(crlf);
    }
    int y = rc.bottom - S(122);
    g_td_err = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, S(16), y, rc.right - S(32), S(40), g_td, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_td_err, WM_SETFONT, (WPARAM)g_small_font, TRUE);
    HWND l3 = CreateWindowExW(0, L"STATIC", L"At a time:", WS_CHILD | WS_VISIBLE, S(16), rc.bottom - S(46), S(80), S(22), g_td, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(l3, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    g_td_par = CreateWindowExW(0, L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, S(100), rc.bottom - S(50), S(70), S(200), g_td, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_td_par, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    for (int k = 1; k <= 6; k++) { wchar_t nb[4]; _snwprintf(nb, 3, L"%d", k); nb[3] = 0; SendMessageW(g_td_par, CB_ADDSTRING, 0, (LPARAM)nb); }
    SendMessageW(g_td_par, CB_SETCURSEL, g_team_par - 1, 0);
    static const wchar_t *labels[2] = { L"Cancel", L"Start the team" };
    static const int ids[2] = { 9, 1 }, widths[2] = { 90, 150 };
    int x = rc.right - S(16);
    for (int k = 1; k >= 0; k--) {
        x -= S(widths[k]);
        HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x, rc.bottom - S(54), S(widths[k]), S(36), g_td, (HMENU)(INT_PTR)ids[k],
                                 GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(b, button_proc, 90 + k, 0);
        x -= S(8);
    }
    g_td_go = 0;
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(g_td, SW_SHOW);
    SetFocus(g_td_edit);
    MSG m;
    while (g_td && GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { g_td_go = 0; DestroyWindow(g_td); break; }
        if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN && (GetKeyState(VK_CONTROL) & 0x8000)) { if (td_try()) { g_td_go = 1; DestroyWindow(g_td); break; } continue; }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    if (!g_td_go) return;
    free(g_team_plan);
    g_team_plan = NULL;
    char m2[300];
    snprintf(m2, sizeof m2, "The agent team started: %d task%s on branch %s, %d at a time. Ctrl+K > Show the agent team", g_team.n, g_team.n == 1 ? "" : "s", g_team.branch, g_team.parallel);
    team_say(m2);
    team_window_open();
    team_pump();
}

/* ---- the planner: a hidden read-only helper writes the plan ---- */

static void team_review_chip(Thread *t) { (void)t; team_review(); }

static void team_plan_done(Thread *sc)
{
    int n = 0;
    char *storage = NULL, **v = log_lines(sc, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    free(g_team_plan);
    g_team_plan = reply && *reply ? reply : xstrdup("## first: The first task\nagent: claude\nafter: -\nWhat to do.\n");
    if (g_team_plan != reply) free(reply);
    Thread *b = thread_by_uid(g_team_base);
    static Team probe;   /* how many tasks it planned (the dialog checks it again) */
    memset(&probe, 0, sizeof probe);
    const char *ag[PROV_COUNT];
    int na = team_agents(ag, b ? b->provider : 0);
    char err[300], m[500];
    if (team_plan_parse(&probe, g_team_plan, ag, na, err, sizeof err)) {
        snprintf(m, sizeof m, "The agent team's plan is ready: %d task%s. Review it, change it if you like, and start it.", probe.n, probe.n == 1 ? "" : "s");
        free(g_team_plan);
        g_team_plan = team_plan_text(&probe);   /* the plan alone, without the planner's words around it */
    }
    else snprintf(m, sizeof m, "The planner's plan needs a look: %s", err);
    team_say(m);
    if (b) offer_set(b, L"Review the team's plan", team_review_chip, NULL);
    sc->scratch_for = -1;
    PostMessageW(g_hwnd, WM_APP + 22, (WPARAM)sc->id, 0);
}

static BOOL cmd_team_when(Thread *t) { return t && t->git_repo && !t->scratch_for && !t->remote_id; }
static const wchar_t *cmd_team_label(Thread *t) { (void)t; return g_team.active ? L"Show the agent team" : L"Agent team: split a goal across agents\x2026"; }
static void cmd_team_run(Thread *t)
{
    if (g_team.active) { team_window_open(); return; }
    wchar_t goal[1000] = L"";
    g_prompt_ok_label = L"Plan it";
    BOOL ok = prompt_text(L"Agent team", L"The goal: an agent plans it as tasks for the agents here (each in its own worktree); you review the plan before anything starts.", goal, 1000);
    g_prompt_ok_label = NULL;
    if (!ok || !goal[0]) return;
    char *g8 = wide_to_utf8(goal);
    snprintf(g_team_goal, sizeof g_team_goal, "%s", g8 ? g8 : "");
    free(g8);
    snprintf(g_team_base, sizeof g_team_base, "%s", t->uid);
    const char *ag[PROV_COUNT];
    int na = team_agents(ag, t->provider);
    char *pr = team_plan_prompt(g_team_goal, ag, na);
    Thread *sc = thread_new(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), t->provider == PROV_CLAUDE || t->provider == PROV_CODEX ? 2 : 0, t->provider);
    if (!sc) { free(pr); return; }
    sc->scratch_for = t->id;
    sc->scratch_done = team_plan_done;
    strcpy(sc->model_sel, t->model_sel);
    send_text(sc, pr, NULL, NULL);
    free(pr);
    wcscpy(g_flash, L"Planning the agent team\x2026");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}
CMD(k_cmd_team, 78, NULL, L"tasks with dependencies, each agent in its own worktree, merged at the end", NULL, cmd_team_label, NULL, cmd_team_when, cmd_team_run)

static BOOL cmd_team_review_when(Thread *t) { (void)t; return !g_team.active && g_team_plan != NULL; }
static void cmd_team_review_run(Thread *t) { (void)t; team_review(); }
CMD(k_cmd_team_review, 79, L"Review the agent team's plan", L"change it, then start it", NULL, NULL, NULL, cmd_team_review_when, cmd_team_review_run)

static BOOL cmd_team_resume_when(Thread *t) { (void)t; return g_team.active && g_team.held; }
static void cmd_team_resume_run(Thread *t) { (void)t; team_resume(&g_team); team_say("The agent team goes on."); team_pump(); team_window_open(); }
CMD(k_cmd_team_resume, 80, L"Resume the agent team", L"the stopped tasks start again", NULL, NULL, NULL, cmd_team_resume_when, cmd_team_resume_run)

/* ---- saved with the settings; back held after a restart ---- */

static void team_settings_save(cJSON *st)
{
    cJSON *o = g_team.active ? team_to_json(&g_team) : NULL;
    if (o) { cJSON_AddStringToObject(o, "asked_in", g_team_base); cJSON_AddItemToObject(st, "agent_team", o); }
    cJSON_AddNumberToObject(st, "agent_team_parallel", g_team_par);
}

static void team_settings_load(const cJSON *st)
{
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(st, "agent_team_parallel");
    if (cJSON_IsNumber(p) && p->valueint >= 1 && p->valueint <= 6) g_team_par = p->valueint;
    const cJSON *o = cJSON_GetObjectItemCaseSensitive(st, "agent_team");
    if (!o || !team_from_json(&g_team, o)) return;
    const char *ai = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "asked_in"));
    snprintf(g_team_base, sizeof g_team_base, "%s", ai ? ai : "");
    if (g_team.active) {
        _snwprintf(g_flash, 119, L"An agent team was interrupted: it's held. Ctrl+K > Resume the agent team");
        g_flash[119] = 0;
        g_flash_tick = GetTickCount();
    }
}
SETTINGS_HOOK(k_sh_team, team_settings_save, team_settings_load)

void team_ui_start(void) { SetTimer(g_hwnd, 0xC3E9, 1000, team_timer); }   /* main_window.c, at start-up: the team moves on its own */
