/* c3code: features/memory.c. Project memory: when you start a thread, c3code looks through the project's earlier
 * threads (archived ones too) for related work; if one fits, a chip gives the agent what that thread was asked and
 * what it concluded. Ctrl+K > Search this project's past threads does the same for any question. The ranking is
 * work/memory_rank. */
#include "app/c3.h"

#define MEM_MAX 200
typedef struct { int tid; wchar_t log[MAX_PATH]; char title[200]; double score; } MemDoc;
typedef struct { int tid; char *query; int n; MemDoc d[MEM_MAX]; BOOL search; } MemJob;

static void add_text(char **b, size_t *len, size_t *cap, const char *s, size_t max)
{
    size_t n = strlen(s);
    if (n > max) n = max;
    if (*len + n + 2 > *cap) { *cap = (*len + n + 2) * 2; *b = realloc(*b, *cap); }
    memcpy(*b + *len, s, n);
    *len += n;
    (*b)[(*len)++] = '\n';
    (*b)[*len] = 0;
}

/* a thread's conversation from its log: your messages; the agents' answers (Claude, Codex, ACP) */
static char *log_conversation(const wchar_t *path, char **last_reply, char **asks)
{
    char *raw = read_file(path, NULL);
    size_t len = 0, cap = 4096, alen = 0, acap = 1024;
    char *b = malloc(cap), *ab = malloc(acap);
    b[0] = ab[0] = 0;
    int nasks = 0;
    char *last = NULL;
    for (char *l = raw ? strtok(raw, "\n") : NULL; l; l = strtok(NULL, "\n")) {
        cJSON *j = cJSON_Parse(l);
        if (!j) continue;
        const char *c3 = jstr(j, "c3"), *type = jstr(j, "type");
        if (c3 && !strcmp(c3, "user") && jstr(j, "text")) {
            add_text(&b, &len, &cap, jstr(j, "text"), 2000);
            if (nasks++ < 5) { char one[160]; snprintf(one, sizeof one, "- %.140s", jstr(j, "text")); for (char *c = one; *c; c++) if (*c == '\n') *c = ' '; add_text(&ab, &alen, &acap, one, 160); }
        } else if (type && !strcmp(type, "assistant")) {   /* Claude */
            const cJSON *part, *content = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "message"), "content");
            cJSON_ArrayForEach(part, content) if (jstr(part, "type") && !strcmp(jstr(part, "type"), "text") && jstr(part, "text")) {
                add_text(&b, &len, &cap, jstr(part, "text"), 4000);
                free(last); last = xstrdup(jstr(part, "text"));
            }
        } else {
            const cJSON *item = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "params"), "item");   /* Codex */
            const cJSON *upd = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "params"), "update");  /* ACP */
            if (jstr(item, "type") && !strcmp(jstr(item, "type"), "agentMessage") && jstr(item, "text")) {
                add_text(&b, &len, &cap, jstr(item, "text"), 4000);
                free(last); last = xstrdup(jstr(item, "text"));
            } else if (jstr(upd, "sessionUpdate") && !strcmp(jstr(upd, "sessionUpdate"), "agent_message_chunk")) {
                const char *tx = jstr(cJSON_GetObjectItemCaseSensitive(upd, "content"), "text");
                if (tx) add_text(&b, &len, &cap, tx, 2000);
            }
        }
        cJSON_Delete(j);
        if (len > (64u << 10)) break;
    }
    free(raw);
    if (last_reply) *last_reply = last; else free(last);
    if (asks) *asks = ab; else free(ab);
    return b;
}

static char *digest_of(MemDoc *d)   /* what to hand the agent: what was asked there, and its last answer */
{
    char *last = NULL, *asks = NULL, *conv = log_conversation(d->log, &last, &asks);
    free(conv);
    char *m = mem_digest(d->title, asks, last);   /* work/memory_rank's words */
    free(last);
    free(asks);
    return m;
}

static void related_send(Thread *t)
{
    if (!t->offer_data) return;
    if (t->session.busy) { composer_set(t->offer_data); wcscpy(g_flash, L"The earlier thread's notes are in the message box: send them when the turn ends"); g_flash_tick = GetTickCount(); }
    else send_text(t, t->offer_data, NULL, NULL);
}

static void mem_deliver(void *arg)   /* main thread */
{
    MemJob *j = arg;
    Thread *t = thread_by_id(j->tid);
    double sc[MEM_MAX];
    int top[5], ntop;
    for (int i = 0; i < j->n; i++) sc[i] = j->d[i].score;
    ntop = mem_top(sc, j->n, top, 5);   /* work/memory_rank: the best, best first */
    int best = ntop ? top[0] : -1;
    if (t && !j->search && best >= 0 && j->d[best].score >= MEM_SUGGEST_MIN) {   /* offered now, or when the turn ends (its end resets the chip) */
        _snwprintf(t->mem_label, 199, L"\x25B8  Related earlier thread: \x201C%.50hs\x201D (give the agent what it found)", j->d[best].title);
        free(t->mem_digest);
        t->mem_digest = digest_of(&j->d[best]);
        if (!t->session.busy && !t->offer) { offer_set(t, t->mem_label, related_send, t->mem_digest); t->mem_digest = NULL; invalidate_chrome(); }
    } else if (t && j->search) {
        const char *titles[MEM_MAX];
        for (int i = 0; i < j->n; i++) titles[i] = j->d[i].title;
        char *m = mem_list(j->query, titles, top, ntop);   /* the 5 best, best first */
        if (ntop) offer_set(t, L"\x25B8  Give the agent what the best match found", related_send, digest_of(&j->d[top[0]]));
        log_c3(t, "info", m ? m : "No earlier thread in this project matches that.");
        free(m);
        invalidate_chrome();
    }
    free(j->query);
    free(j);
}

static void mem_worker(void *arg)
{
    MemJob *j = arg;
    for (int i = 0; i < j->n; i++) {
        char *conv = log_conversation(j->d[i].log, NULL, NULL);
        j->d[i].score = mem_score(j->query, conv);
        free(conv);
    }
    if (!pl_post_main(mem_deliver, j)) { free(j->query); free(j); }
}

static BOOL same_project(const Thread *a, const Thread *b)
{
    const char *fa = a->wt_main[0] ? a->wt_main : a->folder, *fb = b->wt_main[0] ? b->wt_main : b->folder;
    return !_stricmp(fa, fb);
}

static void mem_start(Thread *t, const char *query, BOOL search)
{
    MemJob *j = calloc(1, sizeof *j);
    j->tid = t->id;
    j->query = xstrdup(query);
    j->search = search;
    for (int i = 0; i < g_nthreads && j->n < MEM_MAX; i++) {
        Thread *o = g_threads[i];
        if (o == t || o->scratch_for || o->remote_id || !same_project(o, t)) continue;
        j->d[j->n].tid = o->id;
        thread_log_path(o, j->d[j->n].log);
        u8_set(j->d[j->n].title, sizeof j->d[j->n].title, o->title);
        j->n++;
    }
    if (!j->n) { free(j->query); free(j); if (search) log_c3(t, "info", "This project has no earlier threads to search."); return; }
    pl_thread_start(mem_worker, j);
}

static void mem_on_sent(const Event *e, void *ctx)   /* a thread's first message: anything related from before? */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (t && e->data && e->text && *e->text && !t->scratch_for && !t->loop_id && !t->remote_id && !t->race_id && !t->plain_trial && g_memory_suggest) mem_start(t, e->text, FALSE);
}
static void mem_on_turn_done(const Event *e, void *ctx)   /* the first turn ended: now the suggestion */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t || !t->mem_digest) return;
    if (!t->offer) { offer_set(t, t->mem_label, related_send, t->mem_digest); t->mem_digest = NULL; invalidate_chrome(); }
    else { free(t->mem_digest); t->mem_digest = NULL; }   /* something more pressing has the chip (Retry...) */
}
__attribute__((constructor)) static void mem_listen(void) { ev_subscribe(EV_SENT, mem_on_sent, NULL); ev_subscribe(EV_TURN_DONE, mem_on_turn_done, NULL); }

static void cmd_mem_search_run(Thread *t)
{
    if (!t) return;
    wchar_t q[300] = L"";
    g_prompt_ok_label = L"Search";
    BOOL ok = prompt_text(L"Search this project's past threads", L"What are you looking for? (the threads' messages and answers are searched)", q, 300);
    g_prompt_ok_label = NULL;
    if (!ok || !q[0]) return;
    char *u = wide_to_utf8(q);
    mem_start(t, u, TRUE);
    free(u);
}
CMD(k_cmd_mem_search, 61, L"Search this project's past threads\x2026", L"earlier work on the same thing; give the agent what it found", NULL, NULL, NULL, NULL, cmd_mem_search_run)

static BOOL mi_mem_checked(const MenuCtx *c) { (void)c; return g_memory_suggest; }
static void mi_mem_run(const MenuCtx *c) { (void)c; g_memory_suggest = !g_memory_suggest; save_index(); }
MENU_ITEM(k_mi_mem, MENU_SETTINGS, 48, L"Suggest related earlier threads", NULL, NULL, NULL, mi_mem_checked, mi_mem_run)
