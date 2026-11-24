/* c3code: features/updates.c. Updates from a source you choose (a GitHub repository, owner/repo, or a JSON feed): a
 * daily check, a chip when there's a newer c3code, and "Update now": download beside c3code.exe, check its SHA-256 when
 * the release gives one, swap the files (the old one is cleared at the next start) and restart. No source, no checks. */
#include "app/c3.h"
#include "work/update_check.h"
#include "core/sha256.h"

char g_update_source[300];     /* "owner/repo" or an http(s) feed; empty: never check */
long long g_update_last;       /* the last automatic check (unix seconds) */
static UpdateInfo g_upd;       /* the newer release found */

typedef struct { BOOL quiet, ok, newer; UpdateInfo info; char err[200]; } CheckJob;
static void check_deliver(void *arg);
static void check_worker(void *arg)
{
    CheckJob *j = arg;
    char url[700];
    if (update_feed_url(g_update_source, url, sizeof url)) {
        int st = 0;
        char *o = pl_https_request("GET", url, "User-Agent: c3code\r\nAccept: application/json\r\n", NULL, &st, j->err, sizeof j->err);
        j->ok = o && st >= 200 && st < 300 && update_parse(o, &j->info);
        if (j->ok) j->newer = update_newer(j->info.version, C3_VERSION);
        else if (!j->err[0]) snprintf(j->err, sizeof j->err, st ? "the source answered %d" : "no answer from the source", st);
        free(o);
    } else snprintf(j->err, sizeof j->err, "the update source isn't owner/repo or a web address");
    pl_post_main(check_deliver, j);
}

typedef struct { UpdateInfo info; wchar_t self[MAX_PATH], next[MAX_PATH]; BOOL ok; char err[200]; } GetJob;
static void get_deliver(void *arg);
static void get_worker(void *arg)   /* download, then check it's what the release says */
{
    GetJob *j = arg;
    char *n8 = wide_to_utf8(j->next);
    int st = 0;
    j->ok = n8 && pl_https_download(j->info.url, n8, &st, j->err, sizeof j->err);
    if (j->ok) {
        size_t len = 0;
        char *b = pl_read_file(n8, &len);
        if (!b || len < 1024 || b[0] != 'M' || b[1] != 'Z') { j->ok = FALSE; snprintf(j->err, sizeof j->err, "the download isn't a Windows program"); }
        else if (j->info.sha256[0]) {
            char h[65];
            sha256_hex(b, len, h);
            if (_stricmp(h, j->info.sha256)) { j->ok = FALSE; snprintf(j->err, sizeof j->err, "the download's SHA-256 doesn't match the release's"); }
        }
        free(b);
        if (!j->ok) DeleteFileW(j->next);
    }
    free(n8);
    pl_post_main(get_deliver, j);
}

static void get_deliver(void *arg)   /* swap the files, start the new one, close this one */
{
    GetJob *j = arg;
    if (!j->ok) {
        wchar_t m[300];
        _snwprintf(m, 299, L"The update didn't work: %hs. c3code is unchanged.", j->err);
        m[299] = 0;
        MessageBoxW(g_hwnd, m, APP_TITLE, MB_ICONWARNING | MB_OK);
        free(j);
        return;
    }
    wchar_t old[MAX_PATH];
    _snwprintf(old, MAX_PATH - 1, L"%ls", j->self);
    wchar_t *dot = wcsrchr(old, L'.');
    if (dot) *dot = 0;
    wcscat(old, L".old.exe");
    DeleteFileW(old);
    if (!MoveFileExW(j->self, old, MOVEFILE_REPLACE_EXISTING)) {   /* a running program can be renamed, not overwritten */
        MessageBoxW(g_hwnd, L"Couldn't make room for the new version (is c3code's folder read-only?).", APP_TITLE, MB_ICONWARNING | MB_OK);
        DeleteFileW(j->next);
        free(j);
        return;
    }
    if (!MoveFileExW(j->next, j->self, MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(old, j->self, MOVEFILE_REPLACE_EXISTING);   /* put it back */
        MessageBoxW(g_hwnd, L"Couldn't put the new version in place; c3code is unchanged.", APP_TITLE, MB_ICONWARNING | MB_OK);
        free(j);
        return;
    }
    save_index();
    STARTUPINFOW si = { 0 };
    si.cb = sizeof si;
    PROCESS_INFORMATION pi;
    wchar_t cmd[MAX_PATH + 4];
    _snwprintf(cmd, MAX_PATH + 3, L"\"%ls\"", j->self);
    cmd[MAX_PATH + 3] = 0;
    HWND keep = g_hwnd;
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    free(j);
    g_close_to_tray = FALSE;   /* really close this one, saving everything */
    PostMessageW(keep, WM_CLOSE, 0, 0);
}

static void update_now(void)
{
    if (!g_upd.url[0]) return;
    GetJob *j = calloc(1, sizeof *j);
    j->info = g_upd;
    GetModuleFileNameW(NULL, j->self, MAX_PATH);
    _snwprintf(j->next, MAX_PATH - 1, L"%ls", j->self);
    wchar_t *dot = wcsrchr(j->next, L'.');
    if (dot) *dot = 0;
    wcscat(j->next, L".new.exe");
    wcscpy(g_flash, L"Downloading the update\x2026");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    pl_thread_start(get_worker, j);
}

static void update_chip_run(Thread *t)   /* the chip: update now, see what's new, or not now */
{
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, L"Update now (c3code restarts)");
    AppendMenuW(m, MF_STRING, 2, L"What's new");
    AppendMenuW(m, MF_STRING, 3, L"Not now");
    POINT pt;
    GetCursorPos(&pt);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd == 1) update_now();
    else if (cmd == 2) {
        wchar_t title[80], *notes = utf8_to_wide(g_upd.notes[0] ? g_upd.notes : "No notes came with this release.");
        _snwprintf(title, 79, L"What's new in c3code %hs", g_upd.version);
        MessageBoxW(g_hwnd, notes ? notes : L"", title, MB_ICONINFORMATION | MB_OK);
        free(notes);
    }
    if (cmd == 1 || cmd == 3) { t->offer = 0; free(t->offer_data); t->offer_data = NULL; if (t == g_cur) update_attach_ui(); }
}

static void check_deliver(void *arg)
{
    CheckJob *j = arg;
    if (j->ok && j->newer) {
        g_upd = j->info;
        wchar_t lab[120];
        _snwprintf(lab, 119, L"\x2B06  c3code %hs is available", g_upd.version);
        lab[119] = 0;
        if (g_cur && !g_cur->offer) offer_set(g_cur, lab, update_chip_run, xstrdup(g_upd.version));
        wcsncpy(g_flash, lab + 3, 119);
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    } else if (!j->quiet) {
        wchar_t m[300];
        if (j->ok) _snwprintf(m, 299, L"c3code is up to date (%hs).", C3_VERSION);
        else _snwprintf(m, 299, L"Couldn't check for updates: %hs.", j->err);
        m[299] = 0;
        MessageBoxW(g_hwnd, m, APP_TITLE, j->ok ? MB_ICONINFORMATION | MB_OK : MB_ICONWARNING | MB_OK);
    }
    free(j);
}

static void update_source_ask(void)
{
    wchar_t src[300];
    utf8_to_wbuf(g_update_source, src, 300);
    g_prompt_ok_label = L"Save";
    BOOL ok = prompt_text(L"Where c3code's releases are", L"A GitHub repository as owner/repo, or the address of a JSON feed. Empty: never check.", src, 300);
    g_prompt_ok_label = NULL;
    if (!ok) return;
    char *u = wide_to_utf8(src);
    u8_set(g_update_source, sizeof g_update_source, u ? u : "");
    free(u);
    save_index();
}

void update_check(BOOL quiet)
{
    if (!g_update_source[0]) { if (!quiet) update_source_ask(); if (!g_update_source[0]) return; }
    CheckJob *j = calloc(1, sizeof *j);
    j->quiet = quiet;
    pl_thread_start(check_worker, j);
}

static wchar_t g_old_exe[MAX_PATH];
static void clear_old_worker(void *arg)   /* the old version may still be closing: its file goes once it has */
{
    (void)arg;
    for (int i = 0; i < 60 && GetFileAttributesW(g_old_exe) != INVALID_FILE_ATTRIBUTES; i++) {
        if (DeleteFileW(g_old_exe)) break;
        Sleep(500);
    }
}

void updates_startup(void)   /* clear an old version's leftover; check once a day */
{
    wchar_t self[MAX_PATH];
    if (GetModuleFileNameW(NULL, self, MAX_PATH)) {
        wcscpy(g_old_exe, self);
        wchar_t *dot = wcsrchr(g_old_exe, L'.');
        if (dot) *dot = 0;
        wcscat(g_old_exe, L".old.exe");
        if (GetFileAttributesW(g_old_exe) != INVALID_FILE_ATTRIBUTES && !DeleteFileW(g_old_exe)) pl_thread_start(clear_old_worker, NULL);
    }
    long long now = (long long)time(NULL);
    if (g_update_source[0] && now - g_update_last > 86400) { g_update_last = now; save_index(); update_check(TRUE); }
}

static void updates_settings_save(cJSON *st)
{
    cJSON_AddStringToObject(st, "update_source", g_update_source);
    cJSON_AddNumberToObject(st, "update_last", (double)g_update_last);
}
static void updates_settings_load(const cJSON *st)
{
    if (jstr(st, "update_source")) u8_set(g_update_source, sizeof g_update_source, jstr(st, "update_source"));
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(st, "update_last");
    if (cJSON_IsNumber(v)) g_update_last = (long long)v->valuedouble;
}

SETTINGS_HOOK(k_sh_updates, updates_settings_save, updates_settings_load)

/* ---- its command and setting ---- */

static void cmd_update_run(Thread *t) { (void)t; update_check(FALSE); }
CMD(k_cmd_update, 96, L"Check for updates", L"from the source in Settings > Updates", NULL, NULL, NULL, NULL, cmd_update_run)
static void mi_update_run(const MenuCtx *c) { (void)c; update_source_ask(); }
MENU_ITEM(k_mi_update, MENU_SETTINGS, 115, L"Updates\x2026", NULL, NULL, NULL, NULL, mi_update_run)
