/* c3code tui: the event loop. It owns the terminal and the screen; a front end supplies drawing and key handling.
 * Portable C on the platform's terminal layer. */
#ifndef C3_TUI_APP_H
#define C3_TUI_APP_H
#include "tui/screen.h"
#include "tui/keys.h"

typedef struct {
    void (*draw)(Screen *s, void *ctx);              /* draw the whole frame into s (only changes reach the terminal) */
    int (*key)(const TermKey *k, void *ctx);         /* a key; return 0 to quit */
    int (*tick)(void *ctx);                          /* four times a second (or NULL); return 1 to redraw */
    void *ctx;
} TuiHandlers;

int tui_run(const TuiHandlers *h);   /* 0 when it quits; 1 if this isn't a terminal it can use */
void tui_redraw(void);               /* ask for a redraw from outside a key (a background event) */
const char *keys_name(const TermKey *k, char *buf, size_t cap);   /* "Ctrl+Right", "Alt+x", "F5", "Enter"... */

#endif
