/* c3code providers: Claude Code's stream-json protocol (see claude_stream.h). */
#include "work/tool_detail.h"
#include "providers/claude_stream.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dupcut(const char *s, size_t max)
{
    if (!s) s = "";
    size_t n = strlen(s);
    if (n > max) n = max;
    while (n && n < strlen(s) && ((unsigned char)s[n] & 0xC0) == 0x80) n--;   /* not mid-character */
    char *r = malloc(n + 4);
    memcpy(r, s, n);
    if (n < strlen(s)) { memcpy(r + n, "...", 4); } else r[n] = 0;
    return r;
}
static const char *str(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }
static char *strdup_s(const char *s) { size_t n = strlen(s); char *r = malloc(n + 1); if (r) memcpy(r, s, n + 1); return r; }

static char *tool_summary(const char *name, const cJSON *in)   /* "Read src/app.js", "Bash npm test" */
{
    static const char *const keys[] = { "file_path", "command", "pattern", "path", "url", "query", "description", NULL };
    char own[320];
    const char *arg = td_detail(name, in, keys, own, sizeof own);   /* (a tool's own detail, roadmap 82) */
    char buf[400];
    snprintf(buf, sizeof buf, "%s%s%.300s", name ? name : "tool", arg ? " " : "", arg ? arg : "");
    for (char *c = buf; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
    return dupcut(buf, 360);
}

static long long tokens_of(const cJSON *u, const char *k)
{
    const cJSON *x = cJSON_GetObjectItemCaseSensitive(u, k);
    return cJSON_IsNumber(x) && x->valuedouble >= 0 ? (long long)x->valuedouble : -1;
}

void cs_result_from(const cJSON *j, CsEvent *e)
{
    memset(e, 0, sizeof *e);
    e->kind = CS_RESULT;
    e->cost = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(j, "total_cost_usd"));
    e->duration_ms = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(j, "duration_ms"));
    if (e->cost != e->cost) e->cost = 0;
    if (e->duration_ms != e->duration_ms) e->duration_ms = 0;
    const char *sub = str(j, "subtype");
    e->max_turns = sub && !strcmp(sub, "error_max_turns");
    e->is_error = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "is_error")) || (sub && strncmp(sub, "success", 7));
    e->text = dupcut(str(j, "result"), 1u << 20);
    if (str(j, "credential_expires_at")) snprintf(e->expires, sizeof e->expires, "%s", str(j, "credential_expires_at"));   /* when its sign-in ends (roadmap 53) */
    const cJSON *u = cJSON_GetObjectItemCaseSensitive(j, "usage");   /* what the turn used (-1: not said) */
    e->in_tokens = tokens_of(u, "input_tokens");
    e->out_tokens = tokens_of(u, "output_tokens");
    e->cache_read_tokens = tokens_of(u, "cache_read_input_tokens");
    e->cache_write_tokens = tokens_of(u, "cache_creation_input_tokens");
}

static void no_ansi(const char *s, char *o, size_t cap)   /* a reason to show: ANSI escapes and line breaks out */
{
    size_t k = 0;
    for (; s && *s && k + 1 < cap; s++) {
        if (*s == 27) { if (s[1] == '[') { s += 2; while (*s && !(*s >= '@' && *s <= '~')) s++; if (!*s) break; } continue; }
        o[k++] = *s == '\n' || *s == '\r' || *s == '\t' ? ' ' : *s;
    }
    o[k] = 0;
}

static int cs_permission_from(const cJSON *j, CsEvent *e)   /* a control_request asking to use a tool: 1 if it is one */
{
    const cJSON *rq = cJSON_GetObjectItemCaseSensitive(j, "request");
    const char *sub = str(rq, "subtype"), *id = str(j, "request_id");
    if (!sub || strcmp(sub, "can_use_tool") || !id) return 0;
    memset(e, 0, sizeof *e);
    e->kind = CS_PERMISSION;
    snprintf(e->id, sizeof e->id, "%s", id);
    const char *tool = str(rq, "tool_name");
    snprintf(e->tool, sizeof e->tool, "%s", tool ? tool : "tool");
    const cJSON *in = cJSON_GetObjectItemCaseSensitive(rq, "input");
    e->plan = tool && !strcmp(tool, "ExitPlanMode");
    if (e->plan) e->text = dupcut(str(in, "plan") ? str(in, "plan") : "(Claude has finished planning, but sent no plan to show.)", 60000);   /* (Claude Code adds the plan to the input it asks with) */
    else e->text = tool && (!strcmp(tool, "Bash") || !strcmp(tool, "PowerShell")) && str(in, "command") ? dupcut(str(in, "command"), 2000) : tool_summary(tool, in);   /* a command: itself (allow lists match it) */
    e->input = cJSON_IsObject(in) ? cJSON_PrintUnformatted(in) : strdup_s("{}");
    const cJSON *sg = cJSON_GetObjectItemCaseSensitive(rq, "permission_suggestions");
    e->suggest = cJSON_IsArray(sg) && cJSON_GetArraySize(sg) ? cJSON_PrintUnformatted(sg) : NULL;
    no_ansi(str(rq, "decision_reason"), e->reason, sizeof e->reason);
    snprintf(e->reason_type, sizeof e->reason_type, "%s", str(rq, "decision_reason_type") ? str(rq, "decision_reason_type") : "");
    e->no_always = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(rq, "suppress_always_allow_rule")) || !e->suggest;
    if (e->plan) {   /* a plan's second answer: the mode it suggests working in after (setMode), not a rule */
        const cJSON *x;
        cJSON_ArrayForEach(x, sg) if (str(x, "type") && !strcmp(str(x, "type"), "setMode") && str(x, "mode")) snprintf(e->plan_mode, sizeof e->plan_mode, "%s", str(x, "mode"));
        e->no_always = !e->plan_mode[0];
    }
    static const char *edits[] = { "Edit", "Write", "MultiEdit", "NotebookEdit", NULL };
    for (int i = 0; edits[i]; i++) if (!strcmp(e->tool, edits[i])) e->file = 1;
    return 1;
}

static int cs_elicit_from(const cJSON *j, CsEvent *e)   /* an MCP server's question (roadmap 38): 1 if it is one */
{
    const cJSON *rq = cJSON_GetObjectItemCaseSensitive(j, "request");
    const char *sub = str(rq, "subtype"), *id = str(j, "request_id");
    if (!sub || strcmp(sub, "elicitation") || !id) return 0;
    memset(e, 0, sizeof *e);
    e->kind = CS_ELICIT;
    snprintf(e->id, sizeof e->id, "%s", id);
    snprintf(e->tool, sizeof e->tool, "%s", str(rq, "mcp_server_name") ? str(rq, "mcp_server_name") : "an MCP server");
    char msg[2000];
    no_ansi(str(rq, "message"), msg, sizeof msg);
    e->text = dupcut(msg, 1990);
    const char *mode = str(rq, "mode"), *url = str(rq, "url");
    e->url_mode = mode && !strcmp(mode, "url");
    snprintf(e->elicit_id, sizeof e->elicit_id, "%s", str(rq, "elicitation_id") ? str(rq, "elicitation_id") : "");
    if (url) e->url = dupcut(url, 2000);
    const cJSON *sc = cJSON_GetObjectItemCaseSensitive(rq, "requested_schema"), *po = cJSON_GetObjectItemCaseSensitive(rq, "property_order");
    if (cJSON_IsObject(sc)) e->input = cJSON_PrintUnformatted(sc);
    if (cJSON_IsArray(po)) e->suggest = cJSON_PrintUnformatted(po);
    return 1;
}

char *cs_elicit_answer(const char *request_id, const char *action, const char *content_json)
{
    cJSON *root = cJSON_CreateObject(), *r, *a;
    cJSON_AddStringToObject(root, "type", "control_response");
    r = cJSON_AddObjectToObject(root, "response");
    cJSON_AddStringToObject(r, "subtype", "success");
    cJSON_AddStringToObject(r, "request_id", request_id ? request_id : "");
    a = cJSON_AddObjectToObject(r, "response");
    cJSON_AddStringToObject(a, "action", action && (!strcmp(action, "accept") || !strcmp(action, "decline")) ? action : "cancel");
    if (action && !strcmp(action, "accept")) {
        cJSON *c = content_json ? cJSON_Parse(content_json) : NULL;
        cJSON_AddItemToObject(a, "content", cJSON_IsObject(c) ? c : (cJSON_Delete(c), cJSON_CreateObject()));
    }
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return s;
}

char *cs_permission_deny(const char *request_id, const char *message)
{
    cJSON *root = cJSON_CreateObject(), *r, *a;
    cJSON_AddStringToObject(root, "type", "control_response");
    r = cJSON_AddObjectToObject(root, "response");
    cJSON_AddStringToObject(r, "subtype", "success");
    cJSON_AddStringToObject(r, "request_id", request_id ? request_id : "");
    a = cJSON_AddObjectToObject(r, "response");
    cJSON_AddStringToObject(a, "behavior", "deny");
    cJSON_AddStringToObject(a, "message", message && *message ? message : "The user declined this.");
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return s;
}

char *cs_permission_answer(const char *request_id, int choice, const char *input_json, const char *suggest_json)
{
    if (choice == 2) return cs_permission_deny(request_id, NULL);
    cJSON *root = cJSON_CreateObject(), *r, *a;
    cJSON_AddStringToObject(root, "type", "control_response");
    r = cJSON_AddObjectToObject(root, "response");
    cJSON_AddStringToObject(r, "subtype", "success");
    cJSON_AddStringToObject(r, "request_id", request_id ? request_id : "");
    a = cJSON_AddObjectToObject(r, "response");
    if (choice == 2) {
        cJSON_AddStringToObject(a, "behavior", "deny");
        cJSON_AddStringToObject(a, "message", "The user declined this.");
    } else {
        cJSON_AddStringToObject(a, "behavior", "allow");
        cJSON *in = input_json ? cJSON_Parse(input_json) : NULL;   /* the input as it asked (Claude Code 2.1 requires it) */
        cJSON_AddItemToObject(a, "updatedInput", in ? in : cJSON_CreateObject());
        cJSON *sg = choice == 1 && suggest_json ? cJSON_Parse(suggest_json) : NULL;   /* always: its own suggested rules */
        if (sg) cJSON_AddItemToObject(a, "updatedPermissions", sg);
    }
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return s;
}

int cs_parse(const char *line, CsEvent *ev, int max)
{
    cJSON *j = cJSON_Parse(line);
    if (!j) return 0;
    int n = 0;
    const char *type = str(j, "type");
    if (type && !strcmp(type, "system") && str(j, "subtype") && !strcmp(str(j, "subtype"), "init") && n < max) {
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_INIT;
        snprintf(ev[n].session, sizeof ev[n].session, "%s", str(j, "session_id") ? str(j, "session_id") : "");
        snprintf(ev[n].model, sizeof ev[n].model, "%s", str(j, "model") ? str(j, "model") : "");
        n++;
        if (cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(j, "slash_commands")) && n < max) {   /* its commands, by name (roadmap 48) */
            memset(&ev[n], 0, sizeof ev[n]);
            ev[n].kind = CS_COMMANDS;
            ev[n].input = cJSON_PrintUnformatted(j);
            n++;
        }
        if (cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(j, "mcp_servers")) && n < max) {   /* its MCP servers, and how each started (roadmap 45) */
            memset(&ev[n], 0, sizeof ev[n]);
            ev[n].kind = CS_MCP;
            ev[n].input = cJSON_PrintUnformatted(j);
            n++;
        }
    } else if (type && !strcmp(type, "system") && str(j, "subtype") && !strcmp(str(j, "subtype"), "status") && str(j, "permissionMode") && n < max) {   /* its mode now (roadmap 40) */
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_MODE;
        snprintf(ev[n].mode, sizeof ev[n].mode, "%s", str(j, "permissionMode"));
        n++;
    } else if (type && !strcmp(type, "rate_limit_event") && cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(j, "rate_limit_info")) && n < max) {   /* a limit (roadmap 42) */
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_LIMIT;
        ev[n].input = cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(j, "rate_limit_info"));
        n++;
    } else if (type && !strcmp(type, "system") && str(j, "subtype") && !strcmp(str(j, "subtype"), "vcs_state_changed") && n < max) {   /* it committed, pushed, merged or rebased (roadmap 91) */
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_GIT;
        snprintf(ev[n].tool, sizeof ev[n].tool, "vcs");
        ev[n].input = cJSON_PrintUnformatted(j);
        n++;
    } else if (type && !strcmp(type, "system") && str(j, "subtype") && (!strncmp(str(j, "subtype"), "task_", 5) || !strcmp(str(j, "subtype"), "background_tasks_changed")) && n < max) {   /* its background work (roadmap 44) */
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_TASK;
        ev[n].input = cJSON_PrintUnformatted(j);
        n++;
    } else if (type && !strcmp(type, "system") && str(j, "subtype") && (!strcmp(str(j, "subtype"), "permission_denied") || !strcmp(str(j, "subtype"), "model_refusal_fallback") || !strcmp(str(j, "subtype"), "model_fallback") || !strcmp(str(j, "subtype"), "model_refusal_no_fallback")
               || !strcmp(str(j, "subtype"), "informational") || !strcmp(str(j, "subtype"), "notification") || !strcmp(str(j, "subtype"), "session_writes_lost") || !strcmp(str(j, "subtype"), "hook_response") || !strcmp(str(j, "subtype"), "local_command_output")
               || !strcmp(str(j, "subtype"), "memory_recall") || !strcmp(str(j, "subtype"), "elicitation_complete")) && n < max) {   /* what it says that isn't the reply (roadmap 43) */
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_NOTE;
        ev[n].input = cJSON_PrintUnformatted(j);
        n++;
    } else if (type && (!strcmp(type, "tool_progress") || (!strcmp(type, "system") && str(j, "subtype") && (!strcmp(str(j, "subtype"), "hook_started") || !strcmp(str(j, "subtype"), "hook_progress") || !strcmp(str(j, "subtype"), "thinking_tokens")))) && n < max) {   /* what's running now (roadmap 66; its thinking, 73; a hook's output, 92) */
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_PROGRESS;
        ev[n].input = cJSON_PrintUnformatted(j);
        n++;
    } else if (type && !strcmp(type, "system") && str(j, "subtype") && !strcmp(str(j, "subtype"), "api_retry") && n < max) {   /* it retries an API error */
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_RETRY;
        ev[n].input = cJSON_PrintUnformatted(j);
        n++;
    } else if (type && (!strcmp(type, "assistant") || !strcmp(type, "user"))) {
        const cJSON *msg = cJSON_GetObjectItemCaseSensitive(j, "message"), *content = cJSON_GetObjectItemCaseSensitive(msg, "content"), *b;
        const char *ecode = !strcmp(type, "assistant") ? str(j, "error") : NULL;   /* why it failed, as a code (roadmap 53) */
        int synth = str(msg, "model") && !strcmp(str(msg, "model"), "<synthetic>");
        if (ecode && *ecode && n < max) {
            memset(&ev[n], 0, sizeof ev[n]);
            ev[n].kind = CS_AGENT_ERROR;
            snprintf(ev[n].err, sizeof ev[n].err, "%s", ecode);
            ev[n].synthetic = synth;
            const cJSON *x;
            cJSON_ArrayForEach(x, content) if (str(x, "type") && !strcmp(str(x, "type"), "text") && str(x, "text")) { ev[n].text = dupcut(str(x, "text"), 2000); break; }
            n++;
        }
        cJSON_ArrayForEach(b, content) {
            if (ecode && *ecode && synth) break;   /* Claude Code's own words for the error: said as the error, not as a reply */
            if (n >= max) break;
            const char *bt = str(b, "type");
            if (!bt) continue;
            memset(&ev[n], 0, sizeof ev[n]);
            if (!strcmp(bt, "text") && !strcmp(type, "assistant") && str(b, "text") && *str(b, "text")) { ev[n].kind = CS_TEXT; ev[n].text = dupcut(str(b, "text"), 1u << 20); snprintf(ev[n].id, sizeof ev[n].id, "%s", str(j, "uuid") ? str(j, "uuid") : ""); n++; }   /* (id: its message's uuid, for a reply taken back: roadmap 72) */
            else if (!strcmp(bt, "thinking") && !strcmp(type, "assistant") && str(b, "thinking") && *str(b, "thinking")) { ev[n].kind = CS_THOUGHT; ev[n].text = dupcut(str(b, "thinking"), 1u << 20); n++; }   /* its thinking (roadmap 103); a redacted one has nothing to show */
            else if (!strcmp(bt, "tool_use")) {
                ev[n].kind = CS_TOOL;
                snprintf(ev[n].tool, sizeof ev[n].tool, "%s", str(b, "name") ? str(b, "name") : "tool");
                snprintf(ev[n].id, sizeof ev[n].id, "%s", str(b, "id") ? str(b, "id") : "");
                ev[n].text = tool_summary(str(b, "name"), cJSON_GetObjectItemCaseSensitive(b, "input"));
                n++;
            } else if (!strcmp(bt, "tool_result")) {
                const cJSON *c = cJSON_GetObjectItemCaseSensitive(b, "content");
                const char *txt = cJSON_IsString(c) ? c->valuestring : NULL;
                if (!txt && cJSON_IsArray(c)) { const cJSON *x; cJSON_ArrayForEach(x, c) if (str(x, "text")) { txt = str(x, "text"); break; } }
                ev[n].kind = CS_TOOL_RESULT;
                ev[n].is_error = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(b, "is_error"));
                snprintf(ev[n].id, sizeof ev[n].id, "%s", str(b, "tool_use_id") ? str(b, "tool_use_id") : "");
                ev[n].text = dupcut(txt, 2000);
                n++;
            }
        }
        const cJSON *gop = !strcmp(type, "user") ? cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "tool_use_result"), "gitOperation") : NULL;
        if (cJSON_IsObject(gop) && n < max) {   /* what the command did to the repository, exactly (roadmap 91) */
            memset(&ev[n], 0, sizeof ev[n]);
            ev[n].kind = CS_GIT;
            snprintf(ev[n].tool, sizeof ev[n].tool, "op");
            ev[n].input = cJSON_PrintUnformatted(gop);
            n++;
        }
    } else if (type && !strcmp(type, "result") && n < max) {
        cs_result_from(j, &ev[n]);
        n++;
    } else if (type && !strcmp(type, "control_request") && n < max && (cs_permission_from(j, &ev[n]) || cs_elicit_from(j, &ev[n]))) {
        n++;
    } else if (type && !strcmp(type, "control_cancel_request") && n < max) {   /* it no longer waits for an answer */
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_WITHDRAWN;
        snprintf(ev[n].id, sizeof ev[n].id, "%s", str(j, "request_id") ? str(j, "request_id") : "");
        n++;
    } else if (type && !strcmp(type, "conversation_reset") && n < max) {   /* the conversation started again (roadmap 49) */
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_NOTE;
        ev[n].input = cJSON_PrintUnformatted(j);
        n++;
    } else if (n < max && type && ((!strcmp(type, "system") && str(j, "subtype") && !strcmp(str(j, "subtype"), "commands_changed"))
               || (!strcmp(type, "control_response") && cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "response"), "response"), "commands"))))) {   /* its commands (roadmap 48) */
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_COMMANDS;
        ev[n].input = cJSON_PrintUnformatted(j);
        n++;
    } else if (type && (!strcmp(type, "control_response") || !strcmp(type, "control_request")) && n < max) {
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_CONTROL;
        const cJSON *rs = cJSON_GetObjectItemCaseSensitive(j, "response");
        if (!strcmp(type, "control_response") && str(rs, "request_id")) {   /* an answer: which request, and the answer (roadmap 55) */
            snprintf(ev[n].id, sizeof ev[n].id, "%s", str(rs, "request_id"));
            ev[n].input = cJSON_PrintUnformatted(rs);
        }
        n++;
    }
    cJSON_Delete(j);
    return n;
}

void cs_free(CsEvent *ev, int n) { for (int i = 0; i < n; i++) { free(ev[i].text); free(ev[i].input); free(ev[i].suggest); free(ev[i].url); ev[i].text = ev[i].input = ev[i].suggest = ev[i].url = NULL; } }

char *cs_user_message(const char *text, const char *session)
{
    cJSON *root = cJSON_CreateObject(), *msg = cJSON_AddObjectToObject(root, "message");
    cJSON_AddStringToObject(root, "type", "user");
    cJSON_AddStringToObject(msg, "role", "user");
    cJSON_AddStringToObject(msg, "content", text ? text : "");
    cJSON_AddNullToObject(root, "parent_tool_use_id");
    cJSON_AddStringToObject(root, "session_id", session && *session ? session : "default");
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return s;
}

char *cs_user_message_next(const char *text, const char *session, const char *uuid)
{
    cJSON *root = cJSON_CreateObject(), *msg = cJSON_AddObjectToObject(root, "message");
    cJSON_AddStringToObject(root, "type", "user");
    cJSON_AddStringToObject(msg, "role", "user");
    cJSON_AddStringToObject(msg, "content", text ? text : "");
    cJSON_AddNullToObject(root, "parent_tool_use_id");
    cJSON_AddStringToObject(root, "session_id", session && *session ? session : "default");
    cJSON_AddStringToObject(root, "priority", "next");
    if (uuid && *uuid) cJSON_AddStringToObject(root, "uuid", uuid);   /* (its lifecycle is said by it, and it can be taken back while it waits: roadmap 88) */
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return s;
}

char *cs_user_message_images(const char *text, const char *session, const CsImage *im, int n)
{
    if (n <= 0) return cs_user_message(text, session);
    cJSON *root = cJSON_CreateObject(), *msg = cJSON_AddObjectToObject(root, "message"), *content;
    cJSON_AddStringToObject(root, "type", "user");
    cJSON_AddStringToObject(msg, "role", "user");
    content = cJSON_AddArrayToObject(msg, "content");
    for (int i = 0; i < n; i++) {   /* each image as base64, then the text */
        cJSON *b = cJSON_CreateObject(), *src = cJSON_AddObjectToObject(b, "source");
        cJSON_AddStringToObject(b, "type", "image");
        cJSON_AddStringToObject(src, "type", "base64");
        cJSON_AddStringToObject(src, "media_type", im[i].media);
        cJSON_AddStringToObject(src, "data", im[i].data);
        cJSON_AddItemToArray(content, b);
    }
    if (text && *text) { cJSON *tx = cJSON_CreateObject(); cJSON_AddStringToObject(tx, "type", "text"); cJSON_AddStringToObject(tx, "text", text); cJSON_AddItemToArray(content, tx); }
    cJSON_AddNullToObject(root, "parent_tool_use_id");
    cJSON_AddStringToObject(root, "session_id", session && *session ? session : "default");
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return s;
}

static char *control(const char *rid, cJSON *r)   /* a control_request around r (taken) */
{
    cJSON *m = cJSON_CreateObject();
    cJSON_AddStringToObject(m, "type", "control_request");
    cJSON_AddStringToObject(m, "request_id", rid);
    cJSON_AddItemToObject(m, "request", r);
    char *s = cJSON_PrintUnformatted(m);
    cJSON_Delete(m);
    return s;
}
char *cs_mcp(const char *rid, const char *subtype, const char *server, int enabled)   /* an MCP server's (roadmap 54) */
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", subtype);
    if (server) cJSON_AddStringToObject(r, "serverName", server);
    if (enabled >= 0) cJSON_AddBoolToObject(r, "enabled", enabled);
    return control(rid, r);
}

char *cs_set_model(const char *model)
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "set_model");
    if (model && *model) cJSON_AddStringToObject(r, "model", model);   /* (none: its default) */
    return control("c3-set-model", r);
}
char *cs_set_mode(const char *mode)
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "set_permission_mode");
    cJSON_AddStringToObject(r, "mode", mode ? mode : "default");
    return control("c3-set-mode", r);
}
char *cs_set_effort(const char *effort)
{
    cJSON *r = cJSON_CreateObject(), *st = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "apply_flag_settings");   /* (for this session only: update_settings writes a settings file) */
    cJSON_AddStringToObject(st, "effortLevel", effort ? effort : "");
    cJSON_AddItemToObject(r, "settings", st);
    return control("c3-set-effort", r);
}
char *cs_set_autocompact(int on)   /* auto-compact off or on, in the running session (roadmap 86): its window is a launch setting */
{
    cJSON *r = cJSON_CreateObject(), *st = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "apply_flag_settings");
    cJSON_AddBoolToObject(st, "autoCompactEnabled", on);
    cJSON_AddItemToObject(r, "settings", st);
    return control("c3-autocompact", r);
}
char *cs_side_question(const char *question, const char *history_json)   /* (roadmap 87): Claude Code's /btw, answered from the conversation, with no tools, and not added to it */
{
    cJSON *r = cJSON_CreateObject(), *h = history_json ? cJSON_Parse(history_json) : NULL;
    cJSON_AddStringToObject(r, "subtype", "side_question");
    cJSON_AddStringToObject(r, "question", question ? question : "");
    if (!cJSON_IsArray(h)) { cJSON_Delete(h); h = cJSON_CreateArray(); }
    cJSON_AddItemToObject(r, "history", h);
    return control("c3-side", r);
}
int cs_side_answer(const char *response_json, char **answer)   /* {"response": "..." or null, "synthetic": false} */
{
    cJSON *j = response_json ? cJSON_Parse(response_json) : NULL;
    const char *a = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "response"));
    *answer = NULL;
    if (a && *a) { size_t n = strlen(a); *answer = malloc(n + 1); if (*answer) memcpy(*answer, a, n + 1); }
    cJSON_Delete(j);
    return *answer != NULL;
}
char *cs_side_history_add(const char *history_json, const char *question, const char *response, int max)   /* the next question's history: this one added, the oldest dropped past max */
{
    cJSON *h = history_json ? cJSON_Parse(history_json) : NULL, *e = cJSON_CreateObject();
    if (!cJSON_IsArray(h)) { cJSON_Delete(h); h = cJSON_CreateArray(); }
    cJSON_AddStringToObject(e, "question", question ? question : "");
    cJSON_AddStringToObject(e, "response", response ? response : "");
    cJSON_AddItemToArray(h, e);
    while (cJSON_GetArraySize(h) > (max > 0 ? max : 1)) cJSON_DeleteItemFromArray(h, 0);
    char *s = cJSON_PrintUnformatted(h);
    cJSON_Delete(h);
    return s;
}
char *cs_cancel_async(const char *message_uuid)   /* (roadmap 88): a message sent while it works, taken back while it waits */
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "cancel_async_message");
    cJSON_AddStringToObject(r, "message_uuid", message_uuid ? message_uuid : "");
    return control("c3-unsteer", r);
}
int cs_cancel_answer(const char *response_json)   /* {"cancelled": true, "message_uuid": ...}: 1; cancelled false (already taken in): 0 */
{
    cJSON *j = response_json ? cJSON_Parse(response_json) : NULL;
    int c = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "cancelled"));
    cJSON_Delete(j);
    return c;
}
int cs_lifecycle(const char *line, char *uuid, unsigned ucap)   /* (roadmap 88) a message's command_lifecycle: its state (CS_LC_*) and the message's uuid; 0 if the line isn't one */
{
    if (!line || !strstr(line, "\"command_lifecycle\"")) return 0;
    cJSON *j = cJSON_Parse(line);
    const char *ty = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "type")), *u = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "command_uuid")),
               *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "state"));
    int r = 0;
    if (ty && !strcmp(ty, "command_lifecycle") && u && *u && st) {
        r = !strcmp(st, "queued") ? CS_LC_QUEUED : !strcmp(st, "started") ? CS_LC_STARTED : !strcmp(st, "completed") ? CS_LC_COMPLETED : !strcmp(st, "cancelled") ? CS_LC_CANCELLED : 0;
        if (r && uuid && ucap) snprintf(uuid, ucap, "%s", u);
    }
    cJSON_Delete(j);
    return r;
}
char *cs_get_settings(void)
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "get_settings");
    return control("c3-get-settings", r);
}

char *cs_hooks_listing(void)   /* which hooks run (roadmap 62) */
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "get_hooks_listing");
    return control("c3-hooks", r);
}
char *cs_turn_changes(const char *user_message_id)
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "rewind_files");
    cJSON_AddStringToObject(r, "user_message_id", user_message_id ? user_message_id : "");
    cJSON_AddTrueToObject(r, "dry_run");
    return control("c3-rwf-chg", r);
}
char *cs_rewind_files(const char *user_message_id, int dry_run)   /* the files it changed since that message, put back (roadmap 71): a dry run says which */
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "rewind_files");
    cJSON_AddStringToObject(r, "user_message_id", user_message_id ? user_message_id : "");
    if (dry_run) cJSON_AddTrueToObject(r, "dry_run");
    return control(dry_run ? "c3-rwf-dry" : "c3-rwf", r);
}
char *cs_permission_rules(void)   /* what it may do here (roadmap 65) */
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "list_permission_rules");
    return control("c3-perms", r);
}
char *cs_context_usage(void)   /* Claude Code's own account of its context (roadmap 59): the summary (no token-count calls) */
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "get_context_usage");
    cJSON_AddStringToObject(r, "detail", "summary");
    return control("c3-context", r);
}
char *cs_context_fill(void)   /* how full, by its own measure (roadmap 85): the same question, asked after each turn, said as numbers */
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "get_context_usage");
    cJSON_AddStringToObject(r, "detail", "summary");
    return control("c3-fill", r);
}

char *cs_task_output(const char *task_id)   /* the end of a background task's output (roadmap 60): the last 8 KiB, running or ended */
{
    cJSON *m = cJSON_CreateObject(), *r = cJSON_CreateObject();
    char rid[96];
    snprintf(rid, sizeof rid, "c3-out-%.80s", task_id ? task_id : "");
    cJSON_AddStringToObject(m, "type", "control_request");
    cJSON_AddStringToObject(m, "request_id", rid);
    cJSON_AddStringToObject(r, "subtype", "get_task_output");
    cJSON_AddStringToObject(r, "task_id", task_id ? task_id : "");
    cJSON_AddItemToObject(m, "request", r);
    char *s = cJSON_PrintUnformatted(m);
    cJSON_Delete(m);
    return s;
}

char *cs_stop_task(const char *task_id)   /* one background task stopped (roadmap 56): its task_notification says it ended */
{
    cJSON *m = cJSON_CreateObject(), *r = cJSON_CreateObject();
    char rid[96];
    snprintf(rid, sizeof rid, "c3-stop-%.80s", task_id ? task_id : "");
    cJSON_AddStringToObject(m, "type", "control_request");
    cJSON_AddStringToObject(m, "request_id", rid);
    cJSON_AddStringToObject(r, "subtype", "stop_task");
    cJSON_AddStringToObject(r, "task_id", task_id ? task_id : "");
    cJSON_AddItemToObject(m, "request", r);
    char *s = cJSON_PrintUnformatted(m);
    cJSON_Delete(m);
    return s;
}

char *cs_background_tasks(const char *tool_use_id)   /* (roadmap 95): it answers backgrounded true, or false if that one had ended */
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "background_tasks");
    if (tool_use_id && *tool_use_id) cJSON_AddStringToObject(r, "tool_use_id", tool_use_id);
    return control("c3-bg", r);
}

int cs_background_answer(const char *response_json)
{
    cJSON *j = response_json ? cJSON_Parse(response_json) : NULL;
    const cJSON *b = cJSON_GetObjectItemCaseSensitive(j, "backgrounded");
    int went = !cJSON_IsBool(b) || cJSON_IsTrue(b);   /* (all of them: an empty answer) */
    cJSON_Delete(j);
    return went;
}

char *cs_status(void)   /* Claude Code's status (roadmap 96): its own /status, as rows */
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "get_status");
    return control("c3-st", r);
}

char *cs_status_text(const char *response_json)
{
    cJSON *j = response_json ? cJSON_Parse(response_json) : NULL;
    const cJSON *secs = cJSON_GetObjectItemCaseSensitive(j, "sections"), *sec;
    size_t cap = 256, n = 0;
    char *b = malloc(cap);
    int rows = 0;
    if (!b) { cJSON_Delete(j); return NULL; }
    b[0] = 0;
#define ADD(...) do { int k_ = snprintf(NULL, 0, __VA_ARGS__); if (n + k_ + 1 > cap) { while (n + k_ + 1 > cap) cap *= 2; char *nb_ = realloc(b, cap); if (!nb_) { free(b); cJSON_Delete(j); return NULL; } b = nb_; } snprintf(b + n, cap - n, __VA_ARGS__); n += k_; } while (0)
    ADD("Claude Code's status");
    cJSON_ArrayForEach(sec, secs) {
        const char *title = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(sec, "title"));
        const cJSON *rs = cJSON_GetObjectItemCaseSensitive(sec, "rows"), *row;
        ADD("\n\n%s", title && *title ? title : "");
        cJSON_ArrayForEach(row, rs) {
            const char *l = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(row, "label"));
            const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(row, "value"));
            if (!v) continue;
            if (l && *l) ADD("\n%s: %s", l, v); else ADD("\n%s", v);
            rows++;
        }
    }
#undef ADD
    cJSON_Delete(j);
    if (!rows) { free(b); return NULL; }
    return b;
}

char *cs_set_cwd(const char *path, const char *trusted)   /* Claude Code moved to another folder (roadmap 97) */
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "subtype", "set_cwd");
    cJSON_AddStringToObject(r, "path", path ? path : "");
    if (trusted && *trusted) {   /* the person trusted exactly the folder it named */
        cJSON_AddTrueToObject(r, "trust_accepted");
        cJSON_AddStringToObject(r, "trusted_directory", trusted);
    }
    return control("c3-cd", r);
}

int cs_cwd_answer(const char *response_json, char *out, size_t cap)
{
    cJSON *j = response_json ? cJSON_Parse(response_json) : NULL;
    const char *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "status"));
    const char *cwd = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "cwd"));
    const char *dir = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "directory"));
    const char *msg = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "message"));
    const char *why = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "reason"));
    int r = CWD_REFUSED;
    if (out && cap) out[0] = 0;
    if (st && !strcmp(st, "ok") && cwd) {
        r = cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(j, "changed")) ? CWD_SAME : CWD_MOVED;
        if (out && cap) snprintf(out, cap, "%s", cwd);
    } else if (st && !strcmp(st, "needs_trust") && dir && *dir) {
        r = CWD_TRUST;
        if (out && cap) snprintf(out, cap, "%s", dir);
    } else if (out && cap) snprintf(out, cap, "%s", msg && *msg ? msg : why && *why ? why : "Claude Code didn't say why.");
    cJSON_Delete(j);
    return r;
}

char *cs_initialize(const char *request_id)
{
    cJSON *m = cJSON_CreateObject(), *r = cJSON_CreateObject();
    cJSON_AddStringToObject(m, "type", "control_request");
    cJSON_AddStringToObject(m, "request_id", request_id);
    cJSON_AddStringToObject(r, "subtype", "initialize");
    cJSON_AddBoolToObject(r, "perTaskStopAffordance", 1);   /* c3code stops background tasks one at a time (roadmap 56), so Stop spares them */
    cJSON_AddItemToObject(m, "request", r);
    char *s = cJSON_PrintUnformatted(m);
    cJSON_Delete(m);
    return s;
}

char *cs_interrupt(const char *request_id)
{
    cJSON *m = cJSON_CreateObject(), *r = cJSON_CreateObject();
    cJSON_AddStringToObject(m, "type", "control_request");
    cJSON_AddStringToObject(m, "request_id", request_id);
    cJSON_AddStringToObject(r, "subtype", "interrupt");
    cJSON_AddItemToObject(m, "request", r);
    char *s = cJSON_PrintUnformatted(m);
    cJSON_Delete(m);
    return s;
}

void cs_args(char *dst, unsigned cap, const char *mode, const char *resume)
{
    snprintf(dst, cap, "-p --input-format stream-json --output-format stream-json --verbose --include-partial-messages --permission-mode %s%s%s",
             mode && *mode ? mode : "default", resume && *resume ? " --resume " : "", resume && *resume ? resume : "");
}
