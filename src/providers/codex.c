#include "app/c3.h"

/* this file's own functions */
static char *command_text(const cJSON *cmd);
static void remember_item(Thread *t, const char *id, const char *text);
static void codex_item_started(Thread *t, const cJSON *item);
static void codex_item_completed(Thread *t, const cJSON *item);
static void codex_turn_done(Thread *t, const cJSON *params);
static void codex_on_response(Thread *t, int id, const cJSON *j);
static void codex_present_j(Thread *t, const char *method, const cJSON *params);

/* c3code: providers/codex.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- Codex provider: `codex app-server` JSON-RPC over stdio ----------
 * initialize -> initialized -> thread/start | thread/resume -> turn/start per message.
 * Items stream as item/started / item/completed; turns end with turn/completed.
 * Approvals arrive as server->client requests that we answer with a decision.
 * Everything is translated into c3 events ("text", "tool", "tool_result", "done",
 * "error", "info") before it is logged, so replay never needs the codex protocol.
 */

/* The shared protocol core (providers/codex_rpc) builds the messages; this thread's request-id counter goes in and
 * comes back, so ids stay in step with what's in flight. */
int codex_request(Thread *t, const char *method, cJSON *params)
{
    char *pj = params ? cJSON_PrintUnformatted(params) : NULL;   /* through the engine: its request ids, one counter (providers/codex_engine.c) */
    int rid = turn_request(&t->tn, method, pj);
    free(pj);
    cJSON_Delete(params);
    return rid;
}

/* Log + render a c3 event built as a cJSON object (takes ownership). */
const char *err_message(const cJSON *e)
{
    const char *m = jstr(e, "message");
    return m ? m : "unknown error";
}

/* "a.b.c" lookup through nested objects */
const cJSON *jpath(const cJSON *o, const char *path)
{
    char key[64];
    while (o && *path) {
        size_t n = strcspn(path, ".");
        if (n >= sizeof key) return NULL;
        memcpy(key, path, n);
        key[n] = 0;
        o = cJSON_GetObjectItemCaseSensitive(o, key);
        path += n;
        if (*path == '.') path++;
    }
    return o;
}

/* Command text: v2 sends a string, older builds an argv array. */
static char *command_text(const cJSON *cmd)
{
    if (cJSON_IsString(cmd)) return xstrdup(cmd->valuestring);
    if (cJSON_IsArray(cmd)) {
        char *buf = NULL;
        size_t len = 0, cap = 0;
        const cJSON *a;
        cJSON_ArrayForEach(a, cmd) {
            if (!cJSON_IsString(a)) continue;
            if (len) buf_add(&buf, &len, &cap, " ", 1);
            buf_add(&buf, &len, &cap, a->valuestring, strlen(a->valuestring));
        }
        return buf ? buf : xstrdup("");
    }
    return xstrdup("");
}

static void remember_item(Thread *t, const char *id, const char *text)
{
    strncpy(t->session.cx.item_id, id ? id : "", sizeof t->session.cx.item_id - 1);
    t->session.cx.item_id[sizeof t->session.cx.item_id - 1] = 0;
    free(t->item_text);
    t->item_text = xstrdup(text ? text : "");
}

static void codex_item_started(Thread *t, const cJSON *item)
{
    const char *type = jstr(item, "type"), *id = jstr(item, "id");
    if (!type) return;
    if (!strcmp(type, "commandExecution")) {
        char *cmd = command_text(cJSON_GetObjectItemCaseSensitive(item, "command"));
        cJSON *o = c3_event("tool", "");
        cJSON_AddStringToObject(o, "name", "Shell");
        char *body = NULL;
        size_t len = 0, cap = 0;
        add_lines(&body, &len, &cap, cmd, 0, 12);
        cJSON_AddStringToObject(o, "body", body ? body : cmd);
        cJSON_AddStringToObject(o, "lang", "sh");
        emit_c3(t, o);
        remember_item(t, id, cmd);
        free(body);
        free(cmd);
    } else if (!strcmp(type, "fileChange")) {
        const cJSON *changes = cJSON_GetObjectItemCaseSensitive(item, "changes"), *c;
        char *paths = NULL, *diff = NULL;
        size_t pl = 0, pc = 0, dl = 0, dc = 0;
        int n = 0;
        cJSON_ArrayForEach(c, changes) {
            const char *path = jstr(c, "path"), *d = jstr(c, "diff");
            if (path) {
                const char *base = path;
                for (const char *q = path; *q; q++) if (*q == '/' || *q == '\\') base = q + 1;
                if (pl) buf_add(&paths, &pl, &pc, ", ", 2);
                buf_add(&paths, &pl, &pc, base, strlen(base));
            }
            if (d && n < 4) {
                if (dl) buf_add(&diff, &dl, &dc, "\n", 1);
                add_lines(&diff, &dl, &dc, d, 0, 30);
            }
            n++;
        }
        cJSON *o = c3_event("tool", "");
        cJSON_AddStringToObject(o, "name", "Edit");
        cJSON_AddStringToObject(o, "detail", paths ? paths : "");
        if (diff) { cJSON_AddStringToObject(o, "body", diff); cJSON_AddStringToObject(o, "lang", "diff"); }
        emit_c3(t, o);
        remember_item(t, id, paths ? paths : "files");
        free(paths);
        free(diff);
    } else if (!strcmp(type, "mcpToolCall")) {
        char name[160], detail[200];
        snprintf(name, sizeof name, "%s \xC2\xB7 %s", jstr(item, "server") ? jstr(item, "server") : "mcp",
                 jstr(item, "tool") ? jstr(item, "tool") : "tool");
        char *args = cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(item, "arguments"));
        first_line(args ? args : "", detail, sizeof detail, 140);
        cJSON *o = c3_event("tool", "");
        cJSON_AddStringToObject(o, "name", name);
        cJSON_AddStringToObject(o, "detail", detail);
        emit_c3(t, o);
        if (args) cJSON_free(args);
    } else if (!strcmp(type, "webSearch")) {   /* by its action (roadmap 81): a search, a page opened, text found in a page */
        const cJSON *ac = cJSON_GetObjectItemCaseSensitive(item, "action");
        const char *at = jstr(ac, "type"), *url = jstr(ac, "url"), *pat = jstr(ac, "pattern");
        char d[1200];
        BOOL fetch = at && (!strcmp(at, "openPage") || !strcmp(at, "findInPage")) && url && *url;
        if (fetch && !strcmp(at, "findInPage") && pat && *pat) snprintf(d, sizeof d, "'%.300s' in %.800s", pat, url);
        else if (fetch) snprintf(d, sizeof d, "%.1000s", url);
        else snprintf(d, sizeof d, "%.1000s", jstr(item, "query") ? jstr(item, "query") : "");
        cJSON *o = c3_event("tool", "");
        cJSON_AddStringToObject(o, "name", fetch ? "WebFetch" : "WebSearch");
        cJSON_AddStringToObject(o, "detail", d);
        emit_c3(t, o);
    } else if (!strcmp(type, "imageView")) {   /* an image it viewed (roadmap 81): its path, a link that opens it */
        cJSON *o = c3_event("tool", "");
        cJSON_AddStringToObject(o, "name", "ViewImage");
        cJSON_AddStringToObject(o, "detail", jstr(item, "path") ? jstr(item, "path") : "");
        cJSON_AddBoolToObject(o, "path", 1);
        emit_c3(t, o);
    }
}

static void codex_item_completed(Thread *t, const cJSON *item)
{
    const char *type = jstr(item, "type"), *status = jstr(item, "status");
    if (!type) return;
    BOOL declined = status && !strcmp(status, "declined");
    BOOL failed = status && !strcmp(status, "failed");
    char buf[400];
    if (!strcmp(type, "reasoning")) {
        /* always logged; shown only while "Show reasoning" is on */
        char *rb = NULL;
        size_t len = 0, cap = 0;
        const cJSON *sv;
        const cJSON *parts = cJSON_GetObjectItemCaseSensitive(item, "summary");
        if (!cJSON_GetArraySize(parts)) parts = cJSON_GetObjectItemCaseSensitive(item, "content");   /* a local model's: its reasoning as text, no summary (roadmap 102) */
        cJSON_ArrayForEach(sv, parts) {
            if (!cJSON_IsString(sv) || !*sv->valuestring) continue;
            if (len) buf_add(&rb, &len, &cap, "\n\n", 2);
            buf_add(&rb, &len, &cap, sv->valuestring, strlen(sv->valuestring));
        }
        if (rb && len) emit_c3(t, c3_event("reasoning", rb));
        free(rb);
    } else if (!strcmp(type, "exitedReviewMode")) {   /* its review (roadmap 75a): as its reply, under a heading */
        const char *rv = jstr(item, "review");
        size_t L = strlen(rv ? rv : "") + 260;
        char *m = malloc(L);
        if (m) {
            snprintf(m, L, "### Codex's review of %s\n\n%s", t->tn.review_of[0] ? t->tn.review_of : "the changes", rv && *rv ? rv : "It found nothing to say.");
            emit_c3(t, c3_event("text", m));
            free(m);
        }
    } else if (!strcmp(type, "agentMessage")) {
        ev_publish(EV_STREAM, t->id, "discard", NULL);   /* replaced by the complete message */
        t->session.cx.stream_item[0] = 0;
        const char *text = jstr(item, "text");
        if (text && *text) emit_c3(t, c3_event("text", text));
    } else if (!strcmp(type, "commandExecution") && cx_cmd_background(&t->tn.cx, jstr(item, "id"))) {
        /* one that outlived its turn (roadmap 98): its end is said as its task's (engine/turn), not as a step */
    } else if (!strcmp(type, "commandExecution")) {
        const cJSON *code = cJSON_GetObjectItemCaseSensitive(item, "exitCode");
        const char *outp = jstr(item, "aggregatedOutput");
        int lines = 0;
        for (const char *q = outp ? outp : ""; *q; q++) if (*q == '\n') lines++;
        char first[200];
        first_line(outp ? outp : "", first, sizeof first, 140);
        if (declined) snprintf(buf, sizeof buf, "Declined");
        else if (cJSON_IsNumber(code) && code->valueint != 0)
            snprintf(buf, sizeof buf, "exit %d%s%s", code->valueint, *first ? "  \xC2\xB7  " : "", first);
        else if (*first)
            snprintf(buf, sizeof buf, lines > 1 ? "%s   (+%d lines)" : "%s", first, lines - 1);
        else snprintf(buf, sizeof buf, failed ? "Failed" : "Done");
        cJSON *o = c3_event("tool_result", buf);
        if (declined || failed || (cJSON_IsNumber(code) && code->valueint != 0)) cJSON_AddBoolToObject(o, "error", 1);
        emit_c3(t, o);
    } else if (!strcmp(type, "fileChange")) {
        cJSON *o = c3_event("tool_result", declined ? "Declined" : failed ? "Failed to apply" : "Applied");
        if (declined || failed) cJSON_AddBoolToObject(o, "error", 1);
        emit_c3(t, o);
    } else if (!strcmp(type, "mcpToolCall")) {
        const cJSON *err = cJSON_GetObjectItemCaseSensitive(item, "error");
        char *res = cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(item, "result"));
        char first[200];
        first_line(err ? err_message(err) : (res ? res : "Done"), first, sizeof first, 140);
        cJSON *o = c3_event("tool_result", first);
        if (err || failed) cJSON_AddBoolToObject(o, "error", 1);
        emit_c3(t, o);
        if (res) cJSON_free(res);
    }
}

static void codex_turn_done(Thread *t, const cJSON *params)
{
    ev_publish(EV_STREAM, t->id, "commit", NULL);
    t->session.cx.stream_item[0] = 0;
    {
        const char *st = jstr(jpath(params, "turn"), "status");
        t->offer = st && (!strcmp(st, "failed") || !strcmp(st, "interrupted")) ? 1 : 0;
    }
    const cJSON *turn = cJSON_GetObjectItemCaseSensitive(params, "turn");
    const char *status = jstr(turn, "status");
    double secs = (GetTickCount() - t->session.turn_start) / 1000.0;
    char buf[300];
    if (status && !strcmp(status, "failed")) {
        snprintf(buf, sizeof buf, "Turn failed: %s", err_message(cJSON_GetObjectItemCaseSensitive(turn, "error")));
        emit_c3(t, c3_event("error", buf));
    } else {
        const cJSON *tok = jpath(params, "usage.totalTokens");
        if (!tok) tok = jpath(turn, "usage.totalTokens");
        if (!tok) tok = jpath(params, "usage.total_tokens");
        if (cJSON_IsNumber(tok))
            snprintf(buf, sizeof buf, "%s in %.1fs  \xC2\xB7  %.0f tokens",
                     status && !strcmp(status, "interrupted") ? "Interrupted" : "Done", secs, tok->valuedouble);
        else
            snprintf(buf, sizeof buf, "%s in %.1fs", status && !strcmp(status, "interrupted") ? "Interrupted" : "Done", secs);
        cJSON *de = c3_event("done", buf);
        if (t->tokens_total > t->tokens_at_turn_start)   /* what this turn used, for the usage overview */
            cJSON_AddNumberToObject(de, "tokens", t->tokens_total - t->tokens_at_turn_start);
        if (t->session.cx.in > t->session.cx.in0 || t->session.cx.cached > t->session.cx.cached0) {   /* and the breakdown, for cost and cache insights */
            cJSON_AddNumberToObject(de, "in", t->session.cx.in - t->session.cx.in0);
            cJSON_AddNumberToObject(de, "cached", t->session.cx.cached - t->session.cx.cached0);
            cJSON_AddNumberToObject(de, "cache_write", t->session.cx.cache_write - t->session.cx.cache_write0);
            cJSON_AddNumberToObject(de, "out", t->session.cx.out - t->session.cx.out0);
            cJSON_AddStringToObject(de, "model", t->model[0] ? t->model : t->model_sel);
        }
        emit_c3(t, de);
    }
    t->session.busy = FALSE;
    t->session.cx.turn_id[0] = 0;
    t->session.interrupt_tick = 0;
    turn_finished(t);
    if (t->session.approval_id) { cJSON_Delete(t->session.approval_id); t->session.approval_id = NULL; ev_publish(EV_APPROVAL, t->id, NULL, NULL); }
    ev_publish(EV_TURN_DONE, t->id, NULL, NULL);
    save_index();
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

static void codex_on_response(Thread *t, int id, const cJSON *j)   /* answers to the desktop's own requests (the engine owns the rest) */
{
    const cJSON *err = cJSON_GetObjectItemCaseSensitive(j, "error");
    const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "result");
    if (id == t->session.cx.rpc_models && t->session.cx.rpc_models) {
        t->session.cx.rpc_models = 0;
        const cJSON *data = cJSON_GetObjectItemCaseSensitive(res, "data"), *m;
        if (!err && cJSON_IsArray(data) && cJSON_GetArraySize(data) > 0) {
            g_ncx = 0;
            cJSON_ArrayForEach(m, data) {
                const char *slug = jstr(m, "model") ? jstr(m, "model") : jstr(m, "id");
                if (!slug || g_ncx >= MAX_CX_MODELS) continue;
                CxModel *c = &g_cx[g_ncx++];
                memset(c, 0, sizeof *c);
                c->hidden = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(m, "hidden"));
                const cJSON *cyv;
                cJSON_ArrayForEach(cyv, jpath(m, "availableAccessPrograms.cyber"))
                    if (cJSON_IsString(cyv) && c->ncyber < 4) strncpy(c->cyber[c->ncyber++], cyv->valuestring, 15);
                strncpy(c->model, slug, sizeof c->model - 1);
                strncpy(c->name, jstr(m, "displayName") ? jstr(m, "displayName") : slug, sizeof c->name - 1);
                if (jstr(m, "description")) strncpy(c->desc, jstr(m, "description"), sizeof c->desc - 1);
                if (jstr(m, "defaultReasoningEffort")) strncpy(c->def_effort, jstr(m, "defaultReasoningEffort"), sizeof c->def_effort - 1);
                const cJSON *tv;   /* its fast tier, in its words (roadmap 89) */
                cJSON_ArrayForEach(tv, cJSON_GetObjectItemCaseSensitive(m, "serviceTiers"))
                    if (fast_codex_is_fast(jstr(tv, "id"))) snprintf(c->fast, sizeof c->fast, "%s", jstr(tv, "description") ? jstr(tv, "description") : jstr(tv, "name") ? jstr(tv, "name") : "faster");
                c->fast_default = fast_codex_is_fast(jstr(m, "defaultServiceTier"));
                c->is_default = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(m, "isDefault"));
                const cJSON *e;
                cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(m, "supportedReasoningEfforts")) {
                    const char *ev = jstr(e, "reasoningEffort");
                    if (!ev || c->neff >= MAX_CX_EFFORTS) continue;
                    strncpy(c->eff[c->neff], ev, sizeof c->eff[0] - 1);
                    if (jstr(e, "description")) strncpy(c->effdesc[c->neff], jstr(e, "description"), sizeof c->effdesc[0] - 1);
                    c->neff++;
                }
            }
            save_index();
            ev_publish(EV_CHANGED, t->id, NULL, NULL);
        }
    }
}

void approval_answer(Thread *t, int choice)   /* 0 allow, 1 allow for session, 2 deny: any agent */
{
    if (!t || !t->session.approval_id) return;
    if (t->session.q_kind) { q_button(t, choice); return; }   /* a Cursor question or plan */
    if (t->provider == PROV_CODEX && t->tn.appr.id && t->tn.appr.codex_plan) {   /* Codex's plan (roadmap 80): implement it (the mode before Plan, then "Implement the plan."), or keep planning */
        char *words = NULL;
        if (choice == 2 && t == g_cur && g_input) {   /* what you've written in the message box goes as your next message, still in Plan mode */
            int n = GetWindowTextLengthW(g_input);
            wchar_t *wb = calloc((size_t)n + 1, sizeof *wb);
            if (wb) { GetWindowTextW(g_input, wb, n + 1); words = wide_to_utf8(wb); free(wb); }
            if (words && *words) SetWindowTextW(g_input, L"");
        }
        turn_answer(&t->tn, choice);
        cJSON_Delete(t->session.approval_id);
        t->session.approval_id = NULL;
        if (choice == 2) {
            log_c3(t, "info", words && *words ? "Kept planning: your words go to Codex." : "Kept planning: Codex stays in Plan mode. Say what you'd change in your next message.");
            ev_publish(EV_APPROVAL, t->id, NULL, NULL);
            if (words && *words) send_text(t, words, NULL, NULL);
        } else {
            int b = t->mode_before_plan > 0 && t->mode_before_plan - 1 != 4 ? t->mode_before_plan - 1 : 1;
            char *mn = wide_to_utf8(mode_name(PROV_CODEX, b)), said[200];
            snprintf(said, sizeof said, "Implementing the plan: back to %s mode.", mn ? mn : "auto");
            free(mn);
            t->mode = b;
            t->mode_before_plan = 0;
            save_index();
            if (g_mode_switch) g_mode_switch(t);   /* in place: its next turn says Default, with the mode's sandbox (ui/model_menus.c) */
            ev_publish(EV_CHANGED, t->id, NULL, NULL);   /* (the mode picker shows it) */
            log_c3(t, "info", said);
            ev_publish(EV_APPROVAL, t->id, NULL, NULL);
            send_text(t, "Implement the plan.", NULL, NULL);
        }
        free(words);
        return;
    }
    if (t->provider == PROV_CLAUDE && t->tn.appr.id && t->tn.appr.plan) {   /* Claude's plan (roadmap 40a) */
        char said[700], *words = NULL;
        if (choice == 2) {   /* keep planning: what you've written in the message box goes with it */
            if (t == g_cur && g_input) {
                int n = GetWindowTextLengthW(g_input);
                wchar_t *wb = calloc((size_t)n + 1, sizeof *wb);
                if (wb) { GetWindowTextW(g_input, wb, n + 1); words = wide_to_utf8(wb); free(wb); }
                if (words && *words) SetWindowTextW(g_input, L"");
            }
            const char *w = words && *words ? words : "The user wants to keep planning before you start. Ask what they'd change.";
            turn_answer_why(&t->tn, 2, w);
            if (words && *words) snprintf(said, sizeof said, "Sent the plan back to keep planning: %.600s", words);
            else snprintf(said, sizeof said, "Sent the plan back to keep planning.");
        } else {
            if (choice == 1 && t->tn.appr.plan_mode[0]) snprintf(said, sizeof said, "Plan approved; Claude Code will %s from here.", plan_mode_words(t->tn.appr.plan_mode));
            else snprintf(said, sizeof said, "Plan approved.");
            turn_answer(&t->tn, choice == 1 && t->tn.appr.plan_mode[0] ? 1 : 0);
        }
        free(words);
        cJSON_Delete(t->session.approval_id);
        t->session.approval_id = NULL;
        log_c3(t, "info", said);
        ev_publish(EV_APPROVAL, t->id, NULL, NULL);
        return;
    }
    static const char *labels[] = { "Approved", "Approved for the rest of this session", "Declined" };
    if (t->provider == PROV_CLAUDE && choice == 1) labels[1] = "Approved, and Claude Code's own rule for it added";   /* (Claude's "always": the rule it suggested) */
    else labels[1] = "Approved for the rest of this session";
    if (t->provider == PROV_CODEX && t->tn.appr.id && t->tn.appr.mcp && choice == 1)   /* an MCP tool's run (roadmap 79) */
        labels[1] = t->tn.appr.no_always ? "Approved" : "Approved: Codex won't ask again for this tool in this thread";
    const ProviderOps *ops = provider_ops(t->provider);
    if (ops->answer) ops->answer(t, choice);   /* providers/provider_ops.c */
    cJSON_Delete(t->session.approval_id);
    t->session.approval_id = NULL;
    log_c3(t, "info", labels[choice]);
    ev_publish(EV_APPROVAL, t->id, NULL, NULL);
}

/* Codex's notifications: how each looks (items, the reply as it streams, token figures, compactions, a turn's start and
 * end, errors). Presentation only: the protocol is the turn engine's (engine/turn), the desktop's side of it in
 * providers/codex_engine.c. */
static void codex_present_j(Thread *t, const char *method, const cJSON *params)
{
        if (!strcmp(method, "item/started")) codex_item_started(t, cJSON_GetObjectItemCaseSensitive(params, "item"));
        else if (!strcmp(method, "item/completed")) codex_item_completed(t, cJSON_GetObjectItemCaseSensitive(params, "item"));
        else if (!strcmp(method, "thread/compacted") || (!strcmp(method, "item/completed") &&
                 jstr(cJSON_GetObjectItemCaseSensitive(params, "item"), "type") && !strcmp(jstr(cJSON_GetObjectItemCaseSensitive(params, "item"), "type"), "contextCompaction"))) {
            if (t->session.compacting) {
                t->session.compacting = FALSE;
                t->ctx_used = 0;
                log_c3(t, "info", "Conversation compacted: earlier turns are now a summary, so there's room to continue.");
                if (!t->session.cx.turn_id[0]) { t->session.busy = FALSE; ev_publish(EV_CHANGED, t->id, NULL, NULL); ev_publish(EV_CHANGED, t->id, NULL, NULL); }   /* no turn around it */
            }
        }
        else if (!strcmp(method, "item/agentMessage/delta")) {
            const char *item = jstr(params, "itemId");
            if (item && t->session.cx.stream_item[0] && strcmp(item, t->session.cx.stream_item)) ev_publish(EV_STREAM, t->id, "commit", NULL);   /* a new message */
            if (item && strcmp(item, t->session.cx.stream_item)) {
                ev_publish(EV_STREAM, t->id, "begin", NULL);
                snprintf(t->session.cx.stream_item, sizeof t->session.cx.stream_item, "%s", item);
            }
            ev_publish(EV_STREAM, t->id, "append", jstr(params, "delta"));   /* appending begins one if needed */
        }
        else if (!strcmp(method, "thread/tokenUsage/updated")) {
            const cJSON *tot = jpath(params, "tokenUsage.total.totalTokens");
            if (cJSON_IsNumber(tot)) t->tokens_total = tot->valuedouble;   /* running per-thread total */
            const cJSON *tb = jpath(params, "tokenUsage.total");   /* the breakdown, for cost and cache insights */
            const cJSON *v1 = cJSON_GetObjectItemCaseSensitive(tb, "inputTokens"), *v2 = cJSON_GetObjectItemCaseSensitive(tb, "cachedInputTokens"),
                        *v3 = cJSON_GetObjectItemCaseSensitive(tb, "cacheWriteInputTokens"), *v4 = cJSON_GetObjectItemCaseSensitive(tb, "outputTokens");
            if (cJSON_IsNumber(v1)) t->session.cx.in = v1->valuedouble;
            if (cJSON_IsNumber(v2)) t->session.cx.cached = v2->valuedouble;
            if (cJSON_IsNumber(v3)) t->session.cx.cache_write = v3->valuedouble;
            if (cJSON_IsNumber(v4)) t->session.cx.out = v4->valuedouble;
            const cJSON *last = jpath(params, "tokenUsage.last.totalTokens"), *win = jpath(params, "tokenUsage.modelContextWindow");
            if (cJSON_IsNumber(last)) t->ctx_used = last->valuedouble;     /* the latest request = what's in context */
            if (cJSON_IsNumber(win) && win->valuedouble > 0) t->ctx_window = win->valuedouble;
        } else if (!strcmp(method, "turn/started")) {
            const char *turn = jstr(jpath(params, "turn"), "id");
            if (turn) { strncpy(t->session.cx.turn_id, turn, sizeof t->session.cx.turn_id - 1); t->session.cx.turn_id[sizeof t->session.cx.turn_id - 1] = 0; }
        } else if (!strcmp(method, "turn/completed")) codex_turn_done(t, params);
        else if (!strcmp(method, "error") && !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(params, "willRetry"))) {   /* (one it retries is the working line's: roadmap 42a) */
            char buf[400];
            snprintf(buf, sizeof buf, "Codex error: %s", err_message(cJSON_GetObjectItemCaseSensitive(params, "error")));
            emit_c3(t, c3_event("error", buf));
        }
        t->updated = now_unix();
        ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

void codex_response_line(Thread *t, int id, const char *line)   /* an answer to one of the desktop's own requests (the engine's path) */
{
    cJSON *j = line ? cJSON_Parse(line) : NULL;
    if (j) { codex_on_response(t, id, j); cJSON_Delete(j); }
}

void codex_present(Thread *t, const char *line)   /* a raw line: shown, if it's a notification */
{
    cJSON *j = cJSON_Parse(line);
    if (!j) return;
    const char *method = jstr(j, "method"), *tid = jstr(cJSON_GetObjectItemCaseSensitive(j, "params"), "threadId");
    if (tid && t->tn.cx.thread[0] && strcmp(tid, t->tn.cx.thread)) method = NULL;   /* another thread's: a subagent's, listed as a task (roadmap 93) */
    if (method && !cJSON_GetObjectItemCaseSensitive(j, "id")) codex_present_j(t, method, cJSON_GetObjectItemCaseSensitive(j, "params"));
    cJSON_Delete(j);
}

