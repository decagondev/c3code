#include "app/c3.h"

/* c3code: core/thread_state.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- thread state ---------- */


Section sidebar_section(const Thread *t)   /* where it's listed: pinned threads first */
{
    return t->pinned && !t->archived ? SEC_PINNED : thread_section(t);
}

Section thread_section(const Thread *t)
{
    if (t->archived) return SEC_ARCHIVED;
    if (t->stashed) return SEC_STASHED;
    if (t->session.agent.running && t->session.busy) return SEC_ACTIVE;
    if (t->session.agent.running || !t->has_messages) return SEC_IDLE;
    return SEC_DONE;
}



COLORREF thread_dot(const Thread *t)
{
    if (t->session.approval_id) return C_ATTENTION;
    switch (thread_section(t)) {
    case SEC_ACTIVE:   return C_ACCENT;
    case SEC_IDLE:     return t->session.agent.running ? C_GREEN : C_DIM;
    case SEC_STASHED:  return C_STASHED;
    case SEC_ARCHIVED: return C_ARCHIVED;
    default:           return C_DIM;
    }
}

Thread *thread_by_id(int id)
{
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->id == id) return g_threads[i];
    return NULL;
}

int tab_index(const Thread *t)
{
    for (int i = 0; i < g_ntabs; i++) if (g_tabs_list[i] == t) return i;
    return -1;
}

int count_running(void)
{
    int n = 0;
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->session.agent.running) n++;
    return n;
}

BOOL any_busy(void)
{
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->session.busy) return TRUE;
    return FALSE;
}


void invalidate_chrome(void)
{
    taskbar_update();
    if (g_sidebar) InvalidateRect(g_sidebar, NULL, FALSE);
    if (g_tabs) InvalidateRect(g_tabs, NULL, FALSE);
    if (g_hwnd) InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}
