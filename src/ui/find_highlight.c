#include "app/c3.h"

/* this file's own functions */
static BOOL mi_chime_checked(const MenuCtx *c);
static void mi_chime_run(const MenuCtx *c);

/* c3code: ui/find_highlight.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- find: highlight every match ---------- */

static BOOL g_find_hl;   /* the current transcript has highlights to clear */

void find_clear_highlights(void)
{
    if (!g_find_hl || !g_cur || !g_cur->view.edit) return;
    g_find_hl = FALSE;
    scroll_capture(g_cur);
    thread_render_all(g_cur);   /* re-rendering restores the original backgrounds */
}

void find_highlight_all(void)
{
    KillTimer(g_hwnd, TIMER_FINDHL);
    if (!g_cur || !g_cur->view.edit || !g_find_edit || !IsWindowVisible(g_findbar)) return;
    find_clear_highlights();
    wchar_t *q = find_query();
    if (!q || wcslen(q) < 2) { free(q); return; }
    HWND re = g_cur->view.edit;
    HWND keep = g_output;
    g_output = re;
    CHARRANGE sel;
    SendMessageW(re, EM_EXGETSEL, 0, (LPARAM)&sel);
    g_rendering_all = TRUE;   /* restyling isn't "new output" */
    out_begin();
    CHARFORMAT2W cf;
    memset(&cf, 0, sizeof cf);
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_BACKCOLOR;
    cf.crBackColor = RGB(92, 74, 30);   /* a dim amber behind every match */
    FINDTEXTEXW ft;
    ft.chrg.cpMin = 0;
    ft.chrg.cpMax = -1;
    ft.lpstrText = q;
    int n = 0;
    while (n < 2000 && SendMessageW(re, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft) >= 0) {
        SendMessageW(re, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
        SendMessageW(re, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
        n++;
        if (ft.chrgText.cpMax <= ft.chrg.cpMin) break;
        ft.chrg.cpMin = ft.chrgText.cpMax;
    }
    g_out_sel = sel;   /* out_end restores the selection (the current match) */
    g_out_at_bottom = FALSE;
    out_end();
    g_rendering_all = FALSE;
    g_output = keep;
    g_find_hl = n > 0;
    free(q);
}

void chime(void) { if (g_chime) MessageBeep(MB_ICONASTERISK); }

/* ---- its menu items (ui/menus.h) ---- */

static BOOL mi_chime_checked(const MenuCtx *c) { (void)c; return g_chime; }
static void mi_chime_run(const MenuCtx *c) { (void)c; g_chime = !g_chime; save_index(); if (g_chime) MessageBeep(MB_ICONASTERISK); }
MENU_ITEM(k_mi_chime, MENU_SETTINGS, 40, L"Sound when a thread finishes or needs you", NULL, NULL, NULL, mi_chime_checked, mi_chime_run)
