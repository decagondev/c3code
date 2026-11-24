/* c3code work: parsing recipes.md (see recipe_parse.h). */
#include "work/recipe_parse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const char *const recipe_defaults =
    "# c3code recipes\n\n"
    "Each recipe is a \"## name\" section: settings (one per line) until a line with ---, then the prompt.\n"
    "{{task}} is what you type when you run it; {{branch}}, {{changes}}, {{clipboard}}, {{last_error}} also work.\n"
    "Settings: agent (claude, codex, grok, opencode, cursor; empty = the current thread's), model, mode (read-only or empty),\n"
    "worktree (yes/no), loop (none, custom, ralph, uper, qa), check (a command).\n\n"
    "## Fix failing tests\nloop: qa\nworktree: yes\ncheck: npm test\n---\nThe tests are failing. {{task}}\n\n"
    "## Add a feature properly\nloop: uper\nworktree: yes\n---\n{{task}}\n\n"
    "## Quick question\nmode: read-only\n---\n{{task}}\n";

static void put(char **b, size_t *l, size_t *c, const char *s, size_t n)
{
    if (*l + n + 1 > *c) { *c = (*l + n + 1) * 2; *b = realloc(*b, *c); }
    memcpy(*b + *l, s, n);
    *l += n;
    (*b)[*l] = 0;
}

static char *finish(char *b, size_t l)
{
    if (!b) { b = malloc(1); b[0] = 0; return b; }
    while (l && b[l - 1] == '\n') b[--l] = 0;
    return b;
}

int recipe_parse(const char *src_in, Recipe *out, int max)
{
    if (!src_in) return 0;
    size_t sl = strlen(src_in);
    char *src = malloc(sl + 1);
    memcpy(src, src_in, sl + 1);
    int n = 0, in_prompt = 0;
    Recipe *r = NULL;
    char *b = NULL;
    size_t bl = 0, bc = 0;
    for (char *q = src; ; ) {
        char *nl = strchr(q, '\n');
        if (nl) *nl = 0;
        size_t L = strlen(q);
        if (L && q[L - 1] == '\r') q[--L] = 0;
        if (!strncmp(q, "## ", 3)) {
            if (r) { r->prompt = finish(b, bl); b = NULL; bl = bc = 0; }
            r = n < max ? &out[n++] : NULL;
            if (r) { memset(r, 0, sizeof *r); snprintf(r->name, sizeof r->name, "%s", q + 3); }
            else { free(b); b = NULL; bl = bc = 0; }
            in_prompt = 0;
        } else if (r && !in_prompt && !strcmp(q, "---")) in_prompt = 1;
        else if (r && in_prompt) { if (bl) put(&b, &bl, &bc, "\n", 1); put(&b, &bl, &bc, q, L); }
        else if (r) {
            char *colon = strchr(q, ':');
            if (colon) {
                *colon = 0;
                char *val = colon + 1;
                while (*val == ' ') val++;
                if (!strcmp(q, "agent")) snprintf(r->agent, sizeof r->agent, "%s", val);
                else if (!strcmp(q, "model")) snprintf(r->model, sizeof r->model, "%s", val);
                else if (!strcmp(q, "mode")) snprintf(r->mode, sizeof r->mode, "%s", val);
                else if (!strcmp(q, "loop")) snprintf(r->loop, sizeof r->loop, "%s", val);
                else if (!strcmp(q, "check")) snprintf(r->check, sizeof r->check, "%s", val);
                else if (!strcmp(q, "worktree")) r->worktree = !strcasecmp(val, "yes") || !strcasecmp(val, "true");
            }
        }
        if (!nl) break;
        q = nl + 1;
    }
    if (r) r->prompt = finish(b, bl); else free(b);
    free(src);
    return n;
}

void recipe_free(Recipe *r, int n)
{
    for (int i = 0; i < n; i++) { free(r[i].prompt); r[i].prompt = NULL; }
}
