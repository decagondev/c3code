/* c3code: features/remote_thread.c. Threads that run on a c3code server (c3code-server, on another machine): the
 * desktop sends your messages to it, shows its view of the conversation (polled every 2 seconds), follows whether
 * it's working, stops it, and answers its agents' approvals. Talks to the server's API with core/http. */
#include "app/c3.h"

typedef struct { int tid; char host[128], token[96], path[160]; int port; char *body; char *reply; int status; char err[120]; } RemoteCall;

static void rc_free(RemoteCall *c) { free(c->body); free(c->reply); free(c); }
static RemoteCall *rc_new(const Thread *t, const char *path, const char *body)
{
    RemoteCall *c = calloc(1, sizeof *c);
    c->tid = t->id;
    snprintf(c->host, sizeof c->host, "%s", t->remote_host);
    snprintf(c->token, sizeof c->token, "%s", t->remote_token);
    snprintf(c->path, sizeof c->path, "%s", path);
    c->port = t->remote_port;
    if (body) c->body = xstrdup(body);
    return c;
}

static void remote_answer(Thread *t, int choice);
static void chip_allow(Thread *t) { remote_answer(t, 0); }

/* ---- polling: the conversation, whether it's working, an approval ---- */

static void poll_deliver(void *arg)   /* main thread */
{
    RemoteCall *c = arg;
    Thread *t = thread_by_id(c->tid);
    if (t) t->remote_polling = FALSE;
    cJSON *j = t && c->reply && c->status == 200 ? cJSON_Parse(c->reply) : NULL;
    if (t && j) {
        const char *md = jstr(j, "markdown");
        if (md && (!t->remote_md || strcmp(md, t->remote_md))) {
            free(t->remote_md);
            t->remote_md = xstrdup(md);
            if (t == g_cur) thread_render_all(t);
        }
        BOOL busy = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "busy"));
        if (busy != t->session.busy) { t->session.busy = busy; ev_publish(EV_CHANGED, t->id, NULL, NULL); }
        const cJSON *ap = cJSON_GetObjectItemCaseSensitive(j, "approval");
        const char *at = ap ? jstr(ap, "text") : NULL;
        if (at && (!t->remote_appr || strcmp(at, t->remote_appr))) {   /* the server's agent waits for you */
            free(t->remote_appr);
            t->remote_appr = xstrdup(at);
            offer_set(t, L"\x25B8  Allow (on the server)", chip_allow, NULL);
            ev_publish(EV_ATTENTION, t->id, NULL, NULL);
        } else if (!at && t->remote_appr) { free(t->remote_appr); t->remote_appr = NULL; if (t->offer == 6) t->offer = 0; ev_publish(EV_CHANGED, t->id, NULL, NULL); }
    }
    cJSON_Delete(j);
    rc_free(c);
}

static void call_worker(void *arg)   /* a background thread: one request */
{
    RemoteCall *c = arg;
    c->reply = http_request(c->host, c->port, c->body ? "POST" : "GET", c->path, c->token, c->body, &c->status, c->err, sizeof c->err);
}
static void poll_worker(void *arg) { RemoteCall *c = arg; call_worker(c); if (!pl_post_main(poll_deliver, c)) rc_free(c); }

static void remote_tick(HWND h, UINT m, UINT_PTR id, DWORD tm)   /* every 2 seconds: each remote thread, once at a time */
{
    (void)h; (void)m; (void)id; (void)tm;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (!t->remote_id || t->remote_polling || t->archived) continue;
        char path[64];
        snprintf(path, sizeof path, "/api/thread?id=%d", t->remote_id);
        t->remote_polling = TRUE;
        pl_thread_start(poll_worker, rc_new(t, path, NULL));
    }
}
static void remote_timer_on(void) { SetTimer(g_hwnd, 0xC3E7, 2000, (TIMERPROC)remote_tick); }

/* ---- sending, stopping, approving ---- */

static void action_deliver(void *arg)   /* main thread: say so if it didn't go through */
{
    RemoteCall *c = arg;
    Thread *t = thread_by_id(c->tid);
    if (t && (!c->reply || c->status != 200)) {
        cJSON *j = c->reply ? cJSON_Parse(c->reply) : NULL;
        wchar_t w[200];
        utf8_to_wbuf(jstr(j, "error") ? jstr(j, "error") : c->err[0] ? c->err : "the server didn't answer", w, 200);
        _snwprintf(g_flash, 119, L"The c3code server: %ls", w);
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
        cJSON_Delete(j);
    }
    if (t) remote_tick(NULL, 0, 0, 0);   /* fresh state soon */
    rc_free(c);
}
static void action_worker(void *arg) { RemoteCall *c = arg; call_worker(c); if (!pl_post_main(action_deliver, c)) rc_free(c); }
static void remote_post(Thread *t, const char *path, cJSON *body)
{
    char *b = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    pl_thread_start(action_worker, rc_new(t, path, b));
    free(b);
}

static BOOL remote_send(Thread *t, const char *text)   /* send_text's hook (core/session.c) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", t->remote_id);
    cJSON_AddStringToObject(b, "text", text ? text : "");
    remote_post(t, "/api/send", b);
    t->session.busy = TRUE;
    ev_publish(EV_SENT, t->id, text, NULL);
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
    t->updated = now_unix();
    save_index();
    return TRUE;
}

static void remote_stop(Thread *t)   /* Stop's hook (ui/model_menus.c) */
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", t->remote_id);
    remote_post(t, "/api/stop", b);
}

static void remote_answer(Thread *t, int choice)
{
    if (!t || !t->remote_appr) return;
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", t->remote_id);
    cJSON_AddNumberToObject(b, "choice", choice);
    remote_post(t, "/api/approve", b);
    free(t->remote_appr);
    t->remote_appr = NULL;
    if (t->offer == 6) t->offer = 0;
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}
static BOOL cmd_rappr_when(Thread *t) { return t && t->remote_appr; }
static void cmd_rallow(Thread *t) { remote_answer(t, 0); }
static void cmd_ralways(Thread *t) { remote_answer(t, 1); }
static void cmd_rdeny(Thread *t) { remote_answer(t, 2); }
CMD(k_cmd_rallow, 1, L"Allow (the server's request)", L"the agent on the c3code server waits for this", NULL, NULL, NULL, cmd_rappr_when, cmd_rallow)
CMD(k_cmd_ralways, 2, L"Always allow (the server's request)", NULL, NULL, NULL, NULL, cmd_rappr_when, cmd_ralways)
CMD(k_cmd_rdeny, 3, L"Deny (the server's request)", NULL, NULL, NULL, NULL, cmd_rappr_when, cmd_rdeny)


/* ---- a new thread on a server ---- */


static void cmd_rnew_run(Thread *cur)
{
    wchar_t link[300] = L"", folder[MAX_PATH] = L"", agent[40] = L"claude";
    utf8_to_wbuf(g_last_server, link, 300);
    g_prompt_ok_label = L"Next";
    BOOL ok = prompt_text(L"The c3code server", L"The link c3code-server printed (http://host:8765/?t=...).", link, 300);
    if (ok) ok = prompt_text(L"The folder on that machine", L"Where the agent works, on the server (e.g. /home/you/project).", folder, MAX_PATH);
    if (ok) ok = prompt_text(L"Which agent", L"claude, codex, grok, opencode or cursor", agent, 40);
    g_prompt_ok_label = NULL;
    if (!ok) return;
    char *l8 = wide_to_utf8(link), *f8 = wide_to_utf8(folder), *a8 = wide_to_utf8(agent);
    char host[128], token[96], err[120];
    int port;
    if (!http_parse_url(l8, host, sizeof host, &port, token, sizeof token)) {
        MessageBoxW(g_hwnd, L"That isn't a c3code server link (it starts with http://).", APP_TITLE, MB_ICONWARNING | MB_OK);
        free(l8); free(f8); free(a8);
        return;
    }
    snprintf(g_last_server, sizeof g_last_server, "%s", l8);
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "folder", f8 ? f8 : "");
    cJSON_AddStringToObject(b, "agent", a8 && *a8 ? a8 : "claude");
    char *body = cJSON_PrintUnformatted(b);
    cJSON_Delete(b);
    int st = 0;
    char *reply = http_request(host, port, "POST", "/api/new", token, body, &st, err, sizeof err);   /* quick: wait for it */
    free(body);
    cJSON *j = reply ? cJSON_Parse(reply) : NULL;
    int rid = j ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(j, "id")) : 0;
    if (!reply || st != 200 || rid <= 0) {
        wchar_t m[400], *w = utf8_to_wide(jstr(j, "error") ? jstr(j, "error") : err[0] ? err : "it didn't answer");
        _snwprintf(m, 399, L"The c3code server couldn't start the thread: %ls", w ? w : L"");
        free(w);
        MessageBoxW(g_hwnd, m, APP_TITLE, MB_ICONWARNING | MB_OK);
    } else {
        int prov = PROV_CLAUDE;
        for (int p = 0; p < PROV_COUNT; p++) if (!_stricmp(a8, k_prov_names_a[p])) prov = p;
        Thread *t = thread_new(folder, cur ? cur->mode : 0, prov);
        if (t) {
            snprintf(t->remote_host, sizeof t->remote_host, "%s", host);
            snprintf(t->remote_token, sizeof t->remote_token, "%s", token);
            t->remote_port = port;
            t->remote_id = rid;
            char title[200];
            snprintf(title, sizeof title, "On %s: %s", host, f8 ? f8 : "");
            u8_set(t->title, sizeof t->title, title);
            t->has_messages = TRUE;
            save_index();
            thread_select(t);
            remote_timer_on();
            remote_tick(NULL, 0, 0, 0);
        }
    }
    cJSON_Delete(j);
    free(reply); free(l8); free(f8); free(a8);
}
CMD(k_cmd_rnew, 8, L"Run a new thread on a c3code server\x2026", L"the agent works on another machine (c3code-server); you follow and steer it from here", NULL, NULL, NULL, NULL, cmd_rnew_run)

static void remote_init(void)
{
    g_remote_send = remote_send;
    g_remote_stop = remote_stop;
}
__attribute__((constructor)) static void remote_ctor(void) { remote_init(); }

void remote_threads_start(void)   /* at start-up: poll the remote threads there are */
{
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->remote_id) { remote_timer_on(); return; }
}
