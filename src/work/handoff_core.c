/* c3code work: handoff notes (see handoff_core.h). */
#include "work/handoff_core.h"
#include "git/git_core.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const char *const k_handoff_parts[4] = { "What was done", "Decisions", "Open questions", "Next steps" };

void handoff_init(Handoff *h, const char *title, const char *author, const char *recipient, const char *date, const char *folder)
{
    memset(h, 0, sizeof *h);
    snprintf(h->title, sizeof h->title, "%s", title && *title ? title : "New thread");
    snprintf(h->author, sizeof h->author, "%s", author && *author ? author : "someone");
    snprintf(h->recipient, sizeof h->recipient, "%s", recipient ? recipient : "");
    snprintf(h->date, sizeof h->date, "%s", date ? date : "");
    const char *f = folder ? folder : "", *b = f;
    size_t L = strlen(f);
    while (L && (f[L - 1] == '/' || f[L - 1] == '\\')) L--;   /* its last part: the project's name */
    for (size_t i = 0; i < L; i++) if (f[i] == '/' || f[i] == '\\') b = f + i + 1;
    snprintf(h->project, sizeof h->project, "%.*s", (int)(f + L - b), b);
}

int handoff_add_thread(Handoff *h, int id, const char *title, const char *branch, const char *link)
{
    if (h->nth >= HANDOFF_THREADS) return 0;
    HandoffThread *t = &h->th[h->nth++];
    t->id = id;
    snprintf(t->title, sizeof t->title, "%s", title && *title ? title : "New thread");
    snprintf(t->branch, sizeof t->branch, "%s", branch ? branch : "");
    snprintf(t->link, sizeof t->link, "%s", link ? link : "");
    return 1;
}

int handoff_commits_parse(Handoff *h, const char *log)
{
    for (const char *p = log; p && *p && h->nc < HANDOFF_COMMITS;) {
        const char *e = strchr(p, '\n'), *tab = strchr(p, '\t');
        if (!e) e = p + strlen(p);
        if (tab && tab < e && tab > p) {
            HandoffCommit *c = &h->c[h->nc++];
            snprintf(c->sha, sizeof c->sha, "%.*s", (int)(tab - p), p);
            size_t sl = (size_t)(e - tab - 1);
            while (sl && (tab[sl] == '\r')) sl--;
            snprintf(c->subject, sizeof c->subject, "%.*s", (int)sl, tab + 1);
        }
        p = *e ? e + 1 : e;
    }
    return h->nc;
}

int handoff_commits(Handoff *h, const char *folder, const char *base, long long since)
{
    int code;
    char *o;
    if (base && *base) o = git_run(folder, NULL, &code, "log --no-color -n %d --format=%%h%%x09%%s %s..HEAD", HANDOFF_COMMITS, base);
    else if (since > 0) o = git_run(folder, NULL, &code, "log --no-color -n %d --format=%%h%%x09%%s --since=@%lld", HANDOFF_COMMITS, since);
    else o = git_run(folder, NULL, &code, "log --no-color -n %d --format=%%h%%x09%%s --since=1.week", HANDOFF_COMMITS);
    int n = code == 0 ? handoff_commits_parse(h, o) : 0;
    free(o);
    return n;
}

static void add(char **b, size_t *len, size_t *cap, const char *s, size_t n)
{
    if (*len + n + 1 > *cap) { *cap = (*len + n + 1) * 2; *b = realloc(*b, *cap); }
    memcpy(*b + *len, s, n);
    *len += n;
    (*b)[*len] = 0;
}
static void adds(char **b, size_t *len, size_t *cap, const char *s) { add(b, len, cap, s, strlen(s)); }

char *handoff_prompt(const Handoff *h, const char *conversation)
{
    char *b = NULL, line[600];
    size_t len = 0, cap = 0;
    if (h->recipient[0]) snprintf(line, sizeof line, "%s, a teammate who hasn't seen this thread and will carry the work on", h->recipient);
    else snprintf(line, sizeof line, "whoever picks this work up next (it may be %s a week from now, with the details forgotten)", h->author);
    adds(&b, &len, &cap, "Write a handoff note about the work in this conversation, for ");
    adds(&b, &len, &cap, line);
    adds(&b, &len, &cap, ". Read only: don't change any files.\n\n"
                         "Reply in Markdown with exactly these four parts, each under its own heading:\n"
                         "## What was done\n(what was built or fixed, and where: files, commands, what passes)\n"
                         "## Decisions\n(what was chosen and why; what was tried or turned down)\n"
                         "## Open questions\n(what isn't settled or known yet; \"None.\" if nothing)\n"
                         "## Next steps\n(concrete steps, in order)\n\n"
                         "Be brief and specific. Don't add links or a title: c3code adds the threads and the commits.\n");
    if (h->nc) {
        adds(&b, &len, &cap, "\nThe commits:\n");
        for (int i = 0; i < h->nc; i++) { snprintf(line, sizeof line, "- %s %s\n", h->c[i].sha, h->c[i].subject); adds(&b, &len, &cap, line); }
    }
    const char *md = conversation ? conversation : "";
    size_t L = strlen(md), keep = 14000;
    adds(&b, &len, &cap, L > keep ? "\nThe conversation (its last part):\n---\n" : "\nThe conversation:\n---\n");
    adds(&b, &len, &cap, L > keep ? md + L - keep : md);
    adds(&b, &len, &cap, "\n---\n");
    return b;
}

/* where a part starts in the reply (its heading line) and its body; 0 if it hasn't the part */
static int find_part(const char *reply, const char *name, const char **body, size_t *blen)
{
    size_t nl = strlen(name);
    for (const char *p = reply; p && *p;) {
        const char *e = strchr(p, '\n');
        if (!e) e = p + strlen(p);
        const char *q = p;
        while (*q == ' ') q++;
        if (*q == '#') {
            while (*q == '#') q++;
            while (*q == ' ' || *q == '*') q++;
            if (!strncasecmp(q, name, nl)) {
                const char *s = *e ? e + 1 : e, *x = s;   /* its body: up to the next heading */
                while (*x) {
                    const char *xe = strchr(x, '\n'), *xq = x;
                    while (*xq == ' ') xq++;
                    if (*xq == '#' && (xq[1] == '#' || xq[1] == ' ')) break;
                    x = xe ? xe + 1 : x + strlen(x);
                }
                while (s < x && isspace((unsigned char)*s)) s++;
                const char *t = x;
                while (t > s && isspace((unsigned char)t[-1])) t--;
                *body = s;
                *blen = (size_t)(t - s);
                return 1;
            }
        }
        p = *e ? e + 1 : e;
    }
    return 0;
}

int handoff_reply_parts(const char *reply)
{
    int n = 0;
    const char *b;
    size_t bl;
    for (int i = 0; i < 4; i++) n += reply && find_part(reply, k_handoff_parts[i], &b, &bl);
    return n;
}

char *handoff_compose(const Handoff *h, const char *reply)
{
    char *b = NULL, line[800];
    size_t len = 0, cap = 0;
    snprintf(line, sizeof line, "# Handoff: %s\n\n", h->title);
    adds(&b, &len, &cap, line);
    if (h->recipient[0]) snprintf(line, sizeof line, "*From %s to %s", h->author, h->recipient);
    else snprintf(line, sizeof line, "*From %s, for whoever picks this up next", h->author);
    adds(&b, &len, &cap, line);
    if (h->date[0]) { adds(&b, &len, &cap, " \xC2\xB7 "); adds(&b, &len, &cap, h->date); }
    if (h->project[0]) { adds(&b, &len, &cap, " \xC2\xB7 "); adds(&b, &len, &cap, h->project); }
    adds(&b, &len, &cap, "*\n");
    const char *r = reply ? reply : "";
    while (isspace((unsigned char)*r)) r++;
    int parts = handoff_reply_parts(r);
    for (int i = 0; i < 4; i++) {
        snprintf(line, sizeof line, "\n## %s\n\n", k_handoff_parts[i]);
        adds(&b, &len, &cap, line);
        const char *body;
        size_t bl;
        if (find_part(r, k_handoff_parts[i], &body, &bl) && bl) { add(&b, &len, &cap, body, bl); adds(&b, &len, &cap, "\n"); }
        else if (parts) adds(&b, &len, &cap, "*Not written: the helper left this part out.*\n");
        else if (i == 0 && *r) {   /* no parts: what it said, as what was done */
            size_t rl = strlen(r);
            while (rl && isspace((unsigned char)r[rl - 1])) rl--;
            add(&b, &len, &cap, r, rl > 8000 ? 8000 : rl);
            adds(&b, &len, &cap, "\n");
        } else if (i == 0 && h->nc) {
            adds(&b, &len, &cap, "*The helper didn't write this handoff. What was committed:*\n\n");
            for (int k = 0; k < h->nc; k++) { snprintf(line, sizeof line, "- %s\n", h->c[k].subject); adds(&b, &len, &cap, line); }
        } else adds(&b, &len, &cap, i == 0 ? "*Not written: the helper didn't answer. The threads below have it all.*\n" : "*Not written.*\n");
    }
    adds(&b, &len, &cap, "\n## Links\n\n**Threads**\n\n");
    for (int i = 0; i < h->nth; i++) {
        const HandoffThread *t = &h->th[i];
        if (t->link[0]) snprintf(line, sizeof line, "- [%s](%s) (thread %d", t->title, t->link, t->id);
        else snprintf(line, sizeof line, "- %s (thread %d", t->title, t->id);
        adds(&b, &len, &cap, line);
        if (t->branch[0]) { adds(&b, &len, &cap, ", branch `"); adds(&b, &len, &cap, t->branch); adds(&b, &len, &cap, "`"); }
        adds(&b, &len, &cap, ")\n");
    }
    if (!h->nth) adds(&b, &len, &cap, "- None.\n");
    adds(&b, &len, &cap, "\n**Commits**\n\n");
    for (int i = 0; i < h->nc; i++) { snprintf(line, sizeof line, "- `%s` %s\n", h->c[i].sha, h->c[i].subject); adds(&b, &len, &cap, line); }
    if (!h->nc) adds(&b, &len, &cap, "- None yet: nothing was committed.\n");
    return b;
}

void handoff_file_name(const Handoff *h, char *out, size_t cap)
{
    char words[300];
    snprintf(words, sizeof words, "%s%s%s", h->title, h->recipient[0] ? " for " : "", h->recipient);
    size_t k = (size_t)snprintf(out, cap, "%s%s", h->date[0] ? h->date : "handoff", "-");
    int dash = 0, n = 0;
    for (const char *p = words; *p && k + 6 < cap && n < 60; p++) {
        if (isalnum((unsigned char)*p)) { if (dash && out[k - 1] != '-') out[k++] = '-'; out[k++] = (char)tolower((unsigned char)*p); dash = 0; n++; }
        else dash = 1;
    }
    while (k && out[k - 1] == '-') k--;
    if (k + 4 < cap) snprintf(out + k, cap - k, ".md");
}
