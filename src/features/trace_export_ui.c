/* c3code: features/trace_export_ui.c. Sending traces to the tools you use (roadmap 22a): Langfuse (its regions or your
 * own), LangSmith (its regions or your own, and a project), any OpenTelemetry collector, or off; for everything or for
 * a project. One menu (Settings > Trace export..., or the palette). Its keys are sealed for your Windows account, as
 * c3code's other secrets are. work/trace_export reads the trace files from where it last stopped, batches, retries and
 * says what happened; a background job does it every few seconds, so nothing waits for the network. */
#include "app/c3.h"
#include "work/trace_export.h"
#include "work/trace_local.h"

static TraceExportCfg g_txc;               /* where traces go */
static TraceExportState g_txs;             /* how sending goes (the job's; read here when it's done) */
static volatile LONG g_tx_busy;
static char g_tx_test_msg[600];            /* a test trace's answer, for the UI thread */
static volatile LONG g_tx_test_done;

static void tx_flash(const char *m) { wchar_t *w = utf8_to_wide(m); _snwprintf(g_flash, 119, L"%ls", w ? w : L""); g_flash[119] = 0; free(w); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); }
static void tx_dir(char *out, size_t cap)
{
    char *d = wide_to_utf8(g_data_dir);
    snprintf(out, cap, "%s\\traces", d ? d : ".");
    free(d);
}
static char *tx_unseal(void *ctx, const char *sealed) { (void)ctx; return pl_unprotect(sealed); }

/* ---- the job: a batch or a few, then done ---- */
typedef struct { TraceExportCfg cfg; TraceExportState st; } TxJob;
static void tx_worker(void *arg)
{
    TxJob *j = arg;
    char dir[MAX_PATH * 3];
    tx_dir(dir, sizeof dir);
    for (int i = 0; i < 20 && trace_export_step(dir, &j->cfg, tx_unseal, NULL, &j->st, pl_now_ms(), 2u << 20); i++) {}
    g_txs = j->st;
    free(j);
    InterlockedExchange(&g_tx_busy, 0);
}

typedef struct { TraceDest d; } TxTest;
static void tx_test_worker(void *arg)
{
    TxTest *x = arg;
    char *secret = x->d.sealed[0] ? pl_unprotect(x->d.sealed) : NULL;
    char host[64] = "";
    DWORD n = sizeof host - 1;
    if (!GetComputerNameA(host, &n)) snprintf(host, sizeof host, "%s", "localhost");
    trace_export_test(&x->d, secret, C3_VERSION, host, g_tx_test_msg, sizeof g_tx_test_msg);
    if (secret) { memset(secret, 0, strlen(secret)); free(secret); }
    memset(x, 0, sizeof *x);
    free(x);
    InterlockedExchange(&g_tx_test_done, 1);
}

typedef struct { const TraceLocalTool *t; char base[400]; char lead[700]; } TlCheck;
static void tl_check_worker(void *arg)   /* is it running? (said by the timer, below) */
{
    TlCheck *c = arg;
    char m[900];
    trace_local_check(c->t, c->base, m, sizeof m);
    snprintf(g_tx_test_msg, sizeof g_tx_test_msg, "%s%s", c->lead, m);
    free(c);
    InterlockedExchange(&g_tx_test_done, 1);
}
static void tl_check(const TraceLocalTool *t, const char *base, const char *lead)
{
    TlCheck *c = calloc(1, sizeof *c);
    c->t = t;
    snprintf(c->base, sizeof c->base, "%s", base ? base : "");
    snprintf(c->lead, sizeof c->lead, "%s", lead ? lead : "");
    tx_flash("Checking\xE2\x80\xA6");
    pl_thread_start(tl_check_worker, c);
}

static void CALLBACK tx_timer(HWND h, UINT m, UINT_PTR id, DWORD now)
{
    (void)h; (void)m; (void)id; (void)now;
    if (InterlockedCompareExchange(&g_tx_test_done, 0, 1)) {   /* the test trace's answer: said where you'll see it */
        tx_flash(g_tx_test_msg);
        if (g_cur) { log_c3(g_cur, "info", g_tx_test_msg); thread_render_all(g_cur); }
    }
    if (!trace_export_any(&g_txc) || g_tx_busy) return;
    if (pl_now_ms() < g_txs.next_ms) return;
    InterlockedExchange(&g_tx_busy, 1);
    TxJob *j = malloc(sizeof *j);
    j->cfg = g_txc;
    j->st = g_txs;
    pl_thread_start(tx_worker, j);
}
void trace_export_ui_start(void) { SetTimer(g_hwnd, 0xC3EA, getenv("C3CODE_TRACE_EXPORT_MS") ? (UINT)atoi(getenv("C3CODE_TRACE_EXPORT_MS")) : 3000, tx_timer); }

/* ---- setting it ---- */

static BOOL ask(const wchar_t *title, const wchar_t *hint, char *out, size_t cap, BOOL secret_ok)
{
    wchar_t w[700];
    utf8_to_wbuf(out, w, 700);
    g_prompt_ok_label = L"Next";
    g_prompt_secret = secret_ok;
    BOOL ok = prompt_text(title, hint, w, 700);
    g_prompt_secret = FALSE;
    g_prompt_ok_label = NULL;
    if (!ok) { SecureZeroMemory(w, sizeof w); return FALSE; }
    char *u = wide_to_utf8(w);
    snprintf(out, cap, "%s", u ? u : "");
    if (u) { memset(u, 0, strlen(u)); free(u); }
    SecureZeroMemory(w, sizeof w);
    size_t n = strlen(out);
    while (n && out[n - 1] == ' ') out[--n] = 0;
    return TRUE;
}

static BOOL tx_seal(TraceDest *d, char *plain)   /* the secret, sealed; plain wiped */
{
    char *s = plain[0] ? pl_protect(plain) : NULL;
    memset(plain, 0, strlen(plain));
    if (!s) { d->sealed[0] = 0; return FALSE; }
    snprintf(d->sealed, sizeof d->sealed, "%s", s);
    free(s);
    return TRUE;
}

static BOOL tx_fill(TraceDest *d, int kind, const char *region, const TraceDest *was)   /* what this destination needs, asked */
{
    memset(d, 0, sizeof *d);
    d->kind = kind;
    snprintf(d->region, sizeof d->region, "%s", region ? region : "");
    if (was && was->kind == kind) { snprintf(d->url, sizeof d->url, "%s", was->url); snprintf(d->public_key, sizeof d->public_key, "%s", was->public_key);
                                    snprintf(d->project, sizeof d->project, "%s", was->project); snprintf(d->headers, sizeof d->headers, "%s", was->headers); }
    char secret[700] = "";
    if (kind == TX_LANGFUSE) {
        if (!strcmp(region, "own") && !ask(L"Your Langfuse", L"Its address (http://localhost:3000, or https://langfuse.example.com):", d->url, sizeof d->url, FALSE)) return FALSE;
        if (!ask(L"Langfuse: public key", L"From the project's settings, API keys (pk-lf-...):", d->public_key, sizeof d->public_key, FALSE)) return FALSE;
        if (!ask(L"Langfuse: secret key", L"sk-lf-... It's stored sealed for your Windows account.", secret, sizeof secret, TRUE)) return FALSE;
    } else if (kind == TX_LANGSMITH) {
        if (!strcmp(region, "own") && !ask(L"Your LangSmith", L"Its address (https://langsmith.example.com):", d->url, sizeof d->url, FALSE)) return FALSE;
        if (!ask(L"LangSmith: API key", L"From Settings, API keys (lsv2_...). It's stored sealed for your Windows account.", secret, sizeof secret, TRUE)) return FALSE;
        if (!ask(L"LangSmith: project", L"The project traces go to (empty: LangSmith's default):", d->project, sizeof d->project, FALSE)) return FALSE;
    } else if (kind == TX_COLLECTOR) {
        if (!ask(L"OpenTelemetry collector", L"Its OTLP/HTTP address (http://localhost:4318; /v1/traces is added if it isn't there):", d->url, sizeof d->url, FALSE)) return FALSE;
        if (!ask(L"Collector: headers", L"Headers that aren't secret, Name: value, separated by ; (or nothing):", d->headers, sizeof d->headers, FALSE)) return FALSE;
        if (!ask(L"Collector: secret headers", L"Ones that are (Authorization: Bearer ...), separated by ; (or nothing). Stored sealed for your Windows account.", secret, sizeof secret, TRUE)) return FALSE;
        for (char *c = d->headers; *c; c++) if (*c == ';') *c = '\n';
        for (char *c = secret; *c; c++) if (*c == ';') *c = '\n';
    }
    size_t n = strlen(d->url);
    while (n && d->url[n - 1] == '/') d->url[--n] = 0;
    if (secret[0] && !tx_seal(d, secret)) { MessageBoxW(g_hwnd, L"The key couldn't be sealed for your account, so it wasn't kept.", APP_TITLE, MB_ICONWARNING); return FALSE; }
    char why[300];
    if (!trace_dest_valid(d, why, sizeof why)) { wchar_t *w = utf8_to_wide(why); MessageBoxW(g_hwnd, w, APP_TITLE, MB_ICONWARNING); free(w); return FALSE; }
    return TRUE;
}

static BOOL g_tx_quiet;   /* (the caller says where they go, its own way) */
static void tx_set(const char *folder, const TraceDest *d)   /* NULL folder: for everything; NULL d: the project back on that */
{
    int was = trace_export_any(&g_txc);
    if (folder) trace_dest_set_project(&g_txc, folder, d);
    else if (d) g_txc.all = *d;
    if (!was && trace_export_any(&g_txc)) { char dir[MAX_PATH * 3]; tx_dir(dir, sizeof dir); pl_make_dir(dir); trace_cursor_to_end(dir); }   /* from now on */
    memset(&g_txs, 0, sizeof g_txs);   /* (new keys, a new place: try at once) */
    save_index();
    char where[600], m[800];
    const TraceDest *now = folder ? trace_dest_for(&g_txc, folder) : &g_txc.all;
    trace_dest_describe(now, where, sizeof where);
    if (now->kind == TX_OFF) snprintf(m, sizeof m, "%s's traces aren't sent anywhere now.", folder ? "This project" : "Your");
    else snprintf(m, sizeof m, "%s traces go to %s from now on. Send a test trace to check.", folder ? "This project's" : "Your", where);
    if (g_tx_quiet) return;
    tx_flash(m);
    if (g_cur) { log_c3(g_cur, "info", m); thread_render_all(g_cur); }
}

static void tx_menu(const char *folder)   /* folder: this project's own setting; NULL: for everything */
{
    enum { M_OFF = 1, M_COLLECTOR, M_TEST, M_PROJECT, M_INHERIT, M_LF = 100, M_LS = 200 };
    const TraceDest *cur = folder ? trace_dest_own(&g_txc, folder) : &g_txc.all;
    const TraceDest *eff = folder ? trace_dest_for(&g_txc, folder) : &g_txc.all;
    HMENU m = CreatePopupMenu(), lf = CreatePopupMenu(), ls = CreatePopupMenu();
    wchar_t head[400], wd[300];
    char where[500];
    trace_dest_describe(eff, where, sizeof where);
    utf8_to_wbuf(where, wd, 300);
    if (folder) { wchar_t wf[260]; utf8_to_wbuf(folder, wf, 260); _snwprintf(head, 399, L"This project (%ls): %ls%ls", wf, wd, cur ? L"" : L", as for everything"); }
    else _snwprintf(head, 399, L"For everything: %ls", wd);
    head[399] = 0;
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, head);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    int k = cur ? cur->kind : -1;
    static const wchar_t *const lfr[] = { L"&EU", L"&US", L"&Japan", L"&HIPAA", L"Your &own\x2026" }, *const lsr[] = { L"&US", L"&EU", L"&APAC", L"A&WS US", L"Your &own\x2026" };
    const char *const *rg = trace_dest_regions(TX_LANGFUSE);
    for (int i = 0; rg[i]; i++) AppendMenuW(lf, MF_STRING | (k == TX_LANGFUSE && !strcmp(cur->region, rg[i]) ? MF_CHECKED : 0), M_LF + i, lfr[i]);
    rg = trace_dest_regions(TX_LANGSMITH);
    for (int i = 0; rg[i]; i++) AppendMenuW(ls, MF_STRING | (k == TX_LANGSMITH && !strcmp(cur->region, rg[i]) ? MF_CHECKED : 0), M_LS + i, lsr[i]);
    AppendMenuW(m, MF_POPUP | (k == TX_LANGFUSE ? MF_CHECKED : 0), (UINT_PTR)lf, L"Lang&fuse");
    AppendMenuW(m, MF_POPUP | (k == TX_LANGSMITH ? MF_CHECKED : 0), (UINT_PTR)ls, L"Lang&Smith");
    AppendMenuW(m, MF_STRING | (k == TX_COLLECTOR ? MF_CHECKED : 0), M_COLLECTOR, L"An OpenTelemetry &collector\x2026");
    AppendMenuW(m, MF_STRING | (k == TX_OFF ? MF_CHECKED : 0), M_OFF, folder ? L"&Off for this project" : L"&Off");
    if (folder && cur) AppendMenuW(m, MF_STRING, M_INHERIT, L"As for &everything");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (eff->kind == TX_OFF ? MF_GRAYED : 0), M_TEST, L"Send a &test trace");
    if (!folder && g_cur && g_cur->folder[0]) AppendMenuW(m, MF_STRING, M_PROJECT, L"For this &project only\x2026");
    if (g_txs.last[0]) {
        wchar_t wl[400];
        utf8_to_wbuf(g_txs.last, wl, 400);
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING | MF_GRAYED, 0, wl);
    }
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);   /* (opened from the palette, which has just closed: the menu needs the window in front) */
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);   /* (and its submenus) */
    TraceDest d;
    if (cmd == M_OFF) { memset(&d, 0, sizeof d); tx_set(folder, &d); }
    else if (cmd == M_INHERIT) tx_set(folder, NULL);
    else if (cmd == M_COLLECTOR) { if (tx_fill(&d, TX_COLLECTOR, "", cur)) tx_set(folder, &d); }
    else if (cmd >= M_LF && cmd < M_LF + 10) { if (tx_fill(&d, TX_LANGFUSE, trace_dest_regions(TX_LANGFUSE)[cmd - M_LF], cur)) tx_set(folder, &d); }
    else if (cmd >= M_LS && cmd < M_LS + 10) { if (tx_fill(&d, TX_LANGSMITH, trace_dest_regions(TX_LANGSMITH)[cmd - M_LS], cur)) tx_set(folder, &d); }
    else if (cmd == M_PROJECT) {
        wchar_t wf[MAX_PATH], top[MAX_PATH];
        utf8_to_wbuf(g_cur->folder, wf, MAX_PATH);
        char *f8 = git_toplevel_w(wf, top) ? wide_to_utf8(top) : xstrdup(g_cur->folder);   /* the repository, worktrees and all */
        if (f8) for (char *c = f8; *c; c++) if (*c == '/') *c = '\\';
        tx_menu(f8 ? f8 : g_cur->folder);
        free(f8);
    } else if (cmd == M_TEST) {
        TxTest *x = malloc(sizeof *x);
        x->d = *eff;
        tx_flash("Sending a test trace\xE2\x80\xA6");
        pl_thread_start(tx_test_worker, x);
    }
    memset(&d, 0, sizeof d);
}

/* ---- a tracing tool on your own machine (roadmap 24): what it takes, is it running, traces to it ---- */

static char g_tl_base[8][400];   /* the address you gave each ("": its default) */

static void tl_menu(void)
{
    HMENU m = CreatePopupMenu();
    int n = trace_local_count();
    for (int i = 0; i < n && i < 8; i++) {
        const TraceLocalTool *t = trace_local_at(i);
        HMENU sub = CreatePopupMenu();
        AppendMenuW(sub, MF_STRING, 100 * (i + 1) + 1, L"&What it takes\x2026");
        AppendMenuW(sub, MF_STRING, 100 * (i + 1) + 2, L"&Check it's running");
        AppendMenuW(sub, MF_STRING, 100 * (i + 1) + 3, L"&Use it for traces\x2026");
        wchar_t w[80];
        _snwprintf(w, 79, L"&%hs", t->name);
        w[79] = 0;
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sub, w);
    }
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    int i = cmd / 100 - 1, what = cmd % 100;
    const TraceLocalTool *t = trace_local_at(i);
    if (!t || i >= 8) return;
    if (what == 1) {   /* the guide: in the thread, where the commands can be copied */
        char *md = trace_local_guide(t);
        if (g_cur) { emit_c3(g_cur, c3_event("guide", md)); thread_render_all(g_cur); }
        else { wchar_t *w = utf8_to_wide(md); MessageBoxW(g_hwnd, w, APP_TITLE, MB_OK); free(w); }
        free(md);
    } else if (what == 2) tl_check(t, g_tl_base[i], NULL);
    else if (what == 3) {   /* where it is; its keys (Langfuse); then the export preset, for everything, and is it running */
        char base[400];
        snprintf(base, sizeof base, "%s", g_tl_base[i][0] ? g_tl_base[i] : t->base);
        char hint[300];
        snprintf(hint, sizeof hint, "Where %s answers (its default: %s):", t->name, t->base);
        wchar_t *wh = utf8_to_wide(hint), *wt = utf8_to_wide(t->name);
        BOOL ok = ask(wt, wh, base, sizeof base, FALSE);
        free(wh); free(wt);
        TraceDest d;
        if (!ok || !trace_local_preset(t, base, &d)) { if (ok) MessageBoxW(g_hwnd, L"That isn't an address (http://localhost:...).", APP_TITLE, MB_ICONWARNING); return; }
        snprintf(g_tl_base[i], sizeof g_tl_base[i], "%s", !strcmp(base, t->base) ? "" : base);
        if (t->kind == TX_LANGFUSE) {   /* the keys from its project's settings */
            char secret[700] = "";
            if (!ask(L"Langfuse: public key", L"From your Langfuse project's settings, API keys (pk-lf-...):", d.public_key, sizeof d.public_key, FALSE)) return;
            if (!ask(L"Langfuse: secret key", L"sk-lf-... It's stored sealed for your Windows account.", secret, sizeof secret, TRUE)) return;
            if (!tx_seal(&d, secret)) { MessageBoxW(g_hwnd, L"The key couldn't be sealed for your account, so it wasn't kept.", APP_TITLE, MB_ICONWARNING); return; }
        }
        char why[300];
        if (!trace_dest_valid(&d, why, sizeof why)) { wchar_t *w = utf8_to_wide(why); MessageBoxW(g_hwnd, w, APP_TITLE, MB_ICONWARNING); free(w); return; }
        g_tx_quiet = TRUE;
        tx_set(NULL, &d);
        g_tx_quiet = FALSE;
        char lead[200];
        snprintf(lead, sizeof lead, "Traces go to %s on this machine from now on. ", t->name);
        tl_check(t, base, lead);
        save_index();
        memset(&d, 0, sizeof d);
    }
}
static void cmd_tl_run(Thread *t) { (void)t; tl_menu(); }
CMD(k_cmd_tl, 93, L"Traces: run a tracing tool locally\x2026", L"Langfuse, Jaeger or Arize Phoenix on your own machine: what it takes, is it running, traces sent to it", NULL, NULL, NULL, NULL, cmd_tl_run)

static void mi_tx_run(const MenuCtx *c) { (void)c; tx_menu(NULL); }
MENU_ITEM(k_mi_tx, MENU_SETTINGS, 117, L"Trace export\x2026", NULL, NULL, NULL, NULL, mi_tx_run)
static void cmd_tx_run(Thread *t) { (void)t; tx_menu(NULL); }
CMD(k_cmd_tx, 90, L"Traces: send them to\x2026", L"Langfuse, LangSmith or any OpenTelemetry collector, for everything or a project", NULL, NULL, NULL, NULL, cmd_tx_run)

/* ---- kept with the settings: the keys only sealed ---- */

static void tx_save(cJSON *st) { cJSON_AddItemToObject(st, "trace_export", trace_export_to_json(&g_txc)); }
static int tx_sealed_ok(TraceDest *d)   /* a key that isn't sealed for this account isn't kept */
{
    if (!d->sealed[0]) return 1;
    char *p = pl_unprotect(d->sealed);
    if (p) { memset(p, 0, strlen(p)); free(p); return 1; }
    d->sealed[0] = 0;
    return 0;
}
static void tx_load(const cJSON *st)
{
    const cJSON *o = cJSON_GetObjectItemCaseSensitive(st, "trace_export");
    char *s = o ? cJSON_PrintUnformatted(o) : NULL, err[300];
    TraceExportCfg *c = calloc(1, sizeof *c);
    if (s && trace_export_parse(c, s, err, sizeof err)) {
        tx_sealed_ok(&c->all);
        for (int i = 0; i < c->nproj; i++) tx_sealed_ok(&c->proj[i].d);
        g_txc = *c;
    }
    free(c);
    free(s);
}
SETTINGS_HOOK(k_sh_trace_export, tx_save, tx_load)
