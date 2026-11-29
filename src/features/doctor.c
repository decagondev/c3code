/* c3code: features/doctor.c. The agent doctor: is each agent installed, which version, does it answer (a real protocol
 * handshake through the shared cores), are you signed in; and git, gh, the data folder. Nothing that costs tokens.
 * The report is shown and saved as doctor.md in the data folder. */
#include "app/c3.h"
#include "work/win_sandbox.h"

typedef struct { PlSem *sem; char *line; int want; volatile int done; } Probe;

static void probe_line(void *ctx, const char *line)   /* the reader thread: the first reply to the request we wait for */
{
    Probe *p = ctx;
    if (p->done || !p->want) return;
    char key[24];
    snprintf(key, sizeof key, "\"id\":%d", p->want);
    if (!strstr(line, key)) return;
    p->line = xstrdup(line);
    p->done = 1;
    pl_sem_post(p->sem);
}
static void probe_end(void *ctx) { Probe *p = ctx; if (!p->done) { p->done = 1; pl_sem_post(p->sem); } }

static char *probe_ask(PlProc *proc, Probe *p, char *msg, int want, unsigned ms)   /* send, wait for the reply to id `want` */
{
    p->want = want;
    p->done = 0;
    free(p->line);
    p->line = NULL;
    if (msg) { pl_proc_write(proc, msg, strlen(msg)); pl_proc_write(proc, "\n", 1); free(msg); }
    pl_sem_wait_ms(p->sem, ms);
    return p->line;
}

static void md_put(char **b, size_t *l, size_t *c, const char *s) { size_t n = strlen(s); if (*l + n + 1 > *c) { *c = (*l + n + 1) * 2; *b = realloc(*b, *c); } memcpy(*b + *l, s, n + 1); *l += n; }

static void first_line_of(const char *s, char *out, size_t cap)
{
    while (s && (*s == ' ' || *s == '\n' || *s == '\r')) s++;
    size_t k = 0;
    for (; s && s[k] && s[k] != '\n' && s[k] != '\r' && k + 1 < cap; k++) out[k] = s[k];
    out[k] = 0;
}

/* Codex's answer to windowsSandbox/readiness (roadmap 64a), as the doctor's line */
static void doctor_codex_sandbox(const char *reply, char *line, size_t cap)
{
    cJSON *j = reply ? cJSON_Parse(reply) : NULL;
    const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "result"), *err = cJSON_GetObjectItemCaseSensitive(j, "error");
    char w[500];
    int ws = res ? ws_status(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(res, "status"))) : WS_UNKNOWN;
    ws_doctor_words(ws, !j ? "no answer within 10 seconds" : cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(err, "message")), w, sizeof w);
    snprintf(line, cap, "- Its sandbox on Windows: %s\n", w);
    cJSON_Delete(j);
}

/* Codex's answer to account/read (roadmap 51), as the doctor's line: signed in (which account), or signed out and how to sign in */
static void doctor_codex_account(const char *reply, char *line, size_t cap)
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

static void doctor_plan(int p, char **md, size_t *l, size_t *c)   /* how much of its plan is used (roadmap 58a): its first line, then each window under it */
{
    char w[1700], line[1900];
    plan_usage_sync(p, w, sizeof w);
    char *nl = strchr(w, '\n');
    if (nl) *nl = 0;
    snprintf(line, sizeof line, "- Your plan: %s\n", w);
    md_put(md, l, c, line);
    for (char *s = nl ? nl + 1 : NULL; s && *s; ) {
        char *e = strchr(s, '\n');
        if (e) *e = 0;
        snprintf(line, sizeof line, "  %s\n", s);
        md_put(md, l, c, line);
        s = e ? e + 1 : NULL;
    }
    md_put(md, l, c, "\n");
}

static void doctor_agent(int p, char **md, size_t *l, size_t *c)
{
    wchar_t exe[MAX_PATH];
    char line[700], ver[200] = "", *e8;
    snprintf(line, sizeof line, "### %s\n\n", k_prov_names_a[p]);
    md_put(md, l, c, line);
    if (!agent_exe_path(p, exe)) {
        snprintf(line, sizeof line, "- **Not found.** c3code looks for `%ls` on the PATH and in its installer's usual folder.\n\n", k_prov_bin[p]);
        md_put(md, l, c, line);
        return;
    }
    e8 = wide_to_utf8(exe);
    char cmd[MAX_PATH * 3 + 64];
    int code;
    agent_cmdline8(exe, "--version", cmd, sizeof cmd);   /* (an npm install's .cmd, through cmd.exe: roadmap 51) */
    char *v = pl_run(cmd, NULL, NULL, 1u << 16, 15000, &code);
    first_line_of(v ? v : "", ver, sizeof ver);
    free(v);
    snprintf(line, sizeof line, "- Found: `%s`\n- Version: %s\n", e8, ver[0] ? ver : "(it didn't say)");
    md_put(md, l, c, line);
    if (p == PROV_CLAUDE) { md_put(md, l, c, "- Handshake: not tried (Claude Code can only be checked with a real turn, which costs tokens)\n"); doctor_plan(p, md, l, c); }
    else {   /* a real handshake, through the shared protocol cores */
        Probe pr = { pl_sem_new(), NULL, 0, 0 };
        char err[120];
        wchar_t *wa = (wchar_t *)k_prov_acp_args[p];
        char *args = wide_to_utf8(p == PROV_CODEX ? L"app-server" : wa);
        agent_cmdline8(exe, args ? args : "", cmd, sizeof cmd);
        free(args);
        PlProc *proc = pl_proc_start(cmd, NULL, NULL, probe_line, probe_end, &pr, err, sizeof err);
        if (!proc) { snprintf(line, sizeof line, "- **Couldn't start it** in its agent mode (%s).\n\n", err); md_put(md, l, c, line); }
        else if (p == PROV_CODEX) {
            CxConn cc = { 0 };
            char *msg = cx_initialize(&cc);
            char *r = probe_ask(proc, &pr, msg, cc.rpc_init, 15000);
            CxEvent ev[2];
            int n = r ? cx_parse(&cc, r, ev, 2) : 0;
            if (n && ev[0].kind == CX_READY) {
                md_put(md, l, c, "- Handshake: **the app-server answers** (initialize)\n");
                cx_free(ev, n);
                n = 0;
                char *note = cx_initialized();
                pl_proc_write(proc, note, strlen(note)); pl_proc_write(proc, "\n", 1);
                free(note);
                int rid = 0;   /* signed in? (roadmap 51: initialize answers either way); refreshToken renews it if it can, at no cost in tokens */
                char *ask = cx_call(&cc, "account/read", "{\"refreshToken\":true}", &rid);
                r = probe_ask(proc, &pr, ask, rid, 20000);
                doctor_codex_account(r, line, sizeof line);
                size_t L = strlen(line);
                while (L && line[L - 1] == '\n') line[--L] = 0;   /* (its plan goes under it: roadmap 58a) */
                md_put(md, l, c, line);
                md_put(md, l, c, "\n");
                int out = strstr(line, "signed out") != NULL;
                int srid = 0;   /* its sandbox on Windows (roadmap 64a) */
                char *sq = cx_call(&cc, "windowsSandbox/readiness", NULL, &srid);
                r = probe_ask(proc, &pr, sq, srid, 10000);
                doctor_codex_sandbox(r, line, sizeof line);
                md_put(md, l, c, line);
                if (!out) doctor_plan(p, md, l, c); else md_put(md, l, c, "\n");
            }
            else if (n && ev[0].kind == CX_ERROR) { snprintf(line, sizeof line, "- Handshake: **refused**: %.300s\n\n", ev[0].text); md_put(md, l, c, line); }
            else md_put(md, l, c, "- Handshake: **no answer** within 15 seconds (an old version without `app-server`?)\n\n");
            cx_free(ev, n);
        } else {   /* ACP: initialize, sign in if needed, then a session: that tells us if you're signed in */
            AcConn ac = { 0 };
            const char *want_auth = k_prov_auth_method[p];
            char *msg = ac_initialize(&ac);   /* the message first: it sets the id we wait for (argument order isn't defined) */
            char *r = probe_ask(proc, &pr, msg, ac.rpc_init, 15000);
            AcEvent ev[2];
            int n = r ? ac_parse(&ac, r, want_auth, ev, 2) : 0;
            if (!n || ev[0].kind != AC_READY) md_put(md, l, c, n ? "- Handshake: **refused** (initialize)\n\n" : "- Handshake: **no answer** within 15 seconds\n\n");
            else {
                int signed_ok = 1;
                if (ev[0].auth) {
                    ac_free(ev, n);
                    msg = ac_authenticate(&ac, want_auth);
                    r = probe_ask(proc, &pr, msg, ac.rpc_auth, 15000);
                    n = r ? ac_parse(&ac, r, NULL, ev, 2) : 0;
                    signed_ok = n && ev[0].kind == AC_AUTHED;
                }
                ac_free(ev, n);
                char *cwd = wide_to_utf8(g_data_dir);
                msg = signed_ok ? ac_session_new(&ac, cwd) : NULL;
                r = msg ? probe_ask(proc, &pr, msg, ac.rpc_session, 20000) : NULL;
                free(cwd);
                n = r ? ac_parse(&ac, r, NULL, ev, 2) : 0;
                if (n && ev[0].kind == AC_SESSION) md_put(md, l, c, "- Handshake: **ready**: it answers and you're signed in (a session opened)\n\n");
                else if (n && ev[0].kind == AC_ERROR) { snprintf(line, sizeof line, "- Handshake: it answers, but a session didn't open: **%.300s** (signed in?)\n\n", ev[0].text); md_put(md, l, c, line); }
                else md_put(md, l, c, signed_ok ? "- Handshake: it answers, but opening a session got **no reply** within 20 seconds\n\n" : "- Handshake: it answers, but **signing in failed**\n\n");
                ac_free(ev, n);
            }
        }
        if (proc) { pl_proc_kill(proc); pl_proc_finish(proc, 3000); }
        free(pr.line);
        pl_sem_free(pr.sem);
    }
    free(e8);
}

static void doctor_deliver(void *arg)   /* main thread */
{
    char *md = arg;
    report_show(L"Agent doctor \x2014 c3code", md);
    free(md);
    wcscpy(g_flash, L"Agent doctor: done (saved as doctor.md in the data folder)");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}

static void doctor_worker(void *arg)
{
    (void)arg;
    size_t l = 0, c = 0;
    char *md = NULL, line[600];
    md_put(&md, &l, &c, "# Agent doctor\n\nWhat c3code finds on this computer. Nothing here costs tokens.\n\n");
    for (int p = 0; p < PROV_COUNT; p++) { doctor_agent(p, &md, &l, &c); if (p == PROV_CLAUDE) agent_health_doctor(&md, &l, &c); }   /* Claude's sign-in (roadmap 32) */
    md_put(&md, &l, &c, "### Tools\n\n");
    char path[1024];
    int code;
    if (pl_find_program("git", path, sizeof path)) {
        char cmd[1100], v[200];
        snprintf(cmd, sizeof cmd, "\"%s\" --version", path);
        char *o = pl_run(cmd, NULL, NULL, 4096, 10000, &code);
        first_line_of(o ? o : "", v, sizeof v); free(o);
        snprintf(line, sizeof line, "- git: %s (`%s`)\n", v, path);
    } else snprintf(line, sizeof line, "- git: **not found**: checkpoints, undo, worktrees and review need it\n");
    md_put(&md, &l, &c, line);
    char *o = pl_run("gh auth status", NULL, NULL, 8192, 15000, &code);
    if (!o) md_put(&md, &l, &c, "- GitHub CLI (gh): **not found**: pull requests, CI checks and issues need it\n");
    else md_put(&md, &l, &c, code == 0 ? "- GitHub CLI (gh): signed in\n" : "- GitHub CLI (gh): found, but **not signed in** (run `gh auth login`)\n");
    free(o);
    char probe[MAX_PATH * 3];
    char *dd = wide_to_utf8(g_data_dir);
    snprintf(probe, sizeof probe, "%s\\doctor-write-test.tmp", dd ? dd : ".");
    int wr = pl_write_file(probe, "ok", 2);
    pl_delete_file(probe);
    snprintf(line, sizeof line, "- Data folder: `%s` (%s)\n", dd ? dd : "", wr ? "writable" : "**not writable**: settings and threads can't be saved");
    md_put(&md, &l, &c, line);
    char rep[MAX_PATH * 3];
    snprintf(rep, sizeof rep, "%s\\doctor.md", dd ? dd : ".");
    pl_write_file(rep, md, strlen(md));   /* for bug reports, and the tests */
    free(dd);
    if (!pl_post_main(doctor_deliver, md)) free(md);
}

void doctor_run(void)
{
    wcscpy(g_flash, L"Agent doctor: checking your agents\x2026");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    pl_thread_start(doctor_worker, NULL);
}

static void cmd_doctor_run(Thread *t) { (void)t; doctor_run(); }
CMD(k_cmd_doctor, 60, L"Agent doctor", L"is each agent installed, answering and signed in? (costs nothing)", NULL, NULL, NULL, NULL, cmd_doctor_run)
static void mi_doctor_run(const MenuCtx *c) { (void)c; doctor_run(); }
MENU_ITEM(k_mi_doctor, MENU_SETTINGS, 105, L"Check my agents (doctor)\x2026", NULL, NULL, NULL, NULL, mi_doctor_run)
