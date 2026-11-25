/* c3code tests: screen readers, on Windows (roadmap 35). Run from a folder holding c3code.exe, acc_probe.exe and
 * uia_probe.exe: it starts c3code with a data folder of its own (C3CODE_DATA_DIR: nothing of an existing c3code's is
 * read or changed), three threads, and the terminal showing screen.txt as a program wrote it (C3_TEST_TERM_SCREEN; no
 * shell); then reads what a screen reader is given, into results\:
 *   env.json        Windows' version, whether a screen reader is running
 *   acc.json        Active Accessibility (acc_probe): the thread list, the tabs, the announcer...
 *   uia_tree.json   UI Automation's control view of the main window, as Narrator walks it
 *   uia_term.json   the terminal through UI Automation's text pattern, from another process
 * and closes c3code. results\done.txt says it finished. */
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <wchar.h>
#include <time.h>

static wchar_t g_dir[MAX_PATH];
static void path(wchar_t *o, const wchar_t *name) { _snwprintf(o, MAX_PATH - 1, L"%ls\\%ls", g_dir, name); o[MAX_PATH - 1] = 0; }

static DWORD run(const wchar_t *cmd, DWORD wait_ms)   /* a probe, in this folder; its exit code */
{
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi;
    wchar_t c[1024];
    _snwprintf(c, 1023, L"%ls", cmd);
    c[1023] = 0;
    if (!CreateProcessW(NULL, c, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, g_dir, &si, &pi)) return (DWORD)-1;
    WaitForSingleObject(pi.hProcess, wait_ms);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

static DWORD g_pid;
static HWND g_main, g_term;
static BOOL CALLBACK find(HWND h, LPARAM lp)
{
    (void)lp;
    DWORD pid = 0;
    wchar_t c[40];
    GetWindowThreadProcessId(h, &pid);
    if (pid != g_pid) return TRUE;
    GetClassNameW(h, c, 40);
    if (!wcscmp(c, L"C3CodeMain")) g_main = h;
    if (!wcscmp(c, L"C3Terminal") && IsWindowVisible(h)) g_term = h;
    return TRUE;
}

static void write_file(const wchar_t *name, const char *text)
{
    wchar_t p[MAX_PATH];
    path(p, name);
    FILE *f = _wfopen(p, L"wb");
    if (f) { fputs(text, f); fclose(f); }
}

static void json_path(char *o, size_t cap, const wchar_t *w)   /* a path inside a JSON string: UTF-8, backslashes doubled */
{
    char u[MAX_PATH * 3];
    WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, NULL, NULL);
    size_t k = 0;
    for (const char *p = u; *p && k + 3 < cap; p++) { if (*p == '\\') o[k++] = '\\'; o[k++] = *p; }
    o[k] = 0;
}

static void keys_terminal(void)   /* Ctrl+Shift+`: the terminal */
{
    INPUT in[6] = { 0 };
    WORD vk[3] = { VK_CONTROL, VK_SHIFT, VK_OEM_3 };
    for (int i = 0; i < 3; i++) { in[i].type = INPUT_KEYBOARD; in[i].ki.wVk = vk[i]; }
    for (int i = 0; i < 3; i++) { in[3 + i].type = INPUT_KEYBOARD; in[3 + i].ki.wVk = vk[2 - i]; in[3 + i].ki.dwFlags = KEYEVENTF_KEYUP; }
    SendInput(6, in, sizeof in[0]);
}

/* every c3code.exe started from this folder (by this check, now or before): ended; how many */
static int sweep(const wchar_t *exe)
{
    int n = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe = { sizeof pe };
    for (BOOL ok = Process32FirstW(snap, &pe); snap != INVALID_HANDLE_VALUE && ok; ok = Process32NextW(snap, &pe)) {
        if (_wcsicmp(pe.szExeFile, L"c3code.exe")) continue;
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
        wchar_t img[MAX_PATH];
        DWORD len = MAX_PATH;
        if (h && QueryFullProcessImageNameW(h, 0, img, &len) && !_wcsicmp(img, exe)) {   /* (only this folder's: never another c3code) */
            TerminateProcess(h, 0);
            WaitForSingleObject(h, 5000);
            n++;
        }
        if (h) CloseHandle(h);
    }
    if (snap != INVALID_HANDLE_VALUE) CloseHandle(snap);
    return n;
}

int wmain(void)
{
    GetModuleFileNameW(NULL, g_dir, MAX_PATH);
    wchar_t *slash = wcsrchr(g_dir, L'\\');
    if (slash) *slash = 0;
    wchar_t data[MAX_PATH], threads[MAX_PATH], res[MAX_PATH], screen[MAX_PATH], exe[MAX_PATH], p[MAX_PATH];
    path(data, L"data");
    path(res, L"results");
    path(screen, L"screen.txt");
    path(exe, L"c3code.exe");
    CreateDirectoryW(data, NULL);
    CreateDirectoryW(res, NULL);
    _snwprintf(threads, MAX_PATH - 1, L"%ls\\threads", data);
    CreateDirectoryW(threads, NULL);
    path(p, L"results\\done.txt");
    DeleteFileW(p);

    /* what Windows is, and whether a screen reader is running */
    OSVERSIONINFOEXW v = { sizeof v };
    LONG (WINAPI *rtl)(OSVERSIONINFOEXW *) = (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (rtl) rtl(&v);
    BOOL sr = FALSE;
    SystemParametersInfoW(SPI_GETSCREENREADER, 0, &sr, 0);
    char env[300];
    snprintf(env, sizeof env, "{\"windows\": \"%lu.%lu.%lu\", \"screen_reader_running\": %s}\n", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, sr ? "true" : "false");
    write_file(L"results\\env.json", env);

    /* the data folder's index: three threads in this folder, the first open with its terminal */
    char folder[MAX_PATH * 4], idx[4096];
    json_path(folder, sizeof folder, g_dir);
    long long now = (long long)time(NULL);
    snprintf(idx, sizeof idx,
             "{\"current\":\"t1\",\"tabs\":[\"t1\",\"t2\"],\"settings\":{\"terminal_pty\":true},\"threads\":["
             "{\"uid\":\"t1\",\"title\":\"Screen reader check\",\"folder\":\"%s\",\"mode\":0,\"provider\":0,\"session\":\"\",\"model\":\"\",\"has_messages\":true,\"created\":%lld,\"updated\":%lld},"
             "{\"uid\":\"t2\",\"title\":\"Second thread\",\"folder\":\"%s\",\"mode\":0,\"provider\":0,\"session\":\"\",\"model\":\"\",\"created\":%lld,\"updated\":%lld},"
             "{\"uid\":\"t3\",\"title\":\"Third thread\",\"folder\":\"%s\",\"mode\":0,\"provider\":1,\"session\":\"\",\"model\":\"\",\"created\":%lld,\"updated\":%lld}]}\n",
             folder, now, now, folder, now - 60, now - 60, folder, now - 120, now - 120);
    write_file(L"data\\index.json", idx);

    int before = sweep(exe);   /* one left from an earlier run */
    SetEnvironmentVariableW(L"C3CODE_DATA_DIR", data);
    SetEnvironmentVariableW(L"C3_TEST_TERM_SCREEN", screen);
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi;
    wchar_t cmd[MAX_PATH + 4];
    _snwprintf(cmd, MAX_PATH + 3, L"\"%ls\"", exe);
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, g_dir, &si, &pi)) { write_file(L"results\\done.txt", "c3code.exe didn't start\n"); return 1; }
    g_pid = pi.dwProcessId;
    wchar_t pid[24];
    _snwprintf(pid, 23, L"%lu", (unsigned long)g_pid);
    SetEnvironmentVariableW(L"C3_PROBE_PID", pid);
    for (int i = 0; i < 80 && !g_main; i++) { EnumWindows(find, 0); if (!g_main) Sleep(250); }
    Sleep(3000);
    run(L"acc_probe.exe results\\acc.json", 30000);
    run(L"uia_probe.exe results\\uia_tree.json tree", 60000);

    for (int tries = 0; tries < 3 && !g_term; tries++) {   /* the terminal, as you'd open it */
        AllowSetForegroundWindow(g_pid);
        SetForegroundWindow(g_main);
        Sleep(500);
        keys_terminal();
        for (int i = 0; i < 20 && !g_term; i++) { Sleep(250); EnumWindows(find, 0); }
    }
    Sleep(1000);
    run(L"uia_probe.exe results\\uia_term.json", 60000);

    PostMessageW(g_main, WM_CLOSE, 0, 0);
    char how[200] = "closed";
    if (WaitForSingleObject(pi.hProcess, 8000) != WAIT_OBJECT_0) {   /* (it didn't close: ended, and said so) */
        BOOL ok = TerminateProcess(pi.hProcess, 0);
        DWORD w = WaitForSingleObject(pi.hProcess, 5000);
        snprintf(how, sizeof how, "terminated (%s, %s)", ok ? "ok" : "failed", w == WAIT_OBJECT_0 ? "gone" : "still there");
    }
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    Sleep(500);
    int after = sweep(exe);   /* anything of this folder's still running: ended, and counted */
    char done[400];
    snprintf(done, sizeof done, "%s\nc3code: %s, exit code %lu\nleft running from before: %d; after: %d\n", g_term ? "finished" : "finished, but the terminal didn't open", how, (unsigned long)code, before, after);
    write_file(L"results\\done.txt", done);
    return 0;
}
