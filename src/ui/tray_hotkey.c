#include "app/c3.h"

/* this file's own functions */
static BOOL mi_tray_checked(const MenuCtx *c);
static void mi_tray_run(const MenuCtx *c);

/* c3code: ui/tray_hotkey.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- global hotkey and the tray ---------- */


void hotkey_register(void)
{
    UnregisterHotKey(g_hwnd, HOTKEY_ID);
    g_hotkey_failed = FALSE;
    if (g_hotkey <= 0 || g_hotkey >= N_HOTKEYS) return;
    if (!RegisterHotKey(g_hwnd, HOTKEY_ID, k_hotkeys[g_hotkey].mods | MOD_NOREPEAT, k_hotkeys[g_hotkey].vk)) {
        g_hotkey_failed = TRUE;
        _snwprintf(g_flash, 119, L"%ls is already used by another app \x2014 pick another in settings", k_hotkeys[g_hotkey].name);
        g_flash[119] = 0;
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    }
}

void tray_ensure(void)   /* the icon, when c3code lives in the tray (notifications add it themselves) */
{
    if (g_tray_added) return;
    NOTIFYICONDATAW nid = { 0 };
    nid.cbSize = sizeof nid;
    nid.hWnd = g_hwnd;
    nid.uID = 1;
    nid.uCallbackMessage = WM_APP_TRAY;
    nid.hIcon = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101), IMAGE_ICON,
                                  GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wcscpy(nid.szTip, L"c3code");
    nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    g_tray_added = Shell_NotifyIconW(NIM_ADD, &nid);
    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
}

void show_main(void)   /* bring c3code to the front from the hotkey, the tray or a notification */
{
    if (!IsWindowVisible(g_hwnd)) ShowWindow(g_hwnd, SW_SHOW);
    if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
    SetForegroundWindow(g_hwnd);
    if (g_input) SetFocus(g_input);
}

void hide_main(void)   /* to the tray if that's on, else minimise */
{
    if (g_close_to_tray) {
        save_draft(g_cur);
        scroll_capture(g_cur);
        save_index();
        tray_ensure();
        ShowWindow(g_hwnd, SW_HIDE);
        if (!g_tray_hint_shown) {   /* say where it went, once */
            g_tray_hint_shown = TRUE;
            save_index();
            NOTIFYICONDATAW nid = { 0 };
            nid.cbSize = sizeof nid;
            nid.hWnd = g_hwnd;
            nid.uID = 1;
            nid.uFlags = NIF_INFO;
            wcscpy(nid.szInfoTitle, L"c3code is still running");
            _snwprintf(nid.szInfo, 255, L"Your threads keep working here. Click the icon%ls%ls to open it; right-click to quit.",
                       g_hotkey > 0 ? L" or press " : L"", g_hotkey > 0 ? k_hotkeys[g_hotkey].name : L"");
            nid.szInfo[255] = 0;
            nid.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
            nid.hBalloonIcon = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, 0);
            g_toast_tid = 0;
            Shell_NotifyIconW(NIM_MODIFY, &nid);
        }
    } else {
        ShowWindow(g_hwnd, SW_MINIMIZE);
    }
}

void quit_app(void)   /* the real exit, even when closing goes to the tray */
{
    g_quitting = TRUE;
    show_main();   /* so a "still working" question can be seen */
    PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
}

void tray_menu(void)
{
    POINT pt;
    GetCursorPos(&pt);
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | MF_DEFAULT, 1, L"Open c3code");
    AppendMenuW(m, MF_STRING, 2, L"New thread");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 3, L"Quit c3code");
    SetForegroundWindow(g_hwnd);   /* required for the menu to close properly */
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    if (cmd == 1) show_main();
    else if (cmd == 2) { show_main(); thread_new_and_select(); }
    else if (cmd == 3) quit_app();
}

/* ---- its menu items (ui/menus.h) ---- */

static BOOL mi_tray_checked(const MenuCtx *c) { (void)c; return g_close_to_tray; }
static void mi_tray_run(const MenuCtx *c) { (void)c; g_close_to_tray = !g_close_to_tray; if (g_close_to_tray) tray_ensure(); else tray_remove(); save_index(); }
MENU_ITEM(k_mi_tray, MENU_SETTINGS, 10, L"Keep running in the tray when closed", NULL, NULL, NULL, mi_tray_checked, mi_tray_run)
