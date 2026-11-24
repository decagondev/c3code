/* c3code core: small text helpers. Portable C (UTF-8), no platform headers. */
#ifndef C3_TEXTUTIL_H
#define C3_TEXTUTIL_H
#include <stddef.h>

/* "Fix the login bug!" -> "fix-login-bug": lowercase ASCII letters and digits, anything else one dash, at most 40
 * characters. An empty result becomes "task-<fallback>". */
void tu_slugify(const char *utf8, char *out, size_t cap, unsigned long fallback);

/* The last n lines of s (a new string; free it). */
char *tu_tail_lines(const char *s, int n);

/* The allow-list rule for a command: its first two words ("npm test -- --x" -> "npm test"). */
void tu_rule_for_command(const char *cmd, char *rule, size_t cap);

/* Does the command start with the rule, as whole words ("npm test" matches "npm test x", not "npm tester")? */
int tu_rule_matches(const char *cmd, const char *rule);

#endif
