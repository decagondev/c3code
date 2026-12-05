/* c3code work: other people's pull requests (roadmap 107). See pull_reqs.h. */
#include "work/pull_reqs.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); }
static const char *login(const cJSON *o, const char *k) { return js(cJSON_GetObjectItemCaseSensitive(o, k), "login"); }

int pr_parse_list(const char *gh_out, PrRow *out, int max)
{
    cJSON *a = gh_out ? cJSON_Parse(gh_out) : NULL;
    if (!cJSON_IsArray(a)) { cJSON_Delete(a); return -1; }
    int n = 0;
    const cJSON *c;
    cJSON_ArrayForEach(c, a) {
        if (n == max) break;
        PrRow *r = &out[n++];
        memset(r, 0, sizeof *r);
        const cJSON *num = cJSON_GetObjectItemCaseSensitive(c, "number");
        r->number = cJSON_IsNumber(num) ? num->valueint : 0;
        snprintf(r->title, sizeof r->title, "%s", js(c, "title") ? js(c, "title") : "");
        snprintf(r->author, sizeof r->author, "%s", login(c, "author") ? login(c, "author") : "");
        snprintf(r->branch, sizeof r->branch, "%s", js(c, "headRefName") ? js(c, "headRefName") : "");
        snprintf(r->decision, sizeof r->decision, "%s", js(c, "reviewDecision") ? js(c, "reviewDecision") : "");
        snprintf(r->url, sizeof r->url, "%s", js(c, "url") ? js(c, "url") : "");
        r->draft = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(c, "isDraft"));
    }
    cJSON_Delete(a);
    return n;
}

const char *pr_decision_words(const char *d)
{
    return !d ? "" : !strcmp(d, "APPROVED") ? "approved" : !strcmp(d, "CHANGES_REQUESTED") ? "changes requested" : !strcmp(d, "REVIEW_REQUIRED") ? "review required" : "";
}

static void add(char **b, size_t *len, size_t *cap, const char *s)
{
    size_t k = strlen(s);
    if (*len + k + 1 > *cap) { *cap = (*len + k + 1) * 2; *b = realloc(*b, *cap); }
    memcpy(*b + *len, s, k + 1);
    *len += k;
}

char *pr_tasks(const char *view_json, const char *lines_json, int *n)   /* as the desktop numbers them (features/pull_requests) */
{
    cJSON *v = view_json ? cJSON_Parse(view_json) : NULL, *ln = lines_json ? cJSON_Parse(lines_json) : NULL;
    size_t len = 0, cap = 1024;
    char *t = malloc(cap), line[2400];
    int k = 0;
    t[0] = 0;
    const cJSON *c;
    cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(v, "reviews")) {
        const char *b = js(c, "body");
        if (!b || !*b) continue;
        snprintf(line, sizeof line, "%d. %s (review): %.2000s\n", ++k, login(c, "author") ? login(c, "author") : "a reviewer", b);
        add(&t, &len, &cap, line);
    }
    cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(v, "comments")) {
        const char *b = js(c, "body");
        if (!b || !*b) continue;
        snprintf(line, sizeof line, "%d. %s: %.2000s\n", ++k, login(c, "author") ? login(c, "author") : "a reviewer", b);
        add(&t, &len, &cap, line);
    }
    if (cJSON_IsArray(ln)) cJSON_ArrayForEach(c, ln) {   /* comments on lines */
        const char *b = js(c, "body"), *path = js(c, "path");
        const cJSON *l = cJSON_GetObjectItemCaseSensitive(c, "line");
        if (!b || !path) continue;
        snprintf(line, sizeof line, "%d. %s, line %d (%s): %.2000s\n", ++k, path, cJSON_IsNumber(l) ? l->valueint : 0, login(c, "user") ? login(c, "user") : "a reviewer", b);
        add(&t, &len, &cap, line);
    }
    cJSON_Delete(v);
    cJSON_Delete(ln);
    if (n) *n = k;
    if (!k) { free(t); return NULL; }
    return t;
}

char *pr_review_request(int number, const char *title, const char *author)
{
    size_t cap = strlen(title ? title : "") + strlen(author ? author : "") + 700;
    char *m = malloc(cap);
    snprintf(m, cap, "Review pull request #%d, \"%s\" by %s; you're on its branch. Look at what it changes against the branch it targets "
             "(`gh pr diff %d` shows the diff): bugs, missing tests, risky or unclear changes, and anything that doesn't do what the title says. "
             "List your findings with file and line, most important first, and say what you'd change. Don't change any files.",
             number, title ? title : "", author && *author ? author : "its author", number);
    return m;
}

char *pr_address_request(int number, const char *title, const char *tasks)
{
    size_t cap = strlen(title ? title : "") + strlen(tasks ? tasks : "") + 600;
    char *m = malloc(cap);
    snprintf(m, cap, "Address the review comments on pull request #%d, \"%s\"; you're on its branch. Work through each one, then commit "
             "and summarise what you changed for each:\n\n%s", number, title ? title : "", tasks ? tasks : "");
    return m;
}
