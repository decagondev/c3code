/* c3code work: what's in an agent's context (see context_report.h). */
#include "work/context_report.h"
#include "cJSON.h"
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

static void k(char *b, size_t cap, double t) { if (t >= 1000000) { snprintf(b, cap, "%.1fM", t / 1000000); char *d = strstr(b, ".0M"); if (d) memmove(d, d + 2, 2); } else if (t >= 10000) snprintf(b, cap, "%.0fk", t / 1000); else if (t >= 1000) snprintf(b, cap, "%.1fk", t / 1000); else snprintf(b, cap, "%.0f", t); }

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

char *context_claude_markdown(const char *response_json)   /* (roadmap 59) */
{
    cJSON *j = response_json ? cJSON_Parse(response_json) : NULL;
    const cJSON *cats = cJSON_GetObjectItemCaseSensitive(j, "categories"), *x;
    if (!cJSON_IsArray(cats)) { cJSON_Delete(j); return NULL; }
    size_t cap = 4096 + (size_t)cJSON_GetArraySize(cats) * 200, len = 0;
    const cJSON *mf = cJSON_GetObjectItemCaseSensitive(j, "memoryFiles"), *mt = cJSON_GetObjectItemCaseSensitive(j, "mcpTools");
    cap += (size_t)cJSON_GetArraySize(mf) * 700 + (size_t)cJSON_GetArraySize(mt) * 120;
    char *m = malloc(cap), a[32], b[32];
    if (!m) { cJSON_Delete(j); return NULL; }
    m[0] = 0;
    const cJSON *tt = cJSON_GetObjectItemCaseSensitive(j, "totalTokens"), *mx = cJSON_GetObjectItemCaseSensitive(j, "maxTokens"), *pc = cJSON_GetObjectItemCaseSensitive(j, "percentage");
    const char *model = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "model"));
    double used = cJSON_IsNumber(tt) ? tt->valuedouble : 0, win = cJSON_IsNumber(mx) ? mx->valuedouble : 0, pct = cJSON_IsNumber(pc) ? pc->valuedouble : (win > 0 ? 100 * used / win : 0);
    k(a, sizeof a, used); k(b, sizeof b, win);
    len += (size_t)snprintf(m + len, cap - len, "**Claude Code's own count: %s of %s tokens in use** (%.0f%%)%s%s.\n", a, b, pct, model && *model ? ", on " : "", model && *model ? model : "");
    static const char *kinds[] = { "used", "deferred", "buffer", "free" }, *heads[] = { "What's in it", "Loaded only when it's used", "Kept free", "Room left" };
    for (int g = 0; g < 4; g++) {
        int any = 0;
        cJSON_ArrayForEach(x, cats) {
            const char *kd = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "kind")), *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "name"));
            const cJSON *tk = cJSON_GetObjectItemCaseSensitive(x, "tokens");
            if (!kd || strcmp(kd, kinds[g]) || !nm) continue;
            if (!any) { len += (size_t)snprintf(m + len, cap - len, "\n### %s\n\n", heads[g]); any = 1; }
            k(a, sizeof a, cJSON_IsNumber(tk) ? tk->valuedouble : 0);
            len += (size_t)snprintf(m + len, cap - len, "- %.100s: %s tokens%s\n", nm, a, g == 2 ? " (room for compacting)" : "");
        }
    }
    if (cJSON_GetArraySize(mf)) {
        len += (size_t)snprintf(m + len, cap - len, "\n### Memory files\n\n");
        cJSON_ArrayForEach(x, mf) {
            const char *p = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "path"));
            const cJSON *tk = cJSON_GetObjectItemCaseSensitive(x, "tokens");
            k(a, sizeof a, cJSON_IsNumber(tk) ? tk->valuedouble : 0);
            len += (size_t)snprintf(m + len, cap - len, "- `%.500s`: %s tokens\n", p ? p : "?", a);
        }
    }
    if (cJSON_GetArraySize(mt)) {   /* the MCP tools, by server */
        char srv[16][80]; double tok[16]; int ns = 0;
        cJSON_ArrayForEach(x, mt) {
            const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "serverName"));
            const cJSON *tk = cJSON_GetObjectItemCaseSensitive(x, "tokens");
            if (!s) continue;
            int i = 0;
            while (i < ns && strcmp(srv[i], s)) i++;
            if (i == ns) { if (ns == 16) continue; snprintf(srv[ns], sizeof srv[ns], "%s", s); tok[ns++] = 0; }
            tok[i] += cJSON_IsNumber(tk) ? tk->valuedouble : 0;
        }
        if (ns) len += (size_t)snprintf(m + len, cap - len, "\n### MCP tools, by server\n\n");
        for (int i = 0; i < ns; i++) { k(a, sizeof a, tok[i]); len += (size_t)snprintf(m + len, cap - len, "- %s: %s tokens\n", srv[i], a); }
    }
    if (win > 0 && used / win > 0.7) len += (size_t)snprintf(m + len, cap - len, "\nIt's over 70%% full: compacting (Ctrl+K > Compact) keeps the important parts and frees room.\n");
    cJSON_Delete(j);
    return m;
}

int context_fill(const char *response_json, double *used, double *window, double *compact_at)
{
    cJSON *j = response_json ? cJSON_Parse(response_json) : NULL;
    const cJSON *mx = cJSON_GetObjectItemCaseSensitive(j, "maxTokens"), *tt = cJSON_GetObjectItemCaseSensitive(j, "totalTokens"),
                *th = cJSON_GetObjectItemCaseSensitive(j, "autoCompactThreshold"), *on = cJSON_GetObjectItemCaseSensitive(j, "isAutoCompactEnabled");
    int ok = cJSON_IsNumber(mx) && mx->valuedouble > 0;
    if (ok) {
        *window = mx->valuedouble;
        *used = cJSON_IsNumber(tt) && tt->valuedouble >= 0 ? tt->valuedouble : 0;
        *compact_at = cJSON_IsFalse(on) ? -1 : cJSON_IsNumber(th) && th->valuedouble > 0 ? th->valuedouble : 0;
    }
    cJSON_Delete(j);
    return ok;
}

static int pct_of(double x, double w) { int p = w > 0 ? (int)(x * 100.0 / w + 0.5) : 0; return p < 0 ? 0 : p > 100 ? 100 : p; }

void context_fill_words(double used, double window, double compact_at, char *out, size_t cap)
{
    if (!cap) return;
    if (window <= 0) { out[0] = 0; return; }
    if (compact_at > 0) snprintf(out, cap, "Context %d%% \xC2\xB7 compacts at %d%%", pct_of(used, window), pct_of(compact_at, window));
    else if (compact_at < 0) snprintf(out, cap, "Context %d%% \xC2\xB7 won't compact", pct_of(used, window));
    else snprintf(out, cap, "Context %d%%", pct_of(used, window));
}

int context_getting_full(double used, double window, double compact_at)
{
    if (window <= 0 || used <= 0) return 0;
    if (compact_at > 0) return used >= compact_at - window * 0.1 ? 2 : 0;
    return used / window >= 0.8 ? 1 : 0;
}

/* ---- where Claude Code compacts, chosen for a thread (roadmap 86) ---- */
const char *const k_compact_choices[] = { "", "200000", "300000", "400000", "600000", "auto", "off", NULL };

static int compact_window_of(const char *c)   /* the window it's given at launch: 0 none, -1 "auto", else tokens */
{
    if (!c || !*c || !strcmp(c, "off")) return 0;
    if (!strcmp(c, "auto")) return -1;
    return atoi(c);
}

int compact_choice_valid(const char *choice)
{
    if (!choice) return 0;
    for (int i = 0; k_compact_choices[i]; i++) if (!strcmp(choice, k_compact_choices[i])) return 1;
    for (const char *p = choice; *p; p++) if (*p < '0' || *p > '9') return 0;
    return strlen(choice) <= 8 && atoi(choice) >= 100000;   /* (Claude Code takes at least 100000) */
}

int compact_choice_settings(const char *choice, char *out, size_t cap)
{
    if (cap) out[0] = 0;
    if (!compact_choice_valid(choice) || !*choice) return 0;
    if (!strcmp(choice, "off")) snprintf(out, cap, "\"autoCompactEnabled\":false");
    else if (!strcmp(choice, "auto")) snprintf(out, cap, "\"autoCompactWindow\":\"auto\"");
    else snprintf(out, cap, "\"autoCompactWindow\":%d", atoi(choice));
    return 1;
}

void compact_choice_words(const char *choice, char *out, size_t cap)
{
    int w = compact_window_of(choice);
    if (!compact_choice_valid(choice) || !*choice) snprintf(out, cap, "Claude Code's own setting");
    else if (!strcmp(choice, "off")) snprintf(out, cap, "auto-compact off");
    else if (w < 0) snprintf(out, cap, "the window tuned for the model");
    else if (w % 1000 == 0) snprintf(out, cap, "a %dK window", w / 1000);
    else snprintf(out, cap, "a %d-token window", w);
}

int compact_choice_change(const char *from, const char *to, int *on)
{
    if (on) *on = !(to && !strcmp(to, "off"));
    if (compact_window_of(from) != compact_window_of(to)) return 2;
    int was_off = from && !strcmp(from, "off"), off = to && !strcmp(to, "off");
    return was_off != off ? 1 : 0;
}
