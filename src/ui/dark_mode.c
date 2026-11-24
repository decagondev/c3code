#include "app/c3.h"

/* this file's own functions */
static int CALLBACK font_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD t, LPARAM lp);

/* c3code: ui/dark_mode.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- dark mode plumbing ---------- */





static AllowDarkModeForWindow_t p_allow_dark_window;

#define PROC(T, mod, name) ((T)(void (*)(void))GetProcAddress(mod, name))

void dark_init(void)
{
    OSVERSIONINFOW vi = { sizeof vi, 0, 0, 0, 0, {0} };
    RtlGetVersion_t rgv = PROC(RtlGetVersion_t, GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (rgv) rgv(&vi);
    if (vi.dwBuildNumber < 18362) return;   /* undocumented ordinals are stable from 1903 */
    HMODULE ux = LoadLibraryW(L"uxtheme.dll");
    if (!ux) return;
    SetPreferredAppMode_t spam = PROC(SetPreferredAppMode_t, ux, MAKEINTRESOURCEA(135));
    FlushMenuThemes_t flush = PROC(FlushMenuThemes_t, ux, MAKEINTRESOURCEA(136));
    p_allow_dark_window = PROC(AllowDarkModeForWindow_t, ux, MAKEINTRESOURCEA(133));
    if (spam) spam(2);   /* ForceDark: popup menus render dark */
    if (flush) flush();
}

void dark_control(HWND h)
{
    if (p_allow_dark_window) p_allow_dark_window(h, TRUE);
    SetWindowTheme(h, L"DarkMode_Explorer", NULL);   /* dark scrollbars */
}

void dark_titlebar(HWND h)
{
    BOOL on = TRUE;
    if (FAILED(DwmSetWindowAttribute(h, 20, &on, sizeof on)))   /* DWMWA_USE_IMMERSIVE_DARK_MODE */
        DwmSetWindowAttribute(h, 19, &on, sizeof on);           /* pre-20H1 value */
    COLORREF cap = C_BG;
    DwmSetWindowAttribute(h, 35, &cap, sizeof cap);             /* DWMWA_CAPTION_COLOR, Win11 */
}

static int CALLBACK font_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD t, LPARAM lp)
{
    (void)lf; (void)tm; (void)t;
    *(BOOL *)lp = TRUE;
    return 0;
}

BOOL font_exists(const wchar_t *face)
{
    LOGFONTW lf = { 0 };
    BOOL found = FALSE;
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    HDC dc = GetDC(NULL);
    EnumFontFamiliesExW(dc, &lf, (FONTENUMPROCW)font_cb, (LPARAM)&found, 0);
    ReleaseDC(NULL, dc);
    return found;
}
