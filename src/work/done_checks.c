/* c3code work: a definition of done (see done_checks.h). */
#include "work/done_checks.h"
#include "git/git_core.h"
#include "platform/platform.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int done_parse(const char *json, DoneDef *d)
{
    memset(d, 0, sizeof *d);
    cJSON *j = json ? cJSON_Parse(json) : NULL;
    if (!j) { snprintf(d->error, sizeof d->error, "done.json isn't valid JSON"); return 0; }
    const cJSON *c, *fr = cJSON_GetObjectItemCaseSensitive(j, "fix_rounds");
    d->fix_rounds = cJSON_IsNumber(fr) ? fr->valueint : 0;
    if (d->fix_rounds < 0) d->fix_rounds = 0;
    if (d->fix_rounds > 5) d->fix_rounds = 5;   /* a bound: a stubborn failure shouldn't burn money for ever */
    int ok = 1;
    cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(j, "checks")) {
        const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(c, "name")), *run = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(c, "run"));
        if (!name || !*name || !run || !*run || strchr(run, '\n')) { snprintf(d->error, sizeof d->error, "every check needs a name and a run line (one line)"); ok = 0; break; }
        if (d->n == DONE_MAX) { snprintf(d->error, sizeof d->error, "at most %d checks", DONE_MAX); ok = 0; break; }
        DoneCheck *k = &d->c[d->n++];
        snprintf(k->name, sizeof k->name, "%s", name);
        snprintf(k->run, sizeof k->run, "%s", run);
        const cJSON *to = cJSON_GetObjectItemCaseSensitive(c, "timeout");
        k->timeout_s = cJSON_IsNumber(to) && to->valueint > 0 ? to->valueint : 600;
    }
    if (ok && !d->n) { snprintf(d->error, sizeof d->error, "done.json has no checks"); ok = 0; }
    cJSON_Delete(j);
    return ok;
}

int done_load(const char *folder, DoneDef *d)
{
    memset(d, 0, sizeof *d);
    char top[1024], p[1200];
    if (!git_toplevel(folder, top, sizeof top)) snprintf(top, sizeof top, "%s", folder);
    snprintf(p, sizeof p, "%s/.c3code/done.json", top);
    char *j = pl_read_file(p, NULL);
    if (!j) return 0;
    int ok = done_parse(j, d);
    free(j);
    return ok ? 1 : -1;
}

static char *tail_lines(const char *s, int n)
{
    const char *e = s + strlen(s), *p = e;
    while (p > s && (p[-1] == '\n' || p[-1] == '\r' || p[-1] == ' ')) p--;   /* trailing blank lines don't count */
    const char *end = p;
    for (int k = 0; p > s; p--) if (p[-1] == '\n' && ++k == n) break;
    size_t L = (size_t)(end - p);
    char *r = malloc(L + 1);
    memcpy(r, p, L);
    r[L] = 0;
    return r;
}

int done_run(const char *folder, const DoneDef *d, const char *shell_fmt, DoneResult *r)
{
    int failed = 0;
    for (int i = 0; i < d->n; i++) {
        char cmd[800];
        snprintf(cmd, sizeof cmd, shell_fmt && *shell_fmt ? shell_fmt : "%s", d->c[i].run);
        unsigned long long a = pl_now_ms();
        int code = -1;
        char *out = pl_run(cmd, folder, NULL, 1u << 20, (unsigned)d->c[i].timeout_s * 1000u, &code);
        r[i].ran = out != NULL;
        r[i].code = out ? code : -1;
        r[i].secs = (double)(pl_now_ms() - a) / 1000.0;
        r[i].tail = tail_lines(out ? out : "(it didn't start)", 40);
        free(out);
        if (r[i].code) failed++;
    }
    return failed;
}

char *done_summary(const DoneDef *d, const DoneResult *r)
{
    size_t cap = 64 + (size_t)d->n * 96, len = 0;
    char *s = malloc(cap);
    s[0] = 0;
    for (int i = 0; i < d->n; i++) {
        if (r[i].code == 0) len += (size_t)snprintf(s + len, cap - len, "%s\xE2\x9C\x93 %s %.1fs", i ? " \xC2\xB7 " : "", d->c[i].name, r[i].secs);
        else len += (size_t)snprintf(s + len, cap - len, "%s\xE2\x9C\x97 %s (%s %d)", i ? " \xC2\xB7 " : "", d->c[i].name, r[i].ran ? "exit" : "didn't start", r[i].code);
    }
    return s;
}

char *done_report(const DoneDef *d, const DoneResult *r)
{
    size_t cap = 400, len = 0;
    for (int i = 0; i < d->n; i++) if (r[i].code) cap += strlen(r[i].tail) + strlen(d->c[i].run) + 120;
    char *s = malloc(cap);
    len = (size_t)snprintf(s, cap, "The project's definition of done isn't met yet. Fix what fails below, then stop (the checks run again after your turn).\n");
    for (int i = 0; i < d->n; i++) if (r[i].code)
        len += (size_t)snprintf(s + len, cap - len, "\n%s failed: `%s` (exit %d)\n```\n%s\n```\n", d->c[i].name, d->c[i].run, r[i].code, r[i].tail);
    return s;
}

void done_results_free(DoneResult *r, int n) { for (int i = 0; i < n; i++) { free(r[i].tail); r[i].tail = NULL; } }

void done_from_command(DoneDef *d, const char *cmd)   /* the project's test command as the one check (roadmap 113) */
{
    memset(d, 0, sizeof *d);
    d->n = 1;
    snprintf(d->c[0].name, sizeof d->c[0].name, "tests");
    snprintf(d->c[0].run, sizeof d->c[0].run, "%s", cmd ? cmd : "");
    d->c[0].timeout_s = 600;
}

char *done_command_words(const DoneDef *d, const DoneResult *r)   /* the test command's result, as the desktop has always said it */
{
    const char *tail = r[0].tail ? r[0].tail : "";
    size_t cap = strlen(d->c[0].run) + strlen(tail) + 120;
    char *m = malloc(cap);
    if (!m) return NULL;
    if (!r[0].code) snprintf(m, cap, "Tests passed (%s, %.1fs)", d->c[0].run, r[0].secs);
    else snprintf(m, cap, "Tests failed (%s, exit %d, %.1fs):\n%s", d->c[0].run, r[0].code, r[0].secs, tail);
    return m;
}
