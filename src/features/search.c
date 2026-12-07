#include "app/c3.h"
#include "work/tool_detail.h"
#include "work/convo_search.h"

/* this file's own functions */
static void event_text(const cJSON *j, char **b, size_t *l, size_t *c);
static void search_result_deliver(void *x);
static void search_worker(void *arg);
static void search_result(SearchJob *job);

/* c3code: features/search.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- search inside conversations (background) ---------- */

#define WM_APP_SEARCH (WM_APP + 9)



/* The searchable text of one event (what you'd read in the transcript). */
static void event_text(const cJSON *j, char **b, size_t *l, size_t *c)
{
    const char *c3 = jstr(j, "c3"), *type = jstr(j, "type");
    if (c3) {
        if (!strcmp(c3, "user") || !strcmp(c3, "text") || !strcmp(c3, "reasoning") || !strcmp(c3, "shell")) {
            if (jstr(j, "cmd")) { buf_add(b, l, c, jstr(j, "cmd"), strlen(jstr(j, "cmd"))); buf_add(b, l, c, "\n", 1); }
            if (jstr(j, "text")) buf_add(b, l, c, jstr(j, "text"), strlen(jstr(j, "text")));
        } else if (!strcmp(c3, "tool")) {
            const char *keys[] = { "name", "detail", "body" };
            for (int i = 0; i < 3; i++) if (jstr(j, keys[i])) { buf_add(b, l, c, jstr(j, keys[i]), strlen(jstr(j, keys[i]))); buf_add(b, l, c, " ", 1); }
        }
    } else if (type && !strcmp(type, "assistant")) {
        const cJSON *blk;
        cJSON_ArrayForEach(blk, jpath(j, "message.content")) {
            const char *bt = jstr(blk, "type");
            if (!bt) continue;
            const char *v = !strcmp(bt, "text") ? jstr(blk, "text") : !strcmp(bt, "thinking") ? jstr(blk, "thinking") : NULL;
            if (v) { buf_add(b, l, c, v, strlen(v)); buf_add(b, l, c, "\n", 1); }
            if (!strcmp(bt, "tool_use")) {
                const char *keys[] = { "command", "file_path", "pattern", "description" };
                const cJSON *in = cJSON_GetObjectItemCaseSensitive(blk, "input");
                for (int i = 0; i < 4; i++) if (jstr(in, keys[i])) { buf_add(b, l, c, jstr(in, keys[i]), strlen(jstr(in, keys[i]))); buf_add(b, l, c, " ", 1); }
                char own[400];
                if (td_own(jstr(blk, "name"), in, own, sizeof own)) { buf_add(b, l, c, own, strlen(own)); buf_add(b, l, c, " ", 1); }   /* (a tool's own detail, roadmap 82) */
            }
        }
    }
}


static void search_result_deliver(void *x) { search_result((SearchJob *)x); }   /* on the main thread (platform/pl_post_main) */

static void search_worker(void *arg)   /* a background thread (platform/pl_thread_start) */
{
    SearchJob *job = arg;
    wchar_t q[128];
    wcscpy(q, job->query);
    CharLowerW(q);
    size_t ql = wcslen(q);
    BOOL ascii = TRUE;
    for (size_t i = 0; i < ql; i++) if (q[i] > 127) ascii = FALSE;
    char *qu = wide_to_utf8(job->query);   /* (the query as typed: convo_search folds the case) */
    char qa[128] = "";
    if (ascii) for (size_t i = 0; i <= ql; i++) qa[i] = (char)q[i];
    for (int it = 0; it < job->n; it++) {
        if (job->gen != g_search_gen) break;   /* superseded: stop early */
        SearchItem *si = &job->items[it];
        char *all = read_file(si->path, NULL);
        if (!all) continue;
        int idx = -1;
        for (char *p = all; *p; ) {
            char *nl = strchr(p, '\n');
            if (nl) *nl = 0;
            if (*p) {
                idx++;
                BOOL maybe = TRUE;
                if (ascii) {   /* cheap pre-check on the raw line */
                    char *lw = p;
                    maybe = FALSE;
                    for (char *r = lw; *r && !maybe; r++)
                        if (tolower((unsigned char)*r) == qa[0] && !_strnicmp(r, qa, ql)) maybe = TRUE;
                }
                if (maybe) {
                    cJSON *j = cJSON_Parse(p);
                    if (j) {
                        char *b = NULL;
                        size_t bl = 0, bc = 0;
                        event_text(j, &b, &bl, &bc);
                        if (b) {   /* (found as c3code-server finds it: work/convo_search, roadmap 124) */
                            size_t first = 0;
                            int h = qu ? convo_find(b, qu, &first) : 0;
                            if (h) {
                                if (!si->hits) {   /* snippet around the first hit */
                                    char sn[600];
                                    convo_snippet(b, first, sn, sizeof sn);
                                    wchar_t *ws = utf8_to_wide(sn);
                                    _snwprintf(si->snip, 159, L"%ls", ws ? ws : L"");
                                    si->snip[159] = 0;
                                    free(ws);
                                    si->event = idx;
                                }
                                si->hits += h;
                            }
                            free(b);
                        }
                        cJSON_Delete(j);
                    }
                }
            }
            if (!nl) break;
            p = nl + 1;
        }
        free(all);
    }
    free(qu);
    if (!pl_post_main(search_result_deliver, job)) { free(job->items); free(job); }
    return;
}

void search_start(void)
{
    g_search_gen++;
    if (wcslen(g_filter) < 3) { g_search_done = 0; InvalidateRect(g_sidebar, NULL, FALSE); return; }
    SearchJob *job = calloc(1, sizeof *job);
    job->gen = g_search_gen;
    wcsncpy(job->query, g_filter, 127);
    job->items = calloc(g_nthreads ? g_nthreads : 1, sizeof(SearchItem));
    for (int i = 0; i < g_nthreads; i++) {
        job->items[job->n].tid = g_threads[i]->id;
        if (g_threads[i]->log) fflush(g_threads[i]->log);
        thread_log_path(g_threads[i], job->items[job->n].path);
        job->n++;
    }
    pl_thread_start(search_worker, job);
}

static void search_result(SearchJob *job)
{
    if (job->gen == g_search_gen) {
        for (int i = 0; i < g_nthreads; i++) g_threads[i]->search_hits = 0;
        for (int i = 0; i < job->n; i++) {
            Thread *t = thread_by_id(job->items[i].tid);
            if (!t) continue;
            t->search_hits = job->items[i].hits;
            t->search_event = job->items[i].event;
            t->search_gen = job->gen;
            wcscpy(t->search_snip, job->items[i].snip);
        }
        g_search_done = job->gen;
        InvalidateRect(g_sidebar, NULL, FALSE);
    }
    free(job->items);
    free(job);
}

BOOL content_match(const Thread *t)
{
    return g_filter[0] && g_search_done == g_search_gen && t->search_gen == g_search_gen && t->search_hits > 0;
}

/* Open a thread found by content: scroll to the hit and highlight it with the find bar. */
void open_search_hit(Thread *t)
{
    thread_select(t);
    if (!t->view.edit || !g_find_edit) return;
    for (int i = 0; i < t->view.nspans; i++)
        if (t->view.spans[i].event >= t->search_event && t->view.spans[i].kind != SPAN_CODE && t->view.spans[i].kind != SPAN_LINK) {
            CHARRANGE cr = { t->view.spans[i].start, t->view.spans[i].start };
            SendMessageW(t->view.edit, EM_EXSETSEL, 0, (LPARAM)&cr);
            break;
        }
    SetWindowTextW(g_find_edit, g_filter);   /* EN_CHANGE searches from the top; then go from the hit */
    find_place();
    ShowWindow(g_findbar, SW_SHOW);
    for (int i = 0; i < t->view.nspans; i++)
        if (t->view.spans[i].event >= t->search_event && t->view.spans[i].kind != SPAN_CODE && t->view.spans[i].kind != SPAN_LINK) {
            CHARRANGE cr = { t->view.spans[i].start, t->view.spans[i].start };
            SendMessageW(t->view.edit, EM_EXSETSEL, 0, (LPARAM)&cr);
            break;
        }
    find_go(1, FALSE);
}
