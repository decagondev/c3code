/* c3code core: fuzzy matching for palettes: does every character of the query appear in order? and how well? Portable C. */
#ifndef C3_FUZZY_H
#define C3_FUZZY_H
/* -1: no match; otherwise higher is better (consecutive characters, word starts and an early start count). ASCII
 * letters match whatever their case; an empty query matches everything (0). */
int fuzzy_score(const char *query, const char *text);
#endif
