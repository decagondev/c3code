#include "app/c3.h"

/* this file's own functions */
static const wchar_t *cmd_split_label(Thread *t);
static void cmd_split_run(Thread *t);

/* c3code: ui/split_view.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- split view: two threads side by side ---------- */

BOOL split_ok(void)
{
    return g_split && g_split_a && g_split_b && g_split_a != g_split_b && (g_cur == g_split_a || g_cur == g_split_b);
}

void pane_rect(int k, RECT *r)   /* the transcript area of pane k (0 left, 1 right), below its header */
{
    int mid = (g_rc_transcript.left + g_rc_transcript.right) / 2;
    if (k == 0) SetRect(r, g_rc_transcript.left, g_rc_transcript.top + S(32), mid - S(8), g_rc_transcript.bottom);
    else SetRect(r, mid + S(8), g_rc_transcript.top + S(32), g_rc_transcript.right, g_rc_transcript.bottom);
}

/* Show both panes (the other one re-flowed to its width if needed). */
void split_show(void)
{
    if (!split_ok()) return;
    layout();
    for (int k = 0; k < 2; k++) {
        Thread *pt2 = k ? g_split_b : g_split_a;
        if (!pt2->view.edit) {
            pt2->view.edit = create_transcript();
            RECT pr;
            pane_rect(k, &pr);
            MoveWindow(pt2->view.edit, pr.left, pr.top, pr.right - pr.left, pr.bottom - pr.top, FALSE);
            thread_render_all(pt2);
        } else {
            g_output = pt2->view.edit;
            if (abs(out_width_twips() - pt2->view.rendered_width) > TW(40) || pt2->view.rendered_gen != g_render_gen || pt2->view.rendered_zoom != g_zoom)
                thread_render_all(pt2);
        }
        ShowWindow(pt2->view.edit, SW_SHOW);
    }
    g_output = g_cur->view.edit;
    InvalidateRect(g_hwnd, NULL, FALSE);
}

void split_open(Thread *a, Thread *b)   /* a on the left, b on the right; b becomes active */
{
    if (!a || !b || a == b) return;
    g_split = TRUE;
    g_split_a = a;
    g_split_b = b;
    if (tab_index(a) < 0) tab_open(a);
    thread_select(b);
    split_show();
}

void split_close(void)
{
    if (!g_split) return;
    g_split = FALSE;
    Thread *other = g_cur == g_split_a ? g_split_b : g_split_a;
    if (other && other->view.edit && other != g_cur) ShowWindow(other->view.edit, SW_HIDE);
    g_split_a = g_split_b = NULL;
    layout();
    InvalidateRect(g_hwnd, NULL, FALSE);
}

void split_toggle(void)   /* Ctrl+\ : beside the next tab, or back to one pane */
{
    if (g_split) { split_close(); return; }
    if (!g_cur || g_ntabs < 2) {
        wcscpy(g_flash, L"Open another tab to split the view with");
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
        return;
    }
    int i = tab_index(g_cur);
    Thread *other = g_tabs_list[(i + 1) % g_ntabs];
    split_open(g_cur, other);
}

void split_paint(HDC dc)   /* pane headers: agent and title; the active pane is marked */
{
    if (!split_ok()) return;
    for (int k = 0; k < 2; k++) {
        Thread *pt2 = k ? g_split_b : g_split_a;
        RECT r = g_split_hdr[k];
        BOOL active = pt2 == g_cur;
        fill_round(dc, &r, active ? C_PANEL : C_BG, active ? C_ACCENT : C_BORDER, S(8));
        wchar_t lab[200];
        _snwprintf(lab, 199, L"%ls  \x00B7  %ls", k_prov_names[pt2->provider], WT(pt2->title));
        lab[199] = 0;
        RECT tr = { r.left + S(12), r.top, r.right - (k ? S(34) : S(12)), r.bottom };
        draw_text(dc, lab, &tr, active ? g_ui_bold : g_ui_font, active ? C_TEXT : C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        draw_dot(dc, r.right - (k ? S(42) : S(18)), (r.top + r.bottom) / 2, S(3), thread_dot(pt2), thread_section(pt2) == SEC_DONE);
    }
    draw_cross(dc, (g_split_close.left + g_split_close.right) / 2, (g_split_close.top + g_split_close.bottom) / 2, S(4), C_DIM);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static const wchar_t *cmd_split_label(Thread *t) { (void)t; return g_split ? L"Close split view" : L"Split view"; }
static void cmd_split_run(Thread *t) { (void)t; split_toggle(); }
CMD(k_cmd_split, 23, NULL, L"two threads side by side", L"Ctrl+\\", cmd_split_label, NULL, NULL, cmd_split_run)
