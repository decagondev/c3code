/* c3code: features/agent_health_ui.c. When an agent fails, say why (roadmap 32), on the desktop: Claude Code's sign-in,
 * from `claude auth status` (at start, once a day, and in the doctor), read by work/agent_health; from a week before it
 * ends it's at the top of everything that needs you, said once in the status bar (and so to a screen reader).
 * How an agent's process ended is in core/agent_process.c (report_startup_error), on the same module. */
#include "app/c3.h"
#include "work/agent_health.h"

static AhAuth g_ah;
static int g_ah_read, g_ah_busy, g_ah_said = -1;
static DWORD g_ah_checked;   /* GetTickCount of the last check (0: never) */

int agent_health_notice(wchar_t *out, size_t cap)   /* the sign-in's state (AH_*) and, from AH_SOON, what to say */
{
    char m[400];
    int st = g_ah_read ? agent_auth_state(&g_ah, (long long)time(NULL), m, sizeof m) : AH_UNKNOWN;
    if (cap) out[0] = 0;
    if (st >= AH_SOON && cap) {
        wchar_t *w = utf8_to_wide(m);
        if (w) { wcsncpy(out, w, cap - 1); out[cap - 1] = 0; free(w); }
    }
    return st;
}

static void ah_changed(void)   /* the sign-in's state may have changed: say it once per change */
{
    wchar_t m[400];
    int st = agent_health_notice(m, 400);
    if (st >= AH_SOON && st != g_ah_said) {   /* once per change: the status bar (which a screen reader is told), and the inbox */
        wcscpy(g_flash, st == AH_SOON ? L"Claude Code's sign-in ends soon: see what needs you (Ctrl+Shift+A)" : L"Claude Code needs signing in again: see what needs you (Ctrl+Shift+A)");
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
        acc_announce(m);
    }
    g_ah_said = st;
    inbox_changed();
}

static void ah_deliver(void *arg)
{
    char *out = arg;
    AhAuth was = g_ah;
    g_ah_read = agent_auth_parse(out, &g_ah);
    if (g_ah_read && !g_ah.expires && was.expires && g_ah.logged_in > 0) g_ah.expires = was.expires;   /* (a date its turns gave stays, when the check gives none) */
    free(out);
    g_ah_busy = 0;
    ah_changed();
}

static void agent_health_from_turn(long long expires, int signed_out)   /* (main thread) Claude Code's turns say it (roadmap 53): any install, every turn */
{
    if (signed_out) { g_ah.logged_in = 0; g_ah_read = 1; }
    else if (expires) { g_ah.logged_in = 1; g_ah.expires = expires; g_ah_read = 1; }
    else if (g_ah_read && g_ah.logged_in == 0) g_ah.logged_in = 1;   /* it answered: signed in again */
    else return;
    ah_changed();
}

__attribute__((constructor)) static void agent_health_register(void) { g_credential_show = agent_health_from_turn; }

static void ah_worker(void *arg)
{
    (void)arg;
    wchar_t exe[MAX_PATH];
    char *o = NULL;
    if (agent_exe_path(PROV_CLAUDE, exe)) {
        char cmd[MAX_PATH * 3 + 64];
        int code = 0;
        agent_cmdline8(exe, "auth status", cmd, sizeof cmd);   /* (an npm install's .cmd too: roadmap 51) */
        o = pl_run(cmd, NULL, NULL, 16384, 20000, &code);
    }
    if (!pl_post_main(ah_deliver, o ? o : xstrdup(""))) free(o);
}

void agent_health_check(void)   /* now, in the background */
{
    if (g_ah_busy) return;
    g_ah_busy = 1;
    g_ah_checked = GetTickCount();
    if (!g_ah_checked) g_ah_checked = 1;
    pl_thread_start(ah_worker, NULL);
}

void agent_health_tick(void)   /* (the status timer) once a day */
{
    if (!g_ah_checked || GetTickCount() - g_ah_checked > 24u * 3600u * 1000u) agent_health_check();
}

void agent_health_doctor(char **md, size_t *l, size_t *c)   /* (the doctor's thread) the sign-in, checked now */
{
    wchar_t exe[MAX_PATH];
    if (!agent_exe_path(PROV_CLAUDE, exe)) return;
    char cmd[MAX_PATH * 3 + 64], line[600], m[400];
    int code = 0;
    agent_cmdline8(exe, "auth status", cmd, sizeof cmd);
    char *o = pl_run(cmd, NULL, NULL, 16384, 20000, &code), *copy = xstrdup(o ? o : "");
    AhAuth a;
    int ok = agent_auth_parse(o, &a), st = ok ? agent_auth_state(&a, (long long)time(NULL), m, sizeof m) : AH_UNKNOWN;
    free(o);
    char how[400];   /* "claude.ai" or, when it says, which account (roadmap 53) */
    if (ok && a.email[0]) {
        cJSON *acct = cJSON_CreateObject();
        cJSON_AddStringToObject(acct, "email", a.email);
        if (a.plan[0]) cJSON_AddStringToObject(acct, "subscriptionType", a.plan);
        if (a.org[0]) cJSON_AddStringToObject(acct, "organization", a.org);
        char w[400];
        agent_account_claude(acct, w, sizeof w);
        cJSON_Delete(acct);
        const char *as = strstr(w, " is signed in as ");
        snprintf(how, sizeof how, "%s)%s%s", a.method[0] ? a.method : "signed in", as ? " as " : "", as ? as + 17 : "");
    } else snprintf(how, sizeof how, "%s)", a.method[0] ? a.method : "signed in");
    if (st >= AH_SOON) snprintf(line, sizeof line, "- Claude Code's sign-in: **%s** Or sign in from c3code: Ctrl+K, then Sign in to Claude Code.\n\n", m);
    else if (st == AH_FINE && a.expires) {
        time_t t = (time_t)a.expires;
        struct tm *g = gmtime(&t);
        snprintf(line, sizeof line, "- Claude Code's sign-in: signed in (%s, until about %04d-%02d-%02d\n\n", how, g ? g->tm_year + 1900 : 0, g ? g->tm_mon + 1 : 0, g ? g->tm_mday : 0);
    } else if (st == AH_FINE) snprintf(line, sizeof line, "- Claude Code's sign-in: signed in (%s; it doesn't say when it ends\n\n", how);
    else snprintf(line, sizeof line, "- Claude Code's sign-in: unknown (`claude auth status` didn't answer in JSON: Claude Code before 2.1.318?)\n\n");
    size_t n = strlen(line);
    if (*l + n + 1 > *c) { *c = (*l + n + 1) * 2; *md = realloc(*md, *c); }
    memcpy(*md + *l, line, n + 1);
    *l += n;
    if (!pl_post_main(ah_deliver, copy)) free(copy);   /* what the rest of c3code knows, as the doctor found it */
}
