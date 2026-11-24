/* c3code core: {{name}} placeholders. Portable C, no platform headers. */
#ifndef C3_PLACEHOLDERS_H
#define C3_PLACEHOLDERS_H

/* Returns the value for a name (a new string the caller frees), or NULL to leave "{{name}}" as written. */
typedef char *(*ph_lookup_fn)(const char *name, void *ctx);

/* body with every {{name}} replaced through lookup (a new string; free it). */
char *ph_expand(const char *body, ph_lookup_fn lookup, void *ctx);

#endif
