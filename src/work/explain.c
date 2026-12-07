/* c3code work: explaining a turn's changes (see explain.h). */
#include "work/explain.h"
#include "git/risk_rules.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int severity(int flags)   /* which flag matters most: a leaked secret before a lockfile */
{
    return flags & RISK_SECRET ? 6 : flags & RISK_DELETION ? 5 : flags & RISK_MIGRATION ? 4 : flags & RISK_CONFIG ? 3 : flags & RISK_TESTS ? 3 : flags & RISK_LOCKFILE ? 1 : 0;
}

static int same_file(const char *edited, const char *path)   /* "C:\\proj\\src\\a.js" is "src/a.js" */
{
    size_t le = strlen(edited), lp = strlen(path);
    if (lp > le) return 0;
    for (size_t i = 0; i < lp; i++) {
        char a = edited[le - lp + i], b = path[i];
        if (a == '\\') a = '/';
        if (b == '\\') b = '/';
        if (a != b) return 0;
    }
    return le == lp || edited[le - lp - 1] == '/' || edited[le - lp - 1] == '\\';
}

static const char *base_name(const char *p) { const char *s = strrchr(p, '/'), *b = strrchr(p, '\\'); if (b > s) s = b; return s ? s + 1 : p; }

static char *mentions(const char *path, const char *const *texts, int ntexts)   /* up to three of the agent's sentences that name the file */
{
    const char *base = base_name(path);
    size_t cap = 1024, len = 0;
    char *out = malloc(cap);
    out[0] = 0;
    int found = 0;
    for (int t = 0; t < ntexts && found < 3; t++) {
        const char *p = texts[t];
        while (p && *p && found < 3) {
            const char *e = p;
            while (*e && *e != '\n' && !(*e == '.' && (e[1] == ' ' || e[1] == '\n' || !e[1]) && !(e > p && e[-1] >= '0' && e[-1] <= '9' && e[1] >= '0'))) e++;
            size_t n = (size_t)(e - p) + (*e == '.' ? 1 : 0);
            char sent[400];
            snprintf(sent, sizeof sent, "%.*s", (int)(n < sizeof sent - 1 ? n : sizeof sent - 1), p);
            if (*base && strstr(sent, base)) {
                char *s = sent;
                while (*s == ' ' || *s == '-' || *s == '*') s++;
                if (len + strlen(s) + 4 > cap) { cap = (len + strlen(s) + 4) * 2; out = realloc(out, cap); }
                len += (size_t)snprintf(out + len, cap - len, "%s%s", found ? " " : "", s);
                found++;
            }
            p = *e ? e + 1 : e;
        }
    }
    if (!found) { free(out); return NULL; }
    return out;
}

static int by_risk(const void *a, const void *b)
{
    const ExplainFile *x = a, *y = b;
    int sx = severity(x->risk), sy = severity(y->risk);
    if (sx != sy) return sy - sx;
    return (y->add + y->del) - (x->add + x->del);   /* then the biggest */
}

int explain_build(const ExplainChange *ch, int n, const char *const *edited, int nedited, const char *const *texts, int ntexts, Explanation *e)
{
    memset(e, 0, sizeof *e);
    e->f = calloc((size_t)(n ? n : 1), sizeof *e->f);
    for (int i = 0; i < n; i++) {
        ExplainFile *f = &e->f[e->n++];
        snprintf(f->path, sizeof f->path, "%s", ch[i].path);
        f->add = ch[i].add; f->del = ch[i].del; f->created = ch[i].created; f->deleted = ch[i].deleted;
        for (int k = 0; k < nedited; k++) if (edited[k] && same_file(edited[k], ch[i].path)) f->edits++;
        f->risk = risk_flags(ch[i].path, ch[i].diff, ch[i].deleted, f->risk_why, sizeof f->risk_why);
        f->words = mentions(ch[i].path, texts, ntexts);
        e->add += f->add;
        e->del += f->del;
    }
    qsort(e->f, (size_t)e->n, sizeof *e->f, by_risk);
    if (ntexts && texts[ntexts - 1] && *texts[ntexts - 1]) {   /* its last message, the first paragraph */
        const char *s = texts[ntexts - 1], *end = strstr(s, "\n\n");
        size_t L = end ? (size_t)(end - s) : strlen(s);
        if (L > 600) L = 600;
        e->summary = malloc(L + 4);
        memcpy(e->summary, s, L);
        strcpy(e->summary + L, L == 600 ? "\xE2\x80\xA6" : "");
    }
    return e->n;
}

char *explain_markdown(const Explanation *e)
{
    size_t cap = 512, len = 0;
    for (int i = 0; i < e->n; i++) cap += strlen(e->f[i].path) + 400 + (e->f[i].words ? strlen(e->f[i].words) : 0);
    if (e->summary) cap += strlen(e->summary);
    char *m = malloc(cap);
    if (!e->n) { snprintf(m, cap, "Nothing changed in this turn."); return m; }
    len = (size_t)snprintf(m, cap, "**%d file%s changed** (+%d \xE2\x88\x92%d)%s\n", e->n, e->n == 1 ? "" : "s", e->add, e->del, e->n > 1 ? ", riskiest first." : ".");
    if (e->summary) len += (size_t)snprintf(m + len, cap - len, "\n**In the agent's words:** %s\n", e->summary);
    for (int i = 0; i < e->n; i++) {
        const ExplainFile *f = &e->f[i];
        len += (size_t)snprintf(m + len, cap - len, "\n### %s", f->path);
        if (f->risk) len += (size_t)snprintf(m + len, cap - len, " \xC2\xB7 \xE2\x9A\xA0 %s", risk_label(f->risk));
        len += (size_t)snprintf(m + len, cap - len, "\n\n");
        if (f->deleted) len += (size_t)snprintf(m + len, cap - len, "Deleted (%d lines)", f->del);
        else if (f->created) len += (size_t)snprintf(m + len, cap - len, "Created (%d lines)", f->add);
        else len += (size_t)snprintf(m + len, cap - len, "+%d \xE2\x88\x92%d", f->add, f->del);
        if (f->edits) len += (size_t)snprintf(m + len, cap - len, " \xC2\xB7 %d edit%s this turn", f->edits, f->edits == 1 ? "" : "s");
        else len += (size_t)snprintf(m + len, cap - len, " \xC2\xB7 not edited by the agent this turn");
        len += (size_t)snprintf(m + len, cap - len, "\n");
        if (f->risk && f->risk_why[0]) len += (size_t)snprintf(m + len, cap - len, "\n**Risk:** %s\n", f->risk_why);
        if (f->words) len += (size_t)snprintf(m + len, cap - len, "\n> %s\n", f->words);
    }
    return m;
}

void explain_free(Explanation *e) { for (int i = 0; i < e->n; i++) free(e->f[i].words); free(e->f); free(e->summary); memset(e, 0, sizeof *e); }

const char *explain_walk_prompt(void)   /* (roadmap 133: the desktop's, and c3code-server's) */
{
    return "Walk me through the changes you made in your last turn, file by file and hunk by hunk: what each change does and "
           "why. Point out anything you're unsure about, anything you couldn't test, and anything I should check by hand.";
}
