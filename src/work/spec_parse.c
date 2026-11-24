/* c3code work: a project spec's checklist (see spec_parse.h). */
#include "work/spec_parse.h"
#include <stdio.h>
#include <string.h>

const char k_spec_template[] =
    "# Spec\n\n"
    "## Goal\n\nWhat this project should do, in a few sentences.\n\n"
    "## Requirements\n\n"
    "Agents work through these from the top, and tick each one off when it's done and tested.\n\n"
    "- [ ] The first thing it must do\n"
    "- [ ] The second thing\n\n"
    "## Notes\n\nAnything an agent should know: constraints, conventions, links.\n";

static int task_line(const char *l, int *checked, const char **text)   /* "- [ ] text" (after any indentation) */
{
    while (*l == ' ' || *l == '\t') l++;
    if (*l == '-' || *l == '*' || *l == '+') l++;
    else if (*l >= '0' && *l <= '9') { while (*l >= '0' && *l <= '9') l++; if (*l != '.' && *l != ')') return 0; l++; }
    else return 0;
    if (*l != ' ') return 0;
    while (*l == ' ') l++;
    if (l[0] != '[' || l[2] != ']') return 0;
    if (l[1] == ' ') *checked = 0;
    else if (l[1] == 'x' || l[1] == 'X') *checked = 1;
    else return 0;
    l += 3;
    while (*l == ' ') l++;
    *text = l;
    return 1;
}

void spec_parse(const char *md, SpecInfo *s)
{
    memset(s, 0, sizeof *s);
    int lineno = 0, in_code = 0;
    for (const char *p = md; p && *p; ) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        char line[600];
        if (n >= sizeof line) n = sizeof line - 1;
        memcpy(line, p, n);
        line[n] = 0;
        if (n && line[n - 1] == '\r') line[--n] = 0;
        lineno++;
        const char *t = line;
        while (*t == ' ') t++;
        if (!strncmp(t, "```", 3)) in_code = !in_code;   /* examples in code blocks aren't items */
        int checked;
        const char *text;
        if (!in_code && task_line(line, &checked, &text) && *text) {
            s->total++;
            if (checked) s->done++;
            else if (!s->next_line) { snprintf(s->next, sizeof s->next, "%s", text); s->next_line = lineno; }
        }
        p = nl ? nl + 1 : NULL;
    }
}

int spec_complete(const SpecInfo *s) { return s->total > 0 && s->done == s->total; }

int spec_open_items(const char *md, char items[][400], int max)
{
    int n = 0, in_code = 0;
    for (const char *p = md; p && *p && n < max; ) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char line[600];
        if (len >= sizeof line) len = sizeof line - 1;
        memcpy(line, p, len);
        line[len] = 0;
        if (len && line[len - 1] == '\r') line[--len] = 0;
        const char *t = line;
        while (*t == ' ') t++;
        if (!strncmp(t, "```", 3)) in_code = !in_code;
        int checked;
        const char *text;
        if (!in_code && task_line(line, &checked, &text) && *text && !checked) snprintf(items[n++], 400, "%s", text);
        p = nl ? nl + 1 : NULL;
    }
    return n;
}

static const char *k_spec_ask =
    "Work on the next item of the project spec (SPEC.md at the repository's top):\n\n  %s\n\n"
    "Implement it fully, with tests. When it works, tick it off in SPEC.md (change \"- [ ]\" to \"- [x]\" on that line) "
    "and say what you did. Leave the other items as they are.";

const char k_spec_loop_goal[] =
    "Work on the next unticked item of the project spec (SPEC.md at the repository's top). Implement it fully, with tests. "
    "When it works, tick it off in SPEC.md (change \"- [ ]\" to \"- [x]\" on that line) and say what you did. "
    "Do one item per turn; leave the others as they are.";

void spec_next_prompt(const SpecInfo *s, char *out, size_t cap) { snprintf(out, cap, k_spec_ask, s->next); }
