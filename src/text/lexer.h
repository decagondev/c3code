/* c3code text: syntax lexers for code blocks. Portable C, no platform headers.
 * One table-driven lexer (comments, strings, numbers, keywords, types, calls, keys) configured per language, plus
 * dedicated lexers for diff and HTML/XML. Tokens go to a callback; highlight.c turns them into styled transcript text. */
#ifndef C3_LEXER_H
#define C3_LEXER_H
#include <stddef.h>

typedef enum {
    T_PLAIN, T_KW, T_TYPE, T_STR, T_NUM, T_COMMENT, T_FUNC, T_PRE, T_VAR,
    T_KEY, T_TAG, T_ATTR, T_ADD, T_DEL, T_HUNK, T_LABEL, T_COUNT
} Tok;

/* Zero-length tokens that start a diff row: tint the whole row. */
enum { HL_ROW_PLAIN = 100, HL_ROW_ADD, HL_ROW_DEL };

typedef void (*hl_emit_fn)(const char *s, size_t n, int tok, void *ctx);

/* Tokenize code (tabs already expanded, see below) for the language named by lang[0..ll). Every byte of the code is
 * passed to fn exactly once, in order, "\n" included. */
void hl_lex(const char *lang, size_t ll, const char *code, size_t n, hl_emit_fn fn, void *ctx);

/* The language word of a fence's info string ("js {highlight}" -> 2). */
size_t hl_lang_len(const char *lang, size_t lang_len);

/* Tabs to 4 columns, without carriage returns (a new string; free it). */
char *hl_expand_tabs(const char *s, size_t n, size_t *out_len);

#endif
