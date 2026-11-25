/* c3code work: MCP servers that didn't start (roadmap 45). See mcp_status.h. */
#include "work/mcp_status.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

static const char *s_(const cJSON *o, const char *k) { const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(x) ? x->valuestring : NULL; }
static void cpy(char *d, size_t cap, const char *s)   /* on one line, ANSI escapes out */
{
    size_t o = 0;
    for (; s && *s && o + 1 < cap; s++) {
        if (*s == 0x1b) { if (s[1] == '[') { s += 2; while (*s && !(*s >= '@' && *s <= '~')) s++; if (!*s) break; } continue; }
        d[o++] = (*s == '\n' || *s == '\r' || *s == '\t') ? ' ' : *s;
    }
    while (o && d[o - 1] == ' ') o--;
    d[o] = 0;
}

int ms_from_claude_init(const cJSON *init, McpSt *out, int max)
{
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(init, "mcp_servers"), *x;
    int n = 0;
    cJSON_ArrayForEach(x, a) {
        if (n >= max) break;
        const char *nm = s_(x, "name"), *st = s_(x, "status");
        if (!nm || !st) continue;
        memset(&out[n], 0, sizeof out[n]);
        cpy(out[n].name, sizeof out[n].name, nm);
        out[n].state = !strcmp(st, "failed") ? MS_FAILED : !strcmp(st, "needs-auth") ? MS_SIGNIN : !strcmp(st, "pending") ? MS_STARTING : !strcmp(st, "disabled") ? MS_OFF : MS_OK;
        cpy(out[n].error, sizeof out[n].error, s_(x, "error"));
        n++;
    }
    return n;
}

int ms_from_codex(const cJSON *params, McpSt *out)
{
    const char *nm = s_(params, "name"), *st = s_(params, "status"), *why = s_(params, "failureReason");
    if (!nm || !st) return 0;
    memset(out, 0, sizeof *out);
    cpy(out->name, sizeof out->name, nm);
    out->state = why && !strcmp(why, "reauthenticationRequired") ? MS_SIGNIN : !strcmp(st, "failed") ? MS_FAILED : !strcmp(st, "starting") ? MS_STARTING : !strcmp(st, "cancelled") ? MS_OFF : MS_OK;
    cpy(out->error, sizeof out->error, s_(params, "error"));
    return 1;
}

void ms_words(const McpSt *s, const char *agent, const char *command, char *out, size_t cap)
{
    out[0] = 0;
    if (s->state == MS_SIGNIN)
        snprintf(out, cap, "The MCP server %s needs signing in, so %s can't use its tools: run %s mcp login %s, then send your next message.", s->name, agent, command, s->name);
    else if (s->state == MS_FAILED) {
        size_t L = (size_t)snprintf(out, cap, "The MCP server %s didn't start, so %s can't use its tools", s->name, agent);
        if (L < cap) snprintf(out + L, cap - L, s->error[0] ? ": %s%s" : ". Check how it's set up: its command, and that it runs on its own.", s->error, s->error[0] && !strchr(".!?", s->error[strlen(s->error) - 1]) ? "." : "");
    }
}
