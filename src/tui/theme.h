/* c3code tui: colours, in one place. Widgets take them from here, so themes (and high-contrast ones) are data. */
#ifndef C3_TUI_THEME_H
#define C3_TUI_THEME_H
#include "tui/screen.h"

typedef struct {
    const char *name;
    Style text, dim, accent, title, sel, sel_dim, frame, frame_focus, code, quote, link, heading, ok, warn, err, input;
    uint32_t tok[24];   /* text/lexer token colours, by T_* */
} Theme;

const Theme *theme_get(const char *name);   /* "dark" (the default), "light", "contrast" (the terminal's own colours); else dark */

#endif
