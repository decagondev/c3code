/* c3code providers: the Agent Client Protocol (see acp_rpc.h). */
#include "providers/acp_rpc.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dupstr(const char *s) { size_t n = strlen(s ? s : "") + 1; char *r = malloc(n); memcpy(r, s ? s : "", n); return r; }
static const char *str(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }
static const cJSON *obj(const cJSON *o, const char *k) { return cJSON_GetObjectItemCaseSensitive(o, k); }

static char *request(AcConn *c, const char *method, cJSON *params, int *slot)
{
    cJSON *o = cJSON_CreateObject();
    int id = ++c->next;
    if (slot) *slot = id;
    cJSON_AddStringToObject(o, "jsonrpc", "2.0");
    cJSON_AddNumberToObject(o, "id", id);
    cJSON_AddStringToObject(o, "method", method);
    cJSON_AddItemToObject(o, "params", params ? params : cJSON_CreateObject());
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

char *ac_initialize(AcConn *c)
{
    cJSON *p = cJSON_CreateObject(), *caps = cJSON_AddObjectToObject(p, "clientCapabilities"), *fs = cJSON_AddObjectToObject(caps, "fs");
    cJSON_AddNumberToObject(p, "protocolVersion", 1);
    cJSON_AddBoolToObject(fs, "readTextFile", 0);   /* agents use their own file access */
    cJSON_AddBoolToObject(fs, "writeTextFile", 0);
    cJSON_AddBoolToObject(caps, "terminal", 0);
    cJSON *ci = cJSON_AddObjectToObject(p, "clientInfo");
    cJSON_AddStringToObject(ci, "name", "c3code");
    cJSON_AddStringToObject(ci, "title", "c3code");
    cJSON_AddStringToObject(ci, "version", "0.19.0");
    return request(c, "initialize", p, &c->rpc_init);
}

char *ac_authenticate(AcConn *c, const char *method)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "methodId", method);
    return request(c, "authenticate", p, &c->rpc_auth);
}

cJSON *ac_mcp_from_json(const char *mcp_json)   /* .mcp.json's {"mcpServers": {name: {command, args, env}}} -> ACP's list */
{
    cJSON *out = cJSON_CreateArray(), *root = mcp_json ? cJSON_Parse(mcp_json) : NULL, *srv;
    cJSON_ArrayForEach(srv, cJSON_GetObjectItemCaseSensitive(root, "mcpServers")) {
        if (!str(srv, "command") || !srv->string) continue;   /* (servers by URL aren't passed yet) */
        cJSON *o = cJSON_CreateObject(), *args = cJSON_AddArrayToObject(o, "args"), *env = cJSON_AddArrayToObject(o, "env"), *a;
        cJSON_AddStringToObject(o, "name", srv->string);
        cJSON_AddStringToObject(o, "command", str(srv, "command"));
        cJSON_ArrayForEach(a, obj(srv, "args")) if (cJSON_IsString(a)) cJSON_AddItemToArray(args, cJSON_CreateString(a->valuestring));
        cJSON_ArrayForEach(a, obj(srv, "env")) if (cJSON_IsString(a) && a->string) {
            cJSON *kv = cJSON_CreateObject();
            cJSON_AddStringToObject(kv, "name", a->string);
            cJSON_AddStringToObject(kv, "value", a->valuestring);
            cJSON_AddItemToArray(env, kv);
        }
        cJSON_AddItemToArray(out, o);
    }
    cJSON_Delete(root);
    return out;
}

static cJSON *session_params(const char *cwd, const cJSON *mcp)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "cwd", cwd ? cwd : ".");
    cJSON_AddItemToObject(p, "mcpServers", mcp ? cJSON_Duplicate(mcp, 1) : cJSON_CreateArray());
    return p;
}
char *ac_session_new(AcConn *c, const char *cwd) { return ac_session_new_mcp(c, cwd, NULL); }
char *ac_session_new_mcp(AcConn *c, const char *cwd, const cJSON *mcp) { return request(c, "session/new", session_params(cwd, mcp), &c->rpc_session); }

char *ac_session_open(AcConn *c, const char *sid, const char *cwd, int use_load) { return ac_session_open_mcp(c, sid, cwd, use_load, NULL); }
char *ac_session_open_mcp(AcConn *c, const char *sid, const char *cwd, int use_load, const cJSON *mcp)
{
    cJSON *p = session_params(cwd, mcp);
    cJSON_AddStringToObject(p, "sessionId", sid);
    return request(c, use_load ? "session/load" : "session/resume", p, &c->rpc_session);
}

char *ac_prompt(AcConn *c, const char *sid, const char *text) { return ac_prompt_images(c, sid, text, NULL, 0); }

char *ac_prompt_images(AcConn *c, const char *sid, const char *text, const AcImage *im, int n)
{
    cJSON *p = cJSON_CreateObject(), *pr = cJSON_AddArrayToObject(p, "prompt"), *it = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "sessionId", sid);
    for (int i = 0; i < n; i++) {   /* images as base64 blocks, then the text */
        cJSON *b = cJSON_CreateObject();
        cJSON_AddStringToObject(b, "type", "image");
        cJSON_AddStringToObject(b, "mimeType", im[i].mime);
        cJSON_AddStringToObject(b, "data", im[i].data);
        cJSON_AddItemToArray(pr, b);
    }
    cJSON_AddStringToObject(it, "type", "text");
    cJSON_AddStringToObject(it, "text", text ? text : "");
    cJSON_AddItemToArray(pr, it);
    return request(c, "session/prompt", p, &c->rpc_prompt);
}

char *ac_cancel(const char *sid)
{
    cJSON *m = cJSON_CreateObject(), *p = cJSON_AddObjectToObject(m, "params");
    cJSON_AddStringToObject(m, "jsonrpc", "2.0");
    cJSON_AddStringToObject(m, "method", "session/cancel");
    cJSON_AddStringToObject(p, "sessionId", sid ? sid : "");
    char *s = cJSON_PrintUnformatted(m);
    cJSON_Delete(m);
    return s;
}

char *ac_permission_answer(const char *request_id_json, const char *option_id)
{
    cJSON *r = cJSON_CreateObject(), *id = cJSON_Parse(request_id_json ? request_id_json : "null");
    cJSON_AddStringToObject(r, "jsonrpc", "2.0");
    cJSON_AddItemToObject(r, "id", id ? id : cJSON_CreateNull());
    cJSON *o = cJSON_AddObjectToObject(cJSON_AddObjectToObject(r, "result"), "outcome");
    if (option_id && *option_id) { cJSON_AddStringToObject(o, "outcome", "selected"); cJSON_AddStringToObject(o, "optionId", option_id); }
    else cJSON_AddStringToObject(o, "outcome", "cancelled");
    char *s = cJSON_PrintUnformatted(r);
    cJSON_Delete(r);
    return s;
}

void ac_permission_from(const cJSON *id, const cJSON *params, AcEvent *e)
{
    memset(e, 0, sizeof *e);
    e->kind = AC_PERMISSION;
    e->request_id = cJSON_PrintUnformatted(id);
    const cJSON *o;
    int deny_once = 0;
    cJSON_ArrayForEach(o, obj(params, "options")) {
        const char *k = str(o, "kind"), *oid = str(o, "optionId");
        if (!k || !oid) continue;
        if (!strcmp(k, "allow_once") && !e->opt_allow[0]) snprintf(e->opt_allow, sizeof e->opt_allow, "%s", oid);
        else if (!strcmp(k, "allow_always") && !e->opt_always[0]) snprintf(e->opt_always, sizeof e->opt_always, "%s", oid);
        else if (!strcmp(k, "reject_once") && !deny_once) { snprintf(e->opt_deny, sizeof e->opt_deny, "%s", oid); deny_once = 1; }
        else if (!strcmp(k, "reject_always") && !e->opt_deny[0]) snprintf(e->opt_deny, sizeof e->opt_deny, "%s", oid);
    }
    const cJSON *tc = obj(params, "toolCall");
    const char *kind = str(tc, "kind"), *title = str(tc, "title"), *cmd = str(obj(tc, "rawInput"), "command");
    e->file = kind && (!strcmp(kind, "edit") || !strcmp(kind, "delete") || !strcmp(kind, "move"));
    e->command = cmd && kind && !strcmp(kind, "execute");
    e->text = dupstr(cmd ? cmd : title ? title : "a tool");
}

static AcEvent *new_ev(AcEvent *e, AcKind k) { memset(e, 0, sizeof *e); e->kind = k; return e; }
#define NEW(k) new_ev(&ev[n], (k))

static char *content_text(const cJSON *content)   /* a tool's content: diffs ("--- path" and the new text) and text, one after another */
{
    size_t L = 0, cap = 0;
    char *b = NULL;
    const cJSON *c;
    cJSON_ArrayForEach(c, content) {
        const char *ty = str(c, "type"), *piece = NULL;
        char head[600] = "";
        if (ty && !strcmp(ty, "diff")) {
            snprintf(head, sizeof head, "--- %s\n", str(c, "path") ? str(c, "path") : "");
            piece = str(c, "newText");
        } else if (ty && !strcmp(ty, "content")) piece = str(obj(c, "content"), "text");
        if (!piece) continue;
        size_t k = strlen(head) + strlen(piece) + 2;
        if (L + k + 1 > cap) { cap = (L + k + 1) * 2; b = realloc(b, cap); }
        L += (size_t)snprintf(b + L, cap - L, "%s%s%s", L ? "\n" : "", head, piece);
    }
    return b;
}

int ac_parse(AcConn *c, const char *line, const char *want_auth, AcEvent *ev, int max)
{
    cJSON *j = cJSON_Parse(line);
    if (!j || max < 1) { cJSON_Delete(j); return 0; }
    int n = 0;
    const cJSON *id = obj(j, "id"), *res = obj(j, "result"), *err = obj(j, "error"), *params = obj(j, "params");
    const char *method = str(j, "method");
    if (id && !method) {   /* a response to one of our requests */
        int rid = cJSON_IsNumber(id) ? id->valueint : -1;
        if (err) { AcEvent *e = NEW(AC_ERROR); e->text = dupstr(str(err, "message") ? str(err, "message") : "error"); if (rid == c->rpc_prompt) e->failed = 1; e->rid = rid; e->body = dupstr(line); n++; }
        else if (rid == c->rpc_init) {
            AcEvent *e = NEW(AC_READY);
            const cJSON *caps = obj(res, "agentCapabilities");
            e->can_load = cJSON_IsTrue(obj(caps, "loadSession"));
            e->can_resume = obj(obj(caps, "sessionCapabilities"), "resume") != NULL;
            e->images = cJSON_IsTrue(obj(obj(caps, "promptCapabilities"), "image"));
            const cJSON *am;
            cJSON_ArrayForEach(am, obj(res, "authMethods")) if (want_auth && str(am, "id") && !strcmp(str(am, "id"), want_auth)) e->auth = 1;
            n++;
        } else if (rid == c->rpc_auth) { NEW(AC_AUTHED); n++; }
        else if (rid == c->rpc_session) {   /* its id; and, whole, what it said about its modes and models */
            AcEvent *e = NEW(AC_SESSION);
            snprintf(e->id, sizeof e->id, "%s", str(res, "sessionId") ? str(res, "sessionId") : "");
            if (obj(res, "modes") || obj(res, "models") || obj(res, "configOptions")) e->body = cJSON_PrintUnformatted(res);
            n++;
        }
        else if (rid == c->rpc_prompt) {
            const char *why = str(res, "stopReason");
            AcEvent *e = NEW(AC_TURN_DONE);
            e->failed = why && strcmp(why, "end_turn");
            if (why) e->text = dupstr(why);
            n++;
        } else if (rid > 0) {   /* an answer to a request the front end made: back to it, whole */
            AcEvent *e = NEW(AC_RESPONSE);
            e->rid = rid;
            e->body = dupstr(line);
            n++;
        }
    } else if (method && id && !strcmp(method, "session/request_permission")) {
        ac_permission_from(id, params, &ev[n]);
        n++;
    } else if (method && id) {   /* another request of the agent's (Cursor's questions, its to-dos...): the front end's, or "not supported" */
        AcEvent *e = NEW(AC_REQUEST);
        e->request_id = cJSON_PrintUnformatted(id);
        e->text = dupstr(method);
        e->body = dupstr(line);
        n++;
    } else if (method && !strcmp(method, "session/update")) {
        const cJSON *u = obj(params, "update");
        const char *su = str(u, "sessionUpdate");
        const char *txt = str(obj(u, "content"), "text");
        if (su && (!strcmp(su, "agent_message_chunk") || !strcmp(su, "agent_thought_chunk")) && txt) {
            AcEvent *e = NEW(!strcmp(su, "agent_message_chunk") ? AC_TEXT : AC_THOUGHT);
            e->text = dupstr(txt);
            n++;
        } else if (su && !strcmp(su, "tool_call")) {
            AcEvent *e = NEW(AC_TOOL);
            e->text = dupstr(str(u, "title") ? str(u, "title") : "tool");
            snprintf(e->item_id, sizeof e->item_id, "%s", str(u, "toolCallId") ? str(u, "toolCallId") : "");
            snprintf(e->tool_kind, sizeof e->tool_kind, "%s", str(u, "kind") ? str(u, "kind") : "");
            e->body = content_text(obj(u, "content"));
            n++;
        } else if (su && !strcmp(su, "tool_call_update")) {
            AcEvent *e = NEW(AC_TOOL_UPDATE);
            snprintf(e->item_id, sizeof e->item_id, "%s", str(u, "toolCallId") ? str(u, "toolCallId") : "");
            const char *st = str(u, "status");
            e->status = st && !strcmp(st, "completed") ? 1 : st && !strcmp(st, "failed") ? 2 : 0;
            e->body = content_text(obj(u, "content"));
            if (str(u, "title")) e->text = dupstr(str(u, "title"));
            n++;
        } else if (su && !strcmp(su, "plan")) {   /* the checklist: "x " done, "> " now, "  " to do */
            AcEvent *e = NEW(AC_PLAN);
            size_t L = 0, cap = 0;
            const cJSON *p;
            cJSON_ArrayForEach(p, obj(u, "entries")) {
                const char *pc = str(p, "content"), *ps = str(p, "status");
                if (!pc) continue;
                size_t k = strlen(pc) + 4;
                if (L + k + 1 > cap) { cap = (L + k + 1) * 2; e->body = realloc(e->body, cap); }
                L += (size_t)snprintf(e->body + L, cap - L, "%s%s%s", L ? "\n" : "", ps && !strcmp(ps, "completed") ? "x " : ps && !strcmp(ps, "in_progress") ? "> " : "  ", pc);
            }
            n++;
        } else if (su && !strcmp(su, "current_mode_update") && str(u, "currentModeId")) {
            AcEvent *e = NEW(AC_MODE);
            e->text = dupstr(str(u, "currentModeId"));
            n++;
        } else if (su && !strcmp(su, "config_option_update")) {
            AcEvent *e = NEW(AC_OPTIONS);
            e->body = cJSON_PrintUnformatted(obj(u, "configOptions"));
            n++;
        }
    }
    cJSON_Delete(j);
    return n;
}

void ac_free(AcEvent *ev, int n) { for (int i = 0; i < n; i++) { free(ev[i].text); free(ev[i].request_id); free(ev[i].body); ev[i].text = ev[i].request_id = ev[i].body = NULL; } }

char *ac_answer(const char *request_id_json, const char *result_json)
{
    cJSON *r = cJSON_CreateObject(), *id = cJSON_Parse(request_id_json ? request_id_json : "null"), *res = result_json ? cJSON_Parse(result_json) : NULL;
    cJSON_AddStringToObject(r, "jsonrpc", "2.0");
    cJSON_AddItemToObject(r, "id", id ? id : cJSON_CreateNull());
    cJSON_AddItemToObject(r, "result", res ? res : cJSON_CreateObject());
    char *s = cJSON_PrintUnformatted(r);
    cJSON_Delete(r);
    return s;
}

char *ac_error_answer(const char *request_id_json, int code, const char *message)
{
    cJSON *r = cJSON_CreateObject(), *id = cJSON_Parse(request_id_json ? request_id_json : "null");
    cJSON_AddStringToObject(r, "jsonrpc", "2.0");
    cJSON_AddItemToObject(r, "id", id ? id : cJSON_CreateNull());
    cJSON *e = cJSON_AddObjectToObject(r, "error");
    cJSON_AddNumberToObject(e, "code", code);
    cJSON_AddStringToObject(e, "message", message ? message : "error");
    char *s = cJSON_PrintUnformatted(r);
    cJSON_Delete(r);
    return s;
}

char *ac_call(AcConn *c, const char *method, const char *params_json, int *id)
{
    cJSON *p = params_json ? cJSON_Parse(params_json) : NULL;
    return request(c, method, p, id);
}
