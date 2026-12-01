#include "app/c3.h"
#include "work/focus.h"

/* this file's own functions */
static void inbox_refresh(void);
static void inbox_act(int which);
static LRESULT CALLBACK inbox_list_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
static LRESULT CALLBACK inbox_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static void cmd_inbox_run(Thread *t);

/* c3code: ui/inbox.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- the approval inbox: every pending approval and question, in one place ---------- */

static HWND g_inbox, g_inbox_list;
static int g_inbox_ids[MAX_THREADS], g_inbox_kind[MAX_THREADS], g_inbox_n;
static char g_inbox_reason[MAX_THREADS][120];

static void inbox_refresh(void)
{
    if (!g_inbox_list) return;
    int sel = (int)SendMessageW(g_inbox_list, LB_GETCURSEL, 0, 0), keep = sel >= 0 && sel < g_inbox_n ? g_inbox_ids[sel] : 0;
    g_inbox_n = 0;   /* everything that needs you, most pressing first (work/focus) */
    static FocusThread ft[MAX_THREADS];
    static FocusItem fi[MAX_THREADS];
    int nf = 0;
    for (int i = 0; i < g_nthreads && nf < MAX_THREADS; i++) {
        Thread *t = g_threads[i];
        if (t->scratch_for || t->archived) continue;
        ft[nf++] = (FocusThread){ t->id, t->title, t->session.approval_id && !t->session.q_kind, (t->session.approval_id && t->session.q_kind) || t->tn.ask.id,   /* (a question: Cursor's, an MCP server's, Claude's) */
                                  strstr(t->test_summary, "\xE2\x9C\x97") || strstr(t->test_summary, "failing"), strstr(t->ci_summary, "failing") != NULL,
                                  t->offer == 1 && !t->session.busy, t->unread && !t->session.busy, t->updated, t->session_lost, t->bg_failed, t->mcp_trouble > 0 };
    }
    int n = focus_items(ft, nf, fi, MAX_THREADS - 1), top = 0;
    wchar_t notice[400];
    if (agent_health_notice(notice, 400) >= AH_SOON) { g_inbox_ids[0] = 0; g_inbox_kind[0] = -1; g_inbox_reason[0][0] = 0; top = 1; }   /* the agent's sign-in (roadmap 32): no thread's, first */
    if (agent_limits_notice(notice, 400, NULL)) { g_inbox_ids[top] = 0; g_inbox_kind[top] = -2; g_inbox_reason[top][0] = 0; top++; }   /* a usage limit reached (roadmap 42a): no thread's, first */
    for (int i = 0; i < n; i++) { g_inbox_ids[top + i] = fi[i].id; g_inbox_kind[top + i] = fi[i].kind; snprintf(g_inbox_reason[top + i], sizeof g_inbox_reason[top + i], "%s", fi[i].reason); }
    n += top;
    g_inbox_n = n;
    if ((int)SendMessageW(g_inbox_list, LB_GETCOUNT, 0, 0) != g_inbox_n) {
        SendMessageW(g_inbox_list, LB_RESETCONTENT, 0, 0);
        for (int i = 0; i < g_inbox_n; i++) SendMessageW(g_inbox_list, LB_ADDSTRING, 0, (LPARAM)L"");
    }
    int ns = 0;
    for (int i = 0; i < g_inbox_n; i++) if (g_inbox_ids[i] == keep) ns = i;
    if (g_inbox_n) SendMessageW(g_inbox_list, LB_SETCURSEL, ns, 0);
    InvalidateRect(g_inbox_list, NULL, FALSE);
    wchar_t title[80];
    _snwprintf(title, 79, g_inbox_n ? L"Everything that needs you \x2014 %d" : L"Everything that needs you \x2014 nothing right now", g_inbox_n);
    title[79] = 0;
    SetWindowTextW(g_inbox, title);
}

static void inbox_act(int which)   /* 0 allow, 1 always, 2 deny, 3 open, 4 allow everywhere it matches + remember */
{
    int i = (int)SendMessageW(g_inbox_list, LB_GETCURSEL, 0, 0);
    if (i >= 0 && i < g_inbox_n && g_inbox_kind[i] == -1) {   /* the sign-in: signs in, from c3code (roadmap 52a) */
        if (which == 0 || which == 3) {
            SetWindowTextW(g_inbox, L"Everything that needs you \x2014 signing in to Claude Code in your browser");
            agent_signin(PROV_CLAUDE);
        }
        return;
    }
    if (i >= 0 && i < g_inbox_n && g_inbox_kind[i] == -2) { MessageBeep(MB_OK); return; }   /* a limit: nothing to do but wait for it */
    Thread *t = i >= 0 && i < g_inbox_n ? thread_by_id(g_inbox_ids[i]) : NULL;
    if (!t) return;
    if (which == 3 || !t->session.approval_id) {   /* open it (not an approval: allow and deny don't apply) */
        if (which == 3 || which == 0) { tab_open(t); thread_select(t); SetForegroundWindow(g_hwnd); if (!t->session.approval_id) mcp_ask_front(t); }   /* (a question: its window, in front: roadmap 39a) */
        return;
    }
    if (which == 4) {
        if (t->session.approval_file || t->session.q_kind || !t->session.approval_text || (t->tn.appr.id && t->tn.appr.mcp)) {   /* only commands become rules (not an MCP tool's run: roadmap 79) */
            MessageBeep(MB_OK);
            SetWindowTextW(g_inbox, L"Approval inbox \x2014 only commands can be remembered (file edits and questions always ask)");
            return;
        }
        char rule[120];
        allow_rule_for(t->session.approval_text, rule, sizeof rule);
        allow_add(t, rule);
        for (int k = 0; k < g_nthreads; k++) {   /* the same command waiting elsewhere in this project goes too */
            Thread *o = g_threads[k];
            if (o != t && o->session.approval_id && !o->session.approval_file && !o->session.q_kind) allow_auto(o);
        }
        which = 0;
    }
    if (t->session.q_kind && which == 1 && !IsWindowVisible(g_appr_always)) return;
    int answered = t->id;
    approval_answer(t, which);
    inbox_refresh();
    for (int k = 0; k < g_inbox_n; k++)   /* on to the next thread's request (this one may have asked again already) */
        if (g_inbox_ids[k] != answered) { SendMessageW(g_inbox_list, LB_SETCURSEL, k, 0); break; }
    SetForegroundWindow(g_inbox);   /* answering moves focus to the main window; stay here for the next one */
    SetFocus(g_inbox_list);
}

static BOOL ask_row(const Thread *t, wchar_t *head, size_t hcap, wchar_t *detail, size_t dcap)   /* a question's row (roadmap 39a): who asks, and what */
{
    if (t->session.approval_id || !t->tn.ask.id) return FALSE;
    if (t->tn.ask.claude || t->tn.ask.codex_own) _snwprintf(head, hcap - 1, L"%ls  \x00B7  %ls  \x00B7  %hs asks you", k_prov_names[t->provider], WT(t->title), t->tn.ask.codex_own ? "Codex" : "Claude");
    else _snwprintf(head, hcap - 1, L"%ls  \x00B7  %ls  \x00B7  an MCP server (%hs) asks you", k_prov_names[t->provider], WT(t->title), t->tn.ask.server);
    head[hcap - 1] = 0;
    char l1[400];
    first_line(t->tn.ask.message ? t->tn.ask.message : "", l1, sizeof l1, 300);
    _snwprintf(detail, dcap - 1, L"%ls", WT(l1));
    detail[dcap - 1] = 0;
    return TRUE;
}

static BOOL inbox_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): who needs you, and for what */
{
    (void)h;
    if (i >= 0 && i < g_inbox_n && g_inbox_kind[i] == -1) {
        agent_health_notice(o->name, 400);
        wcscpy(o->desc, L"Enter signs in to Claude Code, in your browser");
        return TRUE;
    }
    if (i >= 0 && i < g_inbox_n && g_inbox_kind[i] == -2) {
        int p = 0;
        agent_limits_notice(o->name, 400, &p);
        _snwprintf(o->desc, 399, L"Nothing to answer: %ls's work waits until then", k_prov_names[p]);
        o->desc[399] = 0;
        return TRUE;
    }
    Thread *t = i >= 0 && i < g_inbox_n ? thread_by_id(g_inbox_ids[i]) : NULL;
    if (!t) return FALSE;
    int kind = g_inbox_kind[i];
    wchar_t ah[300], ad[400];
    if (kind == FI_QUESTION && ask_row(t, ah, 300, ad, 400)) {
        _snwprintf(o->name, 399, L"%ls", ah);
        _snwprintf(o->desc, 399, L"%ls; Enter opens it; in %ls", ad, WT(t->folder));
    } else if ((kind == FI_APPROVAL || kind == FI_QUESTION) && t->session.approval_id) {
        _snwprintf(o->name, 399, L"%ls: %ls %ls", WT(t->title), k_prov_names[t->provider],
                   t->session.q_kind ? L"asks a question" : t->tn.appr.plan ? L"has a plan for you to approve" : t->session.approval_file ? L"wants to edit a file" : L"wants to run a command");
        char l1[400];
        first_line(t->session.approval_text ? t->session.approval_text : "", l1, sizeof l1, 300);
        _snwprintf(o->desc, 399, L"%ls; in %ls", WT(l1), WT(t->folder));
    } else {
        _snwprintf(o->name, 399, L"%ls: %ls", WT(t->title), WT(g_inbox_reason[i]));
        const char *detail = kind == FI_NOT_DONE ? t->test_summary : kind == FI_CI_FAILING ? t->ci_summary : "Enter opens it";
        _snwprintf(o->desc, 399, L"%ls; %ls; in %ls", k_prov_names[t->provider], WT(detail), WT(t->folder));
    }
    return TRUE;
}

static LRESULT CALLBACK inbox_list_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN) {
        int which = wp == 'A' ? 0 : wp == 'Y' ? 1 : wp == 'D' ? 2 : wp == VK_RETURN ? 3 : wp == 'R' ? 4 : -1;
        if (which >= 0) { inbox_act(which); return 0; }
        if (wp == VK_ESCAPE) { DestroyWindow(g_inbox); return 0; }
    }
    if (msg == WM_LBUTTONDBLCLK) { inbox_act(3); return 0; }
    return DefSubclassProc(h, msg, wp, lp);
}

static LRESULT CALLBACK inbox_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int x = S(12);
        static const int widths[5] = { 100, 110, 90, 260, 110 };
        for (int k = 0; k < 5; k++) { MoveWindow(GetDlgItem(h, 1 + k), x, S(10), S(widths[k]), S(32), TRUE); x += S(widths[k]) + S(8); }
        MoveWindow(g_inbox_list, S(12), S(52), LOWORD(lp) - S(24), HIWORD(lp) - S(64), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(70); return TRUE;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        if ((int)d->itemID >= 0 && (int)d->itemID < g_inbox_n && g_inbox_kind[d->itemID] == -1) {   /* the sign-in */
            wchar_t m[400];
            agent_health_notice(m, 400);
            RECT hr = { d->rcItem.left + S(14), d->rcItem.top + S(6), d->rcItem.right - S(12), d->rcItem.top + S(28) };
            draw_text(d->hDC, L"Claude Code  \x00B7  its sign-in  \x00B7  Enter signs in", &hr, g_ui_bold, C_ATTENTION, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            wchar_t *when = wcsstr(m, L". It");   /* what to do, then (below) when it ends */
            if (when) when[1] = 0;
            RECT br = { d->rcItem.left + S(14), d->rcItem.top + S(30), d->rcItem.right - S(12), d->rcItem.top + S(50) };
            draw_text(d->hDC, m, &br, g_ui_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            RECT sr = { d->rcItem.left + S(14), d->rcItem.top + S(50), d->rcItem.right - S(12), d->rcItem.bottom - S(4) };
            if (when) draw_text(d->hDC, when + 2, &sr, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            return TRUE;
        }
        if ((int)d->itemID >= 0 && (int)d->itemID < g_inbox_n && g_inbox_kind[d->itemID] == -2) {   /* a usage limit reached (roadmap 42a) */
            wchar_t m[400], head[120];
            int p = 0;
            agent_limits_notice(m, 400, &p);
            _snwprintf(head, 119, L"%ls  \x00B7  its usage limit", k_prov_names[p]);
            head[119] = 0;
            RECT hr = { d->rcItem.left + S(14), d->rcItem.top + S(6), d->rcItem.right - S(12), d->rcItem.top + S(28) };
            draw_text(d->hDC, head, &hr, g_ui_bold, C_ATTENTION, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            wchar_t *when = wcsstr(m, L". It");   /* what happened, then (below) when it resets */
            if (when) when[1] = 0;
            RECT br = { d->rcItem.left + S(14), d->rcItem.top + S(30), d->rcItem.right - S(12), d->rcItem.top + S(50) };
            draw_text(d->hDC, m, &br, g_ui_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            RECT sr = { d->rcItem.left + S(14), d->rcItem.top + S(50), d->rcItem.right - S(12), d->rcItem.bottom - S(4) };
            if (when) draw_text(d->hDC, when + 2, &sr, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            return TRUE;
        }
        Thread *t = (int)d->itemID >= 0 && (int)d->itemID < g_inbox_n ? thread_by_id(g_inbox_ids[d->itemID]) : NULL;
        if (!t) return TRUE;
        int kind = g_inbox_kind[d->itemID];
        if (kind != FI_APPROVAL && kind != FI_QUESTION) {   /* not a question: why it's here, and how to get to it */
            wchar_t head[300], *why = utf8_to_wide(g_inbox_reason[d->itemID]);
            _snwprintf(head, 299, L"%ls  \x00B7  %ls  \x00B7  %ls", k_prov_names[t->provider], WT(t->title), why ? why : L"");
            head[299] = 0;
            free(why);
            RECT hr = { d->rcItem.left + S(14), d->rcItem.top + S(6), d->rcItem.right - S(12), d->rcItem.top + S(28) };
            draw_text(d->hDC, head, &hr, g_ui_bold, kind == FI_UNREAD ? C_TEXT : C_ATTENTION, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            const char *detail = kind == FI_NOT_DONE ? t->test_summary : kind == FI_CI_FAILING ? t->ci_summary : kind == FI_ERROR ? "Enter opens it, to see what went wrong" : "Enter opens it";
            RECT br = { d->rcItem.left + S(14), d->rcItem.top + S(30), d->rcItem.right - S(12), d->rcItem.top + S(50) };
            draw_text(d->hDC, WT(detail), &br, g_ui_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            wchar_t sub[MAX_PATH + 40];
            _snwprintf(sub, MAX_PATH + 39, L"in %ls", WT(t->folder));
            sub[MAX_PATH + 39] = 0;
            RECT sr = { d->rcItem.left + S(14), d->rcItem.top + S(50), d->rcItem.right - S(12), d->rcItem.bottom - S(4) };
            draw_text(d->hDC, sub, &sr, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
            return TRUE;
        }
        wchar_t ah[300], ad[400];
        if (ask_row(t, ah, 300, ad, 400)) {   /* a question: who asks, what, where */
            RECT hr = { d->rcItem.left + S(14), d->rcItem.top + S(6), d->rcItem.right - S(12), d->rcItem.top + S(28) };
            draw_text(d->hDC, ah, &hr, g_ui_bold, C_ATTENTION, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            RECT br = { d->rcItem.left + S(14), d->rcItem.top + S(30), d->rcItem.right - S(12), d->rcItem.top + S(50) };
            draw_text(d->hDC, ad, &br, g_ui_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            wchar_t sub[MAX_PATH + 60];
            _snwprintf(sub, MAX_PATH + 59, L"Enter opens it  \x00B7  in %ls", WT(t->folder));
            sub[MAX_PATH + 59] = 0;
            RECT sr = { d->rcItem.left + S(14), d->rcItem.top + S(50), d->rcItem.right - S(12), d->rcItem.bottom - S(4) };
            draw_text(d->hDC, sub, &sr, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
            return TRUE;
        }
        if (!t->session.approval_id) return TRUE;
        wchar_t head[300];
        _snwprintf(head, 299, L"%ls  \x00B7  %ls  \x00B7  %ls", k_prov_names[t->provider], WT(t->title),
                   t->session.q_kind ? L"asks a question" : t->tn.appr.plan ? L"has a plan for you to approve" : t->session.approval_file ? L"wants to edit a file" : L"wants to run a command");
        head[299] = 0;
        RECT hr = { d->rcItem.left + S(14), d->rcItem.top + S(6), d->rcItem.right - S(12), d->rcItem.top + S(28) };
        draw_text(d->hDC, head, &hr, g_ui_bold, C_ATTENTION, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        char l1[400];
        first_line(t->session.approval_text ? t->session.approval_text : "", l1, sizeof l1, 300);
        wchar_t *w1 = utf8_to_wide(l1);
        RECT br = { d->rcItem.left + S(14), d->rcItem.top + S(30), d->rcItem.right - S(12), d->rcItem.top + S(50) };
        HFONT mono = CreateFontW(-MulDiv(9, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, g_mono_face);
        draw_text(d->hDC, w1 ? w1 : L"", &br, mono, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DeleteObject(mono);
        free(w1);
        wchar_t sub[MAX_PATH + 40];
        _snwprintf(sub, MAX_PATH + 39, L"in %ls", WT(t->folder));
        sub[MAX_PATH + 39] = 0;
        RECT sr = { d->rcItem.left + S(14), d->rcItem.top + S(50), d->rcItem.right - S(12), d->rcItem.bottom - S(4) };
        draw_text(d->hDC, sub, &sr, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) >= 1 && LOWORD(wp) <= 5) { static const int map[5] = { 0, 1, 2, 4, 3 }; inbox_act(map[LOWORD(wp) - 1]); SetFocus(g_inbox_list); }
        return 0;
    case WM_TIMER: inbox_refresh(); return 0;
    case WM_ACTIVATE: if (LOWORD(wp) != WA_INACTIVE && g_inbox_list) SetFocus(g_inbox_list); return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); g_inbox = g_inbox_list = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void inbox_open(void)
{
    if (!g_inbox) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = inbox_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            wc.lpszClassName = L"C3Inbox";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_inbox = CreateWindowExW(0, L"C3Inbox", L"Approval inbox", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(150), pr.top + S(90), S(900), S(480),
                                  g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_inbox);
        static const wchar_t *labels[5] = { L"Allow  (A)", L"Always  (Y)", L"Deny  (D)", L"Allow + remember for the project  (R)", L"Open  (Enter)" };
        for (int k = 0; k < 5; k++) {
            HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_inbox, (HMENU)(INT_PTR)(1 + k),
                                     GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(b, button_proc, 130 + k, 0);
        }
        g_inbox_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT |
                                       LBS_WANTKEYBOARDINPUT, 0, 0, 10, 10, g_inbox, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_inbox_list, L"Everything that needs you", inbox_acc_item);
        dark_control(g_inbox_list);
        SetWindowSubclass(g_inbox_list, inbox_list_proc, 1, 0);
        RECT rc;
        GetClientRect(g_inbox, &rc);
        SendMessageW(g_inbox, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
        SetTimer(g_inbox, 1, 700, NULL);   /* approvals come and go */
    }
    inbox_refresh();
    ShowWindow(g_inbox, SW_SHOWNORMAL);
    SetForegroundWindow(g_inbox);
    SetFocus(g_inbox_list);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static void cmd_inbox_run(Thread *t) { (void)t; inbox_open(); }
void inbox_changed(void) { inbox_refresh(); }   /* something that needs you came or went, not a thread's (the sign-in) */
CMD(k_cmd_inbox, 45, L"Everything that needs you", L"approvals and questions, then failing checks and CI, errors, replies you haven't read", L"Ctrl+Shift+A", NULL, NULL, NULL, cmd_inbox_run)
