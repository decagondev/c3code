/* c3code: work/agent_doctor.c. The agent doctor's probes (roadmap 129). */
#include "work/agent_doctor.h"
#include "platform/platform.h"
#include "providers/codex_rpc.h"
#include "providers/acp_rpc.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { PlSem *sem; char *line; int want; volatile int done; } AdWait;

static char *ad_dup(const char *s) { size_t n = strlen(s) + 1; char *r = malloc(n); if (r) memcpy(r, s, n); return r; }
static void ad_on_line(void *ctx, const char *line)   /* the reader thread: the first reply to the request waited for */
{
    AdWait *p = ctx;
    if (p->done || !p->want) return;
    char key[24];
    snprintf(key, sizeof key, "\"id\":%d", p->want);
    if (!strstr(line, key)) return;
    p->line = ad_dup(line);
    p->done = 1;
    pl_sem_post(p->sem);
}
static void ad_on_end(void *ctx) { AdWait *p = ctx; if (!p->done) { p->done = 1; pl_sem_post(p->sem); } }
static char *ad_ask(PlProc *proc, AdWait *p, char *msg, int want, unsigned ms)   /* send, wait for the reply to id `want` */
{
    p->want = want;
    p->done = 0;
    free(p->line);
    p->line = NULL;
    if (msg) { pl_proc_write(proc, msg, strlen(msg)); pl_proc_write(proc, "\n", 1); free(msg); }
    pl_sem_wait_ms(p->sem, ms);
    return p->line;
}

void ad_version(const char *cmd, char *out, size_t cap)
{
    int code;
    char *v = pl_run(cmd, NULL, NULL, 1u << 16, 15000, &code);
    const char *s = v ? v : "";
    while (*s == ' ' || *s == '\n' || *s == '\r') s++;
    size_t k = 0;
    for (; s[k] && s[k] != '\n' && s[k] != '\r' && k + 1 < cap; k++) out[k] = s[k];
    if (cap) out[k] = 0;
    free(v);
}

void ad_codex_account(const char *reply, char *line, size_t cap)
{
    cJSON *j = reply ? cJSON_Parse(reply) : NULL;
    const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "result"), *err = cJSON_GetObjectItemCaseSensitive(j, "error");
    const cJSON *acct = cJSON_GetObjectItemCaseSensitive(res, "account");
    const char *em = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(err, "message"));
    if (!j) snprintf(line, cap, "- Sign-in: unknown (no answer to `account/read` within 20 seconds)\n\n");
    else if (err) snprintf(line, cap, "- Sign-in: **signed out, or its sign-in couldn't be renewed** (%.*s). Sign in again: Ctrl+K, then Sign in to Codex (or `codex logout`, then `codex login`, in a terminal).\n\n", em ? (int)(strlen(em) > 240 ? 240 : strlen(em) - (strlen(em) && em[strlen(em) - 1] == '.')) : 8, em ? em : "an error");
    else if (cJSON_IsObject(acct)) {
        const char *ty = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(acct, "type")), *mail = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(acct, "email")),
                   *plan = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(acct, "planType"));
        if (ty && !strcmp(ty, "chatgpt")) snprintf(line, cap, "- Sign-in: **signed in** with ChatGPT%s%.120s%s%.40s%s\n\n", mail ? " (" : "", mail ? mail : "", plan ? (mail ? ", " : " (") : "", plan ? plan : "", mail || plan ? ")" : "");
        else if (ty && !strcmp(ty, "apiKey")) snprintf(line, cap, "- Sign-in: **an API key**\n\n");
        else snprintf(line, cap, "- Sign-in: **signed in** (%.40s)\n\n", ty ? ty : "an account");
    } else if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(res, "requiresOpenaiAuth")))
        snprintf(line, cap, "- Sign-in: **signed out**. Sign in: Ctrl+K, then Sign in to Codex (or `codex login`, in a terminal).\n\n");
    else snprintf(line, cap, "- Sign-in: not needed (its model provider doesn't use an OpenAI sign-in)\n\n");
    cJSON_Delete(j);
}

void ad_probe(int kind, const char *cmd, const char *auth, const char *cwd, int ask_sandbox, AdProbe *r)
{
    memset(r, 0, sizeof *r);
    AdWait pr = { pl_sem_new(), NULL, 0, 0 };
    PlProc *proc = pl_proc_start(cmd, NULL, NULL, ad_on_line, ad_on_end, &pr, r->start_err, sizeof r->start_err);
    if (!proc) { pl_sem_free(pr.sem); return; }
    r->started = 1;
    if (kind == AD_CODEX) {
        CxConn cc = { 0 };
        char *msg = cx_initialize(&cc);
        char *rp = ad_ask(proc, &pr, msg, cc.rpc_init, 15000);
        CxEvent ev[2];
        int n = rp ? cx_parse(&cc, rp, ev, 2) : 0;
        if (n && ev[0].kind == CX_READY) {
            r->state = 1;
            cx_free(ev, n);
            n = 0;
            char *note = cx_initialized();
            pl_proc_write(proc, note, strlen(note)); pl_proc_write(proc, "\n", 1);
            free(note);
            int rid = 0;   /* signed in? initialize answers either way; refreshToken renews it if it can, at no cost in tokens */
            char *ask = cx_call(&cc, "account/read", "{\"refreshToken\":true}", &rid);
            rp = ad_ask(proc, &pr, ask, rid, 20000);
            ad_codex_account(rp, r->account, sizeof r->account);
            r->signed_out = strstr(r->account, "signed out") != NULL;
            if (ask_sandbox) {
                int srid = 0;
                char *sq = cx_call(&cc, "windowsSandbox/readiness", NULL, &srid);
                rp = ad_ask(proc, &pr, sq, srid, 10000);
                if (rp) r->sandbox = ad_dup(rp);
            }
        }
        else if (n && ev[0].kind == CX_ERROR) { r->state = 2; snprintf(r->refused, sizeof r->refused, "%.300s", ev[0].text ? ev[0].text : ""); }
        cx_free(ev, n);
    } else {   /* ACP: initialize, sign in if it asks, then a session: that says whether you're signed in */
        AcConn ac = { 0 };
        char *msg = ac_initialize(&ac);   /* (the message first: it sets the id waited for) */
        char *rp = ad_ask(proc, &pr, msg, ac.rpc_init, 15000);
        AcEvent ev[2];
        int n = rp ? ac_parse(&ac, rp, auth && *auth ? auth : NULL, ev, 2) : 0;
        if (!n || ev[0].kind != AC_READY) r->state = n ? 1 : 0;
        else {
            int signed_ok = 1;
            if (ev[0].auth) {
                ac_free(ev, n);
                msg = ac_authenticate(&ac, auth);
                rp = ad_ask(proc, &pr, msg, ac.rpc_auth, 15000);
                n = rp ? ac_parse(&ac, rp, NULL, ev, 2) : 0;
                signed_ok = n && ev[0].kind == AC_AUTHED;
            }
            ac_free(ev, n);
            msg = signed_ok ? ac_session_new(&ac, cwd ? cwd : ".") : NULL;
            rp = msg ? ad_ask(proc, &pr, msg, ac.rpc_session, 20000) : NULL;
            n = rp ? ac_parse(&ac, rp, NULL, ev, 2) : 0;
            if (!signed_ok) r->state = 2;
            else if (n && ev[0].kind == AC_SESSION) r->state = 3;
            else if (n && ev[0].kind == AC_ERROR) { r->state = 4; snprintf(r->refused, sizeof r->refused, "%.300s", ev[0].text ? ev[0].text : ""); }
            else r->state = 5;
        }
        ac_free(ev, n);
    }
    pl_proc_kill(proc);
    pl_proc_finish(proc, 3000);
    free(pr.line);
    pl_sem_free(pr.sem);
}

void ad_probe_free(AdProbe *r) { free(r->sandbox); r->sandbox = NULL; }

void ad_lines(int kind, const AdProbe *r, char *out, size_t cap)
{
    if (!cap) return;
    out[0] = 0;
    if (!r->started) { snprintf(out, cap, "- **Couldn't start it** in its agent mode (%s).\n\n", r->start_err); return; }
    if (kind == AD_CODEX) {
        if (r->state == 1) snprintf(out, cap, "- Handshake: **the app-server answers** (initialize)\n%s", r->account);
        else if (r->state == 2) snprintf(out, cap, "- Handshake: **refused**: %s\n\n", r->refused);
        else snprintf(out, cap, "- Handshake: **no answer** within 15 seconds (an old version without `app-server`?)\n\n");
        return;
    }
    switch (r->state) {
    case 0: snprintf(out, cap, "- Handshake: **no answer** within 15 seconds\n\n"); break;
    case 1: snprintf(out, cap, "- Handshake: **refused** (initialize)\n\n"); break;
    case 2: snprintf(out, cap, "- Handshake: it answers, but **signing in failed**\n\n"); break;
    case 3: snprintf(out, cap, "- Handshake: **ready**: it answers and you're signed in (a session opened)\n\n"); break;
    case 4: snprintf(out, cap, "- Handshake: it answers, but a session didn't open: **%s** (signed in?)\n\n", r->refused); break;
    default: snprintf(out, cap, "- Handshake: it answers, but opening a session got **no reply** within 20 seconds\n\n"); break;
    }
}
