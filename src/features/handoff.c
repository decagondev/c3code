/* c3code: features/handoff.c. Handoff notes (roadmap 17): one action writes a handoff of this thread for a teammate (or
 * yourself next week). A hidden read-only helper reads the conversation and writes what was done, the decisions, the
 * open questions and the next steps; work/handoff_core adds the links (the thread, on the team server when it's shared
 * there, and its commits). It's saved in the data folder's handoffs, put on the clipboard, said in the thread with a
 * chip to open it, and, for a thread shared with the team, sent to the team server too. */
#include "app/c3.h"
#include "work/handoff_core.h"

typedef struct { int sc; char recipient[40]; } HoAsk;   /* a helper at work, and who its handoff is for */
static HoAsk g_ho_ask[8];

static void ho_fill(Handoff *h, const Thread *t, const char *recipient)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    char date[16], author[40] = "";
    snprintf(date, sizeof date, "%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
    wchar_t un[64];
    DWORD n = GetEnvironmentVariableW(L"USERNAME", un, 64);
    if (n && n < 64) { char *u = wide_to_utf8(un); snprintf(author, sizeof author, "%s", u ? u : ""); free(u); }
    handoff_init(h, t->title, author[0] ? author : "me", recipient, date, t->wt_main[0] ? t->wt_main : t->folder);
    char link[300] = "";
    if (t->pub_id) snprintf(link, sizeof link, "http://%s:%d/?t=%d", t->pub_host, t->pub_port, t->pub_id);   /* its copy on the team server */
    handoff_add_thread(h, t->id, t->title, t->wt_branch, link);
    handoff_commits(h, t->folder, t->wt_base, t->created);
}

static void ho_open(Thread *t)   /* the chip: the handoff, in the default editor */
{
    if (!t->offer_data) return;
    wchar_t *w = utf8_to_wide(t->offer_data);
    if (w && !getenv("C3CODE_NO_OPEN")) ShellExecuteW(g_hwnd, L"open", w, NULL, NULL, SW_SHOWNORMAL);
    free(w);
}

typedef struct { int tid; char host[128], token[96]; int port; char *body; int status; char err[120]; } HoSend;

static void ho_sent(void *arg)   /* main thread: what the team server said */
{
    HoSend *c = arg;
    Thread *t = thread_by_id(c->tid);
    if (t) log_c3(t, "info", c->status == 200 ? "The handoff is on the team server too (Handoffs, for the team)." : "The team server didn't take the handoff: it's only here.");
    if (t == g_cur) thread_render_all(t);
    free(c->body);
    free(c);
}

static void ho_send_worker(void *arg)
{
    HoSend *c = arg;
    free(http_request(c->host, c->port, "POST", "/api/handoffs/add", c->token, c->body, &c->status, c->err, sizeof c->err));
    if (!pl_post_main(ho_sent, c)) { free(c->body); free(c); }
}

static void ho_done(Thread *sc)   /* the helper's answer: the handoff, kept and said */
{
    Thread *t = thread_by_id(sc->scratch_for);
    char recipient[40] = "";
    for (int i = 0; i < 8; i++) if (g_ho_ask[i].sc == sc->id) { snprintf(recipient, sizeof recipient, "%s", g_ho_ask[i].recipient); g_ho_ask[i].sc = 0; }
    int n = 0;
    char *storage = NULL, **v = log_lines(sc, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    if (t) {
        Handoff h;
        ho_fill(&h, t, recipient);
        char *md = handoff_compose(&h, reply), name[200];
        handoff_file_name(&h, name, sizeof name);
        wchar_t dir[MAX_PATH], path[MAX_PATH], *wn = utf8_to_wide(name);
        _snwprintf(dir, MAX_PATH - 1, L"%ls\\handoffs", g_data_dir);
        dir[MAX_PATH - 1] = 0;
        CreateDirectoryW(dir, NULL);
        _snwprintf(path, MAX_PATH - 1, L"%ls\\%ls", dir, wn ? wn : L"handoff.md");
        path[MAX_PATH - 1] = 0;
        free(wn);
        char *p8 = wide_to_utf8(path), m[MAX_PATH * 3 + 200];
        int ok = p8 && pl_write_file(p8, md, strlen(md));
        if (ok) {
            clipboard_set_utf8(md);
            snprintf(m, sizeof m, "Handoff written%s%s: %s. It's on the clipboard too.", recipient[0] ? " for " : "", recipient, p8 ? p8 : "");
            log_c3(t, "info", m);
            offer_set(t, L"\x270E  Open the handoff", ho_open, xstrdup(p8 ? p8 : ""));
            if (t->pub_id) {   /* shared with the team: they get it too */
                HoSend *c = calloc(1, sizeof *c);
                c->tid = t->id;
                snprintf(c->host, sizeof c->host, "%s", t->pub_host);
                snprintf(c->token, sizeof c->token, "%s", t->pub_token);
                c->port = t->pub_port;
                cJSON *b = cJSON_CreateObject();
                cJSON_AddStringToObject(b, "title", h.title);
                cJSON_AddStringToObject(b, "for", recipient);
                cJSON_AddStringToObject(b, "markdown", md);
                cJSON_AddNumberToObject(b, "mirror", t->pub_id);
                c->body = cJSON_PrintUnformatted(b);
                cJSON_Delete(b);
                pl_thread_start(ho_send_worker, c);
            }
        } else log_c3(t, "error", "The handoff couldn't be saved in the data folder's handoffs.");
        free(p8);
        free(md);
        if (t != g_cur) t->unread = TRUE;
        else thread_render_all(t);
        invalidate_chrome();
    }
    free(reply);
    sc->scratch_for = -1;   /* still hidden while it's deleted */
    PostMessageW(g_hwnd, WM_APP + 22, (WPARAM)sc->id, 0);
}

static BOOL cmd_ho_when(Thread *t) { return t && t->has_messages && !t->scratch_for && !t->remote_id; }
static void cmd_ho_run(Thread *t)
{
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->scratch_for == t->id) { wcscpy(g_flash, L"A helper is already working for this thread: try again in a moment"); g_flash_tick = GetTickCount(); return; }
    wchar_t who[40] = L"";
    g_prompt_ok_label = L"Write it";
    BOOL ok = prompt_text(L"Write a handoff", L"Who's it for? A teammate's name, or leave it empty for whoever picks it up (you, next week).", who, 40);
    g_prompt_ok_label = NULL;
    if (!ok) return;
    char *rc = wide_to_utf8(who);
    Handoff h;
    ho_fill(&h, t, rc ? rc : "");
    char *md = thread_to_markdown(t), *pr = handoff_prompt(&h, md);
    free(md);
    Thread *sc = thread_new(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), t->provider == PROV_CLAUDE || t->provider == PROV_CODEX ? 2 : 0, t->provider);
    if (!sc) { free(pr); free(rc); return; }
    sc->scratch_for = t->id;
    sc->scratch_done = ho_done;
    strcpy(sc->model_sel, t->model_sel);
    for (int i = 0; i < 8; i++) if (!g_ho_ask[i].sc) { g_ho_ask[i].sc = sc->id; snprintf(g_ho_ask[i].recipient, sizeof g_ho_ask[i].recipient, "%s", rc ? rc : ""); break; }
    send_text(sc, pr, NULL, NULL);
    free(pr);
    free(rc);
    wcscpy(g_flash, L"Writing the handoff\x2026");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}
CMD(k_cmd_handoff, 76, L"Write a handoff\x2026", L"for a teammate (or you, next week): what was done, decisions, open questions, next steps, with links", NULL, NULL, NULL, cmd_ho_when, cmd_ho_run)

static void cmd_ho_folder_run(Thread *t)   /* where they're kept */
{
    (void)t;
    wchar_t dir[MAX_PATH];
    _snwprintf(dir, MAX_PATH - 1, L"%ls\\handoffs", g_data_dir);
    dir[MAX_PATH - 1] = 0;
    CreateDirectoryW(dir, NULL);
    if (!getenv("C3CODE_NO_OPEN")) ShellExecuteW(g_hwnd, L"open", dir, NULL, NULL, SW_SHOWNORMAL);
}
CMD(k_cmd_handoffs, 77, L"Open the handoffs folder", L"every handoff written here", NULL, NULL, NULL, NULL, cmd_ho_folder_run)
