/* c3code: features/doctor.c. The agent doctor: is each agent installed, which version, does it answer (a real protocol
 * handshake through the shared cores), are you signed in; and git, gh, the data folder. Nothing that costs tokens.
 * The report is shown and saved as doctor.md in the data folder. */
#include "app/c3.h"
#include "work/win_sandbox.h"
#include "work/agent_doctor.h"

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
    else {   /* a real handshake, through the shared protocol cores (work/agent_doctor, roadmap 129) */
        wchar_t *wa = (wchar_t *)k_prov_acp_args[p];
        char *args = wide_to_utf8(p == PROV_CODEX ? L"app-server" : wa), *cwd = wide_to_utf8(g_data_dir);
        agent_cmdline8(exe, args ? args : "", cmd, sizeof cmd);
        free(args);
        AdProbe r;
        int kind = p == PROV_CODEX ? AD_CODEX : AD_ACP;
        ad_probe(kind, cmd, k_prov_auth_method[p] ? k_prov_auth_method[p] : "", cwd, p == PROV_CODEX, &r);
        free(cwd);
        char hs[1400];
        ad_lines(kind, &r, hs, sizeof hs);
        if (kind == AD_CODEX && r.started && r.state == 1) {   /* its sandbox on Windows (roadmap 64a), then its plan (58a), under the sign-in line */
            size_t L = strlen(hs);
            while (L && hs[L - 1] == '\n') hs[--L] = 0;
            md_put(md, l, c, hs);
            md_put(md, l, c, "\n");
            doctor_codex_sandbox(r.sandbox, line, sizeof line);
            md_put(md, l, c, line);
            if (!r.signed_out) doctor_plan(p, md, l, c); else md_put(md, l, c, "\n");
        } else md_put(md, l, c, hs);
        ad_probe_free(&r);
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
