#include "app/c3.h"

/* c3code: ui/thread_switch.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- showing threads: tabs, switching, the message box draft, releasing transcripts ----------
 * (out of core/thread_ops.c, which keeps creating, deleting, forking and naming threads) */

void tab_open(Thread *t)
{
    if (tab_index(t) < 0 && g_ntabs < MAX_THREADS) g_tabs_list[g_ntabs++] = t;
}

void save_draft(Thread *t)
{
    if (!t || !g_input) return;
    free(t->draft);
    t->draft = NULL;
    int n = GetWindowTextLengthW(g_input);
    if (n > 0) {
        t->draft = malloc((n + 1) * sizeof(wchar_t));
        GetWindowTextW(g_input, t->draft, n + 1);
    }
}

void thread_select(Thread *t)
{
    if (!t) return;
    if (t == g_cur && t->view.edit && IsWindowVisible(t->view.edit)) {   /* already here: keep the draft */
        if (t->unread) { t->unread = FALSE; invalidate_chrome(); }
        return;
    }
    if (g_split && g_split_a && g_split_b && t != g_split_a && t != g_split_b) {   /* replaces the active pane */
        if (g_cur == g_split_b) g_split_b = t; else g_split_a = t;
    }
    BOOL in_split = g_split && (t == g_split_a || t == g_split_b);
    if (g_cur && g_cur != t) {
        pending_send_flush(g_cur);   /* undo send ends when you move on */
        find_clear_highlights();
        g_prev_tid = g_cur->id;   /* for Ctrl+` */
        save_draft(g_cur);
        scroll_capture(g_cur);
        if (g_cur->view.edit && !(in_split && (g_cur == g_split_a || g_cur == g_split_b))) ShowWindow(g_cur->view.edit, SW_HIDE);
    }
    g_cur = t;
    tab_open(t);
    t->unread = FALSE;

    if (!t->view.edit) {
        t->view.edit = create_transcript();
        MoveWindow(t->view.edit, g_rc_transcript.left, g_rc_transcript.top,
                   g_rc_transcript.right - g_rc_transcript.left, g_rc_transcript.bottom - g_rc_transcript.top, FALSE);
        thread_render_all(t);
    } else {
        MoveWindow(t->view.edit, g_rc_transcript.left, g_rc_transcript.top,
                   g_rc_transcript.right - g_rc_transcript.left, g_rc_transcript.bottom - g_rc_transcript.top, FALSE);
        g_output = t->view.edit;
        if (abs(out_width_twips() - t->view.rendered_width) > TW(40) || t->view.rendered_gen != g_render_gen ||
            t->view.rendered_zoom != g_zoom)
            thread_render_all(t);
    }
    g_output = t->view.edit;
    for (int i = 0; i < g_nthreads; i++)
        if (g_threads[i] != t && g_threads[i]->view.edit && !(in_split && (g_threads[i] == g_split_a || g_threads[i] == g_split_b)))
            ShowWindow(g_threads[i]->view.edit, SW_HIDE);
    ShowWindow(t->view.edit, SW_SHOW);
    if (in_split) split_show();
    jump_update();
    if (g_findbar && IsWindowVisible(g_findbar)) { find_place(); find_go(1, TRUE); }   /* re-run in this transcript */

    t->hist_pos = -1;
    g_hist_setting = TRUE;
    SetWindowTextW(g_input, t->draft ? t->draft : L"");
    g_hist_setting = FALSE;
    slash_hide();
    SendMessageW(g_input, EM_SETSEL, 0x7FFFFFFF, 0x7FFFFFFF);
    SetWindowTextW(g_folder, WT(t->folder));
    update_controls();
    update_approval_ui();   /* also re-lays out attachment chips for this thread */
    git_refresh(t, FALSE);
    set_window_title();
    invalidate_chrome();
    InvalidateRect(g_hwnd, NULL, FALSE);
    save_index();
    SetFocus(g_input);
    acc_thread_selected();   /* screen readers: its row and its tab, selected */
}

void thread_new_and_select(void)
{
    wchar_t cwd[MAX_PATH];
    const wchar_t *folder = g_cur ? WT(g_cur->folder) : NULL;
    if (!folder || !*folder) { GetCurrentDirectoryW(MAX_PATH, cwd); folder = cwd; }
    Thread *t = thread_new(folder, g_cur ? g_cur->mode : 0, g_cur ? g_cur->provider : PROV_CLAUDE);
    if (!t) return;
    if (g_cur) { strcpy(t->model_sel, g_cur->model_sel); strcpy(t->effort_sel, g_cur->effort_sel); strcpy(t->cyber_sel, g_cur->cyber_sel); strcpy(t->local_ep, g_cur->local_ep); }
    folder_defaults_apply(t);
    /* insert the new tab right after the current one */
    int at = g_cur ? tab_index(g_cur) + 1 : g_ntabs;
    if (at <= 0 || at > g_ntabs) at = g_ntabs;
    memmove(&g_tabs_list[at + 1], &g_tabs_list[at], (g_ntabs - at) * sizeof(Thread *));
    g_tabs_list[at] = t;
    g_ntabs++;
    thread_select(t);
}

/* Free a transcript we don't need to keep live (rebuilt from the log on demand). */
void maybe_release_edit(Thread *t)
{
    if (t->view.edit && t != g_cur && !t->session.agent.running) {
        DestroyWindow(t->view.edit);
        t->view.edit = NULL;
    }
}

void tab_close(Thread *t)
{
    int i = tab_index(t);
    if (i < 0) return;
    if (g_nclosed == 20) { memmove(g_closed_ids, g_closed_ids + 1, 19 * sizeof(int)); g_nclosed--; }   /* for Ctrl+Shift+T */
    g_closed_ids[g_nclosed++] = t->id;
    memmove(&g_tabs_list[i], &g_tabs_list[i + 1], (g_ntabs - i - 1) * sizeof(Thread *));
    g_ntabs--;
    if (t == g_cur) {
        save_draft(t);
        if (t->view.edit) ShowWindow(t->view.edit, SW_HIDE);
        g_cur = NULL;
        if (g_ntabs) thread_select(g_tabs_list[i < g_ntabs ? i : g_ntabs - 1]);
        else {
            /* never leave the window empty: reopen the newest live thread or make one */
            Thread *best = NULL;
            for (int k = 0; k < g_nthreads; k++) {
                Thread *c = g_threads[k];
                if (c == t || c->stashed || c->archived) continue;
                if (!best || c->updated > best->updated) best = c;
            }
            if (best) thread_select(best);
            else { g_cur = t; thread_new_and_select(); }
        }
    }
    maybe_release_edit(t);
    invalidate_chrome();
    save_index();
}

BOOL confirm_stop(Thread *t, const wchar_t *what)
{
    if (!t->session.busy) return TRUE;
    wchar_t msg[256];
    _snwprintf(msg, 255, L"\x201C%ls\x201D is still working. %ls it anyway? The current turn will be stopped.", WT(t->title), what);
    msg[255] = 0;
    return MessageBoxW(g_hwnd, msg, APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) == IDOK;
}

void thread_set_flags(Thread *t, int stash, int archive)
{
    BOOL hiding = (stash > 0) || (archive > 0);
    if (hiding && !confirm_stop(t, stash > 0 ? L"Stash" : L"Archive")) return;
    if (stash >= 0) t->stashed = stash;
    if (archive >= 0) t->archived = archive;
    if (t->stashed && t->archived) t->stashed = FALSE;
    if (hiding) {
        agent_stop(t);
        tab_close(t);
    }
    t->updated = now_unix();
    save_index();
    invalidate_chrome();
}
