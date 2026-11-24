#include "app/c3.h"

/* this file's own functions */
static void make_uid(char *out, size_t n);

/* c3code: core/thread_ops.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- thread operations ---------- */




static void make_uid(char *out, size_t n)
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    unsigned long long v = ((unsigned long long)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    snprintf(out, n, "%llx%04x", v, (unsigned)(rand() & 0xFFFF));
}

Thread *thread_new(const wchar_t *folder, int mode, int provider)
{
    Thread *t = thread_alloc();
    if (!t) { MessageBoxW(g_hwnd, L"Too many threads.", APP_TITLE, MB_ICONWARNING); return NULL; }
    make_uid(t->uid, sizeof t->uid);
    u8_set(t->title, sizeof t->title, "New thread");
    wset(t->folder, sizeof t->folder, folder);
    t->provider = provider;
    t->hist_pos = -1;
    t->view.scroll_bottom = TRUE;
    t->mode = mode;
    t->created = t->updated = now_unix();
    return t;
}

   /* ui/thread_switch.c */








void thread_delete(Thread *t) { thread_delete_ex(t, TRUE); }

void thread_delete_ex(Thread *t, BOOL ask)
{
    if (g_split && (t == g_split_a || t == g_split_b)) split_close();
    wchar_t msg[300];
    _snwprintf(msg, 299, L"Delete \x201C%ls\x201D and its transcript? This can't be undone.", WT(t->title));
    msg[299] = 0;
    if (ask && MessageBoxW(g_hwnd, msg, APP_TITLE, MB_ICONWARNING | MB_OKCANCEL) != IDOK) return;
    agent_kill_sync(t);
    clear_codex_state(t);
    if (tab_index(t) >= 0) tab_close(t);
    if (g_cur == t) g_cur = NULL;
    ev_publish(EV_CLOSING, t->id, NULL, NULL);   /* the UI lets go of its transcript */
    if (t->log) fclose(t->log);
    wchar_t path[MAX_PATH];
    thread_log_path(t, path);
    DeleteFileW(path);
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i] == t) {
        memmove(&g_threads[i], &g_threads[i + 1], (g_nthreads - i - 1) * sizeof(Thread *));
        g_nthreads--;
        break;
    }
    free(t->draft);
    clear_queue(t);
    for (int i = 0; i < t->nhist; i++) free(t->hist[i]);
    free(t->hist);
    free(t->hist_draft);
    free(t);
    if (!g_cur) {
        if (g_ntabs) thread_select(g_tabs_list[0]);
        else thread_new_and_select();
    }
    save_index();
    invalidate_chrome();
}

void thread_fork(Thread *t)
{
    if (!t->session.id[0] || t->session.busy) return;
    Thread *n = thread_new(WT(t->folder), t->mode, t->provider);
    if (!n) return;
    strcpy(n->model_sel, t->model_sel);
    strcpy(n->effort_sel, t->effort_sel);
    strcpy(n->cyber_sel, t->cyber_sel);
    strcpy(n->fork_from, t->session.id);
    memcpy(n->model, t->model, sizeof n->model);
    n->has_messages = TRUE;
    snprintf(n->title, sizeof n->title, "Fork of %s", t->title);
    /* the fork starts with the parent's transcript */
    if (t->log) fflush(t->log);
    wchar_t src[MAX_PATH], dst[MAX_PATH];
    thread_log_path(t, src);
    thread_log_path(n, dst);
    CopyFileW(src, dst, FALSE);
    char *ut = xstrdup(t->title), msg[400];
    snprintf(msg, sizeof msg, "Forked from \xE2\x80\x9C%s\xE2\x80\x9D. Your next message continues from here as a separate "
             "conversation; the original is unchanged.", ut ? ut : "");
    free(ut);
    log_c3(n, "info", msg);
    /* open it right after the parent's tab */
    int at = tab_index(t) + 1;
    if (at <= 0 || at > g_ntabs) at = g_ntabs;
    memmove(&g_tabs_list[at + 1], &g_tabs_list[at], (g_ntabs - at) * sizeof(Thread *));
    g_tabs_list[at] = n;
    g_ntabs++;
    thread_select(n);
    save_index();
}

/* "Try with": a new thread in the same folder, another agent, the same message (and images). */
void try_with(Thread *t, int provider, const cJSON *user_event)
{
    const char *text = jstr(user_event, "text");
    Thread *n = thread_new(WT(t->folder), 0, provider);
    if (!n) return;
    char *imgs = NULL;
    size_t il = 0, ic = 0;
    const cJSON *im;
    cJSON_ArrayForEach(im, cJSON_GetObjectItemCaseSensitive(user_event, "images"))
        if (cJSON_IsString(im)) { if (il) buf_add(&imgs, &il, &ic, "\n", 1); buf_add(&imgs, &il, &ic, im->valuestring, strlen(im->valuestring)); }
    int at = tab_index(t) + 1;   /* right next to the original, to compare */
    if (at <= 0 || at > g_ntabs) at = g_ntabs;
    memmove(&g_tabs_list[at + 1], &g_tabs_list[at], (g_ntabs - at) * sizeof(Thread *));
    g_tabs_list[at] = n;
    g_ntabs++;
    split_open(t, n);   /* side by side, to compare */
    send_text(n, text ? text : "", imgs, NULL);
    free(imgs);
    save_index();
}

void thread_title_from(Thread *t, const char *text)
{
    if (t->named) return;   /* a feature gave it its name (a race, a pull request...) */
    char line[200];
    first_line(text, line, sizeof line, 60);
    wchar_t *w = utf8_to_wide(line);
    if (w && *w) wset(t->title, sizeof t->title, w);
    free(w);
    set_window_title();
}

Thread *thread_by_uid(const char *uid)   /* a thread by its permanent id (saved references) */
{
    for (int i = 0; i < g_nthreads; i++) if (!strcmp(g_threads[i]->uid, uid)) return g_threads[i];
    return NULL;
}
