#include "app/c3.h"

/* this file's own functions */
static void git_result_deliver(void *x);
static void git_worker(void *arg);
static void git_result(GitResult *g);

/* c3code: git/status.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- git status (background) ---------- */

#define WM_APP_GIT (WM_APP + 5)


/* Run a command, capture stdout (up to cap bytes), wait at most ms. Returns malloc'd output or NULL. */

char *run_capture(const wchar_t *cmdline, const wchar_t *cwd, size_t cap, DWORD ms, DWORD *exit_code)
{
    return run_capture_env(cmdline, cwd, cap, ms, exit_code, NULL);
}

char *run_capture_env(const wchar_t *cmdline, const wchar_t *cwd, size_t cap, DWORD ms, DWORD *exit_code, const wchar_t *extra_env)
{   /* platform/pl_run, in wide strings: extra_env is a double-NUL-terminated list of NAME=value */
    char *cmd8 = wide_to_utf8(cmdline), *cwd8 = cwd ? wide_to_utf8(cwd) : NULL, *envs[32];
    int n = 0;
    for (const wchar_t *e = extra_env; e && *e && n < 31; e += wcslen(e) + 1) envs[n++] = wide_to_utf8(e);
    envs[n] = NULL;
    int code = 1;
    char *out = pl_run(cmd8 ? cmd8 : "", cwd8, n ? (const char *const *)envs : NULL, cap, ms, &code);
    if (exit_code) *exit_code = (DWORD)code;
    for (int i = 0; i < n; i++) free(envs[i]);
    free(cmd8);
    free(cwd8);
    return out;
}

BOOL find_git(wchar_t *out)
{
    if (SearchPathW(NULL, L"git", L".exe", MAX_PATH, out, NULL)) return TRUE;
    wchar_t pf[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROGRAM_FILES, NULL, 0, pf))) {
        _snwprintf(out, MAX_PATH - 1, L"%ls\\Git\\cmd\\git.exe", pf);
        out[MAX_PATH - 1] = 0;
        if (GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES) return TRUE;
    }
    return FALSE;
}


static void git_result_deliver(void *x) { git_result((GitResult *)x); }   /* on the main thread (platform/pl_post_main) */

static void git_worker(void *arg)   /* a background thread (platform/pl_thread_start) */
{
    GitResult *g = arg;
    wchar_t git[MAX_PATH], cmd[MAX_PATH * 2 + 80];
    if (find_git(git)) {
        _snwprintf(cmd, MAX_PATH * 2 + 79, L"\"%ls\" status --porcelain=v1 --branch --untracked-files=normal", git);
        cmd[MAX_PATH * 2 + 79] = 0;
        DWORD code = 1;
        char *out = run_capture(cmd, g->folder, 1 << 20, 5000, &code);
        if (out && code == 0) {
            g->repo = TRUE;
            for (char *p = out; *p; ) {
                char *nl = strchr(p, '\n');
                if (nl) *nl = 0;
                size_t L = strlen(p);
                if (L && p[L - 1] == '\r') p[--L] = 0;
                if (!strncmp(p, "## ", 3)) {   /* "## main...origin/main [ahead 1]" or "## No commits yet on main" */
                    const char *b = p + 3;
                    if (!strncmp(b, "No commits yet on ", 18)) b += 18;
                    else if (!strncmp(b, "HEAD (no branch)", 16)) b = "detached";
                    size_t k = 0;
                    while (b[k] && b[k] != ' ' && strncmp(b + k, "...", 3) && k < sizeof g->branch - 1) k++;
                    memcpy(g->branch, b, k);
                    g->branch[k] = 0;
                } else if (L > 2) g->changed++;
                if (!nl) break;
                p = nl + 1;
            }
        }
        free(out);
    }
    if (!pl_post_main(git_result_deliver, g)) free(g);
    return;
}

void git_refresh(Thread *t, BOOL force)
{
    if (!t || !t->folder[0] || t->git_pending) return;
    if (!force && t->git_tick && GetTickCount() - t->git_tick < 3000) return;
    GitResult *g = calloc(1, sizeof *g);
    g->tid = t->id;
    wcsncpy(g->folder, WT(t->folder), MAX_PATH - 1);
    t->git_pending = TRUE;
    pl_thread_start(git_worker, g);
}

static void git_result(GitResult *g)
{
    Thread *t = thread_by_id(g->tid);
    if (t) {
        t->git_pending = FALSE;
        t->git_tick = GetTickCount();
        if (!wcscmp(WT(t->folder), g->folder)) {   /* ignore results for a folder the thread has since left */
            t->git_repo = g->repo;
            strcpy(t->git_branch, g->branch);
            t->git_changed = g->changed;
        }
        if (t == g_cur) { layout(); InvalidateRect(g_hwnd, NULL, FALSE); }
    }
    free(g);
}

/* "View changes": a window with git status and the diff, highlighted per file. */

LRESULT CALLBACK diffedit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { DestroyWindow(GetParent(h)); return 0; }
    return DefSubclassProc(h, msg, wp, lp);
}


void git_show_diff(Thread *t) { review_open(t); }
void git_menu(Thread *t, POINT pt)
{
    HMENU m = CreatePopupMenu();
    wchar_t lab[160];
    wchar_t *br = utf8_to_wide(t->git_branch);
    _snwprintf(lab, 159, L"Branch: %ls", br ? br : L"");
    lab[159] = 0;
    free(br);
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, lab);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (t->git_changed ? 0 : MF_GRAYED), IDM_GIT_DIFF, L"Review changes\x2026");
    AppendMenuW(m, MF_STRING | (t->git_changed ? 0 : MF_GRAYED), IDM_GIT_COMMIT, L"Commit\x2026");
    AppendMenuW(m, MF_STRING, IDM_GIT_COPY, L"Copy branch name");
    AppendMenuW(m, MF_STRING, IDM_GIT_REFRESH, L"Refresh");
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd == IDM_GIT_DIFF) git_show_diff(t);
    else if (cmd == IDM_GIT_COMMIT) commit_ask(t);
    else if (cmd == IDM_GIT_COPY) clipboard_set_utf8(t->git_branch);
    else if (cmd == IDM_GIT_REFRESH) git_refresh(t, TRUE);
}
