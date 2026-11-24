#include "app/c3.h"

/* this file's own functions */
static BOOL CALLBACK swap_font_cb(HWND h, LPARAM lp);
static BOOL pick_font(wchar_t *face, BOOL mono);

/* c3code: ui/fonts.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- fonts: interface face and size, code face (settings, applied live) ---------- */


int g_line_h_reset;

void make_ui_fonts(void)
{
#define MKFONT(pt10, w) CreateFontW(-MulDiv(pt10 * g_ui_scale, g_dpi, 72 * 1000), 0, 0, 0, w, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, g_ui_face)
    g_ui_font    = MKFONT(100, FW_NORMAL);
    g_ui_bold    = MKFONT(100, FW_SEMIBOLD);
    g_small_font = MKFONT(90, FW_NORMAL);
    g_small_bold = MKFONT(80, FW_SEMIBOLD);
    g_input_font = MKFONT(110, FW_NORMAL);
    g_brand_font = MKFONT(130, FW_SEMIBOLD);
#undef MKFONT
}



static BOOL CALLBACK swap_font_cb(HWND h, LPARAM lp)
{
    FontSwap *fs = (FontSwap *)lp;
    HFONT cur = (HFONT)SendMessageW(h, WM_GETFONT, 0, 0);
    for (int i = 0; i < 6; i++) if (cur && cur == fs->from[i]) { SendMessageW(h, WM_SETFONT, (WPARAM)fs->to[i], TRUE); break; }
    return TRUE;
}

/* New fonts everywhere: controls, owner-drawn chrome, and every transcript (re-rendered). */
void apply_fonts(void)
{
    FontSwap fs;
    HFONT *slots[6] = { &g_ui_font, &g_ui_bold, &g_small_font, &g_small_bold, &g_input_font, &g_brand_font };
    for (int i = 0; i < 6; i++) fs.from[i] = *slots[i];
    make_ui_fonts();
    for (int i = 0; i < 6; i++) fs.to[i] = *slots[i];
    EnumChildWindows(g_hwnd, swap_font_cb, (LPARAM)&fs);
    HWND pops[] = { g_pal, g_slash, g_findbar };
    for (size_t k = 0; k < sizeof pops / sizeof pops[0]; k++) if (pops[k]) EnumChildWindows(pops[k], swap_font_cb, (LPARAM)&fs);
    for (int i = 0; i < 6; i++) if (fs.from[i] && fs.from[i] != fs.to[i]) DeleteObject(fs.from[i]);
    g_line_h_reset = 1;   /* the message box's line height changed */
    g_render_gen++;       /* transcripts re-render with the new faces */
    for (int i = 0; i < g_nthreads; i++) g_threads[i]->view.rendered_gen = 0;
    if (g_cur && g_cur->view.edit) thread_render_all(g_cur);
    layout();
    InvalidateRect(g_hwnd, NULL, TRUE);
    InvalidateRect(g_sidebar, NULL, TRUE);
    InvalidateRect(g_tabs, NULL, TRUE);
    save_index();
}

/* "Other..." : the standard font dialog (monospace only for code). */
static BOOL pick_font(wchar_t *face, BOOL mono)
{
    LOGFONTW lf = { 0 };
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    lf.lfHeight = -MulDiv(10, g_dpi, 72);
    CHOOSEFONTW cf = { 0 };
    cf.lStructSize = sizeof cf;
    cf.hwndOwner = g_hwnd;
    cf.lpLogFont = &lf;
    cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_NOSIZESEL | CF_NOSTYLESEL | CF_NOSCRIPTSEL | (mono ? CF_FIXEDPITCHONLY : 0);
    if (!ChooseFontW(&cf)) return FALSE;
    wcsncpy(face, lf.lfFaceName, LF_FACESIZE - 1);
    face[LF_FACESIZE - 1] = 0;
    return TRUE;
}

static const wchar_t *k_ui_fonts[] = { L"Segoe UI", L"Segoe UI Variable Text", L"Inter", L"Calibri", L"Arial", L"Verdana",
                                       L"Tahoma", L"Roboto", L"Open Sans", L"Noto Sans" };
static const wchar_t *k_mono_fonts[] = { L"Cascadia Mono", L"Cascadia Code", L"JetBrains Mono", L"Fira Code", L"Consolas",
                                         L"Source Code Pro", L"IBM Plex Mono", L"Hack", L"Lucida Console", L"Courier New" };
#define N_UI_FONTS ((int)(sizeof k_ui_fonts / sizeof k_ui_fonts[0]))
#define N_MONO_FONTS ((int)(sizeof k_mono_fonts / sizeof k_mono_fonts[0]))

/* Settings submenus: fonts (only installed ones), sizes. Returns the menu; ids from 7400. */
HMENU fonts_menu(void)
{
    HMENU m = CreatePopupMenu(), ui = CreatePopupMenu(), mono = CreatePopupMenu(), size = CreatePopupMenu();
    BOOL listed = FALSE;
    for (int i = 0; i < N_UI_FONTS; i++)
        if (font_exists(k_ui_fonts[i])) {
            AppendMenuW(ui, MF_STRING | (!_wcsicmp(g_ui_face, k_ui_fonts[i]) ? MF_CHECKED : 0), 7400 + i, k_ui_fonts[i]);
            if (!_wcsicmp(g_ui_face, k_ui_fonts[i])) listed = TRUE;
        }
    if (!listed) AppendMenuW(ui, MF_STRING | MF_CHECKED, 7499, g_ui_face);
    AppendMenuW(ui, MF_SEPARATOR, 0, NULL);
    AppendMenuW(ui, MF_STRING, 7490, L"Other\x2026");
    listed = FALSE;
    for (int i = 0; i < N_MONO_FONTS; i++)
        if (font_exists(k_mono_fonts[i])) {
            AppendMenuW(mono, MF_STRING | (!_wcsicmp(g_mono_face, k_mono_fonts[i]) ? MF_CHECKED : 0), 7500 + i, k_mono_fonts[i]);
            if (!_wcsicmp(g_mono_face, k_mono_fonts[i])) listed = TRUE;
        }
    if (!listed) AppendMenuW(mono, MF_STRING | MF_CHECKED, 7599, g_mono_face);
    AppendMenuW(mono, MF_SEPARATOR, 0, NULL);
    AppendMenuW(mono, MF_STRING, 7590, L"Other\x2026");
    static const int scales[] = { 100, 110, 120 };
    static const wchar_t *names[] = { L"Normal", L"Large", L"Larger" };
    for (int i = 0; i < 3; i++) AppendMenuW(size, MF_STRING | (g_ui_scale == scales[i] ? MF_CHECKED : 0), 7600 + i, names[i]);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)ui, L"Interface font");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)mono, L"Code font");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)size, L"Interface text size");
    return m;
}

BOOL fonts_command(int cmd)   /* TRUE if it was one of fonts_menu's */
{
    static const int scales[] = { 100, 110, 120 };
    if (cmd >= 7400 && cmd < 7400 + N_UI_FONTS) { wcscpy(g_ui_face, k_ui_fonts[cmd - 7400]); apply_fonts(); return TRUE; }
    if (cmd == 7490) { wchar_t f[LF_FACESIZE]; wcscpy(f, g_ui_face); if (pick_font(f, FALSE)) { wcscpy(g_ui_face, f); apply_fonts(); } return TRUE; }
    if (cmd >= 7500 && cmd < 7500 + N_MONO_FONTS) { wcscpy(g_mono_face, k_mono_fonts[cmd - 7500]); g_mono_chosen = TRUE; apply_fonts(); return TRUE; }
    if (cmd == 7590) { wchar_t f[LF_FACESIZE]; wcscpy(f, g_mono_face); if (pick_font(f, TRUE)) { wcscpy(g_mono_face, f); g_mono_chosen = TRUE; apply_fonts(); } return TRUE; }
    if (cmd >= 7600 && cmd < 7603) { g_ui_scale = scales[cmd - 7600]; apply_fonts(); return TRUE; }
    return cmd == 7499 || cmd == 7599;
}
