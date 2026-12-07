/* c3code: work/convo_search.h. Search inside a conversation (roadmap 124; the desktop's sidebar search before): a
 * query found in a text with case folded (ASCII, Latin, Greek and Cyrillic letters), how many times, and a snippet
 * around the first. Portable: the desktop and c3code-server use it. */
#ifndef C3_CONVO_SEARCH_H
#define C3_CONVO_SEARCH_H

#include <stddef.h>

/* How many times q is in text (not overlapping), case folded; *first: the byte offset of the first. 0 when q is empty. */
int convo_find(const char *text, const char *q, size_t *first);

/* The snippet around the byte offset at: from 40 characters before it ("…" first when that isn't the start), 110
 * characters, on one line (line breaks and tabs as spaces). Into out (cap bytes: 600 holds any). */
void convo_snippet(const char *text, size_t at, char *out, size_t cap);

#endif
