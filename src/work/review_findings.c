/* c3code work: a review's findings (see review_findings.h) */
#include "work/review_findings.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RF_RULES_CAP 3000
#define RF_DIFF_CAP 20000

static const char *const k_severity[RF_NSEVERITY] = { "critical", "major", "minor", "trivial" };
static const char *const k_category[RF_NCATEGORY] = { "security", "correctness", "data", "stability", "performance", "maintainability" };
static const char *const k_state[RF_NSTATE] = { "open", "sent", "addressed", "resolved", "dismissed" };

const char *rf_severity_name(int s) { return s >= 0 && s < RF_NSEVERITY ? k_severity[s] : k_severity[RF_MINOR]; }
const char *rf_category_name(int c) { return c >= 0 && c < RF_NCATEGORY ? k_category[c] : k_category[RF_CORRECTNESS]; }
const char *rf_state_name(int s) { return s >= 0 && s < RF_NSTATE ? k_state[s] : k_state[RF_OPEN]; }

const char *rf_reply_shape(void)
{
    return "Reply with only this JSON, with an empty list if you find nothing:\n"
           "{\"findings\": [{\"file\": \"path in the repository\", \"line\": 1, \"end_line\": 1, "
           "\"severity\": \"one of critical, major, minor, trivial\", "
           "\"category\": \"one of security, correctness, data, stability, performance, maintainability\", "
           "\"title\": \"one line\", \"explanation\": \"what's wrong and why\", "
           "\"replacement\": \"new text for those lines, only if you're sure; else leave it out\", "
           "\"fix_prompt\": \"what to ask a coding agent to do\"}]}";
}

char *rf_prompt_also(const char *prompt, int gate)
{
    const char *as = gate ? "With CHANGES, give the problems not as that list but as JSON after the first line. " : "";
    size_t cap = strlen(prompt) + strlen(as) + strlen(rf_reply_shape()) + 3;
    char *p = malloc(cap);
    if (p) snprintf(p, cap, "%s\n\n%s%s", prompt, as, rf_reply_shape());
    return p;
}

int rf_state_of(const char *name)
{
    for (int i = 0; name && i < RF_NSTATE; i++) if (!strcmp(name, k_state[i])) return i;
    return -1;
}

int rf_json_set_state(cJSON *saved, int i, int state)
{
    cJSON *f = i < 0 ? NULL : cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(saved, "findings"), i);
    if (!f) return 0;
    cJSON_DeleteItemFromObjectCaseSensitive(f, "state");
    cJSON_AddStringToObject(f, "state", rf_state_name(state));
    return 1;
}

void rf_json_sent(cJSON *saved)
{
    const cJSON *list = cJSON_GetObjectItemCaseSensitive(saved, "findings"), *f;
    int i = 0;
    cJSON_ArrayForEach(f, list) {
        if (rf_state_of(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(f, "state"))) == RF_OPEN) rf_json_set_state(saved, i, RF_SENT);
        i++;
    }
}

char *rf_prompt(const char *rules, const char *diff)
{
    size_t dl = diff ? strlen(diff) : 0;
    int cut = dl > RF_DIFF_CAP;
    if (cut) { dl = RF_DIFF_CAP; while (dl && ((unsigned char)diff[dl] & 0xC0) == 0x80) dl--; }   /* (no character cut in half) */
    size_t cap = RF_RULES_CAP + dl + 1600;
    char *o = malloc(cap);
    if (!o) return NULL;
    snprintf(o, cap,
        "Review these changes. Look for bugs, security problems, lost or corrupted data, missing error handling and breaks "
        "of the project's rules. Don't change any files.\n\n"
        "%s\n\n"
        "The project's rules:\n%.*s\n\nThe diff%s:\n%.*s\n",
        rf_reply_shape(), RF_RULES_CAP, rules && *rules ? rules : "(none)",
        cut ? " (its first 20,000 characters: it's longer; say so if what's cut could matter)" : "",
        (int)dl, diff ? diff : "");
    return o;
}

static char *copy(const char *s, size_t n)
{
    char *o = malloc(n + 1);
    if (!o) return NULL;
    memcpy(o, s, n);
    o[n] = 0;
    return o;
}

static const char *str(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

/* a line number, given as a number or as its digits; else 0 */
static int number(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    double d = cJSON_IsNumber(v) ? v->valuedouble : cJSON_IsString(v) ? strtod(v->valuestring, NULL) : 0;
    return d >= 1 && d <= 100000000 ? (int)d : 0;
}

static int same_word(const char *a, const char *b)
{
    while (*a && *b && tolower((unsigned char)*a) == *b) { a++; b++; }
    return !*a && !*b;
}

static int named(const char *s, const char *const *names, int n, int otherwise)
{
    for (int i = 0; s && i < n; i++) if (same_word(s, names[i])) return i;
    return otherwise;
}

/* a path that stays inside the repository: a later step may write to it */
static int inside(const char *p)
{
    if (!p || !*p || *p == '/' || *p == '\\' || *p == '-' || strchr(p, ':')) return 0;
    while (*p) {
        size_t n = strcspn(p, "/\\");
        if (n == 2 && !strncmp(p, "..", 2)) return 0;
        p += n;
        if (*p) p++;
    }
    return 1;
}

static void one_free(RfFinding *f)
{
    free(f->file); free(f->title); free(f->explanation); free(f->replacement); free(f->fix_prompt);
    memset(f, 0, sizeof *f);
}

/* one entry of the list into r, or counted as skipped */
static void add(RfReview *r, const cJSON *o)
{
    const char *file = cJSON_IsObject(o) ? str(o, "file") : NULL, *title = cJSON_IsObject(o) ? str(o, "title") : NULL;
    if (r->n >= RF_MAX || !inside(file) || !title || !*title) { r->skipped++; return; }
    RfFinding *more = realloc(r->f, (size_t)(r->n + 1) * sizeof *more);
    if (!more) { r->skipped++; return; }
    r->f = more;
    RfFinding *f = &r->f[r->n];
    memset(f, 0, sizeof *f);
    const char *why = str(o, "explanation"), *with = str(o, "replacement"), *ask = str(o, "fix_prompt");
    f->file = copy(file, strlen(file));
    f->title = copy(title, strlen(title));
    f->explanation = copy(why ? why : "", why ? strlen(why) : 0);
    f->replacement = with ? copy(with, strlen(with)) : NULL;
    f->line = number(o, "line");
    f->end_line = number(o, "end_line");
    if (!f->line) f->end_line = 0;
    else if (f->end_line < f->line) f->end_line = f->line;
    if (!f->line) { free(f->replacement); f->replacement = NULL; }   /* (no lines, nothing to replace) */
    f->severity = named(str(o, "severity"), k_severity, RF_NSEVERITY, RF_MINOR);
    f->category = named(str(o, "category"), k_category, RF_NCATEGORY, RF_CORRECTNESS);
    f->state = named(str(o, "state"), k_state, RF_NSTATE, RF_OPEN);
    if (ask && *ask) f->fix_prompt = copy(ask, strlen(ask));
    else if (f->file && f->title && f->explanation) {
        size_t cap = strlen(f->file) + strlen(f->title) + strlen(f->explanation) + 80;
        if ((f->fix_prompt = malloc(cap))) {
            if (f->line) snprintf(f->fix_prompt, cap, "Fix this in %s, line %d: %s. %s", f->file, f->line, f->title, f->explanation);
            else snprintf(f->fix_prompt, cap, "Fix this in %s: %s. %s", f->file, f->title, f->explanation);
        }
    }
    if (!f->file || !f->title || !f->explanation || !f->fix_prompt) { one_free(f); r->skipped++; return; }
    r->n++;
}

static const char *space(const char *p) { while (isspace((unsigned char)*p)) p++; return p; }

/* just past the object that opens at p, or NULL if it doesn't close (braces in strings don't count) */
static const char *object_end(const char *p)
{
    int depth = 0, quoted = 0;
    for (; *p; p++) {
        if (quoted) {
            if (*p == '\\' && p[1]) p++;
            else if (*p == '"') quoted = 0;
        } else if (*p == '"') quoted = 1;
        else if (*p == '{') depth++;
        else if (*p == '}' && !--depth) return p + 1;
    }
    return NULL;
}

/* nothing but space and a code fence's marks */
static int only_fence(const char *p, const char *end, int opening)
{
    while (p < end && isspace((unsigned char)*p)) p++;
    if (end - p >= 3 && !strncmp(p, "```", 3)) {
        p += 3;
        if (opening) while (p < end && isalpha((unsigned char)*p)) p++;
    }
    while (p < end && isspace((unsigned char)*p)) p++;
    return p == end;
}

/* The list is read an entry at a time, so that a reply cut off keeps the entries it finished. */
int rf_parse(const char *reply, RfReview *r)
{
    memset(r, 0, sizeof *r);
    if (!reply || !*space(reply)) return 0;
    const char *list = NULL, *open = NULL;
    for (const char *k = strstr(reply, "\"findings\""); k && !list; k = strstr(k + 1, "\"findings\"")) {
        const char *q = space(k + 10);
        if (*q != ':') continue;
        q = space(q + 1);
        if (*q != '[') continue;
        const char *b = k;
        while (b > reply && isspace((unsigned char)b[-1])) b--;
        if (b > reply && b[-1] == '{') { open = b - 1; list = q + 1; }
    }
    int clean = 0;
    for (const char *p = list; p; ) {
        p = space(p);
        if (*p == ',') { p++; continue; }
        if (*p == ']') {
            p = space(p + 1);
            clean = *p == '}' && only_fence(reply, open, 1) && only_fence(p + 1, reply + strlen(reply), 0);
            break;
        }
        const char *end = *p == '{' ? object_end(p) : p + strcspn(p, ",]");
        if (!end || !*end) break;   /* cut off */
        char *one = copy(p, (size_t)(end - p));
        cJSON *o = one ? cJSON_Parse(one) : NULL;
        add(r, o);
        cJSON_Delete(o);
        free(one);
        if (end == p) break;
        p = end;
    }
    if (!clean || r->skipped) r->text = copy(reply, strlen(reply));
    return r->n;
}

void rf_free(RfReview *r)
{
    for (int i = 0; i < r->n; i++) one_free(&r->f[i]);
    free(r->f);
    free(r->text);
    memset(r, 0, sizeof *r);
}

static int order(const void *a, const void *b)
{
    const RfFinding *x = a, *y = b;
    if (x->severity != y->severity) return x->severity - y->severity;
    int c = strcmp(x->file, y->file);
    return c ? c : x->line - y->line;
}

void rf_sort(RfReview *r) { if (r->n > 1) qsort(r->f, (size_t)r->n, sizeof *r->f, order); }

int rf_shows(const RfFinding *f, int severity)
{
    if (severity >= RF_EVERY) return 1;
    return f->severity <= severity && f->state != RF_RESOLVED && f->state != RF_DISMISSED;
}

void rf_counts(const RfReview *r, char *out, size_t cap)
{
    int by[RF_NSEVERITY] = { 0 };
    for (int i = 0; i < r->n; i++) by[r->f[i].severity]++;
    if (!r->n) { snprintf(out, cap, "no findings"); return; }
    size_t n = (size_t)snprintf(out, cap, "%d finding%s (", r->n, r->n == 1 ? "" : "s");
    const char *sep = "";
    for (int s = 0; s < RF_NSEVERITY && n < cap; s++) {
        if (!by[s]) continue;
        n += (size_t)snprintf(out + n, cap - n, "%s%d %s", sep, by[s], k_severity[s]);
        sep = ", ";
    }
    if (n < cap) snprintf(out + n, cap - n, ")");
}

char *rf_markdown(const RfReview *r)
{
    size_t cap = 64, n = 0;
    for (int i = 0; i < r->n; i++) cap += strlen(r->f[i].file) + strlen(r->f[i].title) + strlen(r->f[i].explanation) + 128;
    char *o = malloc(cap);
    if (!o) return NULL;
    o[0] = 0;
    for (int i = 0; i < r->n; i++) {
        const RfFinding *f = &r->f[i];
        char at[64] = "";
        if (f->line && f->end_line > f->line) snprintf(at, sizeof at, ", lines %d-%d", f->line, f->end_line);
        else if (f->line) snprintf(at, sizeof at, ", line %d", f->line);
        n += (size_t)snprintf(o + n, cap - n, "%d. [%s, %s] %s%s: %s\n", i + 1, rf_severity_name(f->severity),
                              rf_category_name(f->category), f->file, at, f->title);
        if (*f->explanation) n += (size_t)snprintf(o + n, cap - n, "   %s\n", f->explanation);
    }
    return o;
}

int rf_diff_row(const char *diff, int line)
{
    if (!diff || line < 1) return -1;
    const char *p = strncmp(diff, "@@", 2) ? strstr(diff, "\n@@") : diff;
    int hunks = p != NULL, row = 0, at = 1;
    if (!p) p = diff;
    else if (*p == '\n') p++;
    while (*p) {
        if (hunks && !strncmp(p, "@@", 2)) {
            const char *plus = strchr(p, '+');
            at = plus ? atoi(plus + 1) : 1;
        } else if (*p != '-' && *p != '\\') {
            if (at == line) return row;
            at++;
        }
        const char *nl = strchr(p, '\n');
        if (!nl) break;
        p = nl + 1;
        row++;
    }
    return -1;
}

cJSON *rf_to_json(const RfReview *r)
{
    cJSON *j = cJSON_CreateObject(), *list = cJSON_AddArrayToObject(j, "findings");
    for (int i = 0; i < r->n; i++) {
        const RfFinding *f = &r->f[i];
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "file", f->file);
        cJSON_AddNumberToObject(o, "line", f->line);
        cJSON_AddNumberToObject(o, "end_line", f->end_line);
        cJSON_AddStringToObject(o, "severity", rf_severity_name(f->severity));
        cJSON_AddStringToObject(o, "category", rf_category_name(f->category));
        cJSON_AddStringToObject(o, "state", rf_state_name(f->state));
        cJSON_AddStringToObject(o, "title", f->title);
        cJSON_AddStringToObject(o, "explanation", f->explanation);
        if (f->replacement) cJSON_AddStringToObject(o, "replacement", f->replacement);
        cJSON_AddStringToObject(o, "fix_prompt", f->fix_prompt);
        cJSON_AddItemToArray(list, o);
    }
    if (r->skipped) cJSON_AddNumberToObject(j, "skipped", r->skipped);
    if (r->text) cJSON_AddStringToObject(j, "text", r->text);
    return j;
}

int rf_from_json(const cJSON *j, RfReview *r)
{
    memset(r, 0, sizeof *r);
    const cJSON *list = cJSON_GetObjectItemCaseSensitive(j, "findings"), *o;
    if (!cJSON_IsArray(list)) return 0;
    cJSON_ArrayForEach(o, list) add(r, o);
    const cJSON *skipped = cJSON_GetObjectItemCaseSensitive(j, "skipped");
    if (cJSON_IsNumber(skipped) && skipped->valueint > 0) r->skipped += skipped->valueint;
    const char *text = str(j, "text");
    if (text) r->text = copy(text, strlen(text));
    return 1;
}
