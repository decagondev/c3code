#include "app/c3.h"

/* this file's own functions */

/* c3code: work/batches.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- task batches: a list of tasks run as separate threads, N at a time ---------- */



static int batch_status(void *ctx, const char *uid)   /* for work/board_core: is the task's turn over? */
{
    (void)ctx;
    Thread *t = thread_by_uid(uid);
    if (!t) return 3;
    if (t->session.busy || t->session.approval_id || !t->has_messages) return 0;
    return t->offer == 1 ? 2 : 1;
}

void batch_pump(void)   /* start queued tasks while there's room; mark finished ones (work/board_core decides) */
{
    if (!g_batch.active || g_batch.held) return;
    batch_core_reap(&g_batch, batch_status, NULL);
    for (int i; (i = batch_core_next(&g_batch)) >= 0; ) {
        BatchTask *bt = &g_batch.tasks[i];
        wchar_t *wname = utf8_to_wide(bt->text);
        Thread *t = NULL;
        if (g_batch.worktrees) t = worktree_thread(WT(g_batch.folder), g_batch.provider, wname ? wname : L"task", TRUE);
        if (!t) {   /* no worktree (or not asked for): a normal thread in the folder */
            t = thread_new(WT(g_batch.folder), 0, g_batch.provider);
            if (t) {
                folder_defaults_apply(t);
                t->provider = g_batch.provider;
                if (g_ntabs < MAX_THREADS) { g_tabs_list[g_ntabs++] = t; }
            }
        }
        free(wname);
        if (!t) { batch_core_start_failed(&g_batch, i); continue; }
        batch_core_started(&g_batch, i, t->uid);
        t->batch_task = i + 1;
        send_text(t, bt->text, NULL, NULL);
    }
    int done = 0, failed = 0;
    if (batch_core_finish(&g_batch, &done, &failed)) {
        _snwprintf(g_flash, 119, L"Batch finished: %d done%ls", done, failed ? L", some failed" : L"");
        g_flash[119] = 0;
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    }
    ev_publish(EV_CHANGED, 0, NULL, NULL);   /* the board (ui/batch_board.c) listens */
    save_index();
    invalidate_chrome();
}

/* The batch dialog: tasks (one per line), agent, how many at a time, worktrees. */
/* ---- its commands in the palette (ui/commands.h) ---- */


/* ---- its menu items (ui/menus.h) ---- */


/* ---------- surviving a restart: the batch is saved, and comes back held ---------- */

cJSON *batch_to_json(void) { return batch_core_to_json(&g_batch); }   /* work/board_core */

void batch_from_json(const cJSON *o)
{
    int queued = batch_core_from_json(&g_batch, o);   /* back, held */
    if (queued < 0) return;
    _snwprintf(g_flash, 119, L"A task batch was interrupted: %d task%ls still queued. Ctrl+K > Resume the task batch", queued, queued == 1 ? L"" : L"s");
    g_flash_tick = GetTickCount();
}
