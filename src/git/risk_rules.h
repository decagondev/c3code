/* c3code git: risk flags for a changed file, from its path and its diff. Portable C, no platform headers.
 * Things a careful reviewer looks at twice: likely secrets, tests removed or skipped, migrations, lockfiles, CI and
 * container config, large deletions. */
#ifndef C3_RISK_RULES_H
#define C3_RISK_RULES_H
#include <stddef.h>

enum {
    RISK_SECRET = 1,        /* a private key, a token, a password assignment, an .env file */
    RISK_TESTS = 2,         /* a test file deleted or shrinking, or a test skipped */
    RISK_MIGRATION = 4,     /* a database migration or SQL file */
    RISK_LOCKFILE = 8,      /* a dependency lockfile */
    RISK_CONFIG = 16,       /* CI workflows, Dockerfiles, deployment config */
    RISK_DELETION = 32      /* a file deleted, or a lot of lines removed */
};

/* The flags for one file. diff: its unified diff (may be NULL); deleted: the file is gone. why (may be NULL) gets a
 * short reason for the most serious flag, e.g. "a line that looks like a GitHub token (line 12)". */
int risk_flags(const char *path, const char *diff, int deleted, char *why, size_t why_cap);

/* A short label for a flag ("secret?", "tests", ...). */
const char *risk_label(int flag);

#endif
