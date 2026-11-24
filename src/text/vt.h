/* c3code text: a terminal screen emulator (VT100/xterm subset). Portable C, no platform headers.
 * Bytes from a program in a pseudo-terminal go in; a grid of cells (with colours), the cursor and scrollback come out.
 * Enough for shells and full-screen programs (vim, less, htop): cursor movement, erasing, colours (16, 256, 24-bit),
 * scrolling regions, insert / delete, the alternate screen, the title. */
#ifndef C3_VT_H
#define C3_VT_H
#include <stddef.h>
#include <stdint.h>

typedef struct { uint32_t ch; uint32_t fg, bg; uint8_t attr; } VtCell;   /* fg/bg: 0xRRGGBB, or VT_DEFAULT */
enum { VT_BOLD = 1, VT_UNDERLINE = 2, VT_INVERSE = 4, VT_ITALIC = 8 };
#define VT_DEFAULT 0xFF000000u

typedef struct Vt Vt;
Vt *vt_new(int cols, int rows, int scrollback);
void vt_free(Vt *v);
void vt_feed(Vt *v, const char *data, size_t n);   /* what the program wrote */
void vt_resize(Vt *v, int cols, int rows);

int vt_cols(const Vt *v);
int vt_rows(const Vt *v);
const VtCell *vt_row(const Vt *v, int y);          /* the visible screen's row y */
int vt_scrollback(const Vt *v);                    /* lines above the screen (main screen only) */
const VtCell *vt_scrollback_row(const Vt *v, int i);   /* 0 = the oldest */
void vt_cursor(const Vt *v, int *x, int *y, int *visible);
int vt_alt_screen(const Vt *v);                    /* a full-screen program is on the alternate screen */
const char *vt_title(const Vt *v);
char *vt_row_text(const Vt *v, int y);             /* row y as UTF-8, trailing blanks trimmed (new string) */

/* What a key sends to the program ("\x1b[A" for Up...); NULL for keys it doesn't know. */
const char *vt_key(int key, int app_cursor);
enum { VT_KEY_UP = 1, VT_KEY_DOWN, VT_KEY_RIGHT, VT_KEY_LEFT, VT_KEY_HOME, VT_KEY_END, VT_KEY_PGUP, VT_KEY_PGDN,
       VT_KEY_INSERT, VT_KEY_DELETE, VT_KEY_F1, VT_KEY_F2, VT_KEY_F3, VT_KEY_F4, VT_KEY_F5, VT_KEY_F6, VT_KEY_F7,
       VT_KEY_F8, VT_KEY_F9, VT_KEY_F10, VT_KEY_F11, VT_KEY_F12 };
int vt_app_cursor(const Vt *v);                    /* the program asked for application cursor keys (vim, less) */

#endif
