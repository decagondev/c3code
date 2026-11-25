/* c3code: features/mcp_ask_ui.c. When an MCP server asks you (roadmap 38a), on the desktop: Claude Code passes an MCP
 * server's question on (`elicitation`, engine/turn's TurnAsk); this is its window: the question, then a form (work/mcp_ask:
 * text, numbers, yes or no, a choice; what's required, checked before it's sent) or a link (shown and copied, never
 * opened by c3code); Send (accept), Decline, Cancel. Closing it is Cancel. One window per thread that asks. */
#include "app/c3.h"
#include "work/mcp_ask.h"

#define MA_WINS 8
typedef struct {
    HWND h, ctl[MA_MAX_FIELDS], err, link;
    int tid;
    MaForm form;
    int url_mode;
} MaWin;
static MaWin g_ma[MA_WINS];
enum { MA_SEND = IDOK, MA_CANCEL = IDCANCEL, MA_DECLINE = 3, MA_COPY = 4 };   /* (Enter: IDOK, Esc: IDCANCEL, as the dialog keys send them) */

static MaWin *ma_of(HWND h) { for (int i = 0; i < MA_WINS; i++) if (g_ma[i].h == h) return &g_ma[i]; return NULL; }
static MaWin *ma_for(int tid) { for (int i = 0; i < MA_WINS; i++) if (g_ma[i].h && g_ma[i].tid == tid) return &g_ma[i]; return NULL; }

static void ma_done(MaWin *w, const char *action, const char *content, const char *said)
{
    Thread *t = thread_by_id(w->tid);
    if (t && turn_ask_answer(&t->tn, action, content) && said) log_c3(t, "info", said);
    if (t) ev_publish(EV_CHANGED, t->id, NULL, NULL);
    HWND h = w->h;
    w->h = NULL;
    DestroyWindow(h);
}

static void ma_send(MaWin *w)
{
    const char *vals[MA_MAX_FIELDS];
    char *own[MA_MAX_FIELDS] = { 0 };
    for (int i = 0; i < w->form.n; i++) {
        const MaField *x = &w->form.f[i];
        HWND c = w->ctl[i];
        if (!c || x->type == MA_UNSUPPORTED) vals[i] = "";
        else if (x->type == MA_BOOL) vals[i] = SendMessageW(c, BM_GETCHECK, 0, 0) == BST_CHECKED ? "true" : "false";
        else if (x->type == MA_CHOICE) {
            int k = (int)SendMessageW(c, CB_GETCURSEL, 0, 0) - (x->required ? 0 : 1);   /* (an optional choice starts with "none") */
            vals[i] = k >= 0 && k < x->nopts ? x->opt[k] : "";
        } else vals[i] = own[i] = edit_text_utf8(c);
    }
    char why[300];
    int bad = mcp_ask_check(&w->form, vals, why, sizeof why);
    if (bad >= 0) {   /* said where you are, and on the field */
        wchar_t *ww = utf8_to_wide(why);
        SetWindowTextW(w->err, ww ? ww : L"");
        free(ww);
        if (w->ctl[bad]) SetFocus(w->ctl[bad]);
        MessageBeep(MB_ICONWARNING);
        acc_announce_a(why);
    } else {
        char *content = mcp_ask_content(&w->form, vals);
        ma_done(w, "accept", content, "Sent the answer to the MCP server.");
        free(content);
    }
    for (int i = 0; i < w->form.n; i++) free(own[i]);
}

static LRESULT CALLBACK ma_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    MaWin *w = ma_of(h);
    switch (msg) {
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_panel); return 1; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetTextColor((HDC)wp, (HWND)lp == (w ? w->err : NULL) ? C_ATTENTION : C_TEXT); SetBkColor((HDC)wp, C_PANEL); return (LRESULT)g_br_panel;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND:
        if (!w) return 0;
        if (LOWORD(wp) == MA_SEND && HIWORD(wp) == BN_CLICKED) { if (w->url_mode) ma_done(w, "accept", NULL, "Told the MCP server you've done it."); else ma_send(w); return 0; }
        if (LOWORD(wp) == MA_DECLINE) { ma_done(w, "decline", NULL, "Declined the MCP server's question."); return 0; }
        if (LOWORD(wp) == MA_CANCEL) { ma_done(w, "cancel", NULL, "Dismissed the MCP server's question."); return 0; }
        if (LOWORD(wp) == MA_COPY) {
            char *u = edit_text_utf8(w->link);
            clipboard_set_utf8(u);
            free(u);
            SetWindowTextW(w->err, L"The link is copied: open it in your browser.");
            return 0;
        }
        return 0;
    case WM_CLOSE: if (w) ma_done(w, "cancel", NULL, "Dismissed the MCP server's question."); else DestroyWindow(h); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static HWND ma_static(HWND p, const wchar_t *text, int x, int y, int wdt, int hgt, HFONT f)
{
    HWND l = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_NOPREFIX, x, y, wdt, hgt, p, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(l, WM_SETFONT, (WPARAM)f, TRUE);
    return l;
}
static HWND ma_button(HWND p, int id, const wchar_t *text, int x, int y, int wdt)
{
    HWND b = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, x, y, wdt, S(32), p, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(b, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    return b;
}

static void ma_open(Thread *t, const TurnAsk *q)
{
    static BOOL reg;
    if (!reg) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = ma_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3McpAsk";
        RegisterClassExW(&wc);
        reg = TRUE;
    }
    MaWin *w = ma_for(t->id);
    if (w) { HWND old = w->h; w->h = NULL; DestroyWindow(old); }   /* (a new question replaces the last) */
    for (int i = 0; i < MA_WINS && !w; i++) if (!g_ma[i].h) w = &g_ma[i];
    if (!w) return;
    memset(w, 0, sizeof *w);
    w->tid = t->id;
    w->url_mode = q->url_mode;
    if (!q->url_mode) mcp_ask_parse(q->schema, q->order, &w->form);
    else w->form.can_accept = 1;
    wchar_t title[200];
    _snwprintf(title, 199, L"%hs asks \x2014 %ls \x2014 c3code", q->server, WT(t->title));
    title[199] = 0;
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int wdt = S(560), rows = q->url_mode ? 2 : w->form.n, hgt = S(200) + rows * S(58);
    w->h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C3McpAsk", title, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                           pr.left + (pr.right - pr.left - wdt) / 2, pr.top + S(80), wdt, hgt, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(w->h);
    RECT rc;
    GetClientRect(w->h, &rc);
    int x = S(16), cw = rc.right - S(32), y = S(12);
    wchar_t *msg = utf8_to_wide(q->message ? q->message : "");
    ma_static(w->h, msg ? msg : L"", x, y, cw, S(48), g_ui_font);
    free(msg);
    y += S(54);
    if (q->url_mode) {   /* a link: shown, copied on request; c3code never opens it */
        ma_static(w->h, L"It asks you to open this link (c3code doesn't open it for you):", x, y, cw, S(20), g_small_font);
        y += S(22);
        wchar_t *u = utf8_to_wide(q->url ? q->url : "");
        w->link = CreateWindowExW(0, L"EDIT", u ? u : L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_READONLY, x, y, cw - S(120), S(28), w->h, NULL, GetModuleHandleW(NULL), NULL);
        free(u);
        SendMessageW(w->link, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        acc_label(w->link, NULL, L"The link");
        ma_button(w->h, MA_COPY, L"Copy link", x + cw - S(110), y - S(2), S(110));
        y += S(40);
    }
    for (int i = 0; i < w->form.n; i++) {   /* the form */
        const MaField *f = &w->form.f[i];
        char lab[400];
        mcp_ask_label(f, lab, sizeof lab);
        if (f->desc[0] && strlen(lab) + strlen(f->desc) + 4 < sizeof lab) { strcat(lab, ": "); strcat(lab, f->desc); }
        wchar_t *wl = utf8_to_wide(lab), *wd = utf8_to_wide(f->def);
        if (f->type != MA_BOOL) { ma_static(w->h, wl ? wl : L"", x, y, cw, S(20), g_small_font); y += S(22); }   /* (a check box says its own) */
        HWND c = NULL;
        if (f->type == MA_BOOL) {
            c = CreateWindowExW(0, L"BUTTON", wl ? wl : L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, x, y, cw, S(26), w->h, NULL, GetModuleHandleW(NULL), NULL);
            if (!strcmp(f->def, "true")) SendMessageW(c, BM_SETCHECK, BST_CHECKED, 0);
        } else if (f->type == MA_CHOICE) {
            c = CreateWindowExW(0, L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, x, y, cw, S(240), w->h, NULL, GetModuleHandleW(NULL), NULL);
            if (!f->required) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"(none)");
            int sel = 0;
            for (int k = 0; k < f->nopts; k++) {
                wchar_t *o = utf8_to_wide(f->opt_label[k]);
                SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)(o ? o : L""));
                free(o);
                if (!strcmp(f->def, f->opt[k])) sel = k + (f->required ? 0 : 1);
            }
            SendMessageW(c, CB_SETCURSEL, sel, 0);
        } else if (f->type == MA_UNSUPPORTED) {
            ma_static(w->h, L"(c3code can't ask for this kind of value)", x, y, cw, S(26), g_small_font);
        } else c = CreateWindowExW(0, L"EDIT", wd ? wd : L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x, y, cw, S(28), w->h, NULL, GetModuleHandleW(NULL), NULL);
        if (c) { SendMessageW(c, WM_SETFONT, (WPARAM)g_ui_font, TRUE); acc_label(c, NULL, wl); }
        w->ctl[i] = c;
        free(wl);
        free(wd);
        y += S(36);
    }
    w->err = ma_static(w->h, w->form.can_accept ? L"" : L"It asks for something c3code can't show, so you can only decline or cancel.", x, y, cw, S(22), g_small_font);
    y += S(28);
    HWND send = ma_button(w->h, MA_SEND, q->url_mode ? L"I've done it" : L"Send", x, y, S(140));
    if (!w->form.can_accept) EnableWindow(send, FALSE);
    ma_button(w->h, MA_DECLINE, L"Decline", x + S(150), y, S(120));
    ma_button(w->h, MA_CANCEL, L"Cancel", x + S(280), y, S(120));
    ShowWindow(w->h, SW_SHOW);
    SetFocus(w->ctl[0] ? w->ctl[0] : send);
}

/* the engine's sinks: the provider's hooks, set as c3code starts (providers/claude_engine.c) */
static void mcp_ask_register(void) __attribute__((constructor));
static void mcp_ask_show(void *thread, const TurnAsk *q);
static void mcp_ask_gone(void *thread);
static void mcp_ask_register(void) { g_mcp_ask_show = mcp_ask_show; g_mcp_ask_gone = mcp_ask_gone; }

static void mcp_ask_show(void *thread, const TurnAsk *q)
{
    Thread *t = thread;
    char line[700];
    snprintf(line, sizeof line, "An MCP server asks you (%s): %.500s", q->server, q->message ? q->message : "");
    log_c3(t, "info", line);
    ev_publish(EV_ATTENTION, t->id, "an MCP server asks you", q->server);
    ma_open(t, q);
}
static void mcp_ask_gone(void *thread)
{
    Thread *t = thread;
    MaWin *w = ma_for(t->id);
    if (w) { HWND h = w->h; w->h = NULL; DestroyWindow(h); }
    log_c3(t, "info", "The MCP server no longer needs an answer.");
}
