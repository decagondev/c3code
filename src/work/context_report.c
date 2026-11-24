/* c3code work: what's in an agent's context (see context_report.h). */
#include "work/context_report.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int context_instruction_files(int agent, const char **p, int max, const char **u, int umax, int *nu)
{
    int n = 0;
    *nu = 0;
#define P(x) do { if (n < max) p[n++] = x; } while (0)
#define U(x) do { if (*nu < umax) u[(*nu)++] = x; } while (0)
    switch (agent) {   /* what each reads at the start of a session */
    case CA_CLAUDE: P("CLAUDE.md"); P(".claude/CLAUDE.md"); P("CLAUDE.local.md"); U(".claude/CLAUDE.md"); break;
    case CA_CODEX: P("AGENTS.md"); P("AGENTS.override.md"); U(".codex/AGENTS.md"); break;
    case CA_GEMINI: P("GEMINI.md"); P("AGENTS.md"); U(".gemini/GEMINI.md"); break;
    case CA_COPILOT: P(".github/copilot-instructions.md"); P("AGENTS.md"); break;
    case CA_CURSOR: P("AGENTS.md"); P(".cursorrules"); break;
    default: P("AGENTS.md"); break;
    }
#undef P
#undef U
    return n;
}

void context_add(CtxReport *r, int kind, const char *name, const char *path, size_t bytes, int count)
{
    if (r->n >= 24) return;
    CtxSource *s = &r->s[r->n++];
    s->kind = kind;
    snprintf(s->name, sizeof s->name, "%s", name ? name : "");
    snprintf(s->path, sizeof s->path, "%s", path ? path : "");
    s->bytes = bytes;
    s->count = count;
}

size_t context_tokens(size_t bytes) { return (bytes + 3) / 4; }

static void k(char *b, size_t cap, double t) { if (t >= 10000) snprintf(b, cap, "%.0fk", t / 1000); else if (t >= 1000) snprintf(b, cap, "%.1fk", t / 1000); else snprintf(b, cap, "%.0f", t); }

char *context_markdown(const CtxReport *r)
{
    size_t cap = 2048 + (size_t)r->n * 900, len = 0;
    char *m = malloc(cap), a[32], b[32];
    double known = 0;
    for (int i = 0; i < r->n; i++) if (r->s[i].kind != CK_TOOLS) known += (double)context_tokens(r->s[i].bytes);
    if (r->used > 0) {
        k(a, sizeof a, r->used); k(b, sizeof b, r->window);
        len += (size_t)snprintf(m + len, cap - len, "**%s tokens in use**%s%s%s (as the agent reports it).\n", a, r->window > 0 ? " of " : "", r->window > 0 ? b : "",
                                r->window > 0 ? "" : "");
    } else len += (size_t)snprintf(m + len, cap - len, "**The agent hasn't reported how much of its context is in use** (some don't; Claude does after each turn).\n");
    static const char *heads[] = { "Instructions it reads", "The conversation", "What c3code added", "Tools" };
    for (int kind = 0; kind < 4; kind++) {
        int any = 0;
        for (int i = 0; i < r->n; i++) {
            const CtxSource *s = &r->s[i];
            if (s->kind != kind) continue;
            if (!any) { len += (size_t)snprintf(m + len, cap - len, "\n### %s\n\n", heads[kind]); any = 1; }
            if (kind == CK_TOOLS) len += (size_t)snprintf(m + len, cap - len, "- %s: %d server%s (their tool descriptions are part of what c3code can't measure)\n", s->name, s->count, s->count == 1 ? "" : "s");
            else { k(a, sizeof a, (double)context_tokens(s->bytes)); len += (size_t)snprintf(m + len, cap - len, "- %s: about %s tokens%s%s%s\n", s->name, a, s->path[0] ? " (`" : "", s->path, s->path[0] ? "`)" : ""); }
        }
        if (!any && kind == CK_INSTRUCTIONS) len += (size_t)snprintf(m + len, cap - len, "\n### Instructions it reads\n\nNone found: this agent's instruction files aren't in the project (or your home folder).\n");
    }
    if (r->used > 0) {
        double rest = r->used - known;
        k(a, sizeof a, known);
        if (rest > 0) { k(b, sizeof b, rest); len += (size_t)snprintf(m + len, cap - len, "\n**Accounted for:** about %s. **The other %s** is the agent's own system prompt, its tool definitions and what it read from files during turns: not visible to c3code.\n", a, b); }
        else len += (size_t)snprintf(m + len, cap - len, "\n**Accounted for:** about %s (the estimates are rough: about four bytes a token).\n", a);
        if (r->window > 0 && r->used / r->window > 0.7) len += (size_t)snprintf(m + len, cap - len, "\nIt's over 70%% full: compacting (Ctrl+K > Compact) keeps the important parts and frees room.\n");
    }
    return m;
}
