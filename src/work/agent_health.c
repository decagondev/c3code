/* c3code work: when an agent fails, say why (roadmap 32). See agent_health.h. */
#include "work/agent_health.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define AH_MSG_CAP 600   /* what goes in the thread from the agent's stderr, at most */

static void add(char **b, size_t *n, size_t *cap, const char *s, size_t k)
{
    if (*n + k + 1 > *cap) {
        size_t c = (*cap ? *cap * 2 : 256);
        while (c < *n + k + 1) c *= 2;
        char *r = realloc(*b, c);
        if (!r) return;
        *b = r;
        *cap = c;
    }
    memcpy(*b + *n, s, k);
    *n += k;
    (*b)[*n] = 0;
}

static int utf8_len(const unsigned char *s)   /* a valid UTF-8 sequence's length at s, or 0 */
{
    if (s[0] < 0x80) return 1;
    int n = (s[0] & 0xE0) == 0xC0 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3 : (s[0] & 0xF8) == 0xF0 ? 4 : 0;
    if (!n || (n == 2 && s[0] < 0xC2)) return 0;
    for (int i = 1; i < n; i++) if ((s[i] & 0xC0) != 0x80) return 0;
    return n;
}

/* stderr as UTF-8 (a new string): an agent on Windows may write in the console's code page; a byte that isn't UTF-8 is
 * read as Latin-1 (as Windows-1252 has it for the common ones: "·", "é"), so what goes in the thread is always text */
static char *as_utf8(const char *in)
{
    size_t n = strlen(in);
    char *o = malloc(n * 2 + 1), *w = o;
    if (!o) return NULL;
    for (const unsigned char *p = (const unsigned char *)in; *p; ) {
        int k = utf8_len(p);
        if (k) { memcpy(w, p, (size_t)k); w += k; p += k; }
        else { *w++ = (char)(0xC0 | (*p >> 6)); *w++ = (char)(0x80 | (*p & 0x3F)); p++; }
    }
    *w = 0;
    return o;
}

static const char *skip_sp(const char *s) { while (*s == ' ' || *s == '\t') s++; return s; }
static int is_stack(const char *l) { l = skip_sp(l); return !strncmp(l, "at ", 3) || !strncmp(l, "Node.js v", 9) || !strncmp(l, "^", 1); }

/* the error in an agent's stderr: the last line that looks like one ("Error: ...", "TypeError: ...", "error: ...") and
 * the few lines after it that aren't the stack; or, if none does, its last lines that aren't the stack */
static char *error_lines(const char *err)
{
    if (!err) return NULL;
    char *copy = as_utf8(err), *lines[400];
    int n = 0;
    if (!copy) return NULL;
    for (char *p = copy; *p && n < 400; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        size_t len = strlen(p);
        while (len && (p[len - 1] == '\r' || p[len - 1] == ' ' || p[len - 1] == '\t')) p[--len] = 0;
        if (len) lines[n++] = p;
        if (!nl) break;
        p = nl + 1;
    }
    int hit = -1;
    for (int i = n - 1; i >= 0 && hit < 0; i--) {
        const char *l = skip_sp(lines[i]);
        if (is_stack(l)) continue;
        const char *colon = strstr(l, "rror:");
        const char *failed = strstr(l, "failed:");
        if ((colon && colon - l < 40) || (failed && failed - l < 40)) hit = i;
        else if (!strncmp(l, "error", 5) || !strncmp(l, "ERROR", 5) || !strncmp(l, "fatal:", 6)) hit = i;
    }
    char *m = NULL;
    size_t ml = 0, mc = 0;
    if (hit >= 0) {
        const char *l = skip_sp(lines[hit]);
        if (!strncmp(l, "Error: ", 7)) l += 7;
        add(&m, &ml, &mc, l, strlen(l));
        for (int i = hit + 1, k = 0; i < n && k < 3; i++, k++) {
            if (is_stack(lines[i])) break;
            add(&m, &ml, &mc, "\n", 1);
            add(&m, &ml, &mc, skip_sp(lines[i]), strlen(skip_sp(lines[i])));
        }
    } else
        for (int i = n > 4 ? n - 4 : 0; i < n; i++) {
            if (is_stack(lines[i])) continue;
            if (ml) add(&m, &ml, &mc, "\n", 1);
            add(&m, &ml, &mc, skip_sp(lines[i]), strlen(skip_sp(lines[i])));
        }
    free(copy);
    if (m && ml > AH_MSG_CAP) {   /* cut at a character's start, and say so */
        size_t k = AH_MSG_CAP;
        while (k && ((unsigned char)m[k] & 0xC0) == 0x80) k--;
        strcpy(m + k, "\xE2\x80\xA6");
    }
    return m;
}

char *agent_exit_message(const char *agent, int started, int code, const char *err)
{
    char head[160], *e = error_lines(err);
    if (!agent || !*agent) agent = "The agent";
    if (code >= 0) snprintf(head, sizeof head, "%s %s (exit code %d)", agent, started ? "stopped" : "failed to start", code);
    else snprintf(head, sizeof head, "%s %s", agent, started ? "stopped" : "failed to start");
    const char *tail = e && *e ? ": " : ", and didn't say why.";
    size_t n = strlen(head) + strlen(tail) + (e ? strlen(e) : 0) + 1;
    char *o = malloc(n);
    if (o) snprintf(o, n, "%s%s%s", head, tail, e && *e ? e : "");
    free(e);
    return o;
}

static int has(const char *s, const char *w) { return s && strstr(s, w) != NULL; }
static int has_ci(const char *s, const char *w)
{
    if (!s) return 0;
    size_t k = strlen(w);
    for (; *s; s++) {
        size_t i = 0;
        while (i < k && s[i] && tolower((unsigned char)s[i]) == tolower((unsigned char)w[i])) i++;
        if (i == k) return 1;
    }
    return 0;
}

int agent_signed_out(const char *m)
{
    return m && (has_ci(m, "not logged in") || has_ci(m, "please run /login") || has_ci(m, "invalid api key") || has(m, "Unauthorized") || has(m, " 401") ||
                 has_ci(m, "oauth token has expired") || has_ci(m, "sign-in") || has_ci(m, "authentication_error") ||
                 has_ci(m, "authentication_failed") || has_ci(m, "failed to authenticate") || has_ci(m, "oauth session expired") ||   /* (roadmap 51: Claude Code 2.1.3xx, Codex) */
                 has_ci(m, "token_expired") || has_ci(m, "could not be refreshed") || has_ci(m, "authentication required") || has_ci(m, "sign in again"));
}

const char *agent_exit_hint(const char *m, const char *signin)
{
    static char b[200];
    if (!m) return NULL;
    if (agent_signed_out(m)) {
        snprintf(b, sizeof b, "Sign in again: %s in a terminal.", signin && *signin ? signin : "the agent's own sign-in command");
        return b;
    }
    if (has_ci(m, "no space left") || has(m, "ENOSPC") || has_ci(m, "disk quota") || has(m, "EDQUOT"))
        return "The disk is full (or over its quota), so the agent couldn't save its work: free some space, then send again.";
    if (has_ci(m, "credit balance") || has_ci(m, "usage limit") || has_ci(m, "rate limit") || has(m, " 429"))
        return "The account is out of credit or over its limit for now: check its usage, or wait and send again.";
    if (has_ci(m, "overloaded") || has(m, " 529"))
        return "The service is busy: send again in a minute.";
    if (has_ci(m, "command not found") || has_ci(m, "is not recognized as an internal or external command") || has(m, "ENOENT"))
        return "The agent isn't installed where c3code looks (or isn't on PATH): check that it runs in a new terminal.";
    return NULL;
}

long long agent_iso_time(const char *s)
{
    int Y, M, D, h = 0, mi = 0, se = 0;
    if (!s || sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &Y, &M, &D, &h, &mi, &se) < 3 || M < 1 || M > 12 || D < 1 || D > 31) return 0;
    /* days from 1970-01-01 to Y-M-D (proleptic Gregorian; Howard Hinnant's days_from_civil) */
    long long y = Y - (M <= 2), era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400, doy = (153 * (M + (M > 2 ? -3 : 9)) + 2) / 5 + D - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long long days = era * 146097 + doe - 719468;
    return days * 86400 + h * 3600 + mi * 60 + se;
}

int agent_auth_parse(const char *out, AhAuth *a)
{
    memset(a, 0, sizeof *a);
    a->logged_in = -1;
    const char *b = out ? strchr(out, '{') : NULL;
    cJSON *j = b ? cJSON_Parse(b) : NULL;
    if (!j) return 0;
    const cJSON *li = cJSON_GetObjectItemCaseSensitive(j, "loggedIn");
    if (cJSON_IsBool(li)) a->logged_in = cJSON_IsTrue(li);
    const char *x = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "loginExpiresAt"));
    a->expires = agent_iso_time(x);
    const char *m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "authMethod"));
    if (m) snprintf(a->method, sizeof a->method, "%s", m);
    if (a->logged_in < 0 && m) a->logged_in = strcmp(m, "none") != 0;
    cJSON_Delete(j);
    return 1;
}

static void day(long long t, char *o, size_t cap)   /* "2026-12-03", UTC */
{
    long long z = t / 86400 + 719468, era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
    long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, y = yoe + era * 400, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long long mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1, m = mp + (mp < 10 ? 3 : -9);
    snprintf(o, cap, "%04d-%02d-%02d", (int)(y + (m <= 2)) % 10000, (int)m % 100, (int)d % 100);
}

int agent_auth_state(const AhAuth *a, long long now, char *msg, size_t cap)
{
    if (cap) msg[0] = 0;
    if (a->logged_in == 0) {
        snprintf(msg, cap, "Sign in to Claude Code: claude auth login (for a server or a schedule, claude setup-token). It isn't signed in.");
        return AH_SIGNED_OUT;
    }
    if (!a->expires) return a->logged_in > 0 ? AH_FINE : AH_UNKNOWN;
    long long earliest = a->expires - 3 * 86400;
    char d1[24], d2[24];
    day(earliest, d1, sizeof d1);
    day(a->expires, d2, sizeof d2);
    if (now >= a->expires) {
        snprintf(msg, cap, "Sign in to Claude Code again: claude auth login (for a server or a schedule, claude setup-token). Its sign-in may have ended, between %s and %s.", d1, d2);
        return AH_ENDED;
    }
    if (now >= a->expires - 7 * 86400) {
        long long left = earliest / 86400 - now / 86400;   /* in UTC dates, as Claude Code counts */
        char when[160];
        if (now >= earliest) snprintf(when, sizeof when, "can end any time now, by %s", d2);
        else if (left < 1) snprintf(when, sizeof when, "ends between %s and %s (today at the earliest)", d1, d2);
        else snprintf(when, sizeof when, "ends between %s and %s (in %lld day%s at the earliest)", d1, d2, left, left == 1 ? "" : "s");
        snprintf(msg, cap, "Sign in to Claude Code again soon: claude auth login (for a server or a schedule, claude setup-token). Its sign-in %s.", when);
        return AH_SOON;
    }
    return AH_FINE;
}
