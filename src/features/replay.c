/* c3code: features/replay.c. Replay an agent's turn step by step: what it read, edited, wrote and ran, with diffs and
 * output (the steps come from work/turn_steps). Play steps through it; Undo puts the files back as before the turn. */
#include "app/c3.h"
static BOOL rp_acc_item(HWND h, int i, AccItem *o);   /* (screen readers; below) */
#include "work/turn_steps.h"

static HWND g_rpwin, g_rp_list, g_rp_view, g_rp_btn[5];
static TurnStep *g_rp;
static int g_rp_n, g_rp_tid, g_rp_playing;
static char g_rp_commit[48];   /* the turn's checkpoint, for Undo */
enum { RP_PREV = 701, RP_NEXT, RP_PLAY, RP_OPEN, RP_UNDO };

static const wchar_t *step_word(int k)
{
    return k == STEP_READ ? L"Read" : k == STEP_EDIT ? L"Edited" : k == STEP_WRITE ? L"Wrote" : k == STEP_COMMAND ? L"Ran" : L"Used";
}

static void rp_show(int i)   /* one step: what, where, the diff / file / command, and what came back */
{
    if (i < 0 || i >= g_rp_n) return;
    const TurnStep *s = &g_rp[i];
    g_output = g_rp_view;
    out_begin();
    SetWindowTextW(g_rp_view, L"");
    SendMessageW(g_rp_view, EM_SETZOOM, g_zoom, 100);
    Style hs = ST_BODY; hs.bold = TRUE;
    char head[600];
    char *w8 = wide_to_utf8(step_word(s->kind));
    char what[300];
    u8_set(what, sizeof what, s->path ? s->path : s->kind == STEP_COMMAND && s->body ? s->body : s->name);
    char *nl = strchr(what, '\n');
    if (nl) *nl = 0;   /* a command: its first line */
    snprintf(head, sizeof head, "Step %d of %d: %s %s\n", i + 1, g_rp_n, w8 ? w8 : "", what);
    free(w8);
    out_para(0, 0, TW(4)); out(head, &hs);
    if (s->path && strcmp(s->name, "")) { out_para(0, 0, TW(8)); out(s->name, &ST_INFO); out("\n", &ST_BODY); }
    if (s->body && *s->body) render_code_block(s->lang ? s->lang : "", s->lang ? strlen(s->lang) : 0, s->body, strlen(s->body), 0);
    if (s->result && *s->result) {
        out_para(0, TW(10), TW(4)); out("What came back\n", &hs);
        size_t L = strlen(s->result);
        if (L > 20000) L = 20000;   /* a long output: its start */
        render_code_block("", 0, s->result, L, 0);
    }
    g_out_at_bottom = FALSE;
    g_out_sel.cpMin = g_out_sel.cpMax = 0;
    out_end();
    SendMessageW(g_rp_view, WM_VSCROLL, SB_TOP, 0);
    EnableWindow(g_rp_btn[0], i > 0);
    EnableWindow(g_rp_btn[1], i < g_rp_n - 1);
    EnableWindow(g_rp_btn[3], s->path != NULL);
}

static int rp_sel(void) { return (int)SendMessageW(g_rp_list, LB_GETCURSEL, 0, 0); }
static void rp_go(int i) { if (i < 0 || i >= g_rp_n) return; SendMessageW(g_rp_list, LB_SETCURSEL, i, 0); rp_show(i); }

static LRESULT CALLBACK rp_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), x = S(12);
        static const int bw[5] = { 100, 90, 80, 110, 130 };
        for (int k = 0; k < 5; k++) { MoveWindow(g_rp_btn[k], x, S(10), S(bw[k]), S(32), TRUE); x += S(bw[k]) + S(8); }
        MoveWindow(g_rp_list, S(12), S(52), S(330), H - S(64), TRUE);
        MoveWindow(g_rp_view, S(354), S(52), W - S(366), H - S(64), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(40); return TRUE;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        if ((int)d->itemID < 0 || (int)d->itemID >= g_rp_n) return FALSE;
        const TurnStep *s = &g_rp[d->itemID];
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        RECT a = d->rcItem;
        a.left += S(12); a.right -= S(8);
        COLORREF kc = s->kind == STEP_EDIT || s->kind == STEP_WRITE ? C_ACCENT : s->kind == STEP_COMMAND ? C_GREEN : C_DIM;
        RECT kr = a; kr.right = kr.left + S(70);
        draw_text(d->hDC, step_word(s->kind), &kr, g_ui_bold, kc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        const char *what = s->path ? s->path : s->body ? s->body : s->name;
        const char *base = s->path ? (strrchr(what, '\\') ? strrchr(what, '\\') + 1 : strrchr(what, '/') ? strrchr(what, '/') + 1 : what) : what;
        char line[200];
        u8_set(line, sizeof line, base);
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        RECT tr = a; tr.left += S(74);
        draw_text(d->hDC, WT(line), &tr, g_ui_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return TRUE;
    }
    case WM_TIMER: {   /* playing: the next step, until the last */
        int i = rp_sel();
        if (i + 1 >= g_rp_n) { KillTimer(h, 1); g_rp_playing = 0; SetWindowTextW(g_rp_btn[2], L"Play"); }
        else rp_go(i + 1);
        return 0;
    }
    case WM_KEYDOWN: break;
    case WM_COMMAND: {
        if ((HWND)lp == g_rp_list && HIWORD(wp) == LBN_SELCHANGE) { rp_show(rp_sel()); return 0; }
        int i = rp_sel();
        switch (LOWORD(wp)) {
        case RP_PREV: rp_go(i - 1); break;
        case RP_NEXT: rp_go(i + 1); break;
        case RP_PLAY:
            g_rp_playing = !g_rp_playing;
            if (g_rp_playing) { if (i + 1 >= g_rp_n) rp_go(0); SetTimer(h, 1, 1600, NULL); SetWindowTextW(g_rp_btn[2], L"Pause"); }
            else { KillTimer(h, 1); SetWindowTextW(g_rp_btn[2], L"Play"); }
            break;
        case RP_OPEN:
            if (i >= 0 && i < g_rp_n && g_rp[i].path) {
                Thread *t = thread_by_id(g_rp_tid);
                wchar_t full[MAX_PATH];
                resolve_path(t, WT(g_rp[i].path), full);
                editor_open(t, full, 0);
            }
            break;
        case RP_UNDO: {
            Thread *t = thread_by_id(g_rp_tid);
            if (t && g_rp_commit[0] && MessageBoxW(h, L"Put the files back as they were before this turn? (You can redo it from the conversation.)",
                                                   APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) == IDOK) undo_to(t, g_rp_commit, FALSE);
            break;
        }
        }
        return 0;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); g_rpwin = NULL; turn_steps_free(g_rp, g_rp_n); g_rp = NULL; g_rp_n = 0; g_rp_playing = 0; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static LRESULT CALLBACK rp_list_keys(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN && (wp == VK_LEFT || wp == VK_RIGHT)) { rp_go(rp_sel() + (wp == VK_RIGHT ? 1 : -1)); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_SPACE) { SendMessageW(g_rpwin, WM_COMMAND, RP_PLAY, 0); return 0; }
    return DefSubclassProc(h, msg, wp, lp);
}

static void replay_open_ex(Thread *t, int at, const char *parent, const char *what);
void replay_open(Thread *t, int at) { replay_open_ex(t, at, NULL, NULL); }   /* the turn containing log line `at` (-1: the last turn) */

void replay_open_sub(Thread *t, int k)   /* one subagent of the last turn */
{
    if (!t || k < 0 || k >= t->nsubs) return;
    replay_open_ex(t, -1, t->subs[k].id, t->subs[k].desc);
}

static void replay_open_ex(Thread *t, int at, const char *parent, const char *what)
{
    if (!t) return;
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    int from, to;
    if (!turn_bounds(v, n, at, &from, &to)) { free(v); free(storage); wcscpy(g_flash, L"No turn to replay in this thread yet"); g_flash_tick = GetTickCount(); return; }
    TurnStep *steps;
    int ns = turn_steps(v, from, to, &steps);
    if (parent) {   /* only the subagent's own steps */
        int m = 0;
        for (int i = 0; i < ns; i++) {
            if (steps[i].parent && !strcmp(steps[i].parent, parent)) { if (m != i) { steps[m] = steps[i]; memset(&steps[i], 0, sizeof steps[i]); } m++; }
            else { free(steps[i].name); free(steps[i].path); free(steps[i].body); free(steps[i].lang); free(steps[i].result); free(steps[i].parent); memset(&steps[i], 0, sizeof steps[i]); }
        }
        ns = m;
    }
    g_rp_commit[0] = 0;
    for (int i = from; i < to && !g_rp_commit[0]; i++) {   /* the turn's checkpoint */
        cJSON *j = cJSON_Parse(v[i]);
        const char *c3 = j ? jstr(j, "c3") : NULL;
        if (c3 && !strcmp(c3, "checkpoint") && jstr(j, "commit")) snprintf(g_rp_commit, sizeof g_rp_commit, "%s", jstr(j, "commit"));
        cJSON_Delete(j);
    }
    free(v);
    free(storage);
    if (!ns) { turn_steps_free(steps, 0); wcscpy(g_flash, L"That turn has no steps to replay: the agent only answered"); g_flash_tick = GetTickCount(); return; }
    if (g_rpwin) DestroyWindow(g_rpwin);
    g_rp = steps;
    g_rp_n = ns;
    g_rp_tid = t->id;
    static BOOL reg;
    if (!reg) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = rp_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3Replay";
        RegisterClassExW(&wc);
        reg = TRUE;
    }
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    wchar_t title[300];
    if (what) _snwprintf(title, 299, L"Replay \x2014 subagent: %ls \x2014 %d step%ls", WT(what), ns, ns == 1 ? L"" : L"s");
    else _snwprintf(title, 299, L"Replay \x2014 %d step%ls \x2014 %ls", ns, ns == 1 ? L"" : L"s", WT(t->title));
    title[299] = 0;
    g_rpwin = CreateWindowExW(0, L"C3Replay", title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(70), pr.top + S(50), S(1100), S(720),
                              g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_rpwin);
    static const wchar_t *labels[5] = { L"\x2190 Previous", L"Next \x2192", L"Play", L"Open the file", L"Undo this turn\x2026" };
    for (int k = 0; k < 5; k++) {
        g_rp_btn[k] = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_rpwin,
                                      (HMENU)(INT_PTR)(RP_PREV + k), GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(g_rp_btn[k], button_proc, 80 + k, 0);
    }
    EnableWindow(g_rp_btn[4], g_rp_commit[0] != 0);
    g_rp_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
                                0, 0, 10, 10, g_rpwin, NULL, GetModuleHandleW(NULL), NULL);
    acc_list(g_rp_list, L"Steps", rp_acc_item);
    dark_control(g_rp_list);
    SetWindowSubclass(g_rp_list, rp_list_keys, 1, 0);
    g_rp_view = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                0, 0, 10, 10, g_rpwin, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_rp_view, EM_SETBKGNDCOLOR, 0, C_BG);
    for (int i = 0; i < ns; i++) SendMessageW(g_rp_list, LB_ADDSTRING, 0, (LPARAM)L"");
    RECT rc;
    GetClientRect(g_rpwin, &rc);
    SendMessageW(g_rpwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
    ShowWindow(g_rpwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_rpwin);
    rp_go(0);
    SetFocus(g_rp_list);
}

/* ---- its command and menu item ---- */

static BOOL cmd_replay_when(Thread *t) { return t && t->has_messages; }
static void cmd_replay_run(Thread *t) { replay_open(t, -1); }
CMD(k_cmd_replay, 57, L"Replay the last turn", L"step by step: what the agent read, edited and ran", NULL, NULL, NULL, cmd_replay_when, cmd_replay_run)

static BOOL mi_replay_when(const MenuCtx *c) { return c->t && c->event >= 0; }
static void mi_replay_run(const MenuCtx *c) { replay_open(c->t, c->event); }
MENU_ITEM(k_mi_replay, MENU_TRANSCRIPT, 40, L"Replay this turn\x2026", NULL, mi_replay_when, NULL, NULL, mi_replay_run)

static BOOL rp_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): a step, and what it touched */
{
    (void)h;
    if (i < 0 || i >= g_rp_n) return FALSE;
    const TurnStep *s = &g_rp[i];
    const char *what = s->path ? s->path : s->body ? s->body : s->name;
    char line[300];
    first_line(what ? what : "", line, sizeof line, 250);
    _snwprintf(o->name, 399, L"%ls: %ls", step_word(s->kind), WT(line));
    return TRUE;
}
