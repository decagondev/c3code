/* c3code tui: Markdown to terminal lines (see md_term.h). */
#include "tui/md_term.h"
#include "text/lexer.h"
#include "text/wcwidth.h"
#include "md4c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char *text; Style st; } Run;
typedef struct { int ordered, num, tight; } ListCtx;
typedef struct {
    TLines *out; int width; const Theme *th;
    Run *runs; int nruns, cruns;
    int bold, italic, code, link, strike, heading;
    ListCtx lists[8]; int nlists, item_first;
    int quote, in_code, blank_before;
    char lang[32]; char *cbuf; size_t clen, ccap;
    char **cells; int ncells, ccells; int *cell_row; int row, in_table;
} Md;

static Style cur_style(Md *m)
{
    Style st = m->heading ? m->th->heading : m->quote ? m->th->quote : m->th->text;
    if (m->bold) st.attr |= VT_BOLD;
    if (m->italic) st.attr |= VT_ITALIC;
    if (m->link) st = m->th->link;
    if (m->code) { st.fg = m->th->accent.fg; st.bg = m->th->code.bg; }
    return st;
}

static void add_run(Md *m, const char *t, size_t n, Style st)
{
    if (m->nruns == m->cruns) { m->cruns = m->cruns ? m->cruns * 2 : 32; m->runs = realloc(m->runs, (size_t)m->cruns * sizeof *m->runs); }
    Run *r = &m->runs[m->nruns++];
    r->text = malloc(n + 1);
    memcpy(r->text, t, n);
    r->text[n] = 0;
    r->st = st;
}

static void blank_line(Md *m) { if (m->out->n && m->out->lines[m->out->n - 1].n) tlines_new_line(m->out); }

static void prefix(Md *m, TLine *l, int first)   /* quote bars, list indents; the bullet on an item's first line */
{
    for (int q = 0; q < m->quote; q++) tline_add(l, "\xE2\x94\x82 ", 4, m->th->dim);
    for (int i = 0; i < m->nlists; i++) {
        int last = i == m->nlists - 1;
        if (last && first && m->item_first) {
            char b[16];
            if (m->lists[i].ordered) snprintf(b, sizeof b, "%d. ", m->lists[i].num);
            else snprintf(b, sizeof b, "%s ", i % 2 ? "\xE2\x97\xA6" : "\xE2\x80\xA2");
            int w = utf8_columns(b), want = m->lists[i].ordered ? 3 : 2;   /* "1. first"; item 10 and on take a column more */
            tline_add(l, b, strlen(b), m->th->accent);
            for (; w < want; w++) tline_add(l, " ", 1, m->th->text);
        } else tline_add(l, m->lists[i].ordered ? "   " : "  ", m->lists[i].ordered ? 3 : 2, m->th->text);
    }
}

static int prefix_width(Md *m) { int w = m->quote * 2; for (int i = 0; i < m->nlists; i++) w += m->lists[i].ordered ? 3 : 2; return w; }

static void flush_runs(Md *m)   /* the paragraph so far, wrapped at words */
{
    if (!m->nruns) return;
    int avail = m->width - prefix_width(m);
    if (avail < 8) avail = 8;
    TLine *l = tlines_new_line(m->out);
    prefix(m, l, 1);
    m->item_first = 0;
    int col = 0, pending = 0;
    Style pst = m->th->text;
    for (int r = 0; r < m->nruns; r++) {
        const char *p = m->runs[r].text;
        Style st = m->runs[r].st;
        if (!strcmp(p, "\n")) { l = tlines_new_line(m->out); prefix(m, l, 0); col = 0; pending = 0; continue; }   /* a hard break */
        while (*p) {
            if (*p == ' ') { if (col) { pending = 1; pst = st; } p++; continue; }
            const char *e = p;
            while (*e && *e != ' ') e++;
            size_t n = (size_t)(e - p);
            char word[1024];
            if (n >= sizeof word) n = sizeof word - 1;
            memcpy(word, p, n);
            word[n] = 0;
            int w = utf8_columns(word);
            if (col && col + pending + w > avail) { l = tlines_new_line(m->out); prefix(m, l, 0); col = 0; pending = 0; }
            if (pending) { tline_add(l, " ", 1, pst); col++; pending = 0; }
            if (w <= avail - col) { tline_add(l, word, n, st); col += w; }
            else {   /* longer than a line: split it */
                for (const char *q = word; *q; ) {
                    uint32_t cp;
                    int k = utf8_next(q, 4, &cp);
                    int cw = cp_width(cp);
                    if (col + cw > avail) { l = tlines_new_line(m->out); prefix(m, l, 0); col = 0; }
                    tline_add(l, q, (size_t)k, st);
                    col += cw;
                    q += k;
                }
            }
            p = e;
        }
    }
    for (int r = 0; r < m->nruns; r++) free(m->runs[r].text);
    m->nruns = 0;
}

static void on_tok(const char *s, size_t n, int tok, void *ctx)
{
    void **c = ctx;
    Md *m = c[0];
    TLine *l = c[1];
    if (tok >= HL_ROW_PLAIN) return;
    Style st = m->th->code;
    if (tok > 0 && tok < 24 && m->th->tok[tok] != VT_DEFAULT) st.fg = m->th->tok[tok];
    tline_add(l, s, n, st);
}

static void flush_code(Md *m)   /* each line coloured by the lexer, on the code background, the full width */
{
    size_t at = 0;
    if (m->clen && m->cbuf[m->clen - 1] == '\n') m->clen--;
    while (at <= m->clen) {
        size_t e = at;
        while (e < m->clen && m->cbuf[e] != '\n') e++;
        TLine *l = tlines_new_line(m->out);
        prefix(m, l, 0);
        tline_add(l, " ", 1, m->th->code);
        if (e > at) {
            void *ctx[2] = { m, l };
            if (m->lang[0]) hl_lex(m->lang, strlen(m->lang), m->cbuf + at, e - at, on_tok, ctx);
            else tline_add(l, m->cbuf + at, e - at, m->th->code);
        }
        int w = tline_width(l);
        while (w < m->width) { tline_add(l, " ", 1, m->th->code); w++; }
        at = e + 1;
        if (e >= m->clen) break;
    }
    m->clen = 0;
}

static void flush_table(Md *m)   /* columns as wide as their widest cell (within the width) */
{
    int ncol = 0, rows = m->row;
    for (int i = 0; i < m->ncells; i++) { int c = 0; for (int j = 0; j < i; j++) if (m->cell_row[j] == m->cell_row[i]) c++; if (c + 1 > ncol) ncol = c + 1; }
    if (!ncol) return;
    int *wid = calloc((size_t)ncol, sizeof *wid);
    for (int i = 0, c = 0, prev = -1; i < m->ncells; i++) {
        c = m->cell_row[i] == prev ? c + 1 : 0;
        prev = m->cell_row[i];
        int w = utf8_columns(m->cells[i]);
        if (w > wid[c]) wid[c] = w;
    }
    int total = 0;
    for (int c = 0; c < ncol; c++) total += wid[c] + 3;
    while (total > m->width && total > ncol * 6) {   /* too wide: trim the widest column */
        int big = 0;
        for (int c = 1; c < ncol; c++) if (wid[c] > wid[big]) big = c;
        wid[big]--;
        total--;
    }
    for (int r = 0; r < rows; r++) {
        TLine *l = tlines_new_line(m->out);
        prefix(m, l, 0);
        int c = 0;
        for (int i = 0; i < m->ncells; i++) {
            if (m->cell_row[i] != r) continue;
            if (c) tline_add(l, " \xE2\x94\x82 ", 5, m->th->frame);
            char cell[512];
            snprintf(cell, sizeof cell, "%s", m->cells[i]);
            int w = utf8_columns(cell);
            Style st = r == 0 ? m->th->heading : m->th->text;
            if (w > wid[c]) {   /* cut to the column */
                char *q = cell; int cw = 0;
                uint32_t cp;
                for (int k; *q && (k = utf8_next(q, 4, &cp)) > 0 && cw + cp_width(cp) <= wid[c] - 1; q += k) cw += cp_width(cp);
                strcpy(q, "\xE2\x80\xA6");
                w = cw + 1;
            }
            tline_add(l, cell, strlen(cell), st);
            for (; w < wid[c]; w++) tline_add(l, " ", 1, st);
            c++;
        }
        if (r == 0) {   /* under the header */
            TLine *u = tlines_new_line(m->out);
            prefix(m, u, 0);
            for (int k = 0; k < ncol; k++) {
                if (k) tline_add(u, "\xE2\x94\x80\xE2\x94\xBC\xE2\x94\x80", 9, m->th->frame);
                for (int x = 0; x < wid[k]; x++) tline_add(u, "\xE2\x94\x80", 3, m->th->frame);
            }
        }
    }
    free(wid);
    for (int i = 0; i < m->ncells; i++) free(m->cells[i]);
    m->ncells = 0;
    m->row = 0;
}

static int enter_block(MD_BLOCKTYPE t, void *d, void *ud)
{
    Md *m = ud;
    switch (t) {
    case MD_BLOCK_UL: case MD_BLOCK_OL:
        flush_runs(m);
        if (!m->nlists) blank_line(m);
        if (m->nlists < 8) {
            ListCtx *c = &m->lists[m->nlists++];
            c->ordered = t == MD_BLOCK_OL;
            c->num = t == MD_BLOCK_OL ? (int)((MD_BLOCK_OL_DETAIL *)d)->start : 0;
            c->tight = t == MD_BLOCK_OL ? ((MD_BLOCK_OL_DETAIL *)d)->is_tight : ((MD_BLOCK_UL_DETAIL *)d)->is_tight;
        }
        break;
    case MD_BLOCK_LI: {
        flush_runs(m);
        m->item_first = 1;
        MD_BLOCK_LI_DETAIL *li = d;
        if (li->is_task) add_run(m, li->task_mark == ' ' ? "\xE2\x98\x90 " : "\xE2\x98\x91 ", 4, m->th->accent);
        break;
    }
    case MD_BLOCK_H: flush_runs(m); blank_line(m); m->heading = (int)((MD_BLOCK_H_DETAIL *)d)->level; break;
    case MD_BLOCK_P: if (!m->nlists) { flush_runs(m); blank_line(m); } break;
    case MD_BLOCK_QUOTE: flush_runs(m); blank_line(m); m->quote++; break;
    case MD_BLOCK_CODE: {
        flush_runs(m);
        blank_line(m);
        MD_BLOCK_CODE_DETAIL *c = d;
        size_t L = c->lang.text ? c->lang.size : 0;
        if (L >= sizeof m->lang) L = sizeof m->lang - 1;
        if (L) memcpy(m->lang, c->lang.text, L);
        m->lang[L] = 0;
        m->in_code = 1;
        m->clen = 0;
        break;
    }
    case MD_BLOCK_HR: {
        flush_runs(m);
        TLine *l = tlines_new_line(m->out);
        for (int i = 0; i < m->width; i++) tline_add(l, "\xE2\x94\x80", 3, m->th->frame);
        break;
    }
    case MD_BLOCK_TABLE: flush_runs(m); blank_line(m); m->in_table = 1; m->row = 0; break;
    case MD_BLOCK_TH: case MD_BLOCK_TD: m->nruns = 0; break;
    default: break;
    }
    return 0;
}

static int leave_block(MD_BLOCKTYPE t, void *d, void *ud)
{
    (void)d;
    Md *m = ud;
    switch (t) {
    case MD_BLOCK_P: flush_runs(m); break;
    case MD_BLOCK_H: flush_runs(m); m->heading = 0; break;
    case MD_BLOCK_LI: flush_runs(m); if (m->nlists && m->lists[m->nlists - 1].ordered) m->lists[m->nlists - 1].num++; break;
    case MD_BLOCK_UL: case MD_BLOCK_OL: flush_runs(m); if (m->nlists) m->nlists--; break;
    case MD_BLOCK_QUOTE: flush_runs(m); if (m->quote) m->quote--; break;
    case MD_BLOCK_CODE: flush_code(m); m->in_code = 0; break;
    case MD_BLOCK_TH: case MD_BLOCK_TD: {   /* a cell: its text, plain */
        size_t L = 0;
        for (int r = 0; r < m->nruns; r++) L += strlen(m->runs[r].text);
        char *c = malloc(L + 1);
        c[0] = 0;
        for (int r = 0; r < m->nruns; r++) { strcat(c, m->runs[r].text); free(m->runs[r].text); }
        m->nruns = 0;
        if (m->ncells == m->ccells) { m->ccells = m->ccells ? m->ccells * 2 : 16; m->cells = realloc(m->cells, (size_t)m->ccells * sizeof *m->cells); m->cell_row = realloc(m->cell_row, (size_t)m->ccells * sizeof *m->cell_row); }
        m->cells[m->ncells] = c;
        m->cell_row[m->ncells++] = m->row;
        break;
    }
    case MD_BLOCK_TR: m->row++; break;
    case MD_BLOCK_TABLE: flush_table(m); m->in_table = 0; break;
    default: break;
    }
    return 0;
}

static int enter_span(MD_SPANTYPE t, void *d, void *ud)
{
    (void)d;
    Md *m = ud;
    if (t == MD_SPAN_STRONG) m->bold++; else if (t == MD_SPAN_EM) m->italic++; else if (t == MD_SPAN_CODE) m->code++;
    else if (t == MD_SPAN_A) m->link++; else if (t == MD_SPAN_DEL) m->strike++;
    return 0;
}
static int leave_span(MD_SPANTYPE t, void *d, void *ud)
{
    (void)d;
    Md *m = ud;
    if (t == MD_SPAN_STRONG) m->bold--; else if (t == MD_SPAN_EM) m->italic--; else if (t == MD_SPAN_CODE) m->code--;
    else if (t == MD_SPAN_A) m->link--; else if (t == MD_SPAN_DEL) m->strike--;
    return 0;
}

static int text(MD_TEXTTYPE t, const MD_CHAR *s, MD_SIZE n, void *ud)
{
    Md *m = ud;
    if (m->in_code) {
        if (m->clen + n + 1 > m->ccap) { m->ccap = (m->clen + n + 1) * 2; m->cbuf = realloc(m->cbuf, m->ccap); }
        memcpy(m->cbuf + m->clen, s, n);
        m->clen += n;
        return 0;
    }
    if (t == MD_TEXT_BR) { add_run(m, "\n", 1, m->th->text); return 0; }
    if (t == MD_TEXT_SOFTBR) { add_run(m, " ", 1, cur_style(m)); return 0; }
    add_run(m, s, n, cur_style(m));
    return 0;
}

void md_term(const char *md, size_t len, int width, const Theme *th, TLines *out)
{
    Md m;
    memset(&m, 0, sizeof m);
    m.out = out;
    m.width = width < 10 ? 10 : width;
    m.th = th;
    MD_PARSER p;
    memset(&p, 0, sizeof p);
    p.flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_PERMISSIVEURLAUTOLINKS | MD_FLAG_NOHTML;
    p.enter_block = enter_block;
    p.leave_block = leave_block;
    p.enter_span = enter_span;
    p.leave_span = leave_span;
    p.text = text;
    md_parse(md ? md : "", (MD_SIZE)(md ? len : 0), &p, &m);
    flush_runs(&m);
    for (int i = 0; i < m.nruns; i++) free(m.runs[i].text);
    free(m.runs);
    free(m.cbuf);
    for (int i = 0; i < m.ncells; i++) free(m.cells[i]);
    free(m.cells);
    free(m.cell_row);
}
