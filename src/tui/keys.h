/* c3code tui: terminal input bytes to keys, the same on every platform (Windows delivers VT input sequences too). */
#ifndef C3_TUI_KEYS_H
#define C3_TUI_KEYS_H
#include <stddef.h>
#include <stdint.h>

enum { K_NONE, K_CHAR, K_ENTER, K_TAB, K_BACKTAB, K_BACKSPACE, K_ESC, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END,
       K_PGUP, K_PGDN, K_INSERT, K_DELETE, K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10, K_F11, K_F12,
       K_MOUSE, K_PASTE };
enum { KM_SHIFT = 1, KM_ALT = 2, KM_CTRL = 4 };
enum { MBT_LEFT, MBT_MIDDLE, MBT_RIGHT, MBT_WHEEL_UP, MBT_WHEEL_DOWN, MBT_MOVE };

typedef struct {
    int key, mods;
    uint32_t ch;                  /* K_CHAR: the character (with KM_CTRL: 'a'..'z' for Ctrl+A..Z) */
    int mx, my, button, release;  /* K_MOUSE: 0-based column and row, MB_*, 1 on release */
    char *paste;                  /* K_PASTE: the pasted text (the caller frees it) */
} TermKey;

/* Decode one key from buf. 1: *k is a key and *used the bytes it took; 0: an incomplete sequence (wait for more, or after
 * a short pause call keys_flush); -1: nothing in buf. */
int keys_decode(const char *buf, size_t len, TermKey *k, size_t *used);
/* After a pause with bytes still waiting (a lone ESC, a cut-off sequence): take them as keys anyway. */
int keys_flush(const char *buf, size_t len, TermKey *k, size_t *used);

#endif
