/* c3code: work/convo_search.c. Search inside a conversation (roadmap 124). */
#include "work/convo_search.h"
#include <stdlib.h>
#include <string.h>

static unsigned cs_fold(unsigned cp)   /* lower case, where it keeps the length in UTF-8 */
{
    if (cp >= 'A' && cp <= 'Z') return cp + 32;
    if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return cp + 0x20;                                   /* Latin-1 */
    if ((cp >= 0x100 && cp <= 0x137) || (cp >= 0x14A && cp <= 0x177)) return cp | 1;                 /* Latin Extended-A: pairs */
    if ((cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17E)) return (cp & 1) ? cp + 1 : cp;
    if (cp == 0x178) return 0xFF;
    if (cp >= 0x391 && cp <= 0x3A9 && cp != 0x3A2) return cp + 0x20;                                /* Greek */
    if (cp >= 0x410 && cp <= 0x42F) return cp + 0x20;                                                /* Cyrillic */
    if (cp >= 0x400 && cp <= 0x40F) return cp + 0x50;
    return cp;
}

static char *cs_lower(const char *s)   /* a folded copy, byte for byte as long */
{
    size_t n = strlen(s);
    unsigned char *o = malloc(n + 1);
    if (!o) return NULL;
    memcpy(o, s, n + 1);
    for (size_t i = 0; i < n; i++) {
        if (o[i] < 0x80) { if (o[i] >= 'A' && o[i] <= 'Z') o[i] += 32; continue; }
        if ((o[i] & 0xE0) == 0xC0 && i + 1 < n && (o[i + 1] & 0xC0) == 0x80) {
            unsigned cp = ((o[i] & 0x1Fu) << 6) | (o[i + 1] & 0x3Fu), f = cs_fold(cp);
            if (f != cp && f >= 0x80 && f < 0x800) { o[i] = (unsigned char)(0xC0 | (f >> 6)); o[i + 1] = (unsigned char)(0x80 | (f & 0x3F)); }
            i++;
        }
    }
    return (char *)o;
}

int convo_find(const char *text, const char *q, size_t *first)
{
    if (!text || !q || !*q) return 0;
    char *t = cs_lower(text), *ql = cs_lower(q);
    int hits = 0;
    if (t && ql) {
        size_t qn = strlen(ql);
        for (char *h = strstr(t, ql); h; h = strstr(h + qn, ql)) { if (!hits && first) *first = (size_t)(h - t); hits++; }
    }
    free(t);
    free(ql);
    return hits;
}

void convo_snippet(const char *text, size_t at, char *out, size_t cap)
{
    if (!out || !cap) return;
    out[0] = 0;
    if (!text) return;
    size_t n = strlen(text), from = at > n ? n : at;
    for (int k = 0; k < 40 && from > 0; k++) { from--; while (from > 0 && ((unsigned char)text[from] & 0xC0) == 0x80) from--; }   /* 40 characters back */
    size_t o = 0;
    if (from > 0 && cap > 4) { memcpy(out, "\xE2\x80\xA6", 3); o = 3; }
    size_t i = from;
    for (int k = 0; k < 110 && i < n; k++) {   /* 110 characters, whole */
        size_t len = 1;
        while (i + len < n && ((unsigned char)text[i + len] & 0xC0) == 0x80) len++;
        if (o + len + 1 > cap) break;
        if (len == 1 && (text[i] == '\n' || text[i] == '\r' || text[i] == '\t')) out[o++] = ' ';
        else { memcpy(out + o, text + i, len); o += len; }
        i += len;
    }
    out[o] = 0;
}
