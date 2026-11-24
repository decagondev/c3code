/*
 * markdown.c - renders CommonMark + GitHub extensions into the RichEdit transcript.
 *
 * md4c parses and calls back with enter/leave block, enter/leave span and text.
 * Text is routed to one of three sinks: the transcript directly, a code-block
 * buffer (handed to the highlighter on leave), or the current table cell
 * (tables are laid out with measured tab stops when the whole table is known).
 */
#include "ui.h"
#include "md4c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 16
#define MAX_COLS  31          /* RichEdit allows 32 tab stops */
#define LIST_STEP TW(180)     /* indent per list level */
#define HANG      TW(150)     /* marker column width */
#define QUOTE_STEP TW(200)

typedef struct { char *text; size_t len; Style st; } Run;
typedef struct { Run *runs; int n, cap; } Cell;
typedef struct { Cell *cells; int n, cap; BOOL head; } Row;

typedef struct {
    /* inline state */
    int bold, italic, strike, code, link, img, under, heading;
    /* block state */
    int quote, list_depth;
    struct { BOOL ordered; unsigned num; } lists[MAX_DEPTH];
    BOOL line_open;      /* something written on the current paragraph */
    BOOL li_fresh;       /* list marker written; the first block joins its line */
    int pending;         /* extra space owed before the next block (after lists, code, tables) */
    int base;            /* indent of the whole message */
    /* code block sink */
    BOOL in_code;
    char lang[48];
    size_t lang_len;
    char *cbuf;
    size_t clen, ccap;
    /* table sink */
    BOOL in_table, in_head, in_th;
    Row *rows;
    int nrows, rcap;
    MD_ALIGN align[MAX_COLS];
} MdState;

static MdState M;

/* ---------- helpers ---------- */

static int cur_indent(void)
{
    int ind = M.base + M.quote * QUOTE_STEP;
    if (M.list_depth > 0) ind += (M.list_depth - 1) * LIST_STEP + HANG;
    return ind;
}

static Style cur_style(void)
{
    Style s = ST_BODY;
    if (M.heading) {
        s.bold = TRUE;
        s.fg = C_HEADING;
        s.size = M.heading == 1 ? 150 : M.heading == 2 ? 130 : M.heading == 3 ? 115 : 105;
    }
    if (M.quote) { s.fg = RGB(170, 175, 185); s.italic = TRUE; }
    if (M.in_th) s.bold = TRUE;
    if (M.bold) s.bold = TRUE;
    if (M.italic) s.italic = TRUE;
    if (M.strike) { s.strike = TRUE; s.fg = C_DIM; }
    if (M.under) s.underline = TRUE;
    if (M.link) { s.fg = C_USER; s.underline = TRUE; }
    if (M.img) { s.fg = C_DIM; s.italic = TRUE; }
    if (M.code) {
        Style c = ST_CODE;
        c.size = s.size > 105 ? s.size - 10 : ST_CODE.size;
        c.bold = s.bold;
        return c;
    }
    return s;
}

static void end_line(void)
{
    if (M.line_open) { out("\n", &ST_BODY); M.line_open = FALSE; }
}

static int take_pending(int before)
{
    int b = M.pending > before ? M.pending : before;
    M.pending = 0;
    return b;
}

static void open_para(int before, int after)
{
    end_line();
    out_para(cur_indent(), take_pending(before), after);
}

static void cell_add(const char *t, size_t n, const Style *st)
{
    if (!M.nrows) return;
    Row *r = &M.rows[M.nrows - 1];
    if (!r->n) return;
    Cell *c = &r->cells[r->n - 1];
    if (c->n == c->cap) { c->cap = c->cap ? c->cap * 2 : 4; c->runs = realloc(c->runs, c->cap * sizeof(Run)); }
    Run *run = &c->runs[c->n++];
    run->text = malloc(n + 1);
    memcpy(run->text, t, n);
    run->text[n] = 0;
    run->len = n;
    run->st = *st;
}

/* Route text to whichever sink is active. */
static void sink(const char *t, size_t n)
{
    if (!n) return;
    if (M.in_code) {
        if (M.clen + n + 1 > M.ccap) { M.ccap = (M.clen + n + 1) * 2; M.cbuf = realloc(M.cbuf, M.ccap); }
        memcpy(M.cbuf + M.clen, t, n);
        M.clen += n;
        return;
    }
    Style st = cur_style();
    if (M.code && !M.link && path_linkable(t, n)) st.link = TRUE;   /* `src/app.js:42` -> opens the file */
    if (M.in_table) { cell_add(t, n, &st); return; }
    M.li_fresh = FALSE;
    out_n(t, n, &st);
    M.line_open = TRUE;
}

static void sink_str(const char *t) { sink(t, strlen(t)); }

static void utf8_encode(unsigned cp, char *out)
{
    if (cp < 0x80) { out[0] = (char)cp; out[1] = 0; }
    else if (cp < 0x800) { out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3F)); out[2] = 0; }
    else if (cp < 0x10000) { out[0] = (char)(0xE0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[2] = (char)(0x80 | (cp & 0x3F)); out[3] = 0; }
    else { out[0] = (char)(0xF0 | (cp >> 18)); out[1] = (char)(0x80 | ((cp >> 12) & 0x3F)); out[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[3] = (char)(0x80 | (cp & 0x3F)); out[4] = 0; }
}

static void sink_entity(const char *t, size_t n)
{
    static const struct { const char *name, *val; } ents[] = {
        { "&amp;", "&" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&apos;", "'" },
        { "&nbsp;", "\xC2\xA0" }, { "&mdash;", "\xE2\x80\x94" }, { "&ndash;", "\xE2\x80\x93" },
        { "&hellip;", "\xE2\x80\xA6" }, { "&copy;", "\xC2\xA9" }, { "&rarr;", "\xE2\x86\x92" },
    };
    char buf[8];
    if (n > 3 && t[1] == '#') {
        unsigned cp = (t[2] == 'x' || t[2] == 'X') ? (unsigned)strtoul(t + 3, NULL, 16) : (unsigned)strtoul(t + 2, NULL, 10);
        if (cp && cp < 0x110000) { utf8_encode(cp, buf); sink_str(buf); return; }
    }
    for (size_t i = 0; i < sizeof ents / sizeof ents[0]; i++)
        if (strlen(ents[i].name) == n && !memcmp(ents[i].name, t, n)) { sink_str(ents[i].val); return; }
    sink(t, n);
}

/* ---------- tables ---------- */

static int cell_width(const Cell *c)
{
    int w = 0;
    for (int i = 0; i < c->n; i++) w += measure_twips(c->runs[i].text, c->runs[i].len, &c->runs[i].st);
    return w;
}

static void cell_emit(const Cell *c)
{
    for (int i = 0; i < c->n; i++) out_n(c->runs[i].text, c->runs[i].len, &c->runs[i].st);
}

static void table_free(void)
{
    for (int r = 0; r < M.nrows; r++) {
        for (int c = 0; c < M.rows[r].n; c++) {
            for (int k = 0; k < M.rows[r].cells[c].n; k++) free(M.rows[r].cells[c].runs[k].text);
            free(M.rows[r].cells[c].runs);
        }
        free(M.rows[r].cells);
    }
    free(M.rows);
    M.rows = NULL;
    M.nrows = M.rcap = 0;
}

static void table_render(void)
{
    int ncols = 0;
    for (int r = 0; r < M.nrows; r++) if (M.rows[r].n > ncols) ncols = M.rows[r].n;
    if (ncols == 0) return;
    if (ncols > MAX_COLS) ncols = MAX_COLS;

    int widths[MAX_COLS] = { 0 }, total = 0, gap = TW(260);   /* generous: measurement is approximate */
    for (int r = 0; r < M.nrows; r++)
        for (int c = 0; c < M.rows[r].n && c < ncols; c++) {
            int w = cell_width(&M.rows[r].cells[c]);
            if (w > widths[c]) widths[c] = w;
        }
    for (int c = 0; c < ncols; c++) { widths[c] += gap; total += widths[c]; }

    int indent = cur_indent();
    int avail = out_width_twips() - indent;
    end_line();

    if (total <= avail) {
        int tabs[MAX_COLS], pos = indent;
        for (int c = 0; c < ncols - 1; c++) {
            pos += widths[c];
            tabs[c] = pos;
        }
        for (int r = 0; r < M.nrows; r++) {
            Row *row = &M.rows[r];
            out_para_ex(indent, 0, r == 0 ? take_pending(TW(60)) : TW(20), TW(20), ncols - 1, tabs);
            for (int c = 0; c < ncols; c++) {
                if (c < row->n) cell_emit(&row->cells[c]);
                if (c < ncols - 1) out("\t", &ST_BODY);
            }
            out("\n", &ST_BODY);
            if (row->head || (r == 0 && M.nrows > 1)) {   /* rule under the header */
                Style rule = ST_DIM_MONO;
                rule.fg = C_RULE;
                int dash = measure_twips("\xE2\x94\x80", 3, &rule);
                int count = dash > 0 ? (total - gap / 2) / dash : 40;
                if (count > 400) count = 400;
                char *line = malloc(count * 3 + 2);
                for (int k = 0; k < count; k++) memcpy(line + k * 3, "\xE2\x94\x80", 3);
                line[count * 3] = 0;
                out_para(indent, 0, TW(20));
                out(line, &rule);
                out("\n", &rule);
                free(line);
            }
        }
    } else {
        /* too wide: one card per body row, "Header: value" lines */
        Row *head = M.nrows ? &M.rows[0] : NULL;
        for (int r = 1; r < M.nrows; r++) {
            Row *row = &M.rows[r];
            for (int c = 0; c < row->n && c < ncols; c++) {
                out_para(indent, c == 0 ? take_pending(TW(60)) : 0, TW(10));
                if (head && c < head->n) {
                    for (int k = 0; k < head->cells[c].n; k++) {
                        Style hs = head->cells[c].runs[k].st;
                        hs.fg = C_DIM;
                        out_n(head->cells[c].runs[k].text, head->cells[c].runs[k].len, &hs);
                    }
                    out(":  ", &ST_INFO);
                }
                cell_emit(&row->cells[c]);
                out("\n", &ST_BODY);
            }
            M.pending = TW(60);
        }
    }
}

/* ---------- md4c callbacks ---------- */

static int enter_block(MD_BLOCKTYPE type, void *detail, void *ud)
{
    (void)ud;
    if (M.in_table && type != MD_BLOCK_THEAD && type != MD_BLOCK_TBODY && type != MD_BLOCK_TR &&
        type != MD_BLOCK_TH && type != MD_BLOCK_TD)
        return 0;   /* nothing else lives inside a GFM table */

    switch (type) {
    case MD_BLOCK_DOC:
        break;
    case MD_BLOCK_P:
        if (M.li_fresh) { M.li_fresh = FALSE; break; }   /* joins the list marker's line */
        open_para(0, M.list_depth ? TW(30) : TW(70));
        if (M.quote) {
            Style bar = ST_BODY;
            bar.fg = C_ACCENT;
            out("\xE2\x96\x8E ", &bar);   /* left one-quarter block */
        }
        break;
    case MD_BLOCK_H:
        M.li_fresh = FALSE;
        M.heading = (int)((MD_BLOCK_H_DETAIL *)detail)->level;
        open_para(M.heading <= 2 ? TW(150) : TW(110), TW(50));
        break;
    case MD_BLOCK_QUOTE:
        end_line();
        M.quote++;
        M.li_fresh = FALSE;
        break;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
        end_line();
        M.li_fresh = FALSE;
        if (M.list_depth < MAX_DEPTH) {
            M.lists[M.list_depth].ordered = (type == MD_BLOCK_OL);
            M.lists[M.list_depth].num = type == MD_BLOCK_OL ? ((MD_BLOCK_OL_DETAIL *)detail)->start : 0;
        }
        M.list_depth++;
        break;
    case MD_BLOCK_LI: {
        MD_BLOCK_LI_DETAIL *li = detail;
        end_line();
        int d = M.list_depth > MAX_DEPTH ? MAX_DEPTH : M.list_depth;
        int start = M.base + M.quote * QUOTE_STEP + (d - 1) * LIST_STEP;
        int tab = start + HANG;
        out_para_ex(start, HANG, take_pending(0), TW(30), 1, &tab);
        char marker[32];
        Style ms = ST_BODY;
        ms.fg = C_DIM;
        if (li->is_task) {
            BOOL done = (li->task_mark == 'x' || li->task_mark == 'X');
            strcpy(marker, done ? "\xE2\x98\x91" : "\xE2\x98\x90");   /* ballot box (with check) */
            if (done) ms.fg = C_TOOL;
        } else if (d > 0 && M.lists[d - 1].ordered) {
            snprintf(marker, sizeof marker, "%u.", M.lists[d - 1].num++);
        } else {
            strcpy(marker, d % 2 ? "\xE2\x80\xA2" : "\xE2\x97\xA6");   /* bullet / white bullet */
        }
        out(marker, &ms);
        out("\t", &ST_BODY);
        M.line_open = TRUE;
        M.li_fresh = TRUE;
        break;
    }
    case MD_BLOCK_HR: {
        open_para(TW(80), TW(80));
        Style rule = ST_DIM_MONO;
        rule.fg = C_RULE;
        int dash = measure_twips("\xE2\x94\x80", 3, &rule);
        int count = dash > 0 ? (out_width_twips() - cur_indent()) / dash - 2 : 60;
        if (count < 10) count = 10;
        if (count > 300) count = 300;
        char *line = malloc(count * 3 + 1);
        for (int k = 0; k < count; k++) memcpy(line + k * 3, "\xE2\x94\x80", 3);
        line[count * 3] = 0;
        out(line, &rule);
        free(line);
        M.line_open = TRUE;
        end_line();
        break;
    }
    case MD_BLOCK_CODE: {
        MD_BLOCK_CODE_DETAIL *cd = detail;
        end_line();
        M.li_fresh = FALSE;
        M.in_code = TRUE;
        M.clen = 0;
        M.lang_len = cd->lang.size < sizeof M.lang ? cd->lang.size : sizeof M.lang - 1;
        if (M.lang_len) memcpy(M.lang, cd->lang.text, M.lang_len);
        M.lang[M.lang_len] = 0;
        break;
    }
    case MD_BLOCK_HTML:
        end_line();
        M.in_code = TRUE;
        M.clen = 0;
        strcpy(M.lang, "html");
        M.lang_len = 4;
        break;
    case MD_BLOCK_TABLE:
        end_line();
        M.li_fresh = FALSE;
        M.in_table = TRUE;
        memset(M.align, 0, sizeof M.align);
        break;
    case MD_BLOCK_THEAD: M.in_head = TRUE; break;
    case MD_BLOCK_TBODY: M.in_head = FALSE; break;
    case MD_BLOCK_TR:
        if (M.nrows == M.rcap) { M.rcap = M.rcap ? M.rcap * 2 : 8; M.rows = realloc(M.rows, M.rcap * sizeof(Row)); }
        memset(&M.rows[M.nrows], 0, sizeof(Row));
        M.rows[M.nrows].head = M.in_head;
        M.nrows++;
        break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD: {
        if (!M.nrows) break;
        Row *r = &M.rows[M.nrows - 1];
        if (r->n == r->cap) { r->cap = r->cap ? r->cap * 2 : 8; r->cells = realloc(r->cells, r->cap * sizeof(Cell)); }
        memset(&r->cells[r->n], 0, sizeof(Cell));
        if (r->n < MAX_COLS && M.nrows == 1) M.align[r->n] = ((MD_BLOCK_TD_DETAIL *)detail)->align;
        r->n++;
        M.in_th = (type == MD_BLOCK_TH);
        break;
    }
    }
    return 0;
}

static int leave_block(MD_BLOCKTYPE type, void *detail, void *ud)
{
    (void)detail; (void)ud;
    switch (type) {
    case MD_BLOCK_P:
        if (!M.in_table) end_line();
        break;
    case MD_BLOCK_H:
        end_line();
        M.heading = 0;
        break;
    case MD_BLOCK_QUOTE:
        end_line();
        if (M.quote) M.quote--;
        M.pending = TW(60);
        break;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
        end_line();
        if (M.list_depth) M.list_depth--;
        if (!M.list_depth) M.pending = TW(60);
        break;
    case MD_BLOCK_LI:
        end_line();
        M.li_fresh = FALSE;
        break;
    case MD_BLOCK_CODE:
    case MD_BLOCK_HTML: {
        M.in_code = FALSE;
        int indent = cur_indent();
        M.pending = 0;
        render_code_block(M.lang, M.lang_len, M.cbuf ? M.cbuf : "", M.clen, indent);
        M.line_open = FALSE;
        break;
    }
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
        M.in_th = FALSE;
        break;
    case MD_BLOCK_TABLE:
        M.in_table = FALSE;
        table_render();
        table_free();
        M.line_open = FALSE;
        M.pending = TW(70);
        break;
    default:
        break;
    }
    return 0;
}

static int enter_span(MD_SPANTYPE type, void *detail, void *ud)
{
    (void)detail; (void)ud;
    switch (type) {
    case MD_SPAN_EM: M.italic++; break;
    case MD_SPAN_STRONG: M.bold++; break;
    case MD_SPAN_CODE: M.code++; break;
    case MD_SPAN_DEL: M.strike++; break;
    case MD_SPAN_U: M.under++; break;
    case MD_SPAN_A: M.link++; break;
    case MD_SPAN_IMG: M.img++; sink_str("[image: "); break;
    case MD_SPAN_LATEXMATH:
    case MD_SPAN_LATEXMATH_DISPLAY: M.code++; break;
    default: break;
    }
    return 0;
}

static int leave_span(MD_SPANTYPE type, void *detail, void *ud)
{
    (void)detail; (void)ud;
    switch (type) {
    case MD_SPAN_EM: M.italic--; break;
    case MD_SPAN_STRONG: M.bold--; break;
    case MD_SPAN_CODE: M.code--; break;
    case MD_SPAN_DEL: M.strike--; break;
    case MD_SPAN_U: M.under--; break;
    case MD_SPAN_A: M.link--; break;
    case MD_SPAN_IMG: sink_str("]"); M.img--; break;
    case MD_SPAN_LATEXMATH:
    case MD_SPAN_LATEXMATH_DISPLAY: M.code--; break;
    default: break;
    }
    return 0;
}

static int on_text(MD_TEXTTYPE type, const MD_CHAR *t, MD_SIZE n, void *ud)
{
    (void)ud;
    switch (type) {
    case MD_TEXT_NULLCHAR: sink_str("\xEF\xBF\xBD"); break;
    case MD_TEXT_BR:       if (M.in_code) sink("\n", 1); else sink_str(M.in_table ? " " : "\v"); break;
    case MD_TEXT_SOFTBR:   if (M.in_code) sink("\n", 1); else sink(" ", 1); break;
    case MD_TEXT_ENTITY:   if (M.in_code) sink(t, n); else sink_entity(t, n); break;
    case MD_TEXT_HTML:
        if (!M.in_code && (n == 4 || n == 5 || n == 6) && !_strnicmp(t, "<br", 3)) sink_str(M.in_table ? " " : "\v");
        else sink(t, n);
        break;
    default:               sink(t, n); break;
    }
    return 0;
}

/* Render one chunk of a longer Markdown text: spacing owed by the previous chunk's last block
 * (after a list, quote or table) comes in as pending_in, and what this chunk owes goes out, so
 * rendering a text in blank-line-separated chunks lays out exactly like rendering it whole. */
int render_markdown_chunk(const char *text, int base_indent, int pending_in)
{
    MD_PARSER p;
    memset(&p, 0, sizeof p);
    p.flags = MD_DIALECT_GITHUB;   /* tables, strikethrough, task lists, autolinks */
    p.enter_block = enter_block;
    p.leave_block = leave_block;
    p.enter_span = enter_span;
    p.leave_span = leave_span;
    p.text = on_text;

    char *cbuf = M.cbuf;
    size_t ccap = M.ccap;
    memset(&M, 0, sizeof M);
    M.cbuf = cbuf;
    M.ccap = ccap;
    M.base = base_indent;
    M.pending = pending_in;

    if (md_parse(text, (MD_SIZE)strlen(text), &p, NULL) != 0) {
        /* parser gave up: show the raw text rather than nothing */
        out_para(base_indent, 0, TW(30));
        out(text, &ST_BODY);
        out("\n", &ST_BODY);
        return 0;
    }
    end_line();
    if (M.in_table) { table_render(); table_free(); }
    return M.pending;
}

void render_markdown(const char *text, int base_indent) { render_markdown_chunk(text, base_indent, 0); }
