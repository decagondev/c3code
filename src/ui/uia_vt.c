/* c3code: ui/uia_vt.c. The terminal's screen (text/vt) as a text source for ui/uia_text.c (roadmap 34): its lines are
 * the history above the screen, then the screen down to the caret or its last text. Apart from the terminal, so the
 * tests read the same code over a screen of their own (tests/uia_text_test.c). */
#include <windows.h>
#include <stdlib.h>
#include <stdio.h>
#include <wchar.h>
#include "ui/uia_vt.h"

static Vt *(*g_vt)(HWND h);
static int k_one = 8, *g_cw = &k_one, *g_ch = &k_one;
static wchar_t *to_wide(const char *s) { int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0); wchar_t *w = n ? malloc((size_t)n * sizeof *w) : NULL; if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n); return w; }

static const wchar_t *gs_name(HWND h)
{
    static wchar_t n[300];
    Vt *v = g_vt ? g_vt(h) : NULL;
    const char *t = v ? vt_title(v) : NULL;
    if (t && *t) { wchar_t *w = to_wide(t); _snwprintf(n, 299, L"Terminal: %ls", w ? w : L""); n[299] = 0; free(w); }
    else wcscpy(n, L"Terminal");
    return n;
}
static int gs_row_len(const VtCell *r, int cols) { int n = cols; while (n > 0 && (!r[n - 1].ch || r[n - 1].ch == ' ')) n--; return n; }
static int gs_lines(HWND h)
{
    Vt *v = g_vt ? g_vt(h) : NULL;
    if (!v) return 0;
    int sb = vt_scrollback(v), rows = vt_rows(v), cols = vt_cols(v), last = -1, cx, cy, vis;
    for (int y = 0; y < rows; y++) if (gs_row_len(vt_row(v, y), cols)) last = y;
    vt_cursor(v, &cx, &cy, &vis);
    if (vis && cy > last) last = cy;
    return sb + last + 1;
}
static int gs_line(HWND h, int i, wchar_t *out, int cap)
{
    Vt *v = g_vt ? g_vt(h) : NULL;
    if (!v || cap < 1) return 0;
    int sb = vt_scrollback(v), cols = vt_cols(v);
    const VtCell *r = i < sb ? vt_scrollback_row(v, i) : vt_row(v, i - sb);
    if (!r) { out[0] = 0; return 0; }
    int n = gs_row_len(r, cols), k = 0;
    for (int x = 0; x < n && k + 1 < cap; x++) { uint32_t c = r[x].ch ? r[x].ch : ' '; out[k++] = c < 0x10000 ? (wchar_t)c : L'?'; }
    out[k] = 0;
    return k;
}
static void gs_caret(HWND h, int *line, int *col)
{
    Vt *v = g_vt ? g_vt(h) : NULL;
    int cx, cy, vis;
    *line = *col = -1;
    if (!v) return;
    vt_cursor(v, &cx, &cy, &vis);
    if (vis) { *line = vt_scrollback(v) + cy; *col = cx; }
}
static BOOL gs_rect(HWND h, int i, int c0, int c1, RECT *rc)
{
    Vt *v = g_vt ? g_vt(h) : NULL;
    if (!v) return FALSE;
    int y = i - vt_scrollback(v);
    if (y < 0 || y >= vt_rows(v)) return FALSE;   /* history: not on screen */
    SetRect(rc, c0 * (*g_cw), y * (*g_ch), c1 * (*g_cw), (y + 1) * (*g_ch));
    return TRUE;
}
static int gs_first(HWND h) { Vt *v = g_vt ? g_vt(h) : NULL; return v ? vt_scrollback(v) : 0; }
static const UiaTextSource k_vt_source = { gs_name, gs_lines, gs_line, gs_caret, gs_rect, gs_first };
const UiaTextSource *uia_vt_source(Vt *(*vt)(HWND h), int *cell_w, int *cell_h) { g_vt = vt; g_cw = cell_w; g_ch = cell_h; return &k_vt_source; }
