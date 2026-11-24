/* c3code text: how many terminal columns a character takes (0, 1 or 2), and UTF-8 decoding. Portable C. */
#ifndef C3_WCWIDTH_H
#define C3_WCWIDTH_H
#include <stdint.h>
#include <stddef.h>
int cp_width(uint32_t cp);                                  /* combining marks 0; East Asian wide and emoji 2; else 1 */
int utf8_next(const char *s, size_t n, uint32_t *cp);       /* bytes used (1 for an invalid byte: U+FFFD); 0 at the end */
int utf8_put(uint32_t cp, char *out);                       /* bytes written (1-4) */
int utf8_columns(const char *s);                            /* the columns a string takes */
#endif
