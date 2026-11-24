/*
 * highlight.c - a small table-driven syntax highlighter for transcript code blocks.
 *
 * One generic lexer (comments, strings, numbers, keywords, types, function calls,
 * object keys) configured per language, plus dedicated lexers for diff and
 * HTML/XML. Blocks are padded to a rectangle so the background reads as a panel.
 */
#include "ui.h"
#include "text/lexer.h"   /* the tokens; this file lays them out in the transcript */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define NBSP "\xC2\xA0"


#define BG_ADD RGB(30, 52, 37)
#define BG_DEL RGB(64, 32, 36)

static Style tok_style(Tok t)
{
    Style s = ST_CODEBLK;
    if (g_colors.high_contrast) return s;   /* high contrast: the system's text colour, not syntax hues */
    switch (t) {
    case T_KW:      s.fg = RGB(198, 120, 221); break;
    case T_TYPE:    s.fg = RGB(86, 182, 194); break;
    case T_STR:     s.fg = RGB(152, 195, 121); break;
    case T_NUM:     s.fg = RGB(209, 154, 102); break;
    case T_COMMENT: s.fg = RGB(108, 114, 126); s.italic = TRUE; break;
    case T_FUNC:    s.fg = RGB(97, 175, 239); break;
    case T_PRE:     s.fg = RGB(224, 108, 117); break;
    case T_VAR:     s.fg = RGB(229, 192, 123); break;
    case T_KEY:     s.fg = RGB(224, 108, 117); break;
    case T_TAG:     s.fg = RGB(224, 108, 117); break;
    case T_ATTR:    s.fg = RGB(209, 154, 102); break;
    case T_ADD:     s.fg = RGB(160, 220, 160); s.bg = BG_ADD; break;
    case T_DEL:     s.fg = RGB(240, 160, 165); s.bg = BG_DEL; break;
    case T_HUNK:    s.fg = RGB(86, 182, 194); break;
    case T_LABEL:   s.fg = C_DIM; break;
    default:        s.fg = RGB(204, 208, 214); break;
    }
    return s;
}

/* ---------- block layout ----------
 * Each code line is its own paragraph: a lead space, the tokens, then spaces up
 * to B.width columns, all on the block background, so the block reads as a
 * rectangle. Lines longer than the block are hard-wrapped with a 2-column
 * continuation indent, so the right edge never breaks.
 */

static struct {
    int indent, width, col;   /* col: columns written on this line, lead included */
    BOOL need_lead;
    COLORREF line_bg;         /* CLR_NONE = block default */
} B;

/* East Asian wide and emoji code points take two columns in a mono font. */
static int cp_cols(unsigned cp)
{
    if (cp < 0x1100) return 1;
    if ((cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0xA4CF) || (cp >= 0xAC00 && cp <= 0xD7A3) ||
        (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE4F) || (cp >= 0xFF00 && cp <= 0xFF60) ||
        (cp >= 0xFFE0 && cp <= 0xFFE6) || (cp >= 0x1F300 && cp <= 0x1FAFF) || (cp >= 0x20000 && cp <= 0x3FFFD))
        return 2;
    return 1;
}

static unsigned utf8_next(const char *s, size_t n, size_t *i)
{
    unsigned char c = (unsigned char)s[*i];
    unsigned cp;
    int extra;
    if (c < 0x80) { (*i)++; return c; }
    if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
    else { (*i)++; return 0xFFFD; }
    (*i)++;
    while (extra-- > 0 && *i < n && ((unsigned char)s[*i] & 0xC0) == 0x80) cp = (cp << 6) | ((unsigned char)s[(*i)++] & 0x3F);
    return cp;
}

static Style line_style(Tok t)
{
    Style st = tok_style(t);
    if (B.line_bg != CLR_NONE && st.bg == ST_CODEBLK.bg) st.bg = B.line_bg;
    return st;
}

static void lead(void)
{
    if (!B.need_lead) return;
    Style s = line_style(T_PLAIN);
    out(NBSP, &s);
    B.col = 1;
    B.need_lead = FALSE;
}

/* Padding uses no-break spaces: RichEdit leaves a line of ordinary spaces unshaded,
 * which shows as a gap in the block. Same width in a monospace font, and never wraps. */
static void pad_to_width(void)
{
    char pad[2 * 128];
    lead();
    int n = B.width - B.col;
    Style s = line_style(T_PLAIN);
    while (n > 0) {
        int k = n > 128 ? 128 : n;
        for (int i = 0; i < k; i++) { pad[2 * i] = (char)0xC2; pad[2 * i + 1] = (char)0xA0; }
        out_n(pad, 2 * k, &s);
        n -= k;
    }
}

static void line_start_ex(int after)
{
    out_para(B.indent, 0, after);
    B.col = 0;
    B.need_lead = TRUE;
}

static void line_start(void)
{
    line_start_ex(0);
    B.line_bg = CLR_NONE;
}

static void line_end(void)
{
    pad_to_width();
    out("\n", &ST_CODEBLK);
}

static void wrap_line(void)
{
    COLORREF bg = B.line_bg;
    line_end();
    line_start();
    B.line_bg = bg;   /* a wrapped diff line keeps its tint */
    lead();
    Style cs = line_style(T_PLAIN);
    out(NBSP NBSP, &cs);
    B.col += 2;
}

/* Emit a token. Newlines end the line. Overlong lines wrap at the last space
 * when there is one nearby, move a short token to the next line whole, and only
 * split mid-word as a last resort. */
static void emit(const char *s, size_t n, Tok t)
{
    Style st = line_style(t);
    size_t i = 0, seg = 0;
    int pend = 0;
    while (i < n) {
        if (s[i] == '\n') {
            if (i > seg) { lead(); out_n(s + seg, i - seg, &st); B.col += pend; }
            line_end();
            line_start();
            st = line_style(t);
            i++;
            seg = i;
            pend = 0;
            continue;
        }
        size_t k = i;
        int w = cp_cols(utf8_next(s, n, &k));
        int used = (B.need_lead ? 1 : B.col) + pend;
        if (used + w > B.width - 1 && used > 3) {
            /* 1: break after the last space in the unwritten part, if close to the edge */
            size_t sp = i;
            int tail = 0;
            while (sp > seg && s[sp - 1] != ' ' && tail < 20) { sp--; if (((unsigned char)s[sp] & 0xC0) != 0x80) tail++; }
            if (sp > seg && s[sp - 1] == ' ' && tail < 20) {
                lead();
                out_n(s + seg, sp - seg, &st);
                for (size_t q = seg; q < sp; ) B.col += cp_cols(utf8_next(s, n, &q));
                wrap_line();
                seg = sp;
                pend = 0;
                for (size_t q = seg; q < i; ) pend += cp_cols(utf8_next(s, n, &q));
            } else if (seg == 0 && pend < 16 && B.col > 4 && !B.need_lead && s[0] != ' ') {
                /* 2: a short token that started near the edge moves down whole */
                wrap_line();
            } else {
                /* 3: hard split */
                if (i > seg) { lead(); out_n(s + seg, i - seg, &st); B.col += pend; }
                wrap_line();
                seg = i;
                pend = 0;
            }
            continue;   /* re-check this character on the new line */
        }
        pend += w;
        i = k;
    }
    if (n > seg) { lead(); out_n(s + seg, n - seg, &st); B.col += pend; }
}

/* ---------- entry point ---------- */

static void on_token(const char *s, size_t n, int tok, void *ctx)   /* from the lexer */
{
    (void)ctx;
    if (tok >= HL_ROW_PLAIN) { B.line_bg = tok == HL_ROW_ADD ? BG_ADD : tok == HL_ROW_DEL ? BG_DEL : CLR_NONE; return; }
    emit(s, n, (Tok)tok);
}

void render_code_block(const char *lang, size_t lang_len, const char *code, size_t len, int indent)
{
    size_t n;
    char *s = hl_expand_tabs(code, len, &n);
    while (n && s[n - 1] == '\n') n--;   /* drop trailing blank lines */
    s[n] = 0;

    size_t ll = hl_lang_len(lang, lang_len);   /* the language: first word of the info string */

    /* Full available width, minus a safety margin so RichEdit never wraps the padding. */
    /* measure a long run: a single glyph's integer pixel width rounds badly (~10% narrow) */
    static const char zeros[] = "0000000000000000000000000000000000000000000000000000000000000000"
                                "000000000000000000000000000000000000";   /* 100 */
    int run = out_probe_twips(zeros, 100, &ST_CODEBLK);   /* as RichEdit lays it out */
    if (run <= 0) run = measure_twips(zeros, 100, &ST_CODEBLK);
    int zero = run / 100;
    int avail = out_width_twips() - indent;
    int cols = zero > 0 ? avail / zero : 80;
    B.width = cols - 3;
    if (B.width < 20) B.width = 20;
    if (B.width > 400) B.width = 400;
    B.indent = indent;

    long span_start = out_pos();

    /* label line doubles as top padding */
    out_para(indent, TW(30), 0);
    B.col = 0;
    B.need_lead = TRUE;
    B.line_bg = CLR_NONE;
    if (ll) {
        char label[40];
        size_t k = ll < 32 ? ll : 32;
        for (size_t i = 0; i < k; i++) label[i] = (char)tolower((unsigned char)lang[i]);
        emit(label, k, T_LABEL);
    }
    line_end();

    line_start();
    hl_lex(lang, ll, s, n, on_token, NULL);   /* text/lexer */
    line_end();

    /* bottom padding line carries the space after the block */
    line_start_ex(TW(70));
    B.line_bg = CLR_NONE;
    line_end();
    out_mark_code(code, len, span_start, out_pos());
    free(s);
}
