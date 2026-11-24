/* c3code git: risk flags for a changed file (see risk_rules.h). */
#include "git/risk_rules.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int ihas(const char *s, const char *needle)   /* case-insensitive substring */
{
    size_t n = strlen(needle);
    for (; s && *s; s++) {
        size_t k = 0;
        while (k < n && s[k] && tolower((unsigned char)s[k]) == tolower((unsigned char)needle[k])) k++;
        if (k == n) return 1;
    }
    return 0;
}
static const char *base(const char *p) { const char *b = p; for (const char *c = p; *c; c++) if (*c == '/' || *c == '\\') b = c + 1; return b; }

static int is_test_path(const char *p)
{
    const char *b = base(p);
    return ihas(p, "/test/") || ihas(p, "/tests/") || ihas(p, "__tests__") || !strncmp(p, "test/", 5) || !strncmp(p, "tests/", 6) ||
           ihas(b, ".test.") || ihas(b, ".spec.") || !strncmp(b, "test_", 5) || ihas(b, "_test.");
}

static int secret_on_line(const char *line, char *what, size_t cap)   /* an added line that looks like it holds a secret */
{
    static const struct { const char *prefix; int minlen; const char *name; } k[] = {
        { "AKIA", 16, "an AWS access key" }, { "ghp_", 30, "a GitHub token" }, { "github_pat_", 30, "a GitHub token" },
        { "sk-", 24, "an API secret key" }, { "xoxb-", 20, "a Slack token" }, { "AIza", 30, "a Google API key" } };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        for (const char *p = strstr(line, k[i].prefix); p; p = strstr(p + 1, k[i].prefix)) {
            int n = 0;
            while (isalnum((unsigned char)p[n]) || p[n] == '_' || p[n] == '-') n++;
            if (n >= k[i].minlen) { snprintf(what, cap, "%s", k[i].name); return 1; }
        }
    }
    if (strstr(line, "-----BEGIN") && strstr(line, "PRIVATE KEY")) { snprintf(what, cap, "a private key"); return 1; }
    static const char *keys[] = { "password", "passwd", "secret", "api_key", "apikey", "access_token", "auth_token", "client_secret" };
    char low[512];
    size_t L = strlen(line);
    if (L >= sizeof low) L = sizeof low - 1;
    for (size_t i = 0; i < L; i++) low[i] = (char)tolower((unsigned char)line[i]);
    low[L] = 0;
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {   /* key = "literal" (not read from the environment) */
        for (const char *p = strstr(low, keys[i]); p; p = strstr(p + 1, keys[i])) {
            const char *q = p + strlen(keys[i]);
            while (*q == '"' || *q == '\'' || *q == ' ' || *q == '_' || isalnum((unsigned char)*q)) { if (*q == ' ' || *q == '"' || *q == '\'') { q++; continue; } break; }
            if (*q != '=' && *q != ':') continue;
            q++;
            while (*q == ' ' || *q == '=') q++;
            if (*q != '"' && *q != '\'') continue;
            char quote = *q++;
            const char *e = strchr(q, quote);
            if (!e || e - q < 6) continue;
            if (strstr(q, "${") || strstr(q, "<") || ihas(q, "example") || ihas(q, "changeme") || ihas(q, "xxx")) continue;
            snprintf(what, cap, "a %s written into the code", keys[i]);
            return 1;
        }
    }
    return 0;
}

static int skips_a_test(const char *line)
{
    return strstr(line, ".skip(") || strstr(line, "xit(") || strstr(line, "xdescribe(") || strstr(line, "@Ignore") ||
           strstr(line, "pytest.mark.skip") || strstr(line, "@unittest.skip") || strstr(line, "t.Skip(") || strstr(line, "#[ignore]");
}

int risk_flags(const char *path, const char *diff, int deleted, char *why, size_t cap)
{
    int f = 0;
    char reason[200] = "";
    const char *b = base(path ? path : "");
    if (!strcmp(b, ".env") || !strncmp(b, ".env.", 5) || ihas(b, ".pem") || !strcmp(b, "id_rsa") || ihas(b, ".p12") || ihas(b, ".pfx")) {
        if (!(ihas(b, ".example") || ihas(b, ".sample") || ihas(b, ".template"))) { f |= RISK_SECRET; snprintf(reason, sizeof reason, "a secrets file (%s)", b); }
    }
    if (ihas(path, "migration") || ihas(b, ".sql")) f |= RISK_MIGRATION;
    static const char *locks[] = { "package-lock.json", "yarn.lock", "pnpm-lock.yaml", "Cargo.lock", "poetry.lock", "Gemfile.lock", "go.sum", "composer.lock" };
    for (size_t i = 0; i < sizeof locks / sizeof locks[0]; i++) if (!strcmp(b, locks[i])) f |= RISK_LOCKFILE;
    if (ihas(path, ".github/workflows") || !strncmp(b, "Dockerfile", 10) || ihas(b, "docker-compose") || ihas(path, ".gitlab-ci") || ihas(b, "terraform")) f |= RISK_CONFIG;
    int test = is_test_path(path ? path : "");
    if (deleted) { f |= RISK_DELETION; if (test) { f |= RISK_TESTS; if (!reason[0]) snprintf(reason, sizeof reason, "a test file deleted"); } }
    int added = 0, removed = 0;
    for (const char *p = diff; p && *p; ) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        char line[512];
        if (n >= sizeof line) n = sizeof line - 1;
        memcpy(line, p, n);
        line[n] = 0;
        p = nl ? nl + 1 : NULL;
        if (!strncmp(line, "+++", 3) || !strncmp(line, "---", 3)) continue;
        if (line[0] == '+') {
            added++;
            char what[80];
            if (!(f & RISK_SECRET) && secret_on_line(line + 1, what, sizeof what)) { f |= RISK_SECRET; snprintf(reason, sizeof reason, "a line that looks like %s", what); }
            if (test && skips_a_test(line + 1)) { f |= RISK_TESTS; if (!reason[0]) snprintf(reason, sizeof reason, "a test is skipped"); }
        } else if (line[0] == '-') removed++;
    }
    if (test && removed > added + 5) { f |= RISK_TESTS; if (!reason[0]) snprintf(reason, sizeof reason, "the tests lose %d lines", removed - added); }
    if (removed >= 200 && removed > added * 3) { f |= RISK_DELETION; if (!reason[0]) snprintf(reason, sizeof reason, "%d lines removed", removed); }
    if (!reason[0] && f) snprintf(reason, sizeof reason, "%s", risk_label(f & -f));
    if (why && cap) snprintf(why, cap, "%s", reason);
    return f;
}

const char *risk_label(int flag)
{
    switch (flag) {
    case RISK_SECRET: return "secret?";
    case RISK_TESTS: return "tests";
    case RISK_MIGRATION: return "migration";
    case RISK_LOCKFILE: return "lockfile";
    case RISK_CONFIG: return "CI / deploy";
    case RISK_DELETION: return "deletion";
    default: return "";
    }
}
