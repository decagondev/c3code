/* c3code: ui/contrast.c. The palette (ui.h's C_* colours): dark by default; Windows' high contrast when it's on (or when
 * you ask for it): the system's own colours, whatever scheme you chose, and it follows a change of setting. */
#include "app/c3.h"
#include <math.h>

Palette g_colors = { RGB(24, 25, 28), RGB(36, 38, 43), RGB(54, 57, 64), RGB(48, 51, 58), RGB(222, 223, 227), RGB(128, 133, 143), RGB(217, 119, 87), RGB(232, 138, 106), RGB(188, 98, 70), RGB(122, 162, 247), RGB(126, 192, 126), RGB(240, 113, 120), RGB(33, 35, 40), RGB(214, 190, 160), RGB(240, 240, 244), RGB(40, 42, 47), RGB(110, 200, 120), RGB(60, 63, 70),
                     RGB(19, 20, 23), RGB(31, 33, 37), RGB(229, 192, 123), RGB(84, 88, 96), RGB(240, 200, 90), 0 };   /* dark: the default */
static const Palette k_dark_pal = { 0 };   /* filled from g_pal at start: the dark one */
static Palette g_dark;
static int g_have_dark;
int g_contrast_pref;   /* a setting: 0 follow Windows, 1 always, 2 never */
static int g_contrast_on;

static double lum(COLORREF c)   /* WCAG relative luminance */
{
    double v[3] = { GetRValue(c) / 255.0, GetGValue(c) / 255.0, GetBValue(c) / 255.0 };
    for (int i = 0; i < 3; i++) v[i] = v[i] <= 0.03928 ? v[i] / 12.92 : pow((v[i] + 0.055) / 1.055, 2.4);
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
}
double contrast_ratio(COLORREF a, COLORREF b) { double x = lum(a), y = lum(b); return (x > y ? x + 0.05 : y + 0.05) / (x > y ? y + 0.05 : x + 0.05); }
static COLORREF readable(COLORREF c, COLORREF bg, COLORREF fallback) { return contrast_ratio(c, bg) >= 4.5 ? c : fallback; }   /* WCAG AA for text */

static BOOL windows_high_contrast(void)
{
    HIGHCONTRASTW hc;
    memset(&hc, 0, sizeof hc);
    hc.cbSize = sizeof hc;
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
}

BOOL contrast_on(void) { return g_contrast_on; }

void contrast_apply(void)   /* the palette for now, the brushes, and everything redrawn */
{
    (void)k_dark_pal;
    if (!g_have_dark) { g_dark = g_colors; g_have_dark = 1; }
    int on = g_contrast_pref == 1 || (g_contrast_pref == 0 && windows_high_contrast());
    if (on) {
        COLORREF win = GetSysColor(COLOR_WINDOW), txt = GetSysColor(COLOR_WINDOWTEXT), grey = GetSysColor(COLOR_GRAYTEXT),
                 link = GetSysColor(COLOR_HOTLIGHT), hi = GetSysColor(COLOR_HIGHLIGHT), face = GetSysColor(COLOR_BTNFACE);
        grey = readable(grey, win, txt);   /* a scheme's grey or link colour only if it really stands out (4.5:1); else the text colour */
        link = readable(link, win, txt);
        g_colors = (Palette){ .bg = win, .panel = face, .border = txt, .hover = hi, .text = txt, .dim = grey, .accent = link, .accent_hot = hi,
                           .accent_down = link, .user = link, .tool = txt, .error = txt, .code_bg = win, .code_fg = txt, .heading = txt,
                           .sep = txt, .green = txt, .rule = txt, .chrome = win, .row_hot = hi, .stashed = txt, .archived = grey, .attention = link, .high_contrast = 1 };
    } else g_colors = g_dark;
    styles_refresh();   /* the transcript's styles take the colours */
    int changed = on != g_contrast_on;
    g_contrast_on = on;
    if (g_br_bg) DeleteObject(g_br_bg);
    if (g_br_panel) DeleteObject(g_br_panel);
    g_br_bg = CreateSolidBrush(C_BG);
    g_br_panel = CreateSolidBrush(C_PANEL);
    if (!g_hwnd) return;
    if (g_output) SendMessageW(g_output, EM_SETBKGNDCOLOR, 0, C_BG);
    if (changed && g_cur) thread_render_all(g_cur);   /* the transcript's text carries its colours: draw it again */
    RedrawWindow(g_hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

static void contrast_save(cJSON *st) { cJSON_AddNumberToObject(st, "contrast", g_contrast_pref); }
static void contrast_load(const cJSON *st) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(st, "contrast"); if (cJSON_IsNumber(v)) g_contrast_pref = v->valueint; }
SETTINGS_HOOK(k_sh_contrast, contrast_save, contrast_load)

static BOOL mi_hc_checked(const MenuCtx *c) { (void)c; return g_contrast_on; }
static void mi_hc_run(const MenuCtx *c)   /* follow Windows -> always -> never -> follow Windows */
{
    (void)c;
    g_contrast_pref = (g_contrast_pref + 1) % 3;
    contrast_apply();
    save_index();
    wcscpy(g_flash, g_contrast_pref == 0 ? L"High contrast: following Windows" : g_contrast_pref == 1 ? L"High contrast: always" : L"High contrast: never");
    g_flash_tick = GetTickCount();
}
MENU_ITEM(k_mi_hc, MENU_SETTINGS, 47, L"High contrast (follow Windows, always, never)", NULL, NULL, NULL, mi_hc_checked, mi_hc_run)
