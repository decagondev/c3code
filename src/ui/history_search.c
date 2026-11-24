#include "app/c3.h"

/* this file's own functions */
static int cmp_hist(const void *a, const void *b);
static void cmd_history_run(Thread *t);

/* c3code: ui/history_search.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- Ctrl+R: search everything you've sent, in every thread ---------- */


static int cmp_hist(const void *a, const void *b) { const HistHit *x = a, *y = b; return (y->ts > x->ts) - (y->ts < x->ts); }

void hist_build(void)
{
    for (int i = 0; i < g_nhist_all; i++) free(g_hist_all[i]);
    g_nhist_all = 0;
    g_pal_nall = 0;
    HistHit *all = NULL;
    int n = 0, cap = 0;
    for (int i = 0; i < g_nthreads; i++) {
        int nl = 0;
        char *storage = NULL, **v = log_lines(g_threads[i], &nl, &storage);
        for (int k = 0; k < nl; k++) {
            if (!line_is_user(v[k])) continue;
            cJSON *j = cJSON_Parse(v[k]);
            const char *tx = j ? jstr(j, "text") : NULL;
            if (tx && *tx) {
                if (n == cap) { cap = cap ? cap * 2 : 256; all = realloc(all, (size_t)cap * sizeof *all); }
                const cJSON *ts = cJSON_GetObjectItemCaseSensitive(j, "c3ts");
                all[n].ts = cJSON_IsNumber(ts) ? (long long)ts->valuedouble : g_threads[i]->updated - (nl - k);
                all[n].text = xstrdup(tx);
                all[n].tid = g_threads[i]->id;
                n++;
            }
            cJSON_Delete(j);
        }
        free(v);
        free(storage);
    }
    qsort(all, (size_t)n, sizeof *all, cmp_hist);
    for (int i = 0; i < n; i++) {
        BOOL dup = FALSE;   /* the same message sent again: once is enough */
        for (int k = 0; k < g_nhist_all && !dup; k++) if (!strcmp(g_hist_all[k], all[i].text)) dup = TRUE;
        if (!dup && g_nhist_all < 250) {
            g_hist_all[g_nhist_all] = all[i].text;
            all[i].text = NULL;
            Thread *t = thread_by_id(all[i].tid);
            char line[200], when[40] = "";
            first_line(g_hist_all[g_nhist_all], line, sizeof line, 150);
            if (all[i].ts > 0) fmt_ts(all[i].ts, when, sizeof when, FALSE);
            wchar_t lab[160], sub[160], *wl = utf8_to_wide(line), *ww = utf8_to_wide(when);
            _snwprintf(lab, 159, L"%ls", wl ? wl : L"");
            lab[159] = 0;
            _snwprintf(sub, 159, L"%ls%ls%ls", t ? WT(t->title) : L"", ww && *ww ? L"  \x00B7  " : L"", ww ? ww : L"");
            sub[159] = 0;
            free(wl);
            free(ww);
            pal_add(PA_PROMPT_TEXT, g_nhist_all, lab, sub, NULL);
            g_nhist_all++;
        }
        free(all[i].text);
    }
    free(all);
}

void history_open(void) { g_pal_mode = 1; pal_open(); }

/* ---- its commands in the palette (ui/commands.h) ---- */

static void cmd_history_run(Thread *t) { (void)t; history_open(); }
CMD(k_cmd_history, 8, L"Search your past messages\x2026", NULL, L"Ctrl+R", NULL, NULL, NULL, cmd_history_run)
