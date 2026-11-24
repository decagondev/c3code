/* c3code text: a terminal screen emulator (see vt.h). */
#include "text/vt.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct { VtCell *cells; } Screen;
struct Vt {
    int cols, rows, max_sb;
    VtCell *main, *alt, *scr;     /* scr: the screen in use */
    VtCell *sb; int nsb, sb_head; /* scrollback ring (main screen) */
    int cx, cy, saved_x, saved_y, wrap_next, cursor_on, app_cursor, autowrap;
    int top, bot;                 /* scrolling region (inclusive) */
    uint32_t fg, bg; uint8_t attr;
    int state; char esc[256]; int esc_len;   /* parser */
    uint32_t u8; int u8_left;     /* UTF-8 decoding */
    char title[256];
};

static VtCell blank(const Vt *v) { VtCell c = { ' ', v ? v->fg : VT_DEFAULT, v ? v->bg : VT_DEFAULT, 0 }; if (v) { c.fg = VT_DEFAULT; c.bg = v->bg; } return c; }
static VtCell *cell(Vt *v, int x, int y) { return &v->scr[y * v->cols + x]; }
static void clear_cells(Vt *v, VtCell *c, int n) { VtCell b = blank(v); for (int i = 0; i < n; i++) c[i] = b; }

Vt *vt_new(int cols, int rows, int scrollback)
{
    Vt *v = calloc(1, sizeof *v);
    v->cols = cols < 2 ? 2 : cols; v->rows = rows < 2 ? 2 : rows; v->max_sb = scrollback;
    v->fg = v->bg = VT_DEFAULT;
    v->main = malloc(sizeof(VtCell) * (size_t)v->cols * v->rows);
    v->alt = malloc(sizeof(VtCell) * (size_t)v->cols * v->rows);
    v->scr = v->main;
    clear_cells(v, v->main, v->cols * v->rows);
    clear_cells(v, v->alt, v->cols * v->rows);
    v->sb = scrollback > 0 ? malloc(sizeof(VtCell) * (size_t)v->cols * scrollback) : NULL;
    v->cursor_on = 1; v->autowrap = 1;
    v->top = 0; v->bot = v->rows - 1;
    return v;
}

void vt_free(Vt *v) { if (!v) return; free(v->main); free(v->alt); free(v->sb); free(v); }

static void push_scrollback(Vt *v, const VtCell *row)
{
    if (!v->sb || v->scr != v->main) return;
    int slot = (v->sb_head + v->nsb) % v->max_sb;
    if (v->nsb == v->max_sb) { v->sb_head = (v->sb_head + 1) % v->max_sb; slot = (v->sb_head + v->nsb - 1) % v->max_sb; }
    else v->nsb++;
    memcpy(&v->sb[(size_t)slot * v->cols], row, sizeof(VtCell) * (size_t)v->cols);
}

static void scroll_up(Vt *v, int top, int bot, int n)   /* lines move up; blank ones come in at the bottom */
{
    for (int k = 0; k < n; k++) {
        if (top == 0 && bot == v->rows - 1) push_scrollback(v, cell(v, 0, 0));
        memmove(cell(v, 0, top), cell(v, 0, top + 1), sizeof(VtCell) * (size_t)v->cols * (bot - top));
        clear_cells(v, cell(v, 0, bot), v->cols);
    }
}
static void scroll_down(Vt *v, int top, int bot, int n)
{
    for (int k = 0; k < n; k++) {
        memmove(cell(v, 0, top + 1), cell(v, 0, top), sizeof(VtCell) * (size_t)v->cols * (bot - top));
        clear_cells(v, cell(v, 0, top), v->cols);
    }
}

static void linefeed(Vt *v)
{
    if (v->cy == v->bot) scroll_up(v, v->top, v->bot, 1);
    else if (v->cy < v->rows - 1) v->cy++;
}

static void put(Vt *v, uint32_t ch)
{
    if (v->wrap_next) { v->cx = 0; linefeed(v); v->wrap_next = 0; }
    VtCell *c = cell(v, v->cx, v->cy);
    c->ch = ch; c->fg = v->fg; c->bg = v->bg; c->attr = v->attr;
    if (v->cx == v->cols - 1) { if (v->autowrap) v->wrap_next = 1; }
    else v->cx++;
}

static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

static const uint32_t k_ansi[16] = { 0x000000, 0xCD3131, 0x0DBC79, 0xE5E510, 0x2472C8, 0xBC3FBC, 0x11A8CD, 0xE5E5E5,
                                     0x666666, 0xF14C4C, 0x23D18B, 0xF5F543, 0x3B8EEA, 0xD670D6, 0x29B8DB, 0xFFFFFF };
static uint32_t color256(int n)
{
    if (n < 16) return k_ansi[n];
    if (n < 232) { n -= 16; static const int lv[6] = { 0, 95, 135, 175, 215, 255 }; return (uint32_t)(lv[n / 36] << 16 | lv[(n / 6) % 6] << 8 | lv[n % 6]); }
    int g = 8 + (n - 232) * 10;
    return (uint32_t)(g << 16 | g << 8 | g);
}

static void sgr(Vt *v, const int *p, int np)
{
    if (!np) { v->fg = v->bg = VT_DEFAULT; v->attr = 0; return; }
    for (int i = 0; i < np; i++) {
        int c = p[i];
        if (c == 0) { v->fg = v->bg = VT_DEFAULT; v->attr = 0; }
        else if (c == 1) v->attr |= VT_BOLD;
        else if (c == 3) v->attr |= VT_ITALIC;
        else if (c == 4) v->attr |= VT_UNDERLINE;
        else if (c == 7) v->attr |= VT_INVERSE;
        else if (c == 22) v->attr &= (uint8_t)~VT_BOLD;
        else if (c == 23) v->attr &= (uint8_t)~VT_ITALIC;
        else if (c == 24) v->attr &= (uint8_t)~VT_UNDERLINE;
        else if (c == 27) v->attr &= (uint8_t)~VT_INVERSE;
        else if (c >= 30 && c <= 37) v->fg = k_ansi[c - 30];
        else if (c == 39) v->fg = VT_DEFAULT;
        else if (c >= 40 && c <= 47) v->bg = k_ansi[c - 40];
        else if (c == 49) v->bg = VT_DEFAULT;
        else if (c >= 90 && c <= 97) v->fg = k_ansi[c - 90 + 8];
        else if (c >= 100 && c <= 107) v->bg = k_ansi[c - 100 + 8];
        else if ((c == 38 || c == 48) && i + 1 < np) {
            uint32_t col = VT_DEFAULT;
            if (p[i + 1] == 5 && i + 2 < np) { col = color256(clampi(p[i + 2], 0, 255)); i += 2; }
            else if (p[i + 1] == 2 && i + 4 < np) { col = (uint32_t)(clampi(p[i + 2], 0, 255) << 16 | clampi(p[i + 3], 0, 255) << 8 | clampi(p[i + 4], 0, 255)); i += 4; }
            if (c == 38) v->fg = col; else v->bg = col;
        }
    }
}

static void erase(Vt *v, int x0, int y0, int x1, int y1)   /* inclusive, in reading order */
{
    for (int y = y0; y <= y1; y++) {
        int a = y == y0 ? x0 : 0, b = y == y1 ? x1 : v->cols - 1;
        if (a <= b) clear_cells(v, cell(v, a, y), b - a + 1);
    }
}

static void csi(Vt *v, const char *s, int n, char final)
{
    int priv = n && (s[0] == '?' || s[0] == '>' || s[0] == '=');
    int p[16], np = 0, cur = -1;
    for (int i = priv; i < n; i++) {
        if (s[i] >= '0' && s[i] <= '9') cur = (cur < 0 ? 0 : cur) * 10 + (s[i] - '0');
        else if (s[i] == ';' || s[i] == ':') { if (np < 16) p[np++] = cur < 0 ? 0 : cur; cur = -1; }
    }
    if (cur >= 0 || (n > priv && s[n - 1] == ';')) { if (np < 16) p[np++] = cur < 0 ? 0 : cur; }
    int a = np ? p[0] : 0, a1 = a ? a : 1;
    v->wrap_next = 0;
    if (priv && s[0] == '?') {
        for (int i = 0; i < np; i++) {
            int on = final == 'h';
            if (p[i] == 25) v->cursor_on = on;
            else if (p[i] == 1) v->app_cursor = on;
            else if (p[i] == 7) v->autowrap = on;
            else if (p[i] == 1049 || p[i] == 47 || p[i] == 1047) {
                if (on && v->scr != v->alt) {
                    if (p[i] == 1049) { v->saved_x = v->cx; v->saved_y = v->cy; }
                    v->scr = v->alt; clear_cells(v, v->alt, v->cols * v->rows);
                } else if (!on && v->scr == v->alt) {
                    v->scr = v->main;
                    if (p[i] == 1049) { v->cx = v->saved_x; v->cy = v->saved_y; }
                }
            }
        }
        return;
    }
    if (priv) return;
    switch (final) {
    case 'A': v->cy = clampi(v->cy - a1, v->cy >= v->top ? v->top : 0, v->rows - 1); break;
    case 'B': v->cy = clampi(v->cy + a1, 0, v->cy <= v->bot ? v->bot : v->rows - 1); break;
    case 'C': v->cx = clampi(v->cx + a1, 0, v->cols - 1); break;
    case 'D': v->cx = clampi(v->cx - a1, 0, v->cols - 1); break;
    case 'E': v->cx = 0; v->cy = clampi(v->cy + a1, 0, v->rows - 1); break;
    case 'F': v->cx = 0; v->cy = clampi(v->cy - a1, 0, v->rows - 1); break;
    case 'G': v->cx = clampi(a1 - 1, 0, v->cols - 1); break;
    case 'd': v->cy = clampi(a1 - 1, 0, v->rows - 1); break;
    case 'H': case 'f': v->cy = clampi((np ? (p[0] ? p[0] : 1) : 1) - 1, 0, v->rows - 1); v->cx = clampi((np > 1 ? (p[1] ? p[1] : 1) : 1) - 1, 0, v->cols - 1); break;
    case 'J':
        if (a == 0) erase(v, v->cx, v->cy, v->cols - 1, v->rows - 1);
        else if (a == 1) erase(v, 0, 0, v->cx, v->cy);
        else erase(v, 0, 0, v->cols - 1, v->rows - 1);
        break;
    case 'K':
        if (a == 0) erase(v, v->cx, v->cy, v->cols - 1, v->cy);
        else if (a == 1) erase(v, 0, v->cy, v->cx, v->cy);
        else erase(v, 0, v->cy, v->cols - 1, v->cy);
        break;
    case 'm': sgr(v, p, np); break;
    case 'r': {
        int t = (np && p[0]) ? p[0] - 1 : 0, b = (np > 1 && p[1]) ? p[1] - 1 : v->rows - 1;
        if (t < b && b < v->rows) { v->top = t; v->bot = b; v->cx = 0; v->cy = 0; }
        break;
    }
    case 'S': scroll_up(v, v->top, v->bot, a1); break;
    case 'T': scroll_down(v, v->top, v->bot, a1); break;
    case 'L': if (v->cy >= v->top && v->cy <= v->bot) scroll_down(v, v->cy, v->bot, a1); break;
    case 'M': if (v->cy >= v->top && v->cy <= v->bot) scroll_up(v, v->cy, v->bot, a1); break;
    case '@': { int k = clampi(a1, 0, v->cols - v->cx); memmove(cell(v, v->cx + k, v->cy), cell(v, v->cx, v->cy), sizeof(VtCell) * (size_t)(v->cols - v->cx - k)); clear_cells(v, cell(v, v->cx, v->cy), k); break; }
    case 'P': { int k = clampi(a1, 0, v->cols - v->cx); memmove(cell(v, v->cx, v->cy), cell(v, v->cx + k, v->cy), sizeof(VtCell) * (size_t)(v->cols - v->cx - k)); clear_cells(v, cell(v, v->cols - k, v->cy), k); break; }
    case 'X': clear_cells(v, cell(v, v->cx, v->cy), clampi(a1, 0, v->cols - v->cx)); break;
    case 's': v->saved_x = v->cx; v->saved_y = v->cy; break;
    case 'u': v->cx = v->saved_x; v->cy = v->saved_y; break;
    default: break;   /* device reports, tabs stops...: nothing to show */
    }
}

static void osc(Vt *v, const char *s, int n)
{
    if (n >= 2 && (s[0] == '0' || s[0] == '2') && s[1] == ';') { int k = n - 2 < 255 ? n - 2 : 255; memcpy(v->title, s + 2, (size_t)k); v->title[k] = 0; }
}

enum { S_TEXT, S_ESC, S_CSI, S_OSC, S_OSC_ESC, S_CHARSET };

void vt_feed(Vt *v, const char *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        unsigned char b = (unsigned char)data[i];
        switch (v->state) {
        case S_TEXT:
            if (v->u8_left) {
                if ((b & 0xC0) == 0x80) { v->u8 = (v->u8 << 6) | (b & 0x3F); if (--v->u8_left == 0) put(v, v->u8); continue; }
                v->u8_left = 0; put(v, 0xFFFD);
            }
            if (b == 0x1B) { v->state = S_ESC; v->esc_len = 0; }
            else if (b == '\r') { v->cx = 0; v->wrap_next = 0; }
            else if (b == '\n' || b == 0x0B || b == 0x0C) { linefeed(v); v->wrap_next = 0; }
            else if (b == '\b') { if (v->cx > 0) v->cx--; v->wrap_next = 0; }
            else if (b == '\t') { v->cx = clampi((v->cx / 8 + 1) * 8, 0, v->cols - 1); }
            else if (b == 0x07 || b < 0x20 || b == 0x7F) { }
            else if (b < 0x80) put(v, b);
            else if ((b & 0xE0) == 0xC0) { v->u8 = b & 0x1F; v->u8_left = 1; }
            else if ((b & 0xF0) == 0xE0) { v->u8 = b & 0x0F; v->u8_left = 2; }
            else if ((b & 0xF8) == 0xF0) { v->u8 = b & 0x07; v->u8_left = 3; }
            else put(v, 0xFFFD);
            break;
        case S_ESC:
            if (b == '[') { v->state = S_CSI; v->esc_len = 0; }
            else if (b == ']') { v->state = S_OSC; v->esc_len = 0; }
            else if (b == '(' || b == ')' || b == '*' || b == '+') v->state = S_CHARSET;
            else {
                if (b == 'M') { if (v->cy == v->top) scroll_down(v, v->top, v->bot, 1); else if (v->cy > 0) v->cy--; }
                else if (b == 'D') linefeed(v);
                else if (b == 'E') { v->cx = 0; linefeed(v); }
                else if (b == '7') { v->saved_x = v->cx; v->saved_y = v->cy; }
                else if (b == '8') { v->cx = v->saved_x; v->cy = v->saved_y; }
                else if (b == 'c') { v->fg = v->bg = VT_DEFAULT; v->attr = 0; clear_cells(v, v->scr, v->cols * v->rows); v->cx = v->cy = 0; v->top = 0; v->bot = v->rows - 1; }
                v->state = S_TEXT;
            }
            break;
        case S_CHARSET: v->state = S_TEXT; break;
        case S_CSI:
            if (b >= 0x40 && b <= 0x7E) { csi(v, v->esc, v->esc_len, (char)b); v->state = S_TEXT; }
            else if (v->esc_len < (int)sizeof v->esc - 1) v->esc[v->esc_len++] = (char)b;
            break;
        case S_OSC:
            if (b == 0x07) { osc(v, v->esc, v->esc_len); v->state = S_TEXT; }
            else if (b == 0x1B) v->state = S_OSC_ESC;
            else if (v->esc_len < (int)sizeof v->esc - 1) v->esc[v->esc_len++] = (char)b;
            break;
        case S_OSC_ESC: osc(v, v->esc, v->esc_len); v->state = b == '\\' ? S_TEXT : S_ESC; break;
        }
    }
}

void vt_resize(Vt *v, int cols, int rows)
{
    if (cols < 2) cols = 2;
    if (rows < 2) rows = 2;
    if (cols == v->cols && rows == v->rows) return;
    VtCell *m = malloc(sizeof(VtCell) * (size_t)cols * rows), *a = malloc(sizeof(VtCell) * (size_t)cols * rows);
    int oc = v->cols, orows = v->rows;
    v->cols = cols; v->rows = rows;
    clear_cells(v, m, cols * rows);
    clear_cells(v, a, cols * rows);
    int shift = v->cy >= rows ? v->cy - rows + 1 : 0;   /* keep the cursor's line in view */
    for (int y = 0; y < rows && y + shift < orows; y++)
        for (int x = 0; x < cols && x < oc; x++) { m[y * cols + x] = v->main[(y + shift) * oc + x]; a[y * cols + x] = v->alt[(y + shift) * oc + x]; }
    int on_alt = v->scr == v->alt;
    free(v->main); free(v->alt);
    v->main = m; v->alt = a; v->scr = on_alt ? a : m;
    free(v->sb);
    v->sb = v->max_sb > 0 ? malloc(sizeof(VtCell) * (size_t)cols * v->max_sb) : NULL;
    v->nsb = v->sb_head = 0;
    v->cy -= shift;
    v->cx = clampi(v->cx, 0, cols - 1); v->cy = clampi(v->cy, 0, rows - 1);
    v->top = 0; v->bot = rows - 1;
    v->wrap_next = 0;
}

int vt_cols(const Vt *v) { return v->cols; }
int vt_rows(const Vt *v) { return v->rows; }
const VtCell *vt_row(const Vt *v, int y) { return y >= 0 && y < v->rows ? &v->scr[y * v->cols] : NULL; }
int vt_scrollback(const Vt *v) { return v->nsb; }
const VtCell *vt_scrollback_row(const Vt *v, int i) { return i >= 0 && i < v->nsb ? &v->sb[(size_t)((v->sb_head + i) % v->max_sb) * v->cols] : NULL; }
void vt_cursor(const Vt *v, int *x, int *y, int *vis) { if (x) *x = v->cx; if (y) *y = v->cy; if (vis) *vis = v->cursor_on; }
int vt_alt_screen(const Vt *v) { return v->scr == v->alt; }
const char *vt_title(const Vt *v) { return v->title; }
int vt_app_cursor(const Vt *v) { return v->app_cursor; }

char *vt_row_text(const Vt *v, int y)
{
    const VtCell *r = vt_row(v, y);
    char *s = malloc((size_t)v->cols * 4 + 1);
    size_t k = 0, keep = 0;
    for (int x = 0; r && x < v->cols; x++) {
        uint32_t c = r[x].ch ? r[x].ch : ' ';
        if (c < 0x80) s[k++] = (char)c;
        else if (c < 0x800) { s[k++] = (char)(0xC0 | c >> 6); s[k++] = (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { s[k++] = (char)(0xE0 | c >> 12); s[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); s[k++] = (char)(0x80 | (c & 0x3F)); }
        else { s[k++] = (char)(0xF0 | c >> 18); s[k++] = (char)(0x80 | ((c >> 12) & 0x3F)); s[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); s[k++] = (char)(0x80 | (c & 0x3F)); }
        if (c != ' ') keep = k;
    }
    s[keep] = 0;
    return s;
}

const char *vt_key(int key, int app)
{
    switch (key) {
    case VT_KEY_UP: return app ? "\x1bOA" : "\x1b[A";
    case VT_KEY_DOWN: return app ? "\x1bOB" : "\x1b[B";
    case VT_KEY_RIGHT: return app ? "\x1bOC" : "\x1b[C";
    case VT_KEY_LEFT: return app ? "\x1bOD" : "\x1b[D";
    case VT_KEY_HOME: return app ? "\x1bOH" : "\x1b[H";
    case VT_KEY_END: return app ? "\x1bOF" : "\x1b[F";
    case VT_KEY_PGUP: return "\x1b[5~";
    case VT_KEY_PGDN: return "\x1b[6~";
    case VT_KEY_INSERT: return "\x1b[2~";
    case VT_KEY_DELETE: return "\x1b[3~";
    case VT_KEY_F1: return "\x1bOP"; case VT_KEY_F2: return "\x1bOQ"; case VT_KEY_F3: return "\x1bOR"; case VT_KEY_F4: return "\x1bOS";
    case VT_KEY_F5: return "\x1b[15~"; case VT_KEY_F6: return "\x1b[17~"; case VT_KEY_F7: return "\x1b[18~"; case VT_KEY_F8: return "\x1b[19~";
    case VT_KEY_F9: return "\x1b[20~"; case VT_KEY_F10: return "\x1b[21~"; case VT_KEY_F11: return "\x1b[23~"; case VT_KEY_F12: return "\x1b[24~";
    default: return NULL;
    }
}
