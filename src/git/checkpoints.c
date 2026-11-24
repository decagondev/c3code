#include "app/c3.h"

/* this file's own functions */
static BOOL ckpt_restore(const wchar_t *folder, const char *commit, char *redo, int *removed, char *err, size_t errcap);
static void undo_result_deliver(void *x);
static void undo_worker(void *arg);

/* c3code: git/checkpoints.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- git workflow: checkpoints / undo, the review panel, commit / push / PR ---------- */

/* Run git with a printf-style argument string in `cwd`; returns output (caller frees), exit code in *code. */
char *gitf(const wchar_t *cwd, DWORD *code, const wchar_t *env, const wchar_t *fmt, ...)
{
    wchar_t git[MAX_PATH], args[4096], cmd[4096 + MAX_PATH + 8];
    if (code) *code = 1;
    if (!find_git(git)) return NULL;
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(args, 4095, fmt, ap);
    va_end(ap);
    args[4095] = 0;
    _snwprintf(cmd, 4096 + MAX_PATH + 7, L"\"%ls\" -c core.quotepath=off %ls", git, args);
    cmd[4096 + MAX_PATH + 7] = 0;
    return run_capture_env(cmd, cwd, 32u << 20, 120000, code, env);
}

BOOL first_hash(const char *s, char *out) { return git_first_hash(s, out); }   /* git/git_core */

BOOL git_toplevel_w(const wchar_t *folder, wchar_t *top)   /* git/git_core, in wide strings */
{
    char *u = wide_to_utf8(folder), t8[MAX_PATH * 3];
    BOOL ok = u && git_toplevel(u, t8, sizeof t8);
    if (ok) utf8_to_wbuf(t8, top, MAX_PATH);
    free(u);
    return ok;
}

/* A checkpoint: a commit of the whole working tree (tracked + untracked, minus ignored files), made with a
 * temporary index so your index, branch and stash are untouched, and kept alive by refs/c3code/... */
BOOL ckpt_create(const wchar_t *folder, char *commit)   /* git/git_core */
{
    char *u = wide_to_utf8(folder);
    BOOL ok = u && git_checkpoint(u, commit);
    free(u);
    return ok;
}

void list_lines(char *buf, char ***out, int *n)   /* split git output into lines (in place) */
{
    *n = 0;
    *out = NULL;
    int cap = 0;
    for (char *p = buf; p && *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        size_t L = strlen(p);
        if (L && p[L - 1] == '\r') p[--L] = 0;
        if (L) {
            if (*n == cap) { cap = cap ? cap * 2 : 256; *out = realloc(*out, (size_t)cap * sizeof **out); }
            (*out)[(*n)++] = p;
        }
        if (!nl) break;
        p = nl + 1;
    }
}


/* Put the working tree back to a checkpoint: its files restored, files created since removed (ignored files
 * are left alone). First takes a checkpoint of now, so the undo can itself be undone. */
static BOOL ckpt_restore(const wchar_t *folder, const char *commit, char *redo, int *removed, char *err, size_t errcap)   /* git/git_core */
{
    char *u = wide_to_utf8(folder);
    BOOL ok = u && git_restore(u, commit, redo, removed, err, errcap);
    if (!u) { *removed = 0; snprintf(err, errcap, "bad folder name"); }
    free(u);
    return ok;
}

#define WM_APP_UNDO (WM_APP + 15)



static void undo_result_deliver(void *x) { undo_result((UndoJob *)x); }   /* on the main thread (platform/pl_post_main) */

static void undo_worker(void *arg)   /* a background thread (platform/pl_thread_start) */
{
    UndoJob *u = arg;
    u->ok = ckpt_restore(u->folder, u->commit, u->redo, &u->removed, u->err, sizeof u->err);
    if (!pl_post_main(undo_result_deliver, u)) free(u);
    return;
}

/* Undo (or redo): put files back to `commit`. Asks first; refused while the agent is working. */
void undo_to(Thread *t, const char *commit, BOOL is_redo)
{
    if (t->session.busy) {
        wcscpy(g_flash, L"Wait for the turn to finish (or stop it) before undoing");
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
        return;
    }
    if (!is_redo && MessageBoxW(g_hwnd, L"Undo this turn? Project files go back to how they were before it, including any "
                                L"changes made after it. Your commits and branch are not touched, and you can redo it.",
                                APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) != IDOK) return;
    undo_restore(t, commit, is_redo);
}

void undo_restore(Thread *t, const char *commit, BOOL is_redo)   /* the files back to commit, without asking (the caller has) */
{
    UndoJob *u = calloc(1, sizeof *u);
    u->tid = t->id;
    u->is_redo = is_redo;
    wcsncpy(u->folder, WT(t->folder), MAX_PATH - 1);
    snprintf(u->commit, sizeof u->commit, "%s", commit);
    wcscpy(g_flash, is_redo ? L"Redoing\x2026" : L"Undoing\x2026");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    pl_thread_start(undo_worker, u);
}

void undo_result(UndoJob *u)
{
    Thread *t = thread_by_id(u->tid);
    if (t) {
        char line[400];
        if (!u->ok) snprintf(line, sizeof line, "Couldn't %s: %s", u->is_redo ? "redo" : "undo", u->err);
        else if (u->removed) snprintf(line, sizeof line, "%s: files are back to how they were%s (%d new file%s removed).",
                                      u->is_redo ? "Redone" : "Undone", u->is_redo ? " before the undo" : " before that turn",
                                      u->removed, u->removed == 1 ? "" : "s");
        else snprintf(line, sizeof line, "%s: files are back to how they were%s.", u->is_redo ? "Redone" : "Undone",
                      u->is_redo ? " before the undo" : " before that turn");
        cJSON *o = c3_event("undo", line);
        if (u->ok && u->redo[0]) cJSON_AddStringToObject(o, "redo", u->redo);
        emit_c3(t, o);
        git_refresh(t, TRUE);
        if (g_reviewwin && g_review_tid == t->id) review_reload();
    }
    free(u);
}
