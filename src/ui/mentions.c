#include "app/c3.h"

/* this file's own functions */
static void filejob_add(FileJob *j, const char *path);
static void filejob_walk(FileJob *j, const wchar_t *dir, const char *rel, int depth);
static void files_result_deliver(void *x);
static void files_worker(void *arg);

/* c3code: ui/mentions.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- @-mention files: a background index of the project's files ---------- */

#define WM_APP_FILES (WM_APP + 13)

char **g_files;
int g_nfiles;
wchar_t g_files_folder[MAX_PATH];
static DWORD g_files_tick;
BOOL g_files_loading;

static void filejob_add(FileJob *j, const char *path)
{
    if (j->n >= 40000) return;
    if (j->n == j->cap) { j->cap = j->cap ? j->cap * 2 : 1024; j->list = realloc(j->list, (size_t)j->cap * sizeof *j->list); }
    j->list[j->n++] = xstrdup(path);
}

static void filejob_walk(FileJob *j, const wchar_t *dir, const char *rel, int depth)
{
    static const wchar_t *skip[] = { L".git", L"node_modules", L".venv", L"venv", L"__pycache__", L".next", L".cache",
                                     L".idea", L".vs", L"dist", L"target", L"coverage", L".svn", L".hg" };
    if (depth > 12 || j->n >= 40000) return;
    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH - 1, L"%ls\\*", dir);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.' && (!fd.cFileName[1] || (fd.cFileName[1] == L'.' && !fd.cFileName[2]))) continue;
        char name[MAX_PATH * 3], sub[MAX_PATH * 3];
        WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof name, NULL, NULL);
        snprintf(sub, sizeof sub, "%s%s%s", rel, rel[0] ? "/" : "", name);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            BOOL skipped = FALSE;
            for (size_t k = 0; k < sizeof skip / sizeof skip[0]; k++) if (!_wcsicmp(fd.cFileName, skip[k])) skipped = TRUE;
            if (skipped || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            wchar_t d2[MAX_PATH];
            _snwprintf(d2, MAX_PATH - 1, L"%ls\\%ls", dir, fd.cFileName);
            d2[MAX_PATH - 1] = 0;
            filejob_walk(j, d2, sub, depth + 1);
        } else filejob_add(j, sub);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}


static void files_result_deliver(void *x) { files_result((FileJob *)x); }   /* on the main thread (platform/pl_post_main) */

static void files_worker(void *arg)   /* a background thread (platform/pl_thread_start) */
{
    FileJob *j = arg;
    wchar_t git[MAX_PATH], cmd[MAX_PATH + 120];
    BOOL done = FALSE;
    if (find_git(git)) {   /* git knows what's ignored */
        _snwprintf(cmd, MAX_PATH + 119, L"\"%ls\" -c core.quotepath=off ls-files --cached --others --exclude-standard", git);
        DWORD code = 1;
        char *out = run_capture(cmd, j->folder, 16u << 20, 20000, &code);
        if (out && code == 0) {
            done = TRUE;
            for (char *p = out; *p; ) {
                char *nl = strchr(p, '\n');
                if (nl) *nl = 0;
                size_t L = strlen(p);
                if (L && p[L - 1] == '\r') p[--L] = 0;
                if (L) filejob_add(j, p);
                if (!nl) break;
                p = nl + 1;
            }
        }
        free(out);
    }
    if (!done) filejob_walk(j, j->folder, "", 0);
    if (!pl_post_main(files_result_deliver, j)) { for (int i = 0; i < j->n; i++) free(j->list[i]); free(j->list); free(j); }
    return;
}

void files_index(const wchar_t *folder)   /* (re)build the index if it's for another folder or a minute old */
{
    if (g_files_loading || !folder || !folder[0]) return;
    if (!_wcsicmp(g_files_folder, folder) && GetTickCount() - g_files_tick < 60000) return;
    FileJob *j = calloc(1, sizeof *j);
    wcsncpy(j->folder, folder, MAX_PATH - 1);
    g_files_loading = TRUE;
    pl_thread_start(files_worker, j);
}


void files_result(FileJob *j)
{
    for (int i = 0; i < g_nfiles; i++) free(g_files[i]);
    free(g_files);
    g_files = j->list;
    g_nfiles = j->n;
    wcscpy(g_files_folder, j->folder);
    g_files_tick = GetTickCount();
    g_files_loading = FALSE;
    free(j);
    slash_update();   /* the popup may be waiting for this */
}
