/* c3code work: when an MCP server asks you (roadmap 38). See mcp_ask.h. */
#include "work/mcp_ask.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static const char *str(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }
static void cp(char *d, size_t cap, const char *s) { snprintf(d, cap, "%s", s ? s : ""); }

static void field_from(MaField *x, const char *name, const cJSON *p)
{
    memset(x, 0, sizeof *x);
    x->min_len = x->max_len = -1;
    cp(x->name, sizeof x->name, name);
    cp(x->title, sizeof x->title, str(p, "title") ? str(p, "title") : name);
    cp(x->desc, sizeof x->desc, str(p, "description"));
    cp(x->format, sizeof x->format, str(p, "format"));
    const char *t = str(p, "type");
    const cJSON *en = cJSON_GetObjectItemCaseSensitive(p, "enum"), *one = cJSON_GetObjectItemCaseSensitive(p, "oneOf");
    if ((!t || !strcmp(t, "string")) && (cJSON_IsArray(en) || cJSON_IsArray(one))) {   /* a choice: enum (with enumNames), or oneOf const/title */
        x->type = MA_CHOICE;
        const cJSON *v, *names = cJSON_GetObjectItemCaseSensitive(p, "enumNames");
        if (cJSON_IsArray(en)) {
            int i = 0;
            cJSON_ArrayForEach(v, en) {
                if (!cJSON_IsString(v) || x->nopts >= MA_MAX_OPTS) { i++; continue; }
                cp(x->opt[x->nopts], sizeof x->opt[0], v->valuestring);
                const cJSON *nm = cJSON_GetArrayItem(names, i);
                cp(x->opt_label[x->nopts], sizeof x->opt_label[0], cJSON_IsString(nm) ? nm->valuestring : v->valuestring);
                x->nopts++;
                i++;
            }
        } else cJSON_ArrayForEach(v, one) {
            const char *c = str(v, "const");
            if (!c || x->nopts >= MA_MAX_OPTS) continue;
            cp(x->opt[x->nopts], sizeof x->opt[0], c);
            cp(x->opt_label[x->nopts], sizeof x->opt_label[0], str(v, "title") ? str(v, "title") : c);
            x->nopts++;
        }
    } else if (t && !strcmp(t, "string")) x->type = MA_TEXT;
    else if (t && !strcmp(t, "number")) x->type = MA_NUMBER;
    else if (t && !strcmp(t, "integer")) x->type = MA_INTEGER;
    else if (t && !strcmp(t, "boolean")) x->type = MA_BOOL;
    else x->type = MA_UNSUPPORTED;   /* arrays, objects: not a form c3code draws */
    const cJSON *mn = cJSON_GetObjectItemCaseSensitive(p, "minimum"), *mx = cJSON_GetObjectItemCaseSensitive(p, "maximum");
    if (cJSON_IsNumber(mn)) { x->has_min = 1; x->min = mn->valuedouble; }
    if (cJSON_IsNumber(mx)) { x->has_max = 1; x->max = mx->valuedouble; }
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(p, "minLength"), *b = cJSON_GetObjectItemCaseSensitive(p, "maxLength");
    if (cJSON_IsNumber(a)) x->min_len = a->valueint;
    if (cJSON_IsNumber(b)) x->max_len = b->valueint;
    const cJSON *d = cJSON_GetObjectItemCaseSensitive(p, "default");
    if (cJSON_IsString(d)) cp(x->def, sizeof x->def, d->valuestring);
    else if (cJSON_IsBool(d)) cp(x->def, sizeof x->def, cJSON_IsTrue(d) ? "true" : "false");
    else if (cJSON_IsNumber(d)) {
        if (x->type == MA_INTEGER || d->valuedouble == (double)(long long)d->valuedouble) snprintf(x->def, sizeof x->def, "%.0f", d->valuedouble);
        else snprintf(x->def, sizeof x->def, "%g", d->valuedouble);
    }
}

int mcp_ask_parse(const char *schema_json, const char *order_json, MaForm *f)
{
    memset(f, 0, sizeof *f);
    f->can_accept = 1;
    cJSON *s = schema_json ? cJSON_Parse(schema_json) : NULL, *ord = order_json ? cJSON_Parse(order_json) : NULL;
    const cJSON *props = cJSON_GetObjectItemCaseSensitive(s, "properties"), *req = cJSON_GetObjectItemCaseSensitive(s, "required"), *p;
    if (!cJSON_IsObject(props)) { cJSON_Delete(s); cJSON_Delete(ord); return s != NULL; }   /* (no fields: just accept, decline or cancel) */
    if (cJSON_IsArray(ord)) {   /* the server's order */
        const cJSON *nm;
        cJSON_ArrayForEach(nm, ord) {
            if (!cJSON_IsString(nm)) continue;
            p = cJSON_GetObjectItemCaseSensitive(props, nm->valuestring);
            if (!p) continue;
            if (f->n < MA_MAX_FIELDS) field_from(&f->f[f->n++], nm->valuestring, p); else f->dropped++;
        }
    }
    cJSON_ArrayForEach(p, props) {   /* (and any it didn't list) */
        int seen = 0;
        for (int i = 0; i < f->n && !seen; i++) seen = !strcmp(f->f[i].name, p->string);
        if (seen) continue;
        if (f->n < MA_MAX_FIELDS) field_from(&f->f[f->n++], p->string, p); else f->dropped++;
    }
    const cJSON *r;
    cJSON_ArrayForEach(r, req) if (cJSON_IsString(r)) for (int i = 0; i < f->n; i++) if (!strcmp(f->f[i].name, r->valuestring)) f->f[i].required = 1;
    for (int i = 0; i < f->n; i++) if (f->f[i].required && f->f[i].type == MA_UNSUPPORTED) f->can_accept = 0;
    cJSON_Delete(s);
    cJSON_Delete(ord);
    return 1;
}

static const char *trim(const char *v, char *buf, size_t cap)
{
    while (v && isspace((unsigned char)*v)) v++;
    snprintf(buf, cap, "%s", v ? v : "");
    size_t n = strlen(buf);
    while (n && isspace((unsigned char)buf[n - 1])) buf[--n] = 0;
    return buf;
}
static int as_number(const char *v, int integer, double *out)
{
    char *end;
    double d = strtod(v, &end);
    if (end == v || *end || d != d) return 0;
    if (integer && d != (double)(long long)d) return 0;
    *out = d;
    return 1;
}
static int strcasecmp_portable(const char *a, const char *b) { while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; } return tolower((unsigned char)*a) - tolower((unsigned char)*b); }
static int as_bool(const char *v, int *out)
{
    static const char *yes[] = { "true", "yes", "y", "1", "on", NULL }, *no[] = { "false", "no", "n", "0", "off", NULL };
    for (int i = 0; yes[i]; i++) if (!strcasecmp_portable(v, yes[i])) { *out = 1; return 1; }
    for (int i = 0; no[i]; i++) if (!strcasecmp_portable(v, no[i])) { *out = 0; return 1; }
    return 0;
}

int mcp_ask_check(const MaForm *f, const char *const *values, char *why, size_t cap)
{
    char b[1024];
    if (cap) why[0] = 0;
    for (int i = 0; i < f->n; i++) {
        const MaField *x = &f->f[i];
        const char *v = trim(values ? values[i] : "", b, sizeof b);
        if (!*v) {
            if (x->required) { snprintf(why, cap, "%s is required.", x->title); return i; }
            continue;
        }
        double d;
        int bo;
        switch (x->type) {
        case MA_NUMBER: case MA_INTEGER:
            if (!as_number(v, x->type == MA_INTEGER, &d)) { snprintf(why, cap, "%s must be %s.", x->title, x->type == MA_INTEGER ? "a whole number" : "a number"); return i; }
            if ((x->has_min && d < x->min) || (x->has_max && d > x->max)) {
                if (x->has_min && x->has_max) snprintf(why, cap, "%s must be from %g to %g.", x->title, x->min, x->max);
                else snprintf(why, cap, "%s must be %s %g.", x->title, x->has_min ? "at least" : "at most", x->has_min ? x->min : x->max);
                return i;
            }
            break;
        case MA_BOOL:
            if (!as_bool(v, &bo)) { snprintf(why, cap, "%s must be yes or no.", x->title); return i; }
            break;
        case MA_CHOICE: {
            int ok = 0;
            for (int k = 0; k < x->nopts && !ok; k++) ok = !strcmp(v, x->opt[k]) || !strcmp(v, x->opt_label[k]);
            if (!ok) { snprintf(why, cap, "%s must be one of the choices.", x->title); return i; }
            break;
        }
        case MA_TEXT: {
            int len = 0;
            for (const unsigned char *c = (const unsigned char *)v; *c; c++) if ((*c & 0xC0) != 0x80) len++;   /* characters */
            if (x->min_len >= 0 && len < x->min_len) { snprintf(why, cap, "%s must be at least %d characters.", x->title, x->min_len); return i; }
            if (x->max_len >= 0 && len > x->max_len) { snprintf(why, cap, "%s must be at most %d characters.", x->title, x->max_len); return i; }
            break;
        }
        default: break;
        }
    }
    return -1;
}

char *mcp_ask_content(const MaForm *f, const char *const *values)
{
    cJSON *o = cJSON_CreateObject();
    char b[1024];
    for (int i = 0; i < f->n; i++) {
        const MaField *x = &f->f[i];
        const char *v = trim(values ? values[i] : "", b, sizeof b);
        double d;
        int bo;
        if (!*v || x->type == MA_UNSUPPORTED) continue;
        if ((x->type == MA_NUMBER || x->type == MA_INTEGER) && as_number(v, x->type == MA_INTEGER, &d)) cJSON_AddNumberToObject(o, x->name, d);
        else if (x->type == MA_BOOL && as_bool(v, &bo)) cJSON_AddBoolToObject(o, x->name, bo);
        else if (x->type == MA_CHOICE) {   /* the value, even when it was typed as its label */
            const char *val = v;
            for (int k = 0; k < x->nopts; k++) if (!strcmp(v, x->opt_label[k])) val = x->opt[k];
            cJSON_AddStringToObject(o, x->name, val);
        } else cJSON_AddStringToObject(o, x->name, v);
    }
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

void mcp_ask_label(const MaField *x, char *out, size_t cap)
{
    char kind[160] = "";
    switch (x->type) {
    case MA_NUMBER: case MA_INTEGER:
        if (x->has_min && x->has_max) snprintf(kind, sizeof kind, "%s, %g to %g", x->type == MA_INTEGER ? "a whole number" : "a number", x->min, x->max);
        else snprintf(kind, sizeof kind, "%s", x->type == MA_INTEGER ? "a whole number" : "a number");
        break;
    case MA_BOOL: snprintf(kind, sizeof kind, "yes or no"); break;
    case MA_CHOICE: snprintf(kind, sizeof kind, "one of %d choices", x->nopts); break;
    case MA_UNSUPPORTED: snprintf(kind, sizeof kind, "c3code can't ask for this kind of value"); break;
    default: if (x->format[0]) snprintf(kind, sizeof kind, "%s", !strcmp(x->format, "uri") ? "a link" : !strcmp(x->format, "date-time") ? "a date and time" : x->format); break;
    }
    snprintf(out, cap, "%s%s%s%s%s", x->title, kind[0] || x->required ? " (" : "", kind, kind[0] && x->required ? "; " : "", x->required ? "required)" : kind[0] ? ")" : "");
}
