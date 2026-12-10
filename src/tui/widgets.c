/* c3code tui: widgets (see widgets.h). */
#include "tui/widgets.h"
#include "core/fuzzy.h"
#include "text/wcwidth.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dupstr0(const char *s) { size_t n = strlen(s); char *r = malloc(n + 1); memcpy(r, s, n + 1); return r; }

int rect_has(Rect r, int x, int y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

/* ---- styled lines ---- */

TLine *tlines_new_line(TLines *ls)
{
    if (ls->n == ls->cap) { ls->cap = ls->cap ? ls->cap * 2 : 64; ls->lines = realloc(ls->lines, (size_t)ls->cap * sizeof *ls->lines); }
    TLine *l = &ls->lines[ls->n++];
    memset(l, 0, sizeof *l);
    return l;
}

void tline_add(TLine *l, const char *text, size_t len, Style st)
{
    if (!len) return;
    if (l->n && !memcmp(&l->spans[l->n - 1].st, &st, sizeof st)) {   /* same style: one span */
        Span *p = &l->spans[l->n - 1];
        size_t o = strlen(p->text);
        p->text = realloc(p->text, o + len + 1);
        memcpy(p->text + o, text, len);
        p->text[o + len] = 0;
        return;
    }
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 4; l->spans = realloc(l->spans, (size_t)l->cap * sizeof *l->spans); }
    Span *sp = &l->spans[l->n++];
    sp->text = malloc(len + 1);
    memcpy(sp->text, text, len);
    sp->text[len] = 0;
    sp->st = st;
}

void tlines_add_text(TLines *ls, const char *text, Style st)
{
    for (const char *p = text ? text : ""; ; ) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        tline_add(tlines_new_line(ls), p, n, st);
        if (!nl) break;
        p = nl + 1;
    }
}

void tlines_clear(TLines *ls)
{
    for (int i = 0; i < ls->n; i++) { for (int k = 0; k < ls->lines[i].n; k++) free(ls->lines[i].spans[k].text); free(ls->lines[i].spans); }
    free(ls->lines);
    memset(ls, 0, sizeof *ls);
}

int tline_width(const TLine *l) { int w = 0; for (int i = 0; i < l->n; i++) w += utf8_columns(l->spans[i].text); return w; }

void tline_draw(Screen *s, int x, int y, int w, const TLine *l, Style base)
{
    int c = 0;
    for (int i = 0; i < l->n && c < w; i++) {
        Style st = l->spans[i].st;
        if (st.bg == VT_DEFAULT) st.bg = base.bg;
        c += screen_text(s, x + c, y, l->spans[i].text, st, w - c);
    }
}

/* ---- frames ---- */

void box_draw(Screen *s, Rect r, const char *title, const Theme *th, int focused)
{
    if (r.w < 2 || r.h < 2) return;
    Style f = focused ? th->frame_focus : th->frame;
    screen_fill(s, r.x + 1, r.y, r.w - 2, 1, 0x2500, f);
    screen_fill(s, r.x + 1, r.y + r.h - 1, r.w - 2, 1, 0x2500, f);
    screen_fill(s, r.x, r.y + 1, 1, r.h - 2, 0x2502, f);
    screen_fill(s, r.x + r.w - 1, r.y + 1, 1, r.h - 2, 0x2502, f);
    screen_fill(s, r.x, r.y, 1, 1, 0x256D, f);
    screen_fill(s, r.x + r.w - 1, r.y, 1, 1, 0x256E, f);
    screen_fill(s, r.x, r.y + r.h - 1, 1, 1, 0x2570, f);
    screen_fill(s, r.x + r.w - 1, r.y + r.h - 1, 1, 1, 0x256F, f);
    if (title && *title && r.w > 6) {
        char t[256];
        snprintf(t, sizeof t, " %s ", title);
        screen_text(s, r.x + 2, r.y, t, focused ? th->title : th->dim, r.w - 4);
    }
}

Rect box_inner(Rect r) { Rect i = { r.x + 1, r.y + 1, r.w - 2, r.h - 2 }; return i; }

/* ---- list ---- */

static void list_keep_visible(ListView *v, int h)
{
    if (v->sel < 0) v->sel = 0;
    if (v->sel >= v->n) v->sel = v->n - 1;
    if (v->sel < v->top) v->top = v->sel;
    if (h > 0 && v->sel >= v->top + h) v->top = v->sel - h + 1;
    if (v->top < 0) v->top = 0;
}

void list_draw(ListView *v, Screen *s, Rect r, const Theme *th, int focused)
{
    list_keep_visible(v, r.h);
    for (int row = 0; row < r.h; row++) {
        int i = v->top + row;
        if (i >= v->n) break;
        const ListItem *it = &v->items[i];
        int sel = i == v->sel;
        Style st = sel ? (focused ? th->sel : th->sel_dim) : it->dim ? th->dim : th->text;
        if (sel) screen_fill(s, r.x, r.y + row, r.w, 1, ' ', st);
        int rw = it->right ? utf8_columns(it->right) : 0, lead = 0;
        if (it->badge) {
            Style b = it->badge == 1 ? th->ok : it->badge == 2 ? th->warn : th->err;
            if (sel) b.bg = st.bg;
            screen_text(s, r.x + 1, r.y + row, "\xE2\x97\x8F", b, 1);
            lead = 2;
        }
        if (rw) {   /* a right-hand text goes first, as ever, but one wider than the row leaves the label its first few columns; the rest of it is cut */
            int avail = r.w - 2 - lead, tw = utf8_columns(it->text), keep = tw < 8 ? tw : 8;
            if (rw > avail - keep - 1) rw = avail - keep - 1;
            if (rw < 0) rw = 0;
        }
        screen_text(s, r.x + 1 + lead, r.y + row, it->text, st, r.w - 2 - lead - (rw ? rw + 1 : 0));
        if (rw) { Style d = sel ? st : th->dim; screen_text(s, r.x + r.w - 1 - rw, r.y + row, it->right, d, rw); }
    }
    if (v->n > r.h && r.h > 1) {   /* a scroll indicator, when there's more than fits */
        int pos = (int)((long)v->top * (r.h - 1) / (v->n - r.h > 0 ? v->n - r.h : 1));
        screen_fill(s, r.x + r.w - 1, r.y + pos, 1, 1, 0x2590, th->frame);
    }
}

int list_key(ListView *v, const TermKey *k, Rect r)
{
    int before = v->sel;
    switch (k->key) {
    case K_UP: v->sel--; break;
    case K_DOWN: v->sel++; break;
    case K_PGUP: v->sel -= r.h > 1 ? r.h - 1 : 1; break;
    case K_PGDN: v->sel += r.h > 1 ? r.h - 1 : 1; break;
    case K_HOME: v->sel = 0; break;
    case K_END: v->sel = v->n - 1; break;
    case K_MOUSE:
        if (!rect_has(r, k->mx, k->my)) return 0;
        if (k->button == MBT_WHEEL_UP) v->sel -= 3;
        else if (k->button == MBT_WHEEL_DOWN) v->sel += 3;
        else if (k->button == MBT_LEFT && !k->release) v->sel = v->top + (k->my - r.y);
        else return 1;
        break;
    default: return 0;
    }
    list_keep_visible(v, r.h);
    (void)before;
    return 1;
}

/* ---- text view ---- */

void textview_draw(TextView *v, Screen *s, Rect r, const Theme *th)
{
    int n = v->lines ? v->lines->n : 0, maxtop = n > r.h ? n - r.h : 0;
    if (v->follow || v->top > maxtop) v->top = maxtop;
    if (v->top < 0) v->top = 0;
    for (int row = 0; row < r.h && v->top + row < n; row++) tline_draw(s, r.x, r.y + row, r.w, &v->lines->lines[v->top + row], th->text);
    if (n > r.h && r.h > 1) {
        int pos = (int)((long)v->top * (r.h - 1) / (maxtop ? maxtop : 1));
        screen_fill(s, r.x + r.w - 1, r.y + pos, 1, 1, 0x2590, th->frame);
    }
}

int textview_key(TextView *v, const TermKey *k, Rect r)
{
    int n = v->lines ? v->lines->n : 0, maxtop = n > r.h ? n - r.h : 0;
    switch (k->key) {
    case K_UP: v->top--; break;
    case K_DOWN: v->top++; break;
    case K_PGUP: v->top -= r.h - 1; break;
    case K_PGDN: v->top += r.h - 1; break;
    case K_HOME: v->top = 0; break;
    case K_END: v->top = maxtop; break;
    case K_MOUSE:
        if (!rect_has(r, k->mx, k->my)) return 0;
        if (k->button == MBT_WHEEL_UP) v->top -= 3; else if (k->button == MBT_WHEEL_DOWN) v->top += 3; else return 1;
        break;
    default: return 0;
    }
    if (v->top < 0) v->top = 0;
    if (v->top > maxtop) v->top = maxtop;
    v->follow = v->top >= maxtop;   /* at the bottom: keep following */
    return 1;
}

/* ---- text input ---- */

static void in_grow(TextInput *in, size_t need) { if (in->len + need + 1 > in->cap) { in->cap = (in->len + need + 1) * 2; in->buf = realloc(in->buf, in->cap); } }
static void in_insert(TextInput *in, const char *t, size_t n)
{
    in_grow(in, n);
    memmove(in->buf + in->cur + n, in->buf + in->cur, in->len - in->cur + 1);
    memcpy(in->buf + in->cur, t, n);
    in->len += n;
    in->cur += n;
}
static size_t prev_char(const TextInput *in, size_t at) { if (!at) return 0; at--; while (at && ((unsigned char)in->buf[at] & 0xC0) == 0x80) at--; return at; }
static size_t next_char(const TextInput *in, size_t at) { if (at >= in->len) return in->len; at++; while (at < in->len && ((unsigned char)in->buf[at] & 0xC0) == 0x80) at++; return at; }
static int is_word(char c) { return c && c != ' ' && c != '\n' && c != '\t'; }
static size_t line_start(const TextInput *in, size_t at) { while (at && in->buf[at - 1] != '\n') at--; return at; }
static size_t line_end(const TextInput *in, size_t at) { while (at < in->len && in->buf[at] != '\n') at++; return at; }

void input_set(TextInput *in, const char *text)
{
    in->len = in->cur = 0;
    in_grow(in, 0);
    in->buf[0] = 0;
    if (text) in_insert(in, text, strlen(text));
}

void input_remember(TextInput *in)
{
    if (in->len) { in->hist = realloc(in->hist, (size_t)(in->nhist + 1) * sizeof *in->hist); in->hist[in->nhist++] = dupstr0(in->buf); }
    in->hpos = in->nhist;
    input_set(in, "");
}

void input_free(TextInput *in) { free(in->buf); for (int i = 0; i < in->nhist; i++) free(in->hist[i]); free(in->hist); memset(in, 0, sizeof *in); }

int input_key(TextInput *in, const TermKey *k)
{
    if (!in->buf) input_set(in, "");
    if (k->key == K_ENTER && (k->mods & KM_ALT)) { in_insert(in, "\n", 1); return 1; }
    if (k->key == K_CHAR && k->mods == KM_CTRL && k->ch == 'j') { in_insert(in, "\n", 1); return 1; }
    if (k->key == K_ENTER) return 2;
    if (k->key == K_PASTE && k->paste) { for (char *p = k->paste; *p; p++) if (*p == '\r') *p = '\n'; in_insert(in, k->paste, strlen(k->paste)); return 1; }
    if (k->key == K_CHAR && !(k->mods & (KM_CTRL | KM_ALT))) { char u[4]; int n = utf8_put(k->ch, u); in_insert(in, u, (size_t)n); return 1; }
    if (k->key == K_CHAR && k->mods == KM_CTRL) {
        switch (k->ch) {
        case 'a': in->cur = line_start(in, in->cur); return 1;
        case 'e': in->cur = line_end(in, in->cur); return 1;
        case 'u': { size_t s = line_start(in, in->cur); memmove(in->buf + s, in->buf + in->cur, in->len - in->cur + 1); in->len -= in->cur - s; in->cur = s; return 1; }
        case 'w': { size_t e = in->cur, s = e; while (s && !is_word(in->buf[s - 1])) s--; while (s && is_word(in->buf[s - 1])) s--;
                    memmove(in->buf + s, in->buf + e, in->len - e + 1); in->len -= e - s; in->cur = s; return 1; }
        default: return 0;
        }
    }
    switch (k->key) {
    case K_BACKSPACE: if (in->cur) { size_t p = prev_char(in, in->cur); memmove(in->buf + p, in->buf + in->cur, in->len - in->cur + 1); in->len -= in->cur - p; in->cur = p; } return 1;
    case K_DELETE: if (in->cur < in->len) { size_t n = next_char(in, in->cur); memmove(in->buf + in->cur, in->buf + n, in->len - n + 1); in->len -= n - in->cur; } return 1;
    case K_LEFT:
        if (k->mods & KM_CTRL) { while (in->cur && !is_word(in->buf[in->cur - 1])) in->cur--; while (in->cur && is_word(in->buf[in->cur - 1])) in->cur--; }
        else in->cur = prev_char(in, in->cur);
        return 1;
    case K_RIGHT:
        if (k->mods & KM_CTRL) { while (in->cur < in->len && !is_word(in->buf[in->cur])) in->cur++; while (in->cur < in->len && is_word(in->buf[in->cur])) in->cur++; }
        else in->cur = next_char(in, in->cur);
        return 1;
    case K_HOME: in->cur = line_start(in, in->cur); return 1;
    case K_END: in->cur = line_end(in, in->cur); return 1;
    case K_UP: case K_DOWN: {
        size_t ls = line_start(in, in->cur);
        int first = ls == 0, last = line_end(in, in->cur) == in->len;
        if (k->key == K_UP && first) {   /* history */
            if (in->hpos > 0) { in->hpos--; input_set(in, in->hist[in->hpos]); }
            return 1;
        }
        if (k->key == K_DOWN && last) {
            if (in->hpos < in->nhist) { in->hpos++; input_set(in, in->hpos < in->nhist ? in->hist[in->hpos] : ""); }
            return 1;
        }
        size_t col = in->cur - ls;   /* same byte column on the line above / below, clamped */
        if (k->key == K_UP) { size_t ps = line_start(in, ls - 1), pe = ls - 1; in->cur = ps + (col < pe - ps ? col : pe - ps); }
        else { size_t ns = line_end(in, in->cur) + 1, ne = line_end(in, ns); in->cur = ns + (col < ne - ns ? col : ne - ns); }
        while (in->cur < in->len && ((unsigned char)in->buf[in->cur] & 0xC0) == 0x80) in->cur++;
        return 1;
    }
    default: return 0;
    }
}

void input_draw(TextInput *in, Screen *s, Rect r, const Theme *th, int focused, const char *placeholder)
{
    if (!in->buf) input_set(in, "");
    if (!in->len && placeholder) screen_text(s, r.x, r.y, placeholder, th->dim, r.w);
    /* wrap into rows of r.w columns, noting where the cursor lands */
    int row = 0, col = 0, crow = 0, ccol = 0;
    int rows_total = 1;
    for (size_t i = 0; i <= in->len; ) {
        if (i == in->cur) { crow = row; ccol = col; }
        if (i == in->len) break;
        if (in->buf[i] == '\n') { row++; col = 0; rows_total++; i++; continue; }
        uint32_t cp;
        int n = utf8_next(in->buf + i, in->len - i, &cp);
        int w = cp_width(cp);
        if (col + w > r.w) { row++; col = 0; rows_total++; }
        col += w;
        i += (size_t)n;
    }
    if (crow < in->top) in->top = crow;
    if (crow >= in->top + r.h) in->top = crow - r.h + 1;
    if (in->top > rows_total - 1) in->top = 0;
    row = 0; col = 0;
    for (size_t i = 0; i < in->len; ) {
        if (in->buf[i] == '\n') { row++; col = 0; i++; continue; }
        uint32_t cp;
        int n = utf8_next(in->buf + i, in->len - i, &cp);
        int w = cp_width(cp);
        if (col + w > r.w) { row++; col = 0; }
        if (row >= in->top && row < in->top + r.h) { char u[8]; memcpy(u, in->buf + i, (size_t)n); u[n] = 0; screen_text(s, r.x + col, r.y + row - in->top, u, th->input, w); }
        col += w;
        i += (size_t)n;
    }
    if (focused) screen_cursor(s, r.x + ccol, r.y + crow - in->top, 1);
}

/* ---- palette ---- */

static void palette_filter(Palette *p)
{
    int sc[256];
    p->list.n = 0;
    for (int i = 0; i < p->nall && p->list.n < 256; i++) {
        int f = p->pin_id && p->all[i].id == p->pin_id ? 1 << 30 : fuzzy_score(p->q.buf ? p->q.buf : "", p->all[i].label);
        if (f < 0) continue;
        int j = p->list.n++;
        while (j > 0 && sc[j - 1] < f) { sc[j] = sc[j - 1]; p->idx[j] = p->idx[j - 1]; j--; }   /* best first, ties in order */
        sc[j] = f;
        p->idx[j] = i;
    }
    for (int i = 0; i < p->list.n; i++) { p->li[i].text = p->all[p->idx[i]].label; p->li[i].right = p->all[p->idx[i]].hint; p->li[i].dim = 0; p->li[i].badge = 0; }
    p->list.items = p->li;
    p->list.sel = 0;
    p->list.top = 0;
}

void palette_set_items(Palette *p, const PalItem *items, int n)   /* new items, the same query */
{
    p->all = items;
    p->nall = n;
    palette_filter(p);
}

void palette_open(Palette *p, const PalItem *items, int n)
{
    input_set(&p->q, "");
    p->pin_id = 0;
    p->all = items;
    p->nall = n;
    p->open = 1;
    p->title = NULL;   /* the caller can say what's being chosen after opening */
    palette_filter(p);
}

int palette_key(Palette *p, const TermKey *k)
{
    if (k->key == K_ESC) { p->open = 0; return -2; }
    if (k->key == K_ENTER) { p->open = 0; return p->list.n ? p->all[p->idx[p->list.sel]].id : -2; }
    if (k->key == K_UP || k->key == K_DOWN || k->key == K_PGUP || k->key == K_PGDN) { Rect r = { 0, 0, 1, 10 }; list_key(&p->list, k, r); return -1; }
    if (input_key(&p->q, k) == 1) palette_filter(p);
    return -1;
}

void palette_draw(Palette *p, Screen *s, const Theme *th)
{
    int W = screen_cols(s), H = screen_rows(s);
    int w = W > 84 ? 72 : W - 6, h = H > 24 ? 16 : H - 4;
    if (w < 20 || h < 6) return;
    Rect r = { (W - w) / 2, H > 24 ? 3 : 1, w, h };
    screen_fill(s, r.x, r.y, r.w, r.h, ' ', th->text);
    box_draw(s, r, p->title ? p->title : "Commands", th, 1);
    Rect in = { r.x + 2, r.y + 1, r.w - 4, 1 };
    screen_text(s, in.x, in.y, "\xE2\x80\xBA ", th->accent, 2);
    in.x += 2; in.w -= 2;
    input_draw(&p->q, s, in, th, 1, "Type to find a command");
    screen_fill(s, r.x + 1, r.y + 2, r.w - 2, 1, 0x2500, th->frame);
    Rect lr = { r.x + 1, r.y + 3, r.w - 2, r.h - 4 };
    if (!p->list.n) screen_text(s, lr.x + 1, lr.y, "Nothing matches.", th->dim, lr.w - 2);
    list_draw(&p->list, s, lr, th, 1);
}

/* ---- modal ---- */

int modal_key(Modal *m, const TermKey *k)
{
    if (k->key == K_ESC) return -2;
    if (k->key == K_LEFT || k->key == K_BACKTAB) { m->sel = (m->sel + m->nb - 1) % m->nb; return -1; }
    if (k->key == K_RIGHT || k->key == K_TAB) { m->sel = (m->sel + 1) % m->nb; return -1; }
    if (k->key == K_ENTER) return m->sel;
    if (k->key == K_CHAR && !k->mods)   /* a button's first letter */
        for (int i = 0; i < m->nb; i++) { uint32_t c = (unsigned char)m->buttons[i][0]; if (c == k->ch || c == k->ch - 32 || c == k->ch + 32) return i; }
    return -1;
}

static int modal_lines(const Modal *m, int w)   /* its body's lines, wrapped at words as they're drawn (a word moved down takes a line) */
{
    int lines = 0;
    for (const char *p = m->body ? m->body : ""; ; ) {   /* its lines, wrapped at words as they're drawn below (a word moved down takes a line) */
        const char *e = p, *brk = NULL;
        int cols = 0;
        while (*e && *e != '\n') {
            uint32_t cp;
            int n = utf8_next(e, 4, &cp);
            if (cols + cp_width(cp) > w - 6) break;
            if (*e == ' ') brk = e;
            cols += cp_width(cp);
            e += n;
        }
        if (*e && *e != '\n' && brk) e = brk;
        lines++;
        if (!*e) break;
        p = e + 1;
    }
    return lines;
}

static Rect modal_rect(const Modal *m, Screen *s)
{
    int W = screen_cols(s), H = screen_rows(s);
    int w = W > 70 ? 60 : W - 4;
    int h = modal_lines(m, w) + 5;
    if (h > H - 2) h = H - 2;
    Rect r = { (W - w) / 2, (H - h) / 2, w, h };
    return r;
}

int modal_field_y(const Modal *m, Screen *s)
{
    Rect r = modal_rect(m, s);
    return r.y + r.h - 3;
}

void modal_draw(Modal *m, Screen *s, const Theme *th)
{
    Rect r = modal_rect(m, s);
    screen_fill(s, r.x, r.y, r.w, r.h, ' ', th->text);
    box_draw(s, r, m->title, th, 1);
    int y = r.y + 2;
    for (const char *p = m->body ? m->body : ""; *p && y < r.y + r.h - 3; ) {   /* the body, wrapped at words */
        const char *e = p;
        int cols = 0;
        const char *brk = NULL;
        while (*e && *e != '\n') {
            uint32_t cp;
            int n = utf8_next(e, 4, &cp);
            if (cols + cp_width(cp) > r.w - 6) break;
            if (*e == ' ') brk = e;
            cols += cp_width(cp);
            e += n;
        }
        if (*e && *e != '\n' && brk) e = brk;
        char line[512];
        size_t L = (size_t)(e - p) < sizeof line - 1 ? (size_t)(e - p) : sizeof line - 1;
        memcpy(line, p, L);
        line[L] = 0;
        screen_text(s, r.x + 3, y++, line, th->text, r.w - 6);
        p = *e ? e + 1 : e;
    }
    int x = r.x + r.w - 3;
    for (int i = m->nb - 1; i >= 0; i--) {   /* buttons, right-aligned */
        char b[64];
        snprintf(b, sizeof b, " %s ", m->buttons[i]);
        int bwid = utf8_columns(b);
        x -= bwid;
        screen_text(s, x, r.y + r.h - 2, b, i == m->sel ? th->sel : th->dim, bwid);
        x -= 2;
    }
}

/* ---- status line ---- */

void status_draw(Screen *s, Rect r, const char *left, const char *hints, const Theme *th)
{
    screen_fill(s, r.x, r.y, r.w, 1, ' ', th->sel_dim);
    int lw = left ? utf8_columns(left) : 0;
    char hb[512];
    snprintf(hb, sizeof hb, "%s", hints ? hints : "");
    int hw = utf8_columns(hb);
    while (hw && lw + hw + 4 > r.w) {   /* too wide: drop hints from the end (list them most useful first) */
        char *cut = strstr(hb, " \xC2\xB7 "), *last = NULL;
        while (cut) { last = cut; cut = strstr(cut + 1, " \xC2\xB7 "); }
        if (last) *last = 0; else hb[0] = 0;
        hw = utf8_columns(hb);
    }
    hints = hb;
    Style st = th->sel_dim;
    screen_text(s, r.x + 1, r.y, left ? left : "", st, r.w - hw - 3);
    if (hw) { Style d = th->dim; d.bg = st.bg; screen_text(s, r.x + r.w - hw - 1, r.y, hints, d, hw); }
}
