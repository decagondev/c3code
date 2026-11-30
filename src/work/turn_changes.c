/* c3code work: a turn's changes where there's no git (roadmap 76). See turn_changes.h. */
#include "work/turn_changes.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

static TcFile *file_for(TcSummary *s, const char *path, size_t L)   /* its entry, new if need be; NULL past TC_MAX (still counted) */
{
    if (L >= sizeof s->f[0].path) L = sizeof s->f[0].path - 1;
    for (int i = 0; i < s->n; i++) if (strlen(s->f[i].path) == L && !strncmp(s->f[i].path, path, L)) return &s->f[i];
    s->files++;
    if (s->n >= TC_MAX) return NULL;
    TcFile *f = &s->f[s->n++];
    memcpy(f->path, path, L);
    f->path[L] = 0;
    f->add = f->del = 0;
    return f;
}

static size_t path_of(const char *p, size_t n, const char **out)   /* "a/src/x.js" or "b/src/x.js", tab-ended or not: "src/x.js" */
{
    while (n && (*p == ' ')) { p++; n--; }
    if (n >= 2 && (p[0] == 'a' || p[0] == 'b') && p[1] == '/') { p += 2; n -= 2; }
    size_t k = 0;
    while (k < n && p[k] != '\t' && p[k] != '\r') k++;
    while (k && p[k - 1] == ' ') k--;
    *out = p;
    return k;
}

static int hunk_len(const char *p, char which)   /* "@@ -1,3 +1,4 @@": the old (-) or new (+) side's line count (1 if not given) */
{
    const char *q = strchr(p, which);
    if (!q) return 0;
    q++;
    while (*q >= '0' && *q <= '9') q++;
    if (*q != ',') return 1;
    int n = 0;
    for (q++; *q >= '0' && *q <= '9'; q++) n = n * 10 + (*q - '0');
    return n;
}

int tc_from_diff(const char *diff, TcSummary *s)
{
    memset(s, 0, sizeof *s);
    if (!diff) return 0;
    TcFile *cur = NULL;
    int old_left = 0, new_left = 0;   /* in a hunk: its lines still to come, by its header (a removed "-- x" isn't a file's name) */
    const char *minus = NULL;
    size_t minus_n = 0;
    for (const char *p = diff; *p; ) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (old_left > 0 || new_left > 0) {
            if (n && *p == '+') { new_left--; s->add++; if (cur) cur->add++; }
            else if (n && *p == '-') { old_left--; s->del++; if (cur) cur->del++; }
            else if (n && *p == '\\') { }   /* "\ No newline at end of file" */
            else { old_left--; new_left--; }   /* context */
        } else if (n >= 4 && !strncmp(p, "--- ", 4)) { minus = p + 4; minus_n = n - 4; }
        else if (n >= 4 && !strncmp(p, "+++ ", 4)) {   /* the file: its new name, or its old one if it was deleted */
            const char *q;
            size_t L = path_of(p + 4, n - 4, &q);
            if (L == 9 && !strncmp(q, "/dev/null", 9) && minus) L = path_of(minus, minus_n, &q);
            cur = file_for(s, q, L);
        } else if (n >= 2 && !strncmp(p, "@@", 2)) { old_left = hunk_len(p, '-'); new_left = hunk_len(p, '+'); }
        if (!e) break;
        p = e + 1;
    }
    return s->files > 0;
}

int tc_from_rewind(const char *result_json, TcSummary *s)
{
    memset(s, 0, sizeof *s);
    cJSON *j = result_json ? cJSON_Parse(result_json) : NULL;
    if (!j) return 0;
    const cJSON *fc = cJSON_GetObjectItemCaseSensitive(j, "filesChanged"), *x, *ins = cJSON_GetObjectItemCaseSensitive(j, "insertions"), *del = cJSON_GetObjectItemCaseSensitive(j, "deletions");
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "canRewind")))
        cJSON_ArrayForEach(x, fc) if (cJSON_IsString(x) && *x->valuestring) { TcFile *f = file_for(s, x->valuestring, strlen(x->valuestring)); if (f) f->add = f->del = -1; }
    s->add = cJSON_IsNumber(ins) ? ins->valueint : 0;
    s->del = cJSON_IsNumber(del) ? del->valueint : 0;
    cJSON_Delete(j);
    return s->files > 0;
}

void tc_line(const TcSummary *s, char *out, size_t cap)
{
    snprintf(out, cap, "%d file%s changed, +%d \xE2\x88\x92%d", s->files, s->files == 1 ? "" : "s", s->add, s->del);
}
