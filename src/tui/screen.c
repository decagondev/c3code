/* c3code tui: the screen (see screen.h). */
#include "tui/screen.h"
#include "text/wcwidth.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t ch; Style st; uint8_t cont; } Cell;   /* cont: the right half of a wide character */
struct Screen { int cols, rows; Cell *back, *front; int full, cx, cy, cvis; };

static Cell blank_cell(Style st) { Cell c = { ' ', st, 0 }; return c; }

Screen *screen_new(int cols, int rows)
{
    Screen *s = calloc(1, sizeof *s);
    screen_resize(s, cols, rows);
    return s;
}

void screen_free(Screen *s) { if (s) { free(s->back); free(s->front); free(s); } }

void screen_resize(Screen *s, int cols, int rows)
{
    if (cols < 1) cols = 1;
    if (rows < 1) rows = 1;
    free(s->back); free(s->front);
    s->cols = cols; s->rows = rows;
    s->back = malloc(sizeof(Cell) * (size_t)cols * (size_t)rows);
    s->front = malloc(sizeof(Cell) * (size_t)cols * (size_t)rows);
    for (int i = 0; i < cols * rows; i++) s->back[i] = s->front[i] = blank_cell(STYLE_PLAIN);
    s->full = 1;
}

int screen_cols(const Screen *s) { return s->cols; }
int screen_rows(const Screen *s) { return s->rows; }

void screen_clear(Screen *s, Style st) { for (int i = 0; i < s->cols * s->rows; i++) s->back[i] = blank_cell(st); }

void screen_fill(Screen *s, int x, int y, int w, int h, uint32_t cp, Style st)
{
    for (int r = y; r < y + h; r++) for (int c = x; c < x + w; c++)
        if (r >= 0 && r < s->rows && c >= 0 && c < s->cols) { Cell *e = &s->back[r * s->cols + c]; e->ch = cp; e->st = st; e->cont = 0; }
}

int screen_text(Screen *s, int x, int y, const char *t, Style st, int maxw)
{
    if (y < 0 || y >= s->rows || !t) return 0;
    int limit = maxw > 0 ? x + maxw : s->cols;
    if (limit > s->cols) limit = s->cols;
    int c = x;
    uint32_t cp;
    for (int n; (n = utf8_next(t, 4, &cp)) > 0; t += n) {
        if (cp == '\t') cp = ' ';
        int w = cp_width(cp);
        if (w == 0) continue;   /* combining marks: not drawn on their own */
        if (c + w > limit) break;
        if (c >= 0) {
            Cell *e = &s->back[y * s->cols + c];
            e->ch = cp; e->st = st; e->cont = 0;
            if (w == 2 && c + 1 < s->cols) { Cell *r = &s->back[y * s->cols + c + 1]; r->ch = 0; r->st = st; r->cont = 1; }
        }
        c += w;
    }
    return c - x;
}

void screen_cursor(Screen *s, int x, int y, int visible) { s->cx = x; s->cy = y; s->cvis = visible; }

typedef struct { char *b; size_t len, cap; } Buf;
static void put(Buf *o, const char *s, size_t n) { if (o->len + n + 1 > o->cap) { o->cap = (o->len + n + 1) * 2; o->b = realloc(o->b, o->cap); } memcpy(o->b + o->len, s, n); o->len += n; o->b[o->len] = 0; }
static void puts0(Buf *o, const char *s) { put(o, s, strlen(s)); }

static int same(const Cell *a, const Cell *b) { return a->ch == b->ch && a->cont == b->cont && a->st.fg == b->st.fg && a->st.bg == b->st.bg && a->st.attr == b->st.attr; }

static void sgr(Buf *o, Style st)   /* the whole style at once: simpler than tracking each attribute's change */
{
    char t[96];
    int n = snprintf(t, sizeof t, "\x1b[0%s%s%s%s", st.attr & VT_BOLD ? ";1" : "", st.attr & VT_ITALIC ? ";3" : "", st.attr & VT_UNDERLINE ? ";4" : "", st.attr & VT_INVERSE ? ";7" : "");
    if (st.fg != VT_DEFAULT) n += snprintf(t + n, sizeof t - (size_t)n, ";38;2;%u;%u;%u", (st.fg >> 16) & 255, (st.fg >> 8) & 255, st.fg & 255);
    if (st.bg != VT_DEFAULT) n += snprintf(t + n, sizeof t - (size_t)n, ";48;2;%u;%u;%u", (st.bg >> 16) & 255, (st.bg >> 8) & 255, st.bg & 255);
    snprintf(t + n, sizeof t - (size_t)n, "m");
    puts0(o, t);
}

char *screen_flush(Screen *s, size_t *len)
{
    Buf o = { 0 };
    puts0(&o, "\x1b[?25l");   /* no cursor while drawing */
    if (s->full) puts0(&o, "\x1b[0m\x1b[2J");
    int px = -1, py = -1, styled = 0;
    Style cur = STYLE_PLAIN;
    for (int y = 0; y < s->rows; y++) {
        for (int x = 0; x < s->cols; x++) {
            Cell *b = &s->back[y * s->cols + x], *f = &s->front[y * s->cols + x];
            if (!s->full && same(b, f)) continue;
            if (b->cont) { *f = *b; continue; }   /* drawn with its left half */
            if (px != x || py != y) { char m[32]; snprintf(m, sizeof m, "\x1b[%d;%dH", y + 1, x + 1); puts0(&o, m); }
            if (!styled || memcmp(&cur, &b->st, sizeof cur)) { sgr(&o, b->st); cur = b->st; styled = 1; }
            char u[4];
            int n = utf8_put(b->ch ? b->ch : ' ', u);
            put(&o, u, (size_t)n);
            int w = cp_width(b->ch);
            if (w == 2 && x + 1 < s->cols) { s->front[y * s->cols + x + 1] = s->back[y * s->cols + x + 1]; }
            *f = *b;
            px = w == 2 ? -1 : x + 1;   /* after a wide character, say where the next one goes: terminals disagree on widths */
            py = y;
        }
    }
    puts0(&o, "\x1b[0m");
    if (s->cvis) { char m[48]; snprintf(m, sizeof m, "\x1b[%d;%dH\x1b[?25h", s->cy + 1, s->cx + 1); puts0(&o, m); }
    s->full = 0;
    if (len) *len = o.len;
    return o.b;
}

char *screen_dump(const Screen *s)
{
    Buf o = { 0 };
    puts0(&o, "");
    for (int y = 0; y < s->rows; y++) {
        for (int x = 0; x < s->cols; x++) {
            const Cell *c = &s->back[y * s->cols + x];
            if (c->cont) continue;
            char u[4];
            int n = utf8_put(c->ch ? c->ch : ' ', u);
            put(&o, u, (size_t)n);
        }
        put(&o, "\n", 1);
    }
    return o.b;
}

uint32_t screen_char(const Screen *s, int x, int y) { return x >= 0 && y >= 0 && x < s->cols && y < s->rows ? s->back[y * s->cols + x].ch : 0; }
Style screen_style(const Screen *s, int x, int y) { return x >= 0 && y >= 0 && x < s->cols && y < s->rows ? s->back[y * s->cols + x].st : STYLE_PLAIN; }
