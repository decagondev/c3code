/* c3code tui: the screen as a grid of cells; each frame is compared with the last and only the changes are written
 * (cursor moves, colours, characters as VT sequences). Colours and attributes as text/vt.h: 0xRRGGBB or VT_DEFAULT;
 * VT_BOLD, VT_UNDERLINE, VT_INVERSE, VT_ITALIC. Portable C. */
#ifndef C3_TUI_SCREEN_H
#define C3_TUI_SCREEN_H
#include <stdint.h>
#include <stddef.h>
#include "text/vt.h"

typedef struct { uint32_t fg, bg; uint8_t attr; } Style;
#define STYLE_PLAIN ((Style){ VT_DEFAULT, VT_DEFAULT, 0 })

typedef struct Screen Screen;
Screen *screen_new(int cols, int rows);
void screen_free(Screen *s);
void screen_resize(Screen *s, int cols, int rows);   /* the next frame is drawn whole */
int screen_cols(const Screen *s);
int screen_rows(const Screen *s);
void screen_clear(Screen *s, Style st);
/* Text at x, y, clipped to maxw columns (or the edge); wide characters take two cells. Returns the columns used. */
int screen_text(Screen *s, int x, int y, const char *utf8, Style st, int maxw);
void screen_fill(Screen *s, int x, int y, int w, int h, uint32_t cp, Style st);
void screen_cursor(Screen *s, int x, int y, int visible);
/* The VT output that turns what's on the terminal into this frame (a new string; *len its length). */
char *screen_flush(Screen *s, size_t *len);
/* The frame as plain text, a line per row (for tests). */
char *screen_dump(const Screen *s);
uint32_t screen_char(const Screen *s, int x, int y);
Style screen_style(const Screen *s, int x, int y);

#endif
