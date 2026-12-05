/* c3code work: a pull request's CI checks (roadmap 105). See ci_checks.h. */
#include "work/ci_checks.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); }

int ci_parse(const char *gh_out, CiResult *r)
{
    memset(r, 0, sizeof *r);
    cJSON *arr = gh_out ? cJSON_Parse(gh_out) : NULL;
    if (!cJSON_IsArray(arr)) { cJSON_Delete(arr); return 0; }
    r->ok = 1;
    size_t fl = 0;
    const cJSON *c;
    cJSON_ArrayForEach(c, arr) {   /* as the desktop counts them (features/ci_checks) */
        const char *b = js(c, "bucket"), *nm = js(c, "name"), *link = js(c, "link");
        if (b && !strcmp(b, "pass")) r->pass++;
        else if (b && (!strcmp(b, "fail") || !strcmp(b, "cancel"))) {
            r->fail++;
            if (fl < sizeof r->failing) fl += (size_t)snprintf(r->failing + fl, sizeof r->failing - fl, "%s%s", fl ? ", " : "", nm ? nm : "?");
            const char *x = link ? strstr(link, "/actions/runs/") : NULL;
            if (x && r->nruns < 2) {
                char id[24];
                snprintf(id, sizeof id, "%.*s", (int)strspn(x + 14, "0123456789"), x + 14);
                if (id[0] && strcmp(id, r->runs[0])) snprintf(r->runs[r->nruns++], sizeof r->runs[0], "%s", id);
            }
        } else if (b && !strcmp(b, "pending")) r->pending++;
    }
    cJSON_Delete(arr);
    return 1;
}

void ci_summary(const CiResult *r, const char *gh_out, char *out, size_t cap)
{
    if (!r->ok) {
        snprintf(out, cap, "CI: %.300s", gh_out && *gh_out ? gh_out : "gh isn't installed or isn't signed in");
        for (char *c = out; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
        size_t L = strlen(out);
        while (L && out[L - 1] == ' ') out[--L] = 0;
    } else if (r->fail) snprintf(out, cap, "CI: %d failing (%s), %d passed, %d pending", r->fail, r->failing, r->pass, r->pending);
    else if (r->pending) snprintf(out, cap, "CI: %d passed, %d still running", r->pass, r->pending);
    else snprintf(out, cap, "CI: all %d checks passed", r->pass);
}

char *ci_fix_message(const CiResult *r, char *const *logs)
{
    if (!r->ok || !r->fail) return NULL;
    size_t cap = 4096, len = 0;
    char *m = malloc(cap);
    if (!m) return NULL;
    len = (size_t)snprintf(m, cap, "The CI checks on this branch's pull request are failing: %s.\n", r->failing);
    for (int k = 0; k < r->nruns; k++) {
        if (!logs || !logs[k]) continue;
        size_t need = len + strlen(logs[k]) + 120;
        if (need > cap) { cap = need * 2; m = realloc(m, cap); }
        len += (size_t)snprintf(m + len, cap - len, "\nThe end of the failed log (run %s):\n```\n%s\n```\n", r->runs[k], logs[k]);
    }
    if (len + 200 > cap) { cap = len + 200; m = realloc(m, cap); }
    snprintf(m + len, cap - len, "\nPlease find the cause, fix it, run the relevant checks locally, and tell me what it was.");
    return m;
}
