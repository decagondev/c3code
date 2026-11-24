/* c3code text: Markdown to HTML (md4c's parser), safe to share: raw HTML is escaped, links only http(s)/mailto/relative,
 * code blocks coloured by text/lexer as <span class="kw">... Portable C. */
#ifndef C3_MD_HTML_H
#define C3_MD_HTML_H
#include <stddef.h>

char *md_to_html(const char *md, size_t len);   /* a new string (free it), or NULL */
char *html_escape(const char *s);               /* &, <, >, " escaped (a new string) */

#endif
