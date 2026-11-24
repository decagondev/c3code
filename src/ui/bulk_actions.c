#include "app/c3.h"

/* c3code: ui/bulk_actions.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- bulk actions on selected threads, and tidying up ---------- */

int selected_threads(Thread **out)
{
    int n = 0;
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->selected) out[n++] = g_threads[i];
    return n;
}

void clear_selection(void)
{
    for (int i = 0; i < g_nthreads; i++) g_threads[i]->selected = FALSE;
    InvalidateRect(g_sidebar, NULL, FALSE);
}

void bulk_menu(POINT pt)
{
    Thread *sel[MAX_THREADS];
    int n = selected_threads(sel);
    if (!n) return;
    int pinned = 0;
    for (int i = 0; i < n; i++) if (sel[i]->pinned) pinned++;
    wchar_t lab[96];
    HMENU m = CreatePopupMenu();
    _snwprintf(lab, 95, L"%d thread%ls selected", n, n == 1 ? L"" : L"s");
    lab[95] = 0;
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, lab);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    _snwprintf(lab, 95, L"Archive %d", n); lab[95] = 0;
    AppendMenuW(m, MF_STRING, IDM_BULK_ARCHIVE, lab);
    _snwprintf(lab, 95, L"Stash %d", n); lab[95] = 0;
    AppendMenuW(m, MF_STRING, IDM_BULK_STASH, lab);
    if (pinned < n) AppendMenuW(m, MF_STRING, IDM_BULK_PIN, L"Pin to top");
    if (pinned) AppendMenuW(m, MF_STRING, IDM_BULK_UNPIN, L"Unpin");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    _snwprintf(lab, 95, L"Delete %d\x2026", n); lab[95] = 0;
    AppendMenuW(m, MF_STRING, IDM_BULK_DELETE, lab);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_BULK_CLEAR, L"Clear selection");
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    int busy = 0;
    for (int i = 0; i < n; i++) if (sel[i]->session.busy) busy++;
    switch (cmd) {
    case IDM_BULK_ARCHIVE:
    case IDM_BULK_STASH:
        if (busy) {
            wchar_t q[160];
            _snwprintf(q, 159, L"%d of these thread%ls still working. %ls them anyway? Their turns will be stopped.", busy,
                       busy == 1 ? L" is" : L"s are", cmd == IDM_BULK_ARCHIVE ? L"Archive" : L"Stash");
            q[159] = 0;
            if (MessageBoxW(g_hwnd, q, APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) != IDOK) return;
        }
        for (int i = 0; i < n; i++) {
            Thread *t = sel[i];
            if (cmd == IDM_BULK_ARCHIVE) t->archived = TRUE, t->stashed = FALSE;
            else if (!t->archived) t->stashed = TRUE;
            t->selected = FALSE;
            agent_stop(t);
            if (tab_index(t) >= 0) tab_close(t);
            t->updated = now_unix();
        }
        break;
    case IDM_BULK_PIN:
    case IDM_BULK_UNPIN:
        for (int i = 0; i < n; i++) {
            if (sel[i]->pinned != (cmd == IDM_BULK_PIN)) { sel[i]->pinned = cmd == IDM_BULK_PIN; sel[i]->pinned_at = now_unix() + i; }
            sel[i]->selected = FALSE;
        }
        break;
    case IDM_BULK_DELETE: {
        wchar_t q[200];
        _snwprintf(q, 199, L"Delete %d thread%ls and their transcripts? This can't be undone.", n, n == 1 ? L"" : L"s");
        q[199] = 0;
        if (MessageBoxW(g_hwnd, q, APP_TITLE, MB_ICONWARNING | MB_OKCANCEL) != IDOK) return;
        for (int i = 0; i < n; i++) thread_delete_ex(sel[i], FALSE);
        break;
    }
    case IDM_BULK_CLEAR: clear_selection(); break;
    }
    save_index();
    invalidate_chrome();
}

/* Archive completed threads not touched for `days` days (0: all completed). */
void tidy_completed(int days)
{
    long long cutoff = now_unix() - (long long)days * 86400;
    Thread *list[MAX_THREADS];
    int n = 0;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (thread_section(t) == SEC_DONE && !t->pinned && (days == 0 || t->updated < cutoff)) list[n++] = t;
    }
    wchar_t msg[200];
    if (!n) {
        _snwprintf(msg, 199, days ? L"No completed threads older than %d days." : L"No completed threads to archive.", days);
        msg[199] = 0;
        MessageBoxW(g_hwnd, msg, APP_TITLE, MB_ICONINFORMATION | MB_OK);
        return;
    }
    if (days) _snwprintf(msg, 199, L"Archive %d completed thread%ls not used in the last %d days? (Pinned threads are kept.)", n, n == 1 ? L"" : L"s", days);
    else _snwprintf(msg, 199, L"Archive all %d completed thread%ls? (Pinned threads are kept.)", n, n == 1 ? L"" : L"s");
    msg[199] = 0;
    if (MessageBoxW(g_hwnd, msg, APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) != IDOK) return;
    for (int i = 0; i < n; i++) {
        list[i]->archived = TRUE;
        if (tab_index(list[i]) >= 0) tab_close(list[i]);
    }
    save_index();
    invalidate_chrome();
}

void section_menu(int sec, POINT pt)   /* right-click on a section header */
{
    if (sec != SEC_DONE) return;
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, IDM_TIDY_ALL, L"Archive all completed threads");
    AppendMenuW(m, MF_STRING, IDM_TIDY_7, L"Archive completed older than 7 days");
    AppendMenuW(m, MF_STRING, IDM_TIDY_30, L"Archive completed older than 30 days");
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd == IDM_TIDY_ALL) tidy_completed(0);
    else if (cmd == IDM_TIDY_7) tidy_completed(7);
    else if (cmd == IDM_TIDY_30) tidy_completed(30);
}
