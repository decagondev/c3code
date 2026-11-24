/* c3code: features/thread_budget.c. A spending limit per thread: a warning at 80%; at the limit the turn stops, and
 * nothing more is sent (core/session.c refuses) until it's raised. */
#include "app/c3.h"

static void thread_budget_check(Thread *t)
{
    if (!t || t->budget <= 0) return;
    char m[200];
    if (!t->budget_warned && t->cost_total >= t->budget * 0.8 && t->cost_total < t->budget) {
        t->budget_warned = TRUE;
        snprintf(m, sizeof m, "This thread has used 80%% of its spending limit ($%.2f of $%.2f).", t->cost_total, t->budget);
        log_c3(t, "info", m);
    }
    if (!t->budget_hit && t->cost_total >= t->budget) {
        t->budget_hit = TRUE;
        snprintf(m, sizeof m, "This thread reached its spending limit ($%.2f; $%.2f spent): nothing more is sent until you raise it (Ctrl+K > Spending limit).", t->budget, t->cost_total);
        log_c3(t, "info", m);
        if (t->session.busy) interrupt_turn(t);
    }
}
static void budget_on_event(const Event *e, void *ctx) { (void)ctx; thread_budget_check(thread_by_id(e->thread)); }
__attribute__((constructor)) static void budget_listen(void) { ev_subscribe(EV_RECORDED, budget_on_event, NULL); ev_subscribe(EV_TURN_DONE, budget_on_event, NULL); }

static const wchar_t *cmd_budget_label(Thread *t)
{
    static wchar_t lab[120];
    if (t && t->budget > 0) _snwprintf(lab, 119, L"Spending limit for this thread: $%.2f ($%.2f spent)\x2026", t->budget, t->cost_total);
    else _snwprintf(lab, 119, L"Set a spending limit for this thread\x2026 ($%.2f spent)", t ? t->cost_total : 0.0);
    return lab;
}
static void cmd_budget_run(Thread *t)
{
    if (!t) return;
    wchar_t v[40] = L"";
    if (t->budget > 0) _snwprintf(v, 39, L"%.2f", t->budget);
    g_prompt_ok_label = L"Set";
    BOOL ok = prompt_text(L"Spending limit for this thread", L"In dollars. A warning at 80%; at the limit the turn stops and nothing more is sent. Empty: no limit.", v, 40);
    g_prompt_ok_label = NULL;
    if (!ok) return;
    double d = _wtof(v[0] == L'$' ? v + 1 : v);
    t->budget = d > 0 ? d : 0;
    t->budget_warned = t->budget > 0 && t->cost_total >= t->budget * 0.8;
    t->budget_hit = t->budget > 0 && t->cost_total >= t->budget;
    save_index();
    char m[160];
    if (t->budget > 0) snprintf(m, sizeof m, "Spending limit: $%.2f ($%.2f spent so far).", t->budget, t->cost_total);
    else snprintf(m, sizeof m, "No spending limit for this thread.");
    log_c3(t, "info", m);
    invalidate_chrome();
}
CMD(k_cmd_budget, 62, NULL, L"warn at 80%; stop at the limit", NULL, cmd_budget_label, NULL, NULL, cmd_budget_run)
