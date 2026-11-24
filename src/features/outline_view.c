/* c3code: features/outline_view.c. Ctrl+Shift+O: the outline of a long thread (work/outline): each request, its result as
 * recorded, the agent's own decisions, quoted. Enter jumps the transcript there; Ctrl+C copies the outline as Markdown. */
#include "app/c3.h"
static BOOL ol_acc_item(HWND h, int i, AccItem *o);   /* (screen readers; below) */
#include "work/outline.h"

static HWND g_ow, g_olist;
static OutlineTurn g_ot[400];
static int g_on, g_otid;

static void outline_jump(int i)   /* the transcript, scrolled to that request */
{
    Thread *t = thread_by_id(g_otid);
    if (!t || i < 0 || i >= g_on || !t->view.edit) return;
    for (int s = 0; s < t->view.nspans; s++) {
        const struct Span *sp = &t->view.spans[s];
        if (sp->event != g_ot[i].line || sp->kind != SPAN_EVENT_USER) continue;
        t->view.scroll_bottom = FALSE;   /* stay there, even while it streams */
        LONG line = (LONG)SendMessageW(t->view.edit, EM_LINEFROMCHAR, (WPARAM)sp->start, 0), first = (LONG)SendMessageW(t->view.edit, EM_GETFIRSTVISIBLELINE, 0, 0);
        SendMessageW(t->view.edit, EM_LINESCROLL, 0, line - first);
        return;
    }
}

static void outline_copy(void)
{
    char *md = outline_markdown(g_ot, g_on);
    clipboard_set_utf8(md);
    free(md);
    wcscpy(g_flash, L"The outline is on the clipboard (Markdown)");
    g_flash_tick = GetTickCount();
}

static LRESULT CALLBACK olist_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) { outline_jump((int)SendMessageW(h, LB_GETCURSEL, 0, 0)); return 0; }
        if (wp == VK_ESCAPE) { DestroyWindow(g_ow); return 0; }
        if (wp == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) { outline_copy(); return 0; }
    }
    if (msg == WM_LBUTTONDBLCLK) { outline_jump((int)SendMessageW(h, LB_GETCURSEL, 0, 0)); return 0; }
    return DefSubclassProc(h, msg, wp, lp);
}

static LRESULT CALLBACK outline_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: if (g_olist) MoveWindow(g_olist, 0, 0, LOWORD(lp), HIWORD(lp), TRUE); return 0;
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *m = (MEASUREITEMSTRUCT *)lp;
        int i = (int)m->itemID;
        m->itemHeight = S(30) + (i >= 0 && i < g_on ? (g_ot[i].result[0] ? S(20) : 0) + g_ot[i].ndec * S(20) : 0) + S(6);
        return TRUE;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        int i = (int)d->itemID;
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        if (i < 0 || i >= g_on) return TRUE;
        int y = d->rcItem.top + S(6);
        wchar_t head[220];
        _snwprintf(head, 219, L"%d.  %ls", i + 1, WT(g_ot[i].request));
        head[219] = 0;
        RECT r = { d->rcItem.left + S(12), y, d->rcItem.right - S(10), y + S(22) };
        draw_text(d->hDC, head, &r, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        y += S(24);
        if (g_ot[i].result[0]) {
            wchar_t res[240];
            _snwprintf(res, 239, L"%ls%ls", g_ot[i].failed ? L"\x2717 " : L"", WT(g_ot[i].result));
            res[239] = 0;
            RECT rr = { d->rcItem.left + S(30), y, d->rcItem.right - S(10), y + S(20) };
            draw_text(d->hDC, res, &rr, g_ui_font, g_ot[i].failed ? C_ERROR : C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            y += S(20);
        }
        for (int k = 0; k < g_ot[i].ndec; k++) {   /* its own words, quoted */
            wchar_t q[260];
            _snwprintf(q, 259, L"\x201C%ls\x201D", WT(g_ot[i].decision[k]));
            q[259] = 0;
            RECT qr = { d->rcItem.left + S(30), y, d->rcItem.right - S(10), y + S(20) };
            draw_text(d->hDC, q, &qr, g_ui_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            y += S(20);
        }
        return TRUE;
    }
    case WM_ACTIVATE: if (LOWORD(wp) != WA_INACTIVE && g_olist) SetFocus(g_olist); return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_ow = g_olist = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void outline_open(Thread *t)
{
    if (!t) return;
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    g_on = outline_build(v, n, g_ot, 400);
    g_otid = t->id;
    free(v);
    free(storage);
    if (!g_on) { wcscpy(g_flash, L"Nothing to outline yet: no requests in this thread"); g_flash_tick = GetTickCount(); return; }
    if (g_ow) DestroyWindow(g_ow);
    static BOOL reg;
    if (!reg) {
        WNDCLASSW wc = { 0 };
        wc.lpfnWndProc = outline_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = L"C3Outline";
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        RegisterClassW(&wc);
        reg = TRUE;
    }
    wchar_t title[260];
    _snwprintf(title, 259, L"Outline \x2014 %ls (Enter: go there \x00B7 Ctrl+C: copy)", WT(t->title));
    title[259] = 0;
    RECT mr;
    GetWindowRect(g_hwnd, &mr);
    g_ow = CreateWindowExW(WS_EX_TOOLWINDOW, L"C3Outline", title, WS_OVERLAPPEDWINDOW | WS_VISIBLE, mr.right - S(560), mr.top + S(60), S(540), S(520), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    g_olist = CreateWindowExW(0, L"LISTBOX", L"Requests", WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_OWNERDRAWVARIABLE | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_TABSTOP,
                              0, 0, 10, 10, g_ow, NULL, GetModuleHandleW(NULL), NULL);
    acc_list(g_olist, L"Requests", ol_acc_item);
    SetWindowSubclass(g_olist, olist_proc, 1, 0);
    for (int i = 0; i < g_on; i++) SendMessageW(g_olist, LB_ADDSTRING, 0, (LPARAM)L"");
    RECT cr;
    GetClientRect(g_ow, &cr);
    MoveWindow(g_olist, 0, 0, cr.right, cr.bottom, TRUE);
    SendMessageW(g_olist, LB_SETCURSEL, (WPARAM)(g_on - 1), 0);   /* the latest, selected */
    SetFocus(g_olist);
}

static BOOL cmd_outline_when(Thread *t) { return t && t->has_messages; }
static void cmd_outline_run(Thread *t) { outline_open(t); }
CMD(k_cmd_outline, 46, L"Outline of this thread", L"each request, its result, the agent's decisions; Enter jumps there", L"Ctrl+Shift+O", NULL, NULL, cmd_outline_when, cmd_outline_run)

static BOOL ol_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): a request, what came of it, its decisions */
{
    (void)h;
    if (i < 0 || i >= g_on) return FALSE;
    _snwprintf(o->name, 399, L"%d. %ls", i + 1, WT(g_ot[i].request));
    int n = _snwprintf(o->desc, 1999, L"%ls%ls", g_ot[i].failed ? L"failed: " : L"", WT(g_ot[i].result));
    for (int k = 0; k < g_ot[i].ndec && n > 0 && n < 1900; k++) n += _snwprintf(o->desc + n, (size_t)(1999 - n), L"; \x201C%ls\x201D", WT(g_ot[i].decision[k]));
    o->desc[1999] = 0;
    return TRUE;
}
