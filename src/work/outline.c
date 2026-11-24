/* c3code work: an outline of a long thread (see outline.h). */
#include "work/outline.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }

static void first_line(const char *s, char *out, size_t cap)
{
    while (*s == ' ' || *s == '\n') s++;
    size_t k = 0;
    while (s[k] && s[k] != '\n' && k + 1 < cap) k++;
    if (s[k] && s[k] != '\n' && cap > 4) { k = cap - 4; memcpy(out, s, k); strcpy(out + k, "\xE2\x80\xA6"); return; }
    memcpy(out, s, k);
    out[k] = 0;
}

static void add_result(OutlineTurn *t, const char *piece)
{
    size_t L = strlen(t->result);
    snprintf(t->result + L, sizeof t->result - L, "%s%s", L ? " \xC2\xB7 " : "", piece);
}

static int is_decision(const char *s)   /* the agent stating a choice, in its own words */
{
    static const char *marks[] = { "I'll ", "I will ", "I decided", "I chose", "I'm going to", "going with", "instead of", "Decision:", "I opted", "rather than" };
    for (size_t i = 0; i < sizeof marks / sizeof marks[0]; i++) if (strstr(s, marks[i])) return 1;
    return 0;
}

static void decisions_from(OutlineTurn *t, const char *text)
{
    const char *p = text;
    while (*p && t->ndec < 2) {
        const char *e = p;
        while (*e && *e != '\n' && !(*e == '.' && (e[1] == ' ' || e[1] == '\n' || !e[1]))) e++;
        size_t n = (size_t)(e - p) + (*e == '.' ? 1 : 0);
        char sent[220];
        snprintf(sent, sizeof sent, "%.*s", (int)(n < sizeof sent - 1 ? n : sizeof sent - 1), p);
        char *s = sent;
        while (*s == ' ' || *s == '-' || *s == '*') s++;
        if (strlen(s) > 12 && is_decision(s)) snprintf(t->decision[t->ndec++], sizeof t->decision[0], "%s", s);
        p = *e ? e + 1 : e;
    }
}

int outline_build(char **lines, int n, OutlineTurn *out, int max)
{
    int k = -1;
    for (int i = 0; i < n; i++) {
        cJSON *j = cJSON_Parse(lines[i]);
        if (!j) continue;
        const char *c3 = js(j, "c3"), *type = js(j, "type"), *text = js(j, "text");
        if (c3 && !strcmp(c3, "user") && text) {   /* a turn starts */
            if (k + 1 < max) { k++; memset(&out[k], 0, sizeof out[k]); out[k].line = i; first_line(text, out[k].request, sizeof out[k].request); }
        } else if (k >= 0) {
            OutlineTurn *t = &out[k];
            if (c3 && !strcmp(c3, "changes") && text) add_result(t, text);
            else if (c3 && !strcmp(c3, "error") && text) { char l[120]; first_line(text, l, sizeof l); add_result(t, l); t->failed = 1; }
            else if (c3 && !strcmp(c3, "info") && text && (!strncmp(text, "Done:", 5) || !strncmp(text, "Tests passed", 12))) { char l[120]; first_line(text, l, sizeof l); add_result(t, l); }
            else if (c3 && !strcmp(c3, "text") && text) decisions_from(t, text);
            else if (type && !strcmp(type, "assistant") && !js(j, "parent_tool_use_id")) {
                const cJSON *b;
                cJSON_ArrayForEach(b, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "message"), "content"))
                    if (js(b, "type") && !strcmp(js(b, "type"), "text") && js(b, "text")) decisions_from(t, js(b, "text"));
            } else if (type && !strcmp(type, "result") && js(j, "subtype") && strcmp(js(j, "subtype"), "success")) { add_result(t, "the turn ended with an error"); t->failed = 1; }
        }
        cJSON_Delete(j);
    }
    return k + 1;
}

char *outline_markdown(const OutlineTurn *t, int n)
{
    size_t cap = 256 + (size_t)n * 1000, len = 0;
    char *m = malloc(cap);
    len += (size_t)snprintf(m, cap, "**%d request%s** in this thread.\n", n, n == 1 ? "" : "s");
    for (int i = 0; i < n; i++) {
        len += (size_t)snprintf(m + len, cap - len, "\n%d. **%s**\n", i + 1, t[i].request);
        if (t[i].result[0]) len += (size_t)snprintf(m + len, cap - len, "   %s%s\n", t[i].failed ? "\xE2\x9C\x97 " : "", t[i].result);
        for (int d = 0; d < t[i].ndec; d++) len += (size_t)snprintf(m + len, cap - len, "   > %s\n", t[i].decision[d]);
    }
    return m;
}
