#include "app/c3.h"

/* this file's own functions */
static BOOL worktree_create(const wchar_t *folder, const wchar_t *name, wchar_t *path, char *branch, char *base, char *err, size_t errcap);
static void worktree_remove(Thread *t, BOOL delete_branch);
static BOOL cmd_worktree_when(Thread *t);
static void cmd_worktree_run(Thread *t);
static BOOL cmd_wt_merge_when(Thread *t);
static void cmd_wt_merge_run(Thread *t);
static BOOL mi_git(const MenuCtx *c);
static void mi_worktree_run(const MenuCtx *c);

/* c3code: git/worktrees.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- isolated worktrees: a thread on its own branch and folder ---------- */

/* Create the worktree for `name` off the repository `folder` is in. Fills path, branch and base. */
static BOOL worktree_create(const wchar_t *folder, const wchar_t *name, wchar_t *path, char *branch, char *base, char *err, size_t errcap)
{
    char *f8 = wide_to_utf8(folder), *n8 = wide_to_utf8(name), p8[MAX_PATH * 3];   /* the git core's (git_worktree_add), Windows paths */
    int ok = f8 && git_worktree_add(f8, n8 ? n8 : "", '\\', (unsigned long)(GetTickCount() % 100000), p8, sizeof p8, branch, 96, base, 96, err, errcap);
    free(f8);
    free(n8);
    if (ok) utf8_to_wbuf(p8, path, MAX_PATH);
    return ok;
}

/* A new thread in its own worktree; returns it (selected), or NULL. `name` names the branch. */
Thread *worktree_thread(const wchar_t *folder, int provider, const wchar_t *name, BOOL quiet)
{
    wchar_t path[MAX_PATH], top[MAX_PATH];
    char branch[96], base[96], err[400];
    SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
    if (!git_toplevel_w(folder, top) || !worktree_create(folder, name, path, branch, base, err, sizeof err)) {
        if (!quiet) {
            wchar_t w[500], *we = utf8_to_wide(err);
            _snwprintf(w, 499, L"Couldn't create the worktree: %ls", we ? we : L"");
            w[499] = 0;
            free(we);
            MessageBoxW(g_hwnd, w, APP_TITLE, MB_ICONWARNING | MB_OK);
        }
        return NULL;
    }
    Thread *n = thread_new(path, 0, provider);
    if (!n) return NULL;
    wset(n->wt_main, sizeof n->wt_main, top);
    snprintf(n->wt_branch, sizeof n->wt_branch, "%s", branch);
    snprintf(n->wt_base, sizeof n->wt_base, "%s", base);
    folder_defaults_apply(n);
    n->provider = provider;
    wset(n->title, sizeof n->title, name);
    int at = g_cur ? tab_index(g_cur) + 1 : g_ntabs;
    if (at <= 0 || at > g_ntabs) at = g_ntabs;
    memmove(&g_tabs_list[at + 1], &g_tabs_list[at], (g_ntabs - at) * sizeof(Thread *));
    g_tabs_list[at] = n;
    g_ntabs++;
    thread_select(n);
    char *ub = n->wt_base[0] ? n->wt_base : "the current commit";
    char info[400];
    snprintf(info, sizeof info, "Isolated worktree on branch %s (from %s). Changes here don't touch your main working copy; "
             "right-click the thread to merge, open a pull request, or discard it.", n->wt_branch, ub);
    log_c3(n, "info", info);
    {   /* the project's worktree setup: files to copy, commands to run, before the agent starts */
        const char *setup = projset_get(n, "setup"), *copy = projset_get(n, "copy");
        if (setup || copy) {
            n->setup_running = TRUE;
            char sl[600];
            snprintf(sl, sizeof sl, "Setting up the worktree%s%s%s%sâ¦", copy ? ": copying files" : "", copy && setup ? " and " : setup ? ": " : "",
                     setup ? "running " : "", setup ? setup : "");
            for (char *q = sl; *q; q++) if (*q == '\n') *q = ';';
            log_c3(n, "info", sl);
            cmdjob_start(n, CJ_SETUP, setup, copy, top);
        }
    }
    save_index();
    invalidate_chrome();
    return n;
}

void worktree_new_ask(const wchar_t *folder, int provider)
{
    wchar_t name[96] = L"";
    g_prompt_ok_label = L"Create";
    BOOL ok = prompt_text(L"New isolated thread", L"A short name for the work (it names the branch, e.g. \"fix login bug\"):", name, 96);
    g_prompt_ok_label = NULL;
    if (!ok || !name[0]) return;
    worktree_thread(folder, provider, name, FALSE);
}

static void worktree_remove(Thread *t, BOOL delete_branch)
{
    agent_stop(t);
    char *f8 = wide_to_utf8(WT(t->folder));
    git_worktree_remove(t->wt_main, f8 ? f8 : "", t->wt_branch, delete_branch);   /* the git core's */
    free(f8);
}

/* Merge the worktree's branch back into the branch it started from (in the main working copy). */
void worktree_merge(Thread *t)
{
    if (t->session.busy) { wcscpy(g_flash, L"Wait for the turn to finish first"); g_flash_tick = GetTickCount(); return; }
    char *f8 = wide_to_utf8(WT(t->folder));
    BOOL has = f8 && git_is_dirty(f8);
    free(f8);
    if (has) {   /* the branch only carries what's committed */
        MessageBoxW(g_hwnd, L"This worktree has uncommitted changes. Commit them first (the commit dialog opens now), then merge again.",
                    APP_TITLE, MB_ICONINFORMATION | MB_OK);
        commit_ask(t);
        return;
    }
    char curb[96];
    git_current_branch(t->wt_main, curb, sizeof curb);
    if (t->wt_base[0] && strcmp(curb, t->wt_base)) {
        wchar_t w[400];
        _snwprintf(w, 399, L"Your main working copy is on \"%hs\", not \"%hs\" (where this worktree started). Merge into \"%hs\" anyway?",
                   curb, t->wt_base, curb);
        w[399] = 0;
        if (MessageBoxW(g_hwnd, w, APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) != IDOK) return;
    }
    SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
    char line[700];
    int conflict;
    if (!git_worktree_merge(t->wt_main, t->wt_branch, line, sizeof line, &conflict)) {   /* the git core's, its words */
        log_c3(t, "error", line);
        if (conflict) log_c3(t, "info", "Resolve the conflicts in your main working copy, commit, then remove this worktree.");
        return;
    }
    log_c3(t, "info", line);
    if (MessageBoxW(g_hwnd, L"Merged. Remove this worktree and its branch now? (The thread is archived; its history stays.)",
                    APP_TITLE, MB_ICONQUESTION | MB_YESNO) == IDYES) {
        worktree_remove(t, TRUE);
        thread_set_flags(t, 0, 1);
    }
    git_refresh(t, TRUE);
}

void worktree_discard_quiet(Thread *t)   /* no question asked: the caller already did */
{
    worktree_remove(t, TRUE);
    thread_set_flags(t, 0, 1);
}

void worktree_discard(Thread *t)
{
    wchar_t w[400], *wb = utf8_to_wide(t->wt_branch);
    _snwprintf(w, 399, L"Discard this worktree? Its folder and the branch %ls are deleted, with any changes not merged. "
               L"The thread is archived.", wb ? wb : L"");
    w[399] = 0;
    free(wb);
    if (MessageBoxW(g_hwnd, w, APP_TITLE, MB_ICONWARNING | MB_OKCANCEL) != IDOK) return;
    worktree_remove(t, TRUE);
    thread_set_flags(t, 0, 1);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static BOOL cmd_worktree_when(Thread *t) { return !!(t->git_repo); }
static void cmd_worktree_run(Thread *t) { (void)t; if (t) worktree_new_ask(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), t->provider); }
CMD(k_cmd_worktree, 19, L"New isolated thread (own worktree)\x2026", L"its own branch and folder", NULL, NULL, NULL, cmd_worktree_when, cmd_worktree_run)

static BOOL cmd_wt_merge_when(Thread *t) { return !!(t->wt_main[0]); }
static void cmd_wt_merge_run(Thread *t) { (void)t; if (t) worktree_merge(t); }
CMD(k_cmd_wt_merge, 21, L"Merge this worktree back", NULL, NULL, NULL, NULL, cmd_wt_merge_when, cmd_wt_merge_run)

/* ---- its menu items (ui/menus.h) ---- */

static BOOL mi_git(const MenuCtx *c) { return c->t && c->t->git_repo; }
static void mi_worktree_run(const MenuCtx *c) { if (c->t) worktree_new_ask(c->folder, c->t->provider); }
MENU_ITEM(k_mi_worktree, MENU_PROJECT, 10, L"New isolated thread (own worktree)\x2026", NULL, NULL, mi_git, NULL, mi_worktree_run)
