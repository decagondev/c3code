#include "app/c3.h"

/* c3code: ui/navigation.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- "↓ New output" and message navigation ---------- */

void jump_place(void)
{
    if (!g_jump) return;
    int w = S(132), h = S(30);
    int x = (g_rc_transcript.left + g_rc_transcript.right) / 2 - w / 2, y = g_rc_transcript.bottom - h - S(12);
    SetWindowPos(g_jump, HWND_TOP, x, y, w, h, SWP_NOACTIVATE);
}

void jump_update(void)   /* show while there's unseen output below */
{
    if (!g_jump) return;
    BOOL show = g_cur && g_cur->view.edit && g_cur->view.new_below && !edit_at_bottom(g_cur->view.edit);
    if (g_cur && g_cur->view.edit && edit_at_bottom(g_cur->view.edit)) g_cur->view.new_below = FALSE;
    if (show) { jump_place(); ShowWindow(g_jump, SW_SHOWNA); }
    else ShowWindow(g_jump, SW_HIDE);
}

void jump_to_bottom(void)
{
    if (!g_cur || !g_cur->view.edit) return;
    SendMessageW(g_cur->view.edit, WM_VSCROLL, SB_BOTTOM, 0);
    g_cur->view.new_below = FALSE;
    jump_update();
}

/* Alt+Up / Alt+Down: previous / next of your messages. */
void jump_message(int dir)
{
    Thread *t = g_cur;
    if (!t || !t->view.edit) return;
    long best = -1;
    for (int i = 0; i < t->view.nspans; i++) {
        const struct Span *sp = &t->view.spans[i];
        if (sp->kind != SPAN_EVENT_USER) continue;
        POINTL at;
        SendMessageW(t->view.edit, EM_POSFROMCHAR, (WPARAM)&at, sp->start);   /* y relative to the top of the view */
        if (dir < 0 && at.y < -S(2) && (best < 0 || sp->start > best)) best = sp->start;
        if (dir > 0 && at.y > S(12) && (best < 0 || sp->start < best)) best = sp->start;
    }
    if (best >= 0) scroll_to_cp(t->view.edit, best);
    else if (dir > 0) SendMessageW(t->view.edit, WM_VSCROLL, SB_BOTTOM, 0);
    else SendMessageW(t->view.edit, WM_VSCROLL, SB_TOP, 0);
    jump_update();
}
