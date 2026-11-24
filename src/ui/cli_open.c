/* c3code: ui/cli_open.c. "c3code <folder>" (or "c3code ."): open that folder, in the running c3code if there is one. */
#include "app/c3.h"

#define CLI_COPYDATA_OPEN 0xC3C0DE   /* WM_COPYDATA: a folder to open (wide, NUL-terminated) */

static void cli_open_folder(const wchar_t *path)   /* its most recent thread, or a new one there */
{
    wchar_t want[MAX_PATH];
    wcsncpy(want, path, MAX_PATH - 1);
    want[MAX_PATH - 1] = 0;
    size_t L = wcslen(want);
    while (L > 3 && (want[L - 1] == L'\\' || want[L - 1] == L'/')) want[--L] = 0;
    Thread *best = NULL;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (t->archived || t->scratch_for || _wcsicmp(WT(t->folder), want)) continue;
        if (!best || t->updated > best->updated) best = t;
    }
    if (!best) {
        best = thread_new(want, g_cur ? g_cur->mode : 0, g_cur ? g_cur->provider : PROV_CLAUDE);
        if (!best) return;
        save_index();
    }
    thread_select(best);
    invalidate_chrome();
}

/* Before the window exists: a folder on the command line. Returns TRUE if a running c3code took it (so exit). */
static wchar_t g_cli_folder[MAX_PATH];
BOOL cli_handoff(void)
{
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return FALSE;
    BOOL handed = FALSE;
    if (argc >= 2) {
        wchar_t full[MAX_PATH];
        DWORD n = GetFullPathNameW(argv[1], MAX_PATH, full, NULL);
        DWORD at = n && n < MAX_PATH ? GetFileAttributesW(full) : INVALID_FILE_ATTRIBUTES;
        if (at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY)) {
            HWND other = FindWindowW(L"C3CodeMain", NULL);
            if (other) {   /* c3code is running: give it the folder */
                COPYDATASTRUCT cds = { CLI_COPYDATA_OPEN, (DWORD)((wcslen(full) + 1) * sizeof(wchar_t)), full };
                DWORD_PTR res;
                SendMessageTimeoutW(other, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG, 5000, &res);
                handed = TRUE;
            } else wcscpy(g_cli_folder, full);
        }
    }
    LocalFree(argv);
    return handed;
}

void cli_after_start(void) { if (g_cli_folder[0]) cli_open_folder(g_cli_folder); }   /* the window is up */

BOOL cli_copydata(HWND hwnd, const COPYDATASTRUCT *cds)   /* from a second "c3code <folder>" */
{
    if (!cds || cds->dwData != CLI_COPYDATA_OPEN || cds->cbData < sizeof(wchar_t)) return FALSE;
    wchar_t path[MAX_PATH];
    size_t n = cds->cbData / sizeof(wchar_t);
    if (n > MAX_PATH) n = MAX_PATH;
    memcpy(path, cds->lpData, n * sizeof(wchar_t));
    path[n - 1] = 0;
    if (!IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_SHOW);   /* maybe it lives in the tray */
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
    cli_open_folder(path);
    return TRUE;
}
