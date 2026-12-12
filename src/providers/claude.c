#include "app/c3.h"
#include "work/agent_health.h"

/* this file's own functions */
static void claude_context_from_message(Thread *t, const cJSON *j);
static void account_claude_result(Thread *t, const cJSON *j);

/* c3code: providers/claude.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- Claude Code: the stream-json protocol ----------
 * claude -p --input-format stream-json --output-format stream-json: system/init, assistant and user messages, partial
 * messages (stream_event), results and control responses, one JSON object per line. Its row in the provider table is in
 * providers/provider_ops.c; its own state is t->session.cl (providers/provider_state.h). */

static void claude_context_from_message(Thread *t, const cJSON *j)
{
    const cJSON *u = jpath(j, "message.usage");
    if (!u) return;
    static const char *keys[] = { "input_tokens", "cache_read_input_tokens", "cache_creation_input_tokens", "output_tokens" };
    double used = 0;
    for (int i = 0; i < 4; i++) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(u, keys[i]);
        if (cJSON_IsNumber(v)) used += v->valuedouble;
    }
    if (used > 0) t->ctx_used = used;
}

static void account_claude_result(Thread *t, const cJSON *j)
{
    const cJSON *mu;   /* modelUsage: { model: { contextWindow } } */
    cJSON_ArrayForEach(mu, cJSON_GetObjectItemCaseSensitive(j, "modelUsage")) {
        const cJSON *cw = cJSON_GetObjectItemCaseSensitive(mu, "contextWindow");
        if (cJSON_IsNumber(cw) && cw->valuedouble > t->ctx_window && !t->ctx_own) t->ctx_window = cw->valuedouble;   /* (until Claude Code's own measure comes: roadmap 85) */
    }
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(j, "total_cost_usd");
    if (cJSON_IsNumber(c) && c->valuedouble > 0) t->cost_total += c->valuedouble;
    const cJSON *u = cJSON_GetObjectItemCaseSensitive(j, "usage");
    static const char *keys[] = { "input_tokens", "output_tokens", "cache_read_input_tokens", "cache_creation_input_tokens" };
    for (int i = 0; i < 4; i++) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(u, keys[i]);
        if (cJSON_IsNumber(v) && v->valuedouble > 0) t->tokens_total += v->valuedouble;
    }
}

/* "12.3k tokens  ·  ≈ $0.42" (or a compact form for the sidebar) */

void on_live_line(Thread *t, const char *line)
{
    cJSON *j = cJSON_Parse(line);
    if (!j) { log_c3(t, "raw", line); return; }
    const char *type = jstr(j, "type");
    if (!type) type = "";
    if (!strcmp(type, "system")) {
        const char *subtype = jstr(j, "subtype");
        if (subtype && !strcmp(subtype, "compact_boundary")) {   /* /compact finished */
            t->session.compacting = FALSE;
            log_c3(t, "info", "Conversation compacted: earlier turns are now a summary, so there's room to continue.");
            t->ctx_used = 0;
        }
        if (subtype && (!strncmp(subtype, "task_", 5) || !strcmp(subtype, "background_tasks_changed")))   /* its background work (roadmap 44a) */
            ev_publish(EV_TASK, t->id, NULL, j);
        if (subtype && !strcmp(subtype, "init")) {
            const cJSON *sc;
            t->session.cl.can_compact = FALSE;
            cJSON_ArrayForEach(sc, cJSON_GetObjectItemCaseSensitive(j, "slash_commands"))
                if (cJSON_IsString(sc) && (!strcmp(sc->valuestring, "compact") || !strcmp(sc->valuestring, "/compact"))) t->session.cl.can_compact = TRUE;
            const char *sid = jstr(j, "session_id"), *model = jstr(j, "model");
            if (sid) { strncpy(t->session.id, sid, sizeof t->session.id - 1); t->session.id[sizeof t->session.id - 1] = 0; }
            if (model) { strncpy(t->model, model, sizeof t->model - 1); t->model[sizeof t->model - 1] = 0; }
            if (sid) t->fork_from[0] = 0;   /* forked: from now on it's its own session */
            t->session.got_init = TRUE;
            save_index();
            ev_publish(EV_CHANGED, t->id, NULL, NULL);
        }
    } else if (!strcmp(type, "stream_event")) {
        /* --include-partial-messages: text as it's written (sub-agent streams are skipped) */
        const cJSON *ev = cJSON_GetObjectItemCaseSensitive(j, "event");
        const char *et = jstr(ev, "type");
        if (cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(j, "parent_tool_use_id")) ||
            !cJSON_GetObjectItemCaseSensitive(j, "parent_tool_use_id")) {
            if (et && !strcmp(et, "content_block_start") && !strcmp(jstr(jpath(ev, "content_block"), "type") ?
                                                                  jstr(jpath(ev, "content_block"), "type") : "", "text"))
                ev_publish(EV_STREAM, t->id, "begin", NULL);
            else if (et && !strcmp(et, "content_block_delta") && jstr(jpath(ev, "delta"), "type") &&
                     !strcmp(jstr(jpath(ev, "delta"), "type"), "text_delta"))
                ev_publish(EV_STREAM, t->id, "append", jstr(jpath(ev, "delta"), "text"));
        }
    } else if (!strcmp(type, "control_response")) {
        const char *rid = jstr(jpath(j, "response"), "request_id");
        if (t->session.interrupt_tick && rid && !strcmp(rid, t->session.cl.interrupt_req)) t->session.interrupt_acked = TRUE;
    } else if (!strcmp(type, "result") && t->session.interrupt_tick && !t->session.interrupt_acked &&
               !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "is_error"))) {
        /* finished on its own before the (unacknowledged) interrupt landed: a normal turn */
        ev_publish(EV_STREAM, t->id, "commit", NULL);
        t->session.interrupt_tick = 0;
        account_claude_result(t, j);
        thread_log_append(t, line);
        ev_publish(EV_RECORDED, t->id, NULL, j);
        t->session.busy = FALSE;
        ev_publish(EV_TURN_DONE, t->id, NULL, NULL);
        turn_finished(t);
        t->updated = now_unix();
        save_index();
        ev_publish(EV_CHANGED, t->id, NULL, NULL);
    } else if (!strcmp(type, "result") && t->session.interrupt_tick) {
        /* the turn we interrupted: record it as interrupted, not as a failure */
        ev_publish(EV_STREAM, t->id, "commit", NULL);   /* keep the part of the reply that was written */
        t->offer = 1;
        double cost_before = t->cost_total, tok_before = t->tokens_total;
        account_claude_result(t, j);
        char buf[96];
        snprintf(buf, sizeof buf, "Interrupted after %.1fs", (GetTickCount() - t->session.turn_start) / 1000.0);
        cJSON *de = c3_event("done", buf);
        if (t->cost_total > cost_before) cJSON_AddNumberToObject(de, "cost", t->cost_total - cost_before);
        if (t->tokens_total > tok_before) cJSON_AddNumberToObject(de, "tokens", t->tokens_total - tok_before);
        emit_c3(t, de);
        t->session.interrupt_tick = 0;
        t->session.busy = FALSE;
        turn_finished(t);
        t->updated = now_unix();
        save_index();
        ev_publish(EV_CHANGED, t->id, NULL, NULL);
    } else if (!strcmp(type, "assistant") || !strcmp(type, "user") || !strcmp(type, "result")) {
        if (!strcmp(type, "assistant")) {
            claude_context_from_message(t, j);
            const cJSON *blk;   /* a complete text block: the draft's job is done */
            cJSON_ArrayForEach(blk, jpath(j, "message.content"))
                if (jstr(blk, "type") && !strcmp(jstr(blk, "type"), "text")) { ev_publish(EV_STREAM, t->id, "discard", NULL); break; }
        }
        if (!strcmp(type, "result")) {
            ev_publish(EV_STREAM, t->id, "commit", NULL);   /* never lose a half-written reply */
            CsEvent r;   /* how the turn ended: providers/claude_stream */
            cs_result_from(j, &r);
            { char uw[800]; int only = 0; if (as_unchecked(j, uw, sizeof uw, &only) && only) r.is_error = 0; }   /* (an error only for what Auto mode couldn't check isn't one: roadmap 106) */
            t->offer = r.max_turns ? 2 : r.is_error ? 1 : 0;   /* Continue at the turn limit; Retry after an error */
            cs_free(&r, 1);
            char w[1024], f[8];   /* it didn't start, and said why: its process's end says no more (roadmap 84a); the words whole (with no reason, they're how a conversation it no longer has is known) */
            int rf = agent_result_failure(j, w, sizeof w, f, sizeof f);
            if (rf & AR_STARTUP) t->session.start_failed = rf;
            if (rf & AR_ACCOUNT) t->session.allow_switch = 1;   /* sending again, having read why, goes on with it (roadmap 163) */
        }
        thread_log_append(t, line);
        ev_publish(EV_RECORDED, t->id, NULL, j);
        t->updated = now_unix();
        if (!strcmp(type, "result")) {
            account_claude_result(t, j);
            t->session.busy = FALSE;
            ev_publish(EV_TURN_DONE, t->id, NULL, NULL);
            turn_finished(t);
            save_index();
            ev_publish(EV_CHANGED, t->id, NULL, NULL);
        }
        ev_publish(EV_CHANGED, t->id, NULL, NULL);
    }
    cJSON_Delete(j);
}
