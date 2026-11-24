#include "app/c3.h"

/* this file's own functions */
int tri_prio(const char *p);
int cmp_tri(const void *a, const void *b);

/* c3code: work/triage.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- ticket triage: results ---------- */

void triage_collect(Loop *L, Thread *t)   /* the jsonl lines in the last reply */
{
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *r = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    char **res;
    int n2 = triage_results(r, &res);   /* work/triage_parse */
    for (int i = 0; i < n2; i++) {
        L->results = realloc(L->results, (size_t)(L->nresults + 1) * sizeof *L->results);
        L->results[L->nresults++] = res[i];
    }
    free(res);
    free(r);
    char line[120];
    snprintf(line, sizeof line, "Triaged %d of %d tickets so far.", L->nresults, L->ntickets);
    log_c3(t, "info", line);
}

int tri_prio(const char *p) { return triage_priority_rank(p); }   /* work/triage_parse */
int cmp_tri(const void *a, const void *b)   /* most urgent first */
{
    cJSON *x = cJSON_Parse(*(char *const *)a), *y = cJSON_Parse(*(char *const *)b);
    int r = tri_prio(jstr(x, "priority")) - tri_prio(jstr(y, "priority"));
    cJSON_Delete(x);
    cJSON_Delete(y);
    return r;
}

/* The tickets: pasted text (blank-line or "---" separated, or one per line), or GitHub issues via gh. */
int triage_load(Loop *L, const char *text, const wchar_t *folder)
{
    char *src = NULL;
    if (!text || !*text) {
        wchar_t cmd[] = L"gh issue list --state open --limit 40 --json number,title,body";
        DWORD code = 1;
        char *o = run_capture(cmd, folder, 4 << 20, 60000, &code);
        cJSON *arr = code == 0 && o ? cJSON_Parse(o) : NULL;
        free(o);
        const cJSON *it;
        char *b = NULL;
        size_t l = 0, c = 0;
        cJSON_ArrayForEach(it, arr) {
            const cJSON *num = cJSON_GetObjectItemCaseSensitive(it, "number");
            char head[400];
            snprintf(head, sizeof head, "#%d %s\n", cJSON_IsNumber(num) ? num->valueint : 0, jstr(it, "title") ? jstr(it, "title") : "");
            md_add(&b, &l, &c, head);
            if (jstr(it, "body")) { size_t bl = strlen(jstr(it, "body")); buf_add(&b, &l, &c, jstr(it, "body"), bl > 1500 ? 1500 : bl); }
            md_add(&b, &l, &c, "\n---\n");
        }
        cJSON_Delete(arr);
        src = b;
    } else src = xstrdup(text);
    if (!src) return 0;
    char **tk;
    int n = triage_split(src, &tk);   /* work/triage_parse */
    for (int i = 0; i < n; i++) {
        L->tickets = realloc(L->tickets, (size_t)(L->ntickets + 1) * sizeof *L->tickets);
        L->tickets[L->ntickets++] = tk[i];
    }
    free(tk);
    free(src);
    return L->ntickets;
}

void (*g_triage_ui)(Loop *L);   /* the results window: the UI sets it (ui/triage_results.c) */
void triage_show(Loop *L) { if (g_triage_ui) g_triage_ui(L); }   /* the core asks; the UI shows the results */
