/* c3code: features/race.c. Race agents: one task, several agents, each in its own worktree; compare, merge the winner. */
#include "app/c3.h"
static BOOL race_acc_item(HWND h, int i, AccItem *o);   /* (screen readers; below) */
#include "work/race_core.h"

/* ---------- racing agents on one task ---------- */

#define MAX_RACES 8
typedef struct {
    int tid, provider;
    DWORD start, end;             /* when it started; when its turn ended (0: still going) */
    int files, add, del;          /* the diff against where it started */
    BOOL stats;
} RaceEntry;
typedef struct { int id; char *task; RaceEntry e[PROV_COUNT]; int n; int judge_tid, winner; } Race;   /* winner: the judge's pick (-1: none yet) */
static Race g_races[MAX_RACES];
static int g_nraces, g_race_seq, g_race_shown;   /* g_race_shown: the race in the window */
static HWND g_racewin, g_race_list, g_race_btn[5];
enum { RB_REVIEW = 401, RB_OPEN, RB_PICK, RB_REFRESH, RB_JUDGE };
static void race_judge(Race *R);

static Race *race_by_id(int id) { for (int i = 0; i < g_nraces; i++) if (g_races[i].id == id) return &g_races[i]; return NULL; }

static void race_stats(RaceEntry *e)   /* files changed, lines added and removed, against the branch it started from */
{
    Thread *t = thread_by_id(e->tid);
    if (!t) return;
    DWORD code;
    wchar_t base[100];
    utf8_to_wbuf(t->wt_base[0] ? t->wt_base : "HEAD", base, 100);
    char *o = gitf(WT(t->folder), &code, NULL, L"diff --shortstat %ls", base);
    char *u = gitf(WT(t->folder), &code, NULL, L"ls-files --others --exclude-standard");
    race_stats_parse(o, u, &e->files, &e->add, &e->del);   /* work/race_core: new files count too */
    free(o);
    free(u);
    e->stats = TRUE;
}

static void race_refresh(BOOL stats)
{
    Race *R = race_by_id(g_race_shown);
    if (!R || !g_racewin) return;
    for (int i = 0; i < R->n; i++) {
        Thread *t = thread_by_id(R->e[i].tid);
        BOOL busy = t && (t->session.busy || t->setup_running);
        if (!busy && !R->e[i].end) { R->e[i].end = GetTickCount(); R->e[i].stats = FALSE; }   /* just finished */
        if (stats || (!busy && !R->e[i].stats)) race_stats(&R->e[i]);
    }
    InvalidateRect(g_race_list, NULL, FALSE);
}

static int race_sel(void) { return (int)SendMessageW(g_race_list, LB_GETCURSEL, 0, 0); }

static void race_pick(Race *R, int i)   /* the winner: commit its work, merge it; the others can go */
{
    Thread *w = thread_by_id(R->e[i].tid);
    if (!w) return;
    if (w->session.busy) { MessageBoxW(g_racewin, L"That agent is still working. Pick when it's done.", APP_TITLE, MB_ICONINFORMATION | MB_OK); return; }
    wchar_t q[400];
    _snwprintf(q, 399, L"Use %ls's result? Its changes are committed in its worktree and merged back; then you can discard the other worktrees.",
               k_prov_names[R->e[i].provider]);
    q[399] = 0;
    if (MessageBoxW(g_racewin, q, APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) != IDOK) return;
    DWORD code;
    char *dirty = gitf(WT(w->folder), &code, NULL, L"status --porcelain");
    if (dirty && *dirty) {
        char m8[300];
        race_commit_message(k_prov_names_a[R->e[i].provider], R->task, m8, sizeof m8);   /* work/race_core */
        wchar_t msg[300];
        utf8_to_wbuf(m8, msg, 300);
        free(gitf(WT(w->folder), &code, NULL, L"add -A"));
        free(gitf(WT(w->folder), &code, NULL, L"-c user.name=c3code -c user.email=c3code@localhost commit -q -m \"%ls\"", msg));
    }
    free(dirty);
    worktree_merge(w);
    int others = 0;
    for (int k = 0; k < R->n; k++) if (k != i && thread_by_id(R->e[k].tid)) others++;
    if (others) {
        _snwprintf(q, 399, L"Discard the other %d worktree%ls of this race (their folders and branches)?", others, others == 1 ? L"" : L"s");
        if (MessageBoxW(g_racewin, q, APP_TITLE, MB_ICONQUESTION | MB_YESNO) == IDYES)
            for (int k = 0; k < R->n; k++) { Thread *o = k != i ? thread_by_id(R->e[k].tid) : NULL; if (o) worktree_discard_quiet(o); }
    }
    race_refresh(TRUE);
}

static LRESULT CALLBACK race_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    Race *R = race_by_id(g_race_shown);
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), x = S(12);
        for (int k = 0; k < 5; k++) { int bw = k == 2 || k == 4 ? S(120) : S(100); MoveWindow(g_race_btn[k], x, S(10), bw, S(32), TRUE); x += bw + S(8); }
        MoveWindow(g_race_list, S(12), S(52), W - S(24), H - S(64), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_TIMER: race_refresh(FALSE); return 0;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        if (!R || (int)d->itemID < 0 || (int)d->itemID >= R->n) return FALSE;
        const RaceEntry *e = &R->e[d->itemID];
        Thread *t = thread_by_id(e->tid);
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        RECT r = d->rcItem;
        r.left += S(14);
        RECT nr = r; nr.right = nr.left + S(120);
        wchar_t nm[64];
        _snwprintf(nm, 63, L"%ls%ls", R->winner == (int)d->itemID ? L"\x2605 " : L"", k_prov_names[e->provider]);   /* the judge's pick */
        draw_text(d->hDC, nm, &nr, g_ui_bold, R->winner == (int)d->itemID ? C_ATTENTION : C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        BOOL busy = t && (t->session.busy || t->setup_running);
        const wchar_t *st = !t ? L"discarded" : t->session.approval_id ? L"needs you" : busy ? L"working" : t->offer == 1 ? L"failed" : L"done";
        COLORREF sc = !t ? C_DIM : t->session.approval_id ? C_ATTENTION : busy ? C_ACCENT : t->offer == 1 ? C_ERROR : C_GREEN;
        RECT sr = r; sr.left += S(130); sr.right = sr.left + S(110);
        draw_text(d->hDC, st, &sr, g_ui_font, sc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        wchar_t info[200];
        DWORD ms = (e->end ? e->end : GetTickCount()) - e->start;
        if (e->stats) _snwprintf(info, 199, L"%d file%ls   +%d \x2212%d   \x00B7   %lum %02lus   \x00B7   $%.2f", e->files, e->files == 1 ? L"" : L"s",
                                 e->add, e->del, ms / 60000, (ms / 1000) % 60, t ? t->cost_total : 0.0);
        else _snwprintf(info, 199, L"%lum %02lus   \x00B7   $%.2f", ms / 60000, (ms / 1000) % 60, t ? t->cost_total : 0.0);
        RECT ir = r; ir.left += S(250);
        draw_text(d->hDC, info, &ir, g_ui_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        return TRUE;
    }
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(40); return TRUE;
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_COMMAND: {
        int i = race_sel();
        Thread *t = R && i >= 0 && i < R->n ? thread_by_id(R->e[i].tid) : NULL;
        if ((HWND)lp == g_race_list && HIWORD(wp) == LBN_DBLCLK && t) { thread_select(t); return 0; }
        switch (LOWORD(wp)) {
        case RB_REVIEW: if (t) review_open(t); break;
        case RB_OPEN: if (t) { thread_select(t); SetForegroundWindow(g_hwnd); } break;
        case RB_PICK: if (t) race_pick(R, i); break;
        case RB_REFRESH: race_refresh(TRUE); break;
        case RB_JUDGE: if (R) race_judge(R); break;
        }
        return 0;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); g_racewin = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void race_window(Race *R)
{
    g_race_shown = R->id;
    if (!g_racewin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = race_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.lpszClassName = L"C3Race";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_racewin = CreateWindowExW(0, L"C3Race", L"Race", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(80), pr.top + S(60), S(860), S(420),
                                    g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_racewin);
        static const wchar_t *labels[5] = { L"Review", L"Open thread", L"Pick winner\x2026", L"Refresh", L"Ask a judge" };
        for (int k = 0; k < 5; k++) {
            g_race_btn[k] = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_racewin,
                                            (HMENU)(INT_PTR)(RB_REVIEW + k), GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(g_race_btn[k], button_proc, 40 + k, 0);
        }
        g_race_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
                                      0, 0, 10, 10, g_racewin, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_race_list, L"Attempts", race_acc_item);
        dark_control(g_race_list);
        RECT rc;
        GetClientRect(g_racewin, &rc);
        SendMessageW(g_racewin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
        SetTimer(g_racewin, 1, 2000, NULL);
    }
    wchar_t title[300], *wt = utf8_to_wide(R->task);
    _snwprintf(title, 299, L"Race: %.200ls", wt ? wt : L"");
    title[299] = 0;
    free(wt);
    SetWindowTextW(g_racewin, title);
    SendMessageW(g_race_list, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < R->n; i++) SendMessageW(g_race_list, LB_ADDSTRING, 0, (LPARAM)L"");
    SendMessageW(g_race_list, LB_SETCURSEL, 0, 0);
    ShowWindow(g_racewin, SW_SHOWNORMAL);
    SetForegroundWindow(g_racewin);
    race_refresh(FALSE);
}

void race_new(Thread *base)   /* ask for the task and the agents, then start one worktree thread per agent */
{
    if (!base || !base->git_repo) return;
    wchar_t task[2000] = L"";
    g_prompt_ok_label = L"Choose agents";
    BOOL ok = prompt_text(L"Race agents on a task", L"Each agent gets the same task in its own worktree; then you compare and keep the best.", task, 2000);
    g_prompt_ok_label = NULL;
    if (!ok || !task[0]) return;
    static BOOL pick[PROV_COUNT] = { TRUE, TRUE };   /* remembered between races */
    for (;;) {   /* tick the agents */
        HMENU m = CreatePopupMenu();
        for (int p = 0; p < PROV_COUNT; p++) AppendMenuW(m, MF_STRING | (pick[p] ? MF_CHECKED : 0), 10 + p, k_prov_names[p]);
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        int n = 0;
        for (int p = 0; p < PROV_COUNT; p++) n += pick[p];
        AppendMenuW(m, MF_STRING | (n >= 2 ? 0 : MF_GRAYED), 1, L"Start the race");
        AppendMenuW(m, MF_STRING, 2, L"Cancel");
        POINT pt;
        GetCursorPos(&pt);
        int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
        DestroyMenu(m);
        if (cmd == 1) break;
        if (cmd >= 10 && cmd < 10 + PROV_COUNT) { pick[cmd - 10] = !pick[cmd - 10]; continue; }
        return;
    }
    if (g_nraces == MAX_RACES) { free(g_races[0].task); memmove(g_races, g_races + 1, sizeof g_races[0] * (MAX_RACES - 1)); g_nraces--; }
    Race *R = &g_races[g_nraces++];
    memset(R, 0, sizeof *R);
    R->id = ++g_race_seq;
    R->winner = -1;   /* no judge's pick yet */
    R->task = wide_to_utf8(task);
    const wchar_t *root = base->wt_main[0] ? WT(base->wt_main) : WT(base->folder);
    wchar_t rootc[MAX_PATH];
    wcsncpy(rootc, root, MAX_PATH - 1);
    rootc[MAX_PATH - 1] = 0;
    for (int p = 0; p < PROV_COUNT; p++) {
        if (!pick[p]) continue;
        wchar_t name[80];
        _snwprintf(name, 79, L"race %d %ls", R->id, k_prov_names[p]);
        Thread *t = worktree_thread(rootc, p, name, FALSE);
        if (!t) continue;
        t->race_id = R->id;
        RaceEntry *e = &R->e[R->n++];
        e->tid = t->id;
        e->provider = p;
        e->start = GetTickCount();
        send_text(t, R->task, NULL, NULL);
        snprintf(t->title, sizeof t->title, "Race %d (%s): %.120s", R->id, k_prov_names_a[p], R->task);   /* after: sending names the thread */
        t->named = TRUE;
    }
    save_index();
    invalidate_chrome();
    if (R->n) race_window(R);
}

/* ---- its command and menu item ---- */

static BOOL cmd_race_when(Thread *t) { return t && t->git_repo; }
static void cmd_race_run(Thread *t) { race_new(t); }
CMD(k_cmd_race, 22, L"Race agents on a task\x2026", L"the same task in several agents' worktrees; keep the best", NULL, NULL, NULL, cmd_race_when, cmd_race_run)

static BOOL mi_race_git(const MenuCtx *c) { return c->t && c->t->git_repo; }
static void mi_race_run(const MenuCtx *c) { race_new(c->t); }
MENU_ITEM(k_mi_race, MENU_PROJECT, 15, L"Race agents on a task\x2026", NULL, NULL, mi_race_git, NULL, mi_race_run)

/* ---------- a judge: a reviewer agent compares the attempts and recommends one (the pick stays yours) ---------- */

static void race_judge_done(Thread *sc)
{
    Race *R = NULL;
    for (int i = 0; i < g_nraces && !R; i++) if (g_races[i].judge_tid == sc->id) R = &g_races[i];
    int n = 0;
    char *storage = NULL, **v = log_lines(sc, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    sc->scratch_for = -1;   /* the helper goes away */
    PostMessageW(g_hwnd, WM_APP + 22, (WPARAM)sc->id, 0);
    if (!R) { free(reply); return; }
    R->judge_tid = 0;
    const char *why = "";
    int pick = race_parse_winner(reply, R->n, &why);   /* work/race_core: the first "WINNER: n" line */
    Thread *first = R->n ? thread_by_id(R->e[0].tid) : NULL;
    if (pick < 0 || pick >= R->n) {
        if (first) log_c3(first, "info", "Race judge: no clear pick (its reply didn't name a winner). Compare them yourself in the Race window.");
    } else {
        R->winner = pick;
        char m[2400];
        snprintf(m, sizeof m, "Race judge picks #%d (%s). %.2000s\nThe pick is yours: Race window > Pick winner.", pick + 1, k_prov_names_a[R->e[pick].provider], why);
        for (int i = 0; i < R->n; i++) { Thread *t = thread_by_id(R->e[i].tid); if (t) log_c3(t, "info", m); }
        if (g_racewin && g_race_list) { SendMessageW(g_race_list, LB_SETCURSEL, (WPARAM)pick, 0); InvalidateRect(g_race_list, NULL, FALSE); }
    }
    _snwprintf(g_flash, 119, pick >= 0 && pick < R->n ? L"The race judge picks #%d" : L"The race judge made no clear pick", pick + 1);
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    free(reply);
}

static void race_judge(Race *R)
{
    if (R->judge_tid) { wcscpy(g_flash, L"The judge is still reading the attempts"); g_flash_tick = GetTickCount(); return; }
    RaceAttempt at[PROV_COUNT] = { { 0 } };   /* each attempt's diff and new files, for the judge (work/race_core's prompt) */
    char *keep[2 * PROV_COUNT] = { 0 };
    Thread *base = NULL;
    int prov = -1;
    for (int i = 0; i < R->n; i++) {
        Thread *t = thread_by_id(R->e[i].tid);
        at[i] = (RaceAttempt){ k_prov_names_a[R->e[i].provider], NULL, NULL, !t };
        if (!t) continue;
        if (!base) base = t;
        if (prov < 0 || R->e[i].provider == PROV_CLAUDE) prov = R->e[i].provider;   /* Claude reads it, if it raced */
        DWORD code;
        wchar_t wb[100];
        utf8_to_wbuf(t->wt_base[0] ? t->wt_base : "HEAD", wb, 100);
        at[i].diff = keep[2 * i] = gitf(WT(t->folder), &code, NULL, L"diff %ls --no-color", wb);
        at[i].untracked = keep[2 * i + 1] = gitf(WT(t->folder), &code, NULL, L"ls-files --others --exclude-standard");
    }
    char *pr = race_judge_prompt(R->task, at, R->n);
    for (int i = 0; i < 2 * R->n; i++) free(keep[i]);
    if (!base) { free(pr); return; }
    Thread *sc = thread_new(WT(base->folder), prov == PROV_CLAUDE || prov == PROV_CODEX ? 2 : 0, prov);   /* read-only */
    if (!sc) { free(pr); return; }
    sc->scratch_for = base->id;
    sc->scratch_done = race_judge_done;
    const char *dm = route_model(sc->provider, ROLE_DEEP);
    if (dm) snprintf(sc->model_sel, sizeof sc->model_sel, "%s", dm);
    R->judge_tid = sc->id;
    R->winner = -1;
    send_text(sc, pr, NULL, NULL);
    free(pr);
    wcscpy(g_flash, L"A judge is comparing the attempts\x2026");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}

static BOOL cmd_judge_when(Thread *t) { (void)t; return g_nraces > 0 && g_races[g_nraces - 1].n > 1; }
static void cmd_judge_run(Thread *t) { (void)t; if (g_nraces) race_judge(&g_races[g_nraces - 1]); }
CMD(k_cmd_race_judge, 46, L"Ask a judge about the latest race", L"a reviewer agent compares the attempts and recommends one; the pick stays yours", NULL, NULL, NULL, cmd_judge_when, cmd_judge_run)

static BOOL race_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): an attempt, where it stands */
{
    (void)h;
    Race *R = race_by_id(g_race_shown);
    if (!R || i < 0 || i >= R->n) return FALSE;
    const RaceEntry *e = &R->e[i];
    Thread *t = thread_by_id(e->tid);
    BOOL busy = t && (t->session.busy || t->setup_running);
    _snwprintf(o->name, 399, L"%ls: %ls%ls", k_prov_names[e->provider], !t ? L"discarded" : t->session.approval_id ? L"needs you" : busy ? L"working" : t->offer == 1 ? L"failed" : L"done",
               R->winner == i ? L"; the judge's pick" : L"");
    DWORD ms = (e->end ? e->end : GetTickCount()) - e->start;
    if (e->stats) _snwprintf(o->desc, 399, L"%d file%ls, %d added, %d removed; %lum %02lus; $%.2f", e->files, e->files == 1 ? L"" : L"s", e->add, e->del, ms / 60000, (ms / 1000) % 60, t ? t->cost_total : 0.0);
    else _snwprintf(o->desc, 399, L"%lum %02lus; $%.2f", ms / 60000, (ms / 1000) % 60, t ? t->cost_total : 0.0);
    return TRUE;
}
