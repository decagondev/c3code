/* c3code: features/publish.c. A thread shared with the team (roadmap 15b): it runs here, and a team server
 * (c3code-server) keeps a mirror of it. Every 2 seconds the desktop pushes its conversation (when it changed), whether
 * it's working and the approval it waits for, then pulls what the team did (work/mirror_core): their comments go into
 * the conversation, a message from someone with control is sent (or queued), stop stops, an approval's answer answers
 * it, and a take-over is said. All of it in the background, with core/http. */
#include "app/c3.h"
#include "work/mirror_core.h"

typedef struct { int tid; char host[128], token[96]; int port, id; char *push; int pushed_ok; char *pull; int status; char err[120]; } PubCall;

static unsigned fnv(const char *s) { unsigned h = 2166136261u; for (; s && *s; s++) h = (h ^ (unsigned char)*s) * 16777619u; return h; }

static void pub_deliver(void *arg)   /* main thread: what the team did, into this thread */
{
    PubCall *c = arg;
    Thread *t = thread_by_id(c->tid);
    if (t) t->pub_polling = FALSE;
    MirrorPull p;
    if (t && c->pull && c->status == 200 && mirror_pull_parse(c->pull, &p)) {
        for (int i = 0; i < p.nn; i++) {
            char *line = mirror_note_line(&p.n[i]);
            log_c3(t, "info", line);
            free(line);
            if (p.n[i].kind == MN_SEND) send_text(t, p.n[i].text, NULL, NULL);   /* queued if a turn is running */
            else if (p.n[i].kind == MN_STOP) interrupt_turn(t);
        }
        if (p.answer >= 0 && t->session.approval_id) {   /* answered on the team server */
            char m[120];
            snprintf(m, sizeof m, "%s answered on the team server.", p.answer_who[0] ? p.answer_who : "A teammate");
            log_c3(t, "info", m);
            approval_answer(t, p.answer);
        }
        if (p.took_who[0]) {
            char m[200];
            snprintf(m, sizeof m, "%s took this thread over on the team server: it goes on there (its thread %d). This copy stays yours.", p.took_who, p.took_thread);
            log_c3(t, "info", m);
            ev_publish(EV_ATTENTION, t->id, NULL, NULL);
        }
        if (t == g_cur && p.nn) thread_render_all(t);
    } else if (t && c->status == 404) {   /* gone from the server (removed, or the token was) */
        log_c3(t, "info", "The team server no longer has this thread's copy: it isn't shared any more.");
        t->pub_id = 0;
        save_index();
    }
    free(c->push);
    free(c->pull);
    free(c);
}

static void pub_worker(void *arg)   /* a background thread: push, then pull */
{
    PubCall *c = arg;
    char path[64];
    int st = 0;
    char *r = http_request(c->host, c->port, "POST", "/api/mirror/push", c->token, c->push, &st, c->err, sizeof c->err);
    free(r);
    snprintf(path, sizeof path, "/api/mirror/pull?id=%d", c->id);
    c->pull = st == 200 ? http_request(c->host, c->port, "GET", path, c->token, NULL, &c->status, c->err, sizeof c->err) : NULL;
    if (st != 200) c->status = st;
    if (!pl_post_main(pub_deliver, c)) { free(c->push); free(c->pull); free(c); }
}

static void pub_tick(HWND h, UINT m, UINT_PTR id, DWORD tm)   /* every 2 seconds: each shared thread, one call at a time */
{
    (void)h; (void)m; (void)id; (void)tm;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (!t->pub_id || t->pub_polling) continue;
        char *md = thread_to_markdown(t);
        unsigned mh = fnv(md), ah = t->session.approval_id ? fnv(t->session.approval_text ? t->session.approval_text : "?") : 0;
        cJSON *b = cJSON_CreateObject();
        cJSON_AddNumberToObject(b, "id", t->pub_id);
        if (mh != t->pub_md_hash) cJSON_AddStringToObject(b, "markdown", md ? md : "");   /* only when it changed */
        cJSON_AddBoolToObject(b, "busy", t->session.busy);
        if (t->session.approval_id) cJSON_AddStringToObject(b, "approval", t->session.approval_text ? t->session.approval_text : "The agent asks to go on.");
        free(md);
        t->pub_md_hash = mh;
        t->pub_ap_hash = ah;
        PubCall *c = calloc(1, sizeof *c);
        c->tid = t->id;
        snprintf(c->host, sizeof c->host, "%s", t->pub_host);
        snprintf(c->token, sizeof c->token, "%s", t->pub_token);
        c->port = t->pub_port;
        c->id = t->pub_id;
        c->push = cJSON_PrintUnformatted(b);
        cJSON_Delete(b);
        t->pub_polling = TRUE;
        pl_thread_start(pub_worker, c);
    }
}

static void pub_timer_on(void) { SetTimer(g_hwnd, 0xC3E8, 2000, (TIMERPROC)pub_tick); }

static BOOL cmd_pub_when(Thread *t) { return t && !t->remote_id && !t->pub_id && t->has_messages; }
static void cmd_pub_run(Thread *t)   /* the server, how it's shared; its mirror there */
{
    wchar_t link[300] = L"", level[40] = L"comment";
    utf8_to_wbuf(g_last_server, link, 300);
    g_prompt_ok_label = L"Next";
    BOOL ok = prompt_text(L"The team server", L"Your link to the team's c3code server (http://host:8765/?t=... : the token is yours).", link, 300);
    if (ok) ok = prompt_text(L"How the team can join in", L"watch, comment, approve (answer its approvals) or control (send and stop too)", level, 40);
    g_prompt_ok_label = NULL;
    if (!ok) return;
    char *l8 = wide_to_utf8(link), *lv8 = wide_to_utf8(level), host[128], token[96], err[120] = "";
    int port, st = 0;
    if (!http_parse_url(l8, host, sizeof host, &port, token, sizeof token)) {
        MessageBoxW(g_hwnd, L"That isn't a c3code server link (it starts with http://).", APP_TITLE, MB_ICONWARNING | MB_OK);
        free(l8); free(lv8);
        return;
    }
    snprintf(g_last_server, sizeof g_last_server, "%s", l8);
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "title", t->title);
    cJSON_AddStringToObject(b, "folder", t->folder);
    cJSON_AddStringToObject(b, "agent", k_prov_names_a[t->provider]);
    char *body = cJSON_PrintUnformatted(b);
    cJSON_Delete(b);
    char *reply = http_request(host, port, "POST", "/api/mirror/new", token, body, &st, err, sizeof err);   /* quick: wait for it */
    free(body);
    cJSON *j = reply ? cJSON_Parse(reply) : NULL;
    int id = st == 200 && j ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(j, "id")) : 0;
    if (id > 0) {   /* how it's shared */
        cJSON *sb = cJSON_CreateObject();
        cJSON_AddNumberToObject(sb, "id", id);
        cJSON_AddStringToObject(sb, "level", lv8 && *lv8 ? lv8 : "comment");
        char *sbody = cJSON_PrintUnformatted(sb), e2[120];
        cJSON_Delete(sb);
        int s2 = 0;
        char *r2 = http_request(host, port, "POST", "/api/share", token, sbody, &s2, e2, sizeof e2);
        if (s2 != 200) {
            cJSON *ej = r2 ? cJSON_Parse(r2) : NULL;
            snprintf(err, sizeof err, "%.110s", jstr(ej, "error") ? jstr(ej, "error") : e2);
            cJSON_Delete(ej);
            id = -1;
        }
        free(r2);
        free(sbody);
    }
    if (id <= 0) {
        wchar_t m[400], *w = utf8_to_wide(jstr(j, "error") ? jstr(j, "error") : err[0] ? err : "it didn't answer");
        _snwprintf(m, 399, L"The team server couldn't take the thread: %ls", w ? w : L"");
        free(w);
        MessageBoxW(g_hwnd, m, APP_TITLE, MB_ICONWARNING | MB_OK);
    } else {
        snprintf(t->pub_host, sizeof t->pub_host, "%s", host);
        snprintf(t->pub_token, sizeof t->pub_token, "%s", token);
        t->pub_port = port;
        t->pub_id = id;
        t->pub_md_hash = 0;
        save_index();
        char m[260];
        snprintf(m, sizeof m, "Shared with the team on %s (%s). It runs here; they follow it there, and what they do comes back here.", host, lv8 && *lv8 ? lv8 : "comment");
        log_c3(t, "info", m);
        pub_timer_on();
        pub_tick(NULL, 0, 0, 0);
    }
    cJSON_Delete(j);
    free(reply); free(l8); free(lv8);
}
CMD(k_cmd_pub, 9, L"Share this thread with the team\x2026", L"a team server keeps a live copy: they watch, comment, answer, take over", NULL, NULL, NULL, cmd_pub_when, cmd_pub_run)

static BOOL cmd_unpub_when(Thread *t) { return t && t->pub_id; }
static void cmd_unpub_run(Thread *t)   /* private again on the server; this desktop stops sending */
{
    char body[80], err[120];
    snprintf(body, sizeof body, "{\"id\":%d,\"level\":\"private\"}", t->pub_id);
    int st = 0;
    free(http_request(t->pub_host, t->pub_port, "POST", "/api/share", t->pub_token, body, &st, err, sizeof err));
    t->pub_id = 0;
    save_index();
    log_c3(t, "info", st == 200 ? "Not shared any more: the team server's copy is private again (yours), and nothing more is sent."
                                : "Not shared any more from here (the team server didn't answer: its copy stays as it was).");
}
CMD(k_cmd_unpub, 10, L"Stop sharing this thread with the team", NULL, NULL, NULL, NULL, cmd_unpub_when, cmd_unpub_run)

void publish_start(void)   /* at start-up: the shared threads go on being sent */
{
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->pub_id) { pub_timer_on(); return; }
}
