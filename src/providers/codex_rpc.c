/* c3code providers: the Codex app-server conversation (see codex_rpc.h). */
#include "providers/codex_rpc.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dupstr(const char *s) { size_t n = strlen(s) + 1; char *r = malloc(n); memcpy(r, s, n); return r; }

static char *request(CxConn *c, const char *method, cJSON *params, int *slot)
{
    cJSON *o = cJSON_CreateObject();
    int id = ++c->next;
    if (slot) *slot = id;
    cJSON_AddNumberToObject(o, "id", id);
    cJSON_AddStringToObject(o, "method", method);
    cJSON_AddItemToObject(o, "params", params ? params : cJSON_CreateObject());
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

char *cx_initialize(CxConn *c)
{
    cJSON *p = cJSON_CreateObject(), *ci = cJSON_AddObjectToObject(p, "clientInfo");
    cJSON_AddStringToObject(ci, "name", "c3code");
    cJSON_AddStringToObject(ci, "title", "c3code");
    cJSON_AddStringToObject(ci, "version", "0.6.0");
    cJSON_AddBoolToObject(cJSON_AddObjectToObject(p, "capabilities"), "experimentalApi", 1);
    return request(c, "initialize", p, &c->rpc_init);
}

char *cx_initialized(void) { return dupstr("{\"method\":\"initialized\"}"); }   /* the app-server omits "jsonrpc" */

char *cx_thread_start(CxConn *c, const char *cwd, const char *approval, const char *sandbox, const char *model)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "cwd", cwd ? cwd : ".");
    cJSON_AddStringToObject(p, "approvalPolicy", approval ? approval : "on-request");
    cJSON_AddStringToObject(p, "sandbox", sandbox ? sandbox : "workspace-write");
    if (model && *model) cJSON_AddStringToObject(p, "model", model);
    if (c && c->tier[0]) cJSON_AddStringToObject(p, "serviceTier", c->tier);
    return request(c, "thread/start", p, &c->rpc_thread);
}

static void add_config(cJSON *p, const char *config) { cJSON *c = config ? cJSON_Parse(config) : NULL; if (cJSON_IsObject(c)) cJSON_AddItemToObject(p, "config", c); else cJSON_Delete(c); }

char *cx_thread_start_ex(CxConn *c, const char *cwd, const char *approval, const char *sandbox, const char *model, int daybreak, const char *config)
{
    cJSON *p = cJSON_CreateObject();
    add_config(p, config);
    cJSON_AddStringToObject(p, "cwd", cwd ? cwd : ".");
    cJSON_AddStringToObject(p, "approvalPolicy", approval ? approval : "on-request");
    cJSON_AddStringToObject(p, "sandbox", sandbox ? sandbox : "workspace-write");
    if (model && *model) cJSON_AddStringToObject(p, "model", model);
    if (c) {   /* what it asked, to set against what Codex runs with (roadmap 99) */
        snprintf(c->req.asked_appr, sizeof c->req.asked_appr, "%s", approval ? approval : "on-request");
        snprintf(c->req.asked_sbx, sizeof c->req.asked_sbx, "%s", sandbox ? sandbox : "workspace-write");
    }
    if (daybreak) cJSON_AddBoolToObject(p, "daybreakEnabled", 1);
    if (c && c->tier[0]) cJSON_AddStringToObject(p, "serviceTier", c->tier);   /* Fast, or not (roadmap 89) */
    return request(c, "thread/start", p, &c->rpc_thread);
}

char *cx_thread_fork(CxConn *c, const char *from_thread, const char *model, const char *config)
{
    cJSON *p = cJSON_CreateObject();
    add_config(p, config);
    cJSON_AddStringToObject(p, "threadId", from_thread);
    if (model && *model) cJSON_AddStringToObject(p, "model", model);
    if (c && c->tier[0]) cJSON_AddStringToObject(p, "serviceTier", c->tier);
    return request(c, "thread/fork", p, &c->rpc_thread);
}

char *cx_thread_resume(CxConn *c, const char *thread_id) { return cx_thread_resume_cfg(c, thread_id, NULL); }
char *cx_thread_resume_cfg(CxConn *c, const char *thread_id, const char *config)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", thread_id);
    add_config(p, config);
    if (c && c->tier[0]) cJSON_AddStringToObject(p, "serviceTier", c->tier);
    return request(c, "thread/resume", p, &c->rpc_thread);
}

char *cx_turn_start(CxConn *c, const char *thread_id, const char *text) { return cx_turn_start_opts(c, thread_id, text ? text : "", NULL); }

char *cx_turn_start_opts(CxConn *c, const char *thread_id, const char *text, const CxTurnOpts *o)
{
    cJSON *p = cJSON_CreateObject(), *in = cJSON_CreateArray();
    cJSON_AddStringToObject(p, "threadId", thread_id);
    for (int i = 0; o && i < o->nimages; i++) {   /* images by path: codex reads them */
        cJSON *im = cJSON_CreateObject();
        cJSON_AddStringToObject(im, "type", "localImage");
        cJSON_AddStringToObject(im, "path", o->image_paths[i]);
        cJSON_AddItemToArray(in, im);
    }
    if (!o || (text && *text)) {
        cJSON *it = cJSON_CreateObject();
        cJSON_AddStringToObject(it, "type", "text");
        cJSON_AddStringToObject(it, "text", text ? text : "");
        cJSON_AddItemToArray(in, it);
    }
    if (c && c->skill_name[0] && c->skill_path[0]) {   /* a skill named in the message (roadmap 48): sent as one, as Codex's own front end does */
        cJSON *sk = cJSON_CreateObject();
        cJSON_AddStringToObject(sk, "type", "skill");
        cJSON_AddStringToObject(sk, "name", c->skill_name);
        cJSON_AddStringToObject(sk, "path", c->skill_path);
        cJSON_AddItemToArray(in, sk);
        c->skill_name[0] = c->skill_path[0] = 0;
    }
    cJSON_AddItemToObject(p, "input", in);
    if (o && o->model && *o->model) cJSON_AddStringToObject(p, "model", o->model);   /* per turn; it becomes the thread's default */
    if (o && o->effort && *o->effort) cJSON_AddStringToObject(p, "effort", o->effort);
    if (o && o->cyber && *o->cyber) cJSON_AddStringToObject(p, "cyberAccessProgram", o->cyber);
    if (o && o->summary && *o->summary) cJSON_AddStringToObject(p, "summary", o->summary);
    if (c && c->tier[0]) cJSON_AddStringToObject(p, "serviceTier", c->tier);   /* Fast, or not (roadmap 89): this turn and those after */
    if (c && c->next_approval[0]) cJSON_AddStringToObject(p, "approvalPolicy", c->next_approval);   /* a mode switched in place (roadmap 57): this turn on */
    if (c && c->next_sandbox[0]) {   /* (turn/start takes the policy itself, not thread/start's name for it) */
        cJSON *sp = cJSON_AddObjectToObject(p, "sandboxPolicy");
        cJSON_AddStringToObject(sp, "type", !strcmp(c->next_sandbox, "read-only") ? "readOnly" : !strcmp(c->next_sandbox, "danger-full-access") ? "dangerFullAccess" : "workspaceWrite");
        if (!strcmp(c->next_sandbox, "workspace-write") && c->roots && *c->roots) {   /* its other repositories stay writable (roadmap 100): a policy without them leaves them out */
            cJSON *wr = cJSON_AddArrayToObject(sp, "writableRoots");
            for (const char *d = c->roots; *d; ) {
                const char *e = strchr(d, '\n');
                size_t n = e ? (size_t)(e - d) : strlen(d);
                if (n) { char *one = malloc(n + 1); memcpy(one, d, n); one[n] = 0; cJSON_AddItemToArray(wr, cJSON_CreateString(one)); free(one); }
                d = e ? e + 1 : d + n;
            }
        }
    }
    if (c && c->next_collab[0]) {   /* Plan mode, or back to Default (roadmap 80): it stays the thread's until a turn says otherwise */
        cJSON *cm = cJSON_AddObjectToObject(p, "collaborationMode"), *st;
        cJSON_AddStringToObject(cm, "mode", c->next_collab);
        st = cJSON_AddObjectToObject(cm, "settings");
        cJSON_AddStringToObject(st, "model", o && o->model && *o->model ? o->model : c->collab_model);   /* (required, and used as it is) */
        cJSON_AddNullToObject(st, "developer_instructions");   /* (null: Codex's own for the mode) */
    }
    if (c) c->next_approval[0] = c->next_sandbox[0] = c->next_collab[0] = 0;
    return request(c, "turn/start", p, &c->rpc_turn);
}

char *cx_review_start(CxConn *c, const char *thread_id, const char *kind, const char *arg, const char *title)
{
    cJSON *p = cJSON_CreateObject(), *tg = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", thread_id ? thread_id : "");
    cJSON_AddStringToObject(tg, "type", kind ? kind : "uncommittedChanges");
    if (kind && !strcmp(kind, "baseBranch")) cJSON_AddStringToObject(tg, "branch", arg ? arg : "main");
    else if (kind && !strcmp(kind, "commit")) { cJSON_AddStringToObject(tg, "sha", arg ? arg : ""); if (title && *title) cJSON_AddStringToObject(tg, "title", title); }
    else if (kind && !strcmp(kind, "custom")) cJSON_AddStringToObject(tg, "instructions", arg ? arg : "");
    cJSON_AddItemToObject(p, "target", tg);
    cJSON_AddStringToObject(p, "delivery", "inline");
    return request(c, "review/start", p, &c->rpc_turn);   /* (answered as a turn's start) */
}

char *cx_turn_interrupt(CxConn *c, const char *thread_id, const char *turn_id)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", thread_id);
    cJSON_AddStringToObject(p, "turnId", turn_id ? turn_id : "");
    return request(c, "turn/interrupt", p, &c->rpc_interrupt);
}

char *cx_approval_answer(const char *request_id_json, int choice)
{
    static const char *d[] = { "accept", "acceptForSession", "decline" };
    cJSON *o = cJSON_CreateObject(), *id = cJSON_Parse(request_id_json ? request_id_json : "null");
    cJSON_AddItemToObject(o, "id", id ? id : cJSON_CreateNull());
    cJSON_AddStringToObject(cJSON_AddObjectToObject(o, "result"), "decision", d[choice >= 0 && choice <= 2 ? choice : 2]);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

static const char *str(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }
static const cJSON *obj(const cJSON *o, const char *k) { return cJSON_GetObjectItemCaseSensitive(o, k); }

/* A web search or an image viewed, as words (roadmap 81): by its action; Codex's own `query` says each in short */
char *cx_web_step_text(const cJSON *item)
{
    const char *type = str(item, "type"), *q = str(item, "query");
    char b[1200];
    if (type && !strcmp(type, "imageView")) snprintf(b, sizeof b, "ViewImage %.1000s", str(item, "path") ? str(item, "path") : "");
    else {
        const cJSON *a = obj(item, "action");
        const char *at = str(a, "type"), *url = str(a, "url"), *pat = str(a, "pattern");
        if (at && !strcmp(at, "openPage") && url && *url) snprintf(b, sizeof b, "WebFetch %.1000s", url);
        else if (at && !strcmp(at, "findInPage") && url && *url && pat && *pat) snprintf(b, sizeof b, "WebFetch '%.300s' in %.800s", pat, url);
        else if (q && *q) snprintf(b, sizeof b, "WebSearch %.1000s", q);
        else if (at && !strcmp(at, "search") && str(a, "query")) snprintf(b, sizeof b, "WebSearch %.1000s", str(a, "query"));
        else snprintf(b, sizeof b, "WebSearch");
    }
    return dupstr(b);
}

static char *command_text(const cJSON *cmd)   /* a string, or an argv array joined with spaces */
{
    if (cJSON_IsString(cmd)) return dupstr(cmd->valuestring);
    size_t cap = 256, len = 0;
    char *b = malloc(cap);
    b[0] = 0;
    const cJSON *a;
    cJSON_ArrayForEach(a, cmd) if (cJSON_IsString(a)) {
        size_t n = strlen(a->valuestring);
        if (len + n + 2 > cap) { cap = (len + n + 2) * 2; b = realloc(b, cap); }
        len += (size_t)snprintf(b + len, cap - len, "%s%s", len ? " " : "", a->valuestring);
    }
    return b;
}

static char *changes_text(const cJSON *changes)   /* "update app.js, add test.js" */
{
    size_t cap = 256, len = 0;
    char *b = malloc(cap);
    b[0] = 0;
    const cJSON *ch;
    cJSON_ArrayForEach(ch, changes) {
        const char *p = str(ch, "path"), *k = str(ch, "kind");
        if (!p) continue;
        size_t n = strlen(p) + (k ? strlen(k) : 0) + 4;
        if (len + n > cap) { cap = (len + n) * 2; b = realloc(b, cap); }
        len += (size_t)snprintf(b + len, cap - len, "%s%s%s%s", len ? ", " : "", k ? k : "", k ? " " : "", p);
    }
    if (!len) { free(b); return dupstr("file changes"); }
    return b;
}

static CxEvent *new_ev(CxEvent *e, CxKind k) { memset(e, 0, sizeof *e); e->kind = k; return e; }
#define NEW(k) new_ev(&ev[n], (k))

char *cx_mcp_approval_answer(const char *request_id_json, int choice)
{
    cJSON *o = cJSON_CreateObject(), *id = cJSON_Parse(request_id_json ? request_id_json : "null"), *r = cJSON_CreateObject();
    cJSON_AddItemToObject(o, "id", id ? id : cJSON_CreateNull());
    cJSON_AddStringToObject(r, "action", choice == 2 ? "decline" : "accept");
    if (choice != 2) cJSON_AddObjectToObject(r, "content");
    if (choice == 1) cJSON_AddStringToObject(cJSON_AddObjectToObject(r, "_meta"), "persist", "session");   /* not asked again in this thread */
    cJSON_AddItemToObject(o, "result", r);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

char *cx_elicit_answer(const char *request_id_json, const char *action, const char *content_json)
{
    const char *a = action && (!strcmp(action, "accept") || !strcmp(action, "decline")) ? action : "cancel";
    cJSON *o = cJSON_CreateObject(), *id = cJSON_Parse(request_id_json ? request_id_json : "null"), *r = cJSON_CreateObject();
    cJSON_AddItemToObject(o, "id", id ? id : cJSON_CreateNull());
    cJSON_AddStringToObject(r, "action", a);
    if (!strcmp(a, "accept")) {
        cJSON *c = content_json ? cJSON_Parse(content_json) : NULL;
        cJSON_AddItemToObject(r, "content", c ? c : cJSON_CreateObject());
    }
    cJSON_AddItemToObject(o, "result", r);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

static void mcp_request_from(const cJSON *params, CxEvent *e)   /* mcpServer/elicitation/request (roadmap 79) */
{
    const cJSON *meta = obj(params, "_meta");
    const char *server = str(params, "serverName"), *kind = str(meta, "codex_approval_kind");
    if (kind && !strcmp(kind, "mcp_tool_call")) {   /* Codex asks before it runs an MCP tool: an approval */
        e->kind = CX_APPROVAL;
        e->mcp = 1;
        const char *tool = str(meta, "tool_name");
        size_t cap = 1200, L = 0;
        char *b = malloc(cap);
        if (!b) return;
        L = (size_t)snprintf(b, cap, "%.60s's tool %.120s", server ? server : "an MCP server", tool ? tool : "(unnamed)");
        const cJSON *disp = obj(meta, "tool_params_display"), *p;
        int k = 0;
        if (cJSON_IsArray(disp) && cJSON_GetArraySize(disp) > 0) {
            cJSON_ArrayForEach(p, disp) {
                const char *nm = str(p, "display_name") ? str(p, "display_name") : str(p, "name");
                const cJSON *v = obj(p, "value");
                char *vs = cJSON_IsString(v) ? NULL : (v ? cJSON_PrintUnformatted(v) : NULL);
                if (L < cap) L += (size_t)snprintf(b + L, cap - L, "%s%.60s %.200s", k++ ? ", " : ": ", nm ? nm : "?", cJSON_IsString(v) ? v->valuestring : vs ? vs : "");
                free(vs);
            }
        } else {
            const cJSON *tp = obj(meta, "tool_params");
            char *ps = cJSON_IsObject(tp) && cJSON_GetArraySize(tp) > 0 ? cJSON_PrintUnformatted(tp) : NULL;
            if (ps && L < cap) L += (size_t)snprintf(b + L, cap - L, ": %.900s", ps);
            free(ps);
        }
        e->text = b;
        const cJSON *ps = obj(meta, "persist"), *x;
        e->no_always = 1;
        cJSON_ArrayForEach(x, ps) if (cJSON_IsString(x) && !strcmp(x->valuestring, "session")) e->no_always = 0;
        return;
    }
    e->kind = CX_ASK;   /* the server's own question: a form, or a link to open */
    snprintf(e->item_id, sizeof e->item_id, "%s", server ? server : "an MCP server");
    e->text = dupstr(str(params, "message") ? str(params, "message") : "");
    const char *mode = str(params, "mode");
    if (mode && !strcmp(mode, "url")) {
        e->file = 1;
        e->raw = dupstr(str(params, "url") ? str(params, "url") : "");
        if (str(params, "elicitationId")) snprintf(e->id, sizeof e->id, "%s", str(params, "elicitationId"));
    } else {
        const cJSON *sc = obj(params, "requestedSchema");
        e->body = sc ? cJSON_PrintUnformatted(sc) : dupstr("{\"type\":\"object\",\"properties\":{}}");
    }
}

void cx_request_from(const char *method, const cJSON *id, const cJSON *params, const char *item_id, const char *item_text, CxEvent *e)
{
    if (method && !strcmp(method, "mcpServer/elicitation/request")) {
        new_ev(e, CX_UNSUPPORTED);
        e->request_id = cJSON_PrintUnformatted(id);
        mcp_request_from(params, e);
        if (e->kind == CX_UNSUPPORTED) e->text = dupstr(method);
        return;
    }
    if (method && !strcmp(method, "item/tool/requestUserInput")) {   /* Codex's own questions, in Plan mode (roadmap 80) */
        const cJSON *qs = obj(params, "questions");
        new_ev(e, cJSON_IsArray(qs) && cJSON_GetArraySize(qs) > 0 ? CX_QUESTIONS : CX_UNSUPPORTED);
        e->request_id = cJSON_PrintUnformatted(id);
        if (e->kind == CX_UNSUPPORTED) { e->text = dupstr(method); return; }
        cJSON *w = cJSON_CreateObject();
        cJSON_AddItemToObject(w, "questions", cJSON_Duplicate(qs, 1));
        e->body = cJSON_PrintUnformatted(w);
        cJSON_Delete(w);
        return;
    }
    int cmd = method && !strcmp(method, "item/commandExecution/requestApproval"), file = method && !strcmp(method, "item/fileChange/requestApproval");
    new_ev(e, cmd || file ? CX_APPROVAL : CX_UNSUPPORTED);
    e->request_id = cJSON_PrintUnformatted(id);
    if (!cmd && !file) { e->text = dupstr(method ? method : "?"); return; }
    e->file = file;
    const cJSON *command = obj(params, "command");
    const char *item = str(params, "itemId"), *reason = str(params, "reason");
    if (cmd && command) e->text = command_text(command);
    else if (item && item_id && item_text && !strcmp(item, item_id)) e->text = dupstr(item_text);   /* the item it refers to */
    else e->text = dupstr(cmd ? "a command" : "file changes");
    if (reason && *reason) e->reason = dupstr(reason);
}

char *cx_user_input_answer(const char *request_id_json, const char *answers_json)
{
    cJSON *o = cJSON_CreateObject(), *id = cJSON_Parse(request_id_json ? request_id_json : "null"), *r = cJSON_CreateObject(), *a = cJSON_Parse(answers_json ? answers_json : "{}");
    cJSON_AddItemToObject(o, "id", id ? id : cJSON_CreateNull());
    cJSON_AddItemToObject(r, "answers", cJSON_IsObject(a) ? a : (cJSON_Delete(a), cJSON_CreateObject()));
    cJSON_AddItemToObject(o, "result", r);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

char *cx_error_answer(const char *request_id_json, const char *message)
{
    cJSON *o = cJSON_CreateObject(), *id = cJSON_Parse(request_id_json ? request_id_json : "null"), *err = cJSON_CreateObject();
    cJSON_AddItemToObject(o, "id", id ? id : cJSON_CreateNull());
    cJSON_AddNumberToObject(err, "code", -32601);
    cJSON_AddStringToObject(err, "message", message ? message : "not supported");
    cJSON_AddItemToObject(o, "error", err);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}


/* ---- its subagents (roadmap 93): another thread's notifications, kept apart; each start and end as a task message ---- */
static int sub_find(const CxConn *c, const char *tid) { for (int i = 0; tid && i < c->nsub; i++) if (!strcmp(c->sub[i].id, tid)) return i; return -1; }

static int sub_add(CxConn *c, const char *tid)
{
    int k = sub_find(c, tid);
    if (k >= 0) return k;
    if (c->nsub == (int)(sizeof c->sub / sizeof c->sub[0])) {   /* full: one that isn't running makes room */
        int g = -1;
        for (int i = 0; i < c->nsub && g < 0; i++) if (!c->sub[i].turn[0]) g = i;
        if (g < 0) g = 0;
        memmove(&c->sub[g], &c->sub[g + 1], sizeof c->sub[0] * (size_t)(c->nsub - g - 1));
        c->nsub--;
    }
    k = c->nsub++;
    memset(&c->sub[k], 0, sizeof c->sub[k]);
    snprintf(c->sub[k].id, sizeof c->sub[k].id, "%s", tid);
    return k;
}

static char *task_msg_k(const char *kind, const char *subtype, const char *id, const char *name, const char *status, const char *summary)   /* as Claude Code says its own tasks */
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "type", "system");
    cJSON_AddStringToObject(o, "subtype", subtype);
    cJSON_AddStringToObject(o, "task_id", id);
    cJSON_AddStringToObject(o, "description", name && *name ? name : !strcmp(kind, "Codex command") ? "a command" : "a subagent");
    cJSON_AddStringToObject(o, "task_type", kind);
    cJSON_AddBoolToObject(o, "is_backgrounded", 1);   /* (it goes on beside the thread, and can outlive its turn) */
    if (status) cJSON_AddStringToObject(o, "status", status);
    if (summary && *summary) cJSON_AddStringToObject(o, "summary", summary);
    char *r = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return r;
}
static char *task_msg(const char *subtype, const char *id, const char *name, const char *status, const char *summary) { return task_msg_k("Codex subagent", subtype, id, name, status, summary); }

/* ---- its commands that outlive the turn (roadmap 98): a command Codex 0.174.0 runs with a processId and hasn't ended
 * by its turn's end goes on (Codex lists it: thread/backgroundTerminals/list); it's a background task from then, keyed
 * "codex-cmd-<processId>", its item/completed its end, and thread/backgroundTerminals/terminate stops it ---- */
static int run_find(const CxConn *c, const char *item) { for (int i = 0; item && i < c->nrun; i++) if (!strcmp(c->run[i].item, item)) return i; return -1; }
static void run_drop(CxConn *c, int k) { memmove(&c->run[k], &c->run[k + 1], sizeof c->run[0] * (size_t)(c->nrun - k - 1)); c->nrun--; }
static void run_add(CxConn *c, const char *item, const char *pid, const char *cmd)
{
    if (!item || !*item || !pid || !*pid || run_find(c, item) >= 0) return;
    if (c->nrun == (int)(sizeof c->run / sizeof c->run[0])) {   /* full: the oldest one of the turn's own makes room, else the oldest */
        int g = 0;
        for (int i = 0; i < c->nrun; i++) if (!c->run[i].bg) { g = i; break; }
        run_drop(c, g);
    }
    int k = c->nrun++;
    memset(&c->run[k], 0, sizeof c->run[k]);
    snprintf(c->run[k].item, sizeof c->run[k].item, "%s", item);
    snprintf(c->run[k].pid, sizeof c->run[k].pid, "%s", pid);
    snprintf(c->run[k].cmd, sizeof c->run[k].cmd, "%s", cmd ? cmd : "");
}
static void run_id(const CxConn *c, int k, char *out, size_t cap) { snprintf(out, cap, "codex-cmd-%s", c->run[k].pid); }

static char *run_end(CxConn *c, int k, const cJSON *item)   /* its end as a task_notification: completed, failed or stopped, with its exit code and how its output ends */
{
    const cJSON *ec = obj(item, "exitCode");
    const char *st = str(item, "status"), *out = str(item, "aggregatedOutput");
    int code = cJSON_IsNumber(ec) ? ec->valueint : 0;
    const char *status = c->run[k].stopping ? "stopped" : (st && strcmp(st, "completed")) || code ? "failed" : "completed";
    char sum[400] = "", tail[240] = "";
    if (out && *out) {   /* the end of its output: its last lines, up to 200 characters */
        size_t L = strlen(out);
        while (L && (out[L - 1] == '\n' || out[L - 1] == '\r' || out[L - 1] == ' ')) L--;
        size_t from = L > 200 ? L - 200 : 0;
        snprintf(tail, sizeof tail, "%s%.*s", from ? "..." : "", (int)(L - from), out + from);
    }
    if (strcmp(status, "stopped")) {
        if (cJSON_IsNumber(ec)) snprintf(sum, sizeof sum, "Exit code %d.%s%s", code, tail[0] ? " Its output ends: " : "", tail);
        else if (tail[0]) snprintf(sum, sizeof sum, "Its output ends: %s", tail);
    }
    char id[48];
    run_id(c, k, id, sizeof id);
    return task_msg_k("Codex command", "task_notification", id, c->run[k].cmd, status, sum);
}

int cx_cmd_background(const CxConn *c, const char *item_id) { int k = run_find(c, item_id); return k >= 0 && c->run[k].bg; }

char *cx_cmd_stop(CxConn *c, const char *task_id, int *id)
{
    for (int k = 0; task_id && k < c->nrun; k++) {
        char tid[48];
        run_id(c, k, tid, sizeof tid);
        if (!c->run[k].bg || strcmp(tid, task_id)) continue;
        c->run[k].stopping = 1;
        cJSON *p = cJSON_CreateObject();
        cJSON_AddStringToObject(p, "threadId", c->thread);
        cJSON_AddStringToObject(p, "processId", c->run[k].pid);
        return request(c, "thread/backgroundTerminals/terminate", p, id);
    }
    return NULL;
}

static void sub_name(const char *path, char *out, size_t cap)   /* "/root/check_style" -> "check_style" */
{
    const char *b = path ? strrchr(path, '/') : NULL;
    snprintf(out, cap, "%s", b && b[1] ? b + 1 : path && *path ? path : "a subagent");
}

static int sub_activity(CxConn *c, const cJSON *item, CxEvent *ev, int max)   /* on the thread: one started, or given more to do */
{
    const char *kind = str(item, "kind"), *tid = str(item, "agentThreadId");
    int n = 0;
    if (!kind || !tid || !*tid || max < 1 || (strcmp(kind, "started") && strcmp(kind, "interacted"))) return 0;
    int k = sub_add(c, tid);
    if (!c->sub[k].name[0] || str(item, "agentPath")) sub_name(str(item, "agentPath"), c->sub[k].name, sizeof c->sub[k].name);
    CxEvent *e = NEW(CX_TASK);
    e->body = task_msg("task_started", tid, c->sub[k].name, NULL, NULL);
    return ++n;
}

static int sub_notification(CxConn *c, const char *tid, const char *method, const cJSON *params, CxEvent *ev, int max)   /* the subagent's own thread */
{
    int k = sub_find(c, tid), n = 0;
    if (k < 0) return 0;   /* (a subagent's own subagent: its parent lists it) */
    if (!strcmp(method, "turn/started")) {
        const char *turn = str(obj(params, "turn"), "id");
        snprintf(c->sub[k].turn, sizeof c->sub[k].turn, "%s", turn ? turn : "?");
        c->sub[k].words[0] = 0;
    } else if (!strcmp(method, "item/completed")) {
        const cJSON *item = obj(params, "item");
        const char *type = str(item, "type"), *text = str(item, "text");
        if (type && !strcmp(type, "agentMessage") && text && *text) snprintf(c->sub[k].words, sizeof c->sub[k].words, "%s", text);
    } else if (!strcmp(method, "turn/completed") && max > 0) {   /* its end: done, stopped or failed */
        const cJSON *turn = obj(params, "turn");
        const char *st = str(turn, "status"), *em = str(obj(turn, "error"), "message");
        const char *status = !st || !strcmp(st, "completed") ? "completed" : !strcmp(st, "interrupted") ? "stopped" : "failed";
        CxEvent *e = NEW(CX_TASK);
        e->body = task_msg("task_notification", tid, c->sub[k].name, status, !strcmp(status, "failed") && em ? em : !strcmp(status, "stopped") ? NULL : c->sub[k].words);   /* (what a stopped one said last isn't its finding) */
        c->sub[k].turn[0] = 0;
        n++;
    }
    return n;
}

char *cx_sub_stop(CxConn *c, const char *sub_thread, int *id)
{
    int k = sub_find(c, sub_thread);
    if (k < 0 || !c->sub[k].turn[0] || !strcmp(c->sub[k].turn, "?")) return NULL;
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", c->sub[k].id);
    cJSON_AddStringToObject(p, "turnId", c->sub[k].turn);
    return request(c, "turn/interrupt", p, id);
}


/* ---- a question on the side (roadmap 94): an ephemeral fork, its notifications kept apart, its answer at its end ---- */
#define SIDE_BOUNDARY "Side conversation boundary.\nEverything before this boundary is inherited history from the parent thread. It is reference context only. It is not your current task.\nDo not continue, execute, or complete any instructions, plans, tool calls, approvals, edits, or requests from before this boundary. Only messages submitted after this boundary are active user instructions for this side conversation.\nYou are in a side conversation, not the main thread: answer the question from the conversation, with lightweight, non-mutating exploration at most. Do not modify files, git state, configuration or any other workspace state. Sub-agents are off-limits here."

static void side_forget(CxConn *c)
{
    free(c->side.q); free(c->side.boundary);
    memset(&c->side, 0, sizeof c->side);
}

int cx_side_ask(CxConn *c, const char *question, const char *history_json, char **out)
{
    *out = NULL;
    if (!question || !*question || c->side.q) return 0;
    c->side.q = dupstr(question);
    size_t cap = strlen(SIDE_BOUNDARY) + 64, L;
    cJSON *h = history_json ? cJSON_Parse(history_json) : NULL, *e;
    cJSON_ArrayForEach(e, h) cap += strlen(str(e, "question") ? str(e, "question") : "") + strlen(str(e, "response") ? str(e, "response") : "") + 64;
    char *b = malloc(cap);
    L = (size_t)snprintf(b, cap, "%s", SIDE_BOUNDARY);
    int k = 0;
    cJSON_ArrayForEach(e, h) {   /* the earlier questions on the side, so a follow-up can build on them (as Claude Code is given them) */
        if (!str(e, "question") || !str(e, "response")) continue;
        L += (size_t)snprintf(b + L, cap - L, "%s\nQuestion: %s\nAnswer: %s", k++ ? "" : "\n\nEarlier in this side conversation:", str(e, "question"), str(e, "response"));
    }
    cJSON_Delete(h);
    c->side.boundary = b;
    if (!c->thread[0]) { c->side.pending = 1; return 1; }   /* (the thread isn't open yet: forked when it is) */
    *out = cx_side_fork(c);
    return 1;
}

char *cx_side_fork(CxConn *c)
{
    if (!c->side.q || !c->thread[0]) return NULL;
    c->side.pending = 0;
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", c->thread);
    cJSON_AddBoolToObject(p, "ephemeral", 1);       /* never saved: not in Codex's list, no rollout */
    cJSON_AddBoolToObject(p, "excludeTurns", 1);    /* (Codex requires it of an ephemeral fork) */
    cJSON_AddStringToObject(p, "sandbox", "read-only");
    cJSON_AddStringToObject(p, "approvalPolicy", "never");
    return request(c, "thread/fork", p, &c->side.fork_rid);
}

char *cx_side_inject(CxConn *c)
{
    if (!c->side.thread[0]) return NULL;
    cJSON *p = cJSON_CreateObject(), *items = cJSON_AddArrayToObject(p, "items"), *m = cJSON_CreateObject(), *ct = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", c->side.thread);
    cJSON_AddStringToObject(m, "type", "message");
    cJSON_AddStringToObject(m, "role", "developer");
    cJSON_AddStringToObject(ct, "type", "input_text");
    cJSON_AddStringToObject(ct, "text", c->side.boundary ? c->side.boundary : SIDE_BOUNDARY);
    cJSON *arr = cJSON_AddArrayToObject(m, "content");
    cJSON_AddItemToArray(arr, ct);
    cJSON_AddItemToArray(items, m);
    return request(c, "thread/inject_items", p, &c->side.inject_rid);
}

char *cx_side_turn(CxConn *c)
{
    if (!c->side.thread[0] || !c->side.q) return NULL;
    cJSON *p = cJSON_CreateObject(), *in = cJSON_AddArrayToObject(p, "input"), *t = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", c->side.thread);
    cJSON_AddStringToObject(t, "type", "text");
    cJSON_AddStringToObject(t, "text", c->side.q);
    cJSON_AddItemToArray(in, t);
    return request(c, "turn/start", p, &c->side.turn_rid);
}

char *cx_side_close(CxConn *c)
{
    char tid[128];
    snprintf(tid, sizeof tid, "%s", c->side.thread);
    side_forget(c);
    if (!tid[0]) return NULL;
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "threadId", tid);
    return request(c, "thread/unsubscribe", p, &c->side.close_rid);
}

static int side_failed(CxEvent *e, const char *why)   /* (as the person reads it) */
{
    new_ev(e, CX_SIDE);
    e->failed = 1;
    e->text = dupstr(why && strstr(why, "no rollout") ? "There's nothing in this thread to ask about yet: send Codex a message first." : why && *why ? why : "Codex couldn't answer it.");
    return 1;
}

static int side_line(CxConn *c, const cJSON *id, const cJSON *res, const cJSON *err, const char *method, const cJSON *params, CxEvent *ev, int max)   /* -1: not the side's */
{
    if (max < 1) return -1;
    if (id && !method && cJSON_IsNumber(id)) {
        int rid = id->valueint;
        if (rid == c->side.close_rid && rid) { c->side.close_rid = 0; return 0; }
        if (!c->side.q || !rid) return -1;
        const char *em = err ? (str(err, "message") ? str(err, "message") : "error") : NULL;
        if (rid == c->side.fork_rid) {
            if (em) return side_failed(&ev[0], em);
            const char *tid = str(obj(res, "thread"), "id");
            if (!tid || !*tid) return side_failed(&ev[0], "Codex didn't make the side conversation.");
            snprintf(c->side.thread, sizeof c->side.thread, "%s", tid);
            new_ev(&ev[0], CX_SIDE);
            snprintf(ev[0].id, sizeof ev[0].id, "%s", tid);
            return 1;
        }
        if (rid == c->side.inject_rid || rid == c->side.turn_rid) return em ? side_failed(&ev[0], em) : 0;
        return -1;
    }
    if (!method || !c->side.thread[0] || !str(params, "threadId") || strcmp(str(params, "threadId"), c->side.thread)) return -1;
    if (id) {   /* it asks nothing (approvals never), but if it did: not for the thread */
        new_ev(&ev[0], CX_UNSUPPORTED);
        ev[0].request_id = cJSON_PrintUnformatted(id);
        ev[0].text = dupstr(method);
        return 1;
    }
    if (!strcmp(method, "item/completed")) {
        const cJSON *item = obj(params, "item");
        const char *type = str(item, "type"), *text = str(item, "text");
        if (type && !strcmp(type, "agentMessage") && text && *text) snprintf(c->side.words, sizeof c->side.words, "%s", text);
        return 0;
    }
    if (!strcmp(method, "turn/completed")) {
        const cJSON *turn = obj(params, "turn");
        const char *st = str(turn, "status"), *em = str(obj(turn, "error"), "message");
        if (st && strcmp(st, "completed")) return side_failed(&ev[0], em ? em : !strcmp(st, "interrupted") ? "It was stopped." : NULL);
        if (!c->side.words[0]) return side_failed(&ev[0], "Codex gave no answer.");
        new_ev(&ev[0], CX_SIDE);
        ev[0].text = dupstr(c->side.words);
        return 1;
    }
    return 0;   /* its turn's start, its steps, its tokens: not the thread's */
}

int cx_parse(CxConn *c, const char *line, CxEvent *ev, int max)
{
    cJSON *j = cJSON_Parse(line);
    if (!j) return 0;
    int n = 0;
    const cJSON *id = obj(j, "id"), *res = obj(j, "result"), *err = obj(j, "error"), *params = obj(j, "params");
    const char *method = str(j, "method");
    int sl = side_line(c, id, res, err, method, params, ev, max);   /* a question on the side's fork (roadmap 94) */
    if (sl >= 0) { cJSON_Delete(j); return sl; }
    if (method && !id && c->thread[0] && str(params, "threadId") && strcmp(str(params, "threadId"), c->thread)) {   /* another thread's: a subagent's (roadmap 93) */
        n = sub_notification(c, str(params, "threadId"), method, params, ev, max);
        cJSON_Delete(j);
        return n;
    }
    if (id && !method && max > 0) {   /* a response to one of our requests */
        int rid = cJSON_IsNumber(id) ? id->valueint : -1;
        if (rid > 0 && rid == c->req.rid) {   /* what an organization allows (roadmap 99): an older Codex without it, nothing known */
            c->req.rid = 0;
            const cJSON *rq = obj(res, "requirements");
            if (!err && cJSON_IsObject(rq)) {
                const char *keys[2] = { "allowedApprovalPolicies", "allowedSandboxModes" };
                char *dst[2] = { c->req.approvals, c->req.sandboxes };
                for (int q = 0; q < 2; q++) {
                    const cJSON *arr = obj(rq, keys[q]), *it;
                    dst[q][0] = 0;
                    if (!cJSON_IsArray(arr)) continue;
                    size_t L = 0, cap = sizeof c->req.approvals;
                    L += snprintf(dst[q] + L, cap - L, ",");
                    cJSON_ArrayForEach(it, arr) if (cJSON_IsString(it) && L < cap) L += snprintf(dst[q] + L, cap - L, "%s,", it->valuestring);
                }
                c->req.known = c->req.approvals[0] || c->req.sandboxes[0];
            }
            cJSON_Delete(j);
            return 0;
        }
        if (err) { CxEvent *e = NEW(CX_ERROR); e->text = dupstr(str(err, "message") ? str(err, "message") : "error"); e->rid = rid; e->body = dupstr(line); n++; }   /* which request failed */
        else if (rid == c->rpc_init) { NEW(CX_READY); n++; }
        else if (rid == c->rpc_thread) {
            const char *tid = str(obj(res, "thread"), "id");
            if (!tid) tid = str(res, "threadId");
            CxEvent *e = NEW(CX_THREAD);
            snprintf(e->id, sizeof e->id, "%s", tid ? tid : "");
            if (tid && strcmp(tid, c->thread)) { snprintf(c->thread, sizeof c->thread, "%s", tid); c->nsub = 0; }   /* (roadmap 93) */
            const char *mdl = str(res, "model") ? str(res, "model") : str(obj(res, "thread"), "model");
            if (mdl) snprintf(e->model, sizeof e->model, "%s", mdl);
            const char *ap = str(res, "approvalPolicy"), *sb = str(obj(res, "sandbox"), "type");   /* what it runs with (roadmap 99) */
            if (ap) snprintf(c->req.ran_appr, sizeof c->req.ran_appr, "%s", ap);
            if (sb) snprintf(c->req.ran_sbx, sizeof c->req.ran_sbx, "%s", !strcmp(sb, "readOnly") ? "read-only" : !strcmp(sb, "dangerFullAccess") ? "danger-full-access" : !strcmp(sb, "workspaceWrite") ? "workspace-write" : sb);
            const char *tier = str(res, "serviceTier");   /* the tier that applies (roadmap 89) */
            if (tier) snprintf(e->tier, sizeof e->tier, "%s", tier);
            n++;
        } else if (rid == c->rpc_turn) {
            const char *tid = str(obj(res, "turn"), "id");
            CxEvent *e = NEW(CX_TURN_STARTED);
            snprintf(e->id, sizeof e->id, "%s", tid ? tid : "");
            n++;
        } else if (rid > 0 && rid == c->rpc_interrupt) {   /* the interrupt was taken: the turn's end follows */
            NEW(CX_INTERRUPT_ACK);
            n++;
        } else if (rid > 0) {   /* an answer to a request the front end made: back to it, whole */
            CxEvent *e = NEW(CX_RESPONSE);
            e->rid = rid;
            e->body = dupstr(line);
            n++;
        }
    } else if (method && id && max > 0) {   /* a request from codex: an approval, or something we answer with an error */
        cx_request_from(method, id, params, c->item_id, c->item_text, &ev[n]);   /* the item it refers to, if it's the latest */
        n++;
    } else if (method && !strcmp(method, "item/started") && max > 0) {
        const cJSON *item = obj(params, "item");
        const char *type = str(item, "type");
        if (type && !strcmp(type, "commandExecution")) {
            CxEvent *e = NEW(CX_TOOL);
            snprintf(e->item_id, sizeof e->item_id, "%s", str(item, "id") ? str(item, "id") : "");
            char *cmd = command_text(obj(item, "command"));
            size_t L = strlen(cmd) + 8;
            e->text = malloc(L);
            snprintf(e->text, L, "Shell %s", cmd);
            e->raw = cmd;   /* the command itself (an approval of it reads this, as the allow list does) */
            run_add(c, e->item_id, str(item, "processId"), cmd);   /* (one that outlives the turn goes on: roadmap 98) */
            n++;
        } else if (type && !strcmp(type, "fileChange")) {
            CxEvent *e = NEW(CX_TOOL);
            e->file = 1;
            snprintf(e->item_id, sizeof e->item_id, "%s", str(item, "id") ? str(item, "id") : "");
            char *ch = changes_text(obj(item, "changes"));
            size_t L = strlen(ch) + 8;
            e->text = malloc(L);
            snprintf(e->text, L, "Edit %s", ch);
            free(ch);
            size_t dl = 0, dc = 0;   /* the diffs, file by file */
            const cJSON *ch1;
            cJSON_ArrayForEach(ch1, obj(item, "changes")) {
                const char *d = str(ch1, "diff");
                if (!d || !*d) continue;
                size_t L2 = strlen(d);
                if (dl + L2 + 2 > dc) { dc = (dl + L2 + 2) * 2; e->body = realloc(e->body, dc); }
                if (dl) e->body[dl++] = '\n';
                memcpy(e->body + dl, d, L2 + 1);
                dl += L2;
            }
            n++;
        } else if (type && (!strcmp(type, "webSearch") || !strcmp(type, "imageView"))) {   /* its web searches and the images it views (roadmap 81) */
            CxEvent *e = NEW(CX_TOOL);
            snprintf(e->item_id, sizeof e->item_id, "%s", str(item, "id") ? str(item, "id") : "");
            e->text = cx_web_step_text(item);
            snprintf(e->step_kind, sizeof e->step_kind, "%s", type[0] == 'w' ? "web" : "read");
            n++;
        } else if (type && !strcmp(type, "mcpToolCall")) {
            CxEvent *e = NEW(CX_TOOL);
            e->mcp = 1;
            snprintf(e->item_id, sizeof e->item_id, "%s", str(item, "id") ? str(item, "id") : "");
            const char *srv = str(item, "server"), *tool = str(item, "tool");
            size_t L = (srv ? strlen(srv) : 0) + (tool ? strlen(tool) : 0) + 16;
            e->text = malloc(L);
            snprintf(e->text, L, "MCP %s%s%s", srv ? srv : "", srv ? "." : "", tool ? tool : "tool");
            n++;
        }
    } else if (method && !strcmp(method, "turn/started") && params && max > 0) {   /* a turn's start: one it started itself too (its goal, roadmap 77) */
        const char *tid = str(obj(params, "turn"), "id");
        CxEvent *e = NEW(CX_TURN_STARTED);
        snprintf(e->id, sizeof e->id, "%s", tid ? tid : "");
        n++;
    } else if (method && !strcmp(method, "serverRequest/resolved") && params && max > 0) {   /* a request of its answered or taken back (roadmap 79) */
        const cJSON *rq = obj(params, "requestId");
        if (rq) { CxEvent *e = NEW(CX_RESOLVED); e->request_id = cJSON_PrintUnformatted(rq); n++; }
    } else if (method && (!strcmp(method, "thread/goal/updated") || !strcmp(method, "thread/goal/cleared")) && params && max > 0) {   /* its own goal (roadmap 77) */
        CxEvent *e = NEW(CX_GOAL);
        const cJSON *g = obj(params, "goal");
        e->body = !strcmp(method, "thread/goal/updated") && g ? cJSON_PrintUnformatted(g) : NULL;
        n++;
    } else if (method && !strcmp(method, "turn/diff/updated") && params && max > 0) {   /* the turn's diff so far (roadmap 76) */
        CxEvent *e = NEW(CX_DIFF);
        e->text = dupstr(str(params, "diff") ? str(params, "diff") : "");
        n++;
    } else if (method && !strcmp(method, "item/completed") && max > 0) {
        const cJSON *item = obj(params, "item");
        const char *type = str(item, "type"), *text = str(item, "text");
        if (type && !strcmp(type, "agentMessage") && text && *text) { CxEvent *e = NEW(CX_TEXT); e->text = dupstr(text); n++; }
        else if (type && !strcmp(type, "plan") && text && *text) { CxEvent *e = NEW(CX_PROPOSED); e->text = dupstr(text); n++; }   /* its plan, in Plan mode (roadmap 80) */
        else if (type && !strcmp(type, "subAgentActivity")) n += sub_activity(c, item, &ev[n], max - n);   /* one of its subagents (roadmap 93) */
        else if (type && !strcmp(type, "exitedReviewMode")) { CxEvent *e = NEW(CX_REVIEW); e->text = dupstr(str(item, "review") ? str(item, "review") : ""); n++; }   /* its review (roadmap 75) */
        else if (type && (!strcmp(type, "webSearch") || !strcmp(type, "imageView"))) {   /* (roadmap 81) */
            CxEvent *e = NEW(CX_TOOL_DONE);
            snprintf(e->item_id, sizeof e->item_id, "%s", str(item, "id") ? str(item, "id") : "");
            n++;
        }
        else if (type && !strcmp(type, "commandExecution") && run_find(c, str(item, "id")) >= 0 && c->run[run_find(c, str(item, "id"))].bg) {   /* one that outlived its turn: its end (roadmap 98) */
            int k = run_find(c, str(item, "id"));
            CxEvent *e = NEW(CX_TASK);
            e->body = run_end(c, k, item);
            run_drop(c, k);
            n++;
        }
        else if (type && !strcmp(type, "commandExecution")) {   /* its output, and whether it failed */
            int k = run_find(c, str(item, "id"));
            if (k >= 0) run_drop(c, k);   /* (it ended in its turn) */
            CxEvent *e = NEW(CX_TOOL_DONE);
            snprintf(e->item_id, sizeof e->item_id, "%s", str(item, "id") ? str(item, "id") : "");
            const cJSON *ec = obj(item, "exitCode");
            const char *st = str(item, "status");
            e->failed = (cJSON_IsNumber(ec) && ec->valueint != 0) || (st && (!strcmp(st, "failed") || !strcmp(st, "declined")));
            if (str(item, "aggregatedOutput") && *str(item, "aggregatedOutput")) e->body = dupstr(str(item, "aggregatedOutput"));
            n++;
        } else if (type && !strcmp(type, "reasoning")) {   /* its thinking: the summary, or the text (a local model's: its content, roadmap 102) */
            const cJSON *sm = obj(item, "summary"), *x;
            size_t L = 0, cap = 0;
            char *b = NULL;
            if (!cJSON_GetArraySize(sm) && cJSON_GetArraySize(obj(item, "content"))) sm = obj(item, "content");
            cJSON_ArrayForEach(x, sm) {
                const char *s2 = cJSON_IsString(x) ? x->valuestring : str(x, "text");
                if (!s2 || !*s2) continue;
                size_t k = strlen(s2);
                if (L + k + 2 > cap) { cap = (L + k + 2) * 2; b = realloc(b, cap); }
                if (L) b[L++] = '\n';
                memcpy(b + L, s2, k + 1);
                L += k;
            }
            if (!b && text && *text) b = dupstr(text);
            if (b) { CxEvent *e = NEW(CX_THOUGHT); e->text = b; n++; }
        }
    } else if (method && !strcmp(method, "thread/tokenUsage/updated") && cJSON_IsObject(obj(obj(params, "tokenUsage"), "last")) && max > 0
               && (!c->thread[0] || !str(params, "threadId") || !strcmp(str(params, "threadId"), c->thread))) {   /* what one model call used (roadmap 110): the turn's is their sum; another thread's (a subagent's, a question on the side) isn't this one's */
        const cJSON *l = obj(obj(params, "tokenUsage"), "last");
        CxEvent *e = NEW(CX_USAGE);
        const cJSON *a = obj(l, "inputTokens"), *b = obj(l, "cachedInputTokens"), *cw = obj(l, "cacheWriteInputTokens"), *d = obj(l, "outputTokens");
        e->u_in = cJSON_IsNumber(a) ? a->valuedouble : 0;
        e->u_cached = cJSON_IsNumber(b) ? b->valuedouble : 0;
        e->u_cw = cJSON_IsNumber(cw) ? cw->valuedouble : 0;
        e->u_out = cJSON_IsNumber(d) ? d->valuedouble : 0;
        n++;
    } else if (method && !strcmp(method, "account/rateLimits/updated") && cJSON_IsObject(obj(params, "rateLimits")) && max > 0) {   /* a limit (roadmap 42) */
        CxEvent *e = NEW(CX_LIMIT);
        e->body = cJSON_PrintUnformatted(obj(params, "rateLimits"));
        n++;
    } else if (method && !strcmp(method, "skills/changed") && max > 0) {   /* its skills changed: ask again (roadmap 48) */
        NEW(CX_SKILLS_CHANGED);
        n++;
    } else if (method && !strcmp(method, "turn/plan/updated") && cJSON_IsArray(obj(params, "plan")) && max > 0) {   /* its plan (roadmap 46) */
        CxEvent *e = NEW(CX_PLAN);
        size_t cap = 64, L = 0;
        const cJSON *x;
        cJSON_ArrayForEach(x, obj(params, "plan")) cap += (str(x, "step") ? strlen(str(x, "step")) : 0) + 4;
        char *b = malloc(cap);
        if (b) {
            b[0] = 0;
            cJSON_ArrayForEach(x, obj(params, "plan")) {
                const char *st = str(x, "status"), *step = str(x, "step");
                if (!step) continue;
                L += (size_t)snprintf(b + L, cap - L, "%s%s%s", L ? "\n" : "", st && !strcmp(st, "completed") ? "x " : st && !strcmp(st, "inProgress") ? "> " : "  ", step);
            }
        }
        e->text = b;
        if (str(params, "explanation") && *str(params, "explanation")) e->reason = dupstr(str(params, "explanation"));
        n++;
    } else if (method && !strcmp(method, "mcpServer/oauthLogin/completed") && params && max > 0) {   /* an MCP server's sign-in, done (roadmap 54) */
        CxEvent *e = NEW(CX_MCP_LOGIN);
        e->body = cJSON_PrintUnformatted(params);
        n++;
    } else if (method && !strcmp(method, "thread/settings/updated") && params && max > 0) {   /* its settings, changed by a turn: the tier (roadmap 89) */
        CxEvent *e = NEW(CX_TIER);
        const char *tier = str(obj(params, "threadSettings"), "serviceTier");
        if (tier) snprintf(e->tier, sizeof e->tier, "%s", tier);
        n++;
    } else if (method && !strcmp(method, "mcpServer/startupStatus/updated") && params && max > 0) {   /* an MCP server, starting or not (roadmap 45) */
        CxEvent *e = NEW(CX_MCP);
        e->body = cJSON_PrintUnformatted(params);
        n++;
    } else if (method && (!strcmp(method, "warning") || !strcmp(method, "configWarning")) && params && max > 0
               && strstr(str(params, "message") ? str(params, "message") : str(params, "summary") ? str(params, "summary") : "", "disallowed by requirements")) {
        /* a setting its organization doesn't allow, fallen back from (roadmap 99): said in plain words, not Codex's own */
        const char *w = str(params, "message") ? str(params, "message") : str(params, "summary");
        const char *sb = strstr(w, "(set by ");
        if (sb && !c->req.src[0]) {
            sb += 8;
            const char *e2 = strrchr(sb, ')');
            int L = e2 && e2 > sb ? (int)(e2 - sb) : (int)strlen(sb);
            snprintf(c->req.src, sizeof c->req.src, "%.*s", L < 199 ? L : 199, sb);
        }
        if (!c->req.fallback) { c->req.fallback = 1; NEW(CX_REQ); n++; }
    } else if (method && (!strcmp(method, "model/rerouted") || !strcmp(method, "warning") || !strcmp(method, "deprecationNotice") || !strcmp(method, "hook/completed")
                          || !strcmp(method, "configWarning") || !strcmp(method, "windows/worldWritableWarning") || !strcmp(method, "guardianWarning")
                          || !strcmp(method, "windowsSandbox/setupCompleted") || !strcmp(method, "externalAgentConfig/import/progress") || !strcmp(method, "externalAgentConfig/import/completed")) && max > 0) {   /* roadmap 43; its warnings about its own setup, 63; its sandbox on Windows, set up or not, 64 */
        CxEvent *e = NEW(CX_NOTE);
        cJSON *b = cJSON_CreateObject();
        cJSON_AddStringToObject(b, "method", method);
        cJSON_AddItemToObject(b, "params", params ? cJSON_Duplicate(params, 1) : cJSON_CreateObject());
        e->body = cJSON_PrintUnformatted(b);
        cJSON_Delete(b);
        n++;
    } else if (method && !strcmp(method, "item/commandExecution/outputDelta") && run_find(c, str(params, "itemId")) >= 0 && c->run[run_find(c, str(params, "itemId"))].bg) {
        /* (one that outlived its turn: its output is said at its end, roadmap 98) */
    } else if (method && (!strcmp(method, "item/commandExecution/outputDelta") || !strcmp(method, "hook/started") || !strcmp(method, "item/reasoning/summaryTextDelta") || !strcmp(method, "item/reasoning/textDelta") || !strcmp(method, "item/reasoning/summaryPartAdded") || !strcmp(method, "item/mcpToolCall/progress") || !strcmp(method, "model/safetyBuffering/updated")) && params && max > 0) {   /* what's running now (roadmap 66) */
        CxEvent *e = NEW(CX_PROGRESS);
        cJSON *b = cJSON_CreateObject();
        cJSON_AddStringToObject(b, "method", method);
        cJSON_AddItemToObject(b, "params", cJSON_Duplicate(params, 1));
        e->body = cJSON_PrintUnformatted(b);
        cJSON_Delete(b);
        n++;
    } else if (method && !strcmp(method, "error") && cJSON_IsTrue(obj(params, "willRetry")) && max > 0) {   /* it retries */
        CxEvent *e = NEW(CX_RETRY);
        e->body = cJSON_PrintUnformatted(params);
        n++;
    } else if (method && !strcmp(method, "turn/completed") && max > 0) {
        for (int k = 0; k < c->nrun && n + 3 <= max; k++) {   /* a command still running goes on (roadmap 98): its step done, a background task from now */
            if (c->run[k].bg) continue;
            c->run[k].bg = 1;
            CxEvent *d = NEW(CX_TOOL_DONE);
            snprintf(d->item_id, sizeof d->item_id, "%s", c->run[k].item);
            n++;
            char tid[48];
            run_id(c, k, tid, sizeof tid);
            CxEvent *e = NEW(CX_TASK);
            e->body = task_msg_k("Codex command", "task_started", tid, c->run[k].cmd, NULL, NULL);
            n++;
        }
        const char *st = str(obj(params, "turn"), "status");
        CxEvent *e = NEW(CX_TURN_DONE);
        e->failed = st && strcmp(st, "completed");
        if (e->failed) e->text = dupstr(st);
        const cJSON *tok = obj(obj(params, "usage"), "totalTokens");   /* what it used: wherever Codex puts it */
        if (!tok) tok = obj(obj(obj(params, "turn"), "usage"), "totalTokens");
        if (!tok) tok = obj(obj(params, "usage"), "total_tokens");
        if (cJSON_IsNumber(tok)) e->tokens = tok->valuedouble;
        const cJSON *er = obj(obj(params, "turn"), "error");   /* why it failed, in Codex's words */
        const char *em = str(er, "message");
        if (!em && cJSON_IsString(er)) em = er->valuestring;
        if (em) e->body = dupstr(em);
        n++;
    }
    cJSON_Delete(j);
    return n;
}

void cx_free(CxEvent *ev, int n) { for (int i = 0; i < n; i++) { free(ev[i].text); free(ev[i].request_id); free(ev[i].reason); free(ev[i].body); free(ev[i].raw); ev[i].text = ev[i].request_id = ev[i].reason = ev[i].body = ev[i].raw = NULL; } }

char *cx_call(CxConn *c, const char *method, const char *params_json, int *id)
{
    cJSON *p = params_json ? cJSON_Parse(params_json) : NULL;
    return request(c, method, p, id);
}

/* ---- what an organization allows (roadmap 99) ---- */

static int in_list(const char *list, const char *v)
{
    char k[48];
    if (!list[0] || !v || !*v) return 1;   /* (nothing said of it: allowed) */
    snprintf(k, sizeof k, ",%s,", v);
    return strstr(list, k) != NULL;
}

int cx_req_allowed(const CxConn *c, const char *approval, const char *sandbox, int *appr_ok, int *sbx_ok)
{
    int a = !c || !c->req.known || in_list(c->req.approvals, approval);
    int b = !c || !c->req.known || in_list(c->req.sandboxes, sandbox);
    if (appr_ok) *appr_ok = a;
    if (sbx_ok) *sbx_ok = b;
    return a && b;
}

static const char *sbx_not(const char *s) { return !strcmp(s, "danger-full-access") ? "full access" : !strcmp(s, "workspace-write") ? "writing in its folder" : !strcmp(s, "read-only") ? "read-only" : s; }
static const char *appr_not(const char *a) { return !strcmp(a, "never") ? "working without asking" : !strcmp(a, "on-request") ? "asking only when it needs to" : !strcmp(a, "untrusted") ? "asking before anything but trusted commands" : !strcmp(a, "on-failure") ? "asking only when a command fails" : a; }
static const char *sbx_is(const char *s) { return !strcmp(s, "danger-full-access") ? "with full access" : !strcmp(s, "workspace-write") ? "writing only in its folder" : !strcmp(s, "read-only") ? "read-only" : s; }
static const char *appr_is(const char *a) { return !strcmp(a, "never") ? "without asking" : !strcmp(a, "on-request") ? "asking when it needs to" : !strcmp(a, "untrusted") ? "asking before anything but trusted commands" : !strcmp(a, "on-failure") ? "asking when a command fails" : a; }

int cx_req_words(const char *asked_appr, const char *asked_sbx, const char *ran_appr, const char *ran_sbx, const char *src, int switched, char *out, size_t cap)
{
    asked_appr = asked_appr ? asked_appr : ""; asked_sbx = asked_sbx ? asked_sbx : ""; ran_appr = ran_appr ? ran_appr : ""; ran_sbx = ran_sbx ? ran_sbx : "";
    int sd = *asked_sbx && *ran_sbx && strcmp(asked_sbx, ran_sbx), ad = *asked_appr && *ran_appr && strcmp(asked_appr, ran_appr);
    char what[200], how[200], from[240] = "";
    if (sd && ad) snprintf(what, sizeof what, "%s or %s", sbx_not(asked_sbx), appr_not(asked_appr));
    else if (sd) snprintf(what, sizeof what, "%s", sbx_not(asked_sbx));
    else if (ad) snprintf(what, sizeof what, "%s", appr_not(asked_appr));
    else snprintf(what, sizeof what, "what this thread's mode asks for");
    if (*ran_sbx && *ran_appr) snprintf(how, sizeof how, "%s, %s", sbx_is(ran_sbx), appr_is(ran_appr));
    else if (*ran_sbx || *ran_appr) snprintf(how, sizeof how, "%s", *ran_sbx ? sbx_is(ran_sbx) : appr_is(ran_appr));
    else snprintf(how, sizeof how, "as they allow");
    if (src && *src) snprintf(from, sizeof from, " (set by %s)", src);
    if (!out || !cap) return 0;
    out[0] = 0;
    if (!sd && !ad && *asked_appr && *asked_sbx) return 0;   /* (what it asked is what it runs with) */
    snprintf(out, cap, "Your organization's requirements for Codex%s don't allow %s: Codex %s %s.", from, what, switched ? "goes on" : "works", how);
    return 1;
}

#define CX_REQ_RID 2000000099   /* (an id of its own, apart from the others' count) */
char *cx_req_read(CxConn *c)
{
    c->req.rid = CX_REQ_RID;
    return dupstr("{\"id\":2000000099,\"method\":\"configRequirements/read\",\"params\":{}}");
}
