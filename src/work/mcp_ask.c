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
    if (!one) one = cJSON_GetObjectItemCaseSensitive(p, "anyOf");
    const cJSON *names = cJSON_GetObjectItemCaseSensitive(p, "enumNames");
    x->other = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p, "x-c3code-other"));
    if (t && !strcmp(t, "array")) {   /* several of a list: items' enum, or anyOf/oneOf const/title */
        const cJSON *it = cJSON_GetObjectItemCaseSensitive(p, "items");
        en = cJSON_GetObjectItemCaseSensitive(it, "enum");
        one = cJSON_GetObjectItemCaseSensitive(it, "anyOf");
        if (!one) one = cJSON_GetObjectItemCaseSensitive(it, "oneOf");
        names = cJSON_GetObjectItemCaseSensitive(it, "enumNames");
        if (cJSON_IsArray(en) || cJSON_IsArray(one)) x->type = MA_MULTI;
        else x->type = MA_UNSUPPORTED;
    } else if ((!t || !strcmp(t, "string")) && (cJSON_IsArray(en) || cJSON_IsArray(one))) x->type = MA_CHOICE;   /* one of a list */
    else if (t && !strcmp(t, "string")) x->type = MA_TEXT;
    else if (t && !strcmp(t, "number")) x->type = MA_NUMBER;
    else if (t && !strcmp(t, "integer")) x->type = MA_INTEGER;
    else if (t && !strcmp(t, "boolean")) x->type = MA_BOOL;
    else x->type = MA_UNSUPPORTED;   /* objects, and arrays of anything but choices: not a form c3code draws */
    if (x->type == MA_CHOICE || x->type == MA_MULTI) {   /* the choices: enum (with enumNames), or const with title (and what it means) */
        const cJSON *v;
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
            const char *c = str(v, "const"), *ds = str(v, "description");
            if (!c || x->nopts >= MA_MAX_OPTS) continue;
            cp(x->opt[x->nopts], sizeof x->opt[0], c);
            if (ds && *ds) snprintf(x->opt_label[x->nopts], sizeof x->opt_label[0], "%s \xE2\x80\x94 %s", str(v, "title") ? str(v, "title") : c, ds);
            else cp(x->opt_label[x->nopts], sizeof x->opt_label[0], str(v, "title") ? str(v, "title") : c);
            x->nopts++;
        }
    }
    const cJSON *mn = cJSON_GetObjectItemCaseSensitive(p, "minimum"), *mx = cJSON_GetObjectItemCaseSensitive(p, "maximum");
    if (cJSON_IsNumber(mn)) { x->has_min = 1; x->min = mn->valuedouble; }
    if (cJSON_IsNumber(mx)) { x->has_max = 1; x->max = mx->valuedouble; }
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(p, "minLength"), *b = cJSON_GetObjectItemCaseSensitive(p, "maxLength");
    if (x->type == MA_MULTI) { a = cJSON_GetObjectItemCaseSensitive(p, "minItems"); b = cJSON_GetObjectItemCaseSensitive(p, "maxItems"); }   /* (how many may be chosen) */
    if (cJSON_IsNumber(a)) x->min_len = a->valueint;
    if (cJSON_IsNumber(b)) x->max_len = b->valueint;
    const cJSON *d = cJSON_GetObjectItemCaseSensitive(p, "default");
    if (cJSON_IsString(d)) cp(x->def, sizeof x->def, d->valuestring);
    else if (cJSON_IsArray(d)) {   /* (several chosen: one per line) */
        const cJSON *v;
        size_t k = 0;
        cJSON_ArrayForEach(v, d) if (cJSON_IsString(v) && k + strlen(v->valuestring) + 2 < sizeof x->def) k += (size_t)snprintf(x->def + k, sizeof x->def - k, "%s%s", k ? "\n" : "", v->valuestring);
    }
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

static int opt_of(const MaField *x, const char *v)   /* which choice v is (its value, or how it's shown, or that without what it means): -1 if none */
{
    for (int k = 0; k < x->nopts; k++) {
        if (!strcmp(v, x->opt[k]) || !strcmp(v, x->opt_label[k])) return k;
        const char *dash = strstr(x->opt_label[k], " \xE2\x80\x94 ");
        if (dash && strlen(v) == (size_t)(dash - x->opt_label[k]) && !strncmp(v, x->opt_label[k], (size_t)(dash - x->opt_label[k]))) return k;
    }
    return -1;
}
/* MA_MULTI: the next chosen one from *pp (one per line), trimmed, into out; 0 at the end */
static int next_part(const char **pp, char *out, size_t cap)
{
    const char *p = *pp;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        char raw[1024];
        snprintf(raw, sizeof raw, "%.*s", (int)(n < sizeof raw ? n : sizeof raw - 1), p);
        p += n + (e ? 1 : 0);
        const char *a = raw;
        while (isspace((unsigned char)*a)) a++;
        snprintf(out, cap, "%s", a);
        size_t L = strlen(out);
        while (L && isspace((unsigned char)out[L - 1])) out[--L] = 0;
        if (*out) { *pp = p; return 1; }
    }
    *pp = p;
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
            if (x->required) {
                if (x->type == MA_MULTI) snprintf(why, cap, "%s: choose one or more.", x->title);
                else if (x->type == MA_CHOICE && x->other) snprintf(why, cap, "%s: choose one, or answer in your own words.", x->title);
                else snprintf(why, cap, "%s is required.", x->title);
                return i;
            }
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
        case MA_CHOICE:
            if (!x->other && opt_of(x, v) < 0) { snprintf(why, cap, "%s must be one of the choices.", x->title); return i; }
            break;
        case MA_MULTI: {
            char part[1024];
            const char *p = v;
            int n = 0;
            while (next_part(&p, part, sizeof part)) {
                if (!x->other && opt_of(x, part) < 0) { snprintf(why, cap, "%s: \"%.200s\" isn't one of the choices.", x->title, part); return i; }
                n++;
            }
            if (x->min_len >= 0 && n < x->min_len) { snprintf(why, cap, "%s: choose at least %d.", x->title, x->min_len); return i; }
            if (x->max_len >= 0 && n > x->max_len) { snprintf(why, cap, "%s: choose at most %d.", x->title, x->max_len); return i; }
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
        else if (x->type == MA_CHOICE) {   /* the value, even when it was typed as its label (your own words as they are) */
            int k = opt_of(x, v);
            cJSON_AddStringToObject(o, x->name, k >= 0 ? x->opt[k] : v);
        } else if (x->type == MA_MULTI) {
            cJSON *arr = cJSON_AddArrayToObject(o, x->name);
            char part[1024];
            const char *p = v;
            while (next_part(&p, part, sizeof part)) { int k = opt_of(x, part); cJSON_AddItemToArray(arr, cJSON_CreateString(k >= 0 ? x->opt[k] : part)); }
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
    case MA_CHOICE: snprintf(kind, sizeof kind, "one of %d choices%s", x->nopts, x->other ? ", or your own words" : ""); break;
    case MA_MULTI: snprintf(kind, sizeof kind, "any of %d choices%s", x->nopts, x->other ? ", or your own words" : ""); break;
    case MA_UNSUPPORTED: snprintf(kind, sizeof kind, "c3code can't ask for this kind of value"); break;
    default: if (x->format[0]) snprintf(kind, sizeof kind, "%s", !strcmp(x->format, "uri") ? "a link" : !strcmp(x->format, "date-time") ? "a date and time" : x->format); break;
    }
    snprintf(out, cap, "%s%s%s%s%s", x->title, kind[0] || x->required ? " (" : "", kind, kind[0] && x->required ? "; " : "", x->required ? "required)" : kind[0] ? ")" : "");
}

/* ---- Claude's questions (AskUserQuestion, roadmap 39) ---- */

static const cJSON *claude_questions(const cJSON *in)
{
    const cJSON *q = cJSON_GetObjectItemCaseSensitive(in, "questions");
    return cJSON_IsArray(q) && cJSON_GetArraySize(q) > 0 ? q : NULL;
}

char *mcp_ask_claude_schema(const char *input_json, char **order_out)
{
    if (order_out) *order_out = NULL;
    cJSON *in = input_json ? cJSON_Parse(input_json) : NULL;
    const cJSON *qs = claude_questions(in), *q;
    if (!qs) { cJSON_Delete(in); return NULL; }
    cJSON *s = cJSON_CreateObject(), *props = cJSON_AddObjectToObject(s, "properties"), *req = cJSON_AddArrayToObject(s, "required"), *ord = cJSON_CreateArray();
    cJSON_AddStringToObject(s, "type", "object");
    int i = 0;
    cJSON_ArrayForEach(q, qs) {
        if (i >= MA_MAX_FIELDS) break;
        char name[16], head[64];
        snprintf(name, sizeof name, "q%d", ++i);
        const char *text = str(q, "question"), *hd = str(q, "header");
        if (hd && *hd) snprintf(head, sizeof head, "%s", hd); else snprintf(head, sizeof head, "Question %d", i);
        cJSON *p = cJSON_AddObjectToObject(props, name), *list;
        cJSON_AddStringToObject(p, "title", head);
        cJSON_AddStringToObject(p, "description", text ? text : "");
        cJSON_AddBoolToObject(p, "x-c3code-other", 1);   /* (your own words, in place of a choice: Claude Code takes them) */
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(q, "multiSelect"))) {
            cJSON_AddStringToObject(p, "type", "array");
            list = cJSON_AddArrayToObject(cJSON_AddObjectToObject(p, "items"), "anyOf");
        } else {
            cJSON_AddStringToObject(p, "type", "string");
            list = cJSON_AddArrayToObject(p, "oneOf");
        }
        const cJSON *o, *opts = cJSON_GetObjectItemCaseSensitive(q, "options");
        cJSON_ArrayForEach(o, opts) {
            const char *lab = str(o, "label");
            if (!lab) continue;
            cJSON *c = cJSON_CreateObject();
            cJSON_AddStringToObject(c, "const", lab);
            cJSON_AddStringToObject(c, "title", lab);
            if (str(o, "description")) cJSON_AddStringToObject(c, "description", str(o, "description"));
            cJSON_AddItemToArray(list, c);
        }
        cJSON_AddItemToArray(req, cJSON_CreateString(name));
        cJSON_AddItemToArray(ord, cJSON_CreateString(name));
    }
    char *out = cJSON_PrintUnformatted(s);
    if (order_out) *order_out = cJSON_PrintUnformatted(ord);
    cJSON_Delete(s);
    cJSON_Delete(ord);
    cJSON_Delete(in);
    return out;
}

int mcp_ask_claude_count(const char *input_json, char *first, size_t cap)
{
    cJSON *in = input_json ? cJSON_Parse(input_json) : NULL;
    const cJSON *qs = claude_questions(in);
    int n = qs ? cJSON_GetArraySize(qs) : 0;
    if (cap) cp(first, cap, qs ? str(cJSON_GetArrayItem(qs, 0), "question") : "");
    cJSON_Delete(in);
    return n;
}

char *mcp_ask_codex_answer(const char *input_json, const char *content_json)
{
    cJSON *in = input_json ? cJSON_Parse(input_json) : NULL, *content = content_json ? cJSON_Parse(content_json) : NULL;
    const cJSON *qs = claude_questions(in), *q;
    cJSON *out = cJSON_CreateObject();
    int i = 0;
    cJSON_ArrayForEach(q, qs) {
        char name[16];
        snprintf(name, sizeof name, "q%d", ++i);
        const char *id = str(q, "id");
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(content, name), *e;
        if (!id || !*id || !v) continue;
        cJSON *a = cJSON_CreateArray();
        if (cJSON_IsString(v) && *v->valuestring) cJSON_AddItemToArray(a, cJSON_CreateString(v->valuestring));
        else if (cJSON_IsArray(v)) cJSON_ArrayForEach(e, v) if (cJSON_IsString(e) && *e->valuestring) cJSON_AddItemToArray(a, cJSON_CreateString(e->valuestring));
        if (!cJSON_GetArraySize(a)) { cJSON_Delete(a); continue; }
        cJSON_AddItemToObject(cJSON_AddObjectToObject(out, id), "answers", a);
    }
    char *s = cJSON_PrintUnformatted(out);
    cJSON_Delete(out);
    cJSON_Delete(in);
    cJSON_Delete(content);
    return s;
}

char *mcp_ask_claude_answer(const char *input_json, const char *content_json)
{
    cJSON *in = input_json ? cJSON_Parse(input_json) : NULL, *content = content_json ? cJSON_Parse(content_json) : NULL;
    const cJSON *qs = claude_questions(in), *q;
    cJSON *out = cJSON_CreateObject(), *ans;
    cJSON_AddItemToObject(out, "questions", qs ? cJSON_Duplicate(qs, 1) : cJSON_CreateArray());   /* (as they came: Claude Code needs them) */
    ans = cJSON_AddObjectToObject(out, "answers");
    int i = 0;
    cJSON_ArrayForEach(q, qs) {
        char name[16];
        snprintf(name, sizeof name, "q%d", ++i);
        const char *text = str(q, "question");
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(content, name);
        if (!text || !v) continue;
        if (cJSON_IsString(v)) { cJSON_AddStringToObject(ans, text, v->valuestring); continue; }
        if (!cJSON_IsArray(v)) continue;
        size_t L = 1;
        const cJSON *e;
        cJSON_ArrayForEach(e, v) if (cJSON_IsString(e)) L += strlen(e->valuestring) + 2;
        char *joined = malloc(L);
        if (!joined) continue;
        joined[0] = 0;
        size_t k = 0;
        cJSON_ArrayForEach(e, v) if (cJSON_IsString(e)) k += (size_t)snprintf(joined + k, L - k, "%s%s", k ? ", " : "", e->valuestring);   /* several: ", " */
        cJSON_AddStringToObject(ans, text, joined);
        free(joined);
    }
    char *s = cJSON_PrintUnformatted(out);
    cJSON_Delete(out);
    cJSON_Delete(in);
    cJSON_Delete(content);
    return s;
}
