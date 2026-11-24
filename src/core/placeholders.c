/* c3code core: {{name}} placeholders (see placeholders.h). */
#include "core/placeholders.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put(char **b, size_t *l, size_t *c, const char *s, size_t n)
{
    if (*l + n + 1 > *c) { *c = (*l + n + 1) * 2; *b = realloc(*b, *c); }
    memcpy(*b + *l, s, n);
    *l += n;
    (*b)[*l] = 0;
}

char *ph_expand(const char *body, ph_lookup_fn lookup, void *ctx)
{
    char *b = NULL;
    size_t l = 0, c = 0;
    put(&b, &l, &c, "", 0);
    for (const char *p = body ? body : ""; *p; ) {
        if (p[0] != '{' || p[1] != '{') { put(&b, &l, &c, p, 1); p++; continue; }
        const char *e = strstr(p + 2, "}}");
        if (!e) { put(&b, &l, &c, p, strlen(p)); break; }
        char name[40];
        snprintf(name, sizeof name, "%.*s", (int)(e - p - 2), p + 2);
        char *val = lookup ? lookup(name, ctx) : NULL;
        if (val) { put(&b, &l, &c, val, strlen(val)); free(val); }
        else put(&b, &l, &c, p, (size_t)(e + 2 - p));   /* unknown: leave it as written */
        p = e + 2;
    }
    return b;
}
