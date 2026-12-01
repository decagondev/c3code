/* c3code platform, Win32 (see platform/platform.h). */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <windows.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform/platform.h"

static wchar_t *wide(const char *u)
{
    if (!u) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, 0, u, -1, NULL, 0);
    wchar_t *w = malloc((size_t)n * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, u, -1, w, n);
    return w;
}

static char *narrow(const wchar_t *w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *u = malloc((size_t)n);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, u, n, NULL, NULL);
    return u;
}

static wchar_t *env_block(const char *const *extra)   /* the current environment, with overrides */
{
    wchar_t *cur = GetEnvironmentStringsW();
    size_t n = 0, xn = 0, nx = 0;
    for (const wchar_t *p = cur; *p; p += wcslen(p) + 1) n += wcslen(p) + 1;
    wchar_t **wx = NULL;
    for (; extra && extra[nx]; nx++) {}
    wx = calloc(nx + 1, sizeof *wx);
    for (size_t i = 0; i < nx; i++) { wx[i] = wide(extra[i]); xn += wcslen(wx[i]) + 1; }
    wchar_t *out = malloc((n + xn + 2) * sizeof(wchar_t)), *o = out;
    for (const wchar_t *p = cur; *p; p += wcslen(p) + 1) {
        const wchar_t *eq = wcschr(p + 1, L'=');
        size_t kl = eq ? (size_t)(eq - p) : wcslen(p);
        int overridden = 0;
        for (size_t i = 0; i < nx; i++) if (!_wcsnicmp(wx[i], p, kl) && wx[i][kl] == L'=') overridden = 1;
        if (overridden) continue;
        wcscpy(o, p);
        o += wcslen(p) + 1;
    }
    for (size_t i = 0; i < nx; i++) { wcscpy(o, wx[i]); o += wcslen(wx[i]) + 1; free(wx[i]); }
    *o = 0;
    free(wx);
    FreeEnvironmentStringsW(cur);
    return out;
}

static char *run_core(const char *cmdline, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code, size_t *len_out)
{
    if (exit_code) *exit_code = -1;
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE r = NULL, w = NULL;
    if (!CreatePipe(&r, &w, &sa, 0)) return NULL;
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si = { 0 };
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = si.hStdError = w;
    si.hStdInput = NULL;
    PROCESS_INFORMATION pi;
    wchar_t *cmd = wide(cmdline), *wcwd = wide(cwd), *envb = env ? env_block(env) : NULL;
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | (envb ? CREATE_UNICODE_ENVIRONMENT : 0), envb, wcwd, &si, &pi);
    free(cmd); free(wcwd); free(envb);
    CloseHandle(w);
    if (!ok) { CloseHandle(r); return NULL; }
    char *buf = malloc(cap + 1);
    size_t len = 0;
    DWORD got, start = GetTickCount();
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(r, NULL, 0, NULL, &avail, NULL)) break;   /* the pipe closed: it's done */
        if (avail) {
            char tmp[4096];
            if (!ReadFile(r, tmp, sizeof tmp, &got, NULL) || !got) break;
            if (len < cap) { size_t k = got < cap - len ? got : cap - len; memcpy(buf + len, tmp, k); len += k; }
            continue;
        }
        if (WaitForSingleObject(pi.hProcess, 20) == WAIT_OBJECT_0) {   /* exited: drain what's left */
            while (PeekNamedPipe(r, NULL, 0, NULL, &avail, NULL) && avail) {
                char tmp[4096];
                if (!ReadFile(r, tmp, sizeof tmp, &got, NULL) || !got) break;
                if (len < cap) { size_t k = got < cap - len ? got : cap - len; memcpy(buf + len, tmp, k); len += k; }
            }
            break;
        }
        if (GetTickCount() - start > ms) { TerminateProcess(pi.hProcess, 1); break; }
    }
    buf[len] = 0;
    if (len_out) *len_out = len;
    WaitForSingleObject(pi.hProcess, 2000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    if (exit_code) *exit_code = (int)code;
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(r);
    return buf;
}

char *pl_run(const char *cmdline, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code)
{
    return run_core(cmdline, cwd, env, cap, ms, exit_code, NULL);
}

char *pl_run_shell(const char *line, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code)
{
    size_t n = strlen(line) + 32;
    char *cmd = malloc(n);
    snprintf(cmd, n, "cmd.exe /d /s /c \"%s\"", line);
    char *o = run_core(cmd, cwd, env, cap, ms, exit_code, NULL);
    free(cmd);
    return o;
}

int pl_list_dir(const char *dir, int dirs_only, char ***names)
{
    *names = NULL;
    size_t dl = strlen(dir) + 3;
    char *pat = malloc(dl);
    snprintf(pat, dl, "%s\\*", dir);
    wchar_t *wp = wide(pat);
    free(pat);
    WIN32_FIND_DATAW fd;
    HANDLE h = wp ? FindFirstFileW(wp, &fd) : INVALID_HANDLE_VALUE;
    free(wp);
    if (h == INVALID_HANDLE_VALUE) return -1;
    int n = 0, cap = 0;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        if (dirs_only && !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        int L = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, NULL, 0, NULL, NULL);
        if (L <= 0) continue;
        if (n == cap) { cap = cap ? cap * 2 : 16; *names = realloc(*names, (size_t)cap * sizeof **names); }
        (*names)[n] = malloc((size_t)L);
        WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, (*names)[n++], L, NULL, NULL);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

int pl_remove_dir(const char *dir)
{
    wchar_t *wd = wide(dir);
    int ok = wd && RemoveDirectoryW(wd);
    free(wd);
    return ok;
}

int pl_make_dir(const char *dir)
{
    wchar_t *wd = wide(dir);
    if (!wd) return 0;
    CreateDirectoryW(wd, NULL);
    DWORD a = GetFileAttributesW(wd);
    free(wd);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

char *pl_run_len(const char *cmdline, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code, size_t *len)
{
    return run_core(cmdline, cwd, env, cap, ms, exit_code, len);
}

int pl_find_program(const char *name, char *out, size_t cap)
{
    wchar_t *wn = wide(name), path[MAX_PATH];
    DWORD n = SearchPathW(NULL, wn, L".exe", MAX_PATH, path, NULL);
    if (!n && !_wcsicmp(wn, L"git")) {   /* Git for Windows' usual places */
        wchar_t pf[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROGRAM_FILES, NULL, 0, pf))) {
            _snwprintf(path, MAX_PATH - 1, L"%ls\\Git\\cmd\\git.exe", pf);
            path[MAX_PATH - 1] = 0;
            if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) n = 1;
        }
    }
    free(wn);
    if (!n) return 0;
    char *u = narrow(path);
    snprintf(out, cap, "%s", u);
    free(u);
    return 1;
}

char pl_sep(void) { return '\\'; }

void pl_temp_path(const char *prefix, const char *ext, char *out, size_t cap)
{
    static LONG counter;
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    char *u = narrow(dir);
    snprintf(out, cap, "%s%s-%lu-%lu-%ld%s", u, prefix, GetCurrentProcessId(), GetCurrentThreadId(), InterlockedIncrement(&counter), ext ? ext : "");
    free(u);
}

char *pl_read_file(const char *path, size_t *len)
{
    wchar_t *wp = wide(path);
    FILE *f = _wfopen(wp, L"rb");
    free(wp);
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)(n > 0 ? n : 0) + 1);
    size_t got = n > 0 ? fread(b, 1, (size_t)n, f) : 0;
    b[got] = 0;
    fclose(f);
    if (len) *len = got;
    return b;
}

char *pl_read_file_at(const char *path, long long offset, size_t max, size_t *len, long long *size)
{
    if (len) *len = 0;
    if (size) *size = -1;
    wchar_t *wp = wide(path);
    FILE *f = _wfopen(wp, L"rb");
    free(wp);
    if (!f) return NULL;
    _fseeki64(f, 0, SEEK_END);
    long long n = (long long)_ftelli64(f);
    if (size) *size = n;
    if (offset < 0 || offset > n) offset = n;
    size_t want = (size_t)(n - offset) < max ? (size_t)(n - offset) : max;
    char *b = malloc(want + 1);
    _fseeki64(f, offset, SEEK_SET);
    size_t got = want ? fread(b, 1, want, f) : 0;
    b[got] = 0;
    fclose(f);
    if (len) *len = got;
    return b;
}

int pl_write_file(const char *path, const char *data, size_t len)
{
    wchar_t *wp = wide(path);
    FILE *f = _wfopen(wp, L"wb");
    free(wp);
    if (!f) return 0;
    size_t put = fwrite(data, 1, len, f);
    fclose(f);
    return put == len;
}

int pl_copy_file(const char *from, const char *to)
{
    wchar_t *a = wide(from), *b = wide(to);
    BOOL ok = CopyFileW(a, b, FALSE);
    free(a); free(b);
    return ok != 0;
}

int pl_delete_file(const char *path) { wchar_t *w = wide(path); BOOL ok = DeleteFileW(w); free(w); return ok != 0; }
int pl_move_file(const char *from, const char *to) { wchar_t *a = wide(from), *b = wide(to); BOOL ok = MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH); free(a); free(b); return ok != 0; }
int pl_exists(const char *path) { wchar_t *w = wide(path); DWORD a = GetFileAttributesW(w); free(w); return a != INVALID_FILE_ATTRIBUTES; }

/* ---------- long-running processes ---------- */

struct PlProc {
    HANDLE process, job, in_w, out_r, reader;
    pl_line_fn on_line;
    pl_done_fn on_done;
    void *ctx;
};

static DWORD WINAPI proc_reader(LPVOID arg)   /* split the output into lines */
{
    PlProc *p = arg;
    char buf[8192];
    size_t cap = 16384, len = 0;
    char *line = malloc(cap);
    DWORD n;
    while (ReadFile(p->out_r, buf, sizeof buf, &n, NULL) && n > 0) {
        for (DWORD i = 0; i < n; i++) {
            char c = buf[i];
            if (c == '\n') {
                if (len && line[len - 1] == '\r') len--;
                line[len] = 0;
                if (len && p->on_line) p->on_line(p->ctx, line);
                len = 0;
            } else {
                if (len + 2 >= cap) { cap *= 2; line = realloc(line, cap); }
                line[len++] = c;
            }
        }
    }
    if (len && p->on_line) { line[len] = 0; p->on_line(p->ctx, line); }
    free(line);
    if (p->on_done) p->on_done(p->ctx);
    return 0;
}

PlProc *pl_proc_start(const char *cmdline, const char *cwd, const char *stderr_path, pl_line_fn on_line, pl_done_fn on_done,
                      void *ctx, char *err, size_t errcap)
{
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE in_r = NULL, in_w = NULL, out_r = NULL, out_w = NULL, err_h = NULL;
    if (err && errcap) err[0] = 0;
    if (!CreatePipe(&in_r, &in_w, &sa, 0)) return NULL;
    if (!CreatePipe(&out_r, &out_w, &sa, 0)) { CloseHandle(in_r); CloseHandle(in_w); return NULL; }
    SetHandleInformation(in_w, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0);
    if (stderr_path) {
        wchar_t *wp = wide(stderr_path);
        err_h = CreateFileW(wp, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        free(wp);
        if (err_h == INVALID_HANDLE_VALUE) err_h = NULL;
    }
    STARTUPINFOW si = { 0 };
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = in_r;
    si.hStdOutput = out_w;
    si.hStdError = err_h ? err_h : out_w;
    PROCESS_INFORMATION pi;
    wchar_t *cmd = wide(cmdline), *wcwd = wide(cwd);
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, NULL, wcwd, &si, &pi);
    DWORD e = GetLastError();
    free(cmd); free(wcwd);
    CloseHandle(in_r);
    CloseHandle(out_w);
    if (err_h) CloseHandle(err_h);
    if (!ok) {
        CloseHandle(in_w);
        CloseHandle(out_r);
        if (err) snprintf(err, errcap, "error %lu", (unsigned long)e);
        return NULL;
    }
    PlProc *p = calloc(1, sizeof *p);
    p->job = CreateJobObjectW(NULL, NULL);   /* the tree goes together */
    if (p->job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info;
        ZeroMemory(&info, sizeof info);
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(p->job, JobObjectExtendedLimitInformation, &info, sizeof info);
        AssignProcessToJobObject(p->job, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    p->process = pi.hProcess;
    p->in_w = in_w;
    p->out_r = out_r;
    p->on_line = on_line;
    p->on_done = on_done;
    p->ctx = ctx;
    p->reader = CreateThread(NULL, 0, proc_reader, p, 0, NULL);
    return p;
}

int pl_proc_write(PlProc *p, const char *data, size_t len)
{
    DWORD written;
    if (!p || !p->in_w) return 0;
    return WriteFile(p->in_w, data, (DWORD)len, &written, NULL) && written == len;
}

void pl_proc_close_input(PlProc *p) { if (p && p->in_w) { CloseHandle(p->in_w); p->in_w = NULL; } }

void pl_proc_kill(PlProc *p)
{
    if (!p) return;
    if (p->job) TerminateJobObject(p->job, 1);
    else if (p->process) TerminateProcess(p->process, 1);
}

int pl_proc_finish(PlProc *p, unsigned wait_ms)
{
    if (!p) return -1;
    DWORD code = 0;
    if (p->reader) { WaitForSingleObject(p->reader, wait_ms); CloseHandle(p->reader); }
    if (p->process) { WaitForSingleObject(p->process, wait_ms); GetExitCodeProcess(p->process, &code); CloseHandle(p->process); }
    if (p->in_w) CloseHandle(p->in_w);
    if (p->out_r) CloseHandle(p->out_r);
    if (p->job) CloseHandle(p->job);
    free(p);
    return (int)code;
}

/* ---------- threads, and the main loop ---------- */

typedef struct { void (*fn)(void *); void *arg; } Job;
static DWORD WINAPI thread_trampoline(LPVOID a) { Job j = *(Job *)a; free(a); j.fn(j.arg); return 0; }

void pl_thread_start(void (*fn)(void *arg), void *arg)
{
    Job *j = malloc(sizeof *j);
    j->fn = fn;
    j->arg = arg;
    HANDLE h = CreateThread(NULL, 0, thread_trampoline, j, 0, NULL);
    if (h) CloseHandle(h); else { free(j); fn(arg); }   /* no thread: do it here */
}

static HWND g_main_sink;   /* a message-only window: posts to it run on the main thread */
#define PL_WM_RUN (WM_APP + 0x3F0)
static LRESULT CALLBACK sink_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == PL_WM_RUN) { ((void (*)(void *))wp)((void *)lp); return 0; }
    return DefWindowProcW(h, msg, wp, lp);
}

void pl_init(void)
{
    if (g_main_sink) return;
    WNDCLASSEXW wc = { 0 };
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = sink_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"C3PlatformSink";
    RegisterClassExW(&wc);
    g_main_sink = CreateWindowExW(0, L"C3PlatformSink", NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL);
}

int pl_post_main(void (*fn)(void *arg), void *arg)
{
    return g_main_sink && PostMessageW(g_main_sink, PL_WM_RUN, (WPARAM)fn, (LPARAM)arg);
}

/* ---------- the desktop ---------- */

char *pl_clipboard_text(void)
{
    char *val = NULL;
    if (!OpenClipboard(g_main_sink)) return NULL;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) { const wchar_t *w = GlobalLock(h); if (w) val = narrow(w); GlobalUnlock(h); }
    CloseClipboard();
    return val;
}

int pl_clipboard_set(const char *text)
{
    wchar_t *w = wide(text ? text : "");
    size_t bytes = (wcslen(w) + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    int ok = 0;
    if (mem) {
        memcpy(GlobalLock(mem), w, bytes);
        GlobalUnlock(mem);
        if (OpenClipboard(g_main_sink)) {
            EmptyClipboard();
            ok = SetClipboardData(CF_UNICODETEXT, mem) != NULL;
            CloseClipboard();
        }
        if (!ok) GlobalFree(mem);
    }
    free(w);
    return ok;
}

int pl_open(const char *target)
{
    wchar_t *w = wide(target);
    INT_PTR r = (INT_PTR)ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
    free(w);
    return r > 32;
}

/* ---------- networking ---------- */

struct PlSock { SOCKET s; };
static void wsa_init(void) { static int done; if (!done) { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); done = 1; } }

PlSock *pl_tcp_listen(int port, int any_address, char *err, size_t errcap)
{
    wsa_init();
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { snprintf(err, errcap, "socket failed (%d)", WSAGetLastError()); return NULL; }
    BOOL excl = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&excl, sizeof excl);
    struct sockaddr_in a = { 0 };
    a.sin_family = AF_INET;
    a.sin_port = htons((u_short)port);
    a.sin_addr.s_addr = htonl(any_address ? INADDR_ANY : INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 16)) {
        snprintf(err, errcap, "port %d is in use or not allowed (%d)", port, WSAGetLastError());
        closesocket(s);
        return NULL;
    }
    PlSock *p = calloc(1, sizeof *p);
    p->s = s;
    return p;
}

PlSock *pl_tcp_connect(const char *host, int port, char *err, size_t errcap)
{
    if (err && errcap) err[0] = 0;
    WSADATA wd;
    WSAStartup(MAKEWORD(2, 2), &wd);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    char ps[16];
    snprintf(ps, sizeof ps, "%d", port);
    if (getaddrinfo(host, ps, &hints, &res) || !res) { if (err) snprintf(err, errcap, "can't find %s", host); return NULL; }
    SOCKET s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s == INVALID_SOCKET || connect(s, res->ai_addr, (int)res->ai_addrlen)) {
        if (err) snprintf(err, errcap, "can't connect to %s:%d", host, port);
        if (s != INVALID_SOCKET) closesocket(s);
        freeaddrinfo(res);
        return NULL;
    }
    freeaddrinfo(res);
    PlSock *c = calloc(1, sizeof *c);
    c->s = s;
    return c;
}

PlSock *pl_tcp_accept(PlSock *l)
{
    SOCKET c = accept(l->s, NULL, NULL);
    if (c == INVALID_SOCKET) return NULL;
    PlSock *p = calloc(1, sizeof *p);
    p->s = c;
    return p;
}

int pl_sock_recv(PlSock *s, char *buf, int cap, unsigned ms)
{
    DWORD t = ms;
    setsockopt(s->s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t);
    int n = recv(s->s, buf, cap, 0);
    return n < 0 ? -1 : n;
}

int pl_sock_send(PlSock *s, const char *buf, size_t n)
{
    while (n) { int k = send(s->s, buf, n > 65536 ? 65536 : (int)n, 0); if (k <= 0) return 0; buf += k; n -= (size_t)k; }
    return 1;
}

void pl_sock_close(PlSock *s) { if (!s) return; closesocket(s->s); free(s); }

int pl_lan_address(char *out, size_t cap)
{
    wsa_init();
    char host[256];
    if (gethostname(host, sizeof host)) return 0;
    struct addrinfo hint = { 0 }, *res = NULL;
    hint.ai_family = AF_INET;
    if (getaddrinfo(host, NULL, &hint, &res)) return 0;
    int ok = 0;
    for (struct addrinfo *a = res; a && !ok; a = a->ai_next) {
        const struct sockaddr_in *in = (const struct sockaddr_in *)a->ai_addr;
        unsigned char *b = (unsigned char *)&in->sin_addr;
        if (b[0] == 127) continue;
        snprintf(out, cap, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
        ok = 1;
    }
    freeaddrinfo(res);
    return ok;
}

struct PlSem { HANDLE h; };
PlSem *pl_sem_new(void) { PlSem *s = malloc(sizeof *s); s->h = CreateSemaphoreW(NULL, 0, 1 << 20, NULL); return s; }
void pl_sem_wait(PlSem *s) { WaitForSingleObject(s->h, INFINITE); }
int pl_sem_wait_ms(PlSem *s, unsigned ms) { return WaitForSingleObject(s->h, ms) == WAIT_OBJECT_0; }
void pl_sem_post(PlSem *s) { ReleaseSemaphore(s->h, 1, NULL); }
void pl_sem_free(PlSem *s) { if (s) { CloseHandle(s->h); free(s); } }

void pl_random(void *buf, size_t n) { BCryptGenRandom(NULL, buf, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG); }

/* ---------- pseudo-terminals: ConPTY, looked up at run time ---------- */

typedef HRESULT (WINAPI *CreatePC_fn)(COORD, HANDLE, HANDLE, DWORD, void **);
typedef HRESULT (WINAPI *ResizePC_fn)(void *, COORD);
typedef void (WINAPI *ClosePC_fn)(void *);
static CreatePC_fn p_create; static ResizePC_fn p_resize; static ClosePC_fn p_close;
static int conpty_load(void)
{
    static int tried;
    if (!tried) {
        tried = 1;
        HMODULE k = GetModuleHandleW(L"kernel32.dll");
        p_create = (CreatePC_fn)(void *)GetProcAddress(k, "CreatePseudoConsole");
        p_resize = (ResizePC_fn)(void *)GetProcAddress(k, "ResizePseudoConsole");
        p_close = (ClosePC_fn)(void *)GetProcAddress(k, "ClosePseudoConsole");
    }
    return p_create && p_resize && p_close;
}
int pl_pty_available(void) { return conpty_load(); }

struct PlPty { void *pc; HANDLE process, in_w, out_r, reader; pl_data_fn on_data; pl_done_fn on_done; void *ctx; };

static DWORD WINAPI pty_reader(LPVOID arg)
{
    PlPty *p = arg;
    char buf[8192];
    DWORD n;
    while (ReadFile(p->out_r, buf, sizeof buf, &n, NULL) && n > 0) if (p->on_data) p->on_data(p->ctx, buf, n);
    if (p->on_done) p->on_done(p->ctx);
    return 0;
}

PlPty *pl_pty_start(const char *cmdline, const char *cwd, int cols, int rows, pl_data_fn on_data, pl_done_fn on_done,
                    void *ctx, char *err, size_t errcap)
{
    if (err && errcap) err[0] = 0;
    if (!conpty_load()) { if (err) snprintf(err, errcap, "this Windows has no pseudo-console (ConPTY)"); return NULL; }
    HANDLE in_r, in_w, out_r, out_w;
    if (!CreatePipe(&in_r, &in_w, NULL, 0)) return NULL;
    if (!CreatePipe(&out_r, &out_w, NULL, 0)) { CloseHandle(in_r); CloseHandle(in_w); return NULL; }
    void *pc = NULL;
    COORD size = { (SHORT)cols, (SHORT)rows };
    HRESULT hr = p_create(size, in_r, out_w, 0, &pc);
    CloseHandle(in_r);
    CloseHandle(out_w);
    if (FAILED(hr)) { CloseHandle(in_w); CloseHandle(out_r); if (err) snprintf(err, errcap, "CreatePseudoConsole failed (0x%lx)", (unsigned long)hr); return NULL; }
    STARTUPINFOEXW si;
    ZeroMemory(&si, sizeof si);
    si.StartupInfo.cb = sizeof si;
    SIZE_T asz = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &asz);
    si.lpAttributeList = HeapAlloc(GetProcessHeap(), 0, asz);
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &asz);
    UpdateProcThreadAttribute(si.lpAttributeList, 0, 0x00020016 /* PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE */, pc, sizeof pc, NULL, NULL);
    PROCESS_INFORMATION pi;
    wchar_t *cmd = wide(cmdline), *wcwd = wide(cwd);
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, FALSE, EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT, NULL, wcwd, &si.StartupInfo, &pi);
    DWORD e = GetLastError();
    free(cmd); free(wcwd);
    DeleteProcThreadAttributeList(si.lpAttributeList);
    HeapFree(GetProcessHeap(), 0, si.lpAttributeList);
    if (!ok) { p_close(pc); CloseHandle(in_w); CloseHandle(out_r); if (err) snprintf(err, errcap, "error %lu", (unsigned long)e); return NULL; }
    CloseHandle(pi.hThread);
    PlPty *p = calloc(1, sizeof *p);
    p->pc = pc; p->process = pi.hProcess; p->in_w = in_w; p->out_r = out_r;
    p->on_data = on_data; p->on_done = on_done; p->ctx = ctx;
    p->reader = CreateThread(NULL, 0, pty_reader, p, 0, NULL);
    return p;
}

int pl_pty_write(PlPty *p, const char *data, size_t n) { DWORD w; return p && WriteFile(p->in_w, data, (DWORD)n, &w, NULL) && w == n; }
void pl_pty_resize(PlPty *p, int cols, int rows) { if (p && p->pc) { COORD s = { (SHORT)cols, (SHORT)rows }; p_resize(p->pc, s); } }
void pl_pty_kill(PlPty *p) { if (p && p->process) TerminateProcess(p->process, 1); }

int pl_pty_finish(PlPty *p, unsigned wait_ms)
{
    if (!p) return -1;
    DWORD code = 0;
    if (p->pc) { p_close(p->pc); p->pc = NULL; }   /* closing the console ends the reader's pipe */
    if (p->reader) { WaitForSingleObject(p->reader, wait_ms); CloseHandle(p->reader); }
    if (p->process) { WaitForSingleObject(p->process, wait_ms); GetExitCodeProcess(p->process, &code); CloseHandle(p->process); }
    CloseHandle(p->in_w);
    CloseHandle(p->out_r);
    free(p);
    return (int)code;
}

/* ---------- HTTPS: WinHTTP (TLS by Windows) ---------- */

static char *https_request_len(const char *method, const char *url, const char *headers, const char *body, size_t body_len, int *status, char *err, size_t errcap, size_t *len_out)
{
    if (status) *status = 0;
    if (err && errcap) err[0] = 0;
    wchar_t *wurl = wide(url), host[256] = L"", path[2048] = L"";
    URL_COMPONENTS uc;
    ZeroMemory(&uc, sizeof uc);
    uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host; uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 1600;
    wchar_t extra[512] = L"";
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 511;
    if (!wurl || !WinHttpCrackUrl(wurl, 0, 0, &uc)) { free(wurl); if (err) snprintf(err, errcap, "not a web address"); return NULL; }
    free(wurl);
    wcsncat(path, extra, 2047 - wcslen(path));
    HINTERNET s = WinHttpOpen(L"c3code", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) s = WinHttpOpen(L"c3code", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET c = s ? WinHttpConnect(s, host, uc.nPort, 0) : NULL;
    wchar_t *wm = wide(method ? method : "GET");
    HINTERNET r = c ? WinHttpOpenRequest(c, wm, path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : NULL;
    free(wm);
    char *out = NULL;
    if (r) {
        WinHttpSetTimeouts(r, 10000, 15000, 30000, 60000);
        wchar_t *wh = headers ? wide(headers) : NULL;
        if (wh) for (wchar_t *p = wh; *p; p++) if (*p == L'\n') *p = L'\r';   /* \r separated is fine for WinHTTP; make it \r\n */
        size_t hl = wh ? wcslen(wh) : 0;
        wchar_t *crlf = hl ? malloc((hl * 2 + 1) * sizeof(wchar_t)) : NULL;
        if (crlf) { size_t k = 0; for (size_t i = 0; i < hl; i++) { if (wh[i] == L'\r') { crlf[k++] = L'\r'; crlf[k++] = L'\n'; } else crlf[k++] = wh[i]; } crlf[k] = 0; }
        DWORD bl = body ? (DWORD)(body_len != (size_t)-1 ? body_len : strlen(body)) : 0;
        BOOL ok = WinHttpSendRequest(r, crlf ? crlf : WINHTTP_NO_ADDITIONAL_HEADERS, crlf ? (DWORD)-1L : 0, (LPVOID)body, bl, bl, 0) && WinHttpReceiveResponse(r, NULL);
        free(wh); free(crlf);
        if (ok) {
            DWORD code = 0, sz = sizeof code;
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
            if (status) *status = (int)code;
            size_t cap = 65536, len = 0;
            out = malloc(cap + 1);
            DWORD avail, got;
            while (WinHttpQueryDataAvailable(r, &avail) && avail) {
                if (len + avail > cap) { while (len + avail > cap) cap *= 2; if (cap > (64u << 20)) break; out = realloc(out, cap + 1); }
                if (!WinHttpReadData(r, out + len, avail, &got) || !got) break;
                len += got;
            }
            out[len] = 0;
            if (len_out) *len_out = len;
        } else if (err) snprintf(err, errcap, "couldn't reach %ls (error %lu)", host, (unsigned long)GetLastError());
    } else if (err) snprintf(err, errcap, "couldn't open a connection to %ls", host);
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return out;
}

char *pl_https_request(const char *method, const char *url, const char *headers, const char *body, int *status, char *err, size_t errcap)
{
    return https_request_len(method, url, headers, body, (size_t)-1, status, err, errcap, NULL);
}

char *pl_https_request_bin(const char *method, const char *url, const char *headers, const void *body, size_t body_len, int *status, char *err, size_t errcap, size_t *resp_len)
{
    return https_request_len(method, url, headers, body, body_len, status, err, errcap, resp_len);
}

int pl_https_download(const char *url, const char *path, int *status, char *err, size_t errcap)   /* the bytes, to a file */
{
    size_t len = 0;
    int st = 0;
    char *b = https_request_len("GET", url, NULL, NULL, 0, &st, err, errcap, &len);
    if (status) *status = st;
    int ok = b && st >= 200 && st < 300 && pl_write_file(path, b, len);
    if (b && !ok && err && errcap && !err[0]) snprintf(err, errcap, "HTTP %d", st);
    free(b);
    return ok;
}

/* ---------- secrets: DPAPI ---------- */

static const char k_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static char *b64enc(const unsigned char *d, size_t n)
{
    char *o = malloc(n * 4 / 3 + 5), *p = o;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = d[i] << 16 | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        *p++ = k_b64[v >> 18 & 63]; *p++ = k_b64[v >> 12 & 63];
        *p++ = i + 1 < n ? k_b64[v >> 6 & 63] : '='; *p++ = i + 2 < n ? k_b64[v & 63] : '=';
    }
    *p = 0;
    return o;
}
static unsigned char *b64dec(const char *s, size_t *n)
{
    size_t L = strlen(s);
    unsigned char *o = malloc(L * 3 / 4 + 3);
    size_t k = 0;
    unsigned v = 0;
    int bits = 0;
    for (size_t i = 0; i < L; i++) {
        const char *q = strchr(k_b64, s[i]);
        if (!q || s[i] == '=') continue;
        v = v << 6 | (unsigned)(q - k_b64); bits += 6;
        if (bits >= 8) { bits -= 8; o[k++] = (unsigned char)(v >> bits & 255); }
    }
    *n = k;
    return o;
}
char *pl_protect(const char *plain)
{
    DATA_BLOB in = { (DWORD)strlen(plain), (BYTE *)plain }, out = { 0, NULL };
    if (!CryptProtectData(&in, L"c3code", NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return NULL;
    char *s = b64enc(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return s;
}
char *pl_unprotect(const char *sealed)
{
    size_t n = 0;
    unsigned char *raw = b64dec(sealed ? sealed : "", &n);
    DATA_BLOB in = { (DWORD)n, raw }, out = { 0, NULL };
    char *s = NULL;
    if (n && CryptUnprotectData(&in, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        s = malloc(out.cbData + 1);
        memcpy(s, out.pbData, out.cbData);
        s[out.cbData] = 0;
        LocalFree(out.pbData);
    }
    free(raw);
    return s;
}

/* ---------- the terminal ---------- */

static HANDLE g_tin, g_tout;
static DWORD g_tin_mode, g_tout_mode;
static UINT g_tcp_in, g_tcp_out;
static int g_tterm_on;
static const char k_tenter[] = "\x1b[?1049h\x1b[?2004h\x1b[?1000h\x1b[?1002h\x1b[?1006h";
static const char k_tleave[] = "\x1b[?1006l\x1b[?1002l\x1b[?1000l\x1b[?2004l\x1b[0m\x1b[?25h\x1b[?1049l";

int pl_term_write(const char *s, size_t n)
{
    DWORD put;
    while (n) { if (!WriteFile(g_tout ? g_tout : GetStdHandle(STD_OUTPUT_HANDLE), s, (DWORD)n, &put, NULL) || !put) return 0; s += put; n -= put; }
    return 1;
}

int pl_term_open(void)
{
    if (g_tterm_on) return 1;
    g_tin = GetStdHandle(STD_INPUT_HANDLE);
    g_tout = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!GetConsoleMode(g_tin, &g_tin_mode) || !GetConsoleMode(g_tout, &g_tout_mode)) return 0;
    if (!SetConsoleMode(g_tout, g_tout_mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN)) return 0;   /* no VT: too old */
    if (!SetConsoleMode(g_tin, ENABLE_VIRTUAL_TERMINAL_INPUT | ENABLE_WINDOW_INPUT | ENABLE_EXTENDED_FLAGS)) { SetConsoleMode(g_tout, g_tout_mode); return 0; }
    g_tcp_in = GetConsoleCP();
    g_tcp_out = GetConsoleOutputCP();
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
    g_tterm_on = 1;
    pl_term_write(k_tenter, sizeof k_tenter - 1);
    return 1;
}

void pl_term_close(void)
{
    if (!g_tterm_on) return;
    pl_term_write(k_tleave, sizeof k_tleave - 1);
    SetConsoleMode(g_tin, g_tin_mode);
    SetConsoleMode(g_tout, g_tout_mode);
    SetConsoleCP(g_tcp_in);
    SetConsoleOutputCP(g_tcp_out);
    g_tterm_on = 0;
}

int pl_term_size(int *cols, int *rows)
{
    CONSOLE_SCREEN_BUFFER_INFO b;
    if (GetConsoleScreenBufferInfo(g_tout ? g_tout : GetStdHandle(STD_OUTPUT_HANDLE), &b)) {
        *cols = b.srWindow.Right - b.srWindow.Left + 1;
        *rows = b.srWindow.Bottom - b.srWindow.Top + 1;
        return 1;
    }
    *cols = 80; *rows = 24;
    return 0;
}

int pl_term_read(char *buf, int cap, unsigned ms, int *resized)   /* VT input: key records carry the bytes, as UTF-16 */
{
    if (resized) *resized = 0;
    if (WaitForSingleObject(g_tin, ms) != WAIT_OBJECT_0) return 0;
    INPUT_RECORD rec[64];
    DWORD got = 0;
    if (!ReadConsoleInputW(g_tin, rec, 64, &got)) return 0;
    int n = 0;
    static WCHAR high;   /* the first half of a surrogate pair */
    for (DWORD i = 0; i < got; i++) {
        if (rec[i].EventType == WINDOW_BUFFER_SIZE_EVENT) { if (resized) *resized = 1; continue; }
        if (rec[i].EventType != KEY_EVENT || !rec[i].Event.KeyEvent.bKeyDown) continue;
        WCHAR c = rec[i].Event.KeyEvent.uChar.UnicodeChar;
        if (!c) continue;
        WCHAR pair[2] = { c, 0 };
        int wl = 1;
        if (c >= 0xD800 && c <= 0xDBFF) { high = c; continue; }
        if (c >= 0xDC00 && c <= 0xDFFF && high) { pair[0] = high; pair[1] = c; wl = 2; high = 0; }
        for (WORD r = 0; r < (rec[i].Event.KeyEvent.wRepeatCount ? rec[i].Event.KeyEvent.wRepeatCount : 1); r++) {
            if (n + 4 >= cap) break;
            n += WideCharToMultiByte(CP_UTF8, 0, pair, wl, buf + n, cap - n, NULL, NULL);
        }
    }
    return n;
}

unsigned long long pl_now_ms(void) { return GetTickCount64(); }
unsigned long long pl_wall_ms(void)   /* FILETIME: 100 ns since 1601 */
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    unsigned long long v = ((unsigned long long)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return v / 10000ull - 11644473600000ull;
}
