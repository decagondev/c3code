/* c3code tui: themes (see theme.h). */
#include "tui/theme.h"
#include "text/lexer.h"
#include <string.h>

#define S(fg, bg, a) ((Style){ fg, bg, a })
#define D VT_DEFAULT

static Theme k_dark, k_light, k_contrast;
static int g_init;

static void init(void)
{
    k_dark = (Theme){ "dark",
        S(D, D, 0), S(0x8B949E, D, 0), S(0xD97757, D, 0), S(0xD97757, D, VT_BOLD), S(0xFFFFFF, 0x2D333B, VT_BOLD), S(0xC9D1D9, 0x22272E, 0),
        S(0x444C56, D, 0), S(0xD97757, D, 0), S(0xC9D1D9, 0x1E2228, 0), S(0x8B949E, D, VT_ITALIC), S(0x58A6FF, D, VT_UNDERLINE),
        S(0xE6EDF3, D, VT_BOLD), S(0x3FB950, D, 0), S(0xD29922, D, 0), S(0xF85149, D, 0), S(D, D, 0), { 0 } };
    k_light = (Theme){ "light",
        S(D, D, 0), S(0x57606A, D, 0), S(0xC2410C, D, 0), S(0xC2410C, D, VT_BOLD), S(0x000000, 0xDDE4EE, VT_BOLD), S(0x24292F, 0xEEF1F5, 0),
        S(0xAFB8C1, D, 0), S(0xC2410C, D, 0), S(0x24292F, 0xF3F4F6, 0), S(0x57606A, D, VT_ITALIC), S(0x0969DA, D, VT_UNDERLINE),
        S(0x1F2328, D, VT_BOLD), S(0x1A7F37, D, 0), S(0x9A6700, D, 0), S(0xCF222E, D, 0), S(D, D, 0), { 0 } };
    static const uint32_t dark_tok[][2] = { { T_KW, 0xC678DD }, { T_TYPE, 0x56B6C2 }, { T_STR, 0x98C379 }, { T_NUM, 0xD19A66 },
        { T_COMMENT, 0x7F848E }, { T_FUNC, 0x61AFEF }, { T_PRE, 0xE06C75 }, { T_VAR, 0xE5C07B } };
    static const uint32_t light_tok[][2] = { { T_KW, 0xA626A4 }, { T_TYPE, 0x0184BC }, { T_STR, 0x50A14F }, { T_NUM, 0x986801 },
        { T_COMMENT, 0x8A919A }, { T_FUNC, 0x4078F2 }, { T_PRE, 0xE45649 }, { T_VAR, 0xC18401 } };
    /* contrast: no colours of c3's own: the terminal's (whatever high-contrast scheme it has), with bold, underline, inverse */
    k_contrast = (Theme){ "contrast",
        S(D, D, 0), S(D, D, 0), S(D, D, VT_BOLD), S(D, D, VT_BOLD), S(D, D, VT_INVERSE | VT_BOLD), S(D, D, VT_INVERSE),
        S(D, D, 0), S(D, D, VT_BOLD), S(D, D, 0), S(D, D, VT_ITALIC), S(D, D, VT_UNDERLINE),
        S(D, D, VT_BOLD | VT_UNDERLINE), S(D, D, VT_BOLD), S(D, D, VT_BOLD), S(D, D, VT_BOLD | VT_INVERSE), S(D, D, 0), { 0 } };
    for (int i = 0; i < 24; i++) k_dark.tok[i] = k_light.tok[i] = k_contrast.tok[i] = D;
    for (size_t i = 0; i < sizeof dark_tok / sizeof dark_tok[0]; i++) { k_dark.tok[dark_tok[i][0]] = dark_tok[i][1]; k_light.tok[light_tok[i][0]] = light_tok[i][1]; }
    g_init = 1;
}

const Theme *theme_get(const char *name)
{
    if (!g_init) init();
    return name && !strcmp(name, "light") ? &k_light : name && !strcmp(name, "contrast") ? &k_contrast : &k_dark;
}
