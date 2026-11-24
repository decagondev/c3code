/* c3code text: Markdown to HTML (see md_html.h). */
#include "text/md_html.h"
#include "text/lexer.h"
#include "md4c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct { char *b; size_t len, cap; char *code; size_t clen, ccap; int in_code; char lang[32]; int in_table_head; } Out;

static void put(Out *o, const char *s, size_t n)
{
    if (o->len + n + 1 > o->cap) { o->cap = (o->len + n + 1) * 2; o->b = realloc(o->b, o->cap); }
    memcpy(o->b + o->len, s, n);
    o->len += n;
    o->b[o->len] = 0;
}
static void puts0(Out *o, const char *s) { put(o, s, strlen(s)); }
static void put_esc(Out *o, const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        switch (s[i]) {
        case '&': puts0(o, "&amp;"); break;
        case '<': puts0(o, "&lt;"); break;
        case '>': puts0(o, "&gt;"); break;
        case '"': puts0(o, "&quot;"); break;
        default: put(o, s + i, 1);
        }
    }
}

char *html_escape(const char *s)
{
    Out o = { 0 };
    puts0(&o, "");
    if (s) put_esc(&o, s, strlen(s));
    return o.b;
}

static int safe_url(const char *u, size_t n)   /* http(s), mailto, or relative: never javascript: and friends */
{
    size_t i = 0;
    while (i < n && isspace((unsigned char)u[i])) i++;
    size_t c = i;
    while (c < n && (isalnum((unsigned char)u[c]) || u[c] == '+' || u[c] == '-' || u[c] == '.')) c++;
    if (c < n && u[c] == ':') {   /* it has a scheme */
        size_t L = c - i;
        return (L == 4 && !strncmp(u + i, "http", 4)) || (L == 5 && !strncmp(u + i, "https", 5)) || (L == 6 && !strncmp(u + i, "mailto", 6));
    }
    return 1;
}

static void attr(Out *o, const MD_ATTRIBUTE *a) { if (a && a->text) put_esc(o, a->text, a->size); }

static const char *tok_class(int t)
{
    switch (t) {
    case T_KW: return "kw"; case T_TYPE: return "ty"; case T_STR: return "st"; case T_NUM: return "nu"; case T_COMMENT: return "co";
    case T_FUNC: return "fn"; case T_PRE: case T_KEY: case T_TAG: return "tg"; case T_VAR: return "va"; case T_ATTR: return "at";
    case T_ADD: return "ad"; case T_DEL: return "de"; case T_HUNK: return "hu"; default: return NULL;
    }
}
static void on_tok(const char *s, size_t n, int tok, void *ctx)
{
    Out *o = ctx;
    if (tok >= HL_ROW_PLAIN) return;
    const char *cl = tok_class(tok);
    if (cl) { puts0(o, "<span class=\""); puts0(o, cl); puts0(o, "\">"); }
    put_esc(o, s, n);
    if (cl) puts0(o, "</span>");
}

static int enter_block(MD_BLOCKTYPE type, void *detail, void *ud)
{
    Out *o = ud;
    char tag[64];
    switch (type) {
    case MD_BLOCK_DOC: break;
    case MD_BLOCK_QUOTE: puts0(o, "<blockquote>\n"); break;
    case MD_BLOCK_UL: puts0(o, "<ul>\n"); break;
    case MD_BLOCK_OL: snprintf(tag, sizeof tag, "<ol start=\"%u\">\n", ((MD_BLOCK_OL_DETAIL *)detail)->start); puts0(o, tag); break;
    case MD_BLOCK_LI: {
        MD_BLOCK_LI_DETAIL *d = detail;
        puts0(o, "<li>");
        if (d->is_task) puts0(o, d->task_mark == ' ' ? "<input type=\"checkbox\" disabled> " : "<input type=\"checkbox\" checked disabled> ");
        break;
    }
    case MD_BLOCK_HR: puts0(o, "<hr>\n"); break;
    case MD_BLOCK_H: snprintf(tag, sizeof tag, "<h%u>", ((MD_BLOCK_H_DETAIL *)detail)->level); puts0(o, tag); break;
    case MD_BLOCK_CODE: {
        MD_BLOCK_CODE_DETAIL *d = detail;
        o->in_code = 1;
        o->clen = 0;
        size_t L = d->lang.text ? d->lang.size : 0;
        if (L >= sizeof o->lang) L = sizeof o->lang - 1;
        if (L) memcpy(o->lang, d->lang.text, L);
        o->lang[L] = 0;
        break;
    }
    case MD_BLOCK_HTML: puts0(o, "<pre class=\"raw\">"); break;   /* shown, never run */
    case MD_BLOCK_P: puts0(o, "<p>"); break;
    case MD_BLOCK_TABLE: puts0(o, "<table>\n"); break;
    case MD_BLOCK_THEAD: puts0(o, "<thead>\n"); o->in_table_head = 1; break;
    case MD_BLOCK_TBODY: puts0(o, "<tbody>\n"); break;
    case MD_BLOCK_TR: puts0(o, "<tr>"); break;
    case MD_BLOCK_TH: puts0(o, "<th>"); break;
    case MD_BLOCK_TD: puts0(o, "<td>"); break;
    }
    return 0;
}

static int leave_block(MD_BLOCKTYPE type, void *detail, void *ud)
{
    Out *o = ud;
    char tag[16];
    switch (type) {
    case MD_BLOCK_DOC: break;
    case MD_BLOCK_QUOTE: puts0(o, "</blockquote>\n"); break;
    case MD_BLOCK_UL: puts0(o, "</ul>\n"); break;
    case MD_BLOCK_OL: puts0(o, "</ol>\n"); break;
    case MD_BLOCK_LI: puts0(o, "</li>\n"); break;
    case MD_BLOCK_HR: break;
    case MD_BLOCK_H: snprintf(tag, sizeof tag, "</h%u>\n", ((MD_BLOCK_H_DETAIL *)detail)->level); puts0(o, tag); break;
    case MD_BLOCK_CODE: {   /* the whole block at once, through the lexer */
        puts0(o, "<pre><code");
        if (o->lang[0]) { puts0(o, " class=\"language-"); put_esc(o, o->lang, strlen(o->lang)); puts0(o, "\""); }
        puts0(o, ">");
        if (o->lang[0] && o->clen) hl_lex(o->lang, strlen(o->lang), o->code, o->clen, on_tok, o);
        else if (o->clen) put_esc(o, o->code, o->clen);
        puts0(o, "</code></pre>\n");
        o->in_code = 0;
        break;
    }
    case MD_BLOCK_HTML: puts0(o, "</pre>\n"); break;
    case MD_BLOCK_P: puts0(o, "</p>\n"); break;
    case MD_BLOCK_TABLE: puts0(o, "</table>\n"); break;
    case MD_BLOCK_THEAD: puts0(o, "</thead>\n"); o->in_table_head = 0; break;
    case MD_BLOCK_TBODY: puts0(o, "</tbody>\n"); break;
    case MD_BLOCK_TR: puts0(o, "</tr>\n"); break;
    case MD_BLOCK_TH: puts0(o, "</th>"); break;
    case MD_BLOCK_TD: puts0(o, "</td>"); break;
    }
    return 0;
}

static int enter_span(MD_SPANTYPE type, void *detail, void *ud)
{
    Out *o = ud;
    switch (type) {
    case MD_SPAN_EM: puts0(o, "<em>"); break;
    case MD_SPAN_STRONG: puts0(o, "<strong>"); break;
    case MD_SPAN_CODE: puts0(o, "<code>"); break;
    case MD_SPAN_DEL: puts0(o, "<del>"); break;
    case MD_SPAN_U: puts0(o, "<u>"); break;
    case MD_SPAN_A: {
        MD_SPAN_A_DETAIL *d = detail;
        if (d->href.text && safe_url(d->href.text, d->href.size)) { puts0(o, "<a href=\""); attr(o, &d->href); puts0(o, "\" rel=\"noopener noreferrer\">"); }
        else puts0(o, "<a>");   /* an unsafe link: its text only */
        break;
    }
    case MD_SPAN_IMG: {
        MD_SPAN_IMG_DETAIL *d = detail;
        if (d->src.text && safe_url(d->src.text, d->src.size)) { puts0(o, "<img src=\""); attr(o, &d->src); puts0(o, "\" alt=\""); }
        else puts0(o, "<span class=\"img\" title=\"");
        break;
    }
    default: break;
    }
    return 0;
}

static int leave_span(MD_SPANTYPE type, void *detail, void *ud)
{
    Out *o = ud;
    switch (type) {
    case MD_SPAN_EM: puts0(o, "</em>"); break;
    case MD_SPAN_STRONG: puts0(o, "</strong>"); break;
    case MD_SPAN_CODE: puts0(o, "</code>"); break;
    case MD_SPAN_DEL: puts0(o, "</del>"); break;
    case MD_SPAN_U: puts0(o, "</u>"); break;
    case MD_SPAN_A: puts0(o, "</a>"); break;
    case MD_SPAN_IMG: {
        MD_SPAN_IMG_DETAIL *d = detail;
        puts0(o, d->src.text && safe_url(d->src.text, d->src.size) ? "\">" : "\"></span>");
        break;
    }
    default: break;
    }
    return 0;
}

static int text(MD_TEXTTYPE type, const MD_CHAR *s, MD_SIZE n, void *ud)
{
    Out *o = ud;
    if (o->in_code) {   /* kept for the lexer */
        if (o->clen + n + 1 > o->ccap) { o->ccap = (o->clen + n + 1) * 2; o->code = realloc(o->code, o->ccap); }
        memcpy(o->code + o->clen, s, n);
        o->clen += n;
        return 0;
    }
    switch (type) {
    case MD_TEXT_BR: puts0(o, "<br>\n"); break;
    case MD_TEXT_SOFTBR: puts0(o, "\n"); break;
    case MD_TEXT_NULLCHAR: puts0(o, "\xEF\xBF\xBD"); break;
    case MD_TEXT_ENTITY: put_esc(o, s, n); break;   /* shown as written: harmless */
    default: put_esc(o, s, n); break;               /* HTML included: escaped */
    }
    return 0;
}

char *md_to_html(const char *md, size_t len)
{
    Out o = { 0 };
    puts0(&o, "");
    MD_PARSER p;
    memset(&p, 0, sizeof p);
    p.abi_version = 0;
    p.flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_PERMISSIVEURLAUTOLINKS | MD_FLAG_NOHTML;
    p.enter_block = enter_block;
    p.leave_block = leave_block;
    p.enter_span = enter_span;
    p.leave_span = leave_span;
    p.text = text;
    if (md_parse(md ? md : "", (MD_SIZE)(md ? len : 0), &p, &o) != 0) { free(o.b); free(o.code); return NULL; }
    free(o.code);
    return o.b;
}
