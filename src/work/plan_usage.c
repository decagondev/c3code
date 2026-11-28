/* c3code work: how much of your plan is used (roadmap 58). See plan_usage.h. */
#include "work/plan_usage.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); }
static const cJSON *jo(const cJSON *o, const char *k) { return cJSON_GetObjectItemCaseSensitive(o, k); }

static void put(PlanAsk *p, const char *line)
{
    size_t n = strlen(p->out);
    snprintf(p->out + n, sizeof p->out - n, "%s\n", line);
}

void pu_start(PlanAsk *p, int codex, const char *version, long long now)
{
    memset(p, 0, sizeof *p);
    p->codex = codex;
    p->now = now;
    char b[300];
    if (codex) {
        snprintf(b, sizeof b, "{\"id\":1,\"method\":\"initialize\",\"params\":{\"clientInfo\":{\"name\":\"c3code\",\"version\":\"%.20s\"}}}", version ? version : "1");
        put(p, b);
    } else {
        put(p, "{\"type\":\"control_request\",\"request_id\":\"c3-usage-init\",\"request\":{\"subtype\":\"initialize\"}}");
        put(p, "{\"type\":\"control_request\",\"request_id\":\"c3-usage\",\"request\":{\"subtype\":\"get_usage\",\"skip_behaviors\":true}}");
    }
    p->step = 1;
}

long long pu_iso_time(const char *s)
{
    int y, mo, d, h = 0, mi = 0, se = 0;
    if (!s || sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &se) < 3) return 0;
    if (mo < 1 || mo > 12) return 0;
    static const int cum[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    long long days = (long long)(y - 1970) * 365 + ((y - 1969) / 4) - ((y - 1901) / 100) + ((y - 1601) / 400) + cum[mo - 1] + d - 1;
    if (mo > 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) days++;
    long long t = days * 86400 + h * 3600 + mi * 60 + se;
    const char *z = strpbrk(s + 10, "Z+-");   /* (after the date: its offset) */
    if (z && (*z == '+' || *z == '-')) {
        int oh = 0, om = 0;
        if (sscanf(z + 1, "%2d:%2d", &oh, &om) >= 1) t -= (*z == '+' ? 1 : -1) * (long long)(oh * 3600 + om * 60);
    }
    return t;
}

void pu_resets(long long at, long long now, char *out, size_t cap)
{
    long long s = at - now;
    if (at <= 0) snprintf(out, cap, "%s", "");
    else if (s <= 60) snprintf(out, cap, "now");
    else if (s < 3600) snprintf(out, cap, "in %lld min", (s + 30) / 60);
    else if (s < 86400) { long long m = (s + 30) / 60; if (m % 60) snprintf(out, cap, "in %lld h %lld min", m / 60, m % 60); else snprintf(out, cap, "in %lld h", m / 60); }
    else { long long dd = (s + 43200) / 86400; snprintf(out, cap, "in %lld day%s", dd, dd == 1 ? "" : "s"); }
}

static void cap_first(const char *s, char *out, size_t cap)
{
    snprintf(out, cap, "%s", s ? s : "");
    if (out[0] >= 'a' && out[0] <= 'z') out[0] -= 32;
}

static size_t window_line(char *o, size_t cap, const char *what, double used, long long at, long long now)
{
    char r[60];
    pu_resets(at, now, r, sizeof r);
    return (size_t)snprintf(o, cap, "- %s: %.0f%% used%s%s.\n", what, used, r[0] ? ", resets " : "", r);
}

int pu_claude_words(const char *json, long long now, char *out, size_t cap)
{
    cJSON *j = json ? cJSON_Parse(json) : NULL;
    if (!j || !cJSON_IsBool(jo(j, "rate_limits_available"))) { cJSON_Delete(j); return 0; }
    size_t n = 0;
    out[0] = 0;
    const char *plan = js(j, "subscription_type");
    const cJSON *rl = jo(j, "rate_limits");
    if (!cJSON_IsTrue(jo(j, "rate_limits_available"))) {
        snprintf(out, cap, "Claude Code: no plan limits apply here (an API key, or a cloud provider): it's paid as it's used.");
        cJSON_Delete(j);
        return 1;
    }
    char p[40];
    cap_first(plan, p, sizeof p);
    n += (size_t)snprintf(out + n, cap - n, "Claude Code%s%s%s:\n", plan ? ", on the " : "", plan ? p : "", plan ? " plan" : "");
    if (!cJSON_IsObject(rl)) { snprintf(out + n, cap - n, "- Its usage couldn't be read just now."); cJSON_Delete(j); return 1; }
    static const struct { const char *k, *w; } wins[] = { { "five_hour", "The 5-hour window" }, { "seven_day", "The week" }, { "seven_day_opus", "Opus, the week" },
                                                          { "seven_day_sonnet", "Sonnet, the week" }, { "seven_day_oauth_apps", "Apps signed in with your account, the week" } };
    int any = 0;
    for (size_t i = 0; i < sizeof wins / sizeof wins[0] && n < cap; i++) {
        const cJSON *w = jo(rl, wins[i].k), *u = jo(w, "utilization");
        if (!cJSON_IsNumber(u)) continue;
        n += window_line(out + n, cap - n, wins[i].w, u->valuedouble, pu_iso_time(js(w, "resets_at")), now);
        any = 1;
    }
    const cJSON *x;
    cJSON_ArrayForEach(x, jo(rl, "model_scoped")) {   /* per model, as the server names them */
        const cJSON *u = jo(x, "utilization");
        if (!cJSON_IsNumber(u) || !js(x, "display_name") || n >= cap) continue;
        char w[120];
        snprintf(w, sizeof w, "%.80s, the week", js(x, "display_name"));
        n += window_line(out + n, cap - n, w, u->valuedouble, pu_iso_time(js(x, "resets_at")), now);
        any = 1;
    }
    const cJSON *ex = jo(rl, "extra_usage");
    if (cJSON_IsObject(ex) && n < cap) {
        const cJSON *u = jo(ex, "utilization");
        if (!cJSON_IsTrue(jo(ex, "is_enabled"))) n += (size_t)snprintf(out + n, cap - n, "- Extra usage: off.\n");
        else if (cJSON_IsNumber(u)) n += (size_t)snprintf(out + n, cap - n, "- Extra usage: on, %.0f%% of its monthly limit used.\n", u->valuedouble);
        else n += (size_t)snprintf(out + n, cap - n, "- Extra usage: on.\n");
        any = 1;
    }
    if (!any && n < cap) n += (size_t)snprintf(out + n, cap - n, "- No window is in use yet.\n");
    while (n && out[n - 1] == '\n') out[--n] = 0;
    cJSON_Delete(j);
    return 1;
}

static void window_name(const cJSON *w, char *out, size_t cap)
{
    const cJSON *m = jo(w, "windowDurationMins");
    long long mins = cJSON_IsNumber(m) ? (long long)m->valuedouble : 0;
    if (mins == 10080) snprintf(out, cap, "The week");
    else if (mins && mins % 1440 == 0) snprintf(out, cap, "The %lld-day window", mins / 1440);
    else if (mins && mins % 60 == 0) snprintf(out, cap, "The %lld-hour window", mins / 60);
    else if (mins) snprintf(out, cap, "The %lld-minute window", mins);
    else snprintf(out, cap, "A window");
}

static size_t snapshot(const cJSON *s, const char *label, long long now, char *out, size_t cap)
{
    size_t n = 0;
    static const char *k[] = { "primary", "secondary" };
    for (int i = 0; i < 2 && n < cap; i++) {
        const cJSON *w = jo(s, k[i]), *u = jo(w, "usedPercent"), *r = jo(w, "resetsAt");
        if (!cJSON_IsNumber(u)) continue;
        char nm[160], wn[60];
        window_name(w, wn, sizeof wn);
        if (label) snprintf(nm, sizeof nm, "%.80s, %c%s", label, wn[0] + 32, wn + 1); else snprintf(nm, sizeof nm, "%s", wn);
        n += window_line(out + n, cap - n, nm, u->valuedouble, cJSON_IsNumber(r) ? (long long)r->valuedouble : 0, now);
    }
    return n;
}

int pu_codex_words(const char *json, long long now, char *out, size_t cap)
{
    cJSON *j = json ? cJSON_Parse(json) : NULL;
    const cJSON *s = jo(j, "rateLimits");
    if (!cJSON_IsObject(s) && cJSON_IsObject(jo(j, "primary"))) s = j;   /* (a snapshot itself) */
    if (!cJSON_IsObject(s)) { cJSON_Delete(j); return 0; }
    size_t n = 0;
    char p[40];
    const char *plan = js(s, "planType");
    if (plan && !strcmp(plan, "unknown")) plan = NULL;
    cap_first(plan, p, sizeof p);
    n += (size_t)snprintf(out + n, cap - n, "Codex%s%s%s:\n", plan ? ", on the " : "", plan ? p : "", plan ? " plan" : "");
    size_t before = n;
    n += snapshot(s, NULL, now, out + n, cap - n);
    const cJSON *by = jo(j, "rateLimitsByLimitId"), *x;
    cJSON_ArrayForEach(x, by) {   /* the others (a model's own, say): by their names */
        const char *id = js(x, "limitId"), *own = js(s, "limitId");
        if (id && own && !strcmp(id, own)) continue;
        if (n < cap) n += snapshot(x, js(x, "limitName") ? js(x, "limitName") : x->string, now, out + n, cap - n);
    }
    const cJSON *cr = jo(s, "credits");
    if (cJSON_IsObject(cr) && cJSON_IsTrue(jo(cr, "hasCredits")) && n < cap) {
        if (cJSON_IsTrue(jo(cr, "unlimited"))) n += (size_t)snprintf(out + n, cap - n, "- Credits: unlimited.\n");
        else n += (size_t)snprintf(out + n, cap - n, "- Credits: %s left.\n", js(cr, "balance") ? js(cr, "balance") : "some");
    }
    if (n == before && n < cap) n += (size_t)snprintf(out + n, cap - n, "- No window is in use yet.\n");
    while (n && out[n - 1] == '\n') out[--n] = 0;
    cJSON_Delete(j);
    return 1;
}

static int fail(PlanAsk *p, const char *what, const char *why)
{
    snprintf(p->words, sizeof p->words, "%s%s%.400s%s", what, why && *why ? " (" : "", why && *why ? why : "", why && *why ? ")." : ".");
    p->step = 9;
    return PU_FAILED;
}

int pu_line(PlanAsk *p, const char *line)
{
    p->out[0] = 0;
    if (p->step >= 9 || !line || *line != '{') return PU_NONE;
    cJSON *j = cJSON_Parse(line);
    if (!j) return PU_NONE;
    int r = PU_NONE;
    if (!p->codex) {
        const cJSON *rs = jo(j, "response");
        const char *type = js(j, "type"), *rid = js(rs, "request_id"), *sub = js(rs, "subtype");
        if (type && !strcmp(type, "control_response") && rid && !strcmp(rid, "c3-usage")) {
            if (!sub || strcmp(sub, "success")) r = fail(p, "Claude Code couldn't say how much of your plan is used", js(rs, "error"));
            else {
                char *b = cJSON_PrintUnformatted(jo(rs, "response"));
                if (pu_claude_words(b, p->now, p->words, sizeof p->words)) { p->step = 3; r = PU_DONE; }
                else r = fail(p, "Claude Code's answer wasn't one c3code knows", NULL);
                free(b);
            }
        }
    } else {
        const cJSON *idj = jo(j, "id"), *err = jo(j, "error");
        int id = cJSON_IsNumber(idj) ? (int)idj->valuedouble : 0;
        if (id == 1 && p->step == 1) {
            if (err) r = fail(p, "Codex couldn't start", js(err, "message"));
            else { put(p, "{\"method\":\"initialized\"}"); put(p, "{\"id\":2,\"method\":\"account/rateLimits/read\"}"); p->step = 2; }
        } else if (id == 2 && p->step == 2) {
            if (err) r = fail(p, "Codex couldn't say how much of your plan is used", js(err, "message"));
            else {
                char *b = cJSON_PrintUnformatted(jo(j, "result"));
                if (pu_codex_words(b, p->now, p->words, sizeof p->words)) { p->step = 3; r = PU_DONE; }
                else r = fail(p, "Codex's answer wasn't one c3code knows", NULL);
                free(b);
            }
        }
    }
    cJSON_Delete(j);
    return r;
}
