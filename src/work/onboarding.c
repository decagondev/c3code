/* c3code work: the first steps (see onboarding.h). */
#include "work/onboarding.h"
#include "platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int has(const char *folder, const char *name)
{
    char p[1200];
    snprintf(p, sizeof p, "%s/%s", folder, name);
    char *b = pl_read_file(p, NULL);
    free(b);
    return b != NULL;
}

const char *project_kind(const char *folder)
{
    static const struct { const char *file, *kind; } marks[] = {
        { "package.json", "Node.js" }, { "pyproject.toml", "Python" }, { "requirements.txt", "Python" }, { "setup.py", "Python" },
        { "Cargo.toml", "Rust" }, { "go.mod", "Go" }, { "pom.xml", "Java" }, { "build.gradle", "Java" }, { "build.gradle.kts", "Kotlin" },
        { "Gemfile", "Ruby" }, { "composer.json", "PHP" }, { "pubspec.yaml", "Dart" }, { "Package.swift", "Swift" },
        { "CMakeLists.txt", "C/C++" }, { "mix.exs", "Elixir" }, { "deno.json", "Deno" } };
    if (!folder || !*folder) return "";
    for (size_t i = 0; i < sizeof marks / sizeof marks[0]; i++) if (has(folder, marks[i].file)) return marks[i].kind;
    return "";
}

void starter_tasks(const char *kind, const char *out[3])
{
    static char a[200], b[200], c[200];
    const char *what = kind && *kind ? kind : "";
    snprintf(a, sizeof a, "Explain how this %s%sproject is organised, and where a newcomer should start reading.", what, *what ? " " : "");
    snprintf(b, sizeof b, "Find the one bug or risky spot you'd fix first, and explain the fix. Don't change anything yet.");
    snprintf(c, sizeof c, "Which important code has the fewest tests? Suggest the tests you'd add, without writing them yet.");
    out[0] = a; out[1] = b; out[2] = c;
}

char *welcome_markdown(const char *const *agents, const char *kind, const char *folder_name)
{
    size_t cap = 2400, len = 0;
    char *m = malloc(cap);
    int n = 0;
    while (agents && agents[n]) n++;
    len += (size_t)snprintf(m + len, cap - len, "# A new thread\n\n");
    if (folder_name && *folder_name)
        len += (size_t)snprintf(m + len, cap - len, "In **%s**%s%s%s. Type what you'd like done below; the agent starts with your first message.\n",
                                folder_name, kind && *kind ? ", a " : "", kind && *kind ? kind : "", kind && *kind ? " project" : "");
    else len += (size_t)snprintf(m + len, cap - len, "Pick a project folder above, then type what you'd like done below.\n");
    if (!n) len += (size_t)snprintf(m + len, cap - len, "\n**No agent found yet.** Install one (Claude Code, Codex, Gemini CLI, ...) and sign in, then Ctrl+K > *Check the agents* to see what c3code finds.\n");
    else {
        len += (size_t)snprintf(m + len, cap - len, "\n**Agents found:** ");
        for (int i = 0; i < n; i++) len += (size_t)snprintf(m + len, cap - len, "%s%s", i ? ", " : "", agents[i]);
        len += (size_t)snprintf(m + len, cap - len, ". Pick one above.\n");
    }
    const char *t[3];
    starter_tasks(kind, t);
    len += (size_t)snprintf(m + len, cap - len, "\n**Not sure where to start?** These only look, and change nothing (Ctrl+K, type *suggested*):\n\n");
    for (int i = 0; i < 3; i++) len += (size_t)snprintf(m + len, cap - len, "%d. %s\n", i + 1, t[i]);
    len += (size_t)snprintf(m + len, cap - len, "\n**F1** shows what you can do right now; **Ctrl+K** finds any command.\n");
    return m;
}
