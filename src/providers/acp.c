#include "app/c3.h"

/* this file's own functions */
static int acp_request(Thread *t, const char *method, cJSON *params);
static void acp_read_choices(const cJSON *opts, AcpChoice *list, int cap, int *n);
static void acp_catalog_update(Thread *t, const cJSON *res);
static const char *acp_kind_label(const char *kind);
static char *acp_diff_text(const cJSON *content, const char **path_out);
static int acp_tool_index(Thread *t, const char *id, BOOL create);
static void acp_tool_call(Thread *t, const cJSON *u);
static void acp_tool_update(Thread *t, const cJSON *u);
static void acp_turn_done(Thread *t, const char *stop, const cJSON *err);

/* c3code: providers/acp.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- ACP provider: Grok Build (`grok agent stdio`) and OpenCode (`opencode acp`) ----------
 * JSON-RPC 2.0 over stdio, protocol version 1:
 *   initialize -> session/new | session/load | session/resume -> session/prompt per message.
 * The agent streams session/update notifications (message and thought chunks, tool calls,
 * plans, usage) and asks session/request_permission before risky tools. The prompt's response
 * (stopReason) ends the turn. Everything is translated into c3 events before it is logged.
 */

/* The shared protocol core (providers/acp_rpc) builds the messages; the request-id counter goes in and comes back.
 * acp_send adds "jsonrpc" itself, so the core's is dropped first. */
static int acp_request(Thread *t, const char *method, cJSON *params)
{
    char *pj = params ? cJSON_PrintUnformatted(params) : NULL;   /* through the engine: its ids, one counter (providers/acp_engine.c) */
    int rid = turn_request(&t->tn, method, pj);
    free(pj);
    cJSON_Delete(params);
    return rid;
}

void acp_respond(Thread *t, const cJSON *id, cJSON *result)
{
    char *ij = cJSON_PrintUnformatted(id), *rj = result ? cJSON_PrintUnformatted(result) : NULL;   /* through the engine */
    turn_respond(&t->tn, ij, rj);
    free(ij); free(rj);
    cJSON_Delete(result);
}

void acp_respond_error(Thread *t, const cJSON *id, int code, const char *message)
{
    char *ij = cJSON_PrintUnformatted(id);   /* through the engine */
    turn_respond_error(&t->tn, ij, code, message);
    free(ij);
}

/* Read config options / modes into the provider's catalogue. */
static void acp_read_choices(const cJSON *opts, AcpChoice *list, int cap, int *n)
{
    const cJSON *o;
    *n = 0;
    cJSON_ArrayForEach(o, opts) {
        const cJSON *nested = cJSON_GetObjectItemCaseSensitive(o, "options");
        if (cJSON_IsArray(nested)) {   /* a group of options */
            const cJSON *g;
            cJSON_ArrayForEach(g, nested) {
                if (*n >= cap || !jstr(g, "value")) continue;
                AcpChoice *c = &list[(*n)++];
                snprintf(c->id, sizeof c->id, "%s", jstr(g, "value"));
                snprintf(c->name, sizeof c->name, "%s", jstr(g, "name") ? jstr(g, "name") : jstr(g, "value"));
                snprintf(c->desc, sizeof c->desc, "%s", jstr(g, "description") ? jstr(g, "description") : "");
            }
            continue;
        }
        const char *id = jstr(o, "value") ? jstr(o, "value") : jstr(o, "id");
        if (*n >= cap || !id) continue;
        AcpChoice *c = &list[(*n)++];
        snprintf(c->id, sizeof c->id, "%s", id);
        snprintf(c->name, sizeof c->name, "%s", jstr(o, "name") ? jstr(o, "name") : id);
        snprintf(c->desc, sizeof c->desc, "%s", jstr(o, "description") ? jstr(o, "description") : "");
    }
}

static void acp_catalog_update(Thread *t, const cJSON *res)
{
    AcpCatalog *c = &g_acp[t->provider];
    const cJSON *opts = cJSON_GetObjectItemCaseSensitive(res, "configOptions"), *o;
    BOOL changed = FALSE;
    cJSON_ArrayForEach(o, opts) {
        const char *cat = jstr(o, "category"), *id = jstr(o, "id"), *cur = jstr(o, "currentValue");
        if (!cat || !id) continue;
        const cJSON *choices = cJSON_GetObjectItemCaseSensitive(o, "options");
        if (!strcmp(cat, "model")) {
            snprintf(c->model_cfg, sizeof c->model_cfg, "%s", id);
            acp_read_choices(choices, c->models, ACP_MAX_MODELS, &c->nmodels);
            snprintf(c->model_cur, sizeof c->model_cur, "%s", cur ? cur : "");
            changed = TRUE;
        } else if (!strcmp(cat, "thought_level")) {
            snprintf(c->thought_cfg, sizeof c->thought_cfg, "%s", id);
            acp_read_choices(choices, c->thoughts, 12, &c->nthoughts);
            snprintf(c->thought_cur, sizeof c->thought_cur, "%s", cur ? cur : "");
            changed = TRUE;
        } else if (!strcmp(cat, "mode")) {
            snprintf(c->mode_cfg, sizeof c->mode_cfg, "%s", id);
            acp_read_choices(choices, c->modes, 16, &c->nmodes);
            snprintf(c->mode_cur, sizeof c->mode_cur, "%s", cur ? cur : "");
            c->modes_via_cfg = TRUE;
            changed = TRUE;
        }
    }
    const cJSON *modes = cJSON_GetObjectItemCaseSensitive(res, "modes");   /* session modes (if not a config option) */
    if (modes && !c->modes_via_cfg) {
        acp_read_choices(cJSON_GetObjectItemCaseSensitive(modes, "availableModes"), c->modes, 16, &c->nmodes);
        snprintf(c->mode_cur, sizeof c->mode_cur, "%s", jstr(modes, "currentModeId") ? jstr(modes, "currentModeId") : "");
        changed = TRUE;
    }
    if (changed) { save_index(); ev_publish(EV_CHANGED, t->id, NULL, NULL); }
}

/* Apply the thread's chosen model / reasoning level / mode to the live session. */
void acp_apply_choices(Thread *t)
{
    if (!t->session.acp.ready || !t->session.id[0]) return;
    AcpCatalog *c = &g_acp[t->provider];
    const char *cfgs[2] = { c->model_cfg, c->thought_cfg }, *vals[2] = { t->model_sel, t->effort_sel };
    const char *curs[2] = { c->model_cur, c->thought_cur };
    for (int i = 0; i < 2; i++) {
        if (!cfgs[i][0] || !vals[i][0] || !strcmp(vals[i], curs[i])) continue;
        cJSON *p = cJSON_CreateObject();
        cJSON_AddStringToObject(p, "sessionId", t->session.id);
        cJSON_AddStringToObject(p, "configId", cfgs[i]);
        cJSON_AddStringToObject(p, "value", vals[i]);
        acp_request(t, "session/set_config_option", p);
        snprintf(i == 0 ? c->model_cur : c->thought_cur, 64, "%s", vals[i]);
    }
    if (t->acp_mode[0] && strcmp(t->acp_mode, c->mode_cur)) {
        cJSON *p = cJSON_CreateObject();
        cJSON_AddStringToObject(p, "sessionId", t->session.id);
        if (c->modes_via_cfg) {
            cJSON_AddStringToObject(p, "configId", c->mode_cfg);
            cJSON_AddStringToObject(p, "value", t->acp_mode);
            acp_request(t, "session/set_config_option", p);
        } else {
            cJSON_AddStringToObject(p, "modeId", t->acp_mode);
            acp_request(t, "session/set_mode", p);
        }
        snprintf(c->mode_cur, sizeof c->mode_cur, "%s", t->acp_mode);
    }
}

void acp_thought_flush(Thread *t)   /* thought chunks so far become one reasoning block */
{
    if (!t->session.acp.thought_len) return;
    t->session.acp.thought[t->session.acp.thought_len] = 0;
    emit_c3(t, c3_event("reasoning", t->session.acp.thought));
    t->session.acp.thought_len = 0;
}

static const char *acp_kind_label(const char *kind)
{
    static const struct { const char *k, *label; } map[] = {
        { "execute", "Shell" }, { "edit", "Edit" }, { "read", "Read" }, { "search", "Search" }, { "fetch", "Fetch" },
        { "delete", "Delete" }, { "move", "Move" }, { "think", "Think" }, { "switch_mode", "Mode" },
    };
    for (size_t i = 0; kind && i < sizeof map / sizeof map[0]; i++) if (!strcmp(kind, map[i].k)) return map[i].label;
    return "Tool";
}

/* A diff tool-content block as "-old / +new" lines. */
static char *acp_diff_text(const cJSON *content, const char **path_out)
{
    const cJSON *c;
    char *b = NULL;
    size_t l = 0, cap = 0;
    cJSON_ArrayForEach(c, content) {
        const char *ty = jstr(c, "type");
        if (!ty || strcmp(ty, "diff")) continue;
        if (path_out && !*path_out) *path_out = jstr(c, "path");
        const char *o = jstr(c, "oldText"), *n = jstr(c, "newText");
        if (o && *o) add_lines(&b, &l, &cap, o, '-', 20);
        if (n) add_lines(&b, &l, &cap, n, '+', 20);
    }
    return b;
}

static int acp_tool_index(Thread *t, const char *id, BOOL create)
{
    for (int i = 0; i < t->session.acp.ntools; i++) if (!strcmp(t->session.acp.tools[i].id, id)) return i;
    if (!create || t->session.acp.ntools >= 48) return -1;
    int i = t->session.acp.ntools++;
    memset(&t->session.acp.tools[i], 0, sizeof t->session.acp.tools[i]);
    snprintf(t->session.acp.tools[i].id, sizeof t->session.acp.tools[i].id, "%s", id);
    return i;
}

static void acp_tool_call(Thread *t, const cJSON *u)
{
    acp_thought_flush(t);
    ev_publish(EV_STREAM, t->id, "commit", NULL);   /* text written before the tool is a message of its own */
    const char *id = jstr(u, "toolCallId"), *kind = jstr(u, "kind"), *title = jstr(u, "title");
    int ti = acp_tool_index(t, id ? id : "", TRUE);
    if (ti >= 0 && kind) snprintf(t->session.acp.tools[ti].kind, sizeof t->session.acp.tools[ti].kind, "%s", kind);
    cJSON *o = c3_event("tool", "");
    cJSON_AddStringToObject(o, "name", acp_kind_label(kind));
    cJSON_AddStringToObject(o, "detail", title ? title : "");
    const char *path = NULL;
    char *diff = acp_diff_text(cJSON_GetObjectItemCaseSensitive(u, "content"), &path);
    const char *cmd = jstr(jpath(u, "rawInput"), "command");
    if (diff) {
        cJSON_AddStringToObject(o, "body", diff);
        cJSON_AddStringToObject(o, "lang", "diff");
        if (ti >= 0) t->session.acp.tools[ti].diff_shown = TRUE;
    } else if (kind && !strcmp(kind, "execute") && cmd) {
        cJSON_AddStringToObject(o, "body", cmd);
        cJSON_AddStringToObject(o, "lang", "sh");
    }
    emit_c3(t, o);
    free(diff);
}

static void acp_tool_update(Thread *t, const cJSON *u)
{
    const char *id = jstr(u, "toolCallId"), *status = jstr(u, "status");
    int ti = acp_tool_index(t, id ? id : "", FALSE);
    const cJSON *content = cJSON_GetObjectItemCaseSensitive(u, "content");
    const char *path = NULL;
    char *diff = acp_diff_text(content, &path);
    if (diff && (ti < 0 || !t->session.acp.tools[ti].diff_shown)) {   /* the change arrived with the update: show it under the tool */
        cJSON *o = c3_event("tool_body", "");
        cJSON_AddStringToObject(o, "body", diff);
        cJSON_AddStringToObject(o, "lang", "diff");
        emit_c3(t, o);
        if (ti >= 0) t->session.acp.tools[ti].diff_shown = TRUE;
    }
    free(diff);
    if (!status || (strcmp(status, "completed") && strcmp(status, "failed"))) return;
    /* the result: first line of any text output */
    const char *text = NULL;
    const cJSON *c;
    cJSON_ArrayForEach(c, content) {
        const char *ty = jstr(c, "type");
        if (ty && !strcmp(ty, "content") && jstr(jpath(c, "content"), "text")) { text = jstr(jpath(c, "content"), "text"); break; }
    }
    char line[200], summary[260];
    if (text && *text) {
        int lines = 0;
        for (const char *q = text; *q; q++) if (*q == '\n') lines++;
        first_line(text, line, sizeof line, 140);
        if (lines > 1) snprintf(summary, sizeof summary, "%s   (+%d lines)", line, lines);
        else snprintf(summary, sizeof summary, "%s", line);
    } else snprintf(summary, sizeof summary, "%s", !strcmp(status, "failed") ? "Failed" : "Done");
    cJSON *o = c3_event("tool_result", summary);
    if (!strcmp(status, "failed")) cJSON_AddBoolToObject(o, "error", 1);
    emit_c3(t, o);
}

static void acp_turn_done(Thread *t, const char *stop, const cJSON *err)
{
    acp_thought_flush(t);
    ev_publish(EV_STREAM, t->id, "commit", NULL);
    if (t->session.acp.plan && t->session.acp.plan_dirty) {   /* the plan as it stands at the end of the turn */
        cJSON *o = c3_event("plan", "");
        cJSON_AddItemToObject(o, "entries", cJSON_Duplicate(t->session.acp.plan, 1));
        emit_c3(t, o);
        t->session.acp.plan_dirty = FALSE;
    }
    double secs = (GetTickCount() - t->session.turn_start) / 1000.0;
    char buf[300];
    t->offer = err || (stop && !strcmp(stop, "cancelled")) ? 1
             : stop && (!strcmp(stop, "max_tokens") || !strcmp(stop, "max_turn_requests")) ? 2 : 0;
    if (err) {
        snprintf(buf, sizeof buf, "%s error: %s", k_prov_names_a[t->provider], err_message(err));
        emit_c3(t, c3_event("error", buf));
    } else {
        const char *what = !stop || !strcmp(stop, "end_turn") ? "Done"
                         : !strcmp(stop, "cancelled") ? "Interrupted"
                         : !strcmp(stop, "max_tokens") ? "Stopped at the token limit"
                         : !strcmp(stop, "max_turn_requests") ? "Stopped at the step limit"
                         : !strcmp(stop, "refusal") ? "The agent declined to continue" : "Stopped";
        snprintf(buf, sizeof buf, "%s %s %.1fs", what, !strcmp(what, "Done") || !strcmp(what, "Interrupted") ? "in" : "after", secs);
        cJSON *de = c3_event("done", buf);
        if (t->cost_total > t->cost_at_turn_start) cJSON_AddNumberToObject(de, "cost", t->cost_total - t->cost_at_turn_start);
        emit_c3(t, de);
    }
    t->session.acp.prompt_rpc = 0;
    t->session.busy = FALSE;
    t->session.interrupt_tick = 0;
    if (t->session.approval_id) { cJSON_Delete(t->session.approval_id); t->session.approval_id = NULL; ev_publish(EV_APPROVAL, t->id, NULL, NULL); }
    q_clear(t);
    turn_finished(t);
    ev_publish(EV_TURN_DONE, t->id, NULL, NULL);
    t->updated = now_unix();
    save_index();
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

void acp_on_update(Thread *t, const cJSON *u)
{
    const char *kind = jstr(u, "sessionUpdate");
    if (!kind || t->session.acp.loading) return;   /* during session/load the agent replays history we already have */
    const cJSON *content = cJSON_GetObjectItemCaseSensitive(u, "content");
    if (!strcmp(kind, "agent_message_chunk")) {
        acp_thought_flush(t);
        if (jstr(content, "type") && !strcmp(jstr(content, "type"), "text")) ev_publish(EV_STREAM, t->id, "append", jstr(content, "text"));
    } else if (!strcmp(kind, "agent_thought_chunk")) {
        const char *tx = jstr(content, "text");
        if (tx) {
            buf_add(&t->session.acp.thought, &t->session.acp.thought_len, &t->session.acp.thought_cap, tx, strlen(tx));
        }
    } else if (!strcmp(kind, "tool_call")) {
        acp_tool_call(t, u);
    } else if (!strcmp(kind, "tool_call_update")) {
        acp_tool_update(t, u);
    } else if (!strcmp(kind, "plan")) {
        if (t->session.acp.plan) cJSON_Delete(t->session.acp.plan);
        t->session.acp.plan = cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(u, "entries"), 1);
        t->session.acp.plan_dirty = TRUE;
    } else if (!strcmp(kind, "usage_update")) {
        const cJSON *used = cJSON_GetObjectItemCaseSensitive(u, "used"), *size = cJSON_GetObjectItemCaseSensitive(u, "size");
        const cJSON *amount = jpath(u, "cost.amount");
        if (cJSON_IsNumber(used)) t->ctx_used = used->valuedouble;
        if (cJSON_IsNumber(size) && size->valuedouble > 0) t->ctx_window = size->valuedouble;
        if (cJSON_IsNumber(amount)) {   /* cumulative per session: add what's new */
            double a = amount->valuedouble;
            t->cost_total += a >= t->session.acp.cost_last ? a - t->session.acp.cost_last : a;
            t->session.acp.cost_last = a;
        }
        ev_publish(EV_CHANGED, t->id, NULL, NULL);
    } else if (!strcmp(kind, "current_mode_update")) {
        const char *m = jstr(u, "currentModeId");
        if (m) snprintf(g_acp[t->provider].mode_cur, sizeof g_acp[t->provider].mode_cur, "%s", m);
        ev_publish(EV_CHANGED, t->id, NULL, NULL);
    } else if (!strcmp(kind, "config_option_update")) {
        acp_catalog_update(t, u);
    }
    t->updated = now_unix();
}

void acp_catalog_json(Thread *t, const char *json)   /* the session's modes and models (the engine's path) */
{
    cJSON *r = json ? cJSON_Parse(json) : NULL;
    if (r) { acp_catalog_update(t, r); cJSON_Delete(r); }
}

void acp_turn_end(Thread *t, const char *stop, const char *error)   /* a turn's end, shown (the engine's path) */
{
    cJSON *e = NULL;
    if (error && *error) { e = cJSON_CreateObject(); cJSON_AddStringToObject(e, "message", error); }
    acp_turn_done(t, stop, e);
    cJSON_Delete(e);
}

void acp_on_response(Thread *t, int id, const cJSON *j)   /* answers to the desktop's own requests (a model, a mode); the engine owns the rest */
{
    (void)id;
    const cJSON *err = cJSON_GetObjectItemCaseSensitive(j, "error");
    if (err) {   /* e.g. a rejected model or mode change */
        char buf[600];
        snprintf(buf, sizeof buf, "%s: %s", k_prov_names_a[t->provider], err_message(err));
        log_c3(t, "info", buf);
    }
}
