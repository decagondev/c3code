/* c3code: features/agent_limits_ui.c. An agent's usage limits and its retries, said (roadmap 42a; work/agent_limits
 * reads them, engine/turn passes them on). A warning is said once per limit and window, in the thread it came in; a limit
 * reached is said there too, and stays first in everything that needs you until it resets; while an agent retries an
 * API error, the status bar's working line says so (the raw log has Claude Code's own line). */
#include "app/c3.h"
#include "work/agent_limits.h"

#define LIM_MAX 6
static AgentLimit g_lim[PROV_COUNT][LIM_MAX];   /* each agent's limits as it last said them */
static int g_nlim[PROV_COUNT];

static void lim_keep(int prov, const AgentLimit *l) { if (prov >= 0 && prov < PROV_COUNT) al_keep(g_lim[prov], &g_nlim[prov], LIM_MAX, l); }

int agent_limits_notice(wchar_t *out, size_t cap, int *prov)   /* a limit reached that hasn't reset yet: 1, with what to say */
{
    long long now = (long long)time(NULL);
    if (cap) out[0] = 0;
    for (int p = 0; p < PROV_COUNT; p++) {
        const AgentLimit *l = al_reached(g_lim[p], g_nlim[p], now);
        if (!l) continue;
        char m[400];
        al_words(l, now, m, sizeof m);
        wchar_t *w = utf8_to_wide(m);
        if (w && cap) { wcsncpy(out, w, cap - 1); out[cap - 1] = 0; }
        free(w);
        if (prov) *prov = p;
        return 1;
    }
    return 0;
}

static void lim_show(void *thread, const AgentLimit *l, int say)
{
    Thread *t = thread;
    lim_keep(t->provider, l);
    if (say) {
        char m[400];
        al_words(l, (long long)time(NULL), m, sizeof m);
        log_c3(t, l->state == AL_REACHED ? "error" : "info", m);
        wchar_t *w = utf8_to_wide(m);   /* the status bar says it (and so a screen reader is told it) */
        if (w) { wcsncpy(g_flash, w, 119); g_flash[119] = 0; g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); free(w); }
    }
    inbox_changed();
}

static void retry_show(void *thread, const char *line)
{
    Thread *t = thread;
    if (line && !t->retry_line) {   /* it starts retrying: a screen reader is told once (the working line has each attempt) */
        char m[400];
        snprintf(m, sizeof m, "%s: %s", t->title, line);
        acc_announce_a(m);
    }
    free(t->retry_line);
    t->retry_line = line ? _strdup(line) : NULL;
    if (t == g_cur) InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}

__attribute__((constructor)) static void agent_limits_register(void) { g_limit_show = lim_show; g_retry_show = retry_show; }
