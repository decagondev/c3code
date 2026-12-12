/* c3code engine: one turn engine for every front end (see turn.h). */
#include "engine/turn.h"
#include "work/agent_git.h"
#include "work/fast_mode.h"
#include "work/mcp_ask.h"
#include "providers/claude_stream.h"
#include "work/trace.h"
#include "work/agent_health.h"
#include "work/context_report.h"
#include "work/win_sandbox.h"
#include "work/running_now.h"
#include "engine/agent_cmd.h"
#include "work/ext_import.h"
#include "platform/platform.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void wait_drop(Turn *t, int i);   /* (roadmap 88) */
static void put(Turn *t, char *line) { if (line) { t->sink.write(t->sink.ctx, line); free(line); } }   /* the engine's lines are its own: freed here */
static void clear_appr(Turn *t) { free(t->appr.id); free(t->appr.text); free(t->appr.input); free(t->appr.suggest); memset(&t->appr, 0, sizeof t->appr); }
static char *dup(const char *s) { if (!s) return NULL; size_t L = strlen(s); char *r = malloc(L + 1); memcpy(r, s, L + 1); return r; }
static void clear_ask(Turn *t) { free(t->ask.id); free(t->ask.input); free(t->ask.message); free(t->ask.url); free(t->ask.schema); free(t->ask.order); memset(&t->ask, 0, sizeof t->ask); }

/* ---- traces ---- */

void turn_trace_on(Turn *t, int on, int capture, const char *agent, const char *thread, const char *project, const char *version, const char *host)
{
    if (!on) { if (t->trace) { trace_free(t->trace); free(t->trace); t->trace = NULL; } return; }
    if (!t->trace) t->trace = calloc(1, sizeof *t->trace);
    t->tr_capture = capture;
    snprintf(t->tr_agent, sizeof t->tr_agent, "%s", agent ? agent : "");
    snprintf(t->tr_thread, sizeof t->tr_thread, "%s", thread ? thread : "");
    snprintf(t->tr_project, sizeof t->tr_project, "%s", project ? project : "");
    snprintf(t->tr_version, sizeof t->tr_version, "%s", version ? version : "");
    snprintf(t->tr_host, sizeof t->tr_host, "%s", host ? host : "");
}

static void tr_begin(Turn *t, const char *prompt)   /* a message: its turn starts (one already under way goes on) */
{
    if (!t->trace || !t->sink.trace) return;
    if (t->trace->active) { if (t->trace->capture && prompt) { char *in = t->trace->input; size_t a = in ? strlen(in) : 0, b = strlen(prompt);
                                char *n = realloc(in, a + b + 2); if (n) { if (a) n[a++] = '\n'; memcpy(n + a, prompt, b + 1); t->trace->input = n; } } return; }
    unsigned char rnd[24];
    pl_random(rnd, sizeof rnd);
    trace_begin(t->trace, t->tr_capture, t->tr_agent[0] ? t->tr_agent : t->kind == TK_CODEX ? "codex" : t->kind == TK_CLAUDE ? "claude" : "agent",
                NULL, t->tr_model[0] ? t->tr_model : t->o_model, t->session, t->tr_thread, t->tr_project, prompt, pl_wall_ms(), rnd);
}

static void tr_tool(Turn *t, const char *id, const char *name, const char *kind, const char *args)
{
    if (!t->trace || !t->trace->active) return;
    unsigned char rnd[8];
    pl_random(rnd, sizeof rnd);
    trace_tool_start(t->trace, id, name, kind, args, pl_wall_ms(), rnd);
}
static void tr_tool_end(Turn *t, const char *id, int failed, const char *result) { if (t->trace) trace_tool_end(t->trace, id, failed, result, pl_wall_ms()); }
static void tr_text(Turn *t, const char *text) { if (t->trace) trace_text(t->trace, text); }

static void tr_emit(Turn *t, int failed, const char *why, double cost)   /* the turn ended: its span, to the front end */
{
    if (!t->trace || !t->trace->active) return;
    if (t->session[0]) snprintf(t->trace->conversation, sizeof t->trace->conversation, "%s", t->session);   /* (learnt during the turn) */
    trace_end(t->trace, failed, why ? why : failed ? "error" : "", cost, pl_wall_ms());
    char *j = trace_otlp(t->trace, t->tr_version, t->tr_host);
    if (j && t->sink.trace) t->sink.trace(t->sink.ctx, j);
    free(j);
    trace_free(t->trace);
}

static const char *claude_tool_kind(const char *name)   /* Claude's tools, as c3code's kinds */
{
    if (!name) return "other";
    if (!strcmp(name, "Bash") || !strcmp(name, "BashOutput") || !strcmp(name, "KillShell")) return "command";
    if (!strcmp(name, "Edit") || !strcmp(name, "Write") || !strcmp(name, "MultiEdit") || !strcmp(name, "NotebookEdit")) return "edit";
    if (!strcmp(name, "Read") || !strcmp(name, "Glob") || !strcmp(name, "Grep") || !strcmp(name, "LS")) return "read";
    if (!strncmp(name, "mcp__", 5)) return "mcp";
    if (!strcmp(name, "WebFetch") || !strcmp(name, "WebSearch")) return "web";
    if (!strcmp(name, "Task") || !strcmp(name, "Agent")) return "agent";
    return "other";
}

void turn_init(Turn *t, TurnKind kind, const char *folder, const char *mode, const char *session, const char *acp_auth, TurnSink sink)
{
    memset(t, 0, sizeof *t);
    t->kind = kind;
    t->sink = sink;
    snprintf(t->folder, sizeof t->folder, "%s", folder ? folder : ".");
    snprintf(t->mode, sizeof t->mode, "%s", mode ? mode : "");
    snprintf(t->session, sizeof t->session, "%s", session ? session : "");
    snprintf(t->acp_auth, sizeof t->acp_auth, "%s", acp_auth ? acp_auth : "");
}

static void fast_seen(Turn *t, const char *state, const char *reason);
static void fast_tier(Turn *t) { const char *k = fast_codex_tier(t->fast_sel); snprintf(t->cx.tier, sizeof t->cx.tier, "%s", k ? k : ""); }   /* (roadmap 89) */

void turn_set_options(Turn *t, const TurnOpts *o)
{
    snprintf(t->o_model, sizeof t->o_model, "%s", o && o->model ? o->model : "");
    snprintf(t->o_approval, sizeof t->o_approval, "%s", o && o->approval ? o->approval : "");
    snprintf(t->o_sandbox, sizeof t->o_sandbox, "%s", o && o->sandbox ? o->sandbox : "");
    snprintf(t->o_fork, sizeof t->o_fork, "%s", o && o->fork_from ? o->fork_from : "");
    t->o_daybreak = o ? o->daybreak : 0;
    t->cx_plan_mode = o ? o->codex_plan : 0;
    t->o_winsbx = o ? o->win_sandbox : 0;
    t->o_agent_changes = o ? o->agent_changes : 0;
    snprintf(t->o_fork_at, sizeof t->o_fork_at, "%s", o && o->fork_at && o->fork_from ? o->fork_at : "");
    snprintf(t->o_revert, sizeof t->o_revert, "%s", o && o->revert_before && o->fork_from ? o->revert_before : "");
    snprintf(t->name, sizeof t->name, "%s", o && o->name ? o->name : "");
    free(t->mcp_json);
    t->mcp_json = o && o->mcp_json ? dup(o->mcp_json) : NULL;
    free(t->cx_config);
    free(t->o_roots);
    t->o_roots = o && o->add_dirs && *o->add_dirs ? dup(o->add_dirs) : NULL;
    t->cx_config = codex_config_ex(t->mcp_json, t->o_roots, o ? o->cx_extra : NULL);   /* (and the sandbox policy's, a local model's: roadmap 161) */   /* (Codex: its MCP servers in thread/start's config, roadmap 78; its other repositories, 100) */
    t->fast_sel = o && fast_choice_valid(o->fast) ? o->fast : FAST_AGENT;
    fast_tier(t);
    snprintf(t->o_fb_hint, sizeof t->o_fb_hint, "%s", o && o->fallback_hint ? o->fallback_hint : "");
}

static const char *agent_name_of(const Turn *t) { return t->name[0] ? t->name : t->kind == TK_CODEX ? "Codex" : t->kind == TK_CLAUDE ? "Claude" : "The agent"; }

void turn_opened(Turn *t)   /* a new process: the handshake (Claude has none: its session is in its command line) */
{
    t->account_said = 0; t->account_rid = 0;   /* a new session says its account again (roadmap 53) */
    t->req_said = 0;   /* and what its organization doesn't allow Codex (roadmap 99) */
    t->ready = t->kind == TK_CLAUDE;
    if (t->kind == TK_CLAUDE) put(t, cs_initialize("c3-init"));   /* as the Agent SDK does: its reply lists the commands (roadmap 48) */
    t->fast_known = 0; t->fast_st[0] = t->fast_why[0] = 0;   /* a new session says Fast again (roadmap 89) */
    if (t->kind == TK_CODEX) { memset(&t->cx, 0, sizeof t->cx); t->cx.roots = t->o_roots; fast_tier(t); put(t, cx_initialize(&t->cx)); }
    if (t->kind == TK_ACP) { memset(&t->ac, 0, sizeof t->ac); put(t, ac_initialize(&t->ac)); }
}

static void set_session(Turn *t, const char *id)
{
    if (!id || !id[0] || !strcmp(id, t->session)) return;
    snprintf(t->session, sizeof t->session, "%s", id);
    if (t->sink.session) t->sink.session(t->sink.ctx, t->session);
}

/* ---- the agents' own commands and skills (roadmap 48) ---- */
static void skills_ask(Turn *t)   /* Codex: its skills for this folder */
{
    cJSON *p = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(p, "cwds");
    if (t->folder[0]) cJSON_AddItemToArray(a, cJSON_CreateString(t->folder));
    for (const char *d = t->o_roots; d && *d; ) {   /* and its other repositories' (roadmap 100) */
        const char *e = strchr(d, '\n');
        size_t n = e ? (size_t)(e - d) : strlen(d);
        if (n) { char *one = malloc(n + 1); memcpy(one, d, n); one[n] = 0; cJSON_AddItemToArray(a, cJSON_CreateString(one)); free(one); }
        d = e ? e + 1 : d + n;
    }
    char *ps = cJSON_PrintUnformatted(p);
    cJSON_Delete(p);
    put(t, cx_call(&t->cx, "skills/list", ps, &t->skills_rid));
    free(ps);
}
static void skill_for(Turn *t, const char *text)   /* Codex: "$name ..." names one of its skills: it goes with the turn */
{
    if (t->kind != TK_CODEX || !text || text[0] != '$') return;
    char nm[64];
    size_t k = 0;
    for (const char *p = text + 1; *p && *p != ' ' && *p != '\n' && k + 1 < sizeof nm; p++) nm[k++] = *p;
    nm[k] = 0;
    int i = ac_find(&t->cmds, nm);
    if (i < 0) return;
    snprintf(t->cx.skill_name, sizeof t->cx.skill_name, "%s", t->cmds.c[i].name);
    snprintf(t->cx.skill_path, sizeof t->cx.skill_path, "%s", t->cmds.c[i].path);
}

static void collab_for(Turn *t)   /* Codex's Plan mode on this turn, or Default after it (roadmap 80): with the thread's model, which it needs */
{
    if (t->kind != TK_CODEX) return;
    if (t->appr.codex_plan) { clear_appr(t); if (t->sink.approval_gone) t->sink.approval_gone(t->sink.ctx); }   /* a message instead of an answer: the plan's question goes */
    int want = t->cx_plan_mode ? 1 : t->cx_collab_told == 1 ? 2 : 0;   /* (Default said only after Plan) */
    if (!want) return;
    snprintf(t->cx.next_collab, sizeof t->cx.next_collab, "%s", want == 1 ? "plan" : "default");
    snprintf(t->cx.collab_model, sizeof t->cx.collab_model, "%s", t->o_model[0] ? t->o_model : t->tr_model);
    t->cx_collab_told = want;
}

static void send_pending(Turn *t)   /* the session is ready: the message that waited for it */
{
    t->ready = 1;
    if (!t->pending) return;
    skill_for(t, t->pending);
    collab_for(t);
    put(t, t->kind == TK_CODEX ? cx_turn_start(&t->cx, t->session, t->pending) : ac_prompt(&t->ac, t->session, t->pending));
    free(t->pending);
    t->pending = NULL;
}

static void rn_out(Turn *t) { if (t->sink.running) t->sink.running(t->sink.ctx, &t->rn); }   /* what's running now (roadmap 66), as it changes */
static long long rn_now(void) { return (long long)pl_now_ms(); }

static void end_turn(Turn *t, int failed, const char *why, double cost, double secs)
{
    t->review_of[0] = 0;
    if (t->rn.step[0] || t->rn.hook[0] || t->rn.thinking || t->rn.held[0] || t->rn.review[0]) { rn_clear(&t->rn); rn_out(t); }
    clear_appr(t);
    t->busy = 0;
    t->turn_id[0] = 0;
    tr_emit(t, failed, why, cost);
    if (t->sink.turn_done) t->sink.turn_done(t->sink.ctx, failed, why, cost, secs);
    t->ran_on[0] = 0;
}

/* ---- ACP ---- */

static void step(Turn *t, const char *id, const char *kind, const char *title, const char *body, const char *lang, int status)
{
    if (status == TS_START) {
        char *a = NULL;
        if (t->tr_capture && (title || body)) { size_t n = (title ? strlen(title) : 0) + (body ? strlen(body) : 0) + 2; a = malloc(n);
                                                snprintf(a, n, "%s%s%s", title ? title : "", title && body ? "\n" : "", body ? body : ""); }
        tr_tool(t, id, kind && *kind ? kind : "tool", kind, a);
        free(a);
    } else if (status == TS_DONE || status == TS_FAILED) tr_tool_end(t, id, status == TS_FAILED, body);
    if (!t->sink.step) return;
    TurnToolStep s = { id, kind, title, body, lang, status };
    t->sink.step(t->sink.ctx, &s);
}

static void thought_flush(Turn *t)   /* ACP: the thought so far, as one */
{
    if (t->thinking && t->thinking_len && t->sink.thought) t->sink.thought(t->sink.ctx, t->thinking);
    free(t->thinking);
    t->thinking = NULL;
    t->thinking_len = 0;
}

static void acp_flush(Turn *t)   /* the message written so far, as one */
{
    thought_flush(t);
    if (t->chunk && t->chunk_len) tr_text(t, t->chunk);
    if (t->chunk && t->chunk_len && t->sink.text) t->sink.text(t->sink.ctx, t->chunk);
    free(t->chunk);
    t->chunk = NULL;
    t->chunk_len = 0;
}

static void acp_open(Turn *t)   /* an earlier session if the agent can, else a new one; with the project's MCP servers */
{
    cJSON *mcp = ac_mcp_from_json(t->mcp_json);
    if (t->session[0] && (t->can_load || t->can_resume)) {
        t->loading = t->can_load;   /* a load replays the history first */
        put(t, ac_session_open_mcp(&t->ac, t->session, t->folder, t->can_load, mcp));
    } else {
        if (t->session[0]) {   /* it can't reopen one: say so */
            if (t->sink.notice) t->sink.notice(t->sink.ctx, "This agent can't reopen earlier sessions, so this continues in a new one.");
            t->session[0] = 0;
            if (t->sink.session) t->sink.session(t->sink.ctx, "");
        }
        t->loading = 0;
        put(t, ac_session_new_mcp(&t->ac, t->folder, mcp));
    }
    cJSON_Delete(mcp);
}

static void acp_failed(Turn *t, const AcEvent *e)   /* an error answer: recover where the desktop always has */
{
    char m[600];
    const char *nm = agent_name_of(t);
    if (e->rid && e->rid == t->ac.rpc_prompt) {   /* the turn ended in an error */
        acp_flush(t);
        snprintf(t->last_error, sizeof t->last_error, "%s", e->text);
        end_turn(t, 1, "error", 0, 0);
        return;
    }
    if (e->rid && e->rid == t->ac.rpc_session && t->session[0]) {   /* couldn't reopen it: a new one */
        t->loading = 0;
        snprintf(m, sizeof m, "Couldn't reopen the previous session (%.400s). Starting a new one.", e->text);
        if (t->sink.notice) t->sink.notice(t->sink.ctx, m);
        t->session[0] = 0;
        if (t->sink.session) t->sink.session(t->sink.ctx, "");
        cJSON *mcp = ac_mcp_from_json(t->mcp_json);
        put(t, ac_session_new_mcp(&t->ac, t->folder, mcp));
        cJSON_Delete(mcp);
        return;
    }
    if (e->rid && (e->rid == t->ac.rpc_init || e->rid == t->ac.rpc_auth || e->rid == t->ac.rpc_session)) {   /* no session: say so, stop waiting */
        snprintf(m, sizeof m, e->rid == t->ac.rpc_init ? "%s couldn't start: %.400s" : e->rid == t->ac.rpc_auth ? "%s couldn't sign in: %.400s" : "%s couldn't start a session: %.400s", nm, e->text);
        t->loading = 0;
        if (t->sink.error) t->sink.error(t->sink.ctx, m);
        free(t->pending);
        t->pending = NULL;
        t->busy = 0;
        t->ready = 0;
        return;
    }
    if (e->rid && t->sink.response) { t->sink.response(t->sink.ctx, e->rid, e->body); return; }   /* the front end's own request: its error */
    if (t->sink.error) t->sink.error(t->sink.ctx, e->text);
}

static void acp_line(Turn *t, const char *line)
{
    AcEvent ev[8];
    int n = ac_parse(&t->ac, line, t->acp_auth[0] ? t->acp_auth : NULL, ev, 8);
    for (int i = 0; i < n; i++) {
        AcEvent *e = &ev[i];
        switch (e->kind) {
        case AC_READY:
            t->can_load = e->can_load;
            t->can_resume = e->can_resume;
            t->can_images = e->images;
            if (e->auth && t->acp_auth[0]) put(t, ac_authenticate(&t->ac, t->acp_auth)); else acp_open(t);
            break;
        case AC_AUTHED: acp_open(t); break;
        case AC_SESSION: {
            int resumed = t->session[0] && !strcmp(t->session, e->id);
            t->loading = 0;
            if (e->body && t->sink.catalog) t->sink.catalog(t->sink.ctx, e->body);
            set_session(t, e->id);
            if (t->sink.opened) t->sink.opened(t->sink.ctx, resumed, 0);
            send_pending(t);
            break;
        }
        case AC_TEXT: {
            if (t->loading) break;
            size_t k = strlen(e->text);
            t->chunk = realloc(t->chunk, t->chunk_len + k + 1);
            memcpy(t->chunk + t->chunk_len, e->text, k + 1);
            t->chunk_len += k;
            break;
        }
        case AC_THOUGHT: {
            if (t->loading) break;   /* the history, replayed: not again */
            size_t k = strlen(e->text);
            t->thinking = realloc(t->thinking, t->thinking_len + k + 1);
            memcpy(t->thinking + t->thinking_len, e->text, k + 1);
            t->thinking_len += k;
            break;
        }
        case AC_TOOL:
            if (t->loading) break;
            acp_flush(t);
            if (t->sink.tool) t->sink.tool(t->sink.ctx, e->text);
            step(t, e->item_id, e->tool_kind[0] ? e->tool_kind : "other", e->text, e->body, e->body ? "text" : NULL, TS_START);
            break;
        case AC_TOOL_UPDATE:
            if (t->loading) break;
            step(t, e->item_id, "", e->text, e->body, e->body ? "text" : NULL, e->status == 1 ? TS_DONE : e->status == 2 ? TS_FAILED : TS_UPDATE);
            break;
        case AC_PLAN: if (t->loading) break; acp_flush(t); if (t->sink.plan && e->body) t->sink.plan(t->sink.ctx, e->body); break;
        case AC_MODE: if (t->sink.mode) t->sink.mode(t->sink.ctx, e->text); break;
        case AC_OPTIONS: if (t->sink.options && e->body) t->sink.options(t->sink.ctx, e->body); break;
        case AC_REQUEST:
            acp_flush(t);
            if (!(t->sink.request && t->sink.request(t->sink.ctx, e->request_id, e->text, e->body)))
                put(t, ac_error_answer(e->request_id, -32601, "Method not supported by c3code"));   /* an answer, always: never left waiting */
            break;
        case AC_RESPONSE: if (t->sink.response) t->sink.response(t->sink.ctx, e->rid, e->body); break;
        case AC_PERMISSION:
            acp_flush(t);
            clear_appr(t);
            t->appr.id = e->request_id; e->request_id = NULL;
            t->appr.text = dup(e->text);
            t->appr.file = e->file;
            t->appr.command = e->command;
            memcpy(t->appr.opt_allow, e->opt_allow, sizeof t->appr.opt_allow);
            memcpy(t->appr.opt_always, e->opt_always, sizeof t->appr.opt_always);
            memcpy(t->appr.opt_deny, e->opt_deny, sizeof t->appr.opt_deny);
            if (t->sink.approval) t->sink.approval(t->sink.ctx, &t->appr);
            break;
        case AC_TURN_DONE:   /* the agent's own stop reason ("end_turn", "cancelled", "max_tokens", "refusal"...) */
            acp_flush(t);
            end_turn(t, e->failed, e->text, 0, 0);
            break;
        case AC_ERROR: acp_failed(t, e); break;
        }
    }
    ac_free(ev, n);
}

/* ---- Codex ---- */

static void codex_new_thread(Turn *t)   /* a fresh thread, the way the options say */
{
    int never = !strcmp(t->mode, "never"), ro = !strcmp(t->mode, "read-only") || !strcmp(t->mode, "plan");
    put(t, cx_thread_start_ex(&t->cx, t->folder, t->o_approval[0] ? t->o_approval : never ? "never" : "on-request",
                              t->o_sandbox[0] ? t->o_sandbox : never ? "danger-full-access" : ro ? "read-only" : "workspace-write",
                              t->o_model[0] ? t->o_model : NULL, t->o_daybreak, t->cx_config));
}

static void req_say(Turn *t)   /* Codex works otherwise than the mode asked: its organization doesn't allow it (roadmap 99), said once a session */
{
    const CxConn *c = &t->cx;
    char w[600];
    if (t->req_said || !(c->req.ran_appr[0] || c->req.ran_sbx[0])) return;
    if (!c->req.fallback && !(c->req.asked_appr[0] && c->req.asked_sbx[0])) return;
    if (!cx_req_words(c->req.asked_appr, c->req.asked_sbx, c->req.ran_appr, c->req.ran_sbx, c->req.src, 0, w, sizeof w)) return;
    t->req_said = 1;
    if (t->sink.said) t->sink.said(t->sink.ctx, AS_WARNING, w);
}

static void cx_opened(Turn *t, int resumed, int forked)   /* Codex's thread is open: what c3code asks of it, then what waited */
{
    if (t->sink.opened) t->sink.opened(t->sink.ctx, resumed, forked);
    skills_ask(t);   /* its skills (roadmap 48), as soon as there's a thread */
    if (t->sink.account && !t->account_said && !t->account_rid) put(t, cx_call(&t->cx, "account/read", "{\"refreshToken\":false}", &t->account_rid));   /* which account (roadmap 53) */
    if (t->o_winsbx && t->sink.sandbox && !t->sbx_asked) { t->sbx_asked = 1; put(t, cx_call(&t->cx, "windowsSandbox/readiness", NULL, &t->sbx_rid)); }   /* its sandbox on Windows (roadmap 64): once a session */
    send_pending(t);
}

static void mcp_say(Turn *t, const char *server, int ev, const char *text) { if (t->sink.mcp_fix) t->sink.mcp_fix(t->sink.ctx, server, ev, text); }   /* (roadmap 54) */
static void signed_out_say(Turn *t, const char *words);
static void sbx_say(Turn *t, int ws, const char *w) { if (t->sink.sandbox) t->sink.sandbox(t->sink.ctx, ws, w ? w : ""); }   /* (roadmap 64) */
static void sbx_setup_failed(Turn *t, const char *why)
{
    char w[600];
    t->sbx_setup_rid = 0;
    ws_setup_words(WS_SETUP_FAILED, t->sbx_elevated, why, w, sizeof w);
    sbx_say(t, WS_SETUP_FAILED, w);
}
static void codex_failed(Turn *t, const CxEvent *e)   /* an error answer: recover where the desktop always has */
{
    char m[600];
    if (e->rid && e->rid == t->steer_rid) {   /* a message while it worked, not taken (roadmap 61): back to the front end, as the next one */
        t->steer_rid = 0;
        if (t->sink.steer_failed) t->sink.steer_failed(t->sink.ctx, t->steer_text ? t->steer_text : "", e->text);
        free(t->steer_text);
        t->steer_text = NULL;
        return;
    }
    if (e->rid && e->rid == t->goal_rid) {   /* a goal it refused (roadmap 77) */
        t->goal_rid = 0;
        if (t->sink.goal_failed) t->sink.goal_failed(t->sink.ctx, e->text ? e->text : "an error");
        return;
    }
    if (e->rid && e->rid == t->skill_rid) {   /* a skill it couldn't turn off or on (roadmap 70) */
        t->skill_rid = 0;
        if (t->sink.skill_set) t->sink.skill_set(t->sink.ctx, t->skill_name, 0, 0, e->text ? e->text : "an error");
        return;
    }
    if (e->rid && (e->rid == t->ext_det_rid || e->rid == t->ext_imp_rid)) {   /* Codex couldn't say what it finds, or start bringing it over (roadmap 69) */
        int det = e->rid == t->ext_det_rid;
        if (det) t->ext_det_rid = 0; else t->ext_imp_rid = 0;
        if (t->sink.ext_import) t->sink.ext_import(t->sink.ctx, det ? EXT_FOUND : EXT_STARTED, 0, e->text ? e->text : "an error");
        return;
    }
    if (e->rid && e->rid == t->rw_rid) {   /* a rewind's fork couldn't be cut there (roadmap 67): the front end starts afresh */
        t->rw_rid = 0;
        if (t->sink.rewind_result) t->sink.rewind_result(t->sink.ctx, 0, e->text ? e->text : "an error");
        return;
    }
    if (e->rid && e->rid == t->sbx_rid) {   /* its sandbox on Windows (roadmap 64): it couldn't say; said only in the doctor */
        t->sbx_rid = 0;
        return;
    }
    if (e->rid && e->rid == t->sbx_setup_rid) { sbx_setup_failed(t, e->text); return; }
    if (e->rid && e->rid == t->perms_rid) {   /* what it may do here (roadmap 65): why not */
        t->perms_rid = 0;
        if (t->sink.permissions) t->sink.permissions(t->sink.ctx, 1, 0, e->text ? e->text : "an error");
        return;
    }
    if (e->rid && e->rid == t->hooks_rid) {   /* which hooks run (roadmap 62): why not */
        t->hooks_rid = 0;
        if (t->sink.hooks) t->sink.hooks(t->sink.ctx, 1, 0, e->text ? e->text : "an error");
        return;
    }
    if (e->rid && e->rid == t->cx.rpc_thread && t->o_fork[0] && !t->session[0]) {   /* couldn't fork: start fresh, not stuck */
        snprintf(m, sizeof m, "Couldn't fork the Codex thread (%.400s). Starting a new one instead.", e->text);
        if (t->sink.notice) t->sink.notice(t->sink.ctx, m);
        t->o_fork[0] = 0;
        codex_new_thread(t);
    } else if (e->rid && e->rid == t->cx.rpc_thread && t->session[0]) {   /* couldn't resume: a new thread */
        snprintf(m, sizeof m, "Couldn't resume the previous Codex thread (%.400s). Starting a new one.", e->text);
        if (t->sink.notice) t->sink.notice(t->sink.ctx, m);
        t->session[0] = 0;
        if (t->sink.session) t->sink.session(t->sink.ctx, "");
        codex_new_thread(t);
    } else if (e->rid && (e->rid == t->cx.rpc_thread || e->rid == t->cx.rpc_init)) {   /* no thread: say so, and stop waiting */
        snprintf(m, sizeof m, e->rid == t->cx.rpc_init ? "Codex initialize failed: %.400s" : "Codex couldn't start a thread: %.400s", e->text);
        if (t->sink.error) t->sink.error(t->sink.ctx, m);
        free(t->pending);
        t->pending = NULL;
        t->busy = 0;
        t->ready = 0;
    } else if (e->rid && e->rid == t->cx.rpc_turn) {   /* the turn didn't start: say so, and stop being busy */
        snprintf(m, sizeof m, "Codex couldn't start the turn: %.400s", e->text);
        if (t->sink.error) t->sink.error(t->sink.ctx, m);
        t->busy = 0;
        t->turn_id[0] = 0;
    } else if (e->rid && e->rid != t->cx.rpc_interrupt && t->sink.response) {
        t->sink.response(t->sink.ctx, e->rid, e->body);   /* the front end's own request: its answer, error and all */
    } else {
        if (t->sink.error) t->sink.error(t->sink.ctx, e->text);
        signed_out_say(t, e->text);   /* (roadmap 51) */
        if (!t->ready) t->busy = 0;
    }
}

/* ---- an agent that is signed out (roadmap 51): said as such, with how to sign in, once a turn ---- */
static void signed_out_say(Turn *t, const char *words)
{
    if (t->signout_said || !t->sink.error || !agent_signed_out(words)) return;
    t->signout_said = 1;
    t->sink.error(t->sink.ctx, t->kind == TK_CLAUDE ? "Claude Code is signed out (its sign-in ended and couldn't be renewed), so it didn't answer. Sign in again: claude auth login in a terminal (or run claude and type /login), then send again."
                             : t->kind == TK_CODEX ? "Codex is signed out (its sign-in ended and couldn't be renewed). Sign in again: codex logout, then codex login, in a terminal; then send again."
                             : "The agent is signed out. Sign in again with its own sign-in command in a terminal, then send again.");
}

/* ---- limits and retries (roadmap 42): work/agent_limits reads them; the front end says them ---- */
static void limit_out(Turn *t, const AgentLimit *l) { if (t->sink.limit) t->sink.limit(t->sink.ctx, l, al_should_say(&t->al_memo, l)); }
static void retry_out(Turn *t, char *line) { if (!line) return; t->retrying = 1; if (t->sink.retry) t->sink.retry(t->sink.ctx, line); free(line); }
static void retry_over(Turn *t) { if (!t->retrying) return; t->retrying = 0; if (t->sink.retry) t->sink.retry(t->sink.ctx, NULL); }

/* ---- MCP servers that didn't start (roadmap 45) ---- */
static void mcp_out(Turn *t, const McpSt *s)
{
    if (!t->sink.mcp || s->state == MS_STARTING || s->state == MS_OFF) return;
    char key[88];
    snprintf(key, sizeof key, "%.80s|%d", s->name, s->state);
    int k = 0, had = 0;
    for (; k < 8 && t->mcp_said[k][0]; k++) {
        if (!strcmp(t->mcp_said[k], key)) return;   /* said already */
        if (!strncmp(t->mcp_said[k], s->name, strlen(s->name)) && t->mcp_said[k][strlen(s->name)] == '|') had = 1;
    }
    if (s->state == MS_OK && !had) return;   /* fine, and never wasn't */
    if (k < 8) snprintf(t->mcp_said[k], sizeof t->mcp_said[k], "%s", key);
    char w[600];
    const char *agent = t->kind == TK_CODEX ? "Codex" : "Claude";
    ms_words(s, agent, t->kind == TK_CODEX ? "codex" : "claude", w, sizeof w);
    t->sink.mcp(t->sink.ctx, s, w);
}

static void codex_line(Turn *t, const char *line)
{
    CxEvent ev[8];
    int n = cx_parse(&t->cx, line, ev, 8);
    for (int i = 0; i < n; i++) {
        CxEvent *e = &ev[i];
        if (e->kind != CX_RETRY && e->kind != CX_LIMIT && e->kind != CX_RESPONSE && e->kind != CX_NOTE && e->kind != CX_MCP && e->kind != CX_PLAN && e->kind != CX_SKILLS_CHANGED && e->kind != CX_TASK && e->kind != CX_SIDE) retry_over(t);   /* it's moving again */
        switch (e->kind) {
        case CX_MCP: { cJSON *j = cJSON_Parse(e->body); McpSt ms; if (ms_from_codex(j, &ms)) mcp_out(t, &ms); cJSON_Delete(j); break; }
        case CX_MCP_LOGIN: {   /* an MCP server's sign-in, done (roadmap 54) */
            cJSON *j = cJSON_Parse(e->body);
            const char *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "name")), *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "error"));
            char w[600];
            if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "success"))) {
                snprintf(w, sizeof w, "The MCP server %s is signed in: Codex can use its tools.", nm ? nm : "");
                McpSt okst = { .state = MS_OK };
                snprintf(okst.name, sizeof okst.name, "%s", nm ? nm : "");
                mcp_out(t, &okst);
                mcp_say(t, nm ? nm : "", MF_DONE, w);
            } else {
                snprintf(w, sizeof w, "Signing in to the MCP server %s didn't finish%s%.300s%s", nm ? nm : "", er ? " (" : ".", er ? er : "", er ? ")." : "");
                mcp_say(t, nm ? nm : "", MF_FAILED, w);
            }
            cJSON_Delete(j);
            break;
        }
        case CX_NOTE: {   /* what it says that isn't the reply (roadmap 43) */
            cJSON *j = cJSON_Parse(e->body);
            char w[700];
            const char *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "method"));
            if (nm && (!strcmp(nm, "externalAgentConfig/import/progress") || !strcmp(nm, "externalAgentConfig/import/completed"))) {   /* how bringing Claude Code's setup over goes (roadmap 69) */
                char *pp = cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(j, "params"));
                if (t->sink.ext_import) t->sink.ext_import(t->sink.ctx, strstr(nm, "completed") ? EXT_DONE : EXT_PROGRESS, 1, pp ? pp : "{}");
                free(pp);
                cJSON_Delete(j);
                break;
            }
            if (nm && !strcmp(nm, "hook/completed") && t->rn.hook[0]) { rn_hook(&t->rn, NULL, NULL); rn_out(t); }   /* (a hook ended: roadmap 66) */
            if (nm && !strcmp(nm, "windowsSandbox/setupCompleted")) {   /* its sandbox, set up or not (roadmap 64) */
                const cJSON *pp = cJSON_GetObjectItemCaseSensitive(j, "params");
                int ok = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(pp, "success"));
                const char *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(pp, "mode"));
                int el = md ? !strcmp(md, "elevated") : t->sbx_elevated;
                ws_setup_words(ok ? WS_SETUP_DONE : WS_SETUP_FAILED, el, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(pp, "error")), w, sizeof w);
                sbx_say(t, ok ? WS_SETUP_DONE : WS_SETUP_FAILED, w);
                cJSON_Delete(j);
                break;
            }
            int k = as_codex(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "method")), cJSON_GetObjectItemCaseSensitive(j, "params"), w, sizeof w);
            if (k && t->sink.said) t->sink.said(t->sink.ctx, k, w);
            cJSON_Delete(j);
            break;
        }
        case CX_LIMIT: { cJSON *j = cJSON_Parse(e->body); AgentLimit l[2]; int k = al_from_codex(j, l); for (int q = 0; q < k; q++) limit_out(t, &l[q]); cJSON_Delete(j); break; }
        case CX_RETRY: { signed_out_say(t, e->body); cJSON *j = cJSON_Parse(e->body); retry_out(t, al_retry_codex(j)); cJSON_Delete(j); break; }
        case CX_READY: {
            int never = !strcmp(t->mode, "never"), ro = !strcmp(t->mode, "read-only") || !strcmp(t->mode, "plan");
            (void)never; (void)ro;
            put(t, cx_initialized());
            put(t, cx_req_read(&t->cx));   /* what its organization allows (roadmap 99) */
            if (t->session[0]) put(t, cx_thread_resume_cfg(&t->cx, t->session, t->cx_config));
            else if (t->o_fork[0]) put(t, cx_thread_fork(&t->cx, t->o_fork, t->o_model[0] ? t->o_model : NULL, t->cx_config));
            else codex_new_thread(t);
            break;
        }
        case CX_THREAD: {
            int resumed = t->session[0] && !strcmp(t->session, e->id), forked = t->o_fork[0] != 0;
            if (e->model[0]) { snprintf(t->tr_model, sizeof t->tr_model, "%s", e->model); if (t->trace) trace_model(t->trace, e->model); }
            if (e->model[0] && t->sink.model) t->sink.model(t->sink.ctx, e->model);
            fast_seen(t, e->tier, NULL);   /* the tier that applies (roadmap 89) */
            set_session(t, e->id);
            t->o_fork[0] = 0;   /* (a fork is done once) */
            if (forked && t->o_revert[0]) {   /* a rewind it remembers (roadmap 67): the fork cut before that turn, before anything else */
                cJSON *p = cJSON_CreateObject();
                cJSON_AddStringToObject(p, "threadId", e->id);
                cJSON_AddStringToObject(p, "beforeTurnId", t->o_revert);
                char *ps = cJSON_PrintUnformatted(p);
                cJSON_Delete(p);
                put(t, cx_call(&t->cx, "thread/revert", ps, &t->rw_rid));
                free(ps);
                t->o_revert[0] = 0;
                break;
            }
            req_say(t);   /* (roadmap 99) */
            cx_opened(t, resumed, forked);
            if (t->cx.side.pending) put(t, cx_side_fork(&t->cx));   /* a question on the side asked before it was open (roadmap 94) */
            break;
        }
        case CX_SIDE:   /* a question on the side (roadmap 94): forked, so asked; or its answer, or why not, and the fork closed */
            if (e->id[0]) { put(t, cx_side_inject(&t->cx)); put(t, cx_side_turn(&t->cx)); break; }
            if (t->sink.side) t->sink.side(t->sink.ctx, !e->failed, e->text ? e->text : "");
            put(t, cx_side_close(&t->cx));
            break;
        case CX_TASK: {   /* one of its subagents, started or ended (roadmap 93): a task, as Claude Code's background work is (44) */
            if (t->sink.task_msg) t->sink.task_msg(t->sink.ctx, e->body);
            cJSON *j = cJSON_Parse(e->body);
            int which = -1, r = at_apply(&t->tasks, j, &which);
            if (r != AT_NONE && t->sink.tasks) t->sink.tasks(t->sink.ctx, &t->tasks, r == AT_ENDED ? which : -1);
            cJSON_Delete(j);
            break;
        }
        case CX_TIER: fast_seen(t, e->tier, NULL); break;   /* changed by a turn (roadmap 89) */
        case CX_TURN_STARTED:
            if (e->id[0] && !strcmp(e->id, t->turn_id)) break;   /* (its start, said again: turn/start's answer, then turn/started) */
            if (!t->busy) { t->busy = 1; if (t->sink.agent_turn) t->sink.agent_turn(t->sink.ctx); }   /* a turn it started itself (its goal, roadmap 77) */
            snprintf(t->turn_id, sizeof t->turn_id, "%s", e->id); if (t->sink.turn_ids && t->session[0]) t->sink.turn_ids(t->sink.ctx, t->session, NULL, NULL, e->id); break;   /* (its turn's id, kept: roadmap 67) */
        case CX_TEXT: if (t->rn.thinking || t->rn.held[0]) { rn_think_done(&t->rn); t->rn.held[0] = 0; rn_out(t); }
            tr_text(t, e->text); if (t->sink.text) t->sink.text(t->sink.ctx, e->text); break;
        case CX_TOOL:
            snprintf(t->item_id, sizeof t->item_id, "%s", e->item_id);   /* an approval may name only this */
            snprintf(t->item_text, sizeof t->item_text, "%s", e->raw ? e->raw : e->text ? e->text : "");   /* a command as it is */
            t->cx.item_id = t->item_id;
            t->cx.item_text = t->item_text;
            if (t->sink.tool) t->sink.tool(t->sink.ctx, e->text);
            step(t, e->item_id, e->step_kind[0] ? e->step_kind : e->file ? "edit" : e->mcp ? "mcp" : "command", e->text, e->body, e->body ? "diff" : NULL, TS_START);
            rn_step(&t->rn, e->item_id, e->text, rn_now());   /* what's running now (roadmap 66) */
            rn_out(t);
            break;
        case CX_TOOL_DONE: step(t, e->item_id, "command", NULL, e->body, e->body ? "text" : NULL, e->failed ? TS_FAILED : TS_DONE); rn_step_done(&t->rn, e->item_id); rn_out(t); break;
        case CX_PROGRESS: {   /* what's running now (roadmap 66): a command's output as it comes; a hook that started */
            cJSON *j = cJSON_Parse(e->body);
            const char *m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "method"));
            const cJSON *p = cJSON_GetObjectItemCaseSensitive(j, "params"), *run = cJSON_GetObjectItemCaseSensitive(p, "run");
            if (m && !strcmp(m, "model/safetyBuffering/updated")) {   /* the reply held for a safety check (roadmap 74): while its front end would show it */
                const cJSON *rs = cJSON_GetObjectItemCaseSensitive(p, "reasons"), *x;
                const char *why[8];
                int nw = 0;
                cJSON_ArrayForEach(x, rs) if (cJSON_IsString(x) && nw < 8) why[nw++] = x->valuestring;
                rn_held(&t->rn, why, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p, "showBufferingUi")) ? nw : -1);
                const char *fm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "fasterModel")), *md = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "model"));
                if (fm && *fm && !t->held_noted && t->sink.said) {   /* once: a model whose replies aren't held this way */
                    char w[400];
                    snprintf(w, sizeof w, "Codex holds %.100s's replies for a safety check before it shows them; %.100s's aren't held this way.", md && *md ? md : "this model", fm);
                    t->held_noted = 1;
                    t->sink.said(t->sink.ctx, AS_NOTICE, w);
                }
            } else if (m && !strcmp(m, "item/mcpToolCall/progress")) rn_output(&t->rn, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "itemId")), cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "message")));   /* an MCP tool's progress (roadmap 74) */
            else if (m && !strcmp(m, "item/reasoning/summaryTextDelta")) rn_think_text(&t->rn, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "delta")));   /* its thinking, as it comes (roadmap 73) */
            else if (m && !strcmp(m, "item/reasoning/summaryPartAdded")) rn_think_part(&t->rn);
            else if (m && !strcmp(m, "item/reasoning/textDelta")) rn_think_raw(&t->rn);   /* ...its reasoning as text, as a local model gives it (roadmap 102): thinking, with no heading */
            else if (m && !strcmp(m, "hook/started")) rn_hook(&t->rn, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(run, "eventName")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(run, "eventName")) : "a",
                                                         cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(run, "statusMessage")));
            else rn_output(&t->rn, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "itemId")), cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(p, "delta")));
            cJSON_Delete(j);
            rn_out(t);
            break;
        }
        case CX_GOAL: {   /* its own goal, as it stands (roadmap 77) */
            CgGoal g;
            if (!e->body) memset(&g, 0, sizeof g);
            else if (!cg_parse(e->body, &g)) break;
            int changed = g.set != t->goal.set || strcmp(g.status, t->goal.status);
            t->goal = g;
            cg_running(&g, t->rn.goal, sizeof t->rn.goal);
            rn_out(t);
            if (t->sink.goal) t->sink.goal(t->sink.ctx, &g, changed);
            break;
        }
        case CX_DIFF: free(t->turn_diff); t->turn_diff = e->text ? dup(e->text) : NULL; break;   /* (roadmap 76) */
        case CX_REVIEW: {   /* its review (roadmap 75): shown as its reply, under a heading */
            size_t L = strlen(e->text ? e->text : "") + 200;
            char *m = malloc(L);
            if (!m) break;
            snprintf(m, L, "### Codex's review of %s\n\n%s", t->review_of[0] ? t->review_of : "the changes", e->text && *e->text ? e->text : "It found nothing to say.");
            tr_text(t, m);
            if (t->sink.text) t->sink.text(t->sink.ctx, m);
            free(m);
            t->rn.review[0] = 0;
            rn_out(t);
            break;
        }
        case CX_THOUGHT: if (t->rn.thinking) { rn_think_done(&t->rn); rn_out(t); } if (t->sink.thought) t->sink.thought(t->sink.ctx, e->text); break;
        case CX_UNSUPPORTED: put(t, cx_error_answer(e->request_id, "not supported here")); break;
        case CX_APPROVAL: {
            clear_appr(t);
            t->appr.id = e->request_id; e->request_id = NULL;
            if (e->reason) {   /* "rm -rf build  ·  cleans the output" */
                size_t L = strlen(e->text) + strlen(e->reason) + 8;
                t->appr.text = malloc(L);
                snprintf(t->appr.text, L, "%s  \xC2\xB7  %s", e->text, e->reason);
            } else t->appr.text = dup(e->text);
            t->appr.file = e->file;
            t->appr.mcp = e->mcp;
            t->appr.no_always = e->mcp && e->no_always;
            if (t->sink.approval) t->sink.approval(t->sink.ctx, &t->appr);
            else if (e->mcp) put(t, cx_mcp_approval_answer(t->appr.id, 2)), clear_appr(t);   /* nobody to ask: declined, not left waiting */
            break;
        }
        case CX_ASK:   /* an MCP server asks you, through Codex (roadmap 79): as Claude Code's (38) */
            clear_ask(t);
            t->ask.id = e->request_id; e->request_id = NULL;
            t->ask.codex = 1;
            snprintf(t->ask.server, sizeof t->ask.server, "%.63s", e->item_id);
            t->ask.message = e->text; e->text = NULL;
            t->ask.url_mode = e->file;
            t->ask.url = e->raw; e->raw = NULL;
            t->ask.schema = e->body; e->body = NULL;
            snprintf(t->ask.elicit_id, sizeof t->ask.elicit_id, "%.95s", e->id);
            if (t->sink.ask) t->sink.ask(t->sink.ctx, &t->ask);
            else put(t, cx_elicit_answer(t->ask.id, "cancel", NULL)), clear_ask(t);
            break;
        case CX_QUESTIONS: {   /* Codex's own questions, in Plan mode (roadmap 80): as Claude's are (39) */
            char first[600];
            int nq = mcp_ask_claude_count(e->body, first, sizeof first);
            char *order = NULL, *schema = mcp_ask_claude_schema(e->body, &order);
            if (!schema) { put(t, cx_user_input_answer(e->request_id, "{}")); free(order); break; }
            clear_ask(t);
            t->ask.id = e->request_id; e->request_id = NULL;
            t->ask.codex = t->ask.codex_own = 1;
            snprintf(t->ask.server, sizeof t->ask.server, "Codex");
            t->ask.input = e->body; e->body = NULL;
            t->ask.schema = schema;
            t->ask.order = order;
            size_t L = strlen(first) + 64;
            t->ask.message = malloc(L);
            if (t->ask.message) { if (nq > 1) snprintf(t->ask.message, L, "Codex has %d questions for you. First: %s", nq, first); else snprintf(t->ask.message, L, "%s", first); }
            if (t->sink.ask) t->sink.ask(t->sink.ctx, &t->ask);
            else put(t, cx_user_input_answer(t->ask.id, "{}")), clear_ask(t);   /* nobody to ask: no answers, not left waiting */
            break;
        }
        case CX_PROPOSED: free(t->cx_proposed); t->cx_proposed = e->text; e->text = NULL; break;   /* its plan (roadmap 80): to approve as the turn ends */
        case CX_RESOLVED:   /* answered, or taken back (the turn interrupted): not waiting any more */
            if (t->appr.id && e->request_id && !strcmp(t->appr.id, e->request_id)) { clear_appr(t); if (t->sink.approval_gone) t->sink.approval_gone(t->sink.ctx); }
            if (t->ask.id && e->request_id && !strcmp(t->ask.id, e->request_id)) { clear_ask(t); if (t->sink.ask_gone) t->sink.ask_gone(t->sink.ctx); }
            break;
        case CX_PLAN:   /* Codex's plan (roadmap 46): kept; passed on as the turn ends, so its every change isn't a new checklist */
            free(t->cx_plan); t->cx_plan = e->text; e->text = NULL;
            if (e->reason) { free(t->cx_plan_why); t->cx_plan_why = e->reason; e->reason = NULL; }
            break;
        case CX_USAGE: t->ux_in += e->u_in; t->ux_cached += e->u_cached; t->ux_cw += e->u_cw; t->ux_out += e->u_out; break;   /* (roadmap 110) */
        case CX_TURN_DONE:
            if (t->turn_diff) {   /* its changes, where there's no git (roadmap 76): the turn's last diff, counted */
                static TcSummary s;
                if (t->o_agent_changes && t->sink.changes && tc_from_diff(t->turn_diff, &s)) t->sink.changes(t->sink.ctx, &s);
                free(t->turn_diff);
                t->turn_diff = NULL;
            }
            if (t->cx_plan) {
                if (t->sink.plan) t->sink.plan(t->sink.ctx, t->cx_plan);
                if (t->cx_plan_why && t->sink.notice) { char m[700]; snprintf(m, sizeof m, "Why Codex changed its plan: %.600s", t->cx_plan_why); t->sink.notice(t->sink.ctx, m); }
                free(t->cx_plan); free(t->cx_plan_why); t->cx_plan = t->cx_plan_why = NULL;
            }
            if (e->body && t->sink.error) { char m[600]; snprintf(m, sizeof m, "Turn failed: %.560s", e->body); t->sink.error(t->sink.ctx, m); }   /* why, first */
            if (e->body) signed_out_say(t, e->body);   /* (roadmap 51) */
            if (e->tokens > 0 && t->trace) trace_usage(t->trace, -1, -1, -1, (long long)e->tokens);
            if (e->tokens > 0 && t->sink.usage) t->sink.usage(t->sink.ctx, e->tokens);
            if (t->ux_in > 0 || t->ux_out > 0) { t->u_in = t->ux_in; t->u_cached = t->ux_cached; t->u_cw = t->ux_cw; t->u_out = t->ux_out; t->u_has = 1; }   /* its calls, summed (roadmap 110) */
            t->ux_in = t->ux_cached = t->ux_cw = t->ux_out = 0;
            end_turn(t, e->failed, e->failed ? (e->text && !strcmp(e->text, "interrupted") ? "interrupted" : "failed") : NULL, 0, 0);
            if (t->cx_proposed && !e->failed && t->sink.approval) {   /* its plan (roadmap 80): "Implement this plan?", as Claude's is to approve (40) */
                clear_appr(t);
                t->appr.id = dup("codex-plan");
                t->appr.text = t->cx_proposed; t->cx_proposed = NULL;
                t->appr.plan = t->appr.codex_plan = 1;
                t->appr.no_always = 1;   /* (two answers: implement it, or keep planning) */
                t->sink.approval(t->sink.ctx, &t->appr);
            }
            free(t->cx_proposed); t->cx_proposed = NULL;
            break;
        case CX_RESPONSE:
            if (e->rid && e->rid == t->sub_stop_rid) { t->sub_stop_rid = 0; break; }   /* (its end says it stopped: roadmap 93) */
            if (e->rid && e->rid == t->goal_rid) {   /* a goal set, paused, resumed or cleared (roadmap 77): as it stands now */
                t->goal_rid = 0;
                cJSON *j = cJSON_Parse(e->body);
                const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "result"), *gj = cJSON_GetObjectItemCaseSensitive(res, "goal");
                CgGoal g;
                char *gs = cJSON_IsObject(gj) ? cJSON_PrintUnformatted(gj) : NULL;
                if (gs && cg_parse(gs, &g)) {
                    int changed = g.set != t->goal.set || strcmp(g.status, t->goal.status);
                    t->goal = g;
                    cg_running(&g, t->rn.goal, sizeof t->rn.goal);
                    if (t->sink.goal) t->sink.goal(t->sink.ctx, &g, changed);
                } else if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(res, "cleared")) && t->goal.set) {
                    memset(&t->goal, 0, sizeof t->goal);
                    t->rn.goal[0] = 0;
                    if (t->sink.goal) t->sink.goal(t->sink.ctx, &t->goal, 1);
                }
                free(gs);
                cJSON_Delete(j);
                break;
            }
            if (e->rid && e->rid == t->skills_rid) {   /* its skills (roadmap 48) */
                t->skills_rid = 0;
                cJSON *j = cJSON_Parse(e->body);
                if (ac_from_codex(&t->cmds, cJSON_GetObjectItemCaseSensitive(j, "result")) && t->sink.commands) t->sink.commands(t->sink.ctx, &t->cmds);
                cJSON_Delete(j);
                break;
            }
            if (e->rid && e->rid == t->steer_rid) {   /* a message while it worked (roadmap 61): taken, or back to you as the next one */
                t->steer_rid = 0;
                cJSON *j = cJSON_Parse(e->body);
                const cJSON *er = cJSON_GetObjectItemCaseSensitive(j, "error");
                if (er && t->sink.steer_failed) t->sink.steer_failed(t->sink.ctx, t->steer_text ? t->steer_text : "", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(er, "message")));
                free(t->steer_text);
                t->steer_text = NULL;
                cJSON_Delete(j);
                break;
            }
            if (e->rid && (e->rid == t->sbx_rid || e->rid == t->sbx_setup_rid)) {   /* its sandbox on Windows (roadmap 64) */
                cJSON *j = cJSON_Parse(e->body);
                const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "result"), *er = cJSON_GetObjectItemCaseSensitive(j, "error");
                const char *em = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(er, "message"));
                char w[700];
                if (e->rid == t->sbx_rid) {   /* said only when it isn't ready */
                    t->sbx_rid = 0;
                    int ws = res ? ws_status(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(res, "status"))) : WS_UNKNOWN;
                    if (ws == WS_NOT_SET_UP || ws == WS_UPDATE) { ws_thread_words(ws, w, sizeof w); sbx_say(t, ws, w); }
                    else if (ws == WS_READY) sbx_say(t, WS_READY, "");
                } else if (er || !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(res, "started"))) sbx_setup_failed(t, em ? em : "it didn't start");
                else { t->sbx_setup_rid = 0; ws_setup_words(WS_SETUP_STARTED, t->sbx_elevated, NULL, w, sizeof w); sbx_say(t, WS_SETUP_STARTED, w); }
                cJSON_Delete(j);
                break;
            }
            if (e->rid && e->rid == t->skill_rid) {   /* a skill turned off or on (roadmap 70): what took effect; then its list again */
                t->skill_rid = 0;
                cJSON *j = cJSON_Parse(e->body);
                const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "result"), *er = cJSON_GetObjectItemCaseSensitive(j, "error");
                const char *em = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(er, "message"));
                if (t->sink.skill_set) t->sink.skill_set(t->sink.ctx, t->skill_name, res != NULL, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(res, "effectiveEnabled")), em ? em : "no answer");
                cJSON_Delete(j);
                skills_ask(t);
                break;
            }
            if (e->rid && (e->rid == t->ext_det_rid || e->rid == t->ext_imp_rid)) {   /* what Codex finds of Claude Code's; or its import started (roadmap 69) */
                int det = e->rid == t->ext_det_rid;
                if (det) t->ext_det_rid = 0; else t->ext_imp_rid = 0;
                cJSON *j = cJSON_Parse(e->body);
                const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "result"), *er = cJSON_GetObjectItemCaseSensitive(j, "error");
                char *r = res ? cJSON_PrintUnformatted(res) : NULL;
                const char *em = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(er, "message"));
                if (t->sink.ext_import) t->sink.ext_import(t->sink.ctx, det ? EXT_FOUND : EXT_STARTED, r != NULL, r ? r : em ? em : "no answer");
                free(r);
                cJSON_Delete(j);
                break;
            }
            if (e->rid && e->rid == t->rw_rid) {   /* a rewind's fork, cut before that turn (roadmap 67): open, as any fork */
                t->rw_rid = 0;
                cJSON *j = cJSON_Parse(e->body);
                const cJSON *er = cJSON_GetObjectItemCaseSensitive(j, "error");
                const char *em = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(er, "message"));
                if (er) { if (t->sink.rewind_result) t->sink.rewind_result(t->sink.ctx, 0, em ? em : "an error"); }
                else { if (t->sink.rewind_result) t->sink.rewind_result(t->sink.ctx, 1, NULL); cx_opened(t, 0, 1); }
                cJSON_Delete(j);
                break;
            }
            if (e->rid && e->rid == t->perms_rid) {   /* what it may do here (roadmap 65) */
                t->perms_rid = 0;
                cJSON *j = cJSON_Parse(e->body);
                const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "result"), *er = cJSON_GetObjectItemCaseSensitive(j, "error");
                char *r = res ? cJSON_PrintUnformatted(res) : NULL;
                const char *em = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(er, "message"));
                if (t->sink.permissions) t->sink.permissions(t->sink.ctx, 1, r != NULL, r ? r : em ? em : "no answer");
                free(r);
                cJSON_Delete(j);
                break;
            }
            if (e->rid && e->rid == t->hooks_rid) {   /* which hooks run (roadmap 62) */
                t->hooks_rid = 0;
                cJSON *j = cJSON_Parse(e->body);
                const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "result"), *er = cJSON_GetObjectItemCaseSensitive(j, "error");
                char *r = res ? cJSON_PrintUnformatted(res) : NULL;
                const char *em = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(er, "message"));
                if (t->sink.hooks) t->sink.hooks(t->sink.ctx, 1, r != NULL, r ? r : em ? em : "no answer");
                free(r);
                cJSON_Delete(j);
                break;
            }
            if (e->rid && (e->rid == t->cx_mcp_login_rid || e->rid == t->cx_mcp_reload_rid)) {   /* an MCP server, fixed from c3code (roadmap 54) */
                cJSON *j = cJSON_Parse(e->body);
                const cJSON *res = cJSON_GetObjectItemCaseSensitive(j, "result"), *er = cJSON_GetObjectItemCaseSensitive(j, "error");
                const char *url = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(res, "authorizationUrl")), *em = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(er, "message"));
                char w[600];
                if (e->rid == t->cx_mcp_login_rid) {
                    t->cx_mcp_login_rid = 0;
                    if (url) mcp_say(t, t->cx_mcp_login, MF_URL, url);
                    else { snprintf(w, sizeof w, "Codex couldn't start signing in to the MCP server %s%s%.300s%s", t->cx_mcp_login, em ? " (" : ".", em ? em : "", em ? ")." : ""); mcp_say(t, t->cx_mcp_login, MF_FAILED, w); }
                } else {
                    t->cx_mcp_reload_rid = 0;
                    if (er) { snprintf(w, sizeof w, "Codex couldn't reload its MCP servers (%.300s).", em ? em : "an error"); mcp_say(t, t->cx_mcp_login, MF_FAILED, w); }
                    else mcp_say(t, t->cx_mcp_login, MF_INFO, "Codex is reloading its MCP servers: each says how it starts.");
                }
                cJSON_Delete(j);
                break;
            }
            if (e->rid && e->rid == t->account_rid) {   /* which account (roadmap 53) */
                t->account_rid = 0;
                cJSON *j = cJSON_Parse(e->body);
                char w[400];
                if (agent_account_codex(cJSON_GetObjectItemCaseSensitive(j, "result"), w, sizeof w) && t->sink.account) { t->account_said = 1; t->sink.account(t->sink.ctx, w); }
                cJSON_Delete(j);
                break;
            }
            if (t->sink.response) t->sink.response(t->sink.ctx, e->rid, e->body);
            break;
        case CX_SKILLS_CHANGED: skills_ask(t); break;
        case CX_INTERRUPT_ACK: if (t->sink.interrupt_ack) t->sink.interrupt_ack(t->sink.ctx); break;
        case CX_ERROR: codex_failed(t, e); break;
        case CX_REQ: req_say(t); break;   /* (said once it's known what Codex works with: roadmap 99) */
        }
    }
    cx_free(ev, n);
}

/* ---- Claude ---- */

/* ---- a model or an effort switched in a running session (roadmap 55): set_model, apply_flag_settings then get_settings
 * (which says what it applied); asked for during a turn, sent when the turn ends ---- */
/* ---- MCP servers fixed from c3code (roadmap 54) ---- */
static void mcp_wait_for(Turn *t, const char *server, int most) { snprintf(t->mcp_wait, sizeof t->mcp_wait, "%s", server); t->mcp_wait_ticks = 0; t->mcp_wait_most = most; }

int turn_mcp_fix(Turn *t, const char *server, int what)
{
    if (!server || !*server || !t->sink.write) return 0;
    if (t->kind == TK_CLAUDE) {
        put(t, what == MCPF_SIGNIN ? cs_mcp("c3-mcp-auth", "mcp_authenticate", server, -1)
             : what == MCPF_RESTART ? cs_mcp("c3-mcp-reconnect", "mcp_reconnect", server, -1)
             : cs_mcp("c3-mcp-toggle", "mcp_toggle", server, 0));
        snprintf(t->cx_mcp_login, sizeof t->cx_mcp_login, "%s", server);   /* (which server the answer is about) */
        return 1;
    }
    if (t->kind == TK_CODEX && what != MCPF_OFF) {
        char p[200];
        snprintf(t->cx_mcp_login, sizeof t->cx_mcp_login, "%s", server);
        if (what == MCPF_SIGNIN) {
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "name", server);
            if (t->session[0]) cJSON_AddStringToObject(o, "threadId", t->session);
            char *ps = cJSON_PrintUnformatted(o);
            cJSON_Delete(o);
            put(t, cx_call(&t->cx, "mcpServer/oauth/login", ps, &t->cx_mcp_login_rid));
            free(ps);
        } else { snprintf(p, sizeof p, "{}"); put(t, cx_call(&t->cx, "config/mcpServer/reload", p, &t->cx_mcp_reload_rid)); }
        return 1;
    }
    return 0;
}

int turn_mcp_callback(Turn *t, const char *server, const char *url)   /* the address a remote browser ended on (roadmap 54b) */
{
    if (t->kind != TK_CLAUDE || !server || !*server || !url || !*url || !t->sink.write) return 0;
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "mcp_oauth_callback_url");
    cJSON_AddStringToObject(r, "serverName", server);
    cJSON_AddStringToObject(r, "callbackUrl", url);
    cJSON *m = cJSON_CreateObject();
    cJSON_AddStringToObject(m, "type", "control_request");
    cJSON_AddStringToObject(m, "request_id", "c3-mcp-callback");
    cJSON_AddItemToObject(m, "request", r);
    put(t, cJSON_PrintUnformatted(m));
    cJSON_Delete(m);
    snprintf(t->cx_mcp_login, sizeof t->cx_mcp_login, "%s", server);
    if (!t->mcp_wait[0]) mcp_wait_for(t, server, 60);
    return 1;
}

void turn_tick(Turn *t)
{
    if (!t->mcp_wait[0]) return;
    t->mcp_wait_ticks++;
    if (t->mcp_wait_ticks > t->mcp_wait_most) {
        char w[300];
        snprintf(w, sizeof w, "The MCP server %s didn't connect within %d %s, so c3code stopped asking.", t->mcp_wait, t->mcp_wait_most >= 120 ? t->mcp_wait_most / 60 : t->mcp_wait_most, t->mcp_wait_most >= 120 ? "minutes" : "seconds");
        char nm[80];
        snprintf(nm, sizeof nm, "%s", t->mcp_wait);
        t->mcp_wait[0] = 0;
        mcp_say(t, nm, MF_FAILED, w);
        return;
    }
    if (t->kind == TK_CLAUDE && t->mcp_wait_ticks % 3 == 0) put(t, cs_mcp("c3-mcp-status", "mcp_status", NULL, -1));
}

static int mcp_answer(Turn *t, const char *rid, const cJSON *j)   /* Claude Code's answer to one of these: 1 if it was */
{
    if (!rid || strncmp(rid, "c3-mcp-", 7)) return 0;
    const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "subtype")), *err = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "error")),
               *code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "error_code"));
    const cJSON *body = cJSON_GetObjectItemCaseSensitive(j, "response");
    int ok = sub && !strcmp(sub, "success");
    const char *nm = t->cx_mcp_login;
    char w[700];
    if (!ok && strcmp(rid, "c3-mcp-status")) {
        if (code && !strcmp(code, "mcp_policy_blocked")) snprintf(w, sizeof w, "Your organization's policy blocks the MCP server %s: only an administrator can allow it.", nm);
        else if (code && !strcmp(code, "mcp_client_registration_unavailable")) snprintf(w, sizeof w, "The MCP server %s doesn't let Claude Code register to sign in, so it can't sign in from here: its own setup has to change.", nm);
        else if (!strcmp(rid, "c3-mcp-callback")) snprintf(w, sizeof w, "Signing in to the MCP server %s didn't finish%s%.300s%s", nm, err ? " (" : ".", err ? err : "", err ? ")." : "");
        else snprintf(w, sizeof w, "Claude Code couldn't %s the MCP server %s%s%.300s%s", !strcmp(rid, "c3-mcp-auth") ? "start signing in to" : !strcmp(rid, "c3-mcp-reconnect") ? "start again" : "turn off", nm, err ? " (" : ".", err ? err : "", err ? ")." : "");
        if (!strcmp(rid, "c3-mcp-callback")) t->mcp_wait[0] = 0;
        mcp_say(t, nm, MF_FAILED, w);
        return 1;
    }
    if (!strcmp(rid, "c3-mcp-auth")) {
        const char *url = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(body, "authUrl"));
        if (url) { mcp_say(t, nm, MF_URL, url); mcp_wait_for(t, nm, 600); }   /* ten minutes, asked about every few seconds */
        else { mcp_wait_for(t, nm, 30); put(t, cs_mcp("c3-mcp-status", "mcp_status", NULL, -1)); }   /* (nothing to do: it says how it is) */
    } else if (!strcmp(rid, "c3-mcp-reconnect")) {
        snprintf(w, sizeof w, "The MCP server %s is starting again.", nm);
        mcp_say(t, nm, MF_INFO, w);
        mcp_wait_for(t, nm, 30);
        put(t, cs_mcp("c3-mcp-status", "mcp_status", NULL, -1));
    } else if (!strcmp(rid, "c3-mcp-toggle")) {
        snprintf(w, sizeof w, "The MCP server %s is off for this session: Claude Code won't use its tools until the session starts again.", nm);
        McpSt off = { .state = MS_OFF };
        snprintf(off.name, sizeof off.name, "%s", nm);
        if (t->sink.mcp) t->sink.mcp(t->sink.ctx, &off, "");   /* (no longer one in trouble) */
        mcp_say(t, nm, MF_DONE, w);
    } else if (!strcmp(rid, "c3-mcp-status") && ok && t->mcp_wait[0]) {
        const cJSON *x;
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(body, "mcpServers")) {
            const char *n = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "name")), *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "status"));
            if (!n || !st || strcmp(n, t->mcp_wait)) continue;
            char wn[80];
            snprintf(wn, sizeof wn, "%s", n);
            if (!strcmp(st, "connected")) {
                t->mcp_wait[0] = 0;
                McpSt okst = { .state = MS_OK };
                snprintf(okst.name, sizeof okst.name, "%s", wn);
                mcp_out(t, &okst);
                snprintf(w, sizeof w, "The MCP server %s is connected now: Claude Code can use its tools.", wn);
                mcp_say(t, wn, MF_DONE, w);
            } else if (!strcmp(st, "failed") && t->mcp_wait_ticks > 0) {
                t->mcp_wait[0] = 0;
                const char *e = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "error"));
                snprintf(w, sizeof w, "The MCP server %s still didn't start%s%.300s%s", wn, e ? " (" : ".", e ? e : "", e ? ")." : "");
                mcp_say(t, wn, MF_FAILED, w);
            }
        }
    }
    return 1;
}

static void model_flush(Turn *t)
{
    if (t->pend_flags & 1) { snprintf(t->req_model, sizeof t->req_model, "%s", t->pend_model); put(t, cs_set_model(t->pend_model)); }
    if (t->pend_flags & 2) { snprintf(t->req_effort, sizeof t->req_effort, "%s", t->pend_effort); put(t, cs_set_effort(t->pend_effort)); put(t, cs_get_settings()); }
    if (t->pend_flags & 4) { snprintf(t->req_mode, sizeof t->req_mode, "%s", t->pend_mode); put(t, cs_set_mode(t->pend_mode)); }
    t->pend_flags = 0;
}

static void model_answer(Turn *t, const char *rid, const char *body)
{
    if (rid && !strcmp(rid, "c3-rwf-chg")) {   /* the turn's changes, as its dry run says them (roadmap 76) */
        cJSON *hj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(hj, "subtype"));
        char *r = sub && !strcmp(sub, "success") ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(hj, "response")) : NULL;
        static TcSummary s;
        if (r && tc_from_rewind(r, &s) && t->sink.changes) t->sink.changes(t->sink.ctx, &s);
        free(r);
        cJSON_Delete(hj);
        return;
    }
    if (rid && (!strcmp(rid, "c3-rwf-dry") || !strcmp(rid, "c3-rwf"))) {   /* its files put back, or which would be (roadmap 71) */
        cJSON *hj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(hj, "subtype"));
        int ok = sub && !strcmp(sub, "success");
        char *r = ok ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(hj, "response")) : NULL;
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(hj, "error"));
        if (t->sink.rewind_files) t->sink.rewind_files(t->sink.ctx, !strcmp(rid, "c3-rwf-dry"), ok && r, r ? r : er ? er : "no answer");
        free(r);
        cJSON_Delete(hj);
        return;
    }
    if (rid && !strcmp(rid, "c3-perms")) {   /* what it may do here (roadmap 65) */
        cJSON *hj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(hj, "subtype"));
        int ok = sub && !strcmp(sub, "success");
        char *r = ok ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(hj, "response")) : NULL;
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(hj, "error"));
        if (t->sink.permissions) t->sink.permissions(t->sink.ctx, 0, ok && r, r ? r : er ? er : "no answer");
        free(r);
        cJSON_Delete(hj);
        return;
    }
    if (rid && !strcmp(rid, "c3-hooks")) {   /* which hooks run (roadmap 62) */
        cJSON *hj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(hj, "subtype"));
        int ok = sub && !strcmp(sub, "success");
        char *r = ok ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(hj, "response")) : NULL;
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(hj, "error"));
        if (t->sink.hooks) t->sink.hooks(t->sink.ctx, 0, ok && r, r ? r : er ? er : "no answer");
        free(r);
        cJSON_Delete(hj);
        return;
    }
    if (rid && !strcmp(rid, "c3-unsteer")) {   /* a message sent while it works, taken back, or too late (roadmap 88) */
        cJSON *uj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(uj, "subtype"));
        int ok = sub && !strcmp(sub, "success"), i = -1;
        for (int k = 0; k < t->cl_nwait; k++) if (t->cl_wait[k].cancelling) i = k;
        char *r = ok ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(uj, "response")) : NULL;
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(uj, "error"));
        if (i >= 0) {
            int what = !ok ? TS_STEER_FAILED : cs_cancel_answer(r) ? TS_STEER_BACK : TS_STEER_LATE;
            if (t->sink.steer_state) t->sink.steer_state(t->sink.ctx, what, what == TS_STEER_FAILED ? (er && *er ? er : "Claude Code couldn't say") : t->cl_wait[i].text);
            if (what == TS_STEER_FAILED && !t->cl_wait[i].taken) t->cl_wait[i].cancelling = 0;   /* (still waiting) */
            else wait_drop(t, i);
        }
        free(r);
        cJSON_Delete(uj);
        return;
    }
    if (rid && !strcmp(rid, "c3-bg")) {   /* sent to the background (roadmap 95), or it had ended already */
        cJSON *bj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(bj, "subtype"));
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(bj, "error"));
        char *r = sub && !strcmp(sub, "success") ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(bj, "response")) : NULL, m[400];
        if (!r) { snprintf(m, sizeof m, "It wasn't sent to the background: %s", er && *er ? er : "Claude Code couldn't."); if (t->sink.error) t->sink.error(t->sink.ctx, m); }
        else {
            if (cs_background_answer(r)) snprintf(m, sizeof m, "Sent to the background: %s. Claude Code goes on.", t->bg_desc);
            else snprintf(m, sizeof m, "It had already finished, so it wasn't sent to the background: %s.", t->bg_desc);
            if (t->sink.said) t->sink.said(t->sink.ctx, AS_NOTICE, m);
        }
        t->bg_desc[0] = 0;
        free(r);
        cJSON_Delete(bj);
        return;
    }
    if (rid && !strcmp(rid, "c3-cd")) {   /* Claude Code moved to another folder (roadmap 97), or asks for trust, or refused */
        cJSON *cj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cj, "subtype"));
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cj, "error"));
        char *r = sub && !strcmp(sub, "success") ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(cj, "response")) : NULL;
        char f[1200], m[1400];
        int w = r ? cs_cwd_answer(r, f, sizeof f) : CWD_REFUSED;
        if (!r) snprintf(f, sizeof f, "%s", er && *er ? er : "Claude Code couldn't.");
        if (w == CWD_MOVED) {
            snprintf(t->folder, sizeof t->folder, "%.1000s", f);
            snprintf(m, sizeof m, "Claude Code moved to %s.", f);
            if (t->sink.said) t->sink.said(t->sink.ctx, AS_NOTICE, m);
            if (t->sink.cwd) t->sink.cwd(t->sink.ctx, CWD_MOVED, f);
        } else if (w == CWD_SAME) {
            snprintf(m, sizeof m, "Claude Code is in %s already.", f);
            if (t->sink.said) t->sink.said(t->sink.ctx, AS_NOTICE, m);
        } else if (w == CWD_TRUST && t->sink.cwd) t->sink.cwd(t->sink.ctx, CWD_TRUST, f);
        else {
            if (w == CWD_TRUST) snprintf(m, sizeof m, "Claude Code didn't move: it hasn't been trusted in %s.", f);
            else snprintf(m, sizeof m, "Claude Code didn't move: %s", f);
            if (t->sink.error) t->sink.error(t->sink.ctx, m);
        }
        free(r);
        cJSON_Delete(cj);
        return;
    }
    if (rid && !strcmp(rid, "c3-st")) {   /* Claude Code's status (roadmap 96): said as its own /status would, its lines kept */
        cJSON *sj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(sj, "subtype"));
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(sj, "error"));
        char *r = sub && !strcmp(sub, "success") ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(sj, "response")) : NULL;
        char *txt = r ? cs_status_text(r) : NULL;
        if (txt) { if (t->sink.said) t->sink.said(t->sink.ctx, AS_LOCAL, txt); }
        else {
            char m[400];
            snprintf(m, sizeof m, "Claude Code's status wasn't read: %s", r ? "it said nothing." : er && *er ? er : "Claude Code couldn't say.");
            if (t->sink.error) t->sink.error(t->sink.ctx, m);
        }
        free(txt);
        free(r);
        cJSON_Delete(sj);
        return;
    }
    if (rid && !strcmp(rid, "c3-side")) {   /* a question on the side, answered (roadmap 87) */
        cJSON *sj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(sj, "subtype"));
        int ok = sub && !strcmp(sub, "success");
        char *r = ok ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(sj, "response")) : NULL, *a = NULL;
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(sj, "error"));
        if (ok && cs_side_answer(r, &a)) { if (t->sink.side) t->sink.side(t->sink.ctx, 1, a); }
        else if (t->sink.side) t->sink.side(t->sink.ctx, 0, ok ? "Claude Code gave no answer." : er && *er ? er : "Claude Code couldn't answer it.");
        free(a);
        free(r);
        cJSON_Delete(sj);
        return;
    }
    if (rid && !strcmp(rid, "c3-fill")) {   /* how full, by its own measure (roadmap 85): no answer, nothing said */
        cJSON *fj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(fj, "subtype"));
        char *r = sub && !strcmp(sub, "success") ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(fj, "response")) : NULL;
        double u = 0, w = 0, ca = 0;
        if (r && context_fill(r, &u, &w, &ca) && t->sink.fill) t->sink.fill(t->sink.ctx, u, w, ca);
        free(r);
        cJSON_Delete(fj);
        return;
    }
    if (rid && !strcmp(rid, "c3-context")) {   /* Claude Code's own account of its context (roadmap 59) */
        cJSON *cj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cj, "subtype"));
        int ok = sub && !strcmp(sub, "success");
        char *r = ok ? cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(cj, "response")) : NULL;
        const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cj, "error"));
        if (t->sink.context) t->sink.context(t->sink.ctx, ok && r, r ? r : er ? er : "no answer");
        free(r);
        cJSON_Delete(cj);
        return;
    }
    if (rid && !strncmp(rid, "c3-out-", 7)) {   /* a background task's output (roadmap 60) */
        cJSON *oj = body ? cJSON_Parse(body) : NULL;
        const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(oj, "subtype"));
        const cJSON *r = cJSON_GetObjectItemCaseSensitive(oj, "response");
        int ok = sub && !strcmp(sub, "success");
        const cJSON *tb = cJSON_GetObjectItemCaseSensitive(r, "total_bytes");
        const char *txt = ok ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r, "output")) : cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(oj, "error"));
        if (t->sink.task_output) t->sink.task_output(t->sink.ctx, rid + 7, ok, txt ? txt : "", cJSON_IsNumber(tb) ? (long long)tb->valuedouble : 0, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "truncated")));
        cJSON_Delete(oj);
        return;
    }
    if (rid && !strncmp(rid, "c3-mcp-", 7)) { cJSON *mj = body ? cJSON_Parse(body) : NULL; mcp_answer(t, rid, mj); cJSON_Delete(mj); return; }   /* (roadmap 54) */
    if (!rid || (strcmp(rid, "c3-set-model") && strcmp(rid, "c3-get-settings") && strcmp(rid, "c3-set-mode"))) return;
    cJSON *j = body ? cJSON_Parse(body) : NULL;
    const char *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "subtype"));
    int ok = sub && !strcmp(sub, "success");
    char w[700];
    if (!strcmp(rid, "c3-set-mode")) {   /* (roadmap 57) */
        const char *lb = t->mode_label[0] ? t->mode_label : t->req_mode;
        if (ok) {
            snprintf(t->live_mode, sizeof t->live_mode, "%s", t->req_mode);
            snprintf(w, sizeof w, "Claude Code is in %s mode now, in place: the session goes on, with no restart.", lb);
        } else {
            const char *er = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "error"));
            snprintf(w, sizeof w, "Claude Code didn't switch to %s mode%s%.300s%s It stays in the mode it had.", lb, er ? " (" : ".", er ? er : "", er ? ")." : "");
        }
        if (t->sink.switched) t->sink.switched(t->sink.ctx, 3, ok, w);
    } else if (!strcmp(rid, "c3-set-model")) {
        if (ok) {
            snprintf(t->live_model, sizeof t->live_model, "%s", t->req_model);
            snprintf(w, sizeof w, "Claude Code switched to %s in place: the session goes on, with no restart.", t->req_model[0] ? t->req_model : "its default model");
        } else agent_model_words(t->req_model, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "error_code")), cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "error")), w, sizeof w);
        if (t->sink.switched) t->sink.switched(t->sink.ctx, 1, ok, w);
    } else {
        const cJSON *ap = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "response"), "applied");
        const char *eff = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ap, "effort"));
        int took = ok && eff && !strcmp(eff, t->req_effort);
        if (took) {
            snprintf(t->live_effort, sizeof t->live_effort, "%s", t->req_effort);
            snprintf(w, sizeof w, "Claude Code's effort is %s now, in place: the session goes on, with no restart.", t->req_effort);
        } else snprintf(w, sizeof w, "Claude Code didn't take the effort %s%s%s%s. It stays as it was.", t->req_effort, eff ? " (it's on " : "", eff ? eff : "", eff ? ")" : "");
        if (t->sink.switched) t->sink.switched(t->sink.ctx, 2, took, w);
    }
    cJSON_Delete(j);
}

int turn_set_model(Turn *t, const char *model, const char *effort)
{
    if (t->kind != TK_CLAUDE || !t->sink.write) return 0;
    model = model ? model : "";
    effort = effort ? effort : "";
    int f = 0;
    if (strcmp(model, t->live_model)) f |= 1;
    if (strcmp(effort, t->live_effort)) {   /* (back to its default effort, or to or from Ultra Code, a mode too: only a new session does that) */
        if (!*effort || !strcmp(effort, "ultracode") || !strcmp(t->live_effort, "ultracode")) return 0;
        f |= 2;
    }
    if (!f) return 1;
    if (f & 1) snprintf(t->pend_model, sizeof t->pend_model, "%s", model);
    if (f & 2) snprintf(t->pend_effort, sizeof t->pend_effort, "%s", effort);
    t->pend_flags |= f;
    if (!t->busy) model_flush(t);
    return 1;
}

int turn_set_mode(Turn *t, const char *mode, const char *approval, const char *sandbox, const char *label)
{
    if (!t->sink.write) return 0;
    snprintf(t->mode_label, sizeof t->mode_label, "%s", label && *label ? label : mode ? mode : "");
    if (t->kind == TK_CLAUDE) {
        if (!mode || !*mode) return 0;
        if (!strcmp(mode, t->live_mode) && !(t->pend_flags & 4)) return 1;
        snprintf(t->pend_mode, sizeof t->pend_mode, "%s", mode);
        t->pend_flags |= 4;
        if (!t->busy) model_flush(t);
        return 1;
    }
    if (t->kind == TK_CODEX) {
        if (!approval || !*approval || !sandbox || !*sandbox) return 0;
        int plan = mode && !strcmp(mode, "plan");   /* Codex's Plan mode (roadmap 80): its turns say so (collaborationMode), Default after it */
        if (!strcmp(approval, t->o_approval) && !strcmp(sandbox, t->o_sandbox) && plan == t->cx_plan_mode) return 1;
        t->cx_plan_mode = plan;
        snprintf(t->o_approval, sizeof t->o_approval, "%s", approval);   /* (a new session starts with it too) */
        snprintf(t->o_sandbox, sizeof t->o_sandbox, "%s", sandbox);
        int aok, sok;
        if (!cx_req_allowed(&t->cx, approval, sandbox, &aok, &sok)) {   /* what its organization doesn't allow isn't sent, so the message goes (roadmap 99) */
            CxConn *c = &t->cx;
            if (aok) snprintf(c->next_approval, sizeof c->next_approval, "%s", approval);
            if (sok) snprintf(c->next_sandbox, sizeof c->next_sandbox, "%s", sandbox);
            char ra[24], rs[32], w[600];
            snprintf(ra, sizeof ra, "%s", aok ? approval : c->req.ran_appr);
            snprintf(rs, sizeof rs, "%s", sok ? sandbox : c->req.ran_sbx);
            cx_req_words(approval, sandbox, ra, rs, c->req.src, 1, w, sizeof w);
            snprintf(c->req.ran_appr, sizeof c->req.ran_appr, "%s", ra);
            snprintf(c->req.ran_sbx, sizeof c->req.ran_sbx, "%s", rs);
            if (t->sink.switched) t->sink.switched(t->sink.ctx, 3, 0, w);
            return 1;
        }
        snprintf(t->cx.next_approval, sizeof t->cx.next_approval, "%s", approval);
        snprintf(t->cx.next_sandbox, sizeof t->cx.next_sandbox, "%s", sandbox);
        snprintf(t->cx.req.ran_appr, sizeof t->cx.req.ran_appr, "%s", approval);   /* (what it runs with from the next turn) */
        snprintf(t->cx.req.ran_sbx, sizeof t->cx.req.ran_sbx, "%s", sandbox);
        char w[300];
        snprintf(w, sizeof w, "Codex works in %s mode from your next message, in place: the session goes on, with no restart.", t->mode_label);
        if (t->sink.switched) t->sink.switched(t->sink.ctx, 3, 1, w);
        return 1;
    }
    return 0;
}

void turn_session_mode(Turn *t, const char *mode) { snprintf(t->live_mode, sizeof t->live_mode, "%s", mode ? mode : ""); }

void turn_session_model(Turn *t, const char *model, const char *effort)
{
    snprintf(t->live_model, sizeof t->live_model, "%s", model ? model : "");
    snprintf(t->live_effort, sizeof t->live_effort, "%s", effort ? effort : "");
    t->pend_flags = 0;
}

static void claude_uuid(Turn *t, const char *line)   /* Claude Code's last entry so far, in its main conversation (roadmap 67) */
{
    if (!strstr(line, "\"uuid\"") || (!strstr(line, "\"type\":\"assistant\"") && !strstr(line, "\"type\":\"user\""))) return;
    cJSON *j = cJSON_Parse(line);
    const char *ty = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "type")), *u = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "uuid"));
    if (ty && (!strcmp(ty, "assistant") || !strcmp(ty, "user")) && u && *u && !cJSON_IsString(cJSON_GetObjectItemCaseSensitive(j, "parent_tool_use_id")))
        snprintf(t->cl_last_uuid, sizeof t->cl_last_uuid, "%s", u);
    cJSON_Delete(j);
}

void turn_seed_uuid(Turn *t, const char *uuid) { if (uuid && !t->cl_last_uuid[0]) snprintf(t->cl_last_uuid, sizeof t->cl_last_uuid, "%s", uuid); }

static void new_uuid(char *out)   /* a random UUID (version 4), for a message c3code sends */
{
    static unsigned long long s;
    if (!s) s = pl_wall_ms() ^ ((unsigned long long)(size_t)&s << 16) ^ 0x9E3779B97F4A7C15ULL;
    unsigned char b[16];
    for (int i = 0; i < 16; i++) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; b[i] = (unsigned char)(s >> 24); }
    b[6] = (unsigned char)((b[6] & 0x0F) | 0x40); b[8] = (unsigned char)((b[8] & 0x3F) | 0x80);
    sprintf(out, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
}

static char *claude_prompt(Turn *t, char *m)   /* Claude: the message gets its own uuid, and the turn's ids are kept (roadmap 67) */
{
    cJSON *j = m ? cJSON_Parse(m) : NULL;
    if (!j) return m;
    char u[40];
    new_uuid(u);
    cJSON_AddStringToObject(j, "uuid", u);
    char *r = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!r) return m;
    free(m);
    if (t->sink.turn_ids && t->session[0] && t->cl_last_uuid[0]) t->sink.turn_ids(t->sink.ctx, t->session, t->cl_last_uuid, u, NULL);
    snprintf(t->cl_prompt, sizeof t->cl_prompt, "%s", u);   /* (its changes, asked as it ends, where there's no git: roadmap 76) */
    return r;
}

static void wait_drop(Turn *t, int i)
{
    free(t->cl_wait[i].text);
    memmove(&t->cl_wait[i], &t->cl_wait[i + 1], sizeof t->cl_wait[0] * (size_t)(t->cl_nwait - i - 1));
    t->cl_nwait--;
}
static int wait_find(const Turn *t, const char *uuid) { for (int i = 0; i < t->cl_nwait; i++) if (!strcmp(t->cl_wait[i].uuid, uuid)) return i; return -1; }
static int claude_lifecycle(Turn *t, const char *line)   /* (roadmap 88) a message sent while it works: taken in, or done with */
{
    char u[64];
    int st = cs_lifecycle(line, u, sizeof u), i = st ? wait_find(t, u) : -1;
    if (!st) return 0;
    if (i < 0) return 1;
    if (st == CS_LC_STARTED || st == CS_LC_COMPLETED) {
        if (t->cl_wait[i].cancelling) { t->cl_wait[i].taken = 1; return 1; }   /* (being taken back: its answer says it was too late) */
        if (t->sink.steer_state) t->sink.steer_state(t->sink.ctx, TS_STEER_TAKEN, t->cl_wait[i].text);
        wait_drop(t, i);
    }
    return 1;   /* (cancelled: its answer says so) */
}
/* ---- Fast (roadmap 89): what the agent says of it, to the front end when it changes ---- */
static void fast_seen(Turn *t, const char *state, const char *reason)
{
    if (!reason) reason = "";
    if (t->fast_known && !strcmp(t->fast_st, state) && !strcmp(t->fast_why, reason)) return;
    t->fast_known = 1;
    snprintf(t->fast_st, sizeof t->fast_st, "%s", state);
    snprintf(t->fast_why, sizeof t->fast_why, "%s", reason);
    int on = t->kind == TK_CODEX ? fast_codex_is_fast(state) : !strcmp(state, "on");
    if (t->sink.fast_state) t->sink.fast_state(t->sink.ctx, on, state, t->kind == TK_CODEX ? NULL : reason);
}
int turn_set_fast(Turn *t, int sel)
{
    if (!t || !fast_choice_valid(sel)) return 0;
    t->fast_sel = sel;
    fast_tier(t);
    t->fast_known = 0;   /* (said again when the agent next says it) */
    return 1;
}

static void claude_line(Turn *t, const char *line)
{
    if (claude_lifecycle(t, line)) return;
    { char fs[16], fw[32]; if (fast_from_claude(line, fs, sizeof fs, fw, sizeof fw)) fast_seen(t, fs, fw); }   /* its init answer, a result: Fast (roadmap 89) */
    claude_uuid(t, line);
    CsEvent ev[16];
    int n = cs_parse(line, ev, 16);
    for (int i = 0; i < n; i++) {
        if (ev[i].kind != CS_RETRY && ev[i].kind != CS_LIMIT && ev[i].kind != CS_MODE && ev[i].kind != CS_NOTE && ev[i].kind != CS_TASK && ev[i].kind != CS_MCP && ev[i].kind != CS_COMMANDS) retry_over(t);   /* it's moving again */
        switch (ev[i].kind) {
        case CS_COMMANDS: {   /* its own commands (roadmap 48) */
            cJSON *j = cJSON_Parse(ev[i].input);
            if (ac_from_claude(&t->cmds, j) && t->sink.commands) t->sink.commands(t->sink.ctx, &t->cmds);
            const cJSON *acct = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "response"), "response"), "account");
            char w[400];
            if (acct && !t->account_said && t->sink.account && agent_account_claude(acct, w, sizeof w)) { t->account_said = 1; t->sink.account(t->sink.ctx, w); }   /* which account (roadmap 53), from initialize's reply */
            const cJSON *mods = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "response"), "response"), "models");
            if (cJSON_GetArraySize(mods) > 0 && t->sink.claude_models) { char *ms = cJSON_PrintUnformatted(mods); if (ms) t->sink.claude_models(t->sink.ctx, ms); free(ms); }   /* its own model list (roadmap 68) */
            cJSON_Delete(j);
            break;
        }
        case CS_MCP: {
            cJSON *j = cJSON_Parse(ev[i].input);
            McpSt ms[16];
            int k = ms_from_claude_init(j, ms, 16);
            for (int q = 0; q < k; q++) mcp_out(t, &ms[q]);
            cJSON_Delete(j);
            break;
        }
        case CS_TASK: {   /* its background work (roadmap 44b) */
            cJSON *j = cJSON_Parse(ev[i].input);
            int which = -1, r = at_apply(&t->tasks, j, &which);
            if (r != AT_NONE && t->sink.tasks) t->sink.tasks(t->sink.ctx, &t->tasks, r == AT_ENDED ? which : -1);
            cJSON_Delete(j);
            break;
        }
        case CS_NOTE: {   /* what it says that isn't the reply (roadmap 43) */
            cJSON *j = cJSON_Parse(ev[i].input);
            { const char *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "subtype")); if (st && !strcmp(st, "hook_response") && t->rn.hook[0]) { rn_hook(&t->rn, NULL, NULL); rn_out(t); } }   /* (a hook ended: roadmap 66) */
            static char w[16000];   /* (a local command's answer can be long) */
            char id[96];
            int k = as_claude(j, w, sizeof w, id, sizeof id);
            { const char *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "subtype")), *fm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "fallback_model"));
              if (st && fm && !strcmp(st, "model_fallback")) snprintf(t->ran_on, sizeof t->ran_on, "%s", fm); }   /* (the turn's line says it: roadmap 90b) */
            if (k == AS_REFUSED && id[0]) tr_tool_end(t, id, 1, w);   /* the refused step, in the trace: failed, with why */
            if (k == AS_SWITCHED) {   /* the reply it began, taken back (roadmap 72): said, where c3code showed it */
                const cJSON *rx = cJSON_GetObjectItemCaseSensitive(j, "retracted_message_uuids"), *x;
                int took = 0;
                cJSON_ArrayForEach(x, rx) if (cJSON_IsString(x)) for (int q = 0; q < t->ntext_uuid; q++) if (!strcmp(t->text_uuid[q], x->valuestring)) took++;
                size_t L = strlen(w);
                if (took && L + 80 < sizeof w) snprintf(w + L, sizeof w - L, " The reply it began above is taken back: what follows is the new model's.");
            }
            if (k == AS_RESET && id[0]) set_session(t, id);   /* what Claude Code goes on with, and what's resumed next (roadmap 49) */
            if (k == AS_SIGNED_IN && id[0] && t->ask.id && !t->ask.claude && t->ask.url_mode && !strcmp(t->ask.elicit_id, id)) {   /* its link question, still open: answered for you, and closed (roadmap 50) */
                if (t->sink.said) t->sink.said(t->sink.ctx, k, w);
                put(t, cs_elicit_answer(t->ask.id, "accept", NULL));
                clear_ask(t);
                if (t->sink.ask_gone) t->sink.ask_gone(t->sink.ctx);
                cJSON_Delete(j);
                break;
            }
            if (k && t->sink.said) t->sink.said(t->sink.ctx, k, w);
            cJSON_Delete(j);
            break;
        }
        case CS_THOUGHT: if (t->sink.thought) t->sink.thought(t->sink.ctx, ev[i].text); break;   /* its thinking, whole (roadmap 103) */
        case CS_LIMIT: { cJSON *j = cJSON_Parse(ev[i].input); AgentLimit l; if (al_from_claude(j, &l)) limit_out(t, &l); cJSON_Delete(j); break; }
        case CS_RETRY: { cJSON *j = cJSON_Parse(ev[i].input); retry_out(t, al_retry_claude(j)); cJSON_Delete(j); break; }
        case CS_INIT: set_session(t, ev[i].session); if (ev[i].model[0]) { snprintf(t->tr_model, sizeof t->tr_model, "%s", ev[i].model); if (t->trace) trace_model(t->trace, ev[i].model); } break;
        case CS_TEXT: if (ev[i].id[0]) { if (t->ntext_uuid == 16) { memmove(t->text_uuid[0], t->text_uuid[1], 15 * sizeof t->text_uuid[0]); t->ntext_uuid--; } snprintf(t->text_uuid[t->ntext_uuid++], sizeof t->text_uuid[0], "%.39s", ev[i].id); }
            if (t->rn.thinking) { rn_think_done(&t->rn); rn_out(t); }   /* (it replies: no longer thinking, roadmap 73) */
            tr_text(t, ev[i].text); if (t->sink.text) t->sink.text(t->sink.ctx, ev[i].text); break;
        case CS_TOOL: tr_tool(t, ev[i].id, ev[i].tool, claude_tool_kind(ev[i].tool), ev[i].text); if (t->sink.tool) t->sink.tool(t->sink.ctx, ev[i].text); rn_step(&t->rn, ev[i].id, ev[i].text, rn_now()); rn_out(t); break;
        case CS_TOOL_RESULT: tr_tool_end(t, ev[i].id, ev[i].is_error, ev[i].text); if (ev[i].is_error && t->sink.tool_error) t->sink.tool_error(t->sink.ctx, ev[i].text); rn_step_done(&t->rn, ev[i].id); rn_out(t); break;
        case CS_GIT: {   /* what it did to the repository (roadmap 91): a signal to look again; what it did, in words */
            cJSON *j = cJSON_Parse(ev[i].input);
            char kind[24], br[160], w[1200];
            if (!strcmp(ev[i].tool, "vcs") && ag_vcs(j, kind, sizeof kind, br, sizeof br) && t->sink.git) t->sink.git(t->sink.ctx, kind, br, NULL, 0);
            else if (!strcmp(ev[i].tool, "op")) { int what = ag_words(j, w, sizeof w); if (what && t->sink.git) t->sink.git(t->sink.ctx, NULL, NULL, w, what); }
            cJSON_Delete(j);
            break;
        }
        case CS_PROGRESS: {   /* what's running now (roadmap 66): a step's seconds so far; a hook that started, and its output (92) */
            cJSON *j = cJSON_Parse(ev[i].input);
            const char *ty = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "type"));
            const cJSON *sec = cJSON_GetObjectItemCaseSensitive(j, "elapsed_time_seconds"), *par = cJSON_GetObjectItemCaseSensitive(j, "parent_tool_use_id");
            if (ty && !strcmp(ty, "tool_progress") && !cJSON_IsString(par))   /* (a subagent's own steps: its step runs, and that's what's said) */
                rn_progress(&t->rn, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "tool_use_id")), cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "tool_name")),
                            cJSON_IsNumber(sec) ? sec->valuedouble : -1, rn_now());
            else if (ty && !strcmp(ty, "system") && cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "subtype")) && !strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "subtype")), "thinking_tokens")) {   /* its thinking, as it goes (roadmap 73) */
                const cJSON *et = cJSON_GetObjectItemCaseSensitive(j, "estimated_tokens");
                rn_think_tokens(&t->rn, cJSON_IsNumber(et) ? (long long)et->valuedouble : 0);
            } else if (ty && !strcmp(ty, "system") && !strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "subtype")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "subtype")) : "", "hook_progress")) {   /* a hook's output so far (roadmap 92) */
                if (!t->rn.hook[0]) rn_hook(&t->rn, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "hook_event")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "hook_event")) : "a",
                                    cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "hook_name")));
                rn_hook_output(&t->rn, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "output")));
            } else if (ty && !strcmp(ty, "system")) rn_hook(&t->rn, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "hook_event")) ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "hook_event")) : "a",
                                                    cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "hook_name")));
            cJSON_Delete(j);
            rn_out(t);
            break;
        }
        case CS_PERMISSION: {   /* it asks to use a tool (roadmap 36): an approval, as the other agents' */
            if (!strcmp(ev[i].tool, "AskUserQuestion")) {   /* Claude's own question (roadmap 39): a question, as an MCP server's is */
                char first[600];
                int nq = mcp_ask_claude_count(ev[i].input, first, sizeof first);
                char *order = NULL, *schema = mcp_ask_claude_schema(ev[i].input, &order);
                if (!schema) { put(t, cs_permission_deny(ev[i].id, "There were no questions to answer.")); free(order); break; }
                clear_ask(t);
                t->ask.id = dup(ev[i].id);
                t->ask.claude = 1;
                snprintf(t->ask.server, sizeof t->ask.server, "Claude");
                t->ask.input = ev[i].input;
                ev[i].input = NULL;
                t->ask.schema = schema;
                t->ask.order = order;
                size_t L = strlen(first) + 64;
                t->ask.message = malloc(L);
                if (t->ask.message) { if (nq > 1) snprintf(t->ask.message, L, "Claude has %d questions for you. First: %s", nq, first); else snprintf(t->ask.message, L, "%s", first); }
                if (t->sink.ask) t->sink.ask(t->sink.ctx, &t->ask);
                else put(t, cs_permission_deny(t->ask.id, "Nobody here can answer questions: decide yourself, and say what you decided.")), clear_ask(t);   /* (not left hanging) */
                break;
            }
            clear_appr(t);
            t->appr.id = dup(ev[i].id);
            int cls = !strcmp(ev[i].reason_type, "classifier");   /* auto mode's classifier sends it to you (roadmap 37) */
            size_t L = strlen(ev[i].text ? ev[i].text : "") + strlen(ev[i].reason) + 64;
            t->appr.text = malloc(L);
            if (t->appr.text) snprintf(t->appr.text, L, "%s%s%s%s", ev[i].text ? ev[i].text : "", ev[i].reason[0] || cls ? "  \xC2\xB7  " : "", cls ? "auto mode's classifier asks you" : "", cls && ev[i].reason[0] ? ": " : "");
            if (t->appr.text && ev[i].reason[0]) { size_t k = strlen(t->appr.text); snprintf(t->appr.text + k, L - k, "%s", ev[i].reason); }   /* "what  ·  why" */
            if (ev[i].plan) { free(t->appr.text); t->appr.text = ev[i].text; ev[i].text = NULL; }   /* a plan: itself, whole */
            t->appr.plan = ev[i].plan;
            snprintf(t->appr.plan_mode, sizeof t->appr.plan_mode, "%s", ev[i].plan_mode);
            t->appr.file = ev[i].file;
            t->appr.command = !strcmp(ev[i].tool, "Bash") || !strcmp(ev[i].tool, "PowerShell");
            t->appr.no_always = ev[i].no_always;
            t->appr.input = ev[i].input;
            t->appr.suggest = ev[i].suggest;
            ev[i].input = ev[i].suggest = NULL;   /* (the approval's now) */
            snprintf(t->appr.why_kind, sizeof t->appr.why_kind, "%s", ev[i].reason_type);
            if (t->sink.approval) t->sink.approval(t->sink.ctx, &t->appr);
            break;
        }
        case CS_WITHDRAWN:   /* it stopped waiting (the turn was interrupted, or it was answered elsewhere) */
            if (t->appr.id && !strcmp(t->appr.id, ev[i].id)) { clear_appr(t); if (t->sink.approval_gone) t->sink.approval_gone(t->sink.ctx); }
            if (t->ask.id && !strcmp(t->ask.id, ev[i].id)) { clear_ask(t); if (t->sink.ask_gone) t->sink.ask_gone(t->sink.ctx); }
            break;
        case CS_ELICIT:   /* an MCP server asks you (roadmap 38) */
            clear_ask(t);
            t->ask.id = dup(ev[i].id);
            snprintf(t->ask.server, sizeof t->ask.server, "%s", ev[i].tool);
            t->ask.message = ev[i].text;
            t->ask.url = ev[i].url;
            t->ask.schema = ev[i].input;
            t->ask.order = ev[i].suggest;
            t->ask.url_mode = ev[i].url_mode;
            snprintf(t->ask.elicit_id, sizeof t->ask.elicit_id, "%s", ev[i].elicit_id);
            ev[i].text = ev[i].url = ev[i].input = ev[i].suggest = NULL;   /* (the question's now) */
            if (t->sink.ask) t->sink.ask(t->sink.ctx, &t->ask);
            else put(t, cs_elicit_answer(t->ask.id, "cancel", NULL)), clear_ask(t);   /* a front end that can't ask: dismissed, not left hanging */
            break;
        case CS_MODE: snprintf(t->live_mode, sizeof t->live_mode, "%s", ev[i].mode); if (t->sink.mode) t->sink.mode(t->sink.ctx, ev[i].mode); break;   /* Claude Code's mode, as it says (roadmap 40) */
        case CS_AGENT_ERROR: {   /* why it failed, as a code (roadmap 53) */
            char w[800];
            if (agent_error_words(ev[i].err, ev[i].text, ev[i].synthetic, w, sizeof w) && t->sink.error && !t->signout_said) {
                t->signout_said = 1;   /* (said once a turn; fix 51's reading of the words won't say it again) */
                t->sink.error(t->sink.ctx, w);
            }
            if (!strcmp(ev[i].err, "authentication_failed") && t->sink.credential) t->sink.credential(t->sink.ctx, 0, 1);
            break;
        }
        case CS_RESULT:
            {   /* what Auto mode couldn't check (roadmap 106): said once, plainly; a result that's an error for that alone isn't a failed turn */
                cJSON *uj = cJSON_Parse(line);
                char uw[800];
                int only = 0;
                if (as_unchecked(uj, uw, sizeof uw, &only)) {
                    if (t->sink.notice) t->sink.notice(t->sink.ctx, uw);
                    if (only) ev[i].is_error = 0;
                }
                cJSON_Delete(uj);
            }
            if (t->o_fork_at[0]) {   /* a rewind's fork, up to there (roadmap 67): its first result says if it took */
                t->o_fork_at[0] = 0;
                if (t->sink.rewind_result) t->sink.rewind_result(t->sink.ctx, !ev[i].is_error, ev[i].text);
            }
            if (t->sink.credential && (ev[i].expires[0] || !ev[i].is_error)) t->sink.credential(t->sink.ctx, agent_iso_time(ev[i].expires), 0);   /* when its sign-in ends, or (0) it answered: signed in (roadmap 53) */
            if (ev[i].is_error) signed_out_say(t, ev[i].text);   /* "Failed to authenticate: OAuth session expired..." (roadmap 51) */
            int rf = 0;
            if (ev[i].is_error) {   /* its words (an error result's `errors`), and why it didn't start, with the fix (roadmap 84b) */
                cJSON *rj = cJSON_Parse(line);
                char w[1500], fx[700], m[2300];
                rf = agent_result_failure(rj, w, sizeof w, fx, sizeof fx);
                cJSON_Delete(rj);
                if (t->sink.draws_results) ;   /* (said already, by the front end, from the result) */
                else if ((rf & AR_STARTUP) && t->sink.error) {
                    snprintf(m, sizeof m, "Claude Code didn't start: %s", rf & AR_WORDS ? w : "it didn't say why");
                    t->sink.error(t->sink.ctx, m);
                } else if ((rf & AR_WORDS) && !t->signout_said && t->sink.error) {   /* (unless its own error said it already, roadmap 53) */
                    snprintf(m, sizeof m, "The turn failed: %s", w);
                    t->sink.error(t->sink.ctx, m);
                }
                if (fx[0] && rf && !t->sink.draws_results && t->sink.notice) t->sink.notice(t->sink.ctx, fx);
                if (t->o_fb_hint[0] && fallback_would_help(ev[i].text) && t->sink.notice) t->sink.notice(t->sink.ctx, t->o_fb_hint);   /* its model failed, and no other is set (roadmap 90b) */
                if ((rf & AR_ACCOUNT) && t->sink.account_switch) t->sink.account_switch(t->sink.ctx);   /* (its fix said: send again, roadmap 163) */
                if (rf & AR_GONE) {   /* the conversation is gone: the next message starts a new one (its fix said so) */
                    t->session[0] = 0;
                    if (t->sink.session) t->sink.session(t->sink.ctx, "");
                }
            }
            if (t->trace) trace_usage(t->trace, ev[i].in_tokens, ev[i].out_tokens, ev[i].cache_read_tokens, -1);
            if (ev[i].in_tokens >= 0 || ev[i].out_tokens >= 0) {   /* the turn's tokens, for cost and cache (roadmap 110) */
                t->u_in = ev[i].in_tokens > 0 ? (double)ev[i].in_tokens : 0; t->u_cached = ev[i].cache_read_tokens > 0 ? (double)ev[i].cache_read_tokens : 0;
                t->u_cw = ev[i].cache_write_tokens > 0 ? (double)ev[i].cache_write_tokens : 0; t->u_out = ev[i].out_tokens > 0 ? (double)ev[i].out_tokens : 0; t->u_has = 1;
            }
            end_turn(t, ev[i].is_error, rf & AR_STARTUP ? "didn't start" : ev[i].is_error ? "stopped" : NULL, ev[i].cost, ev[i].duration_ms / 1000.0);
            if (t->o_agent_changes && t->cl_prompt[0] && t->sink.changes && t->sink.write) put(t, cs_turn_changes(t->cl_prompt));
            if (!(rf & AR_STARTUP) && t->sink.fill && t->sink.write) put(t, cs_context_fill());   /* how full now, by its own measure (roadmap 85) */   /* its changes, where there's no git (roadmap 76): asked now, said when it answers */
            t->cl_prompt[0] = 0;
            break;
        case CS_CONTROL: model_answer(t, ev[i].id, ev[i].input); break;   /* a model or an effort switched in place (roadmap 55) */
        default: break;
        }
    }
    cs_free(ev, n);
    if (!t->busy && t->pend_flags) model_flush(t);   /* (a switch asked for during the turn: now) */
}

void turn_line(Turn *t, const char *line)
{
    if (!line) return;
    if (t->sink.raw) t->sink.raw(t->sink.ctx, line);
    if (t->kind == TK_CODEX) codex_line(t, line);
    else if (t->kind == TK_ACP) acp_line(t, line);
    else claude_line(t, line);
}

int turn_steer(Turn *t, const char *text)
{
    if (!t->busy || !t->sink.write || !text || !*text) return 0;
    if (t->kind == TK_CLAUDE) {   /* its uuid, so Claude Code says when it takes it in, and it can be taken back until then (roadmap 88) */
        char u[40];
        new_uuid(u);
        if (t->cl_nwait == TURN_MAX_WAITING) { free(t->cl_wait[0].text); memmove(&t->cl_wait[0], &t->cl_wait[1], sizeof t->cl_wait[0] * (TURN_MAX_WAITING - 1)); t->cl_nwait--; }
        snprintf(t->cl_wait[t->cl_nwait].uuid, sizeof t->cl_wait[0].uuid, "%s", u);
        t->cl_wait[t->cl_nwait].text = dup(text);
        t->cl_wait[t->cl_nwait].cancelling = t->cl_wait[t->cl_nwait].taken = 0;
        t->cl_nwait++;
        put(t, cs_user_message_next(text, t->session, u));
        return 1;
    }
    if (t->kind != TK_CODEX || !t->session[0] || !t->turn_id[0] || t->steer_rid) return 0;
    cJSON *p = cJSON_CreateObject(), *in = cJSON_AddArrayToObject(p, "input"), *it = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", t->session);
    cJSON_AddStringToObject(p, "expectedTurnId", t->turn_id);
    cJSON_AddStringToObject(it, "type", "text");
    cJSON_AddStringToObject(it, "text", text);
    cJSON_AddItemToArray(in, it);
    char *ps = cJSON_PrintUnformatted(p);
    cJSON_Delete(p);
    free(t->steer_text);
    t->steer_text = dup(text);
    put(t, cx_call(&t->cx, "turn/steer", ps, &t->steer_rid));
    free(ps);
    return 1;
}

int turn_sandbox_setup(Turn *t, int elevated)
{
    if (t->kind != TK_CODEX || !t->sink.write || !t->ready) return 0;
    char *ps = ws_setup_params(elevated, t->folder);
    t->sbx_elevated = elevated;
    put(t, cx_call(&t->cx, "windowsSandbox/setupStart", ps, &t->sbx_setup_rid));
    free(ps);
    return 1;
}

int turn_rewind_files(Turn *t, const char *user_message_id, int dry_run)
{
    if (t->kind != TK_CLAUDE || !t->sink.write || !user_message_id || !*user_message_id) return 0;
    put(t, cs_rewind_files(user_message_id, dry_run));
    return 1;
}

int turn_skill_set(Turn *t, const char *name, const char *path, int enabled)
{
    if (t->kind != TK_CODEX || !t->sink.write || !t->ready || t->skill_rid || !path || !*path) return 0;
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "path", path);
    cJSON_AddBoolToObject(p, "enabled", enabled);
    char *ps = cJSON_PrintUnformatted(p);
    cJSON_Delete(p);
    snprintf(t->skill_name, sizeof t->skill_name, "%s", name ? name : "");
    put(t, cx_call(&t->cx, "skills/config/write", ps, &t->skill_rid));
    free(ps);
    return 1;
}

int turn_ext_detect(Turn *t)
{
    if (t->kind != TK_CODEX || !t->sink.write || !t->ready || t->ext_det_rid) return 0;
    char *ps = ei_detect_params(t->folder);
    put(t, cx_call(&t->cx, "externalAgentConfig/detect", ps, &t->ext_det_rid));
    free(ps);
    return 1;
}

int turn_ext_import(Turn *t, const char *params_json)
{
    if (t->kind != TK_CODEX || !t->sink.write || !t->ready || !params_json || t->ext_imp_rid) return 0;
    put(t, cx_call(&t->cx, "externalAgentConfig/import", params_json, &t->ext_imp_rid));
    return 1;
}

int turn_permissions(Turn *t)
{
    if (!t->sink.write) return 0;
    if (t->kind == TK_CLAUDE) { put(t, cs_permission_rules()); return 1; }
    if (t->kind != TK_CODEX || !t->session[0]) return 0;
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "cwd", t->folder);
    cJSON_AddFalseToObject(p, "includeLayers");
    char *ps = cJSON_PrintUnformatted(p);
    cJSON_Delete(p);
    put(t, cx_call(&t->cx, "config/read", ps, &t->perms_rid));
    free(ps);
    return 1;
}

int turn_hooks(Turn *t)
{
    if (!t->sink.write) return 0;
    if (t->kind == TK_CLAUDE) { put(t, cs_hooks_listing()); return 1; }
    if (t->kind != TK_CODEX || !t->session[0]) return 0;
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", t->session);
    char *ps = cJSON_PrintUnformatted(p);
    cJSON_Delete(p);
    put(t, cx_call(&t->cx, "hooks/list", ps, &t->hooks_rid));
    free(ps);
    return 1;
}

int turn_steer_waiting(const Turn *t)
{
    int n = 0;
    for (int i = 0; i < t->cl_nwait; i++) if (!t->cl_wait[i].cancelling) n++;
    return n;
}
void turn_steer_words(int what, const char *text, int in_box, char *out, unsigned cap)   /* (roadmap 88) the same words on the desktop, c3code-server and c3 tui */
{
    char line[160];
    const char *s = text && *text ? text : "(the message)";
    size_t k = 0;
    while (s[k] && s[k] != '\n' && k < 120) k++;
    snprintf(line, sizeof line, "%.*s%s", (int)k, s, s[k] && s[k] != '\n' ? "\xE2\x80\xA6" : "");
    if (what == TS_STEER_TAKEN) snprintf(out, cap, "Claude Code took in your message: %s", line);
    else if (what == TS_STEER_BACK) snprintf(out, cap, "Taken back: Claude Code hadn't taken it in, so it isn't part of the conversation%s %s", in_box ? ". It's back in the message box:" : ":", line);
    else if (what == TS_STEER_LATE) snprintf(out, cap, "Too late to take it back: Claude Code had just taken it in. %s", line);
    else snprintf(out, cap, "It wasn't taken back: %s", text && *text ? text : "Claude Code couldn't say");
}
int turn_unsteer(Turn *t)   /* (roadmap 88): the last one that still waits; one at a time */
{
    if (t->kind != TK_CLAUDE || !t->sink.write) return 0;
    for (int i = 0; i < t->cl_nwait; i++) if (t->cl_wait[i].cancelling) return 0;
    for (int i = t->cl_nwait - 1; i >= 0; i--) {
        t->cl_wait[i].cancelling = 1;
        put(t, cs_cancel_async(t->cl_wait[i].uuid));
        return 1;
    }
    return 0;
}
int turn_side_question(Turn *t, const char *question, const char *history_json)   /* (roadmap 87; Codex's, 94) */
{
    if (!t->sink.write || !question || !*question) return 0;
    if (t->kind == TK_CODEX) {   /* a fork of the thread, asked; its answer at its end (CX_SIDE) */
        char *out = NULL;
        if (!cx_side_ask(&t->cx, question, history_json, &out)) return 0;
        put(t, out);
        return 1;
    }
    if (t->kind != TK_CLAUDE) return 0;
    put(t, cs_side_question(question, history_json));
    return 1;
}

int turn_set_autocompact(Turn *t, int on)   /* (roadmap 86): then how full, again, so the meter says it */
{
    if (t->kind != TK_CLAUDE || !t->sink.write) return 0;
    put(t, cs_set_autocompact(on));
    if (t->sink.fill) put(t, cs_context_fill());
    return 1;
}

int turn_context(Turn *t)
{
    if (t->kind != TK_CLAUDE || !t->sink.write) return 0;
    put(t, cs_context_usage());
    return 1;
}

int turn_task_output(Turn *t, const char *task_id)
{
    if (t->kind != TK_CLAUDE || !t->sink.write || !task_id || !*task_id) return 0;
    put(t, cs_task_output(task_id));
    return 1;
}

int turn_stop_task(Turn *t, const char *task_id)   /* one of Claude Code's background tasks (roadmap 56), one of Codex's subagents (93), or a command of Codex's that outlived the turn (98) */
{
    if ((t->kind != TK_CLAUDE && t->kind != TK_CODEX) || !t->sink.write || !task_id) return 0;
    if (t->kind == TK_CODEX) {
        char *line = cx_sub_stop(&t->cx, task_id, &t->sub_stop_rid);
        if (!line) line = cx_cmd_stop(&t->cx, task_id, &t->sub_stop_rid);   /* (or one of its commands that outlived the turn: roadmap 98) */
        if (!line || at_stopping(&t->tasks, task_id) < 0) { free(line); return 0; }
        put(t, line);
        if (t->sink.tasks) t->sink.tasks(t->sink.ctx, &t->tasks, -1);
        return 1;
    }
    if (at_stopping(&t->tasks, task_id) < 0) return 0;
    put(t, cs_stop_task(task_id));
    if (t->sink.tasks) t->sink.tasks(t->sink.ctx, &t->tasks, -1);
    return 1;
}

int turn_status(Turn *t)   /* Claude Code's status (roadmap 96), said when it answers */
{
    if (!t || t->kind != TK_CLAUDE || !t->sink.write) return 0;
    put(t, cs_status());
    return 1;
}

int turn_set_cwd(Turn *t, const char *path, const char *trusted)   /* Claude Code moved to another folder (roadmap 97), said when it answers */
{
    if (!t || t->kind != TK_CLAUDE || !t->sink.write || !path || !*path) return 0;
    put(t, cs_set_cwd(path, trusted));
    return 1;
}

const AtTask *turn_foreground(const Turn *t)   /* (roadmap 95) */
{
    if (!t || t->kind != TK_CLAUDE) return NULL;
    for (int i = 0; i < t->tasks.n; i++)
        if (t->tasks.t[i].state == AT_RUNNING && !t->tasks.t[i].background && t->tasks.t[i].tool_use_id[0]) return &t->tasks.t[i];
    return NULL;
}

int turn_background(Turn *t, const char *task_id)   /* as Claude Code's Ctrl+B, for one task */
{
    if (!t || t->kind != TK_CLAUDE || !t->sink.write) return 0;
    const AtTask *f = NULL;
    for (int i = 0; i < t->tasks.n && !f; i++)
        if (t->tasks.t[i].state == AT_RUNNING && !t->tasks.t[i].background && t->tasks.t[i].tool_use_id[0] && (!task_id || !*task_id || !strcmp(t->tasks.t[i].id, task_id))) f = &t->tasks.t[i];
    if (!f) return 0;
    snprintf(t->bg_desc, sizeof t->bg_desc, "%s", f->desc[0] ? f->desc : "what it was running");
    put(t, cs_background_tasks(f->tool_use_id));
    return 1;
}

int turn_review(Turn *t, const char *kind, const char *arg, const char *title, const char *what)
{
    if (t->kind != TK_CODEX || !t->ready || !t->session[0] || t->busy || !t->sink.write) return 0;
    t->last_error[0] = 0;
    at_forget_ended(&t->tasks);
    snprintf(t->review_of, sizeof t->review_of, "%s", what && *what ? what : "the changes");
    tr_begin(t, t->review_of);
    put(t, cx_review_start(&t->cx, t->session, kind, arg, title));
    t->busy = 1;
    snprintf(t->rn.review, sizeof t->rn.review, "%s", t->review_of);
    rn_out(t);
    return 1;
}

static int goal_call(Turn *t, cJSON *p, const char *method)
{
    if (t->kind != TK_CODEX || !t->ready || !t->session[0] || !t->sink.write || t->goal_rid) { cJSON_Delete(p); return 0; }
    cJSON_AddStringToObject(p, "threadId", t->session);
    cJSON_AddStringToObject(p, "origin", "user");   /* (you asked: "missing provenance does not supply user authorization") */
    char *ps = cJSON_PrintUnformatted(p);
    cJSON_Delete(p);
    put(t, cx_call(&t->cx, method, ps, &t->goal_rid));
    free(ps);
    return 1;
}
int turn_goal_set(Turn *t, const char *objective, long long budget)
{
    if (!objective || !*objective) return 0;
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "objective", objective);
    cJSON_AddStringToObject(p, "status", "active");
    if (budget > 0) cJSON_AddNumberToObject(p, "tokenBudget", (double)budget);
    return goal_call(t, p, "thread/goal/set");
}
int turn_goal_status(Turn *t, const char *status)
{
    if (!t->goal.set || !status) return 0;
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "status", status);
    return goal_call(t, p, "thread/goal/set");
}
int turn_goal_clear(Turn *t) { return t->goal.set ? goal_call(t, cJSON_CreateObject(), "thread/goal/clear") : 0; }

int turn_send(Turn *t, const char *text)
{
    t->last_error[0] = 0;
    t->signout_said = 0;
    at_forget_ended(&t->tasks);   /* a new turn: ended tasks go, running ones stay (roadmap 44b) */
    if (!text) return 0;
    tr_begin(t, text);
    if (t->kind != TK_CLAUDE && !t->ready) { free(t->pending); t->pending = dup(text); t->busy = 1; return 1; }   /* waits for the session */
    if (t->kind == TK_CODEX) { skill_for(t, text); collab_for(t); put(t, cx_turn_start(&t->cx, t->session, text)); }
    else if (t->kind == TK_ACP) put(t, ac_prompt(&t->ac, t->session, text));
    else { char *m = claude_prompt(t, cs_user_message(text, t->session[0] ? t->session : NULL)); if (!m) return 0; put(t, m); }
    t->busy = 1;
    return 1;
}

int turn_send_with(Turn *t, const char *text, const TurnSendOpts *o)
{
    at_forget_ended(&t->tasks);
    if (t->kind == TK_ACP && o && o->nacp_images && t->ready) {   /* images, as data */
        t->last_error[0] = 0;
        tr_begin(t, text);
        put(t, ac_prompt_images(&t->ac, t->session, text, o->acp_images, o->nacp_images));
        t->busy = 1;
        return 1;
    }
    if (t->kind == TK_CLAUDE && o && o->nclaude_images) {   /* images, in Claude's format */
        t->last_error[0] = 0;
        tr_begin(t, text);
        char *m = claude_prompt(t, cs_user_message_images(text, t->session[0] ? t->session : NULL, o->claude_images, o->nclaude_images));
        if (!m) return 0;
        put(t, m);
        t->busy = 1;
        return 1;
    }
    if (t->kind != TK_CODEX || !o || !t->ready) return turn_send(t, text);   /* (extras need the session) */
    tr_begin(t, text);
    if (o->model && *o->model && t->trace) trace_model(t->trace, o->model);
    CxTurnOpts co = { o->model, o->effort, o->cyber, o->summary, o->image_paths, o->nimages };
    skill_for(t, text);
    collab_for(t);
    put(t, cx_turn_start_opts(&t->cx, t->session, text, &co));
    t->busy = 1;
    return 1;
}

int turn_request(Turn *t, const char *method, const char *params_json)
{
    if (!method || t->kind == TK_CLAUDE) return 0;
    int id = 0;
    put(t, t->kind == TK_CODEX ? cx_call(&t->cx, method, params_json, &id) : ac_call(&t->ac, method, params_json, &id));
    return id;
}

int turn_respond(Turn *t, const char *id_json, const char *result_json)
{
    if (t->kind != TK_ACP || !id_json) return 0;
    put(t, ac_answer(id_json, result_json));
    return 1;
}

int turn_respond_error(Turn *t, const char *id_json, int code, const char *message)
{
    if (t->kind != TK_ACP || !id_json) return 0;
    put(t, ac_error_answer(id_json, code, message));
    return 1;
}

void turn_stop(Turn *t)
{
    if (!t->busy) return;
    if (t->kind == TK_CODEX) { put(t, cx_turn_interrupt(&t->cx, t->session, t->turn_id)); return; }
    if (t->kind == TK_ACP) { put(t, ac_cancel(t->session)); return; }
    snprintf(t->interrupt_id, sizeof t->interrupt_id, "c3s-int-%d", ++t->interrupt_seq);   /* kept: its answer names it */
    put(t, cs_interrupt(t->interrupt_id));
}

int turn_answer(Turn *t, int choice) { return turn_answer_why(t, choice, NULL); }

int turn_answer_why(Turn *t, int choice, const char *why)
{
    if (!t->appr.id || choice < 0 || choice > 2) return 0;
    if (t->appr.codex_plan) { clear_appr(t); return 1; }   /* Codex's plan (roadmap 80): nothing to tell Codex; the front end goes on (implement, or your words) */
    if (t->kind == TK_CLAUDE && choice == 2 && why && *why) {   /* a deny in your words */
        put(t, cs_permission_deny(t->appr.id, why));
        clear_appr(t);
        return 1;
    }
    if (t->kind == TK_ACP) {   /* the agent's own option for the choice ("always": only if it offered one) */
        const char *opt = choice == 2 ? t->appr.opt_deny : choice == 1 && t->appr.opt_always[0] ? t->appr.opt_always
                        : t->appr.opt_allow[0] ? t->appr.opt_allow : t->appr.opt_always;   /* no "allow once": "always" is an allow */
        put(t, ac_permission_answer(t->appr.id, opt[0] ? opt : NULL));
    } else if (t->kind == TK_CLAUDE) put(t, cs_permission_answer(t->appr.id, choice == 1 && t->appr.no_always ? 0 : choice, t->appr.input, t->appr.suggest));
    else if (t->appr.mcp) put(t, cx_mcp_approval_answer(t->appr.id, choice == 1 && t->appr.no_always ? 0 : choice));   /* an MCP tool's run (roadmap 79) */
    else put(t, cx_approval_answer(t->appr.id, choice));
    clear_appr(t);
    return 1;
}

int turn_ask_answer(Turn *t, const char *action, const char *content_json)
{
    if (!t->ask.id) return 0;
    if (t->ask.claude) {   /* Claude's question: an allow carrying the answers, or a deny that says you didn't answer */
        if (action && !strcmp(action, "accept")) {
            char *in = mcp_ask_claude_answer(t->ask.input, content_json);
            put(t, cs_permission_answer(t->ask.id, 0, in, NULL));
            free(in);
        } else put(t, cs_permission_deny(t->ask.id, action && !strcmp(action, "decline") ? "The user chose not to answer these questions. Go on without the answers, or ask in your reply." : "The user dismissed the questions without answering."));
    } else if (t->ask.codex_own) {   /* Codex's own questions (roadmap 80): the answers by question, or none */
        char *a = action && !strcmp(action, "accept") ? mcp_ask_codex_answer(t->ask.input, content_json) : NULL;
        put(t, cx_user_input_answer(t->ask.id, a ? a : "{}"));
        free(a);
    } else if (t->ask.codex) put(t, cx_elicit_answer(t->ask.id, action, content_json));   /* (roadmap 79) */
    else put(t, cs_elicit_answer(t->ask.id, action, content_json));
    clear_ask(t);
    return 1;
}

void turn_closed(Turn *t) { turn_closed_why(t, NULL); }

void turn_closed_why(Turn *t, const char *how)   /* the process ended; how, if known (its exit code, its error), goes in the trace */
{
    acp_flush(t);
    int was = t->busy;
    t->busy = 0;
    t->ready = 0;
    clear_appr(t);
    clear_ask(t);
    free(t->pending);
    t->pending = NULL;
    turn_trace_closed(t, how);
    if (was && t->sink.turn_done) t->sink.turn_done(t->sink.ctx, 1, "the agent stopped", 0, 0);
}

void turn_trace_closed(Turn *t, const char *how) { if (t->trace && t->trace->active) tr_emit(t, 1, how && *how ? how : "the agent stopped", 0); }

void turn_free(Turn *t) { free(t->cx.side.q); free(t->cx.side.boundary); t->cx.side.q = t->cx.side.boundary = NULL; for (int i = 0; i < t->cl_nwait; i++) free(t->cl_wait[i].text); t->cl_nwait = 0; free(t->cx_proposed); t->cx_proposed = NULL; free(t->turn_diff); t->turn_diff = NULL; free(t->cx_plan); free(t->cx_plan_why); t->cx_plan = t->cx_plan_why = NULL; if (t->trace) { trace_free(t->trace); free(t->trace); t->trace = NULL; } clear_appr(t); clear_ask(t); free(t->pending); free(t->chunk); free(t->thinking); free(t->mcp_json); free(t->steer_text); free(t->cx_config); free(t->o_roots); t->o_roots = NULL; t->pending = t->chunk = t->thinking = t->mcp_json = t->steer_text = t->cx_config = NULL; }
