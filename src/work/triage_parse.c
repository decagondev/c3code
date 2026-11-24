/* c3code work: ticket triage text in and out (see triage_parse.h). */
#include "work/triage_parse.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dupn(const char *s, size_t n) { char *r = malloc(n + 1); memcpy(r, s, n); r[n] = 0; return r; }
static void push(char ***v, int *n, char *s) { *v = realloc(*v, (size_t)(*n + 1) * sizeof **v); (*v)[(*n)++] = s; }

int triage_split(const char *text, char ***out)
{
    *out = NULL;
    int n = 0, auto_id = 1;
    if (!text) return 0;
    int blocks = strstr(text, "\n---") || strstr(text, "\n\n");
    const char *q = text;
    while (q && *q) {
        const char *end = blocks ? strstr(q, "\n---") : strchr(q, '\n');
        const char *end2 = blocks ? strstr(q, "\n\n") : NULL;
        int by_blank = 0;
        if (blocks && end2 && (!end || end2 < end)) { end = end2; by_blank = 1; }
        size_t len = end ? (size_t)(end - q) : strlen(q);
        while (len && (q[len - 1] == '\r' || q[len - 1] == ' ')) len--;
        const char *t = q;
        while (len && (*t == '\n' || *t == '\r' || *t == ' ' || *t == '-')) { t++; len--; }
        if (len) {
            char *keep;
            if (*t == '#') keep = dupn(t, len);
            else { keep = malloc(len + 16); int k = snprintf(keep, 16, "#T%d ", auto_id++); memcpy(keep + k, t, len); keep[k + len] = 0; }
            push(out, &n, keep);
        }
        if (!end) break;
        q = end + (by_blank ? 2 : blocks ? 4 : 1);
        while (*q == '-' || *q == '\n' || *q == '\r') q++;
    }
    return n;
}

int triage_results(const char *reply, char ***out)
{
    *out = NULL;
    int n = 0;
    if (!reply) return 0;
    for (const char *q = reply; *q; ) {
        const char *nl = strchr(q, '\n');
        size_t len = nl ? (size_t)(nl - q) : strlen(q);
        char *line = dupn(q, len);
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (*s == '{') {
            cJSON *j = cJSON_Parse(s);
            cJSON *id = j ? cJSON_GetObjectItemCaseSensitive(j, "id") : NULL;
            if (cJSON_IsNumber(id)) {   /* "id": 12 -> "12" */
                char b[24];
                snprintf(b, sizeof b, "%d", id->valueint);
                cJSON_ReplaceItemInObject(j, "id", cJSON_CreateString(b));
                id = cJSON_GetObjectItemCaseSensitive(j, "id");
            }
            if (cJSON_IsString(id)) push(out, &n, cJSON_PrintUnformatted(j));
            cJSON_Delete(j);
        }
        free(line);
        if (!nl) break;
        q = nl + 1;
    }
    return n;
}

int triage_priority_rank(const char *p) { return p && p[0] == 'P' && p[1] >= '0' && p[1] <= '3' ? p[1] - '0' : 9; }

void triage_free(char **v, int n) { for (int i = 0; i < n; i++) free(v[i]); free(v); }
