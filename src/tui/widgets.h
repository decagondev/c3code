/* c3code tui: widgets. Each draws into a rectangle and handles keys (saying whether it used one); screens compose them,
 * and they know nothing about screens. Colours come from the theme. Portable C. */
#ifndef C3_TUI_WIDGETS_H
#define C3_TUI_WIDGETS_H
#include "tui/screen.h"
#include "tui/keys.h"
#include "tui/theme.h"

typedef struct { int x, y, w, h; } Rect;
int rect_has(Rect r, int x, int y);

/* Styled lines: what text views show (tui/md_term makes them from Markdown). */
typedef struct { char *text; Style st; } Span;
typedef struct { Span *spans; int n, cap; } TLine;
typedef struct { TLine *lines; int n, cap; } TLines;
TLine *tlines_new_line(TLines *ls);
void tline_add(TLine *l, const char *text, size_t len, Style st);
void tlines_add_text(TLines *ls, const char *text, Style st);   /* one line per \n */
void tlines_clear(TLines *ls);
int tline_width(const TLine *l);
void tline_draw(Screen *s, int x, int y, int w, const TLine *l, Style base);

/* A frame with a title. */
void box_draw(Screen *s, Rect r, const char *title, const Theme *th, int focused);
Rect box_inner(Rect r);

/* A list: the caller owns the items. */
typedef struct { const char *text, *right; int dim, badge; } ListItem;   /* badge: 0, or a style hint: 1 ok, 2 warn, 3 err */
typedef struct { const ListItem *items; int n, sel, top; } ListView;
void list_draw(ListView *v, Screen *s, Rect r, const Theme *th, int focused);
int list_key(ListView *v, const TermKey *k, Rect r);   /* 1 if it used the key (the selection may have moved) */

/* Scrollable styled lines; follow: stay at the bottom as lines arrive (until you scroll up). */
typedef struct { const TLines *lines; int top, follow; } TextView;
void textview_draw(TextView *v, Screen *s, Rect r, const Theme *th);
int textview_key(TextView *v, const TermKey *k, Rect r);

/* A multi-line text input: Enter sends (2), Alt+Enter or Ctrl+J adds a line; history with Up / Down at the ends. */
typedef struct { char *buf; size_t len, cap, cur; char **hist; int nhist, hpos, top; } TextInput;
int input_key(TextInput *in, const TermKey *k);   /* 0: not used, 1: used, 2: submitted */
void input_draw(TextInput *in, Screen *s, Rect r, const Theme *th, int focused, const char *placeholder);
void input_set(TextInput *in, const char *text);
void input_remember(TextInput *in);   /* put what's there in the history, and clear */
void input_free(TextInput *in);

/* A palette: a query and the matching items, best first. */
typedef struct { const char *label, *hint; int id; } PalItem;
typedef struct { TextInput q; const PalItem *all; int nall; int idx[256]; ListItem li[256]; ListView list; int open; const char *title; int pin_id; } Palette;   /* pin_id: the item shown first, whatever is typed (0: none) */   /* title: what you're choosing (NULL: "Commands") */
void palette_open(Palette *p, const PalItem *items, int n);
void palette_set_items(Palette *p, const PalItem *items, int n);
int palette_key(Palette *p, const TermKey *k);   /* -1: still choosing; -2: closed; else the chosen item's id */
void palette_draw(Palette *p, Screen *s, const Theme *th);

/* A question in a box. */
typedef struct { const char *title, *body, *buttons[3]; int nb, sel; } Modal;
int modal_key(Modal *m, const TermKey *k);   /* -1: still open; -2: cancelled (Esc); else the button chosen */
void modal_draw(Modal *m, Screen *s, const Theme *th);
int modal_field_y(const Modal *m, Screen *s);   /* the row under a modal's body, for an answer field, however many lines the body took */

/* The bottom line: what's going on, and the keys that matter now. */
void status_draw(Screen *s, Rect r, const char *left, const char *hints, const Theme *th);

#endif
