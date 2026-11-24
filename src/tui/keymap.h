/* c3code tui: the actions and their keys. Defaults, overridden by a keys.json ({"review": "Ctrl+E"}); conflicts are
 * refused (the default stays, and the reason is reported). Hints and help read the keys from here. Portable C. */
#ifndef C3_TUI_KEYMAP_H
#define C3_TUI_KEYMAP_H
#include "tui/keys.h"

enum { A_QUIT, A_PALETTE, A_NEW, A_STOP, A_SIDEBAR, A_APPROVAL, A_NEXT_WAITING, A_REVIEW, A_PREV_THREAD, A_NEXT_THREAD,
       A_FOCUS_NEXT, A_FOCUS_PREV, A_HELP, A_SPENDING, A_COUNT };

typedef struct { TermKey key[A_COUNT]; char label[A_COUNT][24]; } Keymap;

void keymap_defaults(Keymap *km);
/* Overrides from keys.json text; 1 if all were used, else 0 and err says which weren't and why (the rest still apply). */
int keymap_load(Keymap *km, const char *json, char *err, unsigned errcap);
int keymap_action(const Keymap *km, const TermKey *k);     /* the action this key is bound to, or -1 */
const char *keymap_label(const Keymap *km, int action);   /* "Ctrl+R" */
const char *keymap_name(int action);                      /* "review" (as in keys.json) */
const char *keymap_describe(int action);                  /* "Review the changes" */
int key_parse(const char *s, TermKey *out);               /* "Ctrl+Alt+Up" to a key; 0 if it isn't one */

#endif
