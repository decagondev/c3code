#include "app/c3.h"

/* this file's own functions */
static BOOL cmd_insights_when(Thread *t);
static void cmd_insights_run(Thread *t);

/* c3code: features/insights.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- cost and cache insights ---------- */

void budget_check(Thread *t)   /* after a turn: today's spend for the project, against its budget */
{
    double spent = t->cost_total - t->cost_at_turn;
    if (spent <= 0) return;
    char key[MAX_PATH * 3], day[16];
    allow_key(t, key, sizeof key);
    time_t now = time(NULL);
    strftime(day, sizeof day, "%Y-%m-%d", localtime(&now));
    if (!g_spend) g_spend = cJSON_CreateObject();
    cJSON *o = cJSON_GetObjectItemCaseSensitive(g_spend, key);
    if (!o || !jstr(o, "day") || strcmp(jstr(o, "day"), day)) {   /* a new day */
        cJSON_DeleteItemFromObject(g_spend, key);
        o = cJSON_AddObjectToObject(g_spend, key);
        cJSON_AddStringToObject(o, "day", day);
        cJSON_AddNumberToObject(o, "usd", 0);
    }
    cJSON *usd = cJSON_GetObjectItemCaseSensitive(o, "usd");
    double total = (cJSON_IsNumber(usd) ? usd->valuedouble : 0) + spent;
    cJSON_SetNumberValue(usd, total);
    const char *b = projset_get(t, "budget");
    double budget = b ? atof(b) : 0;
    if (budget > 0 && total >= budget && !cJSON_GetObjectItemCaseSensitive(o, "warned")) {
        cJSON_AddNumberToObject(o, "warned", 1);
        char line[300];
        snprintf(line, sizeof line, "This project has spent $%.2f today, over its daily budget of $%.2f (Project settings). Nothing is stopped: "
                 "this is a heads-up.", total, budget);
        log_c3(t, "error", line);
        set_notice(t, L"over budget");
        desktop_notify(t, L"is over the project's daily budget", line);
    }
    save_index();
}

/* Every turn's tokens, cache use and cost, from the thread's log. */
void insights_show(Thread *t)
{
    if (!t) return;
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    typedef struct { long long ts; double in, cached, cw, out, cost; char model[64]; } TurnU;
    TurnU *tu = calloc((size_t)(n ? n : 1), sizeof *tu);
    int nt = 0;
    for (int i = 0; i < n; i++) {
        BOOL cres = strstr(v[i], "\"type\":\"result\"") != NULL, cdone = strstr(v[i], "\"c3\":\"done\"") != NULL;
        if (!cres && !cdone) continue;
        cJSON *j = cJSON_Parse(v[i]);
        if (!j) continue;
        TurnU *u = &tu[nt];
        const cJSON *ts = cJSON_GetObjectItemCaseSensitive(j, "c3ts");
        u->ts = cJSON_IsNumber(ts) ? (long long)ts->valuedouble : 0;
        if (cres) {   /* Claude: the turn's usage and cost */
            const cJSON *us = cJSON_GetObjectItemCaseSensitive(j, "usage");
            const cJSON *a = cJSON_GetObjectItemCaseSensitive(us, "input_tokens"), *b = cJSON_GetObjectItemCaseSensitive(us, "cache_read_input_tokens"),
                        *c = cJSON_GetObjectItemCaseSensitive(us, "cache_creation_input_tokens"), *d = cJSON_GetObjectItemCaseSensitive(us, "output_tokens"),
                        *co = cJSON_GetObjectItemCaseSensitive(j, "total_cost_usd");
            u->in = cJSON_IsNumber(a) ? a->valuedouble : 0;
            u->cached = cJSON_IsNumber(b) ? b->valuedouble : 0;
            u->cw = cJSON_IsNumber(c) ? c->valuedouble : 0;
            u->out = cJSON_IsNumber(d) ? d->valuedouble : 0;
            u->cost = cJSON_IsNumber(co) ? co->valuedouble : 0;
            const cJSON *mu = cJSON_GetObjectItemCaseSensitive(j, "modelUsage");
            if (mu && mu->child && mu->child->string) snprintf(u->model, sizeof u->model, "%s", mu->child->string);
        } else {   /* Codex / ACP: what c3code recorded */
            const cJSON *a = cJSON_GetObjectItemCaseSensitive(j, "in"), *b = cJSON_GetObjectItemCaseSensitive(j, "cached"),
                        *c = cJSON_GetObjectItemCaseSensitive(j, "cache_write"), *d = cJSON_GetObjectItemCaseSensitive(j, "out"),
                        *co = cJSON_GetObjectItemCaseSensitive(j, "cost"), *tk = cJSON_GetObjectItemCaseSensitive(j, "tokens");
            u->in = cJSON_IsNumber(a) ? a->valuedouble : cJSON_IsNumber(tk) ? tk->valuedouble : 0;
            u->cached = cJSON_IsNumber(b) ? b->valuedouble : -1;   /* -1: not reported */
            u->cw = cJSON_IsNumber(c) ? c->valuedouble : 0;
            u->out = cJSON_IsNumber(d) ? d->valuedouble : 0;
            u->cost = cJSON_IsNumber(co) ? co->valuedouble : 0;
            if (jstr(j, "model")) snprintf(u->model, sizeof u->model, "%s", jstr(j, "model"));
        }
        cJSON_Delete(j);
        nt++;
    }
    free(v);
    free(storage);
    char *md = NULL;
    size_t l = 0, c = 0;
    char line[600];
    char *title = xstrdup(t->title);
    snprintf(line, sizeof line, "# Cost and cache: %s\n\n", title ? title : "");
    free(title);
    md_add(&md, &l, &c, line);
    TurnUsage *tus = calloc((size_t)(nt ? nt : 1), sizeof *tus);
    int *hots = calloc((size_t)(nt ? nt : 1), sizeof *hots);
    for (int i = 0; i < nt; i++) tus[i] = (TurnUsage){ tu[i].in, tu[i].cached, tu[i].cw, tu[i].out, tu[i].cost };
    UsageSummary us;
    usage_summarise(tus, nt, &us, hots);   /* work/insights_calc */
    double tin = us.input, tc = us.cached, tout = us.output, tcost = us.cost;
    BOOL cache_known = us.cache_known;
    if (!nt) md_add(&md, &l, &c, "No finished turns yet.\n");
    else {
        double read_total = us.read_total;
        if (cache_known && read_total > 0)
            snprintf(line, sizeof line, "**%d turns**  \xC2\xB7  $%.3f  \xC2\xB7  %.0fk tokens read, **%.0f%% from the cache**  \xC2\xB7  %.0fk written\n\n",
                     nt, tcost, read_total / 1000, 100.0 * tc / read_total, tout / 1000);
        else
            snprintf(line, sizeof line, "**%d turns**  \xC2\xB7  $%.3f  \xC2\xB7  %.0fk tokens  \xC2\xB7  this agent doesn't report cache use\n\n", nt, tcost, (tin + tout) / 1000);
        md_add(&md, &l, &c, line);
        md_add(&md, &l, &c, "| # | When | Model | Input | From cache | Cache write | Output | Cost |\n|---|---|---|---|---|---|---|---|\n");
        int flagged = 0;
        for (int i = 0; i < nt; i++) {
            char when[40] = "";
            if (tu[i].ts) fmt_ts(tu[i].ts, when, sizeof when, FALSE);
            BOOL hot = hots[i];   /* more than twice the median, over a cent */
            if (hot) flagged++;
            char cached[32];
            if (tu[i].cached < 0) snprintf(cached, sizeof cached, "?"); else snprintf(cached, sizeof cached, "%.1fk", tu[i].cached / 1000);
            snprintf(line, sizeof line, "| %d | %s | %s | %.1fk | %s | %.1fk | %.1fk | %s$%.3f%s |\n", i + 1, when, tu[i].model[0] ? tu[i].model : "",
                     tu[i].in / 1000, cached, tu[i].cw / 1000, tu[i].out / 1000, hot ? "**" : "", tu[i].cost, hot ? "** \xE2\x9A\xA0" : "");
            md_add(&md, &l, &c, line);
        }
        md_add(&md, &l, &c, "\n");
        if (flagged) { snprintf(line, sizeof line, "%d turn%s cost more than twice the usual (\xE2\x9A\xA0). Big file reads, long tool output or a cold cache are the usual causes.\n\n", flagged, flagged == 1 ? "" : "s"); md_add(&md, &l, &c, line); }
        if (cache_known && read_total > 50000 && tc / read_total < 0.5)
            md_add(&md, &l, &c, "Less than half of the input came from the cache. Pauses of more than about five minutes between turns let it expire; "
                                "keeping related work in one sitting (or compacting before a long break) helps.\n\n");
        if (t->ctx_window > 0 && t->ctx_used / t->ctx_window > 0.6)
            md_add(&md, &l, &c, "The context is over 60% full: every turn re-sends it, so compacting now makes the remaining turns cheaper.\n\n");
    }
    free(tu);
    free(tus);
    free(hots);
    report_show(L"Cost and cache \x2014 c3code", md);
    free(md);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static BOOL cmd_insights_when(Thread *t) { return !!(t); }
static void cmd_insights_run(Thread *t) { (void)t; if (t) insights_show(t); }
CMD(k_cmd_insights, 46, L"Cost and cache for this thread", L"every turn's tokens, cache use and cost", NULL, NULL, NULL, cmd_insights_when, cmd_insights_run)

void report_show(const wchar_t *title, const char *md)   /* a Markdown report in its own window (insights, the doctor) */
{
    if (!g_digwin) {   /* the same kind of window as the digest */
        WNDCLASSEXW wc = { 0 };
        if (!GetClassInfoExW(GetModuleHandleW(NULL), L"C3Report", &wc)) {
            memset(&wc, 0, sizeof wc);
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = report_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.lpszClassName = L"C3Report";
            RegisterClassExW(&wc);
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_digwin = CreateWindowExW(0, L"C3Report", L"c3code", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(140), pr.top + S(70), S(900), S(600), g_hwnd,
                                   NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_digwin);
        g_digedit = CreateWindowExW(0, MSFTEDIT_CLASS, NULL, WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | ES_NOOLEDRAGDROP,
                                    0, 0, 10, 10, g_digwin, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_digedit, EM_SETBKGNDCOLOR, 0, C_BG);
        SendMessageW(g_digedit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(10), S(20)));
        dark_control(g_digedit);
        SetWindowSubclass(g_digedit, diffedit_proc, 1, 0);
        RECT rc;
        GetClientRect(g_digwin, &rc);
        MoveWindow(g_digedit, S(12), S(8), rc.right - S(16), rc.bottom - S(12), FALSE);
    }
    SetWindowTextW(g_digwin, title);
    HWND keep = g_output;
    g_output = g_digedit;
    out_begin();
    SetWindowTextW(g_digedit, L"");
    SendMessageW(g_digedit, EM_SETZOOM, g_zoom, 100);
    render_markdown(md, 0);
    g_out_at_bottom = FALSE;
    g_out_sel.cpMin = g_out_sel.cpMax = 0;
    out_end();
    SendMessageW(g_digedit, WM_VSCROLL, SB_TOP, 0);
    g_output = keep;
    ShowWindow(g_digwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_digwin);
}
