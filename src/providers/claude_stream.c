/* c3code providers: Claude Code's stream-json protocol (see claude_stream.h). */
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

static char *tool_summary(const char *name, const cJSON *in)   /* "Read src/app.js", "Bash npm test" */
{
    static const char *keys[] = { "file_path", "command", "pattern", "path", "url", "query", "description", NULL };
    const char *arg = NULL;
    for (int i = 0; keys[i] && !arg; i++) arg = str(in, keys[i]);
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
    const cJSON *u = cJSON_GetObjectItemCaseSensitive(j, "usage");   /* what the turn used (-1: not said) */
    e->in_tokens = tokens_of(u, "input_tokens");
    e->out_tokens = tokens_of(u, "output_tokens");
    e->cache_read_tokens = tokens_of(u, "cache_read_input_tokens");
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
    } else if (type && (!strcmp(type, "assistant") || !strcmp(type, "user"))) {
        const cJSON *content = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "message"), "content"), *b;
        cJSON_ArrayForEach(b, content) {
            if (n >= max) break;
            const char *bt = str(b, "type");
            if (!bt) continue;
            memset(&ev[n], 0, sizeof ev[n]);
            if (!strcmp(bt, "text") && !strcmp(type, "assistant") && str(b, "text") && *str(b, "text")) { ev[n].kind = CS_TEXT; ev[n].text = dupcut(str(b, "text"), 1u << 20); n++; }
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
    } else if (type && !strcmp(type, "result") && n < max) {
        cs_result_from(j, &ev[n]);
        n++;
    } else if (type && (!strcmp(type, "control_response") || !strcmp(type, "control_request")) && n < max) {
        memset(&ev[n], 0, sizeof ev[n]);
        ev[n].kind = CS_CONTROL;
        n++;
    }
    cJSON_Delete(j);
    return n;
}

void cs_free(CsEvent *ev, int n) { for (int i = 0; i < n; i++) { free(ev[i].text); ev[i].text = NULL; } }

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
