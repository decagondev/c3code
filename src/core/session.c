#include "app/c3.h"

/* c3code: core/session.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- the session layer: what happens when an agent's turn ends ----------
 * Git status and the change summary, the task batch, project hooks, budgets, one-turn models, reviews, hand-offs,
 * loops, the context-full offer, queued messages. Providers call it when their turn ends. */

void turn_finished(Thread *t)   /* posted so the current event finishes rendering first */
{
    git_refresh(t, TRUE);   /* the agent may have changed files */
    snap_end(t);            /* ...and say which */
    if (t->batch_task && g_batch.active) PostMessageW(g_hwnd, WM_APP + 17, 0, 0);   /* a batch slot may be free */
    hooks_turn_end(t);   /* the project's after-turn commands and webhook */
    t->turn_ended = time(NULL);
    budget_check(t);
    if (t->model_restore) {   /* "Resend with" was for one turn */
        snprintf(t->model_sel, sizeof t->model_sel, "%s", t->model_restore);
        free(t->model_restore);
        t->model_restore = NULL;
        model_changed(t);
    }
    if (t->review_of[0] && t->offer == 0) t->offer = 3;   /* a finished review: offer to send it back */
    if (t->scratch_for > 0) { if (t->scratch_done) t->scratch_done(t); return; }   /* a helper's job is done: back to its feature */
    if (t->handoff_pending) { PostMessageW(g_hwnd, WM_APP + 18, (WPARAM)t->id, 0); return; }
    if (t->loop_id) { loop_turn_done(t); return; }   /* a loop decides what's next */
    if (t->offer == 0 && context_getting_full(t->ctx_used, t->ctx_window, t->ctx_compact)) t->offer = 4;   /* getting full (roadmap 85: by Claude Code's own measure, once it says) */
    if (t == g_cur) update_attach_ui();   /* Retry / Continue chip */
    if (t->nqueue) PostMessageW(g_hwnd, WM_APP_QUEUE, (WPARAM)t->id, 0);
    else after_turn_run(t);   /* features' after-turn hooks, in order, until one takes the turn's chip (AFTER_TURN) */
}

/* ---------- sending a message (the core action; the UI follows through events) ---------- */

void cache_expiry_note(Thread *t)
{
    if (!t->turn_ended || !t->session.id[0] || t->ctx_used < 40000 || IS_ACP(t->provider)) return;
    long idle = (long)(time(NULL) - t->turn_ended);
    if (idle < 5 * 60) return;
    char line[400];
    snprintf(line, sizeof line, "You were away %ld min, so the prompt cache has probably expired: this turn re-reads about %.0fk tokens of context at "
             "the full input price instead of the cached one.%s", idle / 60, t->ctx_used / 1000,
             t->ctx_used > 120000 ? " For a context this big, compacting first (Ctrl+K > Compact) is usually cheaper." : "");
    log_c3(t, "info", line);
}

static BOOL send_text_core(Thread *t, const char *text_in, const char *images, const char *context);

int thread_plain_level(Thread *t)   /* its own, else its project's (.c3code/language.json, in the main folder of a worktree) */
{
    int proj = PL_OFF;
    char err[200];
    plain_project_load(t->wt_main[0] ? t->wt_main : t->folder, &proj, err, sizeof err);
    return plain_level_for(t->plain_own ? t->plain_own - 1 : PL_INHERIT, proj);
}

BOOL send_text(Thread *t, const char *text_in, const char *images, const char *context)   /* carried context goes with the next message */
{
    if (context || !t || !t->carry) return send_text_core(t, text_in, images, context);
    char *c = t->carry;
    t->carry = NULL;
    BOOL ok = send_text_core(t, text_in, images, c);
    if (ok) free(c); else t->carry = c;   /* not sent: it waits for the next try */
    return ok;
}

static BOOL send_text_core(Thread *t, const char *text_in, const char *images, const char *context)
{
    if (t->budget > 0 && t->cost_total >= t->budget) {   /* its spending limit (features/thread_budget.c) */
        char m[200];
        snprintf(m, sizeof m, "Not sent: this thread has reached its spending limit ($%.2f; $%.2f spent). Raise it with Ctrl+K > Spending limit.", t->budget, t->cost_total);
        log_c3(t, "info", m);
        return FALSE;
    }
    if (t->remote_id && g_remote_send) return g_remote_send(t, text_in);   /* a thread on a c3code server */
    if (t->stashed || t->archived) { t->stashed = t->archived = FALSE; }
    if (!t->setup_running) {
        cache_expiry_note(t);   /* a big context after a long pause costs more: say so */
        t->cost_at_turn = t->cost_total;
    }
    if (t->setup_running) {   /* the worktree isn't ready yet: this goes when it is */
        free(t->setup_msg); free(t->setup_images); free(t->setup_ctx);
        t->setup_msg = xstrdup(text_in);
        t->setup_images = images ? xstrdup(images) : NULL;
        t->setup_ctx = context ? xstrdup(context) : NULL;
        log_c3(t, "info", "Your message goes as soon as the worktree setup finishes.");
        return TRUE;
    }
    if (!t->session.agent.running && !agent_start(t)) return FALSE;
    /* with shell output attached, the agent gets the output and then your words; the transcript shows your words */
    char *ctx_cmd = NULL, *agent_text = NULL;
    if (context) {
        const char *nl = strchr(context, '\n');
        ctx_cmd = nl ? malloc((size_t)(nl - context) + 1) : xstrdup("");
        if (nl) { memcpy(ctx_cmd, context, (size_t)(nl - context)); ctx_cmd[nl - context] = 0; }
        const char *body = nl ? nl + 1 : context;
        size_t n = strlen(body) + strlen(text_in) + 8;
        agent_text = malloc(n);
        snprintf(agent_text, n, "%s\n\n%s", body, text_in);
    }
    const char *text = agent_text ? agent_text : text_in;
    char *with_dirs = NULL;
    if (!t->has_messages && t->extra_dirs && t->provider != PROV_CLAUDE) {   /* Claude gets --add-dir; the others, a note */
        size_t n = strlen(t->extra_dirs) * 2 + strlen(text) + 200;
        with_dirs = malloc(n);
        size_t at = (size_t)snprintf(with_dirs, n, "This task also involves these other repositories; use their full paths:\n");
        char *dirs = xstrdup(t->extra_dirs);
        for (char *d = strtok(dirs, "\n"); d; d = strtok(NULL, "\n")) at += (size_t)snprintf(with_dirs + at, n - at, "- %s\n", d);
        free(dirs);
        snprintf(with_dirs + at, n - at, "\n%s", text);
        text = with_dirs;
    }

    char *with_plain = NULL;   /* the plain-language mode (work/plain_lang): its rules, or a reminder, before it; not for c3code's helpers */
    int plain_lvl = t->scratch_for ? PL_OFF : thread_plain_level(t);
    if (plain_lvl > PL_OFF) { with_plain = plain_wrap(plain_lvl, t->plain_sent != plain_lvl + 1, text); text = with_plain; }
    BOOL ok = TRUE;
    ok = provider_ops(t->provider)->send(t, text, images);   /* providers/provider_ops.c */
    free(with_dirs);   /* (the provider keeps its own copy) */
    free(with_plain);
    if (ok && plain_lvl > PL_OFF) t->plain_sent = plain_lvl + 1;
    if (!ok) {
        log_c3(t, "info", "Could not write to the agent's stdin.");
        free(agent_text);
        free(ctx_cmd);
        return FALSE;
    }
    recent_add(WT(t->folder));
    folder_defaults_record(t);
    if (text_in != t->last_text) {   /* remember it for Retry (not when retrying it) */
        free(t->last_text);
        t->last_text = xstrdup(text_in);
        free(t->last_images);
        t->last_images = images ? xstrdup(images) : NULL;
    }
    t->offer = 0;
    snap_begin(t);   /* git state before the turn, for "3 files changed" afterwards */
    BOOL first = !t->has_messages;
    text = text_in;   /* the transcript shows what you typed */
    if (images || ctx_cmd) {   /* the user event records the images / command output it carried */
        cJSON *o = c3_event("user", text);
        if (ctx_cmd) cJSON_AddStringToObject(o, "context_cmd", ctx_cmd);
        cJSON *arr = cJSON_AddArrayToObject(o, "images");
        char *list = images ? xstrdup(images) : NULL;
        for (char *p = list ? strtok(list, "\n") : NULL; p; p = strtok(NULL, "\n")) cJSON_AddItemToArray(arr, cJSON_CreateString(p));
        free(list);
        emit_c3(t, o);
    } else {
        log_c3(t, "user", text);
    }
    if (first) {
        t->has_messages = TRUE;
        thread_title_from(t, *text ? text : "Image");
    }
    t->session.busy = TRUE;
    t->session.turn_start = GetTickCount();
    t->updated = now_unix();
    save_index();
    ev_publish(EV_SENT, t->id, text, (void *)(intptr_t)first);   /* the UI: its history, and the first message's re-render */
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
    free(agent_text);
    free(ctx_cmd);
    return TRUE;
}

/* ---- after a turn: features register (AFTER_TURN); the first to take the turn's chip ends the round ---- */

static const AfterTurn *g_after[16];
static int g_nafter, g_after_sorted;
void after_turn_register(const AfterTurn *a) { if (g_nafter < 16) { g_after[g_nafter++] = a; g_after_sorted = 0; } }
static int after_cmp(const void *a, const void *b) { return (*(const AfterTurn *const *)a)->order - (*(const AfterTurn *const *)b)->order; }
void after_turn_run(Thread *t)
{
    if (!g_after_sorted) { qsort(g_after, (size_t)g_nafter, sizeof g_after[0], after_cmp); g_after_sorted = 1; }
    for (int i = 0; i < g_nafter; i++) if (g_after[i]->run(t)) break;
}

void context_offer(Thread *t)   /* Claude Code's own measure came after the turn's end (roadmap 85): the "getting full" offer follows it */
{
    int full = context_getting_full(t->ctx_used, t->ctx_window, t->ctx_compact);
    if (t->session.busy) return;   /* (a turn under way: its end decides) */
    if (full && t->offer == 0) t->offer = 4;
    else if (!full && t->offer == 4) t->offer = 0;
    else return;
    if (t == g_cur) update_attach_ui();
}
