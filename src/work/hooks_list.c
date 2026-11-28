/* c3code work: which hooks run (roadmap 62). See hooks_list.h. */
#include "work/hooks_list.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); }
static const cJSON *jo(const cJSON *o, const char *k) { return cJSON_GetObjectItemCaseSensitive(o, k); }

typedef struct { char *b; size_t n, cap; } Buf;
static void add(Buf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void add(Buf *b, const char *fmt, ...)
{
    va_list ap;
    for (;;) {
        va_start(ap, fmt);
        int k = vsnprintf(b->b + b->n, b->cap - b->n, fmt, ap);
        va_end(ap);
        if (k < 0) return;
        if ((size_t)k < b->cap - b->n) { b->n += (size_t)k; return; }
        size_t nc = (b->cap + (size_t)k + 1) * 2;
        char *nb = realloc(b->b, nc);
        if (!nb) return;
        b->b = nb; b->cap = nc;
    }
}

static void one_line(const char *s, char *out, size_t cap)   /* a command, on one line, in backticks' safe form */
{
    size_t k = 0;
    for (; s && *s && k + 1 < cap; s++) out[k++] = *s == '\n' || *s == '\r' ? ' ' : *s == '`' ? '\'' : *s;
    out[k] = 0;
    if (k > 160) strcpy(out + 157, "...");
}

char *hooks_claude_markdown(const char *json)
{
    cJSON *j = json ? cJSON_Parse(json) : NULL;
    const cJSON *hooks = jo(j, "hooks"), *h;
    if (!cJSON_IsArray(hooks)) { cJSON_Delete(j); return NULL; }
    Buf b = { malloc(1024), 0, 1024 };
    if (!b.b) { cJSON_Delete(j); return NULL; }
    b.b[0] = 0;
    int n = cJSON_GetArraySize(hooks), on = 0;
    cJSON_ArrayForEach(h, hooks) on += !cJSON_IsTrue(jo(h, "disabled"));
    if (!n) add(&b, "**No hooks run here** (Claude Code's own list): none is set in its settings, a plugin or the project.\n");
    else add(&b, "**Claude Code runs %d hook%s here**%s.\n", on, on == 1 ? "" : "s", n > on ? " (and some that are off)" : "");
    char ev[80] = "";
    cJSON_ArrayForEach(h, hooks) {
        const char *e = js(h, "event"), *m = js(h, "matcher"), *src = js(h, "sourceLabel"), *pl = js(h, "pluginName"), *cmd = js(h, "commandText"), *disp = js(h, "displayText"), *ty = js(h, "type");
        if (e && strcmp(e, ev)) { snprintf(ev, sizeof ev, "%s", e); add(&b, "\n### %s\n\n", e); }
        char c[200];
        one_line(cmd && *cmd ? cmd : disp, c, sizeof c);
        const cJSON *to = jo(h, "timeout");
        add(&b, "- %s%s%s`%s`%s%s%s%s%s%s%s\n", m && *m ? "`" : "", m && *m ? m : "", m && *m ? "`: " : "", c[0] ? c : (ty ? ty : "?"),
            ty && strcmp(ty, "command") ? " (" : "", ty && strcmp(ty, "command") ? ty : "", ty && strcmp(ty, "command") ? ")" : "",
            src || pl ? " \xC2\xB7 " : "", pl ? pl : src ? src : "", cJSON_IsTrue(jo(h, "disabled")) ? " \xC2\xB7 **off**" : "", "");
        if (cJSON_IsNumber(to) || cJSON_IsTrue(jo(h, "runsInBackground")) || cJSON_IsTrue(jo(h, "runsOnce"))) {
            b.n--;   /* (on the same line) */
            if (cJSON_IsNumber(to)) add(&b, " \xC2\xB7 times out after %d s", (int)to->valuedouble);
            if (cJSON_IsTrue(jo(h, "runsInBackground"))) add(&b, " \xC2\xB7 in the background");
            if (cJSON_IsTrue(jo(h, "runsOnce"))) add(&b, " \xC2\xB7 once");
            add(&b, "\n");
        }
    }
    cJSON_Delete(j);
    return b.b;
}

static const char *source_words(const char *s)
{
    if (!s) return "";
    if (!strcmp(s, "user")) return "your settings";
    if (!strcmp(s, "project")) return "the project's settings";
    if (!strcmp(s, "system")) return "this computer's settings";
    if (!strcmp(s, "plugin")) return "a plugin";
    if (!strcmp(s, "mdm") || !strncmp(s, "legacyManaged", 13) || !strncmp(s, "cloud", 5)) return "your organization's settings";
    if (!strcmp(s, "sessionFlags")) return "this session's flags";
    return s;
}

char *hooks_codex_markdown(const char *json)
{
    cJSON *j = json ? cJSON_Parse(json) : NULL;
    const cJSON *data = jo(j, "data"), *d, *h, *x;
    if (!cJSON_IsArray(data)) { cJSON_Delete(j); return NULL; }
    Buf b = { malloc(1024), 0, 1024 };
    if (!b.b) { cJSON_Delete(j); return NULL; }
    b.b[0] = 0;
    int n = 0, on = 0;
    cJSON_ArrayForEach(d, data) cJSON_ArrayForEach(h, jo(d, "hooks")) { n++; on += !cJSON_IsFalse(jo(h, "enabled")); }
    if (!n) add(&b, "**No hooks run here** (Codex's own list).\n");
    else add(&b, "**Codex runs %d hook%s here**%s.\n", on, on == 1 ? "" : "s", n > on ? " (and some that are off)" : "");
    cJSON_ArrayForEach(d, data) {
        char ev[80] = "";
        cJSON_ArrayForEach(h, jo(d, "hooks")) {
            const char *e = js(h, "eventName"), *m = js(h, "matcher"), *ht = js(h, "handlerType"), *tr = js(h, "trustStatus"), *sp = js(h, "sourcePath");
            if (e && strcmp(e, ev)) { snprintf(ev, sizeof ev, "%s", e); add(&b, "\n### %s\n\n", e); }
            char c[200] = "";
            if (ht && !strcmp(ht, "command")) one_line(js(h, "command"), c, sizeof c);
            else if (ht && !strcmp(ht, "mcpTool")) snprintf(c, sizeof c, "%.60s.%.60s (an MCP tool)", js(h, "server") ? js(h, "server") : "?", js(h, "tool") ? js(h, "tool") : "?");
            else snprintf(c, sizeof c, "(%s)", ht ? ht : "?");
            add(&b, "- %s%s%s`%s` \xC2\xB7 %s%s%s%s%s%s\n", m && *m ? "`" : "", m && *m ? m : "", m && *m ? "`: " : "", c, source_words(js(h, "source")),
                sp ? " (`" : "", sp ? sp : "", sp ? "`)" : "", cJSON_IsFalse(jo(h, "enabled")) ? " \xC2\xB7 **off**" : "",
                tr && !strcmp(tr, "untrusted") ? " \xC2\xB7 **not trusted yet: it doesn't run until you trust it**" : tr && !strcmp(tr, "modified") ? " \xC2\xB7 **changed since you trusted it: it doesn't run until you trust it again**" : "");
        }
        cJSON_ArrayForEach(x, jo(d, "errors")) add(&b, "\n**Couldn't read** `%s`: %s\n", js(x, "path") ? js(x, "path") : "?", js(x, "message") ? js(x, "message") : "");
        cJSON_ArrayForEach(x, jo(d, "warnings")) if (cJSON_GetStringValue(x)) add(&b, "\n%s\n", x->valuestring);
    }
    cJSON_Delete(j);
    return b.b;
}
