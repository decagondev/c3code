#include "app/c3.h"

/* this file's own functions */
static BOOL mi_undo_send_checked(const MenuCtx *c);
static void mi_undo_send_run(const MenuCtx *c);

/* c3code: ui/undo_send.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- undo send ---------- */

void pending_send_flush(Thread *t)   /* the grace period is over: send it */
{
    if (!t->ps_text) return;
    char *tx = t->ps_text, *im = t->ps_images, *cx = t->ps_ctx;
    t->ps_text = t->ps_images = t->ps_ctx = NULL;
    send_text(t, tx, im, cx);
    free(tx);
    free(im);
    free(cx);
    if (t == g_cur) update_attach_ui();
}

void pending_send_undo(Thread *t)   /* back into the message box (and the attachments back too) */
{
    if (!t->ps_text) return;
    composer_set(t->ps_text);
    if (t->ps_images) {
        char *list = t->ps_images;
        for (char *p2 = strtok(list, "\n"); p2; p2 = strtok(NULL, "\n")) { wchar_t w[MAX_PATH]; utf8_to_wbuf(p2, w, MAX_PATH); attach_add(t, w, 0, 0); }
    }
    if (t->ps_ctx) {   /* "cmd\ncontext" */
        const char *nl = strchr(t->ps_ctx, '\n');
        free(t->shell_ctx_cmd);
        free(t->shell_ctx);
        t->shell_ctx_cmd = nl ? malloc((size_t)(nl - t->ps_ctx) + 1) : xstrdup("");
        if (nl) { memcpy(t->shell_ctx_cmd, t->ps_ctx, (size_t)(nl - t->ps_ctx)); t->shell_ctx_cmd[nl - t->ps_ctx] = 0; }
        t->shell_ctx = xstrdup(nl ? nl + 1 : t->ps_ctx);
    }
    free(t->ps_text); free(t->ps_images); free(t->ps_ctx);
    t->ps_text = t->ps_images = t->ps_ctx = NULL;
    update_attach_ui();
    SetFocus(g_input);
}

void pending_send_tick(void)
{
    BOOL any = FALSE;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (!t->ps_text) continue;
        if (GetTickCount() - t->ps_tick >= 2500) pending_send_flush(t);
        else { any = TRUE; if (t == g_cur) InvalidateRect(g_hwnd, &g_rc_attach, FALSE); }   /* the countdown */
    }
    if (!any) KillTimer(g_hwnd, TIMER_SEND);
}

/* ---- its menu items (ui/menus.h) ---- */

static BOOL mi_undo_send_checked(const MenuCtx *c) { (void)c; return g_undo_send; }
static void mi_undo_send_run(const MenuCtx *c) { (void)c; g_undo_send = !g_undo_send; save_index(); }
MENU_ITEM(k_mi_undo_send, MENU_SETTINGS, 30, L"Undo send (a few seconds to take a message back)", NULL, NULL, NULL, mi_undo_send_checked, mi_undo_send_run)
