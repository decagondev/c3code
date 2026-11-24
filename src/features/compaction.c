#include "app/c3.h"

/* this file's own functions */
static const wchar_t *cmd_compact_label(Thread *t);
static void cmd_compact_run(Thread *t);

/* c3code: features/compaction.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- context management: compact, or continue in a fresh thread with a summary ---------- */

static const char *k_handoff_prompt =
    "We're about to continue this work in a fresh session, because the context is getting full. Write a hand-off "
    "summary for that session: the goal, decisions made and why, the current state (what's done, what isn't), the "
    "files involved, open problems, and the next steps. Be concrete and complete but concise. Reply with the "
    "summary only.";

BOOL compact_native(const Thread *t)
{
    const ProviderOps *ops = provider_ops(t->provider);
    return ops->compact && ops->can_compact && ops->can_compact(t);
}

void compact_start(Thread *t)
{
    if (!t || t->session.busy) { wcscpy(g_flash, L"Wait for the turn to finish first"); g_flash_tick = GetTickCount(); return; }
    t->offer = 0;
    if (t == g_cur) update_attach_ui();
    if (compact_native(t)) {
        if (!t->session.agent.running && !agent_start(t)) return;
        t->session.compacting = TRUE;
        t->session.busy = TRUE;
        t->session.turn_start = GetTickCount();
        log_c3(t, "info", "Compacting the conversation\xE2\x80\xA6");
        provider_ops(t->provider)->compact(t);   /* providers/provider_ops.c */
        update_controls();
        invalidate_chrome();
        return;
    }
    /* everyone else: ask for a hand-off summary, then start a fresh thread from it */
    t->handoff_pending = TRUE;
    send_text(t, k_handoff_prompt, NULL, NULL);
}

void handoff_finish(Thread *t)
{
    t->handoff_pending = FALSE;
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *summary = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    if (!summary || !*summary) { free(summary); log_c3(t, "info", "No summary came back, so nothing was handed off."); return; }
    Thread *nt = thread_new(WT(t->folder), t->mode, t->provider);
    if (!nt) { free(summary); return; }
    strcpy(nt->model_sel, t->model_sel);
    strcpy(nt->effort_sel, t->effort_sel);
    strcpy(nt->acp_mode, t->acp_mode);
    u8_set(nt->wt_main, sizeof nt->wt_main, t->wt_main);
    strcpy(nt->wt_branch, t->wt_branch);
    strcpy(nt->wt_base, t->wt_base);
    int at = tab_index(t) + 1;
    if (at <= 0 || at > g_ntabs) at = g_ntabs;
    memmove(&g_tabs_list[at + 1], &g_tabs_list[at], (g_ntabs - at) * sizeof(Thread *));
    g_tabs_list[at] = nt;
    g_ntabs++;
    size_t cap = strlen(summary) + 300;
    char *msg = malloc(cap);
    snprintf(msg, cap, "This continues earlier work from another session. Here is its hand-off summary:\n\n%s\n\n"
             "Read it, check the current state of the files if needed, and continue from the next steps.", summary);
    free(summary);
    thread_select(nt);
    send_text(nt, msg, NULL, NULL);
    free(msg);
    snprintf(nt->title, sizeof nt->title, "%s (continued)", t->title);
    char *ut = xstrdup(nt->title), info[300];
    snprintf(info, sizeof info, "Continued in a fresh thread: \xE2\x80\x9C%s\xE2\x80\x9D.", ut ? ut : "");
    free(ut);
    log_c3(t, "info", info);
    save_index();
    invalidate_chrome();
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static const wchar_t *cmd_compact_label(Thread *t) { (void)t; return compact_native(t) ? L"Compact the conversation" : L"Continue in a fresh thread with a summary"; }
static void cmd_compact_run(Thread *t) { (void)t; if (t) compact_start(t); }
CMD(k_cmd_compact, 22, NULL, L"when the context is getting full", NULL, cmd_compact_label, NULL, NULL, cmd_compact_run)
