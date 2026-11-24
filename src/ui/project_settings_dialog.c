/* c3code: ui/project_settings_dialog.c. The project settings dialog. Reading the settings, the setup and after-turn hooks, and the webhook are work/project_settings.c. */
#include "app/c3.h"

static LRESULT CALLBACK psd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static BOOL cmd_projset_when(Thread *t);
static void cmd_projset_run(Thread *t);
static BOOL mi_projset_on(const MenuCtx *c);
static void mi_projset_run(const MenuCtx *c);

static HWND g_psd, g_psd_e[6], g_psd_quiet;
static int g_psd_go;

static LRESULT CALLBACK psd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_panel); return 1; }
    case WM_CTLCOLOREDIT: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_PANEL); return (LRESULT)g_br_panel;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == 1 || LOWORD(wp) == 9) { g_psd_go = LOWORD(wp) == 1; if (g_psd_go) ShowWindow(h, SW_HIDE); else DestroyWindow(h); }
        return 0;
    case WM_CLOSE: g_psd_go = 0; DestroyWindow(h); return 0;
    case WM_DESTROY: g_psd = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void project_settings(Thread *t)
{
    if (!t || g_psd) return;
    static BOOL reg;
    if (!reg) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = psd_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3ProjSet";
        RegisterClassExW(&wc);
        reg = TRUE;
    }
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int w = S(720), hgt = S(660);
    wchar_t title[MAX_PATH + 40];
    _snwprintf(title, MAX_PATH + 39, L"Project settings \x2014 %ls", path_basename(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder)));
    title[MAX_PATH + 39] = 0;
    g_psd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C3ProjSet", title, WS_POPUP | WS_CAPTION | WS_SYSMENU, pr.left + (pr.right - pr.left - w) / 2,
                            pr.top + S(40), w, hgt, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_psd);
    RECT rc;
    GetClientRect(g_psd, &rc);
    int x = S(16), cw = rc.right - S(32), y = S(12);
    static const char *keys[6] = { "setup", "copy", "after_turn", "before_commit", "webhook", "budget" };
    static const wchar_t *labels[6] = {
        L"New worktrees: setup commands, one per line (e.g. npm install) \x2014 run before the agent starts",
        L"New worktrees: files to copy from the main copy, one per line (e.g. .env)",
        L"After each turn: commands, one per line (e.g. npm run lint, npm test) \x2014 they stop at the first failure",
        L"Before each commit (from c3code): a command that must pass",
        L"When a thread finishes a turn: a webhook URL (Slack-style {\"text\": ...} is posted)",
        L"Daily budget in dollars (a heads-up when the project's agents pass it; nothing is stopped)" };
    static const int heights[6] = { 70, 50, 70, 28, 28, 28 };
    for (int k = 0; k < 6; k++) {
        HWND l = CreateWindowExW(0, L"STATIC", labels[k], WS_CHILD | WS_VISIBLE, x, y, cw, S(20), g_psd, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(l, WM_SETFONT, (WPARAM)g_small_font, TRUE);
        y += S(20);
        const char *v = projset_get(t, keys[k]);
        wchar_t *wv = utf8_to_wide(v ? v : "");
        /* stored with \n; the edit control wants \r\n */
        size_t n = wcslen(wv ? wv : L""), extra = 0;
        for (size_t i = 0; i < n; i++) if (wv[i] == L'\n') extra++;
        wchar_t *crlf = malloc((n + extra + 1) * sizeof(wchar_t)), *o = crlf;
        for (size_t i = 0; i < n; i++) { if (wv[i] == L'\n') *o++ = L'\r'; *o++ = wv[i]; }
        *o = 0;
        free(wv);
        g_psd_e[k] = CreateWindowExW(0, L"EDIT", crlf, WS_CHILD | WS_VISIBLE | (heights[k] > 30 ? WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN : ES_AUTOHSCROLL),
                                     x, y, cw, S(heights[k]), g_psd, NULL, GetModuleHandleW(NULL), NULL);
        free(crlf);
        SendMessageW(g_psd_e[k], WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        y += S(heights[k]) + S(12);
    }
    g_psd_quiet = CreateWindowExW(0, L"BUTTON", L"Only show after-turn output when something fails", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, x, y, cw, S(22),
                                  g_psd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_psd_quiet, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    SendMessageW(g_psd_quiet, BM_SETCHECK, !projset_get(t, "verbose") ? BST_CHECKED : BST_UNCHECKED, 0);
    static const wchar_t *bl[2] = { L"Cancel", L"Save" };
    static const int ids[2] = { 9, 1 }, bw[2] = { 90, 110 };
    int bx = rc.right - S(16);
    for (int k = 1; k >= 0; k--) {
        bx -= S(bw[k]);
        HWND b = CreateWindowExW(0, L"BUTTON", bl[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, bx, rc.bottom - S(52), S(bw[k]), S(36), g_psd,
                                 (HMENU)(INT_PTR)ids[k], GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(b, button_proc, 120 + k, 0);
        bx -= S(8);
    }
    g_psd_go = 0;
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(g_psd, SW_SHOW);
    SetFocus(g_psd_e[0]);
    MSG m;
    while (g_psd && IsWindowVisible(g_psd) && GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { DestroyWindow(g_psd); break; }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    if (g_psd_go && g_psd) {   /* read the fields, then close */
        if (!g_projset) g_projset = cJSON_CreateObject();
        char key[MAX_PATH * 3];
        allow_key(t, key, sizeof key);
        cJSON *o = cJSON_CreateObject();
        for (int k = 0; k < 6; k++) {
            char *u = edit_text_utf8(g_psd_e[k]), *d = u;
            for (char *q = u; *q; q++) if (*q != '\r') *d++ = *q;
            *d = 0;
            if (*u) cJSON_AddStringToObject(o, keys[k], u);
            free(u);
        }
        if (SendMessageW(g_psd_quiet, BM_GETCHECK, 0, 0) != BST_CHECKED) cJSON_AddStringToObject(o, "verbose", "1");
        cJSON_DeleteItemFromObject(g_projset, key);
        cJSON_AddItemToObject(g_projset, key, o);
        save_index();
        DestroyWindow(g_psd);
    }
}

static BOOL cmd_projset_when(Thread *t) { return !!(t); }

static void cmd_projset_run(Thread *t) { (void)t; if (t) project_settings(t); }

static BOOL mi_projset_on(const MenuCtx *c) { return c->t != NULL; }

static void mi_projset_run(const MenuCtx *c) { if (c->t) project_settings(c->t); }

CMD(k_cmd_projset, 54, L"Project settings\x2026", L"worktree setup, hooks, webhook", NULL, NULL, NULL, cmd_projset_when, cmd_projset_run)
MENU_ITEM(k_mi_projset, MENU_PROJECT, 220, L"Project settings\x2026", NULL, NULL, mi_projset_on, NULL, mi_projset_run)
