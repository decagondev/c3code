/* c3code core: small text helpers (see textutil.h). */
#include "core/textutil.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tu_slugify(const char *in, char *out, size_t cap, unsigned long fallback)
{
    size_t k = 0;
    int dash = 0;
    for (const unsigned char *c = (const unsigned char *)in; c && *c && k + 1 < cap && k < 40; c++) {
        unsigned char ch = *c;
        if (ch >= 'A' && ch <= 'Z') ch = (unsigned char)(ch - 'A' + 'a');
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) { out[k++] = (char)ch; dash = 0; }
        else if (k && !dash) { out[k++] = '-'; dash = 1; }
    }
    while (k && out[k - 1] == '-') k--;
    out[k] = 0;
    if (!k) snprintf(out, cap, "task-%lu", fallback);
}

char *tu_tail_lines(const char *s, int n)
{
    if (!s) s = "";
    const char *tail = s;
    int lines = 0;
    for (const char *q = s + strlen(s); q > s; q--) if (q[-1] == '\n' && ++lines >= n) { tail = q; break; }
    size_t L = strlen(tail);
    char *r = malloc(L + 1);
    if (r) memcpy(r, tail, L + 1);
    return r;
}

void tu_rule_for_command(const char *cmd, char *rule, size_t cap)
{
    if (!cap) return;
    while (cmd && *cmd == ' ') cmd++;
    size_t k = 0;
    int words = 0;
    for (; cmd && cmd[k] && cmd[k] != '\n' && cmd[k] != '\r' && k + 1 < cap; k++) {
        if (cmd[k] == ' ' && (k == 0 || cmd[k - 1] != ' ') && ++words == 2) break;
        rule[k] = cmd[k];
    }
    while (k && rule[k - 1] == ' ') k--;
    rule[k] = 0;
}

int tu_rule_matches(const char *cmd, const char *rule)
{
    if (!cmd || !rule || !*rule) return 0;
    while (*cmd == ' ') cmd++;
    size_t L = strlen(rule);
    return !strncmp(cmd, rule, L) && (cmd[L] == 0 || cmd[L] == ' ' || cmd[L] == '\n' || cmd[L] == '\r');
}
