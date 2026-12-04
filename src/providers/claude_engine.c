/* c3code: providers/claude_engine.c. Claude on the turn engine (engine/turn, roadmap 3d-3b). Claude's protocol is thin;
 * the engine sends (with images), interrupts and knows when a turn is under way. Everything else is the desktop's and
 * unchanged: each line goes, as before, to on_live_line (providers/claude.c): its log, which the history is replayed
 * from, live streaming, accounting, compactions, and the interrupt's bookkeeping. */
#include "app/c3.h"

static void cle_write(void *c, const char *line) { agent_write_line(c, line); }
static void cle_raw(void *c, const char *line) { on_live_line(c, line); }   /* the same code as before, every line */

static void cle_gone(void *c)   /* it withdrew its request (an interrupt, say): nothing waits now */
{
    Thread *t = c;
    if (!t->session.approval_id) return;
    cJSON_Delete(t->session.approval_id);
    t->session.approval_id = NULL;
    log_c3(t, "info", "Claude no longer needs that approval.");
    ev_publish(EV_APPROVAL, t->id, NULL, NULL);
}

void (*g_mcp_ask_show)(void *thread, const TurnAsk *q);
static void cle_session(void *c, const char *id) { Thread *t = c; if (strcmp(t->session.id, id)) { snprintf(t->session.id, sizeof t->session.id, "%s", id); save_index(); } }   /* (a conversation that started again: roadmap 49a) */
void (*g_limit_show)(void *thread, const AgentLimit *l, int say);   /* (both agents' engines use these: roadmap 42a) */
void (*g_retry_show)(void *thread, const char *line);
void engine_limit(void *c, const AgentLimit *l, int say) { if (g_limit_show) g_limit_show(c, l, say); }
void engine_retry(void *c, const char *line) { if (g_retry_show) g_retry_show(c, line); }
void (*g_said_show)(void *thread, int kind, const char *text);
void engine_said(void *c, int kind, const char *text) { if (g_said_show) g_said_show(c, kind, text); }
void (*g_mcp_status_show)(void *thread, const McpSt *s, const char *words);
void engine_mcp(void *c, const McpSt *s, const char *words) { if (g_mcp_status_show) g_mcp_status_show(c, s, words); }   /* (the feature that shows the question sets these: NULL, it's dismissed) */
void (*g_mcp_fix_show)(void *thread, const char *server, int ev, const char *text);
void (*g_hooks_show)(void *thread, int codex, int ok, const char *json);   /* (features/hooks_view.c: roadmap 62a) */
static void eng_hooks(void *c, int codex, int ok, const char *json) { if (g_hooks_show) g_hooks_show(c, codex, ok, json); }
void (*g_perms_show)(void *thread, int codex, int ok, const char *json);   /* (features/perm_view.c: roadmap 65a) */
void engine_perms(void *c, int codex, int ok, const char *json) { if (g_perms_show) g_perms_show(c, codex, ok, json); }
void (*g_rewind_result)(void *thread, int ok, const char *why);   /* (features/rewind.c: roadmap 67a) */
void engine_rewind_result(void *c, int ok, const char *why) { if (g_rewind_result) g_rewind_result(c, ok, why); }
void (*g_rewind_files_show)(void *thread, int dry, int ok, const char *json);   /* (features/rewind.c: roadmap 71a) */
static void cle_rewind_files(void *c, int dry, int ok, const char *json) { if (g_rewind_files_show) g_rewind_files_show(c, dry, ok, json); }
void engine_turn_ids(void *c, const char *session, const char *before, const char *prompt, const char *turn)   /* the agent's own ids for the turn, in its log (roadmap 67a): what a rewind forks from */
{
    cJSON *o = c3_event("turn_ids", "");
    cJSON_AddStringToObject(o, "session", session);
    if (before) cJSON_AddStringToObject(o, "before", before);
    if (prompt) cJSON_AddStringToObject(o, "prompt", prompt);
    if (turn) cJSON_AddStringToObject(o, "turn", turn);
    emit_c3((Thread *)c, o);
}
static void cle_models(void *c, const char *json) { (void)c; if (claude_models_set(json)) save_index(); }   /* Claude Code's own model list (roadmap 68a): the pickers list it from now on */
void engine_changes(void *c, const TcSummary *s)   /* a turn's changes, as the agent says them where there's no git (roadmap 76a): as git's are said */
{
    char line[120];
    tc_line(s, line, sizeof line);
    cJSON *o = c3_event("changes", line), *a = cJSON_CreateArray();
    for (int i = 0; i < s->n; i++) {
        cJSON *f = cJSON_CreateObject();
        cJSON_AddStringToObject(f, "path", s->f[i].path);
        if (s->f[i].add >= 0) { cJSON_AddNumberToObject(f, "add", s->f[i].add); cJSON_AddNumberToObject(f, "del", s->f[i].del); }
        cJSON_AddItemToArray(a, f);
    }
    cJSON_AddItemToObject(o, "files", a);
    cJSON_AddBoolToObject(o, "agent", 1);   /* (no git: nothing to open a diff of) */
    emit_c3((Thread *)c, o);
}
void engine_running(void *c, const RunNow *r) { ((Thread *)c)->run_now = *r; }   /* what's running now (roadmap 66a): the working line says it */
void (*g_context_show)(void *thread, int ok, const char *json);   /* (features/context_view.c: roadmap 59a) */
static void cle_context(void *c, int ok, const char *json) { if (g_context_show) g_context_show(c, ok, json); }
void (*g_side_show)(void *thread, int ok, const char *text);   /* (features/side_question.c: roadmap 87a) */
void (*g_side_ended)(void *thread);
static void cle_side(void *c, int ok, const char *text) { if (g_side_show) g_side_show(c, ok, text); }
void (*g_claude_cwd)(void *thread, int what, const char *folder);   /* (features/claude_cd.c: roadmap 97) */
static void cle_cwd(void *c, int what, const char *folder) { if (g_claude_cwd) g_claude_cwd(c, what, folder); }
void (*g_steer_state)(void *thread, int what, const char *text);   /* (features/steer_back.c: roadmap 88a) */
void (*g_fast_state)(void *thread, int on, const char *state, const char *reason);   /* (features/fast_mode.c: roadmap 89a) */
void engine_fast_state(void *c, int on, const char *state, const char *reason) { if (g_fast_state) g_fast_state(c, on, state, reason); }
void (*g_git_did)(void *thread, const char *kind, const char *branch, const char *words, int what);   /* (features/agent_git_ui.c: roadmap 91a) */
static void cle_git(void *c, const char *kind, const char *branch, const char *words, int what) { if (g_git_did) g_git_did(c, kind, branch, words, what); }
static void cle_steer_state(void *c, int what, const char *text) { if (g_steer_state) g_steer_state(c, what, text); }
static void cle_fill(void *c, double used, double window, double compact_at)   /* how full, by its own measure (roadmap 85): the meter and the offer follow */
{
    Thread *t = c;
    t->ctx_window = window;
    t->ctx_compact = compact_at;
    t->ctx_own = TRUE;
    if (used > 0) t->ctx_used = used;
    context_offer(t);
    save_index();
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}
void (*g_task_output_show)(void *thread, const char *task, int ok, const char *text, long long total, int truncated);   /* (features/task_output_ui.c: roadmap 60a) */
static void cle_task_output(void *c, const char *task, int ok, const char *text, long long total, int truncated) { if (g_task_output_show) g_task_output_show(c, task, ok, text, total, truncated); }   /* (features/mcp_fix_ui.c: roadmap 54a) */
void engine_mcp_fix(void *c, const char *server, int ev, const char *text) { if (g_mcp_fix_show) g_mcp_fix_show(c, server, ev, text); }
void engine_account(void *c, const char *words) { emit_c3((Thread *)c, c3_event("info", words)); }   /* which account (roadmap 53), as its session starts */
void (*g_credential_show)(long long expires, int signed_out);
void engine_credential(void *c, long long expires, int signed_out) { (void)c; if (g_credential_show) g_credential_show(expires, signed_out); }   /* Claude Code's sign-in, from its turns (roadmap 53) */
void (*g_mcp_ask_gone)(void *thread);
static void cle_ask(void *c, const TurnAsk *q) { if (g_mcp_ask_show) g_mcp_ask_show(c, q); else turn_ask_answer(&((Thread *)c)->tn, "cancel", NULL); }
static void cle_ask_gone(void *c) { if (g_mcp_ask_gone) g_mcp_ask_gone(c); }
static void cle_mode(void *c, const char *id)   /* Claude Code says its mode changed (an approved plan's, roadmap 40a): the thread and its picker follow */
{
    Thread *t = c;
    int m = claude_mode_index(id);
    if (m < 0 || m == t->mode) return;
    t->mode = m;
    char line[160];
    snprintf(line, sizeof line, "Claude Code is now in %ls mode.", mode_name(PROV_CLAUDE, m));
    log_c3(t, "info", line);
    save_index();
    ev_publish(EV_CHANGED, t->id, NULL, NULL);   /* (the picker shows it) */
}

void engine_signin_hint(void *c, const char *x)   /* after "signed out": signing in from c3code (roadmap 52a) */
{
    if (!strstr(x, " is signed out")) return;
    emit_c3((Thread *)c, c3_event("info", !strncmp(x, "Codex", 5) ? "Or sign in from c3code: Ctrl+K, then Sign in to Codex." : "Or sign in from c3code: Ctrl+K, then Sign in to Claude Code."));
}
static void cle_error(void *c, const char *x) { emit_c3((Thread *)c, c3_event("error", x)); engine_signin_hint(c, x); }   /* (Claude Code's errors: roadmaps 51, 53) */

static void cle_switched(void *c, int what, int ok, const char *words);
static void cle_begin(Thread *t)
{
    turn_free(&t->tn);
    TurnSink sk = { .ctx = t, .trace = trace_sink_line, .write = cle_write, .raw = cle_raw, .approval = engine_approval_ui, .approval_gone = cle_gone, .ask = cle_ask, .ask_gone = cle_ask_gone, .mode = cle_mode, .limit = engine_limit, .retry = engine_retry, .said = engine_said, .mcp = engine_mcp, .session = cle_session, .error = cle_error, .account = engine_account, .credential = engine_credential, .switched = cle_switched, .mcp_fix = engine_mcp_fix, .task_output = cle_task_output, .context = cle_context, .side = cle_side, .cwd = cle_cwd, .steer_state = cle_steer_state, .fast_state = engine_fast_state, .git = cle_git, .fill = cle_fill, .hooks = eng_hooks, .permissions = engine_perms, .running = engine_running, .claude_models = cle_models, .turn_ids = engine_turn_ids, .rewind_result = engine_rewind_result, .rewind_files = cle_rewind_files, .changes = engine_changes, .draws_results = 1 };   /* (it asks c3code: roadmap 36) */
    char *folder = xstrdup(t->folder);
    turn_init(&t->tn, TK_CLAUDE, folder ? folder : ".", NULL, t->session.id[0] ? t->session.id : NULL, NULL, sk);
    free(folder);
    wchar_t top_[MAX_PATH];
    TurnOpts o = { .name = "Claude", .fork_from = t->fork_from[0] ? t->fork_from : NULL, .fork_at = t->fork_at[0] ? t->fork_at : NULL, .agent_changes = !git_toplevel_w(WT(t->folder), top_), .fast = t->fast_sel };   /* (no git: its changes from itself, roadmap 76a) */   /* (a fork up to there: its first result says if it took, roadmap 67a) */
    turn_set_options(&t->tn, &o);
    turn_seed_uuid(&t->tn, t->cl_uuid);   /* (its last entry, kept: roadmap 67a) */
    turn_session_model(&t->tn, t->model_sel, t->effort_sel);   /* what it starts with (its command line): a switch is from these (roadmap 55) */
    char *m8 = wide_to_utf8(mode_name(PROV_CLAUDE, t->mode));
    turn_session_mode(&t->tn, m8 ? m8 : "default");   /* (roadmap 57) */
    free(m8);
    thread_trace_on(t);
    turn_opened(&t->tn);
}

static void cle_on_line(Thread *t, const char *line) { turn_line(&t->tn, line); }

static BOOL cle_send(Thread *t, const char *text, const char *images)   /* images as data, with the API's size limit, as before */
{
    CsImage im[16];
    char *b64s[16], *media_list[16];
    int n = 0;
    if (images) {
        char *list = xstrdup(images);
        for (char *p = strtok(list, "\n"); p && n < 16; p = strtok(NULL, "\n")) {
            size_t raw = 0;
            const char *media;
            char *b64 = base64_file(p, &raw, &media);
            if (!b64) { log_c3(t, "info", "Couldn't read an attached image; sending without it."); continue; }
            if (raw > 3750000) {   /* the API rejects images over 5 MB once base64-encoded */
                log_c3(t, "info", "An attached image is larger than 3.75 MB, so it was left out.");
                free(b64);
                continue;
            }
            b64s[n] = b64; media_list[n] = xstrdup(media);
            im[n].media = media_list[n]; im[n].data = b64;
            n++;
        }
        free(list);
    }
    snprintf(t->tn.session, sizeof t->tn.session, "%s", t->session.id);   /* (the desktop learns it from the init line) */
    TurnSendOpts o = { .claude_images = n ? im : NULL, .nclaude_images = n };
    BOOL ok = turn_send_with(&t->tn, text, &o);
    for (int i = 0; i < n; i++) { free(b64s[i]); free(media_list[i]); }
    return ok;
}

static void cle_interrupt(Thread *t)
{
    t->tn.busy = 1;   /* (the desktop decides when to interrupt; the engine only writes it) */
    turn_stop(&t->tn);
    snprintf(t->session.cl.interrupt_req, sizeof t->session.cl.interrupt_req, "%s", t->tn.interrupt_id);   /* on_live_line matches its answer */
}

static BOOL cle_can_compact(const Thread *t) { return t->session.cl.can_compact; }   /* the CLI listed /compact */
static void cle_compact(Thread *t) { snprintf(t->tn.session, sizeof t->tn.session, "%s", t->session.id); turn_send(&t->tn, "/compact"); }
static int cle_apply_model(Thread *t)   /* in the running session (roadmap 55), else its next start; back to the default effort, or a local model: a relaunch */
{
    if (!t->session.agent.running) return MODEL_NEXT_MESSAGE;
    if (!t->local_ep[0] && turn_set_model(&t->tn, t->model_sel, t->effort_sel)) return MODEL_IN_PLACE;
    return MODEL_RESTART;
}
static void cle_switched(void *c, int what, int ok, const char *words)   /* how a switch in place went; refused: back to what the session uses */
{
    Thread *t = c;
    log_c3(t, ok ? "info" : "error", words);
    if (ok && what == 1) { snprintf(t->model, sizeof t->model, "%s", t->tn.live_model); save_index(); }   /* (shown as chosen, until it names it itself) */
    if (!ok && what == 3) {   /* a mode refused: the picker goes back (roadmap 57) */
        int m = claude_mode_index(t->tn.live_mode);
        if (m >= 0) t->mode = m;
        save_index();
    } else if (!ok) {
        if (what == 1) snprintf(t->model_sel, sizeof t->model_sel, "%s", t->tn.live_model);
        else snprintf(t->effort_sel, sizeof t->effort_sel, "%s", t->tn.live_effort);
        save_index();
    }
    ev_publish(EV_CHANGED, t->id, NULL, NULL);   /* the model and effort controls show it */
}
static void cle_reset(Thread *t) { if (g_side_ended) g_side_ended(t); turn_free(&t->tn); memset(&t->tn, 0, sizeof t->tn); }

static void cle_answer(Thread *t, int choice) { turn_answer(&t->tn, choice); }

const ProviderOps k_claude_engine_ops = { "Claude", cle_begin, cle_on_line, cle_send, cle_interrupt, NULL, cle_answer, cle_can_compact, cle_compact, cle_apply_model, cle_reset };
