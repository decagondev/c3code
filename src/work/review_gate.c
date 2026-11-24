/* c3code work: the review gate (see review_gate.h) */
#include "work/review_gate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define RG_AGENTS_CAP 3000
#define RG_NEW_CAP 1000
#define RG_DIFF_CAP 20000

static int blank(const char *s) { while (s && *s) { if (!isspace((unsigned char)*s)) return 0; s++; } return 1; }

int review_gate_needed(const char *diff, const char *untracked) { return !blank(diff) || !blank(untracked); }

char *review_gate_prompt(const char *agents_md, const char *untracked, const char *diff)
{
    size_t dl = diff ? strlen(diff) : 0;
    size_t cap = RG_AGENTS_CAP + RG_NEW_CAP + RG_DIFF_CAP + 1200;
    char *o = malloc(cap);
    if (!o) return NULL;
    snprintf(o, cap,
        "Review these changes before they are committed. Check them against the project's rules (AGENTS.md below) and for bugs, "
        "missing error handling, leftover debugging and anything a careful reviewer would block. Don't change any files.\n\n"
        "Your first line must be exactly APPROVE or CHANGES. With CHANGES, list each problem on its own line as "
        "\"- file:line: what's wrong and why\", most serious first. Nothing else.\n\n"
        "AGENTS.md:\n%.*s\n\nNew files:\n%.*s\n\nThe diff%s:\n%.*s\n",
        RG_AGENTS_CAP, !blank(agents_md) ? agents_md : "(none)",
        RG_NEW_CAP, !blank(untracked) ? untracked : "(none)",
        dl > RG_DIFF_CAP ? " (its first 20,000 characters: it's longer; say so if what's cut could matter)" : "",
        RG_DIFF_CAP, diff ? diff : "");
    return o;
}

static char *trimmed(const char *s, size_t n)
{
    while (n && isspace((unsigned char)*s)) { s++; n--; }
    while (n && isspace((unsigned char)s[n - 1])) n--;
    char *o = malloc(n + 1);
    if (!o) return NULL;
    memcpy(o, s, n);
    o[n] = 0;
    return o;
}

void review_gate_parse(const char *reply, RgVerdict *v)
{
    memset(v, 0, sizeof *v);
    for (const char *p = reply; p && *p; ) {
        const char *nl = strchr(p, '\n'), *q = p;
        while (*q == ' ' || *q == '\t' || *q == '*' || *q == '`' || *q == '#' || *q == '>') q++;
        int a = !strncmp(q, "APPROVE", 7), c = !strncmp(q, "CHANGES", 7);
        int end = 7 + (a && q[7] == 'D');   /* APPROVED counts too; CHANGESET and the like don't */
        if ((a || c) && !isalpha((unsigned char)q[end])) {
            v->verdict = a ? RG_APPROVE : RG_CHANGES;
            if (c) {
                const char *rest = q + end;   /* findings may start on the verdict's own line ("CHANGES: ...") */
                while (*rest == '*' || *rest == '`' || *rest == ':' || *rest == ' ' || *rest == '\t' || *rest == '.' || *rest == '\r') rest++;
                v->findings = trimmed(rest, strlen(rest));
            }
            break;
        }
        p = nl ? nl + 1 : NULL;
    }
    if (v->verdict == RG_NONE && reply) v->findings = trimmed(reply, strlen(reply));
    for (const char *p = v->verdict == RG_CHANGES ? v->findings : NULL; p && *p; ) {
        while (*p == ' ' || *p == '\t') p++;
        if ((*p == '-' || *p == '*') && p[1] == ' ') v->nfindings++;
        else if (isdigit((unsigned char)*p)) { const char *d = p; while (isdigit((unsigned char)*d)) d++; if (*d == '.' && d[1] == ' ') v->nfindings++; }
        const char *nl = strchr(p, '\n');
        p = nl ? nl + 1 : NULL;
    }
}

void review_gate_free(RgVerdict *v) { free(v->findings); memset(v, 0, sizeof *v); }

char *review_gate_summary(const RgVerdict *v)
{
    const char *f = v->findings && *v->findings ? v->findings : "(no reply)";
    size_t cap = strlen(f) + 200;
    char *o = malloc(cap);
    if (!o) return NULL;
    if (v->verdict == RG_APPROVE) snprintf(o, cap, "Review gate: approved; committing");
    else if (v->verdict == RG_CHANGES && v->nfindings) snprintf(o, cap, "Review gate: changes requested (%d problem%s)\n%.1500s", v->nfindings, v->nfindings == 1 ? "" : "s", f);
    else if (v->verdict == RG_CHANGES) snprintf(o, cap, "Review gate: changes requested\n%.1500s", f);
    else snprintf(o, cap, "Review gate: the review didn't give a verdict\n%.1500s", f);
    return o;
}

char *review_gate_fix_message(const RgVerdict *v)
{
    const char *f = v->findings ? v->findings : "";
    size_t cap = strlen(f) + 200;
    char *o = malloc(cap);
    if (!o) return NULL;
    snprintf(o, cap, "A review of your changes found these problems; please fix them, then tell me what you changed:\n%s", f);
    return o;
}

int review_gate_choice(const char *s)
{
    if (!s) return RG_ASK;
    static const struct { const char *w; int c; } k[] = {
        { "commit", RG_COMMIT }, { "commit anyway", RG_COMMIT }, { "yes", RG_COMMIT },
        { "send", RG_SEND }, { "fix", RG_SEND }, { "send to agent", RG_SEND }, { "no", RG_SEND },
        { "neither", RG_NEITHER }, { "cancel", RG_NEITHER }, { "drop", RG_NEITHER },
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) if (!strcmp(s, k[i].w)) return k[i].c;
    return RG_ASK;
}

const char *review_gate_choice_name(int c) { return c == RG_COMMIT ? "commit" : c == RG_SEND ? "send" : c == RG_NEITHER ? "neither" : "ask"; }

const char *review_gate_choice_said(int c)
{
    return c == RG_COMMIT ? "Review gate: committing anyway, as you chose."
         : c == RG_SEND ? "Review gate: the findings went to the agent; the commit didn't happen."
         : c == RG_NEITHER ? "Review gate: the commit didn't happen; nothing was sent."
         : "Review gate: waiting for you: commit anyway, send the findings to the agent, or neither.";
}
