/* c3code: features/multi_repo.c. A thread that works in several repositories (a frontend and a backend...): attach
 * folders; Claude gets them as --add-dir, Codex as its thread's writable roots and skills' folders (roadmap 100), and the
 * other agents are told in the first message. Undo and the review panel
 * still cover the thread's main folder only. */
#include "app/c3.h"

static int extra_count(const Thread *t) { int n = 0; for (const char *p = t->extra_dirs; p && *p; p++) if (*p == '\n') n++; return t->extra_dirs && *t->extra_dirs ? n + 1 : 0; }

static void extra_changed(Thread *t, const char *what)
{
    save_index();
    invalidate_chrome();
    log_c3(t, "info", what);
    if ((t->provider == PROV_CLAUDE || t->provider == PROV_CODEX) && t->session.agent.running) t->session.restart_pending = TRUE;   /* --add-dir is a launch flag; Codex's, its thread's config (roadmap 100) */
}

void extra_dir_add(Thread *t, const wchar_t *path)
{
    if (!t || !path || !*path) return;
    char *u = wide_to_utf8(path);
    if (!u) return;
    if (!_stricmp(u, t->folder) || (t->extra_dirs && strstr(t->extra_dirs, u))) { free(u); return; }   /* already there */
    if (extra_count(t) >= 4) { free(u); log_c3(t, "info", "A thread can work in up to four other repositories."); return; }
    size_t n = (t->extra_dirs ? strlen(t->extra_dirs) : 0) + strlen(u) + 2;
    char *d = malloc(n);
    snprintf(d, n, "%s%s%s", t->extra_dirs ? t->extra_dirs : "", t->extra_dirs ? "\n" : "", u);
    free(t->extra_dirs);
    t->extra_dirs = d;
    char m[MAX_PATH * 3 + 120];
    snprintf(m, sizeof m, "This thread also works in %s%s", u,
             t->session.agent.running && (t->provider == PROV_CLAUDE || t->provider == PROV_CODEX) ? (t->provider == PROV_CODEX ? " (Codex picks it up with your next message)." : " (Claude picks it up with your next message).") : ".");
    free(u);
    extra_changed(t, m);
}

static void extra_dir_remove(Thread *t, int which)
{
    char *dirs = xstrdup(t->extra_dirs ? t->extra_dirs : ""), *out = calloc(1, strlen(dirs) + 2), *gone = NULL;
    int k = 0;
    for (char *d = strtok(dirs, "\n"); d; d = strtok(NULL, "\n"), k++) {
        if (k == which) { gone = d; continue; }
        if (*out) strcat(out, "\n");
        strcat(out, d);
    }
    free(t->extra_dirs);
    t->extra_dirs = *out ? out : (free(out), NULL);
    char m[MAX_PATH * 3 + 80];
    snprintf(m, sizeof m, "This thread no longer works in %s.", gone ? gone : "that folder");
    free(dirs);
    extra_changed(t, m);
}

static void cmd_add_repo_run(Thread *t)
{
    if (!t) return;
    BROWSEINFOW bi = { 0 };
    bi.hwndOwner = g_hwnd;
    bi.lpszTitle = L"Another repository this thread should work in";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    wchar_t path[MAX_PATH];
    if (SHGetPathFromIDListW(pidl, path)) extra_dir_add(t, path);
    CoTaskMemFree(pidl);
}

static void cmd_remove_repo_run(Thread *t)
{
    if (!t || !t->extra_dirs) return;
    HMENU m = CreatePopupMenu();
    char *dirs = xstrdup(t->extra_dirs);
    int k = 0;
    for (char *d = strtok(dirs, "\n"); d; d = strtok(NULL, "\n"), k++) AppendMenuW(m, MF_STRING, 1 + k, WT(d));
    free(dirs);
    POINT pt;
    GetCursorPos(&pt);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd >= 1) extra_dir_remove(t, cmd - 1);
}

static BOOL cmd_add_repo_when(Thread *t) { return t && !t->scratch_for; }
static const wchar_t *cmd_add_repo_sub(Thread *t)
{
    static wchar_t s[120];
    int n = t ? extra_count(t) : 0;
    if (n) _snwprintf(s, 119, L"it works in %d other repositor%ls; Claude gets them as --add-dir", n, n == 1 ? L"y" : L"ies");
    else wcscpy(s, L"a frontend and a backend in one thread; Claude gets it as --add-dir");
    return s;
}
CMD(k_cmd_add_repo, 55, L"Add another repository to this thread\x2026", NULL, NULL, NULL, cmd_add_repo_sub, cmd_add_repo_when, cmd_add_repo_run)

static BOOL cmd_remove_repo_when(Thread *t) { return t && t->extra_dirs; }
CMD(k_cmd_remove_repo, 56, L"Remove a repository from this thread\x2026", NULL, NULL, NULL, NULL, cmd_remove_repo_when, cmd_remove_repo_run)

static void mi_add_repo_run(const MenuCtx *c) { cmd_add_repo_run(c->t); }
static BOOL mi_has_t(const MenuCtx *c) { return c->t != NULL; }
MENU_ITEM(k_mi_add_repo, MENU_PROJECT, 16, L"Add another repository to its latest thread\x2026", NULL, NULL, mi_has_t, NULL, mi_add_repo_run)

int extra_dirs_count(const Thread *t) { return t ? extra_count(t) : 0; }
