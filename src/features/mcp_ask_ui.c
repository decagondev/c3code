/* c3code: features/mcp_ask_ui.c. When an MCP server asks you (roadmap 38a), or Claude itself does (AskUserQuestion,
 * roadmap 39a), on the desktop: Claude Code passes the question on (engine/turn's TurnAsk); this is its window: the
 * question, then a form (work/mcp_ask: text, numbers, yes or no, a choice of one or of several, your own words where a
 * choice takes them; what's required, checked before it's sent) or a link (shown and copied, never opened by c3code);
 * Send (accept), Decline, Cancel. Closing it is Cancel. One window per thread that asks; everything that needs you
 * lists it, and brings it to the front (mcp_ask_front). */
#include "app/c3.h"
#include "work/mcp_ask.h"

#define MA_WINS 8
typedef struct {
    HWND h, ctl[MA_MAX_FIELDS], own[MA_MAX_FIELDS], err, link;   /* (own: a list of several's "your own words") */
    HWND last;                                                    /* where the keyboard was, for when it's in front again */
    int tid;
    MaForm form;
    int url_mode, claude;   /* claude: the agent's own questions (Claude's, 39; Codex's, 80), not an MCP server's; agent says whose */
    char agent[16];
    int codex;   /* Codex's own */
} MaWin;
static MaWin g_ma[MA_WINS];
enum { MA_SEND = IDOK, MA_CANCEL = IDCANCEL, MA_DECLINE = 3, MA_COPY = 4 };   /* (Enter: IDOK, Esc: IDCANCEL, as the dialog keys send them) */

static MaWin *ma_of(HWND h) { for (int i = 0; i < MA_WINS; i++) if (g_ma[i].h == h) return &g_ma[i]; return NULL; }
static MaWin *ma_for(int tid) { for (int i = 0; i < MA_WINS; i++) if (g_ma[i].h && g_ma[i].tid == tid) return &g_ma[i]; return NULL; }

BOOL mcp_ask_front(Thread *t)   /* everything that needs you: its window, in front */
{
    MaWin *w = t ? ma_for(t->id) : NULL;
    if (!w) return FALSE;
    ShowWindow(w->h, SW_SHOW);
    SetForegroundWindow(w->h);
    return TRUE;
}

static void ma_done(MaWin *w, const char *action, const char *content, const char *said)
{
    Thread *t = thread_by_id(w->tid);
    if (t && turn_ask_answer(&t->tn, action, content) && said) log_c3(t, "info", said);
    if (t) ev_publish(EV_CHANGED, t->id, NULL, NULL);
    HWND h = w->h;
    w->h = NULL;
    DestroyWindow(h);
    inbox_changed();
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
        else if (x->type == MA_CHOICE && !x->other) {
            int k = (int)SendMessageW(c, CB_GETCURSEL, 0, 0) - (x->required ? 0 : 1);   /* (an optional choice starts with "none") */
            vals[i] = k >= 0 && k < x->nopts ? x->opt[k] : "";
        } else if (x->type == MA_MULTI) {   /* the chosen ones, and your own words, one per line */
            size_t L = 2;
            for (int k = 0; k < x->nopts; k++) L += strlen(x->opt[k]) + 1;
            char *mine = w->own[i] ? edit_text_utf8(w->own[i]) : NULL;
            L += mine ? strlen(mine) : 0;
            char *b = calloc(1, L);
            size_t at = 0;
            for (int k = 0; b && k < x->nopts; k++) if (SendMessageW(c, LB_GETSEL, k, 0) > 0) at += (size_t)snprintf(b + at, L - at, "%s%s", at ? "\n" : "", x->opt[k]);
            if (b && mine && *mine) snprintf(b + at, L - at, "%s%s", at ? "\n" : "", mine);
            free(mine);
            vals[i] = own[i] = b ? b : NULL;
            if (!b) vals[i] = "";
        } else vals[i] = own[i] = edit_text_utf8(c);   /* (text, numbers, and a choice that takes your own words: what's in its box) */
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
        ma_done(w, "accept", content, w->claude ? (w->codex ? "Sent your answers to Codex." : "Sent your answers to Claude.") : "Sent the answer to the MCP server.");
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
    case WM_ACTIVATE:   /* back in front (from everything that needs you, Ctrl+J): the keyboard where it was */
        if (!w) break;
        if (LOWORD(wp) == WA_INACTIVE) { HWND f = GetFocus(); if (f && IsChild(h, f)) w->last = f; }
        else { HWND f = w->last && IsWindow(w->last) ? w->last : w->ctl[0]; if (f) SetFocus(f); }
        return 0;
    case WM_COMMAND:
        if (!w) return 0;
        if (LOWORD(wp) == MA_SEND && HIWORD(wp) == BN_CLICKED) { if (w->url_mode) ma_done(w, "accept", NULL, "Told the MCP server you've done it."); else ma_send(w); return 0; }
        if (LOWORD(wp) == MA_DECLINE) { ma_done(w, "decline", NULL, w->claude ? (w->codex ? "Declined Codex's questions." : "Declined Claude's questions.") : "Declined the MCP server's question."); return 0; }
        if (LOWORD(wp) == MA_CANCEL) { ma_done(w, "cancel", NULL, w->claude ? (w->codex ? "Dismissed Codex's questions." : "Dismissed Claude's questions.") : "Dismissed the MCP server's question."); return 0; }
        if (LOWORD(wp) == MA_COPY) {
            char *u = edit_text_utf8(w->link);
            clipboard_set_utf8(u);
            free(u);
            SetWindowTextW(w->err, L"The link is copied: open it in your browser.");
            return 0;
        }
        return 0;
    case WM_CLOSE: if (w) ma_done(w, "cancel", NULL, w->claude ? (w->codex ? "Dismissed Codex's questions." : "Dismissed Claude's questions.") : "Dismissed the MCP server's question."); else DestroyWindow(h); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static BOOL ma_list_item(HWND h, int i, AccItem *o)   /* several of a list, for screen readers: each choice as shown (its state: the list's own) */
{
    LRESULT n = SendMessageW(h, LB_GETTEXTLEN, (WPARAM)i, 0);
    if (n < 0 || n >= (LRESULT)(sizeof o->name / sizeof o->name[0])) return FALSE;
    SendMessageW(h, LB_GETTEXT, (WPARAM)i, (LPARAM)o->name);
    wcscpy(o->action, L"Choose (Space)");
    return TRUE;
}

static int text_height(const wchar_t *text, int wdt, HFONT f)   /* how tall text is, wrapped to wdt */
{
    HDC dc = GetDC(NULL);
    HGDIOBJ old = SelectObject(dc, f);
    RECT r = { 0, 0, wdt, 0 };
    DrawTextW(dc, text, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(NULL, dc);
    return r.bottom > 0 ? r.bottom : S(18);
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
    w->claude = q->claude || q->codex_own;
    w->codex = q->codex_own;
    snprintf(w->agent, sizeof w->agent, "%s", q->codex_own ? "Codex" : "Claude");
    if (!q->url_mode) mcp_ask_parse(q->schema, q->order, &w->form);
    else w->form.can_accept = 1;
    wchar_t title[200];
    if (w->claude) _snwprintf(title, 199, L"%hs asks \x2014 %ls \x2014 c3code", w->agent, WT(t->title));
    else _snwprintf(title, 199, L"%hs asks \x2014 %ls \x2014 c3code", q->server, WT(t->title));
    title[199] = 0;
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int wdt = S(600);
    w->h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C3McpAsk", title, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                           pr.left + (pr.right - pr.left - wdt) / 2, pr.top + S(60), wdt, S(400), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(w->h);
    RECT rc;
    GetClientRect(w->h, &rc);
    int x = S(16), cw = rc.right - S(32), y = S(12);
    if (!w->claude || w->form.n != 1) {   /* what it asks (one question of Claude's: its field says it) */
        wchar_t *msg = utf8_to_wide(q->message ? q->message : "");
        int mh = text_height(msg ? msg : L"", cw, g_ui_font);
        if (mh > S(120)) mh = S(120);
        ma_static(w->h, msg ? msg : L"", x, y, cw, mh, g_ui_font);
        free(msg);
        y += mh + S(10);
    }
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
        char lab[900];
        mcp_ask_label(f, lab, sizeof lab);
        if (f->desc[0] && strlen(lab) + strlen(f->desc) + 4 < sizeof lab) { strcat(lab, ": "); strcat(lab, f->desc); }
        wchar_t *wl = utf8_to_wide(lab), *wd = utf8_to_wide(f->def);
        if (f->type != MA_BOOL) {   /* (a check box says its own) */
            int lh = text_height(wl ? wl : L"", cw, g_small_font);
            if (lh > S(80)) lh = S(80);
            ma_static(w->h, wl ? wl : L"", x, y, cw, lh, g_small_font);
            y += lh + S(4);
        }
        HWND c = NULL;
        int ch = S(28);
        if (f->type == MA_BOOL) {
            c = CreateWindowExW(0, L"BUTTON", wl ? wl : L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, x, y, cw, S(26), w->h, NULL, GetModuleHandleW(NULL), NULL);
            if (!strcmp(f->def, "true")) SendMessageW(c, BM_SETCHECK, BST_CHECKED, 0);
        } else if (f->type == MA_CHOICE) {   /* one of a list; one that takes your own words can be typed in */
            c = CreateWindowExW(0, L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | WS_TABSTOP | (f->other ? CBS_DROPDOWN | CBS_AUTOHSCROLL : CBS_DROPDOWNLIST) | WS_VSCROLL, x, y, cw, S(240), w->h, NULL, GetModuleHandleW(NULL), NULL);
            if (!f->required && !f->other) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"(none)");
            int sel = f->other ? -1 : 0;   /* (your own words or one of them: nothing chosen for you) */
            for (int k = 0; k < f->nopts; k++) {
                wchar_t *o = utf8_to_wide(f->opt_label[k]);
                SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)(o ? o : L""));
                free(o);
                if (f->def[0] && !strcmp(f->def, f->opt[k])) sel = k + (f->required || f->other ? 0 : 1);
            }
            if (sel >= 0) SendMessageW(c, CB_SETCURSEL, sel, 0);
        } else if (f->type == MA_MULTI) {   /* several of a list: Space chooses; and your own words below */
            int rowh = S(22);
            ch = rowh * (f->nopts < 6 ? f->nopts : 6) + S(6);
            c = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_MULTIPLESEL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, x, y, cw, ch, w->h, NULL, GetModuleHandleW(NULL), NULL);
            SendMessageW(c, LB_SETITEMHEIGHT, 0, rowh);
            for (int k = 0; k < f->nopts; k++) {
                wchar_t *o = utf8_to_wide(f->opt_label[k]);
                SendMessageW(c, LB_ADDSTRING, 0, (LPARAM)(o ? o : L""));
                free(o);
                char line[120];
                for (const char *d = f->def; *d; ) {   /* (its default: one per line) */
                    size_t n = strcspn(d, "\n");
                    snprintf(line, sizeof line, "%.*s", (int)n, d);
                    if (!strcmp(line, f->opt[k])) SendMessageW(c, LB_SETSEL, TRUE, k);
                    d += n + (d[n] ? 1 : 0);
                }
            }
        } else if (f->type == MA_UNSUPPORTED) {
            ma_static(w->h, L"(c3code can't ask for this kind of value)", x, y, cw, S(26), g_small_font);
        } else c = CreateWindowExW(0, L"EDIT", wd ? wd : L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x, y, cw, S(28), w->h, NULL, GetModuleHandleW(NULL), NULL);
        if (c) { SendMessageW(c, WM_SETFONT, (WPARAM)g_ui_font, TRUE); if (f->type == MA_MULTI) acc_list(c, wl, ma_list_item); else acc_label(c, NULL, wl); }
        w->ctl[i] = c;
        y += ch + S(8);
        if (f->type == MA_MULTI && f->other) {
            ma_static(w->h, L"Or in your own words (as well, or instead):", x, y, cw, S(20), g_small_font);
            y += S(22);
            w->own[i] = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x, y, cw, S(28), w->h, NULL, GetModuleHandleW(NULL), NULL);
            SendMessageW(w->own[i], WM_SETFONT, (WPARAM)g_ui_font, TRUE);
            char ol[300];
            snprintf(ol, sizeof ol, "%s, in your own words", f->title);
            wchar_t *wol = utf8_to_wide(ol);
            acc_label(w->own[i], NULL, wol);
            free(wol);
            y += S(36);
        }
        free(wl);
        free(wd);
        y += S(4);
    }
    w->err = ma_static(w->h, w->form.can_accept ? L"" : L"It asks for something c3code can't show, so you can only decline or cancel.", x, y, cw, S(22), g_small_font);
    y += S(28);
    HWND send = ma_button(w->h, MA_SEND, q->url_mode ? L"I've done it" : L"Send", x, y, S(140));
    if (!w->form.can_accept) EnableWindow(send, FALSE);
    ma_button(w->h, MA_DECLINE, L"Decline", x + S(150), y, S(120));
    ma_button(w->h, MA_CANCEL, L"Cancel", x + S(280), y, S(120));
    y += S(32) + S(14);
    RECT want = { 0, 0, wdt, y };   /* (as tall as what it holds) */
    AdjustWindowRectEx(&want, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    SetWindowPos(w->h, NULL, 0, 0, wdt, want.bottom - want.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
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
    if (q->claude || q->codex_own) snprintf(line, sizeof line, "%s asks you: %.500s", q->codex_own ? "Codex" : "Claude", q->message ? q->message : "");
    else snprintf(line, sizeof line, "An MCP server asks you (%s): %.500s", q->server, q->message ? q->message : "");
    log_c3(t, "info", line);
    ev_publish(EV_ATTENTION, t->id, q->codex_own ? "Codex asks you" : q->claude ? "Claude asks you" : "an MCP server asks you", q->server);
    ma_open(t, q);
    inbox_changed();   /* (everything that needs you lists it) */
}
static void mcp_ask_gone(void *thread)
{
    Thread *t = thread;
    MaWin *w = ma_for(t->id);
    int claude = w ? w->claude : 0, codex = w && w->codex;
    if (w) { HWND h = w->h; w->h = NULL; DestroyWindow(h); }
    log_c3(t, "info", claude ? (codex ? "Codex no longer needs an answer." : "Claude no longer needs an answer.") : "The MCP server no longer needs an answer.");
    inbox_changed();
}
