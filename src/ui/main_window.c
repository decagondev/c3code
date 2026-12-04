#include "app/c3.h"

/* this file's own functions */
static const struct Span *link_at(Thread *t, HWND edit, POINT cl);
static Thread *thread_of_edit(HWND edit);
static LRESULT CALLBACK transcript_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
static LRESULT CALLBACK input_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
static void status_text(wchar_t *buf, int n);
void main_status_text(wchar_t *buf, int n) { status_text(buf, n); }   /* (ui/accessible.c: the status line's own object, roadmap 66a) */
static void paint_main(HDC dc, RECT *rc);
static void main_paint_cb(HDC dc, RECT *rc);
static void place(HWND h, int x, int y, int w, int ht);
static void cycle_tab(int dir);
static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
static BOOL handle_shortcut(const MSG *m);
static void register_class(const wchar_t *name, WNDPROC proc, HINSTANCE inst, UINT style);
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show);

/* c3code: ui/main_window.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- main window: controls ---------- */

void set_window_title(void)
{
    wchar_t buf[200];
    if (g_cur) _snwprintf(buf, 199, L"%ls \x2014 c3code", WT(g_cur->title));
    else wcscpy(buf, APP_TITLE);
    buf[199] = 0;
    SetWindowTextW(g_hwnd, buf);
}

void update_controls(void)
{
    if (!g_cur || !g_send) return;
    wchar_t buf[96];
    BOOL running = g_cur->session.agent.running;
    EnableWindow(g_send, !(g_cur->session.busy && g_cur->session.interrupt_tick));
    SetWindowTextW(g_send, !g_cur->session.busy ? L"Send" : g_cur->session.interrupt_tick ? L"Stopping\x2026" : L"Stop");
    InvalidateRect(g_send, NULL, TRUE);
    EnableWindow(g_browse, !running);
    EnableWindow(g_mode, TRUE);   /* (a running session switches in place: roadmap 57) */
    EnableWindow(g_prov, !running && !g_cur->has_messages);   /* fixed once a conversation exists */
    wchar_t ml[200];
    model_label(g_cur, ml, 200);
    SetWindowTextW(g_model, ml);
    InvalidateRect(g_model, NULL, TRUE);
    SendMessageW(g_folder, EM_SETREADONLY, running, 0);
    if (IS_ACP(g_cur->provider)) {
        const AcpCatalog *c = &g_acp[g_cur->provider];
        const AcpChoice *mc = acp_find(c->modes, c->nmodes, g_cur->acp_mode[0] ? g_cur->acp_mode : c->mode_cur);
        wchar_t mn[96];
        if (mc) utf8_to_wbuf(mc->name, mn, 96); else wcscpy(mn, L"default mode");
        _snwprintf(buf, 95, L"%ls", mn);
    } else
    _snwprintf(buf, 95, L"%ls", mode_name(g_cur->provider, g_cur->mode));
    buf[95] = 0;
    SetWindowTextW(g_mode, buf);
    _snwprintf(buf, 95, L"%ls", k_prov_names[g_cur->provider]);
    buf[95] = 0;
    SetWindowTextW(g_prov, buf);
    InvalidateRect(g_prov, NULL, TRUE);
    SetWindowTextW(g_start, running ? L"End session" : (g_cur->session.id[0] ? L"Resume" : L"Start"));
    InvalidateRect(g_start, NULL, TRUE);
    InvalidateRect(g_folder, NULL, TRUE);
    InvalidateRect(g_input, NULL, TRUE);   /* placeholder depends on busy state */
    InvalidateRect(g_hwnd, &g_rc_folder_panel, FALSE);
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}


void update_approval_ui(void)
{
    BOOL show = g_cur && g_cur->session.approval_id;
    if (!g_appr_allow) return;
    const wchar_t *la = L"Allow", *lb = L"Always allow", *lc = L"Deny";
    static wchar_t b1[64], b2[64];
    if (show && g_cur->session.q_kind) q_labels(g_cur, &la, &lb, &lc, b1, b2);   /* Cursor question / plan */
    else if (show && g_cur->tn.appr.id && g_cur->tn.appr.plan) {   /* Claude's plan (roadmap 40a); Codex's (80): implement it, or keep planning */
        la = g_cur->tn.appr.codex_plan ? L"Implement" : L"Approve";
        lc = L"Keep planning";
        lb = NULL;
        if (g_cur->tn.appr.plan_mode[0]) { _snwprintf(b2, 63, L"Approve, then %hs", plan_mode_words(g_cur->tn.appr.plan_mode)); b2[63] = 0; lb = b2; }
    }
    else if (show && g_cur->provider == PROV_CLAUDE && g_cur->tn.appr.id && g_cur->tn.appr.no_always) lb = NULL;   /* Claude offers no rule for it */
    else if (show && g_cur->provider == PROV_CODEX && g_cur->tn.appr.id && g_cur->tn.appr.mcp) lb = g_cur->tn.appr.no_always ? NULL : L"Allow for this thread";   /* an MCP tool's run (roadmap 79) */
    SetWindowTextW(g_appr_allow, la);
    if (lb) SetWindowTextW(g_appr_always, lb);
    SetWindowTextW(g_appr_deny, lc);
    ShowWindow(g_appr_allow, show ? SW_SHOW : SW_HIDE);
    ShowWindow(g_appr_always, show && lb ? SW_SHOW : SW_HIDE);
    ShowWindow(g_appr_deny, show ? SW_SHOW : SW_HIDE);
    layout();
}

void set_zoom(int z)
{
    if (z < 60) z = 60;
    if (z > 250) z = 250;
    if (z == g_zoom) return;
    g_zoom = z;
    _snwprintf(g_flash, 119, L"Zoom %d%%  (Ctrl+0 to reset)", g_zoom);
    g_flash[119] = 0;
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    for (int i = 0; i < g_nthreads; i++)
        if (g_threads[i]->view.edit) {
            SendMessageW(g_threads[i]->view.edit, EM_SETZOOM, g_zoom, 100);
            InvalidateRect(g_threads[i]->view.edit, NULL, TRUE);   /* show it now, not at the next repaint */
        }
    save_index();
    SetTimer(g_hwnd, TIMER_REFLOW, 250, NULL);   /* re-flow code blocks and tables at the new size */
}

/* Ctrl + mouse wheel zooms every transcript together (RichEdit's own zoom is per control). */
/* The path link under a client point, if the point is really over its text. */
static const struct Span *link_at(Thread *t, HWND edit, POINT cl)
{
    POINTL pl = { cl.x, cl.y };
    long cp = (long)SendMessageW(edit, EM_CHARFROMPOS, 0, (LPARAM)&pl);
    for (int i = 0; i < t->view.nspans; i++) {
        const struct Span *sp = &t->view.spans[i];
        if (sp->kind != SPAN_LINK || cp < sp->start || cp >= sp->end) continue;
        POINTL a, b;   /* EM_CHARFROMPOS snaps to the nearest char: make sure we're on it, not past line end */
        SendMessageW(edit, EM_POSFROMCHAR, (WPARAM)&a, sp->start);
        SendMessageW(edit, EM_POSFROMCHAR, (WPARAM)&b, sp->end);
        if (a.y == b.y && (cl.x < a.x || cl.x > b.x)) return NULL;
        return sp;
    }
    return NULL;
}

static Thread *thread_of_edit(HWND edit)
{
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->view.edit == edit) return g_threads[i];
    return NULL;
}

static LRESULT CALLBACK transcript_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    static POINT down;
    if (msg == WM_LBUTTONDOWN) { down.x = GET_X_LPARAM(lp); down.y = GET_Y_LPARAM(lp); }
    if ((msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN) && g_split) {   /* split view: this pane becomes the active one */
        Thread *pt2 = thread_of_edit(h);
        if (pt2 && pt2 != g_cur && (pt2 == g_split_a || pt2 == g_split_b)) thread_select(pt2);
    }
    if (msg == WM_LBUTTONUP) {
        LRESULT r = DefSubclassProc(h, msg, wp, lp);
        POINT up = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        Thread *t = thread_of_edit(h);
        if (t && abs(up.x - down.x) < 4 && abs(up.y - down.y) < 4) {   /* a click, not a drag-select */
            const struct Span *sp = link_at(t, h, up);
            if (sp && !strcmp(sp->code, "c3:changes")) git_show_diff(t);
            else if (sp && !strncmp(sp->code, "c3:undo:", 8)) undo_to(t, sp->code + 8, FALSE);
            else if (sp && !strncmp(sp->code, "c3:redo:", 8)) undo_to(t, sp->code + 8, TRUE);
            else if (sp && !strncmp(sp->code, "c3:review:", 10)) {
                POINT sp_pt;
                GetCursorPos(&sp_pt);
                char ck[48];
                snprintf(ck, sizeof ck, "%s", sp->code + 10);
                review_menu(t, ck, sp_pt);
            }
            else if (sp) {
                wchar_t w[MAX_PATH];
                utf8_to_wbuf(sp->code, w, MAX_PATH);
                open_path(t, w);
            }
        }
        return r;
    }
    if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) {
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(h, &pt);
        Thread *t = thread_of_edit(h);
        if (t && link_at(t, h, pt)) { SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_HAND)); return TRUE; }
    }
    if (msg == WM_MOUSEWHEEL && (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL)) {
        set_zoom(g_zoom + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 10 : -10));
        return 0;
    }
    if (msg == WM_MOUSEWHEEL || msg == WM_VSCROLL || msg == WM_KEYUP) {
        LRESULT r = DefSubclassProc(h, msg, wp, lp);
        if (g_cur && g_cur->view.edit == h && g_cur->view.new_below) jump_update();
        return r;
    }
    if (msg == WM_CONTEXTMENU || msg == WM_RBUTTONUP) {
        POINT pt;
        if (msg == WM_CONTEXTMENU && lp != (LPARAM)-1) { pt.x = GET_X_LPARAM(lp); pt.y = GET_Y_LPARAM(lp); }
        else GetCursorPos(&pt);
        for (int i = 0; i < g_nthreads; i++)
            if (g_threads[i]->view.edit == h) { transcript_menu(g_threads[i], h, pt); break; }
        return 0;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

HWND create_transcript(void)
{
    HWND e = CreateWindowExW(0, MSFTEDIT_CLASS, NULL,
                             WS_CHILD | WS_CLIPSIBLINGS | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL |
                             ES_NOOLEDRAGDROP | ES_NOHIDESEL,
                             0, 0, 10, 10, g_hwnd, (HMENU)(INT_PTR)ID_OUTPUT, GetModuleHandleW(NULL), NULL);
    SendMessageW(e, EM_SETBKGNDCOLOR, 0, C_BG);
    acc_label(e, NULL, L"Conversation");   /* (a screen reader reads it as text) */
    SendMessageW(e, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
    SendMessageW(e, EM_AUTOURLDETECT, TRUE, 0);
    SendMessageW(e, EM_SETEVENTMASK, 0, ENM_LINK);
    SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(4), S(20)));
    if (g_zoom != 100) SendMessageW(e, EM_SETZOOM, g_zoom, 100);
    SetWindowSubclass(e, transcript_proc, 20, 0);
    dark_control(e);
    return e;
}

/* Paste: files copied in Explorer behave like a drop; a bitmap becomes an attachment; a very long text
 * (a log, a stack trace, a file) becomes an attachment chip instead of flooding the message box. */
BOOL paste_files_or_image(void)
{
    if (!g_cur) return FALSE;
    if (IsClipboardFormatAvailable(CF_UNICODETEXT) && OpenClipboard(g_hwnd)) {
        HANDLE hc = GetClipboardData(CF_UNICODETEXT);
        char *u = NULL;
        if (hc) { const wchar_t *w = GlobalLock(hc); u = w ? wide_to_utf8(w) : NULL; GlobalUnlock(hc); }
        CloseClipboard();
        int lines = 0;
        for (const char *q = u; q && *q; q++) if (*q == '\n') lines++;
        if (u && (lines > 40 || strlen(u) > 3000)) {
            { char *d = u; for (char *q = u; *q; q++) if (*q != '\r') *d++ = *q; *d = 0; }
            size_t cap = strlen(u) + 100;
            free(g_cur->shell_ctx);
            g_cur->shell_ctx = malloc(cap);
            snprintf(g_cur->shell_ctx, cap, "Pasted text (%d lines):\n```\n%s\n```", lines + 1, u);
            char lab[80];
            snprintf(lab, sizeof lab, "pasted text (%d lines)", lines + 1);
            free(g_cur->shell_ctx_cmd);
            g_cur->shell_ctx_cmd = xstrdup(lab);
            free(u);
            update_attach_ui();
            return TRUE;
        }
        free(u);
    }
    if (IsClipboardFormatAvailable(CF_HDROP) && OpenClipboard(g_hwnd)) {
        HDROP hd = (HDROP)GetClipboardData(CF_HDROP);
        if (hd) drop_files_ex(hd, FALSE);   /* clipboard owns it: don't DragFinish */
        CloseClipboard();
        return hd != NULL;
    }
    return paste_image(g_cur);
}

static const wchar_t *k_placeholder = L"Ask Claude to do something\x2026   (Enter to send, Shift+Enter for a new line)";

static LRESULT CALLBACK input_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    switch (msg) {
    case WM_KEYUP:
        if (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_HOME || wp == VK_END) slash_update();
        break;
    case WM_KEYDOWN:
        if (slash_key(wp)) return 0;
        if (wp == VK_ESCAPE && g_cur && g_cur->ps_text) { pending_send_undo(g_cur); return 0; }
        if (wp == VK_RETURN && !(GetKeyState(VK_SHIFT) & 0x8000)) { send_prompt(); return 0; }
        if ((wp == 'V' && (GetKeyState(VK_CONTROL) & 0x8000)) || (wp == VK_INSERT && (GetKeyState(VK_SHIFT) & 0x8000))) {
            if (paste_files_or_image()) return 0;
        }
        if ((wp == VK_UP || wp == VK_DOWN) && !(GetKeyState(VK_SHIFT) & 0x8000) && !(GetKeyState(VK_CONTROL) & 0x8000) &&
            hist_key(wp))
            return 0;
        if (wp == VK_ESCAPE && g_cur && (g_cur->session.busy || g_cur->nqueue)) {
            if (g_cur->nqueue && (g_cur->session.interrupt_tick || !g_cur->session.busy)) {
                char note[80];
                snprintf(note, sizeof note, "Discarded %d queued message%s", g_cur->nqueue, g_cur->nqueue == 1 ? "" : "s");
                clear_queue(g_cur);
                log_c3(g_cur, "info", note);
                invalidate_chrome();
            } else interrupt_turn(g_cur);
            return 0;
        }
        if (wp == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) { SendMessageW(h, EM_SETSEL, 0, -1); return 0; }
        break;
    case WM_PASTE:
        if (paste_files_or_image()) return 0;
        break;
    case WM_CHAR:
        if ((wp == '\t' || wp == '\r' || wp == 27) && g_slash && IsWindowVisible(g_slash)) return 0;
        if (wp == '\t' && g_slash_suppress_tab) { g_slash_suppress_tab = FALSE; return 0; }
        if (wp == 0x16 && (IsClipboardFormatAvailable(CF_HDROP) ||
                           ((IsClipboardFormatAvailable(CF_BITMAP) || IsClipboardFormatAvailable(CF_DIB)) &&
                            !IsClipboardFormatAvailable(CF_UNICODETEXT))))
            return 0;   /* the Ctrl+V character after we handled an image/file paste */
        if (wp == '\r' && !(GetKeyState(VK_SHIFT) & 0x8000)) return 0;
        if (wp == 27) return 0;
        if (wp == 1) return 0;
        break;
    case WM_PAINT: {
        LRESULT r = DefSubclassProc(h, msg, wp, lp);
        if (GetWindowTextLengthW(h) == 0) {
            HDC dc = GetDC(h);
            RECT rc;
            SendMessageW(h, EM_GETRECT, 0, (LPARAM)&rc);
            HGDIOBJ old = SelectObject(dc, g_input_font);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, C_DIM);
            const wchar_t *ph = k_placeholder;
            wchar_t busy_ph[160];
            const wchar_t *who = g_cur ? k_prov_names[g_cur->provider] : L"Claude";
            if (g_cur && g_cur->shell_ctx && !g_cur->session.busy) {
                _snwprintf(busy_ph, 159, L"Tell %ls what to do with the output (it's sent with your message)", who);
                busy_ph[159] = 0;
                ph = busy_ph;
            } else if (g_cur && g_cur->nattach && !g_cur->session.busy) {
                _snwprintf(busy_ph, 159, L"Add a message for the image%ls, or just press Enter", g_cur->nattach == 1 ? L"" : L"s");
                busy_ph[159] = 0;
                ph = busy_ph;
            } else if (g_cur && g_cur->session.busy) {
                _snwprintf(busy_ph, 159, L"%ls is working\x2026 Enter queues your next message", who);
                busy_ph[159] = 0;
                ph = busy_ph;
            } else {
                _snwprintf(busy_ph, 159, L"Ask %ls to do something\x2026   (Enter to send, Shift+Enter for a new line)", who);
                busy_ph[159] = 0;
                ph = busy_ph;
            }
            DrawTextW(dc, ph, -1, &rc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(dc, old);
            ReleaseDC(h, dc);
        }
        return r;
    }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

LRESULT CALLBACK button_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_MOUSEMOVE && g_hot != h) {
        HWND prev = g_hot;
        g_hot = h;
        track_leave(h);
        InvalidateRect(h, NULL, FALSE);
        if (prev) InvalidateRect(prev, NULL, FALSE);
        if (h == g_model || h == g_prov || h == g_mode) {   /* the full label, which the button may cut short */
            wchar_t txt[220], tip[260];
            GetWindowTextW(h, txt, 220);
            _snwprintf(tip, 259, L"%ls\n%ls", txt, h == g_model ? L"Ctrl+M" : h == g_mode ? L"Ctrl+Shift+M" : L"Agent (before the session starts)");
            tip[259] = 0;
            tip_hover(h, tip);
        }
    } else if (msg == WM_MOUSELEAVE && g_hot == h) {
        g_hot = NULL;
        tip_hover(NULL, NULL);
        InvalidateRect(h, NULL, FALSE);
    }
    return DefSubclassProc(h, msg, wp, lp);
}

void draw_button(const DRAWITEMSTRUCT *d)
{
    HWND h = d->hwndItem;
    BOOL dis = d->itemState & ODS_DISABLED, down = d->itemState & ODS_SELECTED, hot = (h == g_hot);
    COLORREF parent = (h == g_send) ? C_PANEL : C_BG;
    COLORREF fill, border, text;
    HFONT font = g_ui_font;

    if (h == g_appr_allow || h == g_appr_always || h == g_appr_deny) parent = C_PANEL;
    if (h == g_jump) {   /* floating pill over the transcript */
        HBRUSH pb2 = CreateSolidBrush(C_BG);
        FillRect(d->hDC, &d->rcItem, pb2);
        DeleteObject(pb2);
        COLORREF pf = g_colors.high_contrast ? (hot ? C_HOVER : C_PANEL) : hot ? C_ACCENT_HOT : C_ACCENT;
        fill_round(d->hDC, &d->rcItem, pf, g_colors.high_contrast ? C_TEXT : pf, d->rcItem.bottom - d->rcItem.top);
        wchar_t jl[40];
        GetWindowTextW(h, jl, 40);
        RECT jr = d->rcItem;
        draw_text(d->hDC, jl, &jr, g_ui_bold, g_colors.high_contrast ? (hot ? GetSysColor(COLOR_HIGHLIGHTTEXT) : C_TEXT) : RGB(255, 255, 255), DT_CENTER | DT_VCENTER);
        return;
    }
    BOOL stop_btn = (h == g_send && g_cur && g_cur->session.busy);
    if (stop_btn) {
        fill = dis ? C_HOVER : down ? RGB(46, 28, 31) : hot ? RGB(84, 44, 48) : RGB(66, 37, 41);
        border = dis ? C_HOVER : RGB(110, 58, 63);
        text = dis ? C_DIM : C_ERROR;
        font = g_ui_bold;
    } else if (h == g_send || h == g_appr_allow) {
        fill = dis ? C_HOVER : down ? C_ACCENT_DOWN : hot ? C_ACCENT_HOT : C_ACCENT;
        border = fill;
        text = dis ? C_DIM : RGB(255, 255, 255);
        font = g_ui_bold;
    } else if (h == g_appr_deny) {
        fill = down ? RGB(46, 28, 31) : hot ? RGB(72, 40, 44) : RGB(58, 34, 37);
        border = RGB(96, 52, 57);
        text = C_ERROR;
    } else {
        fill = dis ? C_BG : down ? C_BORDER : hot ? C_HOVER : C_PANEL;
        border = C_BORDER;
        text = dis ? C_DIM : C_TEXT;
    }
    if (g_colors.high_contrast) {   /* the system's button colours: face, text, and the highlight when it's hot */
        fill = hot || down ? C_HOVER : C_PANEL;
        border = C_TEXT;
        text = dis ? C_DIM : hot || down ? GetSysColor(COLOR_HIGHLIGHTTEXT) : C_TEXT;
    }
    HBRUSH pb = CreateSolidBrush(parent);
    FillRect(d->hDC, &d->rcItem, pb);
    DeleteObject(pb);
    fill_round(d->hDC, &d->rcItem, fill, border, S(10));
    if ((d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT)) {   /* keyboard focus: always visible */
        RECT fr = d->rcItem;
        InflateRect(&fr, -S(3), -S(3));
        HPEN pen = CreatePen(PS_SOLID, S(2) > 1 ? S(2) : 2, g_colors.high_contrast ? C_TEXT : C_ACCENT_HOT);
        HGDIOBJ op = SelectObject(d->hDC, pen), ob = SelectObject(d->hDC, GetStockObject(NULL_BRUSH));
        RoundRect(d->hDC, fr.left, fr.top, fr.right, fr.bottom, S(8), S(8));
        SelectObject(d->hDC, op); SelectObject(d->hDC, ob);
        DeleteObject(pen);
    }

    wchar_t label[128];
    GetWindowTextW(h, label, 128);
    RECT rc = d->rcItem;
    if (h == g_mode || h == g_prov || h == g_model) {   /* dropdowns: text plus a drawn chevron */
        rc.right -= S(26);
        rc.left += S(10);
        draw_chevron(d->hDC, d->rcItem.right - S(16), (rc.top + rc.bottom) / 2, S(4), 0, text);
        draw_text(d->hDC, label, &rc, font, text, DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
        return;
    }
    draw_text(d->hDC, label, &rc, font, text, DT_CENTER | DT_VCENTER);
}

static void status_text(wchar_t *buf, int n)
{
    Thread *t = g_cur;
    if (!t) { _snwprintf(buf, n, L""); return; }
    wchar_t *model = utf8_to_wide(t->model);
    const wchar_t *m = model ? model : L"";
    const wchar_t *sep = *m ? L"   \x00B7   " : L"";
    if (t->shell_running) {
        _snwprintf(buf, n, L"Running your command\x2026 %lus", (unsigned long)((GetTickCount() - t->session.turn_start) / 1000));
        buf[n - 1] = 0;
        free(model);
        return;
    }
    if (t->nqueue && t->queue_paused && !t->session.busy) {
        _snwprintf(buf, n, L"%d queued message%ls paused after the interrupt \x2014 Enter to send, Esc to discard",
                   t->nqueue, t->nqueue == 1 ? L"" : L"s");
        buf[n - 1] = 0;
        free(model);
        return;
    }
    if (t->session.agent.running) {
        if (t->session.interrupt_tick)
            _snwprintf(buf, n, t->nqueue ? L"Interrupting\x2026   \x00B7   %d queued (paused)" : L"Interrupting\x2026",
                       t->nqueue);
        else if (t->session.approval_id)
            _snwprintf(buf, n, L"Waiting for your approval%ls%ls", sep, m);
        else if (t->session.busy)
        {
            wchar_t q[40] = L"";
            if (t->nqueue) _snwprintf(q, 39, L"   \x00B7   %d queued", t->nqueue);
            q[39] = 0;
            wchar_t rn[300] = L"";   /* what's running now (roadmap 66a): a step's time so far, a command's last line, a hook */
            { char w8[400]; if (rn_words(&t->run_now, (long long)pl_now_ms(), w8, sizeof w8)) { wchar_t *w = utf8_to_wide(w8); if (w) { _snwprintf(rn, 299, L"   \x00B7   %ls", w); rn[299] = 0; free(w); } } }
            wchar_t rt[220] = L"";   /* it retries an API error (roadmap 42a): said, so the wait isn't a mystery */
            if (t->retry_line) { wchar_t *w = utf8_to_wide(t->retry_line); if (w) { _snwprintf(rt, 219, L"   \x00B7   %ls", w); rt[219] = 0; free(w); } }
            _snwprintf(buf, n, L"%ls is working\x2026 %lus%ls%ls%ls   \x00B7   Esc to interrupt%ls%ls",
                       k_prov_names[t->provider],
                       (unsigned long)((GetTickCount() - t->session.turn_start) / 1000), rn, rt, q, sep, m);
        }
        else if (!t->session.got_init)
            _snwprintf(buf, n, L"Starting %ls\x2026", k_prov_bin[t->provider]);
        else
            _snwprintf(buf, n, L"Ready%ls%ls", sep, m);
    } else if (t->session.id[0]) {
        _snwprintf(buf, n, L"Session saved \x2014 send a message to resume it%ls%ls", sep, m);
    } else {
        _snwprintf(buf, n, L"Not running \x2014 the session starts with your first message");
    }
    buf[n - 1] = 0;
    free(model);
}

static void paint_main(HDC dc, RECT *rc)
{
    RECT main = { g_sidebar_w, 0, rc->right, rc->bottom };
    fill_rect(dc, &main, C_BG);

    BOOL ro = g_cur && g_cur->session.agent.running;
    fill_round(dc, &g_rc_folder_panel, ro ? C_BG : C_PANEL, C_BORDER, S(10));
    split_paint(dc);
    if (g_cur && !IsRectEmpty(&g_rc_open)) {   /* "open in…": a box with an arrow leaving it */
        fill_round(dc, &g_rc_open, C_HOVER, C_HOVER, S(8));
        int cx = (g_rc_open.left + g_rc_open.right) / 2, cy = (g_rc_open.top + g_rc_open.bottom) / 2, r = S(5);
        HPEN pen = CreatePen(PS_SOLID, S(1) + (g_dpi >= 144), C_TEXT);
        HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        MoveToEx(dc, cx + 1, cy - r, NULL); LineTo(dc, cx - r, cy - r); LineTo(dc, cx - r, cy + r);
        LineTo(dc, cx + r, cy + r); LineTo(dc, cx + r, cy - 1);
        MoveToEx(dc, cx, cy, NULL); LineTo(dc, cx + r + 2, cy - r - 2);
        MoveToEx(dc, cx + r - 2, cy - r - 2, NULL); LineTo(dc, cx + r + 2, cy - r - 2); LineTo(dc, cx + r + 2, cy - r + 2);
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(pen);
    }
    if (g_cur && g_cur->git_repo && !IsRectEmpty(&g_rc_git)) {
        fill_round(dc, &g_rc_git, C_HOVER, C_HOVER, S(8));
        wchar_t gl[160];
        wchar_t *br = utf8_to_wide(g_cur->git_branch);
        if (g_cur->git_changed) _snwprintf(gl, 159, L"%ls  \x00B7  %d changed", br ? br : L"", g_cur->git_changed);
        else _snwprintf(gl, 159, L"%ls  \x00B7  clean", br ? br : L"");
        gl[159] = 0;
        free(br);
        { int nx = extra_dirs_count(g_cur); if (nx) { size_t at = wcslen(gl); _snwprintf(gl + at, 159 - at, L"  \x00B7  +%d repo%ls", nx, nx == 1 ? L"" : L"s"); gl[159] = 0; } }
        /* a tiny branch glyph: two dots joined by a line */
        int gx = g_rc_git.left + S(11), gy = (g_rc_git.top + g_rc_git.bottom) / 2;
        HPEN pen = CreatePen(PS_SOLID, S(1) + 1, g_cur->git_changed ? C_ATTENTION : C_GREEN);
        HGDIOBJ op = SelectObject(dc, pen);
        MoveToEx(dc, gx, gy - S(5), NULL);
        LineTo(dc, gx, gy + S(5));
        SelectObject(dc, op);
        DeleteObject(pen);
        draw_dot(dc, gx, gy - S(5), S(2), g_cur->git_changed ? C_ATTENTION : C_GREEN, FALSE);
        draw_dot(dc, gx, gy + S(5), S(2), g_cur->git_changed ? C_ATTENTION : C_GREEN, FALSE);
        RECT gt = { g_rc_git.left + S(22), g_rc_git.top, g_rc_git.right - S(8), g_rc_git.bottom };
        draw_text(dc, gl, &gt, g_small_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }

    RECT sep = { g_sidebar_w, g_sep_y, rc->right, g_sep_y + 1 };
    fill_rect(dc, &sep, C_SEP);

    BOOL focus = GetFocus() == g_input;
    fill_round(dc, &g_rc_composer, C_PANEL, focus ? C_ACCENT : C_BORDER, S(14));

    COLORREF dot = g_cur ? thread_dot(g_cur) : C_DIM;
    int cy = (g_rc_status.top + g_rc_status.bottom) / 2;
    draw_dot(dc, g_rc_status.left + S(4), cy, S(4), dot, g_cur && thread_section(g_cur) == SEC_DONE);

    wchar_t st[600];
    status_text(st, 600);
    RECT tr = g_rc_status;
    tr.left += S(16);
    BOOL notice = g_notice_tid && GetTickCount() - g_notice_tick < 12000 && thread_by_id(g_notice_tid);
    RECT left = tr;
    left.right = tr.left + (tr.right - tr.left) / 2;
    draw_text(dc, st, &left, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    BOOL flash = g_flash[0] && GetTickCount() - g_flash_tick < 3000;
    if (flash && !notice) {
        RECT nr = tr;
        nr.left = left.right + S(8);
        draw_text(dc, g_flash, &nr, g_small_bold, C_TEXT, DT_RIGHT | DT_VCENTER | DT_END_ELLIPSIS);
    } else if (notice) {
        RECT nr = tr;
        nr.left = left.right + S(8);
        draw_text(dc, g_notice, &nr, g_small_bold, C_ATTENTION, DT_RIGHT | DT_VCENTER | DT_END_ELLIPSIS);
    } else {
        wchar_t us[96] = L"";
        if (g_cur) usage_text(g_cur, us, 96, FALSE);
        const wchar_t *right_text = us[0] ? us : L"Ctrl+N new  \x00B7  Ctrl+W close  \x00B7  Ctrl+Tab switch";
        draw_text(dc, right_text, &tr, g_small_font, C_DIM, DT_RIGHT | DT_VCENTER);
        double win = g_cur ? g_cur->ctx_window : 0;
        if (g_cur && g_cur->ctx_used > 0 && win <= 0)   /* window unknown yet: Claude's defaults */
            win = strstr(g_cur->model, "[1m]") || strstr(g_cur->model_sel, "[1m]") ? 1000000 : 200000;
        if (g_cur && g_cur->ctx_used > 0 && win > 0) {   /* "Context 42%" with a small bar, left of the usage */
            int pct = (int)(g_cur->ctx_used * 100.0 / win + 0.5);
            if (pct > 100) pct = 100;
            HGDIOBJ of = SelectObject(dc, g_small_font);
            SIZE us_sz = { 0, 0 };
            GetTextExtentPoint32W(dc, right_text, (int)wcslen(right_text), &us_sz);   /* usage, or the shortcut hint */
            SelectObject(dc, of);
            COLORREF col = pct >= 90 ? C_ERROR : pct >= 75 ? C_ATTENTION : C_DIM;
            if (g_cur->ctx_own && g_cur->ctx_compact > 0)   /* it compacts by itself (roadmap 85): near that is a notice, not a danger */
                col = context_getting_full(g_cur->ctx_used, win, g_cur->ctx_compact) ? C_ATTENTION : C_DIM;
            wchar_t ct[64];
            if (g_cur->ctx_own) {   /* Claude Code's own measure: and where it compacts, or that it won't (roadmap 85) */
                char cu[96];
                context_fill_words(g_cur->ctx_used, win, g_cur->ctx_compact, cu, sizeof cu);
                _snwprintf(ct, 63, L"%ls", WT(cu));
            } else _snwprintf(ct, 63, L"Context %d%%", pct);
            ct[63] = 0;
            RECT cr = tr;
            cr.right = tr.right - us_sz.cx - S(24);
            draw_text(dc, ct, &cr, g_small_font, col, DT_RIGHT | DT_VCENTER);
            HGDIOBJ of2 = SelectObject(dc, g_small_font);
            SIZE ct_sz;
            GetTextExtentPoint32W(dc, ct, (int)wcslen(ct), &ct_sz);
            SelectObject(dc, of2);
            int bw = S(46), bh = S(5), by = (tr.top + tr.bottom) / 2 - bh / 2;
            RECT bar = { cr.right - ct_sz.cx - S(10) - bw, by, cr.right - ct_sz.cx - S(10), by + bh };
            fill_round(dc, &bar, C_BORDER, C_BORDER, bh);
            RECT fillr = bar;
            fillr.right = bar.left + MulDiv(bw, pct, 100);
            if (fillr.right > fillr.left + 1) fill_round(dc, &fillr, pct >= 75 ? col : C_GREEN, pct >= 75 ? col : C_GREEN, bh);
        }
    }

    SetRectEmpty(&g_shchip_rc);
    SetRectEmpty(&g_offer_rc);
    if (g_cur && (g_cur->nattach || g_cur->shell_ctx || g_cur->ps_text || (g_cur->offer && !g_cur->session.busy))) {
        int x = g_rc_attach.left;
        SetRectEmpty(&g_undo_rc);
        if (g_cur->ps_text) {   /* undo send */
            DWORD ms_left = 2500 - (GetTickCount() - g_cur->ps_tick);
            if ((int)ms_left < 0) ms_left = 0;
            wchar_t lab[80];
            _snwprintf(lab, 79, L"Sending in %lus\x2026   Undo", (ms_left + 999) / 1000);
            lab[79] = 0;
            HGDIOBJ of = SelectObject(dc, g_ui_bold);
            SIZE sz;
            GetTextExtentPoint32W(dc, lab, (int)wcslen(lab), &sz);
            SelectObject(dc, of);
            SetRect(&g_undo_rc, x, g_rc_attach.top, x + sz.cx + S(32), g_rc_attach.bottom);
            fill_round(dc, &g_undo_rc, C_PANEL, C_ACCENT, S(10));
            RECT ur = { x + S(16), g_rc_attach.top, g_undo_rc.right - S(12), g_rc_attach.bottom };
            draw_text(dc, lab, &ur, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            x = g_undo_rc.right + S(8);
        }
        if (g_cur->offer && !g_cur->session.busy && (g_cur->offer >= 2 || g_cur->last_text)) {   /* Retry / Continue / send review */
            wchar_t lab_buf[200];
            const wchar_t *lab = g_cur->offer == 2 ? L"\x25B8  Continue" : L"\x21BB  Retry last message";
            if (g_cur->offer == 5) {   /* the loop's chip: a plan to approve, or a loop the restart paused */
                Loop *L5 = loop_by_id(g_cur->loop_id);
                wcscpy(lab_buf, L5 && L5->state == LS_PAUSED && strstr(L5->why, "restarted") ? L"\x25B8  Resume the loop" : L"\x25B8  Approve the plan and execute");
                lab = lab_buf;
            }
            if (g_cur->offer == 6) { wcscpy(lab_buf, g_cur->offer_label); lab = lab_buf; }
            if (g_cur->offer == 4) {
                int pct = g_cur->ctx_window > 0 ? (int)(g_cur->ctx_used * 100.0 / g_cur->ctx_window + 0.5) : 80;
                if (g_cur->ctx_own && g_cur->ctx_compact > 0)   /* it will compact by itself soon (roadmap 85): now, if you'd rather */
                    _snwprintf(lab_buf, 199, L"Context %d%% full, compacts at %d%% \x2014 Compact now", pct, (int)(g_cur->ctx_compact * 100.0 / g_cur->ctx_window + 0.5));
                else if (g_cur->ctx_own && g_cur->ctx_compact < 0)   /* it won't compact by itself (roadmap 86: Ctrl+K, Where Claude Code compacts, turns it on) */
                    _snwprintf(lab_buf, 199, L"Context %d%% full, auto-compact is off \x2014 Compact now", pct);
                else _snwprintf(lab_buf, 199, compact_native(g_cur) ? L"Context %d%% full \x2014 Compact" : L"Context %d%% full \x2014 continue in a fresh thread", pct);
                lab_buf[199] = 0;
                lab = lab_buf;
            }
            if (g_cur->offer == 3) {
                Thread *o = thread_by_uid(g_cur->review_of);
                _snwprintf(lab_buf, 199, L"\x21A9  Send feedback to \x201C%.40ls\x201D", o ? WT(o->title) : L"the original thread");
                lab_buf[199] = 0;
                lab = lab_buf;
            }
            HGDIOBJ of = SelectObject(dc, g_ui_bold);
            SIZE sz;
            GetTextExtentPoint32W(dc, lab, (int)wcslen(lab), &sz);
            SelectObject(dc, of);
            int cw = sz.cx + S(52);
            SetRect(&g_offer_rc, x, g_rc_attach.top, x + cw, g_rc_attach.bottom);
            fill_round(dc, &g_offer_rc, C_ACCENT, C_ACCENT, S(10));
            RECT ct = { x + S(14), g_rc_attach.top, x + cw - S(30), g_rc_attach.bottom };
            draw_text(dc, lab, &ct, g_ui_bold, RGB(255, 255, 255), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SetRect(&g_offer_x, x + cw - S(26), g_rc_attach.top + S(7), x + cw - S(6), g_rc_attach.bottom - S(7));
            draw_cross(dc, (g_offer_x.left + g_offer_x.right) / 2, (g_offer_x.top + g_offer_x.bottom) / 2, S(3), RGB(255, 236, 228));
            x += cw + S(8);
        }
        if (g_cur->shell_ctx) {   /* "Output of npm test": goes with the next message */
            wchar_t lab[200], *wc = utf8_to_wide(g_cur->shell_ctx_cmd ? g_cur->shell_ctx_cmd : "");
            _snwprintf(lab, 199, !wcsncmp(wc ? wc : L"", L"pasted text", 11) ? L"Pasted text  %ls" : L"Output of  %ls",
                       wc ? (!wcsncmp(wc, L"pasted text", 11) ? wc + 12 : wc) : L"");
            lab[199] = 0;
            free(wc);
            HGDIOBJ of = SelectObject(dc, g_small_font);
            SIZE sz;
            GetTextExtentPoint32W(dc, lab, (int)wcslen(lab), &sz);
            SelectObject(dc, of);
            int cw = sz.cx + S(52);
            if (cw > S(320)) cw = S(320);
            SetRect(&g_shchip_rc, x, g_rc_attach.top, x + cw, g_rc_attach.bottom);
            fill_round(dc, &g_shchip_rc, C_PANEL, C_TOOL, S(10));
            RECT ct = { x + S(12), g_rc_attach.top, x + cw - S(30), g_rc_attach.bottom };
            draw_text(dc, lab, &ct, g_small_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            SetRect(&g_shchip_x, x + cw - S(26), g_rc_attach.top + S(7), x + cw - S(6), g_rc_attach.bottom - S(7));
            draw_cross(dc, (g_shchip_x.left + g_shchip_x.right) / 2, (g_shchip_x.top + g_shchip_x.bottom) / 2, S(3), C_DIM);
            x += cw + S(8);
        }
        for (int i = 0; i < g_cur->nattach && i < 6; i++) {
            wchar_t lab[MAX_PATH + 40], *name;
            wchar_t full[MAX_PATH];
            utf8_to_wbuf(g_cur->attach[i], full, MAX_PATH);
            name = (wchar_t *)path_basename(full);
            if (g_cur->att_w[i] > 0) _snwprintf(lab, MAX_PATH + 39, L"Image %d  \x00B7  %d\x00D7%d", i + 1, g_cur->att_w[i], g_cur->att_h[i]);
            else _snwprintf(lab, MAX_PATH + 39, L"%ls", name);
            lab[MAX_PATH + 39] = 0;
            HGDIOBJ of = SelectObject(dc, g_small_font);
            SIZE sz;
            GetTextExtentPoint32W(dc, lab, (int)wcslen(lab), &sz);
            SelectObject(dc, of);
            int cw = sz.cx + S(52);
            if (cw > S(260)) cw = S(260);
            SetRect(&g_chip_rc[i], x, g_rc_attach.top, x + cw, g_rc_attach.bottom);
            fill_round(dc, &g_chip_rc[i], C_PANEL, C_BORDER, S(10));
            RECT chip_tr = { x + S(12), g_rc_attach.top, x + cw - S(30), g_rc_attach.bottom };
            draw_text(dc, lab, &chip_tr, g_small_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            SetRect(&g_chip_x[i], x + cw - S(26), g_rc_attach.top + S(7), x + cw - S(6), g_rc_attach.bottom - S(7));
            draw_cross(dc, (g_chip_x[i].left + g_chip_x[i].right) / 2, (g_chip_x[i].top + g_chip_x[i].bottom) / 2, S(3), C_DIM);
            x += cw + S(8);
        }
    }
    if (g_cur && g_cur->session.approval_id) {
        fill_round(dc, &g_rc_approval, C_PANEL, C_ATTENTION, S(14));
        RECT t1 = { g_rc_approval.left + S(16), g_rc_approval.top + S(10), g_rc_approval.right - S(340), g_rc_approval.top + S(32) };
        wchar_t at[96];
        BOOL cplan = g_cur->tn.appr.id && g_cur->tn.appr.plan;   /* Claude's plan (roadmap 40a), Codex's (80) */
        BOOL mcp_run = g_cur->provider == PROV_CODEX && g_cur->tn.appr.id && g_cur->tn.appr.mcp;
        _snwprintf(at, 95, g_cur->session.q_kind == 1 ? L"%ls asks" : g_cur->session.q_kind == 2 || cplan ? L"%ls wants you to approve a plan"
                         : g_cur->session.approval_file ? L"%ls wants to change files" : IS_ACP(g_cur->provider) ? L"%ls wants permission"
                         : mcp_run ? L"%ls wants to run an MCP tool"   /* (roadmap 79) */
                                                                             : L"%ls wants to run a command", k_prov_names[g_cur->provider]);
        at[95] = 0;
        draw_text(dc, at, &t1, g_ui_bold, C_ATTENTION, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        {   /* keys, and (for commands) "always allow <rule> in this project" */
            HGDIOBJ of = SelectObject(dc, g_ui_bold);
            SIZE tsz;
            GetTextExtentPoint32W(dc, at, (int)wcslen(at), &tsz);
            SelectObject(dc, of);
            RECT kr = { t1.left + tsz.cx + S(14), t1.top, t1.right, t1.bottom };
            draw_text(dc, g_cur->session.q_kind == 1 ? L"Alt+A  \x00B7  Alt+Y  \x00B7  Alt+S skip" : cplan ? (g_cur->tn.appr.plan_mode[0] ? L"Alt+A  \x00B7  Alt+Y  \x00B7  Alt+D" : L"Alt+A  \x00B7  Alt+D")
                      : mcp_run ? (g_cur->tn.appr.no_always ? L"Alt+A allow  \x00B7  Alt+D deny" : L"Alt+A allow  \x00B7  Alt+Y for this thread  \x00B7  Alt+D deny")
                      : L"Alt+A allow  \x00B7  Alt+Y always  \x00B7  Alt+D deny",
                      &kr, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            SetRectEmpty(&g_rc_allowrule);
            if (!g_cur->session.approval_file && !g_cur->session.q_kind && !cplan && !mcp_run && g_cur->session.approval_text) {   /* (a plan, an MCP tool: no rule) */
                char rule[120];
                allow_rule_for(g_cur->session.approval_text, rule, sizeof rule);
                if (rule[0]) {
                    wchar_t lab[200], *wr = utf8_to_wide(rule);
                    _snwprintf(lab, 199, L"Always allow \x201C%ls\x201D in this project", wr ? wr : L"");
                    lab[199] = 0;
                    free(wr);
                    RECT ab;
                    GetWindowRect(g_appr_allow, &ab);
                    POINT ap = { ab.left, ab.bottom };
                    ScreenToClient(g_hwnd, &ap);
                    HGDIOBJ of2 = SelectObject(dc, g_small_font);
                    SIZE lsz;
                    GetTextExtentPoint32W(dc, lab, (int)wcslen(lab), &lsz);
                    SelectObject(dc, of2);
                    SetRect(&g_rc_allowrule, ap.x - S(20) - lsz.cx, g_rc_approval.bottom - S(24), ap.x - S(20), g_rc_approval.bottom - S(6));
                    draw_text(dc, lab, &g_rc_allowrule, g_small_font, C_ACCENT, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                }
            }
        }
        wchar_t *what = utf8_to_wide(g_cur->session.approval_text ? g_cur->session.approval_text : "");
        if (what) for (wchar_t *q = what; *q; q++) if (*q == L'\n' || *q == L'\r') *q = L' ';
        RECT t2 = { t1.left, t1.bottom, t1.right, g_rc_approval.bottom - S(10) };
        HFONT mono = CreateFontW(-MulDiv(9, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                 CLEARTYPE_QUALITY, FIXED_PITCH, g_mono_face);
        draw_text(dc, what ? what : L"", &t2, mono, C_TEXT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        DeleteObject(mono);
        free(what);
    }
}

static void main_paint_cb(HDC dc, RECT *rc) { paint_main(dc, rc); }

HWND make(DWORD ex, const wchar_t *cls, const wchar_t *text, DWORD style, int id, HFONT font)
{
    HWND h = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
                             g_hwnd, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (font) SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    return h;
}

int font_height(HFONT f)
{
    HDC dc = GetDC(g_hwnd);
    HGDIOBJ o = SelectObject(dc, f);
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, o);
    ReleaseDC(g_hwnd, dc);
    return tm.tmHeight;
}

/* Move/resize a control and repaint all of it. MoveWindow keeps the old pixels and repaints only
 * newly exposed parts, so an owner-drawn button that grows kept a stale image of its smaller self
 * (with its old chevron) at its left edge. */
static void place(HWND h, int x, int y, int w, int ht)
{
    if (!h) return;
    SetWindowPos(h, NULL, x, y, w, ht, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
    InvalidateRect(h, NULL, TRUE);
}

/* The message box's line height: an edit control spaces lines by the font's tmHeight. */
int composer_line_h(void)
{
    static int cached, cached_dpi;
    if (g_line_h_reset) { cached = 0; g_line_h_reset = 0; }
    if (cached && cached_dpi == g_dpi) return cached;
    HDC dc = GetDC(g_hwnd);
    HGDIOBJ of = SelectObject(dc, g_ui_font);
    TEXTMETRICW tm;
    int h = GetTextMetricsW(dc, &tm) ? tm.tmHeight : font_height(g_ui_font);
    SelectObject(dc, of);
    ReleaseDC(g_hwnd, dc);
    cached = h;
    cached_dpi = g_dpi;
    return h;
}

void layout(void)
{
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    int W = rc.right, H = rc.bottom;
    g_sidebar_w = S(g_sidebar_pref);
    if (W - g_sidebar_w < S(720)) g_sidebar_w = W - S(720);   /* keep the main area usable */
    if (g_sidebar_w < S(200)) g_sidebar_w = S(200);
    if (g_focus_mode) g_sidebar_w = 0;   /* F11: the conversation gets the window */
    ShowWindow(g_sidebar, g_focus_mode ? SW_HIDE : SW_SHOW);
    ShowWindow(g_tabs, g_focus_mode ? SW_HIDE : SW_SHOW);
    int x0 = g_sidebar_w;
    int tabs_h = g_focus_mode ? 0 : S(40);
    int m = S(16), gap = S(8), row = S(34);
    int browse_w = S(84), mode_w = S(126), start_w = S(104), prov_w = S(118), model_w = S(172);   /* prov: "OpenCode", "Qwen Code" whole */

    MoveWindow(g_sidebar, 0, 0, g_sidebar_w, H, TRUE);
    MoveWindow(g_tabs, x0, 0, W - x0, tabs_h, TRUE);

    int y = tabs_h + S(10), x = x0 + m;
    int folder_w = W - x0 - 2 * m - browse_w - prov_w - model_w - mode_w - start_w - 5 * gap;
    if (folder_w < S(120)) folder_w = S(120);
    SetRect(&g_rc_folder_panel, x, y, x + folder_w, y + row);
    int fh = font_height(g_ui_font);
    int git_w = 0;
    if (g_cur && g_cur->git_repo) {   /* "main · 3 changed" on the right of the folder box */
        wchar_t gl[160];
        wchar_t *br = utf8_to_wide(g_cur->git_branch);
        if (g_cur->git_changed) _snwprintf(gl, 159, L"%ls  \x00B7  %d changed", br ? br : L"", g_cur->git_changed);
        else _snwprintf(gl, 159, L"%ls  \x00B7  clean", br ? br : L"");
        gl[159] = 0;
        free(br);
        { int nx = extra_dirs_count(g_cur); if (nx) { size_t at = wcslen(gl); _snwprintf(gl + at, 159 - at, L"  \x00B7  +%d repo%ls", nx, nx == 1 ? L"" : L"s"); gl[159] = 0; } }
        HDC dc = GetDC(g_hwnd);
        HGDIOBJ of = SelectObject(dc, g_small_font);
        SIZE sz;
        GetTextExtentPoint32W(dc, gl, (int)wcslen(gl), &sz);
        SelectObject(dc, of);
        ReleaseDC(g_hwnd, dc);
        git_w = sz.cx + S(36);
        if (git_w > folder_w / 2) git_w = folder_w / 2;
        SetRect(&g_rc_git, x + folder_w - git_w - S(4), y + S(4), x + folder_w - S(4), y + row - S(4));
    } else SetRectEmpty(&g_rc_git);
    int open_w = S(30);   /* the "open in…" button, at the far right of the folder box */
    SetRect(&g_rc_open, x + folder_w - open_w - S(4), y + S(4), x + folder_w - S(4), y + row - S(4));
    if (!IsRectEmpty(&g_rc_git)) OffsetRect(&g_rc_git, -(open_w + S(4)), 0);
    place(g_folder, x + S(12), y + (row - fh) / 2, folder_w - S(24) - git_w - open_w - S(4), fh);
    x += folder_w + gap;
    place(g_browse, x, y, browse_w, row); x += browse_w + gap;
    place(g_prov, x, y, prov_w, row);     x += prov_w + gap;
    place(g_model, x, y, model_w, row);   x += model_w + gap;
    place(g_mode, x, y, mode_w, row);     x += mode_w + gap;
    place(g_start, x, y, start_w, row);
    g_sep_y = y + row + S(10);

    int status_h = S(28), comp_h = S(92);
    {   /* grows with the text (or the height you dragged it to), up to a third of the window */
        int line_h = composer_line_h(), want;
        if (g_composer_pref) want = S(g_composer_pref);
        else want = g_composer_lines * line_h + S(24) + S(6);
        int mx = H / 3;
        if (want > mx && !g_composer_pref) want = mx;
        if (want > H / 2) want = H / 2;
        if (want > comp_h) comp_h = want;
    }
    SetRect(&g_rc_status, x0 + m + S(4), H - status_h, W - m - S(4), H - S(4));
    SetRect(&g_rc_composer, x0 + m, H - status_h - comp_h, W - m, H - status_h);
    int send_w = S(80), send_h = S(36);
    place(g_send, g_rc_composer.right - S(10) - send_w, g_rc_composer.bottom - S(10) - send_h, send_w, send_h);
    place(g_input, g_rc_composer.left + S(14), g_rc_composer.top + S(12),
               (g_rc_composer.right - g_rc_composer.left) - S(14) - send_w - S(24), comp_h - S(24));

    int bottom_limit = g_rc_composer.top;
    if (g_cur && (g_cur->nattach || g_cur->shell_ctx || g_cur->ps_text || (g_cur->offer && !g_cur->session.busy))) {   /* chips sit just above the composer */
        SetRect(&g_rc_attach, x0 + m, g_rc_composer.top - S(8) - S(34), W - m, g_rc_composer.top - S(8));
        bottom_limit = g_rc_attach.top;
    } else {
        SetRectEmpty(&g_rc_attach);
    }
    if (g_cur && g_cur->session.approval_id) {
        int ah = S(66);
        SetRect(&g_rc_approval, x0 + m, bottom_limit - S(10) - ah, W - m, bottom_limit - S(10));
        int bh = S(34), by = g_rc_approval.top + (ah - bh) / 2, bx = g_rc_approval.right - S(12);
        int w_deny = S(84), w_always = S(116), w_allow = S(84), bgap = S(8);
        if (g_cur->tn.appr.id && g_cur->tn.appr.plan) { w_deny = S(124); w_always = S(220); }   /* Claude's plan: "Keep planning", "Approve, then accept edits" */
        bx -= w_deny;   place(g_appr_deny, bx, by, w_deny, bh);
        bx -= bgap + w_always; place(g_appr_always, bx, by, w_always, bh);
        bx -= bgap + w_allow;  place(g_appr_allow, bx, by, w_allow, bh);
        bottom_limit = g_rc_approval.top;
    } else {
        SetRectEmpty(&g_rc_approval);
    }
    int top = g_sep_y + 1, bottom = bottom_limit - S(10);
    if (bottom - top < S(40)) bottom = top + S(40);
    SetRect(&g_rc_transcript, x0 + m + S(8), top, W - S(4), bottom);
    if (split_ok()) {   /* two panes, each with a header strip */
        for (int k = 0; k < 2; k++) {
            Thread *pt2 = k ? g_split_b : g_split_a;
            RECT pr;
            pane_rect(k, &pr);
            SetRect(&g_split_hdr[k], pr.left, pr.top - S(30), pr.right, pr.top - S(4));
            if (pt2->view.edit) {
                BOOL was_bottom = IsWindowVisible(pt2->view.edit) && edit_at_bottom(pt2->view.edit);
                MoveWindow(pt2->view.edit, pr.left, pr.top, pr.right - pr.left, pr.bottom - pr.top, TRUE);
                if (was_bottom) SendMessageW(pt2->view.edit, WM_VSCROLL, SB_BOTTOM, 0);
            }
        }
        SetRect(&g_split_close, g_split_hdr[1].right - S(26), g_split_hdr[1].top + S(3), g_split_hdr[1].right - S(4), g_split_hdr[1].bottom - S(3));
    } else if (g_cur && g_cur->view.edit) {
        BOOL was_bottom = IsWindowVisible(g_cur->view.edit) && edit_at_bottom(g_cur->view.edit);
        MoveWindow(g_cur->view.edit, g_rc_transcript.left, g_rc_transcript.top,
                   g_rc_transcript.right - g_rc_transcript.left, g_rc_transcript.bottom - g_rc_transcript.top, TRUE);
        if (was_bottom) SendMessageW(g_cur->view.edit, WM_VSCROLL, SB_BOTTOM, 0);
    }
    if (g_findbar && IsWindowVisible(g_findbar)) find_place();
    if (g_jump && IsWindowVisible(g_jump)) jump_place();
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void cycle_tab(int dir)
{
    if (g_ntabs < 2 || !g_cur) return;
    int i = tab_index(g_cur);
    thread_select(g_tabs_list[(i + dir + g_ntabs) % g_ntabs]);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_msg_taskbar_created && msg == g_msg_taskbar_created) { taskbar_init(); return 0; }
    if (g_msg_tray_created && msg == g_msg_tray_created) {   /* Explorer restarted: the tray icon is gone */
        g_tray_added = FALSE;
        if (g_close_to_tray) tray_ensure();
        return 0;
    }
    switch (msg) {
    case WM_CREATE: {
        g_hwnd = hwnd;
        g_msg_taskbar_created = RegisterWindowMessageW(L"TaskbarButtonCreated");
        PostMessageW(hwnd, WM_APP + 7, 0, 0);   /* in case the button already exists */
        HDC dc = GetDC(hwnd);
        g_dpi = GetDeviceCaps(dc, LOGPIXELSY);
        ReleaseDC(hwnd, dc);
        dark_titlebar(hwnd);

        if (font_exists(L"Cascadia Mono")) wcscpy(g_mono_face, L"Cascadia Mono");
        {   /* C3CODE_MONO_FONT overrides the code font, e.g. "JetBrains Mono" */
            wchar_t env[LF_FACESIZE];
            DWORD n = GetEnvironmentVariableW(L"C3CODE_MONO_FONT", env, LF_FACESIZE);
            if (n > 0 && n < LF_FACESIZE && font_exists(env)) wcscpy(g_mono_face, env);
        }
        make_ui_fonts();
        contrast_apply();   /* the palette (dark, or Windows' high contrast) and its brushes (ui/contrast.c) */
        g_brand_icon = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, S(24), S(24), 0);

        g_sidebar = make(0, L"C3Sidebar", NULL, 0, ID_SIDEBAR, NULL);
        g_tabs    = make(0, L"C3Tabs", NULL, 0, ID_TABS, NULL);
        g_folder  = make(0, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, ID_FOLDER, g_ui_font);
        g_browse  = make(0, L"BUTTON", L"Browse\x2026", BS_OWNERDRAW | WS_TABSTOP, ID_BROWSE, NULL);
        g_prov    = make(0, L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, ID_PROV, NULL);
        g_model   = make(0, L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, ID_MODEL, NULL);
        g_mode    = make(0, L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, ID_MODE, NULL);
        g_start   = make(0, L"BUTTON", L"Start", BS_OWNERDRAW | WS_TABSTOP, ID_START, NULL);
        g_send    = make(0, L"BUTTON", L"Send", BS_OWNERDRAW | WS_TABSTOP, ID_SEND, NULL);
        g_input   = make(0, L"EDIT", NULL, ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_TABSTOP, ID_INPUT, g_input_font);
        dark_control(g_input);
        SetWindowSubclass(g_input, input_proc, 1, 0);
        SetWindowSubclass(g_browse, button_proc, 2, 0);
        SetWindowSubclass(g_mode, button_proc, 3, 0);
        SetWindowSubclass(g_start, button_proc, 4, 0);
        SetWindowSubclass(g_send, button_proc, 5, 0);
        SetWindowSubclass(g_prov, button_proc, 6, 0);
        SetWindowSubclass(g_model, button_proc, 10, 0);
        g_appr_allow  = make(0, L"BUTTON", L"Allow", BS_OWNERDRAW, ID_APPR_ALLOW, NULL);
        g_appr_always = make(0, L"BUTTON", L"Always allow", BS_OWNERDRAW, ID_APPR_ALWAYS, NULL);
        g_appr_deny   = make(0, L"BUTTON", L"Deny", BS_OWNERDRAW, ID_APPR_DENY, NULL);
        SetWindowSubclass(g_appr_allow, button_proc, 7, 0);
        SetWindowSubclass(g_appr_always, button_proc, 8, 0);
        SetWindowSubclass(g_appr_deny, button_proc, 9, 0);
        ShowWindow(g_appr_allow, SW_HIDE);
        ShowWindow(g_appr_always, SW_HIDE);
        ShowWindow(g_appr_deny, SW_HIDE);
        find_create();
        slash_create();
        g_jump = CreateWindowExW(0, L"BUTTON", L"\x2193  New output", WS_CHILD | WS_CLIPSIBLINGS | BS_OWNERDRAW, 0, 0, 10, 10,
                                 hwnd, (HMENU)(INT_PTR)ID_JUMP, GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(g_jump, button_proc, 11, 0);
        DragAcceptFiles(hwnd, TRUE);   /* files dropped anywhere on the window go into the composer */
        acc_label(g_input, NULL, L"Message to the agent");   /* screen readers (ui/accessible.c): names for what has none */
        acc_label(g_folder, NULL, L"Folder");
        acc_label(g_prov, L"Agent: ", NULL);
        acc_label(g_model, L"Model: ", NULL);
        acc_label(g_mode, L"Mode: ", NULL);
        acc_init();   /* the announcer: what the status bar says, a turn that ended, a thread that needs you */
        layout();

        /* restore threads, or start with a fresh one */
        g_loading = TRUE;
        load_index();
        contrast_apply();   /* again: the settings (high contrast: follow Windows, always, never) are known now */
        remote_threads_start();   /* threads on c3code servers: follow them (features/remote_thread.c) */
        publish_start();   /* threads shared with the team: go on sending them (features/publish.c) */
        team_ui_start();   /* an agent team moves on its own (features/team.c) */
        trace_export_ui_start();   /* traces sent where you chose (features/trace_export_ui.c) */
        goal_ui_start();   /* a goal that was running goes on after a restart (features/goal.c) */
        packs_start();     /* team packs: a newer version, once a day (features/packs.c) */
        if (_wcsicmp(g_ui_face, L"Segoe UI") || g_ui_scale != 100) apply_fonts();   /* saved font settings */
        hotkey_register();
        if (g_close_to_tray) tray_ensure();
        g_msg_tray_created = RegisterWindowMessageW(L"TaskbarCreated");
        g_loading = FALSE;
        Thread *start = g_cur;
        g_cur = NULL;
        if (!start && g_ntabs) start = g_tabs_list[0];
        if (!start) {
            wchar_t cwd[MAX_PATH];
            GetCurrentDirectoryW(MAX_PATH, cwd);
            start = thread_new(cwd, 0, PROV_CLAUDE);
        }
        if (start->stashed || start->archived) { tab_open(start); }
        thread_select(start);
        SetTimer(hwnd, TIMER_TICK, 1000, NULL);
        return 0;
    }
    case WM_SETTINGCHANGE: case WM_SYSCOLORCHANGE:   /* Windows' high contrast switched, or its colours changed: follow (ui/contrast.c) */
        contrast_apply();
        break;
    case WM_SIZE:
        layout();
        slash_hide();
        SetTimer(hwnd, TIMER_REFLOW, 250, NULL);
        return 0;
    case WM_MOVE:
        slash_hide();
        break;
    case WM_EXITSIZEMOVE:
        save_index();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lp;
        mmi->ptMinTrackSize.x = S(1000);
        mmi->ptMinTrackSize.y = S(480);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        buffered_paint(hwnd, main_paint_cb);
        return 0;
    case WM_ACTIVATEAPP:
        away_changed(wp != 0);   /* the "while you were away" digest */
        break;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE && g_cur && g_cur->unread) { g_cur->unread = FALSE; invalidate_chrome(); }
        if (LOWORD(wp) != WA_INACTIVE && g_cur) git_refresh(g_cur, FALSE);   /* you may have committed meanwhile */
        break;
    case WM_SETFOCUS:
        SetFocus(g_input);
        return 0;
    case WM_LBUTTONDOWN: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (p.x >= g_rc_composer.left && p.x < g_rc_composer.right && p.y >= g_rc_composer.top - S(7) && p.y < g_rc_composer.top + S(2)) {
            g_comp_dragging = TRUE;   /* resize the message box by its top edge */
            SetCapture(hwnd);
            return 0;
        }
        if (g_cur && g_cur->ps_text && PtInRect(&g_undo_rc, p)) { pending_send_undo(g_cur); return 0; }
        if (g_cur && g_cur->shell_ctx && PtInRect(&g_shchip_x, p)) { shell_ctx_clear(g_cur); return 0; }
        if (g_cur && g_cur->offer && PtInRect(&g_offer_rc, p)) {
            Thread *t = g_cur;
            if (PtInRect(&g_offer_x, p)) { t->offer = 0; update_attach_ui(); return 0; }
            int what = t->offer;
            t->offer = 0;
            if (what == 6) { if (t->offer_fn) t->offer_fn(t); }   /* a feature's chip (offer_set) */
            else if (what == 5) { Loop *L5 = loop_by_id(t->loop_id); if (L5) loop_pause_resume(L5); }
            else if (what == 4) compact_start(t);
            else if (what == 3) send_review_back(t);
            else if (what == 2) send_text(t, "Please continue from where you stopped.", NULL, NULL);
            else if (t->last_text) {
                char *txt = xstrdup(t->last_text), *imgs = t->last_images ? xstrdup(t->last_images) : NULL;
                send_text(t, txt, imgs, NULL);
                free(txt);
                free(imgs);
            }
            update_attach_ui();
            SetFocus(g_input);
            return 0;
        }
        if (g_cur && PtInRect(&g_rc_attach, p)) {   /* chips: x removes, the rest opens the image */
            for (int i = 0; i < g_cur->nattach; i++) {
                if (PtInRect(&g_chip_x[i], p)) { attach_remove(g_cur, i); return 0; }
                if (PtInRect(&g_chip_rc[i], p)) {
                    wchar_t w[MAX_PATH];
                    utf8_to_wbuf(g_cur->attach[i], w, MAX_PATH);
                    ShellExecuteW(hwnd, L"open", w, NULL, NULL, SW_SHOWNORMAL);
                    return 0;
                }
            }
        }
        if (split_ok() && PtInRect(&g_split_close, p)) { split_close(); return 0; }
        if (g_cur && g_cur->session.approval_id && !IsRectEmpty(&g_rc_allowrule) && PtInRect(&g_rc_allowrule, p)) {   /* remember, then allow */
            char rule[120];
            allow_rule_for(g_cur->session.approval_text, rule, sizeof rule);
            allow_add(g_cur, rule);
            char line[300];
            snprintf(line, sizeof line, "Added `%s` to this project's allowed commands (right-click the project to review them).", rule);
            log_c3(g_cur, "info", line);
            approval_answer(g_cur, 0);
            return 0;
        }
        if (split_ok() && (PtInRect(&g_split_hdr[0], p) || PtInRect(&g_split_hdr[1], p))) {
            thread_select(PtInRect(&g_split_hdr[0], p) ? g_split_a : g_split_b);
            return 0;
        }
        if (g_cur && PtInRect(&g_rc_open, p)) {
            POINT sp = { g_rc_open.left, g_rc_open.bottom + S(4) };
            ClientToScreen(hwnd, &sp);
            open_project_menu(g_cur, sp);
            return 0;
        }
        if (g_cur && g_cur->git_repo && PtInRect(&g_rc_git, p)) {
            POINT sp = { g_rc_git.left, g_rc_git.bottom + S(4) };
            ClientToScreen(hwnd, &sp);
            git_menu(g_cur, sp);
            return 0;
        }
        if (PtInRect(&g_rc_status, p) && p.x > (g_rc_status.left + g_rc_status.right) / 2 &&
            !(g_notice_tid && GetTickCount() - g_notice_tick < 12000) && g_cur && (g_cur->tokens_total > 0 || g_cur->cost_total > 0)) {
            usage_open();
            return 0;
        }
        if (PtInRect(&g_rc_status, p) && g_notice_tid && GetTickCount() - g_notice_tick < 12000) {
            Thread *t = thread_by_id(g_notice_tid);
            g_notice_tid = 0;
            if (t) thread_select(t);
            InvalidateRect(hwnd, &g_rc_status, FALSE);
        }
        return 0;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        HWND ctl = (HWND)lp;
        BOOL ro = (ctl == g_folder && g_cur && g_cur->session.agent.running);
        SetTextColor(dc, ro ? C_DIM : C_TEXT);
        SetBkColor(dc, ro ? C_BG : C_PANEL);
        return (LRESULT)(ro ? g_br_bg : g_br_panel);
    }
    case WM_DRAWITEM:
        draw_button((const DRAWITEMSTRUCT *)lp);
        return TRUE;
    case WM_NOTIFY: {
        NMHDR *nh = (NMHDR *)lp;
        if (nh->code == EN_LINK) {
            ENLINK *el = (ENLINK *)lp;
            if (el->msg == WM_SETCURSOR) { SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_HAND)); return TRUE; }
            if (el->msg == WM_LBUTTONUP && el->chrg.cpMax - el->chrg.cpMin < 2000) {
                wchar_t url[2048];
                TEXTRANGEW tr = { el->chrg, url };
                SendMessageW(nh->hwndFrom, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
                if (!wcsncmp(url, L"http://", 7) || !wcsncmp(url, L"https://", 8))
                    ShellExecuteW(hwnd, L"open", url, NULL, NULL, SW_SHOWNORMAL);
                else
                    open_path(g_cur, url);   /* a file path c3code linked */
            }
        }
        break;
    }
    case WM_TIMER:
        if (wp == TIMER_TICK) {
            static int ticks;
            if (any_busy() || ++ticks % 30 == 0 || (g_cur && g_cur->shell_running)) invalidate_chrome();
            if (ticks % 600 == 0) agent_health_tick();   /* the sign-in: once a day (features/agent_health_ui.c) */
            for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->session.interrupt_tick) interrupt_watchdog(g_threads[i]);
            for (int i = 0; i < g_nthreads; i++) dispatch_queue(g_threads[i]);   /* safety net */
            for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->session.agent.running) turn_tick(&g_threads[i]->tn);   /* (an MCP server being signed in: roadmap 54a) */
            for (int i = 0; i < g_nthreads; i++) {
                Thread *rt = g_threads[i];
                if (rt->session.restart_pending && !rt->session.busy) {
                    rt->session.restart_pending = FALSE;
                    if (rt->session.agent.running && (rt->provider == PROV_CLAUDE || rt->provider == PROV_CODEX)) {   /* (Codex: its other repositories, roadmap 100) */ rt->session.quiet_stop = TRUE; agent_stop(rt); }
                }
            }
            if (g_notice_tid && GetTickCount() - g_notice_tick > 12000) { g_notice_tid = 0; InvalidateRect(hwnd, &g_rc_status, FALSE); }
            if (g_flash[0] && GetTickCount() - g_flash_tick > 3000) { g_flash[0] = 0; InvalidateRect(hwnd, &g_rc_status, FALSE); }
            if (g_cur && g_cur->session.busy) InvalidateRect(g_input, NULL, FALSE);
        } else if (wp == TIMER_LOOP) {
            loop_tick();
        } else if (wp == TIMER_SEND) {
            pending_send_tick();
        } else if (wp == TIMER_FINDHL) {
            find_highlight_all();
        } else if (wp == TIMER_TIP) {
            tip_show_now();
        } else if (wp == TIMER_DRAFT) {
            KillTimer(hwnd, TIMER_DRAFT);
            if (g_cur) { save_draft(g_cur); save_index(); }
        } else if (wp == TIMER_STREAM) {
            stream_tick();
        } else if (wp == TIMER_REFLOW) {
            KillTimer(hwnd, TIMER_REFLOW);
            if (g_cur && g_cur->view.edit) {
                g_output = g_cur->view.edit;
                if (abs(out_width_twips() - g_cur->view.rendered_width) > TW(40) || g_cur->view.rendered_gen != g_render_gen ||
                    g_cur->view.rendered_zoom != g_zoom)
                    thread_render_all(g_cur);
            }
            if (split_ok()) split_show();   /* the other pane too */
            /* other threads re-flow when they are next shown */
        }
        return 0;
    case WM_COMMAND:
        if ((HWND)lp == g_input) {
            WORD code = HIWORD(wp);
            if (code == EN_CHANGE) {
                InvalidateRect(g_input, NULL, TRUE);
                int lines = (int)SendMessageW(g_input, EM_GETLINECOUNT, 0, 0);   /* wrapped lines: grow or shrink */
                if (lines < 1) lines = 1;
                if (lines != g_composer_lines) {
                    g_composer_lines = lines;
                    if (!g_composer_pref) {
                        layout();
                        RECT er;   /* grown enough to show everything: make sure the first line isn't scrolled away */
                        GetClientRect(g_input, &er);
                        if (lines * composer_line_h() <= er.bottom) {
                            SendMessageW(g_input, WM_VSCROLL, SB_TOP, 0);
                            SendMessageW(g_input, EM_SCROLLCARET, 0, 0);
                        }
                    }
                }
                if (!g_hist_setting) SetTimer(hwnd, TIMER_DRAFT, 2000, NULL);
                if (!g_hist_setting && g_cur) g_cur->hist_pos = -1;   /* typing ends history browsing */
                slash_update();
            }
            if (code == EN_KILLFOCUS) slash_hide();
            if (code == EN_SETFOCUS || code == EN_KILLFOCUS) {
                RECT r = g_rc_composer;
                InflateRect(&r, 2, 2);
                InvalidateRect(hwnd, &r, FALSE);
            }
            return 0;
        }
        if ((HWND)lp == g_folder) {
            if (HIWORD(wp) == EN_CHANGE && g_cur && !g_cur->session.agent.running) {
                { wchar_t fb[MAX_PATH]; GetWindowTextW(g_folder, fb, MAX_PATH); wset(g_cur->folder, sizeof g_cur->folder, fb); }
                InvalidateRect(g_sidebar, NULL, FALSE);
            }
            if (HIWORD(wp) == EN_KILLFOCUS) {
                if (g_cur && folder_defaults_apply(g_cur)) update_controls();
                save_index();
                if (g_cur) { g_cur->git_repo = FALSE; git_refresh(g_cur, TRUE); layout(); }
            }
            return 0;
        }
        switch (LOWORD(wp)) {
        case ID_SEND:   if (g_cur && g_cur->session.busy) interrupt_turn(g_cur); else send_prompt(); return 0;
        case ID_JUMP:   jump_to_bottom(); SetFocus(g_input); return 0;
        case ID_BROWSE: show_browse_menu(); SetFocus(g_input); return 0;
        case ID_MODE:   show_mode_menu(); SetFocus(g_input); return 0;
        case ID_PROV:   show_provider_menu(); SetFocus(g_input); return 0;
        case ID_MODEL:  show_model_menu(); SetFocus(g_input); return 0;
        case ID_APPR_ALLOW:  approval_answer(g_cur, 0); return 0;
        case ID_APPR_ALWAYS: approval_answer(g_cur, 1); return 0;
        case ID_APPR_DENY:   approval_answer(g_cur, 2); return 0;
        case ID_START:
            if (!g_cur) return 0;
            if (g_cur->session.agent.running) end_session(g_cur);
            else agent_start(g_cur);
            return 0;
        }
        break;
    case WM_APP + 7:
        taskbar_init();
        return 0;
    case WM_APP + 6:   /* new output below the view */
        jump_update();
        return 0;
    case WM_SETCURSOR:
        if ((HWND)wp == hwnd && LOWORD(lp) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            if (g_comp_dragging || (p.x >= g_rc_composer.left && p.x < g_rc_composer.right && p.y >= g_rc_composer.top - S(7) && p.y < g_rc_composer.top + S(2))) {
                SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_SIZENS));
                return TRUE;
            }
        }
        break;
    case WM_MOUSEMOVE:
        {
            POINT hp = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            if (PtInRect(&g_rc_open, hp)) tip_hover(hwnd, L"Open the project in VS Code, a terminal or Explorer");
            else if (g_cur && g_cur->git_repo && PtInRect(&g_rc_git, hp)) tip_hover(hwnd, L"Git: review changes, commit, copy the branch name");
            else tip_hover(hwnd, NULL);
            track_leave(hwnd);
        }
        if (g_comp_dragging) {
            RECT rc;
            GetClientRect(hwnd, &rc);
            int hgt = (rc.bottom - S(28)) - GET_Y_LPARAM(lp);
            if (hgt < S(92)) hgt = S(92);
            if (hgt > rc.bottom / 2) hgt = rc.bottom / 2;
            int pref = MulDiv(hgt, 96, g_dpi);
            if (pref != g_composer_pref) { g_composer_pref = pref; layout(); }
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (g_comp_dragging) { g_comp_dragging = FALSE; ReleaseCapture(); save_index(); return 0; }
        break;
    case WM_MOUSELEAVE:
        tip_hover(NULL, NULL);
        return 0;
    case WM_LBUTTONDBLCLK: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (p.x >= g_rc_composer.left && p.x < g_rc_composer.right && p.y >= g_rc_composer.top - S(7) && p.y < g_rc_composer.top + S(2)) {
            g_composer_pref = 0;   /* back to growing with the text */
            layout();
            save_index();
            return 0;
        }
        break;
    }
    case WM_APP + 14:   /* the palette lost focus */
        if (g_pal && IsWindowVisible(g_pal) && GetForegroundWindow() != g_pal) ShowWindow(g_pal, SW_HIDE);
        return 0;
    case WM_APP + 22: {   /* delete a finished helper thread */
        Thread *t = thread_by_id((int)wp);
        if (t) thread_delete_ex(t, FALSE);
        return 0;
    }
    case WM_APP + 18: {
        Thread *t = thread_by_id((int)wp);
        if (t) handoff_finish(t);
        return 0;
    }
    case WM_APP + 17:
        batch_pump();
        return 0;
    case WM_DROPFILES:
        drop_files((HDROP)wp);
        return 0;
    case WM_APP_QUEUE:
        dispatch_queue(thread_by_id((int)wp));
        return 0;
    case WM_APP_TRAY: {
        UINT ev = LOWORD(lp);
        if (ev == NIN_BALLOONUSERCLICK || ev == WM_LBUTTONUP || ev == NIN_SELECT || ev == NIN_KEYSELECT) {
            show_main();
            Thread *t = thread_by_id(g_toast_tid);
            if (t && ev == NIN_BALLOONUSERCLICK) thread_select(t);
        } else if (ev == WM_CONTEXTMENU || ev == WM_RBUTTONUP) {
            tray_menu();
        }
        return 0;
    }
    case WM_HOTKEY:
        if (wp == HOTKEY_ID) {   /* toggle: in front -> hide; anywhere else -> bring it here */
            if (IsWindowVisible(hwnd) && !IsIconic(hwnd) && GetForegroundWindow() == hwnd) hide_main();
            else show_main();
        }
        return 0;
    case WM_COPYDATA:
        if (cli_copydata(hwnd, (const COPYDATASTRUCT *)lp)) return TRUE;
        break;
    case WM_CLOSE: {
        for (int i = 0; i < g_nthreads; i++) pending_send_flush(g_threads[i]);   /* nothing left unsent */
        if (g_close_to_tray && !g_quitting) { hide_main(); return 0; }
        g_quitting = FALSE;
        int busy = 0;
        for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->session.busy) busy++;
        if (busy) {
            wchar_t text[200];
            _snwprintf(text, 199, L"%d thread%ls still working. Quit anyway? Running turns will be stopped; "
                       L"sessions can be resumed later.", busy, busy == 1 ? L" is" : L"s are");
            text[199] = 0;
            if (MessageBoxW(hwnd, text, APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) != IDOK) return 0;
        }
        save_draft(g_cur);
        scroll_capture(g_cur);
        save_index();
        UnregisterHotKey(hwnd, HOTKEY_ID);
        tray_remove();   /* before destroying the window: the shell's tray can wait on a window that's going away */
        DestroyWindow(hwnd);
        return 0;
    }
    case WM_DESTROY:
        for (int i = 0; i < MAX_PROCS; i++) if (g_procs[i].used && g_procs[i].running) proc_stop(&g_procs[i]);   /* no orphans */
        UnregisterHotKey(hwnd, HOTKEY_ID);
        tray_remove();
        if (g_taskbar) { g_taskbar->lpVtbl->Release(g_taskbar); g_taskbar = NULL; }
        for (int i = 0; i < g_nthreads; i++) {
            Thread *t = g_threads[i];
            t->session.stopping = TRUE;   /* (c3code stops it: not an agent that failed, roadmap 32) */
            pl_proc_kill(t->session.agent.proc);   /* the whole tree */
            if (t->log) { fclose(t->log); t->log = NULL; }
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}


void drop_files(HDROP drop) { drop_files_ex(drop, TRUE); }

void drop_files_ex(HDROP drop, BOOL finish)
{
    UINT n = DragQueryFileW(drop, 0xFFFFFFFF, NULL, 0);
    wchar_t text[8192] = L"";
    size_t used = 0;
    for (UINT i = 0; i < n && used < 7900; i++) {
        wchar_t path[MAX_PATH];
        if (!DragQueryFileW(drop, i, path, MAX_PATH)) continue;
        if (is_image_path(path) && g_cur) { attach_add(g_cur, path, 0, 0); continue; }   /* images: attach */
        const wchar_t *shown = path;
        if (g_cur && g_cur->folder[0]) {   /* inside the project folder: use a relative path */
            size_t fl = wcslen(WT(g_cur->folder));
            while (fl && (g_cur->folder[fl - 1] == L'\\' || g_cur->folder[fl - 1] == L'/')) fl--;
            if (fl && !_wcsnicmp(path, WT(g_cur->folder), fl) && (path[fl] == L'\\' || path[fl] == L'/') && path[fl + 1])
                shown = path + fl + 1;
        }
        BOOL quote = wcschr(shown, L' ') != NULL;
        used += _snwprintf(text + used, 8191 - used, L"%ls%ls%ls%ls", used ? L" " : L"", quote ? L"\"" : L"", shown,
                           quote ? L"\"" : L"");
    }
    if (finish) DragFinish(drop);
    if (!text[0]) { SetForegroundWindow(g_hwnd); SetFocus(g_input); return; }
    /* insert at the caret, with a space before it if needed */
    DWORD a = 0, b = 0;
    SendMessageW(g_input, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
    int len = GetWindowTextLengthW(g_input);
    wchar_t prev = 0;
    if (a > 0 && (int)a <= len) {
        wchar_t *all = malloc((len + 1) * sizeof(wchar_t));
        GetWindowTextW(g_input, all, len + 1);
        prev = all[a - 1];
        free(all);
    }
    wchar_t ins[8200];
    _snwprintf(ins, 8199, L"%ls%ls ", prev && prev != L' ' && prev != L'\n' ? L" " : L"", text);
    ins[8199] = 0;
    SendMessageW(g_input, EM_REPLACESEL, TRUE, (LPARAM)ins);
    SetForegroundWindow(g_hwnd);
    SetFocus(g_input);
}

static BOOL handle_shortcut(const MSG *m)
{
    if (m->message == WM_SYSKEYDOWN && g_cur && g_cur->session.approval_id && !(GetKeyState(VK_CONTROL) & 0x8000)) {   /* approvals */
        int which = m->wParam == 'A' ? 0 : m->wParam == 'Y' ? 1 : (m->wParam == 'D' || m->wParam == 'S') ? 2 : -1;
        if (which >= 0) {
            HWND b = which == 0 ? g_appr_allow : which == 1 ? g_appr_always : g_appr_deny;
            if (IsWindowVisible(b)) { approval_answer(g_cur, which); return TRUE; }
        }
    }
    if (m->message == WM_SYSKEYDOWN && (m->wParam == VK_UP || m->wParam == VK_DOWN) && !(GetKeyState(VK_CONTROL) & 0x8000)) {
        jump_message(m->wParam == VK_UP ? -1 : 1);
        return TRUE;
    }
    if (!(g_rename && m->hwnd == g_rename) && keymap_desktop_dispatch(m)) return TRUE;   /* the keymap's actions and bound commands (ui/keymap_desktop.c) */
    if (m->message == WM_KEYDOWN && m->wParam == VK_F3 && g_findbar && IsWindowVisible(g_findbar)) {
        find_go((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1, FALSE);
        return TRUE;
    }
    if (m->message != WM_KEYDOWN || !(GetKeyState(VK_CONTROL) & 0x8000)) return FALSE;
    if (g_rename && m->hwnd == g_rename) return FALSE;
    BOOL shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    switch (m->wParam) {
    case 'T': if (shift) { reopen_closed_tab(); return TRUE; } return FALSE;
    case VK_OEM_PLUS: case VK_ADD: set_zoom(g_zoom + 10); return TRUE;
    case VK_OEM_MINUS: case VK_SUBTRACT: set_zoom(g_zoom - 10); return TRUE;
    case '0': case VK_NUMPAD0: set_zoom(100); return TRUE;
    case VK_OEM_2: cheatsheet_open(); return TRUE;   /* Ctrl+/ */
    case VK_OEM_3: prev_thread(); return TRUE;   /* Ctrl+`: back (Ctrl+Shift+`, the terminal: the keymap) */
    case '1': case '2': case '3': case '4': case '5': case '6': case '7': case '8': case '9': {
        int i = (int)(m->wParam - '1');
        if (m->wParam == '9' || i >= g_ntabs) i = g_ntabs - 1;   /* Ctrl+9: the last tab */
        if (i >= 0 && i < g_ntabs) thread_select(g_tabs_list[i]);
        return TRUE;
    }
    case VK_TAB: cycle_tab(shift ? -1 : 1); return TRUE;
    case VK_PRIOR: cycle_tab(-1); return TRUE;
    case VK_NEXT: cycle_tab(1); return TRUE;
    }
    return FALSE;
}

static void register_class(const wchar_t *name, WNDPROC proc, HINSTANCE inst, UINT style)
{
    WNDCLASSEXW wc = { 0 };
    wc.cbSize = sizeof wc;
    wc.style = style;
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    /* exact-size frames from the .ico: no blurry scaling in the taskbar or title bar */
    wc.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.lpszClassName = name;
    RegisterClassExW(&wc);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
    (void)prev; (void)cmdline;
    { int irc = install_main(); if (irc >= 0) return irc; }   /* "c3code --install" / "--uninstall" (ui/install.c) */
    if (cli_handoff()) return 0;   /* "c3code <folder>" and c3code was running: it opened the folder (ui/cli_open.c) */
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    pl_init();   /* platform: work from background threads reaches the main loop through it */
    ui_events_init();   /* the UI listens to the core (core/events.h) */
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    if (!LoadLibraryW(L"Msftedit.dll")) {
        MessageBoxW(NULL, L"Could not load Msftedit.dll (RichEdit).", APP_TITLE, MB_ICONERROR);
        return 1;
    }
    srand((unsigned)GetTickCount());
    dark_init();
    storage_init();

    /* H/VREDRAW: right-aligned content moves when a window resizes, so repaint all of it, not just the new strip.
     * The main window too: without it, widening it left each moved control's old edges and the status bar's old
     * right-aligned text on screen (real Windows; Wine repaints everything, so the tests never saw it). No flicker:
     * WM_ERASEBKGND does nothing and WM_PAINT is double-buffered. DBLCLKS: double-click the message box edge. */
    register_class(L"C3CodeMain", wnd_proc, inst, CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW);
    register_class(L"C3Sidebar", sidebar_proc, inst, CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW);
    register_class(L"C3Tabs", tabs_proc, inst, CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW);

    HDC dc = GetDC(NULL);
    int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(NULL, dc);
    HWND hwnd = CreateWindowExW(0, L"C3CodeMain", APP_TITLE, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(1280, dpi, 96), MulDiv(820, dpi, 96),
                                NULL, NULL, inst, NULL);
    if (g_win_saved && MonitorFromRect(&g_win_rect, MONITOR_DEFAULTTONULL)) {   /* still on a connected screen */
        WINDOWPLACEMENT wp;
        ZeroMemory(&wp, sizeof wp);
        wp.length = sizeof wp;
        GetWindowPlacement(hwnd, &wp);
        wp.rcNormalPosition = g_win_rect;
        wp.showCmd = SW_HIDE;
        SetWindowPlacement(hwnd, &wp);
        if (show == SW_SHOWDEFAULT || show == SW_SHOWNORMAL || show == SW_SHOW)
            show = g_win_max ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
    }
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    cli_after_start();   /* a folder given on the command line */
    updates_startup();   /* features/updates.c */
    agent_health_check();   /* features/agent_health_ui.c: Claude Code's sign-in (roadmap 32) */
    keymap_desktop_load();   /* ui/keymap_desktop.c: keys.json */
    if (keymap_desktop_problems()[0]) {
        char m[700];
        snprintf(m, sizeof m, "keys.json: %s", keymap_desktop_problems());
        wchar_t *w = utf8_to_wide(m);
        if (w) { wcsncpy(g_flash, w, 119); g_flash[119] = 0; free(w); }
        g_flash_tick = GetTickCount();
    }
    plugins_load();   /* features/plugins.c */
    automations_start();   /* scheduled automations (features/automations.c) */
    remote_autostart();   /* remote access, if it was on (features/remote.c) */

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        HWND root = m.hwnd ? GetAncestor(m.hwnd, GA_ROOT) : NULL;
        wchar_t rc_cls[16];
        if (root && GetClassNameW(root, rc_cls, 16) && !wcscmp(rc_cls, L"C3McpAsk")) {   /* a form: Tab, Enter sends, Esc cancels (roadmap 38) */
            BOOL ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0, shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            BOOL edit_key = !shift && m.wParam < 128 && strchr("ACVXYZ", (int)m.wParam);   /* (select all, copy, paste, cut, redo, undo: the field's) */
            if (m.message == WM_KEYDOWN && ctrl && !edit_key && keymap_desktop_dispatch(&m)) continue;   /* c3code's own shortcuts here too: everything that needs you, Ctrl+J (roadmap 39a) */
            if (IsDialogMessageW(root, &m)) continue;
        }
        if (!editor_owns(m.hwnd) && handle_shortcut(&m)) continue;   /* the file editor keeps its own keys */
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    CoUninitialize();
    return (int)m.wParam;
}
