/* c3code: features/preview.c. A preview server per thread: the project's dev command runs in the thread's folder
 * (its worktree, if it has one) with its own port in PORT, so racing agents' previews don't collide. Open it, or give the
 * agent its address to check its own work. It runs as a background process (features/processes.c). */
#include "app/c3.h"

static int port_free(int port)   /* nobody listens there, and no other preview has it */
{
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->preview_port == port) return 0;
    char err[80];
    PlSock *s = pl_tcp_listen(port, 0, err, sizeof err);
    if (!s) return 0;
    pl_sock_close(s);
    return 1;
}

static void open_preview(Thread *t)
{
    char url[64];
    snprintf(url, sizeof url, "http://localhost:%d", t->preview_port);
    pl_open(url);
}
static void chip_open(Thread *t) { if (t && t->preview_port) open_preview(t); }

static BOOL cmd_preview_when(Thread *t) { return t && projset_get(t, "dev_command"); }
static const wchar_t *cmd_preview_label(Thread *t)
{
    static wchar_t lab[100];
    if (t && t->preview_port) _snwprintf(lab, 99, L"Open the preview (http://localhost:%d)", t->preview_port);
    else wcscpy(lab, L"Start the preview for this thread");
    return lab;
}
static void cmd_preview_run(Thread *t)
{
    if (!t) return;
    if (t->preview_port) { open_preview(t); return; }
    int port = 0;
    for (int p = 3100; p < 3400 && !port; p++) if (port_free(p)) port = p;
    if (!port) { wcscpy(g_flash, L"No free port for a preview (3100-3399)"); g_flash_tick = GetTickCount(); return; }
    char cmd[700];
    snprintf(cmd, sizeof cmd, "set PORT=%d&& %s", port, projset_get(t, "dev_command"));
    proc_start(WT(t->folder), cmd);
    t->preview_port = port;
    char m[200];
    snprintf(m, sizeof m, "Preview starting at http://localhost:%d (the dev command gets PORT=%d; its output is in the processes panel).", port, port);
    log_c3(t, "info", m);
    offer_set(t, L"\x25B8  Open the preview", chip_open, NULL);
}
CMD(k_cmd_preview, 57, NULL, L"the project's dev command in this thread's folder, on its own port", NULL, cmd_preview_label, NULL, cmd_preview_when, cmd_preview_run)

static BOOL cmd_preview_url_when(Thread *t) { return t && t->preview_port; }
static void cmd_preview_url_run(Thread *t)
{
    if (!t || !t->preview_port) return;
    char m[200];
    snprintf(m, sizeof m, "The app is running at http://localhost:%d. Check your change there before you finish.", t->preview_port);
    composer_set(m);
}
CMD(k_cmd_preview_url, 58, L"Give the agent the preview's address", L"puts it in the message box, so the agent can check its own work", NULL, NULL, NULL, cmd_preview_url_when, cmd_preview_url_run)

static void cmd_preview_stop_run(Thread *t)
{
    if (!t || !t->preview_port) return;
    char want[40];
    snprintf(want, sizeof want, "set PORT=%d&& ", t->preview_port);
    for (int i = 0; i < MAX_PROCS; i++) if (g_procs[i].used && g_procs[i].running && !strncmp(g_procs[i].cmd, want, strlen(want))) proc_stop(&g_procs[i]);
    t->preview_port = 0;
    log_c3(t, "info", "Preview stopped.");
}
CMD(k_cmd_preview_stop, 59, L"Stop the preview", L"the dev command for this thread", NULL, NULL, NULL, cmd_preview_url_when, cmd_preview_stop_run)

static const char *dev_guess(const wchar_t *folder)   /* a likely dev command, from package.json's scripts */
{
    wchar_t p[MAX_PATH];
    _snwprintf(p, MAX_PATH - 1, L"%ls\\package.json", folder);
    p[MAX_PATH - 1] = 0;
    char *pj = read_file(p, NULL);
    const char *g = "";
    if (pj) { if (strstr(pj, "\"dev\"")) g = "npm run dev"; else if (strstr(pj, "\"start\"")) g = "npm start"; }
    free(pj);
    return g;
}
static void cmd_dev_set_run(Thread *t)
{
    if (!t) return;
    wchar_t cur[600] = L"";
    const char *have = projset_get(t, "dev_command");
    if (have) utf8_to_wbuf(have, cur, 600); else utf8_to_wbuf(dev_guess(WT(t->folder)), cur, 600);
    g_prompt_ok_label = L"Use it";
    BOOL ok = prompt_text(L"The dev command for this project", L"It starts a preview server; it gets its port in PORT (%PORT% in cmd). Empty: none.", cur, 600);
    g_prompt_ok_label = NULL;
    if (!ok) return;
    char *u = wide_to_utf8(cur);
    projset_set(t, "dev_command", u && *u ? u : NULL);
    free(u);
}
static const wchar_t *cmd_dev_set_label(Thread *t)
{
    static wchar_t lab[200];
    const char *c = t ? projset_get(t, "dev_command") : NULL;
    if (c) { wchar_t w[150]; utf8_to_wbuf(c, w, 150); _snwprintf(lab, 199, L"Dev command for previews: %ls\x2026", w); }
    else wcscpy(lab, L"Set the dev command for previews\x2026");
    return lab;
}
CMD(k_cmd_dev_set, 60, NULL, L"what starts this project's preview server (it gets a port in PORT)", NULL, cmd_dev_set_label, NULL, NULL, cmd_dev_set_run)

static void preview_on_closing(const Event *e, void *ctx) { (void)ctx; Thread *t = thread_by_id(e->thread); if (t && t->preview_port) cmd_preview_stop_run(t); }
__attribute__((constructor)) static void preview_listen(void) { ev_subscribe(EV_CLOSING, preview_on_closing, NULL); }
