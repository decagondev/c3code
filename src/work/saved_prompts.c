/* c3code work: saved prompts (roadmap 104). See saved_prompts.h. */
#include "work/saved_prompts.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *k_starter =
    "# c3code saved prompts\n"
    "# Each prompt starts with a line \"## name\"; everything until the next \"## \" is the prompt.\n"
    "# Type / in the message box to pick one. Lines starting with \"# \" up here are comments.\n"
    "\n"
    "## review\n"
    "Review the uncommitted changes in this project. Point out bugs, risky edits and anything that looks "
    "unfinished. Be specific: reference files and lines.\n"
    "\n"
    "## tests\n"
    "Write tests for the code we just changed. Follow the project's existing test style, then run them and fix "
    "any failures.\n"
    "\n"
    "## explain\n"
    "Explain how this project is structured: the main entry points, how the pieces fit together, and where I "
    "should look first to make changes.\n"
    "\n"
    "## commit\n"
    "Write a concise commit message for the current uncommitted changes: a short summary line, then a few "
    "bullet points.\n"
    "\n"
    "## plan\n"
    "Before changing anything, write a step-by-step plan for this task and wait for me to approve it:\n";

const char *sp_starter(void) { return k_starter; }

static void add(char **b, size_t *len, size_t *cap, const char *s, size_t n)
{
    if (*len + n + 1 > *cap) { *cap = (*len + n + 1) * 2; *b = realloc(*b, *cap); }
    memcpy(*b + *len, s, n);
    *len += n;
    (*b)[*len] = 0;
}

int sp_parse(const char *all, SavedPrompt *out, int max)
{
    int n = 0;
    SavedPrompt *cur = NULL;
    char *body = NULL;
    size_t bl = 0, bc = 0;
    for (const char *p = all ? all : ""; ; ) {   /* as the desktop reads it (features/saved_prompts) */
        const char *nl = strchr(p, '\n');
        size_t L = nl ? (size_t)(nl - p) : strlen(p);
        if (L && p[L - 1] == '\r') L--;
        int head = L >= 3 && !strncmp(p, "## ", 3);
        if (head || !nl) {
            if (!nl && cur && !head) { if (bl) add(&body, &bl, &bc, "\n", 1); add(&body, &bl, &bc, p, L); }
            if (cur) {
                while (bl && (body[bl - 1] == '\n' || body[bl - 1] == ' ')) body[--bl] = 0;
                cur->body = body ? body : calloc(1, 1);
                body = NULL;
                bl = bc = 0;
            }
            cur = NULL;
            if (head && n < max) {
                cur = &out[n++];
                memset(cur, 0, sizeof *cur);
                snprintf(cur->name, sizeof cur->name, "%.*s", (int)(L - 3), p + 3);
            }
        } else if (cur && (bl || L)) {   /* (leading blank lines skipped) */
            if (bl) add(&body, &bl, &bc, "\n", 1);
            add(&body, &bl, &bc, p, L);
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (cur) cur->body = body ? body : calloc(1, 1);
    else free(body);
    return n;
}

void sp_free(SavedPrompt *p, int n) { for (int i = 0; i < n; i++) { free(p[i].body); p[i].body = NULL; } }

void sp_first_line(const char *body, char *out, int cap)
{
    int L = 0;
    if (cap <= 0) return;
    while (body && body[L] && body[L] != '\n' && L < cap - 1) L++;
    if (body && L == cap - 1 && body[L] && body[L] != '\n')   /* cut: not in the middle of a character */
        while (L > 0 && ((unsigned char)body[L] & 0xC0) == 0x80) L--;
    memcpy(out, body ? body : "", (size_t)L);
    out[L] = 0;
}

/* ---- a thread saved as a prompt (roadmap 120): the desktop's recipe steps; a name not taken ---- */

char *sp_steps_body(const char *title, const char *const *msgs, int n)
{
    size_t cap = 400 + (title ? strlen(title) : 0);
    int k = 0;
    for (int i = 0; i < n && k < 8; i++) if (msgs[i] && *msgs[i]) { cap += strlen(msgs[i]) + 16; k++; }
    if (!k) return NULL;
    char *o = malloc(cap);
    if (!o) return NULL;
    size_t len = (size_t)snprintf(o, cap, "{{task}}\n\nWork through it the way an earlier thread did (\"%.100s\"):\n", title ? title : "");
    k = 0;
    for (int i = 0; i < n && k < 8 && len < cap; i++) {
        if (!msgs[i] || !*msgs[i]) continue;
        char one[700];
        snprintf(one, sizeof one, "%s", msgs[i]);
        for (char *c = one; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';   /* one line each */
        len += (size_t)snprintf(o + len, cap - len, "%d. %s\n", ++k, one);
    }
    return o;
}

static int same_name(const char *a, const char *b)   /* ASCII letters' case aside (strcasecmp isn't everywhere) */
{
    for (; *a && *b; a++, b++) { int x = (unsigned char)*a, y = (unsigned char)*b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; }
    return !*a && !*b;
}

void sp_unique_name(const SavedPrompt *p, int n, const char *want, char *out, int cap)
{
    char base[200];
    snprintf(base, sizeof base, "%s", want && *want ? want : "Prompt");
    for (char *c = base; *c; c++) if (*c == '\n' || *c == '\r' || *c == '#') *c = ' ';
    snprintf(out, (size_t)cap, "%.63s", base);
    for (int dup = 2; dup < 100; dup++) {
        int taken = 0;
        for (int i = 0; i < n && !taken; i++) taken = same_name(p[i].name, out);
        if (!taken) return;
        snprintf(out, (size_t)cap, "%.55s (%d)", base, dup);
    }
}
