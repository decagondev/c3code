/* c3code work: phone notification requests (see push_req.h). */
#include "work/push_req.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void header_safe(const char *in, char *out, size_t cap)   /* one line, printable ASCII-ish: no header injection */
{
    size_t k = 0;
    for (const unsigned char *p = (const unsigned char *)in; p && *p && k + 1 < cap; p++) out[k++] = (*p == '\r' || *p == '\n' || *p < 0x20) ? ' ' : (char)*p;
    out[k] = 0;
}

int push_ntfy(const char *topic_url, const char *title, const char *message, const char *tags, PushReq *out)
{
    memset(out, 0, sizeof *out);
    if (!topic_url || (strncmp(topic_url, "https://", 8) && strncmp(topic_url, "http://", 7))) return 0;
    snprintf(out->url, sizeof out->url, "%s", topic_url);
    char t[200], g[100];
    header_safe(title ? title : "c3code", t, sizeof t);
    header_safe(tags ? tags : "", g, sizeof g);
    snprintf(out->headers, sizeof out->headers, "Title: %s\r\n%s%s%sContent-Type: text/plain; charset=utf-8\r\n", t, g[0] ? "Tags: " : "", g, g[0] ? "\r\n" : "");
    size_t n = message ? strlen(message) : 0;
    out->body = malloc(n + 1);
    memcpy(out->body, message ? message : "", n + 1);
    return 1;
}

int push_telegram(const char *api, const char *token, const char *chat_id, const char *title, const char *message, PushReq *out)
{
    memset(out, 0, sizeof *out);
    if (!token || !*token || !chat_id || !*chat_id) return 0;
    for (const char *p = token; *p; p++) if (*p == '/' || *p == '?' || *p == '#' || *p == ' ') return 0;   /* a token, not a path */
    snprintf(out->url, sizeof out->url, "%s/bot%s/sendMessage", api && *api ? api : "https://api.telegram.org", token);
    snprintf(out->headers, sizeof out->headers, "Content-Type: application/json\r\n");
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "chat_id", chat_id);
    size_t n = (title ? strlen(title) : 0) + (message ? strlen(message) : 0) + 4;
    char *text = malloc(n);
    snprintf(text, n, "%s%s%s", title ? title : "", title && *title ? "\n" : "", message ? message : "");
    cJSON_AddStringToObject(j, "text", text);
    cJSON_AddBoolToObject(j, "disable_web_page_preview", 1);
    free(text);
    out->body = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return out->body != NULL;
}

void push_req_free(PushReq *r) { free(r->body); r->body = NULL; }

/* ---- the desktop's words for each push (roadmap 115: the desktop's and c3code-server's) ---- */

void push_words_title(const char *thread_title, char *out, size_t cap) { snprintf(out, cap, "c3code: %.200s", thread_title && *thread_title ? thread_title : "New thread"); }

void push_words_needs(const char *agent, const char *what, const char *detail, char *out, size_t cap)
{
    snprintf(out, cap, "%s %s%s%.400s", agent ? agent : "The agent", what && *what ? what : "needs you", detail && *detail ? ": " : "", detail && *detail ? detail : "");
}

void push_words_turn(const char *agent, int failed, char *out, size_t cap)
{
    snprintf(out, cap, failed ? "%s's turn failed." : "%s finished its turn.", agent ? agent : "The agent");
}

void push_words_digest(int done, int failed, int needs, char *out, size_t cap)   /* quiet hours over: what happened in them, in one */
{
    int n = snprintf(out, cap, "While you were away:");
    if (done > 0 && n > 0 && (size_t)n < cap) n += snprintf(out + n, cap - (size_t)n, " %d finished%s", done, failed > 0 || needs > 0 ? "," : "");
    if (failed > 0 && n > 0 && (size_t)n < cap) n += snprintf(out + n, cap - (size_t)n, " %d failed%s", failed, needs > 0 ? "," : "");
    if (needs > 0 && n > 0 && (size_t)n < cap) snprintf(out + n, cap - (size_t)n, " %d need%s you", needs, needs == 1 ? "s" : "");
}
