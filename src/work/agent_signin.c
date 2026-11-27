/* c3code work: signing an agent in from c3code (roadmap 52). See agent_signin.h. */
#include "work/agent_signin.h"
#include "work/agent_health.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static const char *js(const cJSON *o, const char *k) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); }

static void put(SignIn *s, const char *line)   /* a line to write, after any already waiting */
{
    size_t n = strlen(s->out);
    snprintf(s->out + n, sizeof s->out - n, "%s\n", line);
}

void si_start(SignIn *s, int codex, const char *version)
{
    memset(s, 0, sizeof *s);
    s->codex = codex;
    if (codex) {
        char b[300];
        snprintf(b, sizeof b, "{\"id\":1,\"method\":\"initialize\",\"params\":{\"clientInfo\":{\"name\":\"c3code\",\"version\":\"%.20s\"}}}", version ? version : "1");
        put(s, b);
    } else put(s, "{\"type\":\"control_request\",\"request_id\":\"c3-signin\",\"request\":{\"subtype\":\"claude_authenticate\",\"loginWithClaudeAi\":true}}");
    s->step = 1;
}

void si_start_remote(SignIn *s, int codex, const char *version)
{
    si_start(s, codex, version);
    s->remote = 1;
}

static void url_state(const char *url, char *out, size_t cap)   /* its state= (the manual link's), or "" */
{
    if (cap) out[0] = 0;
    const char *a = url ? strstr(url, "state=") : NULL;
    if (!a || (a[-1] != '?' && a[-1] != '&')) return;
    a += 6;
    size_t n = strcspn(a, "&#");
    if (n >= cap) n = cap - 1;
    memcpy(out, a, n);
    out[n] = 0;
}

int si_code(SignIn *s, const char *pasted)
{
    s->out[0] = 0;
    if (!s->needs_code || s->step != 2 || !pasted) return 0;
    while (*pasted == ' ' || *pasted == '\t' || *pasted == '\n' || *pasted == '\r') pasted++;
    char code[600], state[200];
    snprintf(code, sizeof code, "%s", pasted);
    size_t n = strlen(code);
    while (n && (code[n - 1] == ' ' || code[n - 1] == '\n' || code[n - 1] == '\r' || code[n - 1] == '\t')) code[--n] = 0;
    if (!n) return 0;
    char *h = strchr(code, '#');   /* "code#state", as its page shows it */
    if (h) { *h = 0; snprintf(state, sizeof state, "%s", h + 1); }
    else snprintf(state, sizeof state, "%s", s->state);
    cJSON *o = cJSON_CreateObject(), *rq;
    cJSON_AddStringToObject(o, "type", "control_request");
    cJSON_AddStringToObject(o, "request_id", "c3-signin-code");
    rq = cJSON_AddObjectToObject(o, "request");
    cJSON_AddStringToObject(rq, "subtype", "claude_oauth_callback");
    cJSON_AddStringToObject(rq, "authorizationCode", code);
    cJSON_AddStringToObject(rq, "state", state);
    char *line = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    put(s, line);
    free(line);
    s->needs_code = 0;   /* (once: the wait says how it went) */
    return 1;
}

static int fail(SignIn *s, const char *what, const char *why)
{
    snprintf(s->words, sizeof s->words, "%s%s%.400s%s", what, why && *why ? " (" : "", why && *why ? why : "", why && *why ? ")" : "");
    s->step = 9;
    return SI_FAILED;
}

static int claude_line(SignIn *s, const cJSON *j)
{
    const char *type = js(j, "type");
    if (!type || strcmp(type, "control_response")) return SI_NONE;
    const cJSON *r = cJSON_GetObjectItemCaseSensitive(j, "response");
    const char *rid = js(r, "request_id"), *sub = js(r, "subtype");
    int ok = sub && !strcmp(sub, "success");
    const cJSON *body = cJSON_GetObjectItemCaseSensitive(r, "response");
    if (rid && !strcmp(rid, "c3-signin") && s->step == 1) {
        const char *u = s->remote ? js(body, "manualUrl") : js(body, "automaticUrl") ? js(body, "automaticUrl") : js(body, "manualUrl");
        if (!ok || !u) return fail(s, "Claude Code couldn't start signing in", js(r, "error"));
        snprintf(s->url, sizeof s->url, "%s", u);
        if (s->remote) { s->needs_code = 1; url_state(u, s->state, sizeof s->state); }   /* its page shows a code, to paste back */
        put(s, "{\"type\":\"control_request\",\"request_id\":\"c3-signin-wait\",\"request\":{\"subtype\":\"claude_oauth_wait_for_completion\"}}");
        s->step = 2;
        return SI_URL;
    }
    if (rid && !strcmp(rid, "c3-signin-wait") && s->step == 2) {
        s->needs_code = 0;
        if (!ok) return fail(s, "Signing in to Claude Code didn't finish", js(r, "error"));
        char w[400];
        const cJSON *acct = cJSON_GetObjectItemCaseSensitive(body, "account");
        if (acct && agent_account_claude(acct, w, sizeof w)) snprintf(s->words, sizeof s->words, "%s.", w);
        else snprintf(s->words, sizeof s->words, "Claude Code is signed in.");
        s->step = 3;
        return SI_DONE;
    }
    return SI_NONE;
}

static int codex_line(SignIn *s, const cJSON *j)
{
    const cJSON *idj = cJSON_GetObjectItemCaseSensitive(j, "id"), *err = cJSON_GetObjectItemCaseSensitive(j, "error"), *res = cJSON_GetObjectItemCaseSensitive(j, "result");
    const char *method = js(j, "method");
    int id = cJSON_IsNumber(idj) ? (int)idj->valuedouble : 0;
    if (id == 1 && s->step == 1) {
        if (err) return fail(s, "Codex couldn't start signing in", js(err, "message"));
        put(s, "{\"method\":\"initialized\"}");
        put(s, s->remote ? "{\"id\":2,\"method\":\"account/login/start\",\"params\":{\"type\":\"chatgptDeviceCode\"}}"   /* (a code to type at its page: 52b) */
                         : "{\"id\":2,\"method\":\"account/login/start\",\"params\":{\"type\":\"chatgpt\"}}");
        s->step = 2;
        return SI_NONE;
    }
    if (id == 2 && s->step == 2) {
        const char *u = s->remote ? js(res, "verificationUrl") : js(res, "authUrl");
        if (err || !u) return fail(s, "Codex couldn't start signing in", err ? js(err, "message") : "no sign-in page");
        if (s->remote && js(res, "userCode")) snprintf(s->code, sizeof s->code, "%s", js(res, "userCode"));
        snprintf(s->url, sizeof s->url, "%s", u);
        if (js(res, "loginId")) snprintf(s->login_id, sizeof s->login_id, "%s", js(res, "loginId"));
        s->step = 3;
        return SI_URL;
    }
    if (method && !strcmp(method, "account/login/completed") && s->step == 3) {
        const cJSON *p = cJSON_GetObjectItemCaseSensitive(j, "params");
        if (!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p, "success"))) return fail(s, "Signing in to Codex didn't finish", js(p, "error"));
        put(s, "{\"id\":3,\"method\":\"account/read\",\"params\":{\"refreshToken\":false}}");   /* which account */
        s->step = 4;
        return SI_NONE;
    }
    if (id == 3 && s->step == 4) {
        char w[400];
        if (res && agent_account_codex(res, w, sizeof w)) snprintf(s->words, sizeof s->words, "%s.", w);
        else snprintf(s->words, sizeof s->words, "Codex is signed in.");
        s->step = 5;
        return SI_DONE;
    }
    return SI_NONE;
}

int si_line(SignIn *s, const char *line)
{
    s->out[0] = 0;
    if (s->step >= 9 || !line || *line != '{') return SI_NONE;
    cJSON *j = cJSON_Parse(line);
    if (!j) return SI_NONE;
    int r = s->codex ? codex_line(s, j) : claude_line(s, j);
    cJSON_Delete(j);
    return r;
}

int si_gave_up(SignIn *s, int timed_out)
{
    s->out[0] = 0;
    const char *who = s->codex ? "Codex" : "Claude Code";
    char what[120];
    snprintf(what, sizeof what, timed_out ? "Signing in to %s took more than ten minutes, so c3code stopped waiting" : "%s stopped before it was signed in", who);
    return fail(s, what, NULL);
}

void si_terminal_command(const char *w, char *out, size_t cap)
{
    if (cap) out[0] = 0;
    const char *a = w ? strstr(w, "run  ") : NULL;
    if (!a) return;
    a += 5;
    const char *b = strstr(a, "  ");
    size_t n = b ? (size_t)(b - a) : strlen(a);
    if (n >= cap) n = cap - 1;
    memcpy(out, a, n);
    out[n] = 0;
}
