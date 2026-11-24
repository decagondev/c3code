/* c3code: providers/acp_engine.c. The ACP agents (Grok, OpenCode, Cursor, Gemini, Qwen Code, Goose, Copilot) on the turn
 * engine (engine/turn, roadmap 3d-2c): the engine owns the protocol (the handshake, signing in, opening or reopening the
 * session with the project's MCP servers, its history kept back as it reopens, requests and their answers, permissions,
 * cancelling, a turn's end, recovering when a start, a sign-in or a reopen fails); the desktop keeps what's its own: how it
 * all looks (acp_present, the same code as before), its permission UI, Cursor's questions, and its follow-ups. */
#include "app/c3.h"

static void ae_write(void *c, const char *line) { agent_write_line(c, line); }
static void ae_raw(void *c, const char *line)
{
    Thread *t = c;
    t->session.acp.loading = t->tn.loading;   /* a reopened session's history: not shown again */
    acp_present(t, line);
}
static void ae_session(void *c, const char *id) { Thread *t = c; snprintf(t->session.id, sizeof t->session.id, "%s", id); save_index(); }
static void ae_notice(void *c, const char *x) { log_c3(c, "info", x); }
static void ae_catalog(void *c, const char *json) { acp_catalog_json(c, json); }
static void ae_response(void *c, int id, const char *line) { cJSON *j = line ? cJSON_Parse(line) : NULL; if (j) { acp_on_response(c, id, j); cJSON_Delete(j); } }
static int ae_request(void *c, const char *id, const char *method, const char *line) { (void)id; (void)method; return acp_cursor_request(c, line); }
static void ae_error(void *c, const char *x)
{
    Thread *t = c;
    emit_c3(t, c3_event("error", x));
    if (strstr(x, "couldn't start a session") && (strstr(x, "auth") || strstr(x, "Auth") || strstr(x, "login") || strstr(x, "sign")))
        log_c3(t, "info", k_prov_signin[t->provider]);   /* how to sign in */
    if (!t->tn.busy) { t->session.busy = FALSE; free(t->session.pending_input); t->session.pending_input = NULL; ev_publish(EV_CHANGED, t->id, NULL, NULL); }
}
static void ae_done(void *c, int failed, const char *why, double cost, double secs)
{
    (void)failed; (void)cost; (void)secs;
    Thread *t = c;
    acp_turn_end(t, why && strcmp(why, "error") ? why : NULL, t->tn.last_error[0] ? t->tn.last_error : NULL);
}

static void ae_send_now(Thread *t, const char *text)   /* a prompt, with its images as data, as acp_prompt did */
{
    AcImage im[16];
    char *b64s[16], *mimes[16];
    int n = 0;
    if (t->session.pending_images) {
        char *list = t->session.pending_images;
        t->session.pending_images = NULL;
        for (char *q = strtok(list, "\n"); q && n < 16; q = strtok(NULL, "\n")) {
            if (!t->tn.can_images) { log_c3(t, "info", "This agent doesn't accept images, so the image was left out."); break; }
            size_t raw = 0;
            const char *media;
            char *b64 = base64_file(q, &raw, &media);
            if (!b64) continue;
            b64s[n] = b64; mimes[n] = xstrdup(media);
            im[n].mime = mimes[n]; im[n].data = b64;
            n++;
        }
        free(list);
    }
    t->cost_at_turn_start = t->cost_total;
    t->session.acp.ntools = 0;
    TurnSendOpts o = { .acp_images = n ? im : NULL, .nacp_images = n };
    turn_send_with(&t->tn, text, &o);
    for (int i = 0; i < n; i++) { free(b64s[i]); free(mimes[i]); }
}

static void ae_opened(void *c, int resumed, int forked)   /* the session is open: your model and mode, then what waited */
{
    (void)forked;
    Thread *t = c;
    t->session.resuming = resumed;
    t->session.acp.ready = t->session.got_init = TRUE;
    acp_apply_choices(t);
    save_index();
    if (t->session.pending_input) { char *p = t->session.pending_input; t->session.pending_input = NULL; ae_send_now(t, p); free(p); }
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

static void ae_approval(void *c, const TurnApproval *a)   /* the desktop's permission UI, as before */
{
    Thread *t = c;
    memcpy(t->session.acp.opt_allow, a->opt_allow, sizeof t->session.acp.opt_allow);
    memcpy(t->session.acp.opt_always, a->opt_always, sizeof t->session.acp.opt_always);
    memcpy(t->session.acp.opt_deny, a->opt_deny, sizeof t->session.acp.opt_deny);
    if (t->session.approval_id) cJSON_Delete(t->session.approval_id);
    q_clear(t);
    t->session.approval_id = cJSON_Parse(a->id);   /* (the UI's mark; the engine answers it) */
    if (!t->session.approval_id) t->session.approval_id = cJSON_CreateString(a->id);
    t->session.approval_file = a->file;
    free(t->session.approval_text);
    t->session.approval_text = xstrdup(a->text);
    if (a->command && allow_auto(t)) { ev_publish(EV_CHANGED, t->id, NULL, NULL); return; }
    char buf[600], line[300];
    first_line(t->session.approval_text, line, sizeof line, 200);
    snprintf(buf, sizeof buf, "Waiting for approval: %s", line);
    log_c3(t, "info", buf);
    ev_publish(EV_ATTENTION, t->id, "needs approval", line);
    ev_publish(EV_APPROVAL, t->id, NULL, NULL);
}

/* ---- the provider's operations ---- */

static void ae_begin(Thread *t)
{
    clear_codex_state(t);
    turn_free(&t->tn);
    TurnSink sk = { .ctx = t, .trace = trace_sink_line, .write = ae_write, .raw = ae_raw, .session = ae_session, .notice = ae_notice, .error = ae_error,
                    .catalog = ae_catalog, .response = ae_response, .request = ae_request, .opened = ae_opened,
                    .approval = ae_approval, .turn_done = ae_done };
    char *folder = xstrdup(t->folder);
    turn_init(&t->tn, TK_ACP, folder ? folder : ".", NULL, t->session.id[0] ? t->session.id : NULL, t->provider == PROV_CURSOR ? "cursor_login" : NULL, sk);
    free(folder);
    char *mcp = mcp_config_read(WT(t->folder));   /* the project's MCP servers (core/mcp_config.c) */
    TurnOpts o = { .name = k_prov_names_a[t->provider], .mcp_json = mcp };
    turn_set_options(&t->tn, &o);
    thread_trace_on(t);
    free(mcp);
    turn_opened(&t->tn);
}

static void ae_on_line(Thread *t, const char *line) { turn_line(&t->tn, line); t->updated = now_unix(); }

static BOOL ae_send(Thread *t, const char *text, const char *images)
{
    free(t->session.pending_images);
    t->session.pending_images = images ? xstrdup(images) : NULL;
    if (t->tn.ready) ae_send_now(t, text);
    else { free(t->session.pending_input); t->session.pending_input = xstrdup(text); }   /* until the session is open */
    return TRUE;
}

static void ae_cancel(Thread *t) { turn_stop(&t->tn); }
static BOOL ae_not_started(const Thread *t) { return !t->tn.busy; }
static void ae_answer(Thread *t, int choice) { turn_answer(&t->tn, choice); }
static int ae_apply_model(Thread *t) { if (!t->tn.ready) return MODEL_NEXT_MESSAGE; acp_apply_choices(t); return MODEL_APPLIED; }
static void ae_reset(Thread *t)
{
    t->session.acp.ready = t->session.acp.loading = FALSE;
    t->session.acp.prompt_rpc = 0;
    t->session.acp.ntools = 0;
    t->session.acp.thought_len = 0;
    t->session.acp.cost_last = 0;
    if (t->session.acp.plan) { cJSON_Delete(t->session.acp.plan); t->session.acp.plan = NULL; }
    t->session.acp.plan_dirty = FALSE;
    turn_free(&t->tn);
    memset(&t->tn, 0, sizeof t->tn);
}

#define AE_OPS(name) { name, ae_begin, ae_on_line, ae_send, ae_cancel, ae_not_started, ae_answer, NULL, NULL, ae_apply_model, ae_reset }
static const ProviderOps k_acp_engine_ops[PROV_COUNT] = {
    [PROV_GROK] = AE_OPS("Grok"), [PROV_OPENCODE] = AE_OPS("OpenCode"), [PROV_CURSOR] = AE_OPS("Cursor"), [PROV_GEMINI] = AE_OPS("Gemini"),
    [PROV_QWEN] = AE_OPS("Qwen Code"), [PROV_GOOSE] = AE_OPS("Goose"), [PROV_COPILOT] = AE_OPS("Copilot") };

const ProviderOps *acp_engine_ops(int provider) { return &k_acp_engine_ops[provider]; }
