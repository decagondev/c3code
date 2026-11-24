/* c3code tui: the main screen: threads, the live conversation, the composer, approvals, new threads, commands.
 * It depends on tui/engine.h only, so any engine (or a test's fake) drives it. Portable C. */
#ifndef C3_TUI_MAIN_SCREEN_H
#define C3_TUI_MAIN_SCREEN_H
#include "tui/engine.h"
#include "tui/widgets.h"

typedef struct MainScreen MainScreen;
MainScreen *ms_new(Engine *e, const Theme *th, const char *default_folder);
void ms_free(MainScreen *m);
void ms_draw(MainScreen *m, Screen *s);
int ms_key(MainScreen *m, const TermKey *k);   /* 0: quit */
int ms_tick(MainScreen *m);                    /* collect the engine's changes; 1 to redraw */
int ms_current(const MainScreen *m);           /* the thread shown (0: none) */
struct Keymap;
#include "tui/keymap.h"
Keymap *ms_keymap(MainScreen *m);              /* its keys: load keys.json into it */
void ms_notice(MainScreen *m, const char *msg); /* a message on the status line */

#endif
