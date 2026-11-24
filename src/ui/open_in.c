#include "app/c3.h"

/* c3code: ui/open_in.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- open the project in VS Code / a terminal / Explorer ---------- */

void open_project_in(Thread *t, int which)   /* 0 VS Code, 1 terminal, 2 Explorer */
{
    wchar_t code[MAX_PATH], wt[MAX_PATH], args[MAX_PATH + 16];
    if (which == 0) {
        if (!SearchPathW(NULL, L"code", L".cmd", MAX_PATH, code, NULL)) { wcscpy(g_flash, L"VS Code wasn't found"); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); return; }
        _snwprintf(args, MAX_PATH + 15, L"\"%ls\"", WT(t->folder));
        args[MAX_PATH + 15] = 0;
        ShellExecuteW(g_hwnd, L"open", code, args, WT(t->folder), SW_HIDE);
    } else if (which == 1) {
        if (SearchPathW(NULL, L"wt", L".exe", MAX_PATH, wt, NULL)) {
            _snwprintf(args, MAX_PATH + 15, L"-d \"%ls\"", WT(t->folder));
            args[MAX_PATH + 15] = 0;
            ShellExecuteW(g_hwnd, L"open", wt, args, WT(t->folder), SW_SHOWNORMAL);
        } else ShellExecuteW(g_hwnd, L"open", L"powershell.exe", L"-NoExit", WT(t->folder), SW_SHOWNORMAL);
    } else ShellExecuteW(g_hwnd, L"open", WT(t->folder), NULL, NULL, SW_SHOWNORMAL);
}

void open_project_menu(Thread *t, POINT pt)
{
    if (!t || !t->folder[0]) return;
    wchar_t code[MAX_PATH], wt[MAX_PATH];
    BOOL has_code = SearchPathW(NULL, L"code", L".cmd", MAX_PATH, code, NULL) != 0;
    BOOL has_wt = SearchPathW(NULL, L"wt", L".exe", MAX_PATH, wt, NULL) != 0;
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (has_code ? 0 : MF_GRAYED), IDM_OPEN_CODE, has_code ? L"Open in VS Code" : L"Open in VS Code (not found)");
    AppendMenuW(m, MF_STRING, IDM_OPEN_TERM, has_wt ? L"Open in Terminal" : L"Open in PowerShell");
    AppendMenuW(m, MF_STRING, IDM_OPEN_EXPLORER, L"Open in Explorer");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_OPEN_COPYPATH, L"Copy folder path");
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    wchar_t args[MAX_PATH + 16];
    _snwprintf(args, MAX_PATH + 15, L"\"%ls\"", WT(t->folder));
    args[MAX_PATH + 15] = 0;
    switch (cmd) {
    case IDM_OPEN_CODE: ShellExecuteW(g_hwnd, L"open", code, args, WT(t->folder), SW_HIDE); break;
    case IDM_OPEN_TERM:
        if (has_wt) {
            _snwprintf(args, MAX_PATH + 15, L"-d \"%ls\"", WT(t->folder));
            args[MAX_PATH + 15] = 0;
            ShellExecuteW(g_hwnd, L"open", wt, args, WT(t->folder), SW_SHOWNORMAL);
        } else ShellExecuteW(g_hwnd, L"open", L"powershell.exe", L"-NoExit", WT(t->folder), SW_SHOWNORMAL);
        break;
    case IDM_OPEN_EXPLORER: ShellExecuteW(g_hwnd, L"open", WT(t->folder), NULL, NULL, SW_SHOWNORMAL); break;
    case IDM_OPEN_COPYPATH: {
        char *u = xstrdup(t->folder);
        clipboard_set_utf8(u);
        free(u);
        break;
    }
    }
}
