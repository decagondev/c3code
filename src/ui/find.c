#include "app/c3.h"

/* this file's own functions */
static void find_count(HWND re, const wchar_t *q, LONG upto);
static void find_close(void);
static void findbar_paint(HDC dc, RECT *rc);
static LRESULT CALLBACK find_edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
static LRESULT CALLBACK findbar_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

/* c3code: ui/find.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- find in transcript (Ctrl+F) ---------- */

HWND g_find_edit;
static int g_find_count, g_find_index;   /* matches in the current transcript; 1-based current */
static RECT g_find_prev, g_find_next, g_find_close;

wchar_t *find_query(void)
{
    int n = GetWindowTextLengthW(g_find_edit);
    if (n <= 0) return NULL;
    wchar_t *q = malloc((n + 1) * sizeof(wchar_t));
    GetWindowTextW(g_find_edit, q, n + 1);
    return q;
}

/* Count matches, and which one (1-based) starts at or before `upto`. */
static void find_count(HWND re, const wchar_t *q, LONG upto)
{
    g_find_count = g_find_index = 0;
    FINDTEXTEXW ft;
    ft.chrg.cpMin = 0;
    ft.chrg.cpMax = -1;
    ft.lpstrText = q;
    while (g_find_count < 9999 && SendMessageW(re, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft) >= 0) {
        g_find_count++;
        if (ft.chrgText.cpMin <= upto) g_find_index = g_find_count;
        if (ft.chrgText.cpMax <= ft.chrg.cpMin) break;
        ft.chrg.cpMin = ft.chrgText.cpMax;
    }
}

void find_go(int dir, BOOL from_start)
{
    if (!g_cur || !g_cur->view.edit || !g_find_edit) return;
    HWND re = g_cur->view.edit;
    wchar_t *q = find_query();
    if (!q) { g_find_count = g_find_index = 0; InvalidateRect(g_findbar, NULL, FALSE); return; }
    CHARRANGE sel;
    SendMessageW(re, EM_EXGETSEL, 0, (LPARAM)&sel);
    GETTEXTLENGTHEX gl = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG len = (LONG)SendMessageW(re, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    FINDTEXTEXW ft;
    ft.lpstrText = q;
    LRESULT r;
    if (dir >= 0) {
        ft.chrg.cpMin = from_start ? 0 : sel.cpMax;
        ft.chrg.cpMax = -1;
        r = SendMessageW(re, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft);
        if (r < 0) { ft.chrg.cpMin = 0; r = SendMessageW(re, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft); }   /* wrap */
    } else {
        ft.chrg.cpMin = sel.cpMin;
        ft.chrg.cpMax = 0;
        r = SendMessageW(re, EM_FINDTEXTEXW, 0, (LPARAM)&ft);
        if (r < 0) { ft.chrg.cpMin = len; ft.chrg.cpMax = 0; r = SendMessageW(re, EM_FINDTEXTEXW, 0, (LPARAM)&ft); }
    }
    if (r >= 0) {
        SendMessageW(re, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
        SendMessageW(re, EM_SCROLLCARET, 0, 0);
        find_count(re, q, ft.chrgText.cpMin);
    } else {
        g_find_count = g_find_index = 0;
    }
    free(q);
    InvalidateRect(g_findbar, NULL, FALSE);
}

static void find_close(void)
{
    if (!g_findbar || !IsWindowVisible(g_findbar)) return;
    ShowWindow(g_findbar, SW_HIDE);
    find_clear_highlights();
    SetFocus(g_input);
}

void find_place(void)
{
    if (!g_findbar) return;
    int w = S(380), h = S(40);
    SetWindowPos(g_findbar, HWND_TOP, g_rc_transcript.right - w - S(24), g_rc_transcript.top + S(8), w, h, SWP_NOACTIVATE);
}

void find_open(void)
{
    if (!g_findbar || !g_cur) return;
    find_place();
    ShowWindow(g_findbar, SW_SHOW);
    SetFocus(g_find_edit);
    SendMessageW(g_find_edit, EM_SETSEL, 0, -1);
    if (GetWindowTextLengthW(g_find_edit)) find_go(1, TRUE);
}

static void findbar_paint(HDC dc, RECT *rc)
{
    fill_rect(dc, rc, C_BG);
    fill_round(dc, rc, C_PANEL, C_ACCENT, S(12));
    int bw = S(28), y0 = (rc->bottom - S(26)) / 2;
    SetRect(&g_find_close, rc->right - S(8) - bw, y0, rc->right - S(8), y0 + S(26));
    SetRect(&g_find_next, g_find_close.left - S(2) - bw, y0, g_find_close.left - S(2), y0 + S(26));
    SetRect(&g_find_prev, g_find_next.left - S(2) - bw, y0, g_find_next.left - S(2), y0 + S(26));
    int cy = rc->bottom / 2;
    draw_chevron(dc, (g_find_prev.left + g_find_prev.right) / 2, cy, S(4), 2, C_TEXT);   /* up */
    draw_chevron(dc, (g_find_next.left + g_find_next.right) / 2, cy, S(4), 0, C_TEXT);   /* down */
    draw_cross(dc, (g_find_close.left + g_find_close.right) / 2, cy, S(3), C_DIM);
    wchar_t cnt[40];
    if (!GetWindowTextLengthW(g_find_edit)) cnt[0] = 0;
    else if (!g_find_count) wcscpy(cnt, L"No matches");
    else _snwprintf(cnt, 39, L"%d of %d", g_find_index, g_find_count);
    cnt[39] = 0;
    RECT tr = { rc->right - S(200), 0, g_find_prev.left - S(6), rc->bottom };
    draw_text(dc, cnt, &tr, g_small_font, g_find_count || !cnt[0] ? C_DIM : C_ERROR, DT_RIGHT | DT_VCENTER);
}

static LRESULT CALLBACK find_edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) { find_go((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1, FALSE); return 0; }
        if (wp == VK_ESCAPE) { find_close(); return 0; }
        if (wp == VK_F3) { find_go((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1, FALSE); return 0; }
    }
    if (msg == WM_CHAR && (wp == '\r' || wp == 27)) return 0;
    return DefSubclassProc(h, msg, wp, lp);
}

static LRESULT CALLBACK findbar_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: buffered_paint(h, findbar_paint); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_PANEL);
        return (LRESULT)g_br_panel;
    case WM_COMMAND:
        if ((HWND)lp == g_find_edit && HIWORD(wp) == EN_CHANGE) { find_go(1, TRUE); SetTimer(g_hwnd, TIMER_FINDHL, 400, NULL); }   /* search as you type */
        return 0;
    case WM_LBUTTONDOWN: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (PtInRect(&g_find_prev, p)) find_go(-1, FALSE);
        else if (PtInRect(&g_find_next, p)) find_go(1, FALSE);
        else if (PtInRect(&g_find_close, p)) find_close();
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void find_create(void)
{
    WNDCLASSEXW wc = { 0 };
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = findbar_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = L"C3Find";
    RegisterClassExW(&wc);
    g_findbar = CreateWindowExW(0, L"C3Find", NULL, WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 10, 10, g_hwnd, NULL,
                                GetModuleHandleW(NULL), NULL);
    int fh = font_height(g_ui_font);
    g_find_edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, S(14), (S(40) - fh) / 2,
                                  S(190), fh, g_findbar, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_find_edit, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    SendMessageW(g_find_edit, EM_SETCUEBANNER, TRUE, (LPARAM)L"Find in transcript");
    SetWindowSubclass(g_find_edit, find_edit_proc, 1, 0);
}
