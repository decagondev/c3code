/* c3code: work/away_digest.c. "While you were away" as Markdown (roadmap 123; the desktop's features/digest before). */
#include "work/away_digest.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char *b; size_t l, c; } ABuf;
static void ab_add(ABuf *a, const char *s)
{
    size_t n = strlen(s);
    if (a->l + n + 1 > a->c) { size_t nc = (a->c ? a->c * 2 : 512); while (nc < a->l + n + 1) nc *= 2; char *nb = realloc(a->b, nc); if (!nb) return; a->b = nb; a->c = nc; }
    memcpy(a->b + a->l, s, n + 1);
    a->l += n;
}
static void away_first_line(const char *s, char *out, size_t cap, size_t max)   /* the first line with something on it, cut short */
{
    while (*s == '\n' || *s == '\r' || *s == ' ') s++;
    size_t n = strcspn(s, "\r\n");
    if (n > max) n = max;
    if (n >= cap) n = cap - 1;
    memcpy(out, s, n);
    out[n] = 0;
    if (strlen(s) > n && s[n] != '\n' && s[n] != '\r' && n + 4 < cap) { while (n && ((unsigned char)out[n - 1] & 0xC0) == 0x80) n--; if (n && (unsigned char)out[n - 1] >= 0xC0) n--; strcpy(out + n, "\xE2\x80\xA6"); }
}
static const char *away_str(const cJSON *j, const char *k) { const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, k)); return v ? v : ""; }

char *away_digest(const AwayThread *t, int n, long long since, long long now, const char *hint, AwayCounts *out)
{
    AwayCounts k = { 0, 0, 0 };
    ABuf nb = { 0 }, fb = { 0 }, pb = { 0 }, md = { 0 };
    char line[1400];
    for (int i = 0; i < n; i++) {
        const char *title = t[i].title ? t[i].title : "", *agent = t[i].agent ? t[i].agent : "";
        if (t[i].waits) {
            char what[300];
            away_first_line(t[i].what ? t[i].what : "", what, sizeof what, 120);
            snprintf(line, sizeof line, "- **%s** (%s): %s `%s`\n", title, agent, t[i].waits == AWAY_QUESTION ? "has a question:" : t[i].waits == AWAY_EDIT ? "wants to edit" : "wants to run", what);
            ab_add(&nb, line);
            k.needs++;
        }
        int turns = 0, errors = 0;
        char changes[300] = "", err[300] = "";
        for (int j = 0; j < t[i].nlines; j++) {
            const char *v = t[i].lines[j], *p = v ? strstr(v, "\"c3ts\":") : NULL;
            if (!p || atoll(p + 7) < since) continue;
            if (strstr(v, "\"c3\":\"done\"") || strstr(v, "\"type\":\"result\"")) turns++;   /* c3code's "done", or Claude's own result */
            if (!strstr(v, "\"c3\":\"changes\"") && !strstr(v, "\"c3\":\"error\"") && !(strstr(v, "\"c3\":\"shell\"") && strstr(v, "\"exit\":") && !strstr(v, "\"exit\":0"))) continue;
            cJSON *o = cJSON_Parse(v);
            if (o && *away_str(o, "text")) {
                if (!strcmp(away_str(o, "c3"), "changes")) snprintf(changes, sizeof changes, "%s", away_str(o, "text"));
                else if (!strcmp(away_str(o, "c3"), "shell")) {   /* "`cmd` failed (exit 1): the last line of its output" */
                    errors++;
                    const char *tx = away_str(o, "text");
                    size_t tl = strlen(tx);
                    while (tl && (tx[tl - 1] == '\n' || tx[tl - 1] == '\r' || tx[tl - 1] == ' ')) tl--;
                    size_t st = tl;
                    while (st && tx[st - 1] != '\n') st--;
                    char last[200], cmdl[160];
                    snprintf(last, sizeof last, "%.*s", (int)(tl - st < 120 ? tl - st : 120), tx + st);
                    away_first_line(away_str(o, "cmd"), cmdl, sizeof cmdl, 60);
                    const cJSON *ex = cJSON_GetObjectItemCaseSensitive(o, "exit");
                    snprintf(err, sizeof err, "`%.80s` failed (exit %d): %.150s", cmdl, cJSON_IsNumber(ex) ? ex->valueint : 1, last);
                } else { errors++; away_first_line(away_str(o, "text"), err, sizeof err, 140); }
            }
            cJSON_Delete(o);
        }
        if (turns) {
            snprintf(line, sizeof line, "- **%s** (%s): %d turn%s%s%.300s", title, agent, turns, turns == 1 ? "" : "s", changes[0] ? " \xC2\xB7 " : "", changes);
            ab_add(&fb, line);
            if (t[i].spent >= 0.005) { snprintf(line, sizeof line, " \xC2\xB7 $%.2f", t[i].spent); ab_add(&fb, line); }
            ab_add(&fb, "\n");
            k.finished++;
        }
        if (errors) { snprintf(line, sizeof line, "- **%s**: %s\n", title, err); ab_add(&pb, line); k.problems++; }
    }
    if (out) *out = k;
    if (!k.needs && !k.finished && !k.problems) { free(nb.b); free(fb.b); free(pb.b); return NULL; }
    snprintf(line, sizeof line, "# While you were away (%d min)\n\n", (int)((now - since) / 60));
    ab_add(&md, line);
    if (k.needs) { snprintf(line, sizeof line, "## Needs you (%d)\n\n", k.needs); ab_add(&md, line); ab_add(&md, nb.b); if (hint && *hint) { ab_add(&md, "\n"); ab_add(&md, hint); ab_add(&md, "\n"); } ab_add(&md, "\n"); }
    if (k.problems) { snprintf(line, sizeof line, "## Problems (%d)\n\n", k.problems); ab_add(&md, line); ab_add(&md, pb.b); ab_add(&md, "\n"); }
    if (k.finished) { snprintf(line, sizeof line, "## Done (%d)\n\n", k.finished); ab_add(&md, line); ab_add(&md, fb.b); }
    free(nb.b); free(fb.b); free(pb.b);
    return md.b;
}
