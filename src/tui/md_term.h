/* c3code tui: Markdown to styled lines for a terminal, wrapped to a width: headings, emphasis, inline code, links, lists
 * (hanging indents), quotes, tables, rules, and code blocks coloured by text/lexer. Portable C (md4c). */
#ifndef C3_TUI_MD_TERM_H
#define C3_TUI_MD_TERM_H
#include "tui/widgets.h"
void md_term(const char *md, size_t len, int width, const Theme *th, TLines *out);   /* appends to out */
#endif
