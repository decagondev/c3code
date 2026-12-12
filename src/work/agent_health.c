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

static void said_part(const char *text, char *o, size_t cap)   /* " Claude Code said: \"...\"" (its own words, short), or "" */
{
    if (!text || !*text) { if (cap) o[0] = 0; return; }
    snprintf(o, cap, " Claude Code said: \"%.300s\"", text);
}

int agent_error_words(const char *code, const char *text, int synthetic, char *out, size_t cap)
{
    char said[340];
    said_part(text, said, sizeof said);
    if (cap) out[0] = 0;
    if (!code || !*code) return 0;
    if (!strcmp(code, "authentication_failed"))
        snprintf(out, cap, "Claude Code is signed out (its sign-in ended and couldn't be renewed), so it didn't answer. Sign in again: claude auth login in a terminal (or run claude and type /login), then send again.");
    else if (!strcmp(code, "oauth_org_not_allowed"))
        snprintf(out, cap, "Claude Code's account isn't in an organization this computer's settings allow, so it didn't answer. Sign in with an account from that organization: claude auth login in a terminal.%s", said);
    else if (!strcmp(code, "account_on_hold"))
        snprintf(out, cap, "Claude Code's account is on hold, so it didn't answer. Check the account on claude.ai (or with its organization's admin).%s", said);
    else if (!strcmp(code, "verification_required"))
        snprintf(out, cap, "Claude Code's account needs verifying before it can answer. Run claude in a terminal and follow what it asks, then send again.%s", said);
    else if (!strcmp(code, "billing_error"))
        snprintf(out, cap, "Claude Code couldn't bill its account (a payment, a plan or its credit), so it didn't answer. Check the account's billing, then send again.%s", said);
    else if (!strcmp(code, "model_not_found"))
        snprintf(out, cap, "The model this thread asks for isn't there for Claude Code's account, so it didn't answer. Choose another model, then send again.%s", said);
    else if (!strcmp(code, "cloud_credential_error"))
        snprintf(out, cap, "Claude Code's sign-in to its cloud provider failed (Bedrock, Vertex or Foundry), so it didn't answer. Renew it (for example aws sso login, or gcloud auth application-default login), then send again.%s", said);
    else if (!strcmp(code, "rate_limit") && synthetic)
        snprintf(out, cap, "Claude Code hit a usage limit, so it didn't answer.%s", said);
    else if (!strcmp(code, "overloaded") && synthetic)
        snprintf(out, cap, "Claude's servers are overloaded, so Claude Code didn't answer. Send again in a while.%s", said);
    else if (synthetic)   /* no reply of its own: its words are all there is (limits and retries are said on their own: roadmap 42) */
        snprintf(out, cap, "Claude Code couldn't answer (%.40s).%s", code, said);
    else return 0;   /* a reply came too: it says what happened */
    return 1;
}

int agent_model_words(const char *model, const char *code, const char *error, char *out, size_t cap)
{
    char m[120];
    snprintf(m, sizeof m, "%s", model && *model ? model : "its default model");
    const char *c = code ? code : "";
    if (!strcmp(c, "not_found") || !strcmp(c, "catalog_unknown") || !strcmp(c, "not_offered"))
        snprintf(out, cap, "Claude Code didn't switch to %s: there's no such model for it%s. It stays on the model it had.", m, !strcmp(c, "not_offered") ? " in this version (an update may offer it)" : "");
    else if (!strcmp(c, "restricted_by_org") || !strcmp(c, "unavailable_for_account") || !strcmp(c, "oauth_org_not_allowed"))
        snprintf(out, cap, "Claude Code didn't switch to %s: this account or its organization can't use it. It stays on the model it had.", m);
    else if (!strcmp(c, "credits_required"))
        snprintf(out, cap, "Claude Code didn't switch to %s: it needs credits on the account. It stays on the model it had.", m);
    else if (!strcmp(c, "auth_failed"))
        snprintf(out, cap, "Claude Code didn't switch to %s: it's signed out. Sign in again (Ctrl+K, then Sign in to Claude Code), then choose it again.", m);
    else if (!strcmp(c, "rate_limit") || !strncmp(c, "check_", 6))
        snprintf(out, cap, "Claude Code couldn't check %s just now, so it didn't switch. Choose it again in a while.", m);
    else if (!strcmp(c, "blocked_by_hook"))
        snprintf(out, cap, "A hook kept Claude Code from switching to %s. It stays on the model it had.", m);
    else if (!strncmp(c, "alias_1m", 8))
        snprintf(out, cap, "Claude Code didn't switch to %s: the 1M-token context isn't available here. It stays on the model it had.", m);
    else snprintf(out, cap, "Claude Code didn't switch to %s%s%.300s%s It stays on the model it had.", m, error && *error ? " (" : ".", error && *error ? error : "", error && *error ? ")." : "");
    return 1;
}

static void account_line(const char *who, const char *email, const char *plan, const char *org, const char *how, char *out, size_t cap)
{
    char extra[300] = "";
    size_t k = 0;
    const char *parts[3] = { plan, org, how };
    for (int i = 0; i < 3; i++)
        if (parts[i] && *parts[i]) k += snprintf(extra + k, k < sizeof extra ? sizeof extra - k : 0, "%s%.100s", k ? ", " : " (", parts[i]);
    if (k && k + 2 < sizeof extra) strcat(extra, ")");
    snprintf(out, cap, "%s is signed in as %.160s%s", who, email, extra);
}

int agent_account_claude(const cJSON *acct, char *out, size_t cap)
{
    if (cap) out[0] = 0;
    const char *email = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(acct, "email"));
    const char *prov = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(acct, "apiProvider"));
    const char *plan = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(acct, "subscriptionType"));
    const char *org = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(acct, "organization"));
    char pl[64] = "";
    if (plan && *plan) {   /* "max" -> "Claude Max"; its own words otherwise */
        if (!strcmp(plan, "max") || !strcmp(plan, "pro") || !strcmp(plan, "team") || !strcmp(plan, "enterprise")) snprintf(pl, sizeof pl, "Claude %c%s", plan[0] - 32, plan + 1);
        else snprintf(pl, sizeof pl, "%s", plan);
    }
    if (email && *email) { account_line("Claude Code", email, pl, org, NULL, out, cap); return 1; }
    if (prov && strcmp(prov, "firstParty")) {   /* Bedrock, Vertex...: its cloud's credentials, no account of Anthropic's */
        snprintf(out, cap, "Claude Code works through %s (its cloud credentials, not a claude.ai sign-in)", !strcmp(prov, "bedrock") ? "Amazon Bedrock" : !strcmp(prov, "vertex") ? "Google Vertex AI" : !strcmp(prov, "foundry") ? "Microsoft Foundry" : prov);
        return 1;
    }
    return 0;   /* an API key or a token: no account named */
}

int agent_account_codex(const cJSON *result, char *out, size_t cap)
{
    if (cap) out[0] = 0;
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(result, "account");
    const char *ty = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "type"));
    const char *email = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "email"));
    const char *plan = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "planType"));
    char pl[64] = "";
    if (plan && *plan) snprintf(pl, sizeof pl, "ChatGPT %c%s", plan[0] >= 'a' && plan[0] <= 'z' ? plan[0] - 32 : plan[0], plan + 1);
    if (ty && !strcmp(ty, "chatgpt") && email && *email) { account_line("Codex", email, pl, NULL, NULL, out, cap); return 1; }
    if (ty && !strcmp(ty, "apiKey")) { snprintf(out, cap, "Codex uses an API key (not a ChatGPT sign-in)"); return 1; }
    return 0;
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
    if (has(m, "(exit code 126)"))   /* found but can't be run: Claude Code 2.1.346 when npm 12 skipped its install script, or a shell's (roadmap 165) */
        return "The agent is installed but couldn't run: its install didn't finish (npm 12 can skip that step) or its file can't be run. Do what its message says, or install it again, then send again.";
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
    const char *em = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "email")), *og = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "orgName")),
               *pl = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "subscriptionType"));
    if (em) snprintf(a->email, sizeof a->email, "%s", em);
    if (og) snprintf(a->org, sizeof a->org, "%s", og);
    if (pl) snprintf(a->plan, sizeof a->plan, "%s", pl);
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

/* ---- Claude Code's error result (roadmap 84) ---- */

static const struct { const char *reason, *fix; } k_start_fix[] = {
    { "cwd_unavailable", "The thread's folder is gone, or can't be read: put it back (or let c3code read it), or start the thread again in another folder." },
    { "shell_tool_missing", "Claude Code runs commands with Git for Windows' Git Bash, and it isn't installed: install Git for Windows (git-scm.com), or set CLAUDE_CODE_USE_POWERSHELL_TOOL=1 for PowerShell instead, then send again." },
    { "bypass_root", "Claude Code won't skip approvals when it runs as root (or with sudo): choose another approval mode for this thread, then send again." },
    { "resume_target_not_found", "Claude Code no longer has this conversation (its file was deleted or moved, or can't be reached now). Your next message starts a new one, without what was said before." },
    { "gateway_signin_required", "Sign in again: claude auth login in a terminal, then send again." },
    { "org_config_refused", "Your organization's settings were refused for this sign-in: sign in again (claude auth login in a terminal), or ask whoever manages Claude Code there." },
    { "org_verify_failed", "Your sign-in's organization couldn't be checked (the network, or a sign-in that ended): sign in again if it keeps happening." },
    { "org_config_required_unavailable", "Claude Code couldn't load your organization's settings (the network, a proxy, or Anthropic's end): send again in a minute." },
    { "consumer_terms_review_in_terminal", "Anthropic's updated Consumer Terms need your answer: run claude in a terminal once to review them, then send again." },
    { "consumer_terms_accept_on_web", "Anthropic's updated Consumer Terms need your answer: accept them on claude.ai (the address is in Claude Code's words above), then send again." },
    { "cli_version_too_old", "This Claude Code is older than Anthropic allows: update it (claude update in a terminal), then send again." },
    { "temp_dir_unusable", "Claude Code's temporary folder is unsafe or couldn't be made: check TEMP (TMPDIR outside Windows), then send again." },
    { "proxy_invalid", "A proxy setting (HTTPS_PROXY or the like) isn't a complete address: correct it, then send again." },
    { "sandbox_required_unavailable", "Your organization requires Claude Code's sandbox, and it can't run here: ask whoever manages Claude Code there." },
    { "session_held_by_background", "This conversation is running as a Claude Code background session: stop that one, then send again." },
    { "worktree_unverified", "Claude Code couldn't check this session's worktree just now: send again in a minute." },
};

int agent_result_failure(const cJSON *r, char *words, size_t wcap, char *fix, size_t fcap)
{
    if (wcap) words[0] = 0;
    if (fcap) fix[0] = 0;
    const char *ty = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "type")), *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "subtype"));
    if (!ty || strcmp(ty, "result") || !(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "is_error")) || (sub && strncmp(sub, "success", 7)))) return 0;
    int f = 0;
    size_t k = 0;
    const cJSON *e;
    cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(r, "errors")) {
        const char *s = cJSON_GetStringValue(e);
        if (!s || !*s || k + 2 >= wcap) continue;
        k += snprintf(words + k, wcap - k, "%s%s", k ? "\n" : "", s);
        if (k >= wcap) k = wcap - 1;
    }
    while (k && (words[k - 1] == '\n' || words[k - 1] == ' ')) words[--k] = 0;
    if (k) f |= AR_WORDS;
    const char *why = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "startup_failure_reason"));
    if (why && *why) f |= AR_STARTUP;
    if ((why && !strcmp(why, "resume_target_not_found")) || (!why && has(words, "No conversation found with session ID"))) {
        f |= AR_GONE | AR_STARTUP;
        why = "resume_target_not_found";
    }
    for (size_t i = 0; why && i < sizeof k_start_fix / sizeof *k_start_fix; i++)
        if (!strcmp(why, k_start_fix[i].reason)) { snprintf(fix, fcap, "%s", k_start_fix[i].fix); break; }
    if ((why && strstr(why, "account")) || has(words, "allow-account-switch")) {   /* another account's or API key's conversation (Claude Code 2.1.341, roadmap 163) */
        f |= AR_ACCOUNT | AR_STARTUP;
        snprintf(fix, fcap, "This conversation was started under another account or API key, and Claude Code stops before going on with it under this one. Send again to go on with it under this account, or start a new thread.");
    }
    if (why && !strcmp(why, "config_file_invalid")) {   /* the file, and the backup it found (to check before it's copied over) */
        const cJSON *ic = cJSON_GetObjectItemCaseSensitive(r, "invalid_config_file");
        const char *p = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ic, "path")), *b = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ic, "backup_path"));
        if (p && b) snprintf(fix, fcap, "Claude Code won't start while %s isn't valid JSON. It found a backup, %s: check that it's whole, then copy it over the file (or mend the file), and send again.", p, b);
        else if (p) snprintf(fix, fcap, "Claude Code won't start while %s isn't valid JSON: mend the file, then send again.", p);
        else snprintf(fix, fcap, "One of Claude Code's settings files isn't valid JSON (its words say which): mend it, then send again.");
    }
    return f;
}
