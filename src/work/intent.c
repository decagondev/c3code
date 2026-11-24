/* c3code work: what a typed request means (see intent.h). */
#include "work/intent.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void lower(const char *s, char *o, size_t cap)
{
    size_t k = 0;
    while (*s == ' ') s++;
    for (; *s && k + 1 < cap; s++) o[k++] = (char)tolower((unsigned char)*s);
    while (k && (o[k - 1] == ' ' || o[k - 1] == '.' || o[k - 1] == '?' || o[k - 1] == '!')) k--;
    o[k] = 0;
}

static int starts(const char *s, const char *p) { return !strncmp(s, p, strlen(p)); }
static const char *after(const char *s, const char *p) { const char *r = s + strlen(p); while (*r == ' ') r++; return r; }

static int find_word(const char *s, const char *const *names, int n)   /* a name as a whole word in s */
{
    for (int i = 0; i < n; i++) {
        size_t L = strlen(names[i]);
        for (const char *p = strstr(s, names[i]); p; p = strstr(p + 1, names[i]))
            if ((p == s || !isalnum((unsigned char)p[-1])) && !isalnum((unsigned char)p[L])) return i;
    }
    return -1;
}

static void cap_first(const char *s, char *o, size_t cap) { snprintf(o, cap, "%s", s); if (*o) o[0] = (char)toupper((unsigned char)o[0]); }

int intent_parse(const char *text, const char *const *agents, int nagents, const char *const *modes, int nmodes, Intent *it)
{
    memset(it, 0, sizeof *it);
    it->agent = -1;
    char s[400], name[64];
    lower(text ? text : "", s, sizeof s);
    if (!*s) return 0;
    const char *orig = text;
    while (*orig == ' ') orig++;
    /* a new thread: "new [worktree] [<agent>] thread [for|about|to] <task>" */
    if (starts(s, "new ") || starts(s, "start a ") || starts(s, "start ") || starts(s, "open a new ")) {
        const char *th = strstr(s, "thread");
        if (th) {
            int wt = strstr(s, "worktree") && strstr(s, "worktree") < th;
            int a = find_word(s, agents, nagents);
            if (a >= 0 && strstr(s, agents[a]) > th) a = -1;   /* the agent is named before "thread" */
            const char *rest = after(th, "thread");
            if (starts(rest, "for ")) rest = after(rest, "for"); else if (starts(rest, "about ")) rest = after(rest, "about"); else if (starts(rest, "to ")) rest = after(rest, "to");
            it->kind = wt ? IN_NEW_WORKTREE : IN_NEW_THREAD;
            it->agent = a;
            snprintf(it->arg, sizeof it->arg, "%s", orig + (rest - s));   /* the task, as typed */
            if (a >= 0) cap_first(agents[a], name, sizeof name);
            snprintf(it->preview, sizeof it->preview, "%s%s%s%s%s", wt ? "New worktree thread" : "New thread", a >= 0 ? " with " : "", a >= 0 ? name : "",
                     it->arg[0] ? ": " : "", it->arg);
            return it->kind;
        }
    }
    /* switching agent: "switch to codex", "use gemini", "change the agent to claude" */
    if (starts(s, "switch to ") || starts(s, "use ") || starts(s, "change to ") || starts(s, "change the agent to ") || starts(s, "switch the agent to ") || starts(s, "try with ")) {
        int a = find_word(s, agents, nagents);
        if (a >= 0) {
            it->kind = IN_SWITCH_AGENT;
            it->agent = a;
            cap_first(agents[a], name, sizeof name);
            snprintf(it->preview, sizeof it->preview, "Switch this thread's agent to %s", name);
            return it->kind;
        }
        int m = find_word(s, modes, nmodes);   /* "use plan mode" */
        if (m >= 0) { it->kind = IN_MODE; snprintf(it->arg, sizeof it->arg, "%s", modes[m]); snprintf(it->preview, sizeof it->preview, "Switch to %s mode", modes[m]); return it->kind; }
    }
    int bare = -1;   /* "<a mode> mode", on its own */
    for (int i = 0; i < nmodes; i++) { size_t L = strlen(modes[i]); if (!strncmp(s, modes[i], L) && !strcmp(s + L, " mode")) bare = i; }
    if (strstr(s, " mode") && (starts(s, "switch to ") || starts(s, "go to ") || starts(s, "use ") || bare >= 0)) {
        int m = bare >= 0 ? bare : find_word(s, modes, nmodes);
        if (m >= 0) { it->kind = IN_MODE; snprintf(it->arg, sizeof it->arg, "%s", modes[m]); snprintf(it->preview, sizeof it->preview, "Switch to %s mode", modes[m]); return it->kind; }
    }
    static const struct { const char *p; int kind; const char *preview; } fixed[] = {
        { "show me what failed", IN_NEEDS_ME, "Show everything that needs you (failures first after approvals)" },
        { "what failed", IN_NEEDS_ME, "Show everything that needs you (failures first after approvals)" },
        { "what needs me", IN_NEEDS_ME, "Show everything that needs you" }, { "what needs my attention", IN_NEEDS_ME, "Show everything that needs you" },
        { "what's waiting", IN_NEEDS_ME, "Show everything that needs you" },
        { "review the changes", IN_REVIEW, "Explain the last turn's changes" }, { "what changed", IN_REVIEW, "Explain the last turn's changes" },
        { "explain the changes", IN_REVIEW, "Explain the last turn's changes" }, { "explain this change", IN_REVIEW, "Explain the last turn's changes" },
        { "outline", IN_OUTLINE, "The outline of this thread" }, { "summarize this thread", IN_OUTLINE, "The outline of this thread" },
        { "summarise this thread", IN_OUTLINE, "The outline of this thread" }, { "what have we done", IN_OUTLINE, "The outline of this thread" },
        { "what's in the context", IN_CONTEXT, "What's in the agent's context" }, { "what does it know", IN_CONTEXT, "What's in the agent's context" },
        { "undo that", IN_UNDO, "Undo the last turn (it asks first)" }, { "undo the last turn", IN_UNDO, "Undo the last turn (it asks first)" },
        { "go back", IN_REWIND, "Rewind to before the last turn (it asks first)" }, { "rewind", IN_REWIND, "Rewind to before the last turn (it asks first)" },
        { "stop", IN_STOP, "Stop the agent's turn" }, { "cancel that", IN_STOP, "Stop the agent's turn" } };
    for (size_t i = 0; i < sizeof fixed / sizeof fixed[0]; i++)
        if (!strcmp(s, fixed[i].p) || (strlen(s) > strlen(fixed[i].p) && starts(s, fixed[i].p) && s[strlen(fixed[i].p)] == ' ')) {
            it->kind = fixed[i].kind;
            snprintf(it->preview, sizeof it->preview, "%s", fixed[i].preview);
            return it->kind;
        }
    if (starts(s, "find ") || starts(s, "search for ")) {   /* in this thread */
        const char *q = starts(s, "find ") ? after(s, "find") : after(s, "search for");
        it->kind = IN_FIND;
        snprintf(it->arg, sizeof it->arg, "%s", orig + (q - s));
        snprintf(it->preview, sizeof it->preview, "Find \xE2\x80\x9C%s\xE2\x80\x9D in this thread", it->arg);
        return it->kind;
    }
    if (starts(s, "commit as ") || starts(s, "commit with message ") || starts(s, "commit this as ")) {
        const char *q = starts(s, "commit as ") ? after(s, "commit as") : starts(s, "commit this as ") ? after(s, "commit this as") : after(s, "commit with message");
        it->kind = IN_COMMIT;
        snprintf(it->arg, sizeof it->arg, "%s", orig + (q - s));
        snprintf(it->preview, sizeof it->preview, "Commit, with the message \xE2\x80\x9C%s\xE2\x80\x9D (it shows the commit first)", it->arg);
        return it->kind;
    }
    return IN_NONE;
}

static void norm(const char *s, char *o, size_t cap)   /* lower case, no quotes, bullets or trailing full stop */
{
    while (*s == ' ' || *s == '\n' || *s == '-' || *s == '*' || *s == '"' || *s == '\'' || *s == '`') s++;
    size_t k = 0;
    for (; *s && *s != '\n' && k + 1 < cap; s++) {
        if (!strncmp(s, "\xE2\x80\x9C", 3) || !strncmp(s, "\xE2\x80\x9D", 3)) { s += 2; continue; }
        o[k++] = (char)tolower((unsigned char)*s);
    }
    while (k && (o[k - 1] == ' ' || o[k - 1] == '.' || o[k - 1] == '"' || o[k - 1] == '\'' || o[k - 1] == '`')) k--;
    o[k] = 0;
}

int intent_pick(const char *reply, const char *const *names, int n)
{
    if (!reply) return -1;
    const char *last = reply, *p = reply;   /* the answer is what it says last (a "Sure." before it is fine) */
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t L = e ? (size_t)(e - p) : strlen(p);
        int blank = 1;
        for (size_t i = 0; i < L; i++) if (p[i] != ' ' && p[i] != '\r' && p[i] != '\t') blank = 0;
        if (!blank) last = p;
        if (!e) break;
        p = e + 1;
    }
    char r[300], nm[300];
    norm(last, r, sizeof r);
    if (!*r || !strcmp(r, "none")) return -1;
    for (int i = 0; i < n; i++) { norm(names[i], nm, sizeof nm); if (!strcmp(r, nm)) return i; }
    return -1;   /* not one of them: no guess */
}
