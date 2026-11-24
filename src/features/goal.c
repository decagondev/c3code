/* c3code: features/goal.c. Goals (roadmap 19a): a long-running objective (hours or days), worked on as a loop
 * (work/loops.c, kind LK_GOAL) in its own worktree. Each turn's PROGRESS and MILESTONE lines go into the goal's journal
 * (work/goal_core), which every prompt carries, so each turn can start in a fresh session; after each turn the project's
 * definition of done runs (.c3code/done.json), a checkpoint is committed when something changed, and the milestone
 * report (Markdown, in the data folder's goals) is written again. Caps: a budget, a time, a number of turns. A goal that
 * was running goes on by itself after a restart. Go back to a checkpoint; open the report. */
#include "app/c3.h"
#include "work/goal_core.h"
#include "work/loop_core.h"

static Loop *goal_of(Thread *t) { Loop *L = t && t->loop_id ? loop_by_id(t->loop_id) : NULL; return L && L->kind == LK_GOAL && L->goal ? L : NULL; }

static const char *goal_state_word(const Loop *L)
{
    switch (L->state) {
    case LS_DONE: return "done";
    case LS_PAUSED: return "paused";
    case LS_STUCK: return "stuck";
    case LS_LIMIT: return "stopped at a cap";
    case LS_STOPPED: return "stopped";
    case LS_FAILED: return "failed";
    default: return "working";
    }
}

static void goal_write_report(Loop *L)
{
    if (!L->goal || !L->report[0]) return;
    Thread *t = thread_by_id(L->tid);
    double spent = t ? t->cost_total - L->cost_at_start : 0;
    int mins = (int)((GetTickCount() - L->started) / 60000);
    char *md = goal_report((GoalCore *)L->goal, L->name, goal_state_word(L), L->iter, mins, L->max_minutes, spent, L->max_cost);
    char *p8 = wide_to_utf8(L->report);
    if (p8 && md) pl_write_file(p8, md, strlen(md));
    free(p8);
    free(md);
}

static void goal_after_checks(Loop *L, Thread *t, LoopCheck *c)
{
    GoalCore *g = L->goal;
    goal_checks(g, c->total > 0 ? c->passed : 0, c->total, c->summary);
    char m[600];
    if (c->total > 0) { snprintf(m, sizeof m, "Definition of done: %d of %d pass (%s)", c->passed, c->total, c->summary); log_c3(t, c->passed == c->total ? "info" : "error", m); }
    char *f8 = wide_to_utf8(L->folder);
    int made = f8 ? goal_checkpoint(g, f8, L->iter) : -1;
    free(f8);
    if (made == 1) { snprintf(m, sizeof m, "Checkpoint %d: %s (turn %d)", g->ncp, g->cp[g->ncp - 1].sha, L->iter); log_c3(t, "info", m); }
    else if (made < 0) log_c3(t, "error", "The checkpoint couldn't be committed (git): the goal goes on without it.");
    goal_write_report(L);
}

static void goal_tick_start(void) { for (int i = 0; i < MAX_LOOPS; i++) if (g_loops[i].used && g_loops[i].kind == LK_GOAL && loop_active(&g_loops[i])) { SetTimer(g_hwnd, TIMER_LOOP, 1000, NULL); return; } }
void goal_ui_start(void) { goal_tick_start(); }
__attribute__((constructor)) static void goal_ctor(void) { g_goal_after_checks = goal_after_checks; g_goal_write_report = goal_write_report; }   /* work/loops.c calls them */

/* ---- the Goal dialog ---- */

static HWND g_gd, g_gd_obj, g_gd_done, g_gd_budget, g_gd_hours, g_gd_turns, g_gd_name, g_gd_err;
static int g_gd_go;

static HWND gd_label(const wchar_t *text, int x, int y, int w)
{
    HWND h = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE, x, y, w, S(20), g_gd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)g_small_font, TRUE);
    return h;
}
static HWND gd_edit(int x, int y, int w, int h, BOOL multi, const wchar_t *text)
{
    HWND e = CreateWindowExW(0, L"EDIT", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | (multi ? WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN : ES_AUTOHSCROLL),
                             x, y, w, h, g_gd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(e, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    return e;
}

static LRESULT CALLBACK gd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_panel); return 1; }
    case WM_CTLCOLOREDIT: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_CTLCOLORSTATIC: SetTextColor((HDC)wp, (HWND)lp == g_gd_err ? RGB(0xE0, 0x6C, 0x6C) : C_TEXT); SetBkColor((HDC)wp, C_PANEL); return (LRESULT)g_br_panel;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == 1) {
            if (GetWindowTextLengthW(g_gd_obj) == 0) { SetWindowTextW(g_gd_err, L"Say what the goal is."); return 0; }
            g_gd_go = 1;
            ShowWindow(h, SW_HIDE);
            PostMessageW(h, WM_CLOSE, 0, 0);
        } else if (LOWORD(wp) == 9) { g_gd_go = 0; PostMessageW(h, WM_CLOSE, 0, 0); }
        return 0;
    case WM_CLOSE: return 0;   /* read, then destroyed, by goal_dialog */
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static wchar_t *gd_text(HWND e) { int n = GetWindowTextLengthW(e); wchar_t *w = malloc(((size_t)n + 1) * sizeof(wchar_t)); GetWindowTextW(e, w, n + 1); return w; }

static void goal_dialog(Thread *base)
{
    static BOOL reg;
    if (!reg) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = gd_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3GoalDlg";
        RegisterClassExW(&wc);
        reg = TRUE;
    }
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int w = S(700), hgt = S(560);
    g_gd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C3GoalDlg", L"Work toward a goal", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                           pr.left + (pr.right - pr.left - w) / 2, pr.top + S(50), w, hgt, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_gd);
    RECT rc;
    GetClientRect(g_gd, &rc);
    int x = S(16), y = S(12), cw = rc.right - S(32);
    gd_label(L"Its name", x, y, cw);
    y += S(20);
    g_gd_name = gd_edit(x, y, cw, S(26), FALSE, L"");
    y += S(36);
    gd_label(L"The goal: what it's for, in as much detail as it needs (it may take hours, or days)", x, y, cw);
    y += S(20);
    g_gd_obj = gd_edit(x, y, cw, S(150), TRUE, L"");
    y += S(160);
    gd_label(L"Done when (your words, besides the project's checks in .c3code/done.json)", x, y, cw);
    y += S(20);
    g_gd_done = gd_edit(x, y, cw, S(26), FALSE, L"");
    y += S(38);
    gd_label(L"Budget ($)", x, y, S(150));
    gd_label(L"At most (hours)", x + S(220), y, S(150));
    gd_label(L"At most (turns)", x + S(440), y, S(150));
    y += S(20);
    g_gd_budget = gd_edit(x, y, S(100), S(26), FALSE, L"10");
    g_gd_hours = gd_edit(x + S(220), y, S(100), S(26), FALSE, L"8");
    g_gd_turns = gd_edit(x + S(440), y, S(100), S(26), FALSE, L"100");
    y += S(40);
    HWND info = gd_label(base->git_repo ? L"It runs in its own worktree, a fresh session each turn; a checkpoint is committed after each turn that changes something."
                                        : L"A goal needs a git repository: it runs in its own worktree, with a checkpoint after each turn.", x, y, cw);
    (void)info;
    g_gd_err = gd_label(L"", x, rc.bottom - S(84), cw);
    static const wchar_t *labels[2] = { L"Cancel", L"Start the goal" };
    static const int ids[2] = { 9, 1 }, widths[2] = { 90, 140 };
    int bx = rc.right - S(16);
    for (int k = 1; k >= 0; k--) {
        bx -= S(widths[k]);
        HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | (k == 1 && !base->git_repo ? WS_DISABLED : 0), bx, rc.bottom - S(52),
                                 S(widths[k]), S(36), g_gd, (HMENU)(INT_PTR)ids[k], GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(b, button_proc, 70 + k, 0);
        bx -= S(8);
    }
    g_gd_go = -1;
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(g_gd, SW_SHOW);
    SetFocus(g_gd_name);
    MSG m;
    while (g_gd_go < 0 && GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { g_gd_go = 0; break; }
        if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN && (GetKeyState(VK_CONTROL) & 0x8000)) { SendMessageW(g_gd, WM_COMMAND, 1, 0); continue; }
        if (m.message == WM_KEYDOWN && m.wParam == VK_TAB) { HWND nx = GetNextDlgTabItem(g_gd, GetFocus(), GetKeyState(VK_SHIFT) < 0); if (nx) SetFocus(nx); continue; }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    if (g_gd_go == 1 && base->git_repo) {
        wchar_t *wname = gd_text(g_gd_name), *wobj = gd_text(g_gd_obj), *wdone = gd_text(g_gd_done), *wb = gd_text(g_gd_budget), *wh = gd_text(g_gd_hours), *wt = gd_text(g_gd_turns);
        char *obj = wide_to_utf8(wobj), *done = wide_to_utf8(wdone);
        double budget = _wtof(wb), hours = _wtof(wh);
        int turns = _wtoi(wt);
        if (!wname[0]) { _snwprintf(wname, 1, L""); }
        wchar_t nm[96];
        if (wname[0]) _snwprintf(nm, 95, L"%ls", wname);
        else _snwprintf(nm, 95, L"%.40ls", wobj);
        nm[95] = 0;
        for (wchar_t *q = nm; *q; q++) if (*q == L'\r' || *q == L'\n') *q = L' ';
        Loop *L = loop_start(LK_GOAL, base->wt_main[0] ? WT(base->wt_main) : WT(base->folder), base->provider, obj, "the definition of done",
                             turns > 0 ? turns : 100, 4, TRUE, TRUE, nm);
        if (L) {
            GoalCore *g = calloc(1, sizeof *g);
            goal_init(g, obj, done);
            L->goal = g;
            snprintf(L->marker, sizeof L->marker, "%s", k_goal_marker);
            L->max_cost = budget > 0 ? budget : 0;
            L->max_minutes = hours > 0 ? (int)(hours * 60) : 0;
            wchar_t dir[MAX_PATH];
            _snwprintf(dir, MAX_PATH - 1, L"%ls\\goals", g_data_dir);
            dir[MAX_PATH - 1] = 0;
            CreateDirectoryW(dir, NULL);
            _snwprintf(L->report, MAX_PATH - 1, L"%ls\\goal-%d-%lu.md", dir, L->id, (unsigned long)time(NULL));
            L->report[MAX_PATH - 1] = 0;
            goal_write_report(L);
            save_index();
        }
        free(obj); free(done);
        free(wname); free(wobj); free(wdone); free(wb); free(wh); free(wt);
    }
    DestroyWindow(g_gd);
    g_gd = NULL;
}

/* ---- its commands ---- */

static BOOL cmd_goal_when(Thread *t) { return t && !t->scratch_for && !t->remote_id; }
static void cmd_goal_run(Thread *t) { goal_dialog(t); }
CMD(k_cmd_goal, 81, L"Work toward a goal\x2026", L"hours or days: turn after turn against the definition of done, with a budget, checkpoints and a report", NULL, NULL, NULL, cmd_goal_when, cmd_goal_run)

static BOOL cmd_goal_report_when(Thread *t) { return goal_of(t) != NULL; }
static void cmd_goal_report_run(Thread *t)
{
    Loop *L = goal_of(t);
    goal_write_report(L);
    char *p8 = wide_to_utf8(L->report), m[MAX_PATH * 3 + 60];
    snprintf(m, sizeof m, "The goal's report: %s", p8 ? p8 : "");
    log_c3(t, "info", m);
    free(p8);
    if (!getenv("C3CODE_NO_OPEN")) ShellExecuteW(g_hwnd, L"open", L->report, NULL, NULL, SW_SHOWNORMAL);
    thread_render_all(t);
}
CMD(k_cmd_goal_report, 82, L"Goal: open its report", L"where it stands: milestones, checkpoints, the checks, the journal", NULL, NULL, NULL, cmd_goal_report_when, cmd_goal_report_run)

static BOOL cmd_goal_back_when(Thread *t) { Loop *L = goal_of(t); return L && !loop_active(L) && ((GoalCore *)L->goal)->ncp > 0; }
static void cmd_goal_back_run(Thread *t)
{
    Loop *L = goal_of(t);
    GoalCore *g = L->goal;
    wchar_t num[16], q[300];
    _snwprintf(num, 15, L"%d", g->ncp);
    num[15] = 0;
    _snwprintf(q, 299, L"Which checkpoint (1 to %d)? The worktree goes back to it; what came after is dropped. The report lists them.", g->ncp);
    q[299] = 0;
    g_prompt_ok_label = L"Go back";
    BOOL ok = prompt_text(L"Back to a goal checkpoint", q, num, 16);
    g_prompt_ok_label = NULL;
    if (!ok) return;
    int k = _wtoi(num) - 1;
    char *f8 = wide_to_utf8(L->folder), err[300], m[400];
    if (f8 && goal_rollback(g, f8, k, err, sizeof err)) {
        snprintf(m, sizeof m, "Back at checkpoint %d (%s, turn %d). Resume the goal to go on from there.", k + 1, g->cp[k].sha, g->cp[k].iter);
        log_c3(t, "info", m);
        goal_write_report(L);
        save_index();
    } else log_c3(t, "error", err);
    free(f8);
    thread_render_all(t);
}
CMD(k_cmd_goal_back, 83, L"Goal: back to a checkpoint\x2026", L"the goal's worktree as it was after that turn (pause the goal first)", NULL, NULL, NULL, cmd_goal_back_when, cmd_goal_back_run)
