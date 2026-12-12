/* c3code: providers/codex_engine.c. Codex on the turn engine (engine/turn, roadmap 3d-2b): the engine owns the protocol
 * (the handshake, opening, resuming or forking the thread, requests and their answers, approvals, interrupting, a turn's
 * end, recovering when a resume, a fork or a start fails); the desktop keeps what's its own: how it all looks
 * (codex_present, the same code as before), its approvals' UI, and its follow-ups. provider_ops gives it for Codex. */
#include "app/c3.h"

void codex_compact_now(Thread *t)   /* Codex's own compaction: one request (the provider's, not the feature's) */
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", t->session.id);
    codex_request(t, "thread/compact/start", p);
}

/* ---- the engine's events, the desktop's way ---- */

static void ce_write(void *c, const char *line) { agent_write_line(c, line); }
static void ce_raw(void *c, const char *line) { codex_present(c, line); }   /* items, streaming, tokens, a turn's end: shown as before */
static void ce_task_msg(void *c, const char *json)   /* a Codex subagent, started or ended (roadmap 93): to features/subagents, as Claude's tasks go */
{
    Thread *t = c;
    cJSON *j = json ? cJSON_Parse(json) : NULL;
    if (j) { ev_publish(EV_TASK, t->id, NULL, j); cJSON_Delete(j); }
}
static void ce_session(void *c, const char *id) { Thread *t = c; snprintf(t->session.id, sizeof t->session.id, "%s", id); save_index(); }
static void ce_model(void *c, const char *m) { Thread *t = c; snprintf(t->model, sizeof t->model, "%s", m); }
static void ce_notice(void *c, const char *x) { log_c3(c, "info", x); }
static void ce_plan(void *c, const char *lines)   /* Codex's plan as the turn ends (roadmap 46a): the checklist the ACP agents' plans use */
{
    cJSON *o = c3_event("plan", ""), *a = cJSON_AddArrayToObject(o, "entries");
    for (const char *p = lines; p && *p; ) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n > 2) {
            char *step = malloc(n - 1);
            if (step) { memcpy(step, p + 2, n - 2); step[n - 2] = 0; }
            cJSON *x = cJSON_CreateObject();
            cJSON_AddStringToObject(x, "content", step ? step : "");
            cJSON_AddStringToObject(x, "status", p[0] == 'x' ? "completed" : p[0] == '>' ? "in_progress" : "pending");
            cJSON_AddItemToArray(a, x);
            free(step);
        }
        p = e ? e + 1 : NULL;
    }
    emit_c3(c, o);
}
static void ce_error(void *c, const char *x)
{
    if (!strncmp(x, "Turn failed:", 12)) return;   /* (shown already, from the turn's end: codex_present) */
    Thread *t = c;
    emit_c3(t, c3_event("error", x));
    engine_signin_hint(t, x);
    if (!t->tn.busy) { t->session.busy = FALSE; free(t->session.pending_input); t->session.pending_input = NULL; ev_publish(EV_CHANGED, t->id, NULL, NULL); }
}
static void ce_response(void *c, int id, const char *line) { codex_response_line(c, id, line); }   /* the model catalogue, a compaction... */
static void ce_interrupt_ack(void *c) { ((Thread *)c)->session.interrupt_acked = TRUE; }   /* the watchdog ends the turn gently, not the session */

void (*g_codex_goal_show)(void *thread, const CgGoal *g, int changed);   /* (features/codex_goal_ui.c: roadmap 77a) */
void (*g_codex_goal_failed)(void *thread, const char *why);
void (*g_codex_agent_turn)(void *thread);
static void ce_goal(void *c, const CgGoal *g, int changed) { if (g_codex_goal_show) g_codex_goal_show(c, g, changed); }
static void ce_goal_failed(void *c, const char *why) { if (g_codex_goal_failed) g_codex_goal_failed(c, why); }
static void ce_agent_turn(void *c) { if (g_codex_agent_turn) g_codex_agent_turn(c); }

static void ce_send_now(Thread *t, const char *text)   /* a turn, with its extras, as codex_start_turn did */
{
    const char *paths[16];
    int np = 0;
    char *list = t->session.pending_images;
    t->session.pending_images = NULL;
    for (char *q = list ? strtok(list, "\n") : NULL; q && np < 16; q = strtok(NULL, "\n")) paths[np++] = q;
    if (t->model_sel[0]) { memcpy(t->model, t->model_sel, sizeof t->model); t->model[sizeof t->model - 1] = 0; }
    TurnSendOpts o = { .model = t->model_sel[0] ? t->model_sel : NULL, .effort = t->effort_sel[0] ? t->effort_sel : NULL, .image_paths = paths, .nimages = np,
                       .cyber = t->cyber_sel[0] ? t->cyber_sel : NULL, .summary = g_show_reasoning ? "auto" : NULL };
    t->tokens_at_turn_start = t->tokens_total;
    turn_send_with(&t->tn, text, &o);
    free(list);
}

static void ce_opened(void *c, int resumed, int forked)   /* the thread is open: the follow-ups the desktop always did */
{
    Thread *t = c;
    if (forked) t->fork_from[0] = 0;
    t->session.got_init = TRUE;
    save_index();
    if (resumed && t->cyber_sel[0] && t->session.id[0]) {   /* keep the saved extra setting in step */
        cJSON *mp = cJSON_CreateObject();
        cJSON_AddStringToObject(mp, "threadId", t->session.id);
        cJSON_AddBoolToObject(mp, "daybreakEnabled", 1);
        codex_request(t, "thread/metadata/update", mp);
    }
    cJSON *lp = cJSON_CreateObject();   /* refresh the model catalogue (hidden ones too) */
    cJSON_AddNumberToObject(lp, "limit", 100);
    cJSON_AddBoolToObject(lp, "includeHidden", 1);
    t->session.cx.rpc_models = codex_request(t, "model/list", lp);
    if (t->session.cx.compact_pending) { t->session.cx.compact_pending = FALSE; codex_compact_now(t); }   /* asked before it was open */
    if (t->session.pending_input) { char *p = t->session.pending_input; t->session.pending_input = NULL; ce_send_now(t, p); free(p); }
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

void engine_approval_ui(void *c, const TurnApproval *a)   /* the desktop's approval UI, as before (Codex's, and Claude's: roadmap 36) */
{
    Thread *t = c;
    if (t->session.approval_id) cJSON_Delete(t->session.approval_id);
    t->session.approval_id = cJSON_CreateString(a->id);   /* (the UI's mark; the engine answers it) */
    if (a->plan) {   /* Claude's plan (roadmap 40a), Codex's (80): in the thread in full; you approve it, or send it back */
        const char *who = a->codex_plan ? "Codex" : "Claude";
        char w[300];
        t->session.approval_file = 0;
        free(t->session.approval_text);
        snprintf(w, sizeof w, "%s's plan (in the thread above)", who);
        t->session.approval_text = xstrdup(w);
        log_c3(t, a->codex_plan ? "codex_plan_review" : "plan_review", a->text ? a->text : "");   /* (its heading says whose) */
        if (a->codex_plan) {   /* Codex's own app asks "Implement this plan?" (roadmap 80) */
            int b = t->mode_before_plan > 0 && t->mode_before_plan - 1 != 4 ? t->mode_before_plan - 1 : 1;
            char *mn = wide_to_utf8(mode_name(PROV_CODEX, b));
            snprintf(w, sizeof w, "Codex has a plan for you. Implement it: back to %s mode, and Codex starts. To keep planning instead, write what you'd change in the message box, then press Keep planning.", mn ? mn : "auto");
            free(mn);
            log_c3(t, "info", w);
        } else log_c3(t, "info", "Claude has a plan for you to approve. To keep planning instead, write what you'd change in the message box, then press Keep planning.");
        snprintf(w, sizeof w, "%s's plan", who);
        ev_publish(EV_ATTENTION, t->id, "a plan to approve", w);
        ev_publish(EV_APPROVAL, t->id, NULL, NULL);
        return;
    }
    t->session.approval_file = a->file;
    free(t->session.approval_text);
    const char *sep = strstr(a->text, "  \xC2\xB7  ");   /* "command  ·  reason" */
    t->session.approval_text = xstrdup(a->text);
    if (sep && t->session.approval_text) t->session.approval_text[sep - a->text] = 0;   /* the command (the reason is shown after) */
    if (allow_auto(t)) { ev_publish(EV_CHANGED, t->id, NULL, NULL); return; }
    char buf[700], line[300];
    first_line(t->session.approval_text, line, sizeof line, 200);
    snprintf(buf, sizeof buf, "Waiting for approval to %s: %s%s%s", a->file ? "edit" : "run", line, sep ? "  \xC2\xB7  " : "", sep ? sep + 6 : "");   /* ("  ·  " is 6 bytes) */
    log_c3(t, "info", buf);
    ev_publish(EV_ATTENTION, t->id, "needs approval", line);
    ev_publish(EV_APPROVAL, t->id, NULL, NULL);
}

extern void (*g_mcp_ask_show)(void *thread, const TurnAsk *q);   /* (providers/claude_engine.c; features: the MCP server's question, roadmap 38; Codex's too, 79) */
extern void (*g_mcp_ask_gone)(void *thread);
static void ce_ask(void *c, const TurnAsk *q) { if (g_mcp_ask_show) g_mcp_ask_show(c, q); else turn_ask_answer(&((Thread *)c)->tn, "cancel", NULL); }
static void ce_ask_gone(void *c) { if (g_mcp_ask_gone) g_mcp_ask_gone(c); }
static void ce_approval_gone(void *c)   /* Codex took its request back (the turn interrupted, say): nothing waits now (roadmap 79) */
{
    Thread *t = c;
    if (!t->session.approval_id) return;
    cJSON_Delete(t->session.approval_id);
    t->session.approval_id = NULL;
    log_c3(t, "info", "Codex no longer needs that approval.");
    ev_publish(EV_APPROVAL, t->id, NULL, NULL);
}

void (*g_steer_failed)(void *thread, const char *text, const char *why);   /* (ui/history.c: roadmap 61a) */
static void ce_steer_failed(void *c, const char *text, const char *why) { if (g_steer_failed) g_steer_failed(c, text, why); }
void (*g_sandbox_show)(void *thread, int ws, const char *words);   /* (features/win_sandbox_ui.c: roadmap 64a) */
static void ce_sandbox(void *c, int ws, const char *words) { if (g_sandbox_show) g_sandbox_show(c, ws, words); }
void (*g_ext_import_show)(void *thread, int what, int ok, const char *json);   /* (features/ext_import_ui.c: roadmap 69a) */
static void ce_ext_import(void *c, int what, int ok, const char *json) { if (g_ext_import_show) g_ext_import_show(c, what, ok, json); }
void (*g_skill_set_show)(void *thread, const char *name, int ok, int enabled, const char *why);   /* (features/skill_toggle.c: roadmap 70a) */
static void ce_skill_set(void *c, const char *name, int ok, int enabled, const char *why) { if (g_skill_set_show) g_skill_set_show(c, name, ok, enabled, why); }
static void ce_hooks(void *c, int codex, int ok, const char *json) { if (g_hooks_show) g_hooks_show(c, codex, ok, json); }   /* (roadmap 62a) */
static void ce_switched(void *c, int what, int ok, const char *words)   /* a mode switched in place (roadmap 57) */
{
    (void)what;
    Thread *t = c;
    log_c3(t, ok ? "info" : "error", words);
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}
static void ce_side(void *c, int ok, const char *text) { if (g_side_show) g_side_show(c, ok, text); }   /* a question on the side, answered (roadmap 94) */

/* ---- the provider's operations ---- */

static void ce_begin(Thread *t)
{
    clear_codex_state(t);
    turn_free(&t->tn);
    TurnSink sk = { .ctx = t, .trace = trace_sink_line, .side = ce_side, .write = ce_write, .raw = ce_raw, .session = ce_session, .model = ce_model, .notice = ce_notice,
                    .error = ce_error, .response = ce_response, .opened = ce_opened, .approval = engine_approval_ui, .approval_gone = ce_approval_gone, .ask = ce_ask, .ask_gone = ce_ask_gone, .interrupt_ack = ce_interrupt_ack,
                    .limit = engine_limit, .retry = engine_retry, .said = engine_said, .mcp = engine_mcp, .plan = ce_plan, .account = engine_account, .mcp_fix = engine_mcp_fix, .switched = ce_switched, .hooks = ce_hooks, .steer_failed = ce_steer_failed, .sandbox = ce_sandbox, .permissions = engine_perms, .running = engine_running, .turn_ids = engine_turn_ids, .rewind_result = engine_rewind_result, .ext_import = ce_ext_import, .skill_set = ce_skill_set , .changes = engine_changes, .goal = ce_goal, .goal_failed = ce_goal_failed, .agent_turn = ce_agent_turn, .fast_state = engine_fast_state, .task_msg = ce_task_msg };   /* (roadmap 42a) */
    char *folder = xstrdup(t->folder);
    turn_init(&t->tn, TK_CODEX, folder ? folder : ".", NULL, t->session.id[0] ? t->session.id : NULL, NULL, sk);
    free(folder);
    int m = t->mode >= 0 && t->mode < mode_count(PROV_CODEX) ? t->mode : 0;
    wchar_t top_[MAX_PATH];
    char *mcp = mcp_config_read(WT(t->folder));   /* the project's MCP servers: in its thread's config, over stdin (roadmap 78) */
    const char *sbx = t->cx_sbx[0] && strcmp(k_codex_sandbox[m], "read-only") ? t->cx_sbx : k_codex_sandbox[m];   /* the sandbox policy's, not over a read-only mode (roadmap 161) */
    TurnOpts o = { .mcp_json = mcp, .add_dirs = t->extra_dirs, .model = t->cx_lmodel[0] ? t->cx_lmodel : t->model_sel[0] ? t->model_sel : NULL, .approval = k_codex_approval[m], .sandbox = sbx, .cx_extra = t->cx_extra,
                   .fork_from = t->fork_from[0] ? t->fork_from : NULL, .daybreak = t->cyber_sel[0] != 0, .name = "Codex", .win_sandbox = 1, .agent_changes = !git_toplevel_w(WT(t->folder), top_), .revert_before = t->fork_from[0] && t->fork_revert[0] ? t->fork_revert : NULL, .codex_plan = m == 4, .fast = t->fast_sel };   /* (the desktop runs on Windows: roadmap 64a) */
    turn_set_options(&t->tn, &o);
    free(mcp);
    thread_trace_on(t);
    turn_opened(&t->tn);
}

static void ce_on_line(Thread *t, const char *line)
{
    turn_line(&t->tn, line);
    t->updated = now_unix();
}

static BOOL ce_send(Thread *t, const char *text, const char *images)
{
    t->session.cx.in0 = t->session.cx.in; t->session.cx.cached0 = t->session.cx.cached; t->session.cx.cache_write0 = t->session.cx.cache_write; t->session.cx.out0 = t->session.cx.out;
    free(t->session.pending_images);
    t->session.pending_images = images ? xstrdup(images) : NULL;
    if (t->tn.ready) ce_send_now(t, text);
    else { free(t->session.pending_input); t->session.pending_input = xstrdup(text); }   /* sent when it's open (ce_opened), images and all */
    return TRUE;
}

static void ce_interrupt(Thread *t) { if (t->tn.turn_id[0]) turn_stop(&t->tn); }
static BOOL ce_not_started(const Thread *t) { return !t->tn.turn_id[0] || !t->tn.session[0]; }
static void ce_answer(Thread *t, int choice) { turn_answer(&t->tn, choice); }
static BOOL ce_can_compact(const Thread *t) { (void)t; return TRUE; }
static void ce_compact(Thread *t) { if (t->tn.ready) codex_compact_now(t); else t->session.cx.compact_pending = TRUE; }
static void ce_reset(Thread *t) { if (g_side_ended) g_side_ended(t); turn_free(&t->tn); memset(&t->tn, 0, sizeof t->tn); }

const ProviderOps k_codex_engine_ops = { "Codex", ce_begin, ce_on_line, ce_send, ce_interrupt, ce_not_started, ce_answer, ce_can_compact, ce_compact, NULL /* per turn */, ce_reset };
