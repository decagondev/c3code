/* c3code work: a rule Claude Code keeps, forgotten (roadmap 83). See settings_edit.h. */
#include "work/settings_edit.h"
#include "platform/platform.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- reading the text where it is (positions, not values: what's cut is cut from the text itself) ---- */

static long ws(const char *s, long i)   /* past spaces and comments (Claude Code reads its settings with them) */
{
    for (;;) {
        char c = s[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') i++;
        else if (c == '/' && s[i + 1] == '/') { while (s[i] && s[i] != '\n') i++; }
        else if (c == '/' && s[i + 1] == '*') { const char *e = strstr(s + i + 2, "*/"); if (!e) return -1; i = (long)(e - s) + 2; }
        else return i;
    }
}

static long skip_string(const char *s, long i)   /* s[i] is '"': just past the closing one */
{
    for (i++; s[i] && s[i] != '"'; i++) if (s[i] == '\\' && s[i + 1]) i++;
    return s[i] == '"' ? i + 1 : -1;
}

static long skip_value(const char *s, long i, int depth);
static long skip_members(const char *s, long i, char open, char close, int depth)   /* s[i] is the opening '{' or '[' */
{
    if (depth > 64) return -1;
    i = ws(s, i + 1);
    if (i < 0) return -1;
    if (s[i] == close) return i + 1;
    for (;;) {
        if (open == '{') {
            if (s[i] != '"' || (i = skip_string(s, i)) < 0 || (i = ws(s, i)) < 0 || s[i] != ':') return -1;
            i++;
        }
        if ((i = skip_value(s, i, depth + 1)) < 0 || (i = ws(s, i)) < 0) return -1;
        if (s[i] == ',') { if ((i = ws(s, i + 1)) < 0) return -1; continue; }
        return s[i] == close ? i + 1 : -1;
    }
}

static long skip_value(const char *s, long i, int depth)
{
    if ((i = ws(s, i)) < 0) return -1;
    if (s[i] == '{') return skip_members(s, i, '{', '}', depth);
    if (s[i] == '[') return skip_members(s, i, '[', ']', depth);
    if (s[i] == '"') return skip_string(s, i);
    long b = i;
    while (s[i] && !strchr(",]} \t\r\n/", s[i])) i++;
    return i > b ? i : -1;
}

static void utf8(char **o, unsigned cp)
{
    char *p = *o;
    if (cp < 0x80) *p++ = (char)cp;
    else if (cp < 0x800) { *p++ = (char)(0xC0 | cp >> 6); *p++ = (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { *p++ = (char)(0xE0 | cp >> 12); *p++ = (char)(0x80 | (cp >> 6 & 63)); *p++ = (char)(0x80 | (cp & 63)); }
    else { *p++ = (char)(0xF0 | cp >> 18); *p++ = (char)(0x80 | (cp >> 12 & 63)); *p++ = (char)(0x80 | (cp >> 6 & 63)); *p++ = (char)(0x80 | (cp & 63)); }
    *o = p;
}
static unsigned hex4(const char *h)
{
    unsigned v = 0;
    for (int k = 0; k < 4; k++) {
        char c = h[k];
        v = v * 16 + (unsigned)(c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0);
    }
    return v;
}
static int string_is(const char *s, long b, long e, const char *want)   /* the string token s[b..e) says want */
{
    char *d = malloc((size_t)(e - b) * 2 + 8), *o = d;
    if (!d) return 0;
    for (long i = b + 1; i < e - 1; i++) {
        if (s[i] != '\\') { *o++ = s[i]; continue; }
        char c = s[++i];
        if (c == 'n') *o++ = '\n'; else if (c == 't') *o++ = '\t'; else if (c == 'r') *o++ = '\r';
        else if (c == 'b') *o++ = '\b'; else if (c == 'f') *o++ = '\f';
        else if (c == 'u' && i + 4 < e) {
            unsigned cp = hex4(s + i + 1);
            i += 4;
            if (cp >= 0xD800 && cp < 0xDC00 && s[i + 1] == '\\' && s[i + 2] == 'u' && i + 6 < e) {
                unsigned lo = hex4(s + i + 3);
                if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); i += 6; }
            }
            utf8(&o, cp);
        } else *o++ = c;
    }
    *o = 0;
    int same = !strcmp(d, want);
    free(d);
    return same;
}

/* The member named key in the object at s[i] ('{'): where its value starts, or -1. */
static long member(const char *s, long i, const char *key)
{
    i = ws(s, i + 1);
    if (i < 0 || s[i] == '}') return -1;
    for (;;) {
        long kb = i, ke;
        if (s[i] != '"' || (ke = skip_string(s, i)) < 0 || (i = ws(s, ke)) < 0 || s[i] != ':') return -1;
        long vb = ws(s, i + 1);
        if (vb < 0) return -1;
        if (string_is(s, kb, ke, key)) return vb;
        if ((i = skip_value(s, vb, 1)) < 0 || (i = ws(s, i)) < 0) return -1;
        if (s[i] != ',') return -1;
        if ((i = ws(s, i + 1)) < 0) return -1;
    }
}

/* ---- the check: the same settings, less the rule ---- */

static cJSON *read_settings(const char *text)
{
    size_t L = strlen(text);
    char *m = malloc(L + 1);
    if (!m) return NULL;
    memcpy(m, text, L + 1);
    cJSON_Minify(m);
    cJSON *j = cJSON_Parse(m);
    free(m);
    return j;
}

static int same_less_rule(const char *before, const char *after, const char *behavior, const char *rule)
{
    cJSON *a = read_settings(before), *b = read_settings(after);
    int ok = 0;
    cJSON *arr = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(a, "permissions"), behavior);
    if (a && b && cJSON_IsArray(arr)) {
        int n = cJSON_GetArraySize(arr);
        for (int k = 0; k < n; k++) {
            const char *v = cJSON_GetStringValue(cJSON_GetArrayItem(arr, k));
            if (v && !strcmp(v, rule)) { cJSON_DeleteItemFromArray(arr, k); ok = cJSON_Compare(a, b, 1); break; }
        }
    }
    cJSON_Delete(a);
    cJSON_Delete(b);
    return ok;
}

int se_remove_rule(const char *text, const char *behavior, const char *rule, char **out)
{
    *out = NULL;
    if (!text || !behavior || !rule) return -1;
    long base = !strncmp(text, "\xEF\xBB\xBF", 3) ? 3 : 0;   /* a byte-order mark, left as it is */
    const char *s = text;
    long i = ws(s, base);
    if (i < 0 || s[i] != '{' || skip_value(s, i, 0) < 0) return -1;
    long p = member(s, i, "permissions");
    if (p < 0 || s[p] != '{') return 0;
    long a = member(s, p, behavior);
    if (a < 0 || s[a] != '[') return 0;
    /* each element: where it starts and ends; the one that's the rule */
    long open = a, prev_end = -1, cut_b = -1, cut_e = -1;
    i = ws(s, a + 1);
    if (i < 0) return -1;
    while (s[i] != ']') {
        long vb = i, ve = skip_value(s, i, 1);
        if (ve < 0 || (i = ws(s, ve)) < 0) return -1;
        int last = s[i] != ',';
        if (s[vb] == '"' && string_is(s, vb, ve, rule)) {
            if (!last) { long next = ws(s, i + 1); if (next < 0) return -1; cut_b = vb; cut_e = next; }   /* "rule", next -> next */
            else if (prev_end >= 0) { cut_b = prev_end; cut_e = ve; }                                    /* prev, "rule" -> prev */
            else {                                                                                       /* the only one: [] */
                long b = open + 1, e = i;
                int bare = 1;
                for (long k = b; k < vb && bare; k++) bare = strchr(" \t\r\n", s[k]) != NULL;
                for (long k = ve; k < e && bare; k++) bare = strchr(" \t\r\n", s[k]) != NULL;
                if (bare) { cut_b = b; cut_e = e; } else { cut_b = vb; cut_e = ve; }
            }
            break;
        }
        if (last) { if (s[i] != ']') return -1; break; }
        prev_end = ve;
        if ((i = ws(s, i + 1)) < 0) return -1;
    }
    if (cut_b < 0) return 0;
    size_t L = strlen(text);
    char *r = malloc(L + 1);
    if (!r) return -1;
    memcpy(r, text, (size_t)cut_b);
    memcpy(r + cut_b, text + cut_e, L - (size_t)cut_e + 1);
    if (!same_less_rule(text + base, r + base, behavior, rule)) { free(r); return -1; }
    *out = r;
    return 1;
}

int se_settings_file(const char *source, const char *project, const char *user_dir, char *out, size_t cap)
{
    if (!source || !out || !cap) return 0;
    const char *dir = NULL, *name = NULL;
    int sub = 1;
    if (!strcmp(source, "userSettings")) { dir = user_dir; name = "settings.json"; sub = 0; }
    else if (!strcmp(source, "projectSettings")) { dir = project; name = "settings.json"; }
    else if (!strcmp(source, "localSettings")) { dir = project; name = "settings.local.json"; }
    if (!dir || !*dir || !name) return 0;
    char sep = strchr(dir, '\\') ? '\\' : strchr(dir, '/') ? '/' : pl_sep();
    size_t L = strlen(dir);
    int slash = dir[L - 1] == '\\' || dir[L - 1] == '/';
    int n = sub ? snprintf(out, cap, "%s%s.claude%c%s", dir, slash ? "" : (char[]){ sep, 0 }, sep, name)
                : snprintf(out, cap, "%s%s%s", dir, slash ? "" : (char[]){ sep, 0 }, name);
    return n > 0 && (size_t)n < cap;
}

int se_forget_rule(const char *path, const char *behavior, const char *rule, char *why, size_t why_cap)
{
    if (why && why_cap) *why = 0;
    size_t n = 0;
    char *text = path ? pl_read_file(path, &n) : NULL;
    if (!text) { if (why) snprintf(why, why_cap, "the file isn't there, or can't be read"); return -1; }
    if (strlen(text) != n) { free(text); if (why) snprintf(why, why_cap, "the file isn't text c3code can read"); return -1; }
    char *after = NULL;
    int r = se_remove_rule(text, behavior, rule, &after);
    free(text);
    if (r == 0) { if (why) snprintf(why, why_cap, "it isn't in the file now"); return 0; }
    if (r < 0) { if (why) snprintf(why, why_cap, "the file doesn't read as settings c3code can change safely; it's left as it was"); return -1; }
    char tmp[1200];
    snprintf(tmp, sizeof tmp, "%s.c3new", path);
    int ok = pl_write_file(tmp, after, strlen(after)) && pl_move_file(tmp, path);
    free(after);
    if (!ok) { pl_delete_file(tmp); if (why) snprintf(why, why_cap, "the file couldn't be written; it's left as it was"); return -1; }
    return 1;
}

/* ---- what list_permission_rules says of them ---- */

const char *se_where(const char *s)
{
    return !s ? "somewhere it didn't say" : !strcmp(s, "userSettings") ? "your settings" : !strcmp(s, "projectSettings") ? "the project's settings"
         : !strcmp(s, "localSettings") ? "the project's local settings" : s;
}

static const char *jstr(const cJSON *o, const char *k) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); }
static cJSON *rules_of(const char *rules_json, cJSON **root)
{
    *root = rules_json ? cJSON_Parse(rules_json) : NULL;
    const cJSON *st = cJSON_GetObjectItemCaseSensitive(*root, "state");
    if (!cJSON_IsObject(st)) st = *root;
    cJSON *r = cJSON_GetObjectItemCaseSensitive(st, "rules");
    return cJSON_IsArray(r) ? r : NULL;
}
static int kept_in_file(const cJSON *r)
{
    const char *s = jstr(r, "source"), *e = jstr(r, "editability"), *b = jstr(r, "behavior");
    return s && e && b && jstr(r, "rule") && !strcmp(e, "persistent") && (!strcmp(b, "allow") || !strcmp(b, "ask") || !strcmp(b, "deny"))
        && (!strcmp(s, "userSettings") || !strcmp(s, "projectSettings") || !strcmp(s, "localSettings"));
}

char *se_kept_rules(const char *rules_json, int *session, int *fixed)
{
    cJSON *root, *rules = rules_of(rules_json, &root), *r;
    if (session) *session = 0;
    if (fixed) *fixed = 0;
    if (!rules) { cJSON_Delete(root); return NULL; }
    cJSON *a = cJSON_CreateArray();
    cJSON_ArrayForEach(r, rules) {
        if (!kept_in_file(r)) {
            const char *e = jstr(r, "editability");
            if (e && !strcmp(e, "session")) { if (session) (*session)++; } else if (fixed) (*fixed)++;
            continue;
        }
        cJSON *x = cJSON_CreateObject();
        cJSON_AddStringToObject(x, "behavior", jstr(r, "behavior"));
        cJSON_AddStringToObject(x, "source", jstr(r, "source"));
        cJSON_AddStringToObject(x, "rule", jstr(r, "rule"));
        cJSON_AddStringToObject(x, "where", se_where(jstr(r, "source")));
        cJSON_AddItemToArray(a, x);
    }
    char *out = cJSON_PrintUnformatted(a);
    cJSON_Delete(a);
    cJSON_Delete(root);
    return out;
}

int se_original_cwd(const char *rules_json, char *out, size_t cap)
{
    cJSON *root = rules_json ? cJSON_Parse(rules_json) : NULL;
    const cJSON *st = cJSON_GetObjectItemCaseSensitive(root, "state");
    if (!cJSON_IsObject(st)) st = root;
    const char *c = jstr(st, "originalCwd");
    int ok = c && *c && strlen(c) < cap;
    if (ok) memcpy(out, c, strlen(c) + 1);
    cJSON_Delete(root);
    return ok;
}

int se_rule_listed(const char *rules_json, const char *behavior, const char *source, const char *rule)
{
    cJSON *root, *rules = rules_of(rules_json, &root), *r;
    int found = rules ? 0 : -1;
    cJSON_ArrayForEach(r, rules) {
        const char *b = jstr(r, "behavior"), *s = jstr(r, "source"), *ru = jstr(r, "rule");
        if (b && s && ru && behavior && source && rule && !strcmp(b, behavior) && !strcmp(s, source) && !strcmp(ru, rule)) { found = 1; break; }
    }
    cJSON_Delete(root);
    return found;
}

void se_forgot_words(char *out, size_t cap, const char *behavior, const char *source, const char *rule, const char *file, int still)
{
    const char *b = behavior ? behavior : "";
    const char *kind = !strcmp(b, "allow") ? "allowed without asking" : !strcmp(b, "ask") ? "asks you first" : "never allowed";
    if (still) snprintf(out, cap, "The rule `%s` is out of `%s`, but Claude Code still lists it: it may take effect when its session starts again.", rule, file);
    else snprintf(out, cap, "Claude Code no longer has the rule `%s` (%s): it's out of %s (`%s`).%s", rule, kind, se_where(source), file,
                  source && !strcmp(source, "projectSettings") ? " That file is the project's shared one: others who use the project get this change with it." : "");
}

void se_couldnt_words(char *out, size_t cap, const char *rule, const char *why, const char *file)
{
    snprintf(out, cap, "c3code couldn't forget the rule `%.600s`: %s (`%.900s`).", rule ? rule : "", why && *why ? why : "it didn't say why", file ? file : "");
}
