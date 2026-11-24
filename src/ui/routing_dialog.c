/* c3code: ui/routing_dialog.c. The model routing dialog. Choosing and applying the models is work/routing.c. */
#include "app/c3.h"

static LRESULT CALLBACK rtd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static void cmd_routing_run(Thread *t);
static void mi_routing_run(const MenuCtx *c);

static HWND g_rtd, g_rt_cb[PROV_COUNT][2];
static int g_rtd_go;
static char g_rt_vals[PROV_COUNT][64][96];

static LRESULT CALLBACK rtd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_panel); return 1; }
    case WM_CTLCOLORLISTBOX: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_PANEL); return (LRESULT)g_br_panel;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND: if (LOWORD(wp) == 1 || LOWORD(wp) == 9) { g_rtd_go = LOWORD(wp) == 1; ShowWindow(h, SW_HIDE); } return 0;
    case WM_CLOSE: g_rtd_go = 0; ShowWindow(h, SW_HIDE); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void routing_dialog(void)
{
    static BOOL reg;
    if (!reg) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = rtd_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3Routing";
        RegisterClassExW(&wc);
        reg = TRUE;
    }
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int w = S(680), hgt = S(150) + PROV_COUNT * S(40) + S(60);
    g_rtd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C3Routing", L"Model routing", WS_POPUP | WS_CAPTION | WS_SYSMENU, pr.left + (pr.right - pr.left - w) / 2,
                            pr.top + S(60), w, hgt, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_rtd);
    RECT rc;
    GetClientRect(g_rtd, &rc);
    HWND intro = CreateWindowExW(0, L"STATIC", L"c3code picks the model for the work it starts itself. Quick: executing plan steps and triage. Deep: "
                                 L"understanding, planning, reflecting and reviews. Your own threads keep the model you choose (switching models "
                                 L"turn by turn would throw away the prompt cache).", WS_CHILD | WS_VISIBLE, S(16), S(12), rc.right - S(32), S(70), g_rtd, NULL,
                                 GetModuleHandleW(NULL), NULL);
    SendMessageW(intro, WM_SETFONT, (WPARAM)g_small_font, TRUE);
    int y = S(90);
    HWND hq = CreateWindowExW(0, L"STATIC", L"Quick", WS_CHILD | WS_VISIBLE, S(150), y, S(200), S(20), g_rtd, NULL, GetModuleHandleW(NULL), NULL);
    HWND hd = CreateWindowExW(0, L"STATIC", L"Deep", WS_CHILD | WS_VISIBLE, S(410), y, S(200), S(20), g_rtd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(hq, WM_SETFONT, (WPARAM)g_ui_bold, TRUE);
    SendMessageW(hd, WM_SETFONT, (WPARAM)g_ui_bold, TRUE);
    y += S(26);
    for (int pv = 0; pv < PROV_COUNT; pv++) {
        HWND l = CreateWindowExW(0, L"STATIC", k_prov_names[pv], WS_CHILD | WS_VISIBLE, S(16), y + S(4), S(130), S(22), g_rtd, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(l, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        int n = 0;   /* the agent's models */
        if (pv == PROV_CLAUDE) for (int i = 0; i < N_CLAUDE_MODELS && n < 63; i++) { if (k_claude_models[i].value[0]) snprintf(g_rt_vals[pv][n++], 96, "%s", k_claude_models[i].value); }
        else if (pv == PROV_CODEX) for (int i = 0; i < g_ncx && n < 63; i++) { if (!g_cx[i].hidden) snprintf(g_rt_vals[pv][n++], 96, "%s", g_cx[i].model); }
        else for (int i = 0; i < g_acp[pv].nmodels && n < 63; i++) snprintf(g_rt_vals[pv][n++], 96, "%s", g_acp[pv].models[i].id);
        g_rt_vals[pv][n][0] = 0;
        for (int r = 0; r < 2; r++) {
            HWND cb = CreateWindowExW(0, L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, S(150) + r * S(260), y, S(240), S(300), g_rtd,
                                      NULL, GetModuleHandleW(NULL), NULL);
            SendMessageW(cb, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
            SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)(n ? L"(the thread's model)" : L"(models load when a session starts)"));
            const char *cur = route_model(pv, r);
            int sel = 0;
            for (int i = 0; i < n; i++) {
                wchar_t *w2 = utf8_to_wide(g_rt_vals[pv][i]);
                SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)(w2 ? w2 : L""));
                free(w2);
                if (cur && !strcmp(cur, g_rt_vals[pv][i])) sel = i + 1;
            }
            SendMessageW(cb, CB_SETCURSEL, sel, 0);
            g_rt_cb[pv][r] = cb;
        }
        y += S(40);
    }
    static const wchar_t *bl[2] = { L"Cancel", L"Save" };
    static const int ids[2] = { 9, 1 }, bw[2] = { 90, 110 };
    int bx = rc.right - S(16);
    for (int k = 1; k >= 0; k--) {
        bx -= S(bw[k]);
        HWND b = CreateWindowExW(0, L"BUTTON", bl[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, bx, rc.bottom - S(52), S(bw[k]), S(36), g_rtd,
                                 (HMENU)(INT_PTR)ids[k], GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(b, button_proc, 140 + k, 0);
        bx -= S(8);
    }
    g_rtd_go = 0;
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(g_rtd, SW_SHOW);
    MSG m;
    while (IsWindowVisible(g_rtd) && GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { g_rtd_go = 0; break; }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    if (g_rtd_go) {
        if (g_routing) cJSON_Delete(g_routing);
        g_routing = cJSON_CreateObject();
        for (int pv = 0; pv < PROV_COUNT; pv++) {
            cJSON *o = NULL;
            for (int r = 0; r < 2; r++) {
                int sel = (int)SendMessageW(g_rt_cb[pv][r], CB_GETCURSEL, 0, 0);
                if (sel > 0 && g_rt_vals[pv][sel - 1][0]) {
                    if (!o) o = cJSON_CreateObject();
                    cJSON_AddStringToObject(o, r ? "deep" : "quick", g_rt_vals[pv][sel - 1]);
                }
            }
            if (o) { char k[8]; snprintf(k, sizeof k, "%d", pv); cJSON_AddItemToObject(g_routing, k, o); }
        }
        save_index();
    }
    DestroyWindow(g_rtd);
    g_rtd = NULL;
}

static void cmd_routing_run(Thread *t) { (void)t; routing_dialog(); }

static void mi_routing_run(const MenuCtx *c) { (void)c; routing_dialog(); }

CMD(k_cmd_routing, 52, L"Model routing\x2026", L"quick and deep models for work c3code starts", NULL, NULL, NULL, NULL, cmd_routing_run)
MENU_ITEM(k_mi_routing, MENU_SETTINGS, 110, L"Model routing\x2026", NULL, NULL, NULL, NULL, mi_routing_run)
