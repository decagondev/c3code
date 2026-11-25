#include "app/c3.h"

/* this file's own functions */
static BOOL cmd_new_like_when(Thread *t);
static void cmd_new_like_run(Thread *t);
static void cmd_jump_run(Thread *t);
static void cmd_reopen_run(Thread *t);

/* c3code: ui/quick_nav.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- quick navigation and small conveniences ---------- */

/* Ctrl+J: the next thread that needs you (approval / question), then finished ones you haven't read. */
void jump_needs_you(void)
{
    Thread *order[MAX_THREADS];
    int n = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < g_nthreads; i++) {
            Thread *t = g_threads[i];
            if (t->archived) continue;
            if ((pass == 0 && thread_needs_you(t)) || (pass == 1 && !thread_needs_you(t) && t->unread)) order[n++] = t;
        }
    if (!n) { wcscpy(g_flash, L"Nothing needs you right now"); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); return; }
    int at = -1;
    for (int i = 0; i < n; i++) if (order[i] == g_cur) at = i;
    Thread *next = order[(at + 1) % n];
    if (next->stashed) thread_set_flags(next, 0, 0);
    thread_select(next);
    if (!next->session.approval_id) mcp_ask_front(next);   /* a question: its window (roadmap 39a) */
}

void thread_new_like(Thread *t)   /* Ctrl+Shift+N: same folder, agent, model, effort, mode */
{
    if (!t) { thread_new_and_select(); return; }
    Thread *n = thread_new(WT(t->folder), t->mode, t->provider);
    if (!n) return;
    strcpy(n->model_sel, t->model_sel);
    strcpy(n->effort_sel, t->effort_sel);
    strcpy(n->cyber_sel, t->cyber_sel);
    strcpy(n->acp_mode, t->acp_mode);
    int at = tab_index(t) + 1;
    if (at <= 0 || at > g_ntabs) at = g_ntabs;
    memmove(&g_tabs_list[at + 1], &g_tabs_list[at], (g_ntabs - at) * sizeof(Thread *));
    g_tabs_list[at] = n;
    g_ntabs++;
    thread_select(n);
    save_index();
}

void reopen_closed_tab(void)   /* Ctrl+Shift+T */
{
    while (g_nclosed > 0) {
        Thread *t = thread_by_id(g_closed_ids[--g_nclosed]);
        if (!t || tab_index(t) >= 0) continue;
        if (t->archived || t->stashed) thread_set_flags(t, 0, 0);
        tab_open(t);
        thread_select(t);
        return;
    }
    wcscpy(g_flash, L"No closed tabs to reopen");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static BOOL cmd_new_like_when(Thread *t) { return !!(t); }
static void cmd_new_like_run(Thread *t) { (void)t; thread_new_like(t); }
CMD(k_cmd_new_like, 2, L"New thread like this one", L"same folder, agent, model and mode", L"Ctrl+Shift+N", NULL, NULL, cmd_new_like_when, cmd_new_like_run)

static void cmd_jump_run(Thread *t) { (void)t; jump_needs_you(); }
CMD(k_cmd_jump, 3, L"Go to the next thread that needs you", NULL, L"Ctrl+J", NULL, NULL, NULL, cmd_jump_run)

static void cmd_reopen_run(Thread *t) { (void)t; reopen_closed_tab(); }
CMD(k_cmd_reopen, 7, L"Reopen closed tab", NULL, L"Ctrl+Shift+T", NULL, NULL, NULL, cmd_reopen_run)
