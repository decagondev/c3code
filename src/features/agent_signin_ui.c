/* c3code: features/agent_signin_ui.c. Signing an agent in from c3code (roadmap 52a), on the desktop. Claude Code and
 * Codex through their own protocols (work/agent_signin): c3code starts the agent on its own, opens the sign-in page in
 * your browser, and keeps the agent until the sign-in ends (its callback is on this computer), ten minutes at most. The
 * ACP agents: a console window running their own sign-in command. Offered in the command palette, in what needs you
 * (ui/inbox.c), after a signed-out error in a thread, and in the doctor. With C3CODE_NO_OPEN (the tests), the page isn't
 * opened: its link is written to signin_opened.txt in the data folder. */
#include "app/c3.h"
#include "ui/commands.h"
#include "work/agent_signin.h"
#include "ui/accessible.h"
#include "core/version.h"

static SignIn g_si;
static PlProc *g_si_proc;
static int g_si_prov = -1, g_si_gen;   /* the agent being signed in (-1: none); which attempt, so late lines from an old one are dropped */

typedef struct { int gen; char *line; } SiLine;

static void say(const wchar_t *w)   /* the status bar, and a screen reader */
{
    wcsncpy(g_flash, w, 119);
    g_flash[119] = 0;
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    acc_announce(w);
}

static void say8(const char *s) { wchar_t *w = utf8_to_wide(s); if (w) { say(w); free(w); } }

static void si_finish(void)
{
    if (g_si_proc) { pl_proc_kill(g_si_proc); pl_proc_finish(g_si_proc, 2000); g_si_proc = NULL; }
    if (g_si_prov == PROV_CLAUDE) agent_health_check();   /* what needs you: the sign-in's state, now */
    g_si_prov = -1;
    g_si_gen++;
}

static void si_write(void)
{
    if (g_si_proc && g_si.out[0]) pl_proc_write(g_si_proc, g_si.out, strlen(g_si.out));
}

static void si_open(const char *url)
{
    if (getenv("C3CODE_NO_OPEN")) {   /* (the tests) */
        char *dd = wide_to_utf8(g_data_dir), p[MAX_PATH * 3];
        snprintf(p, sizeof p, "%s\\signin_opened.txt", dd ? dd : ".");
        pl_write_file(p, url, strlen(url));
        free(dd);
        return;
    }
    wchar_t *w = utf8_to_wide(url);
    if (w) { ShellExecuteW(g_hwnd, L"open", w, NULL, NULL, SW_SHOWNORMAL); free(w); }
}

static void si_event(int ev)
{
    si_write();
    if (ev == SI_URL) {
        si_open(g_si.url);
        wchar_t m[200];
        _snwprintf(m, 199, L"Sign in to %ls in your browser: c3code waits for it to finish", k_prov_names[g_si_prov]);
        m[199] = 0;
        say(m);
    } else if (ev == SI_DONE || ev == SI_FAILED) {
        char w[800];
        snprintf(w, sizeof w, "%s", g_si.words);
        si_finish();
        say8(w);
    }
}

static void si_line_main(void *arg)
{
    SiLine *l = arg;
    if (l->gen == g_si_gen && g_si_prov >= 0) si_event(si_line(&g_si, l->line));
    free(l->line);
    free(l);
}

static void si_on_line(void *ctx, const char *line)   /* (the reader thread) */
{
    SiLine *l = malloc(sizeof *l);
    l->gen = (int)(INT_PTR)ctx;
    l->line = xstrdup(line);
    if (!pl_post_main(si_line_main, l)) { free(l->line); free(l); }
}

static void si_end_main(void *arg)   /* it stopped, or ten minutes went by */
{
    int gen = (int)(INT_PTR)arg & 0x3FFFFFFF, timed_out = ((INT_PTR)arg & 0x40000000) != 0;
    if (gen != g_si_gen || g_si_prov < 0) return;
    si_event(si_gave_up(&g_si, timed_out));
}

static void si_on_done(void *ctx) { pl_post_main(si_end_main, ctx); }

static void si_timer(void *arg)   /* (a background thread) */
{
    Sleep(getenv("C3CODE_SIGNIN_MS") ? (DWORD)atoi(getenv("C3CODE_SIGNIN_MS")) : 10u * 60u * 1000u);
    pl_post_main(si_end_main, (void *)((INT_PTR)arg | 0x40000000));
}

static void si_terminal(int p)   /* an ACP agent: its own sign-in command, in a console window */
{
    char cmd[200];
    si_terminal_command(k_prov_signin[p], cmd, sizeof cmd);
    if (!cmd[0]) { say(L"This agent doesn't name a sign-in command: see its own documentation"); return; }
    wchar_t line[400], *w = utf8_to_wide(cmd);
    _snwprintf(line, 399, L"cmd.exe /k %ls", w ? w : L"");
    line[399] = 0;
    free(w);
    STARTUPINFOW si = { .cb = sizeof si };
    PROCESS_INFORMATION pi;
    wchar_t m[200];
    if (!getenv("C3CODE_NO_OPEN") && !CreateProcessW(NULL, line, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, NULL, &si, &pi)) {
        _snwprintf(m, 199, L"Couldn't open a terminal to sign in to %ls", k_prov_names[p]);
    } else {
        if (!getenv("C3CODE_NO_OPEN")) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
        _snwprintf(m, 199, L"A terminal opened to sign in to %ls (%hs): close it when you're done", k_prov_names[p], cmd);
    }
    m[199] = 0;
    say(m);
}

void agent_signin(int p)   /* sign this agent in (roadmap 52a) */
{
    if (p < 0 || p >= PROV_COUNT) return;
    if (p != PROV_CLAUDE && p != PROV_CODEX) { si_terminal(p); return; }
    if (g_si_prov >= 0) {   /* one at a time: its page again */
        if (g_si.url[0]) si_open(g_si.url);
        wchar_t m[200];
        _snwprintf(m, 199, L"Already signing in to %ls: finish it in your browser", k_prov_names[g_si_prov]);
        m[199] = 0;
        say(m);
        return;
    }
    wchar_t exe[MAX_PATH];
    if (!agent_exe_path(p, exe)) {
        wchar_t m[200];
        _snwprintf(m, 199, L"%ls isn't installed (see the agent doctor)", k_prov_names[p]);
        m[199] = 0;
        say(m);
        return;
    }
    char cmd[MAX_PATH * 3 + 128], err[300];
    agent_cmdline8(exe, p == PROV_CLAUDE ? "-p --input-format stream-json --output-format stream-json --verbose" : "app-server", cmd, sizeof cmd);
    g_si_gen++;
    si_start(&g_si, p == PROV_CODEX, C3_VERSION);
    g_si_proc = pl_proc_start(cmd, NULL, NULL, si_on_line, si_on_done, (void *)(INT_PTR)g_si_gen, err, sizeof err);
    if (!g_si_proc) {
        wchar_t m[200];
        _snwprintf(m, 199, L"Couldn't start %ls to sign in (%hs)", k_prov_names[p], err);
        m[199] = 0;
        say(m);
        return;
    }
    g_si_prov = p;
    si_write();
    pl_thread_start(si_timer, (void *)(INT_PTR)g_si_gen);
    wchar_t m[200];
    _snwprintf(m, 199, L"Signing in to %ls\x2026", k_prov_names[p]);
    m[199] = 0;
    say(m);
}

/* the command palette: Claude Code and Codex always; an ACP agent when it's this thread's */
static void run_claude(Thread *t) { (void)t; agent_signin(PROV_CLAUDE); }
static void run_codex(Thread *t) { (void)t; agent_signin(PROV_CODEX); }
static BOOL when_acp(Thread *t) { return t && t->provider != PROV_CLAUDE && t->provider != PROV_CODEX; }
static void run_acp(Thread *t) { if (t) agent_signin(t->provider); }
static const wchar_t *label_acp(Thread *t)
{
    static wchar_t b[80];
    _snwprintf(b, 79, L"Sign in to %ls", t ? k_prov_names[t->provider] : L"this agent");
    b[79] = 0;
    return b;
}
CMD(k_cmd_signin_claude, 61, L"Sign in to Claude Code", L"in your browser; c3code waits for it to finish", NULL, NULL, NULL, NULL, run_claude)
CMD(k_cmd_signin_codex, 62, L"Sign in to Codex", L"in your browser, with ChatGPT; c3code waits for it to finish", NULL, NULL, NULL, NULL, run_codex)
CMD(k_cmd_signin_acp, 63, L"Sign in to this agent", L"its own sign-in, in a terminal", NULL, label_acp, NULL, when_acp, run_acp)
