/* c3code: ui/install.c. Install for the current user, no administrator needed: %LOCALAPPDATA%\Programs\c3code, on
 * the PATH (so "c3code ." works in new terminals), a Start menu shortcut, and an entry in Windows' installed apps whose
 * Uninstall runs "c3code --uninstall". Threads and settings (in %APPDATA%\c3code) are never touched. */
#include "app/c3.h"
#include <shlobj.h>

#define UNINSTALL_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\c3code"

static BOOL install_dir(wchar_t *dir)
{
    wchar_t base[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, base))) return FALSE;
    _snwprintf(dir, MAX_PATH - 1, L"%ls\\Programs\\c3code", base);
    dir[MAX_PATH - 1] = 0;
    return TRUE;
}

static BOOL shortcut_path(wchar_t *out)
{
    wchar_t progs[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_PROGRAMS, NULL, 0, progs))) return FALSE;
    _snwprintf(out, MAX_PATH - 1, L"%ls\\c3code.lnk", progs);
    out[MAX_PATH - 1] = 0;
    return TRUE;
}

/* The user's PATH (HKCU\Environment), with dir added or taken out. */
static BOOL path_edit(const wchar_t *dir, BOOL add)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Environment", 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return FALSE;
    wchar_t cur[8192] = L"";
    DWORD type = REG_EXPAND_SZ, size = sizeof cur - sizeof(wchar_t);
    if (RegQueryValueExW(k, L"Path", NULL, &type, (BYTE *)cur, &size) != ERROR_SUCCESS) cur[0] = 0;
    cur[8191] = 0;
    wchar_t out[8192] = L"";
    BOOL had = FALSE;
    size_t ol = 0, dl = wcslen(dir);
    for (wchar_t *p = cur; *p; ) {   /* keep every entry but dir */
        wchar_t *e = wcschr(p, L';');
        size_t L = e ? (size_t)(e - p) : wcslen(p);
        BOOL same = L == dl && !_wcsnicmp(p, dir, L);
        if (!same || add) {
            if (same) had = TRUE;
            if (L && ol + L + 2 < 8190) { if (ol) out[ol++] = L';'; wmemcpy(out + ol, p, L); ol += L; out[ol] = 0; }
        }
        p = e ? e + 1 : p + L;
    }
    if (add && !had && ol + dl + 2 < 8190) { if (ol) out[ol++] = L';'; wmemcpy(out + ol, dir, dl); ol += dl; out[ol] = 0; }
    LONG r = RegSetValueExW(k, L"Path", 0, type == REG_SZ ? REG_SZ : REG_EXPAND_SZ, (const BYTE *)out, (DWORD)((ol + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
    DWORD_PTR res;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"Environment", SMTO_ABORTIFHUNG, 3000, &res);   /* new terminals see it */
    return r == ERROR_SUCCESS;
}

static BOOL make_shortcut(const wchar_t *exe, const wchar_t *lnk)
{
    IShellLinkW *sl = NULL;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl)) || !sl) return FALSE;
    sl->lpVtbl->SetPath(sl, exe);
    sl->lpVtbl->SetDescription(sl, L"c3code: a home for your coding agents");
    IPersistFile *pf = NULL;
    BOOL ok = FALSE;
    if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf)) && pf) { ok = SUCCEEDED(pf->lpVtbl->Save(pf, lnk, TRUE)); pf->lpVtbl->Release(pf); }
    sl->lpVtbl->Release(sl);
    return ok;
}

static void reg_str(HKEY k, const wchar_t *name, const wchar_t *v) { RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)v, (DWORD)((wcslen(v) + 1) * sizeof(wchar_t))); }
static void reg_dword(HKEY k, const wchar_t *name, DWORD v) { RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE *)&v, sizeof v); }

BOOL install_is_installed_copy(void)   /* is this c3code.exe the installed one? */
{
    wchar_t self[MAX_PATH], dir[MAX_PATH];
    if (!GetModuleFileNameW(NULL, self, MAX_PATH) || !install_dir(dir)) return FALSE;
    wchar_t *slash = wcsrchr(self, L'\\');
    if (slash) *slash = 0;
    return !_wcsicmp(self, dir);
}

int install_run(BOOL quiet)   /* 0 = installed */
{
    wchar_t dir[MAX_PATH], self[MAX_PATH], exe[MAX_PATH], lnk[MAX_PATH], unin[MAX_PATH + 40];
    if (!install_dir(dir) || !GetModuleFileNameW(NULL, self, MAX_PATH)) return 1;
    SHCreateDirectoryExW(NULL, dir, NULL);
    _snwprintf(exe, MAX_PATH - 1, L"%ls\\c3code.exe", dir);
    exe[MAX_PATH - 1] = 0;
    if (_wcsicmp(self, exe) && !CopyFileW(self, exe, FALSE)) {
        if (!quiet) MessageBoxW(NULL, L"Couldn't copy c3code into place. Is the installed c3code running? Quit it and try again.", APP_TITLE, MB_ICONWARNING | MB_OK);
        return 2;
    }
    path_edit(dir, TRUE);
    if (shortcut_path(lnk)) make_shortcut(exe, lnk);
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, UNINSTALL_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
        _snwprintf(unin, MAX_PATH + 39, L"\"%ls\" --uninstall", exe);
        unin[MAX_PATH + 39] = 0;
        reg_str(k, L"DisplayName", L"c3code");
        reg_str(k, L"DisplayVersion", WT(C3_VERSION));
        reg_str(k, L"Publisher", L"c3code");
        reg_str(k, L"InstallLocation", dir);
        reg_str(k, L"DisplayIcon", exe);
        reg_str(k, L"UninstallString", unin);
        reg_dword(k, L"NoModify", 1);
        reg_dword(k, L"NoRepair", 1);
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (GetFileAttributesExW(exe, GetFileExInfoStandard, &a)) reg_dword(k, L"EstimatedSize", a.nFileSizeLow / 1024 + 1);
        RegCloseKey(k);
    }
    if (!quiet) MessageBoxW(NULL, L"c3code is installed for you: it's in the Start menu, and \"c3code .\" opens a folder from any new terminal.\n\n"
                                  L"Uninstall it from Windows' installed apps whenever you like; your threads and settings stay.", APP_TITLE, MB_ICONINFORMATION | MB_OK);
    return 0;
}

int uninstall_run(BOOL quiet)
{
    wchar_t dir[MAX_PATH], lnk[MAX_PATH], exe[MAX_PATH];
    if (!install_dir(dir)) return 1;
    if (!quiet && MessageBoxW(NULL, L"Uninstall c3code? Your threads and settings stay, in case you come back.", APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) != IDOK) return 3;
    path_edit(dir, FALSE);
    if (shortcut_path(lnk)) DeleteFileW(lnk);
    RegDeleteKeyW(HKEY_CURRENT_USER, UNINSTALL_KEY);
    _snwprintf(exe, MAX_PATH - 1, L"%ls\\c3code.exe", dir);
    exe[MAX_PATH - 1] = 0;
    if (install_is_installed_copy()) {   /* it can't delete itself while running: a moment after it exits */
        wchar_t cmd[MAX_PATH * 2 + 120];
        _snwprintf(cmd, MAX_PATH * 2 + 119, L"cmd.exe /d /c ping -n 3 127.0.0.1 >nul & del /f /q \"%ls\" & rmdir \"%ls\"", exe, dir);
        cmd[MAX_PATH * 2 + 119] = 0;
        STARTUPINFOW si = { 0 };
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi;
        if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    } else {
        DeleteFileW(exe);
        RemoveDirectoryW(dir);
    }
    if (!quiet) MessageBoxW(NULL, L"c3code is uninstalled.", APP_TITLE, MB_ICONINFORMATION | MB_OK);
    return 0;
}

/* Before anything else: "--install" / "--uninstall" (with "--quiet": no questions). Returns the exit code, or -1. */
int install_main(void)
{
    int argc = 0, rc = -1;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return -1;
    BOOL quiet = FALSE;
    for (int i = 1; i < argc; i++) if (!_wcsicmp(argv[i], L"--quiet")) quiet = TRUE;
    if (argc >= 2 && (!_wcsicmp(argv[1], L"--install") || !_wcsicmp(argv[1], L"--uninstall"))) {
        CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
        rc = !_wcsicmp(argv[1], L"--install") ? install_run(quiet) : uninstall_run(quiet);
        CoUninitialize();
    }
    LocalFree(argv);
    return rc;
}

/* ---- its command ---- */

static BOOL cmd_install_when(Thread *t) { (void)t; return !install_is_installed_copy(); }
static void cmd_install_run(Thread *t) { (void)t; install_run(FALSE); }
CMD(k_cmd_install, 95, L"Install c3code for this user\x2026", L"Start menu, \"c3code .\" from any terminal, uninstall from installed apps", NULL, NULL, NULL, cmd_install_when, cmd_install_run)
