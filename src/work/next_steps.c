/* c3code work: what to do next after a turn (roadmap 111). See next_steps.h. */
#include "work/next_steps.h"
#include <stdio.h>
#include <string.h>

int ns_list(const NsFacts *f, NsStep *out, int max)
{
    int n = 0;
    #define NS_ADD(k, ...) do { if (n < max) { out[n].kind = (k); snprintf(out[n].label, sizeof out[n].label, __VA_ARGS__); n++; } } while (0)
    if (f->ci_failing) NS_ADD(NS_CI, "Check and fix the failing CI");
    if (f->changed && f->untested) NS_ADD(NS_TESTS, "Run the tests%s%s%s", f->test_cmd[0] ? " (" : "", f->test_cmd, f->test_cmd[0] ? ")" : "");
    if (f->changed && f->risk_why[0]) NS_ADD(NS_RISK, "Review the risky change: %.80s", f->risk_why);
    if (f->worktree && f->changed && !f->ci_failing) NS_ADD(NS_COMMIT, "Commit and open a pull request");
    if (f->spec_next[0]) NS_ADD(NS_SPEC, "Next in the spec: %.90s", f->spec_next);
    #undef NS_ADD
    return n;
}

void ns_chip(const NsStep *s, int n, char *out, size_t cap)
{
    if (!cap) return;
    out[0] = 0;
    if (n <= 0) return;
    if (n > 1) snprintf(out, cap, "Next: %s  (+%d)", s[0].label, n - 1);
    else snprintf(out, cap, "Next: %s", s[0].label);
}

int ns_ran_tests(const char *const *cmds, int n)
{
    static const char *words[] = { " test", "pytest", "jest", "vitest", "mocha", "rspec", "phpunit", "ctest", "go test", "cargo test", "dotnet test" };
    for (int i = 0; i < n; i++)
        if (cmds[i]) for (size_t w = 0; w < sizeof words / sizeof words[0]; w++) if (strstr(cmds[i], words[w])) return 1;
    return 0;
}

const char *ns_test_guess(const char *folder)
{
    static const struct { const char *file, *cmd; } g[] = {
        { "package.json", "npm test" }, { "pyproject.toml", "pytest" }, { "pytest.ini", "pytest" }, { "setup.py", "pytest" },
        { "Cargo.toml", "cargo test" }, { "go.mod", "go test ./..." }, { "pom.xml", "mvn -q test" }, { "build.gradle", "gradle test" },
        { "Makefile", "make test" } };
    if (!folder || !*folder) return "";
    for (size_t i = 0; i < sizeof g / sizeof g[0]; i++) {
        char p[1200];
        snprintf(p, sizeof p, "%s/%s", folder, g[i].file);
        FILE *f = fopen(p, "rb");
        if (f) { fclose(f); return g[i].cmd; }
    }
    return "";
}

void ns_test_message(const char *cmd, char *out, size_t cap)
{
    int has = cmd && *cmd;
    snprintf(out, cap, "Run the tests%s%s%s and fix anything that fails.", has ? " (" : "", has ? cmd : "", has ? ")" : "");
}

static const char *k_names[] = { "ci", "tests", "risk", "commit", "spec" };

const char *ns_kind_name(int kind) { return kind >= 0 && kind < (int)(sizeof k_names / sizeof k_names[0]) ? k_names[kind] : ""; }

int ns_kind(const char *name)
{
    for (int i = 0; name && i < (int)(sizeof k_names / sizeof k_names[0]); i++) if (!strcmp(name, k_names[i])) return i;
    return -1;
}
