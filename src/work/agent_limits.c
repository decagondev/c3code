/* c3code work: an agent's usage limits and its retries, said (roadmap 42). See agent_limits.h. */
#include "work/agent_limits.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *s_(const cJSON *o, const char *k) { const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(x) ? x->valuestring : NULL; }
static int num_(const cJSON *o, const char *k, double *v) { const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, k); if (!cJSON_IsNumber(x)) return 0; *v = x->valuedouble; return 1; }
static int true_(const cJSON *o, const char *k) { return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, k)); }

static long long secs_(double t) { return t > 1e11 ? (long long)(t / 1000) : (long long)t; }   /* (milliseconds, if that's what it is) */

int al_from_claude(const cJSON *info, AgentLimit *out)
{
    if (!cJSON_IsObject(info)) return 0;
    memset(out, 0, sizeof *out);
    snprintf(out->agent, sizeof out->agent, "Claude");
    const char *st = s_(info, "status"), *ty = s_(info, "rateLimitType");
    if (!st) return 0;
    out->state = !strcmp(st, "rejected") ? AL_REACHED : !strcmp(st, "allowed_warning") ? AL_WARNING : AL_FINE;
    const char *w = !ty ? "usage limit" : !strcmp(ty, "five_hour") ? "5-hour limit" : !strcmp(ty, "seven_day") ? "weekly limit"
                  : !strcmp(ty, "seven_day_opus") ? "weekly Opus limit" : !strcmp(ty, "seven_day_sonnet") ? "weekly Sonnet limit"
                  : !strcmp(ty, "overage") || !strcmp(ty, "seven_day_overage_included") ? "extra usage" : "usage limit";
    snprintf(out->which, sizeof out->which, "%s", w);
    double v;
    out->used = num_(info, "utilization", &v) ? (int)(v <= 1.0 ? v * 100 + 0.5 : v + 0.5) : -1;   /* (a fraction, or a percent) */
    if (out->used > 100) out->used = 100;
    out->resets = num_(info, "resetsAt", &v) ? secs_(v) : 0;
    out->extra = true_(info, "isUsingOverage") || true_(info, "overageInUse");
    if (out->state == AL_REACHED && out->extra) out->state = AL_WARNING;   /* it goes on, on extra usage */
    return 1;
}

static int codex_window(const cJSON *w, AgentLimit *out)
{
    if (!cJSON_IsObject(w)) return 0;
    memset(out, 0, sizeof *out);
    snprintf(out->agent, sizeof out->agent, "Codex");
    double v;
    out->used = num_(w, "usedPercent", &v) ? (int)(v + 0.5) : -1;
    if (out->used > 100) out->used = 100;
    out->resets = num_(w, "resetsAt", &v) ? secs_(v) : 0;
    double mins = num_(w, "windowDurationMins", &v) ? v : 0;
    if (mins == 300) snprintf(out->which, sizeof out->which, "5-hour limit");
    else if (mins == 10080) snprintf(out->which, sizeof out->which, "weekly limit");
    else if (mins >= 1440 && (long long)mins % 1440 == 0) snprintf(out->which, sizeof out->which, "%lld-day limit", (long long)mins / 1440);
    else if (mins >= 60 && (long long)mins % 60 == 0) snprintf(out->which, sizeof out->which, "%lld-hour limit", (long long)mins / 60);
    else snprintf(out->which, sizeof out->which, "usage limit");
    out->state = out->used >= 100 ? AL_REACHED : out->used >= 80 ? AL_WARNING : AL_FINE;
    return 1;
}

int al_from_codex(const cJSON *snap, AgentLimit out[2])
{
    if (!cJSON_IsObject(snap)) return 0;
    int reached = s_(snap, "rateLimitReachedType") != NULL, n = 0;
    if (codex_window(cJSON_GetObjectItemCaseSensitive(snap, "primary"), &out[n])) n++;
    if (codex_window(cJSON_GetObjectItemCaseSensitive(snap, "secondary"), &out[n])) n++;
    if (reached && n) {   /* the snapshot says a limit was reached: the fullest window is it */
        int k = n == 2 && out[1].used > out[0].used ? 1 : 0;
        out[k].state = AL_REACHED;
    }
    return n;
}

static void when_(long long resets, long long now, char *out, size_t cap)   /* "at 14:00 (in 2 h 10 min)" / "on Thu 3 Dec at 09:00" */
{
    out[0] = 0;
    if (resets <= 0) return;
    time_t tt = (time_t)resets;
    struct tm lt, *p = localtime(&tt);
    if (!p) return;
    lt = *p;
    long long in = resets - now;
    if (in < 0) in = 0;
    char hm[16];
    strftime(hm, sizeof hm, "%H:%M", &lt);
    if (in < 24 * 3600) {
        long long h = in / 3600, m = (in % 3600 + 59) / 60;
        if (m == 60) { h++; m = 0; }
        if (h && m) snprintf(out, cap, "at %s (in %lld h %lld min)", hm, h, m);
        else if (h) snprintf(out, cap, "at %s (in %lld h)", hm, h);
        else snprintf(out, cap, "at %s (in %lld min)", hm, m ? m : 1);
    } else {
        char day[24];
        strftime(day, sizeof day, "%a %d %b", &lt);
        if (day[4] == '0') memmove(day + 4, day + 5, strlen(day + 4));   /* "Thu 3 Dec" */
        snprintf(out, cap, "on %s at %s", day, hm);
    }
}

void al_words(const AgentLimit *l, long long now, char *out, size_t cap)
{
    out[0] = 0;
    if (!l || l->state == AL_FINE) return;
    char when[64], tail[96] = "";
    when_(l->resets, now, when, sizeof when);
    if (when[0]) snprintf(tail, sizeof tail, " It resets %s.", when);
    if (l->state == AL_REACHED)
        snprintf(out, cap, "%s's %s is reached, so it can't go on until then.%s", l->agent, l->which, tail[0] ? tail : " It didn't say when it resets.");
    else if (l->extra)
        snprintf(out, cap, "%s's %s is reached; it goes on with extra usage, which costs.%s", l->agent, l->which, tail);
    else if (l->used >= 0)
        snprintf(out, cap, "%s has used %d%% of its %s.%s", l->agent, l->used, l->which, tail);
    else
        snprintf(out, cap, "%s is close to its %s.%s", l->agent, l->which, tail);
}

void al_keep(AgentLimit *all, int *n, int max, const AgentLimit *l)
{
    int k = 0;
    while (k < *n && strcmp(all[k].which, l->which)) k++;
    if (l->state == AL_FINE) {   /* fine again: it goes */
        if (k < *n) { memmove(&all[k], &all[k + 1], sizeof all[0] * (size_t)(*n - k - 1)); (*n)--; }
        return;
    }
    if (k == *n) { if (k == max) return; (*n)++; }
    all[k] = *l;
}

const AgentLimit *al_reached(const AgentLimit *all, int n, long long now)
{
    for (int k = 0; k < n; k++) if (all[k].state == AL_REACHED && (!all[k].resets || all[k].resets > now)) return &all[k];
    return NULL;
}

int al_should_say(AlMemo *m, const AgentLimit *l)
{
    if (!l || l->state == AL_FINE) return 0;
    char key[96];
    snprintf(key, sizeof key, "%.15s|%.30s|%d|%lld", l->agent, l->which, l->state, l->resets / 600);   /* (a window's reset, to ten minutes) */
    for (int i = 0; i < m->n; i++) if (!strcmp(m->key[i], key)) return 0;
    if (m->n == 8) { memmove(m->key[0], m->key[1], sizeof m->key[0] * 7); m->n = 7; }
    snprintf(m->key[m->n++], sizeof m->key[0], "%.63s", key);
    return 1;
}

static char *dup_(const char *s) { size_t n = strlen(s) + 1; char *d = malloc(n); if (d) memcpy(d, s, n); return d; }

char *al_retry_claude(const cJSON *msg)
{
    if (!cJSON_IsObject(msg)) return NULL;
    double a = 0, mx = 0, d = 0, st = 0, waited = 0;
    num_(msg, "attempt", &a);
    num_(msg, "max_retries", &mx);
    num_(msg, "retry_delay_ms", &d);
    int has_st = num_(msg, "error_status", &st);
    const char *e = s_(msg, "error");
    const cJSON *nr = cJSON_GetObjectItemCaseSensitive(msg, "no_response");
    char why[120];
    if (cJSON_IsObject(nr) && num_(nr, "waited_ms", &waited)) snprintf(why, sizeof why, "the API didn't answer for %.0fs", waited / 1000);
    else snprintf(why, sizeof why, "%s", !e ? "an API error" : !strcmp(e, "overloaded") ? "the API is overloaded" : !strcmp(e, "rate_limit") ? "the API's rate limit"
                  : !strcmp(e, "server_error") ? "the API had an error" : !strcmp(e, "unknown") ? "an API error" : e);
    char status[24] = "";
    if (has_st && st > 0) snprintf(status, sizeof status, " (%.0f)", st);
    char line[300], att[48] = "", in[32] = "";
    if (a > 0 && mx > 0) snprintf(att, sizeof att, ", %.0f of %.0f", a, mx);
    else if (a > 0) snprintf(att, sizeof att, ", attempt %.0f", a);
    if (d >= 1000) snprintf(in, sizeof in, ", in %.0fs", d / 1000);
    else if (d > 0) snprintf(in, sizeof in, ", in a moment");
    snprintf(line, sizeof line, "Retrying%s%s: %s%s.", att, in, why, status);
    return dup_(line);
}

char *al_retry_codex(const cJSON *params)
{
    if (!cJSON_IsObject(params) || !true_(params, "willRetry")) return NULL;
    const cJSON *er = cJSON_GetObjectItemCaseSensitive(params, "error");
    const char *m = s_(er, "message");
    const char *info = s_(er, "codexErrorInfo");
    const char *why = info && !strcmp(info, "serverOverloaded") ? "the API is overloaded" : info && !strcmp(info, "rateLimitExceeded") ? "the API's rate limit"
                    : info && !strcmp(info, "internalServerError") ? "the API had an error" : NULL;
    if (!info && cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(er, "codexErrorInfo")) && cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(er, "codexErrorInfo"), "httpConnectionFailed"))
        why = "the connection failed";
    char line[400];
    if (why) snprintf(line, sizeof line, "Retrying: %s.", why);
    else snprintf(line, sizeof line, "Retrying: %.300s", m && *m ? m : "an error");
    size_t L = strlen(line);
    if (L && line[L - 1] != '.' && L + 1 < sizeof line) { line[L] = '.'; line[L + 1] = 0; }
    return dup_(line);
}
