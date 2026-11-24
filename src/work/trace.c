/* c3code work: traces (see trace.h). The GenAI conventions' names, in one place: */
#include "work/trace.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define A_OP        "gen_ai.operation.name"
#define A_PROVIDER  "gen_ai.provider.name"
#define A_AGENT     "gen_ai.agent.name"
#define A_CONV      "gen_ai.conversation.id"
#define A_REQ_MODEL "gen_ai.request.model"
#define A_RESP_MODEL "gen_ai.response.model"
#define A_IN        "gen_ai.usage.input_tokens"
#define A_OUT       "gen_ai.usage.output_tokens"
#define A_CACHE     "gen_ai.usage.cache_read.input_tokens"
#define A_FINISH    "gen_ai.response.finish_reasons"
#define A_IN_MSGS   "gen_ai.input.messages"
#define A_OUT_MSGS  "gen_ai.output.messages"
#define A_TOOL      "gen_ai.tool.name"
#define A_TOOL_ID   "gen_ai.tool.call.id"
#define A_TOOL_TYPE "gen_ai.tool.type"
#define A_TOOL_ARGS "gen_ai.tool.call.arguments"
#define A_TOOL_RES  "gen_ai.tool.call.result"
#define A_ERROR     "error.type"
#define OP_AGENT    "invoke_agent"
#define OP_TOOL     "execute_tool"

static char *dup(const char *s) { if (!s) return NULL; size_t n = strlen(s); char *d = malloc(n + 1); memcpy(d, s, n + 1); return d; }
static void hex(const unsigned char *b, int n, char *out) { static const char h[] = "0123456789abcdef"; for (int i = 0; i < n; i++) { out[2 * i] = h[b[i] >> 4]; out[2 * i + 1] = h[b[i] & 15]; } out[2 * n] = 0; }
static void cpy(char *d, size_t cap, const char *s) { snprintf(d, cap, "%s", s ? s : ""); }

const char *trace_provider(const char *agent)
{
    static const char *const map[][2] = { { "claude", "anthropic" }, { "codex", "openai" }, { "grok", "x_ai" }, { "gemini", "gcp.gemini" },
                                          { "qwen", "alibaba" }, { "copilot", "github" }, { "cursor", "cursor" }, { NULL, NULL } };
    for (int i = 0; agent && map[i][0]; i++) if (!strcmp(agent, map[i][0])) return map[i][1];
    return "";   /* OpenCode, Goose: whichever provider they're set up with */
}

void trace_begin(TraceTurn *t, int capture, const char *agent, const char *provider, const char *model, const char *conversation,
                 const char *thread, const char *project, const char *prompt, unsigned long long now_ms, const unsigned char *rnd)
{
    trace_free(t);
    memset(t, 0, sizeof *t);
    t->active = 1;
    t->capture = capture;
    hex(rnd, 16, t->trace_id);
    hex(rnd + 16, 8, t->span_id);
    cpy(t->agent, sizeof t->agent, agent && *agent ? agent : "claude");
    cpy(t->provider, sizeof t->provider, provider && *provider ? provider : trace_provider(t->agent));
    cpy(t->model, sizeof t->model, model);
    cpy(t->conversation, sizeof t->conversation, conversation);
    cpy(t->thread, sizeof t->thread, thread);
    cpy(t->project, sizeof t->project, project);
    t->start_ms = now_ms;
    t->in_tokens = t->out_tokens = t->cache_read_tokens = t->total_tokens = -1;
    if (capture) t->input = dup(prompt);
}

void trace_tool_start(TraceTurn *t, const char *call_id, const char *name, const char *kind, const char *args, unsigned long long now_ms, const unsigned char *rnd)
{
    if (!t->active) return;
    if (t->ntool >= TRACE_TOOLS) { t->dropped++; return; }
    TraceTool *x = &t->tool[t->ntool++];
    memset(x, 0, sizeof *x);
    hex(rnd, 8, x->span_id);
    if (call_id && *call_id) cpy(x->call_id, sizeof x->call_id, call_id);
    else snprintf(x->call_id, sizeof x->call_id, "c3-%u", ++t->seq);
    cpy(x->name, sizeof x->name, name && *name ? name : "tool");
    cpy(x->kind, sizeof x->kind, kind);
    x->start_ms = now_ms;
    if (t->capture) x->args = dup(args);
}

void trace_tool_end(TraceTurn *t, const char *call_id, int failed, const char *result, unsigned long long now_ms)
{
    if (!t->active) return;
    TraceTool *x = NULL;
    for (int i = t->ntool - 1; i >= 0 && !x; i--)
        if (t->tool[i].status == 0 && (!call_id || !*call_id || !strcmp(t->tool[i].call_id, call_id))) x = &t->tool[i];
    if (!x) return;
    x->status = failed ? 2 : 1;
    x->end_ms = now_ms;
    if (t->capture && result) { free(x->result); x->result = dup(result); }
}

void trace_text(TraceTurn *t, const char *text)
{
    if (!t->active || !t->capture || !text) return;
    size_t a = t->output ? strlen(t->output) : 0, b = strlen(text);
    if (a + b > (1u << 20)) return;
    char *o = realloc(t->output, a + b + 2);
    if (!o) return;
    if (a) o[a++] = '\n';
    memcpy(o + a, text, b + 1);
    t->output = o;
}

void trace_model(TraceTurn *t, const char *model) { if (t->active && model && *model) cpy(t->model, sizeof t->model, model); }

void trace_usage(TraceTurn *t, long long in, long long out, long long cache_read, long long total)
{
    if (!t->active) return;
    if (in >= 0) t->in_tokens = in;
    if (out >= 0) t->out_tokens = out;
    if (cache_read >= 0) t->cache_read_tokens = cache_read;
    if (total >= 0) t->total_tokens = total;
}

void trace_end(TraceTurn *t, int failed, const char *why, double cost, unsigned long long now_ms)
{
    if (!t->active) return;
    t->end_ms = now_ms;
    t->failed = failed;
    t->cost = cost;
    cpy(t->error, sizeof t->error, failed ? (why && *why ? why : "error") : "");
    for (int i = 0; i < t->ntool; i++) if (t->tool[i].status == 0) { t->tool[i].status = failed ? 2 : 1; t->tool[i].end_ms = now_ms; }
}

/* OTLP/JSON's pieces */
static void attr_s(cJSON *a, const char *k, const char *v)
{
    if (!v || !*v) return;
    cJSON *x = cJSON_CreateObject();
    cJSON_AddStringToObject(x, "key", k);
    cJSON *val = cJSON_AddObjectToObject(x, "value");
    cJSON_AddStringToObject(val, "stringValue", v);
    cJSON_AddItemToArray(a, x);
}
static void attr_i(cJSON *a, const char *k, long long v)
{
    if (v < 0) return;
    char n[32];
    snprintf(n, sizeof n, "%lld", v);   /* int64 as a string, as OTLP/JSON has it */
    cJSON *x = cJSON_CreateObject();
    cJSON_AddStringToObject(x, "key", k);
    cJSON *val = cJSON_AddObjectToObject(x, "value");
    cJSON_AddStringToObject(val, "intValue", n);
    cJSON_AddItemToArray(a, x);
}
static void attr_d(cJSON *a, const char *k, double v)
{
    cJSON *x = cJSON_CreateObject();
    cJSON_AddStringToObject(x, "key", k);
    cJSON *val = cJSON_AddObjectToObject(x, "value");
    cJSON_AddNumberToObject(val, "doubleValue", v);
    cJSON_AddItemToArray(a, x);
}
static void attr_list(cJSON *a, const char *k, const char *one)
{
    cJSON *x = cJSON_CreateObject();
    cJSON_AddStringToObject(x, "key", k);
    cJSON *val = cJSON_AddObjectToObject(x, "value"), *arr = cJSON_AddObjectToObject(val, "arrayValue"), *vs = cJSON_AddArrayToObject(arr, "values");
    cJSON *s = cJSON_CreateObject();
    cJSON_AddStringToObject(s, "stringValue", one);
    cJSON_AddItemToArray(vs, s);
    cJSON_AddItemToArray(a, x);
}
static void nanos(cJSON *o, const char *k, unsigned long long ms) { char n[32]; snprintf(n, sizeof n, "%llu000000", ms); cJSON_AddStringToObject(o, k, n); }

static char *messages(const char *role, const char *text)   /* the conventions' messages: [{"role", "parts": [{"type": "text", "content"}]}] */
{
    cJSON *a = cJSON_CreateArray(), *m = cJSON_CreateObject(), *parts = cJSON_AddArrayToObject(m, "parts"), *p = cJSON_CreateObject();
    cJSON_AddStringToObject(m, "role", role);
    cJSON_AddStringToObject(p, "type", "text");
    cJSON_AddStringToObject(p, "content", text);
    cJSON_AddItemToArray(parts, p);
    cJSON_AddItemToArray(a, m);
    char *s = cJSON_PrintUnformatted(a);
    cJSON_Delete(a);
    return s;
}

static cJSON *span(cJSON *spans, const char *trace_id, const char *span_id, const char *parent, const char *name, unsigned long long start, unsigned long long end, int failed, const char *msg)
{
    cJSON *s = cJSON_CreateObject();
    cJSON_AddStringToObject(s, "traceId", trace_id);
    cJSON_AddStringToObject(s, "spanId", span_id);
    if (parent) cJSON_AddStringToObject(s, "parentSpanId", parent);
    cJSON_AddStringToObject(s, "name", name);
    cJSON_AddNumberToObject(s, "kind", 1);   /* SPAN_KIND_INTERNAL: the agent runs here, as a process of c3code's */
    nanos(s, "startTimeUnixNano", start);
    nanos(s, "endTimeUnixNano", end >= start ? end : start);
    cJSON *st = cJSON_AddObjectToObject(s, "status");
    cJSON_AddNumberToObject(st, "code", failed ? 2 : 1);   /* STATUS_CODE_ERROR, _OK */
    if (failed && msg && *msg) cJSON_AddStringToObject(st, "message", msg);
    cJSON_AddItemToArray(spans, s);
    return cJSON_AddArrayToObject(s, "attributes");
}

char *trace_otlp(const TraceTurn *t, const char *version, const char *host)
{
    cJSON *root = cJSON_CreateObject(), *rs = cJSON_AddArrayToObject(root, "resourceSpans"), *r = cJSON_CreateObject();
    cJSON_AddItemToArray(rs, r);
    cJSON *ra = cJSON_AddArrayToObject(cJSON_AddObjectToObject(r, "resource"), "attributes");
    attr_s(ra, "service.name", "c3code");
    attr_s(ra, "service.version", version);
    attr_s(ra, "host.name", host);
    cJSON *ss = cJSON_AddArrayToObject(r, "scopeSpans"), *sc = cJSON_CreateObject();
    cJSON_AddItemToArray(ss, sc);
    cJSON *scope = cJSON_AddObjectToObject(sc, "scope");
    cJSON_AddStringToObject(scope, "name", "c3code");
    if (version) cJSON_AddStringToObject(scope, "version", version);
    cJSON *spans = cJSON_AddArrayToObject(sc, "spans");
    char name[120];
    snprintf(name, sizeof name, OP_AGENT " %s", t->agent);
    cJSON *a = span(spans, t->trace_id, t->span_id, NULL, name, t->start_ms, t->end_ms, t->failed, t->error);
    attr_s(a, A_OP, OP_AGENT);
    attr_s(a, A_AGENT, t->agent);
    attr_s(a, A_PROVIDER, t->provider);
    attr_s(a, A_REQ_MODEL, t->model);
    attr_s(a, A_RESP_MODEL, t->model);
    attr_s(a, A_CONV, t->conversation);
    attr_i(a, A_IN, t->in_tokens);
    attr_i(a, A_OUT, t->out_tokens);
    attr_i(a, A_CACHE, t->cache_read_tokens);
    attr_i(a, "c3code.usage.total_tokens", t->total_tokens);   /* (an agent that says only the sum: Codex) */
    if (t->cost > 0) attr_d(a, "c3code.cost.usd", t->cost);
    attr_list(a, A_FINISH, t->failed ? "error" : "stop");
    if (t->failed) attr_s(a, A_ERROR, t->error);
    attr_s(a, "c3code.thread.id", t->thread);
    attr_s(a, "c3code.project", t->project);
    attr_i(a, "c3code.tool_steps", t->ntool + t->dropped);
    if (t->capture && t->input) { char *m = messages("user", t->input); attr_s(a, A_IN_MSGS, m); free(m); }
    if (t->capture && t->output) { char *m = messages("assistant", t->output); attr_s(a, A_OUT_MSGS, m); free(m); }
    for (int i = 0; i < t->ntool; i++) {
        const TraceTool *x = &t->tool[i];
        snprintf(name, sizeof name, OP_TOOL " %s", x->name);
        cJSON *ta = span(spans, t->trace_id, x->span_id, t->span_id, name, x->start_ms, x->end_ms, x->status == 2, x->status == 2 ? "the tool failed" : NULL);
        attr_s(ta, A_OP, OP_TOOL);
        attr_s(ta, A_TOOL, x->name);
        attr_s(ta, A_TOOL_ID, x->call_id);
        attr_s(ta, A_TOOL_TYPE, "function");
        attr_s(ta, "c3code.tool.kind", x->kind);
        if (x->status == 2) attr_s(ta, A_ERROR, "tool_error");
        if (t->capture && x->args) attr_s(ta, A_TOOL_ARGS, x->args);
        if (t->capture && x->result) attr_s(ta, A_TOOL_RES, x->result);
    }
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return s;
}

void trace_free(TraceTurn *t)
{
    free(t->input);
    free(t->output);
    t->input = t->output = NULL;
    for (int i = 0; i < t->ntool && i < TRACE_TOOLS; i++) { free(t->tool[i].args); free(t->tool[i].result); t->tool[i].args = t->tool[i].result = NULL; }
    t->active = 0;
}

void trace_day_file(unsigned long long now_ms, char *out, size_t cap)
{
    time_t s = (time_t)(now_ms / 1000);
    struct tm tmv, *tm = gmtime(&s);
    if (tm) tmv = *tm; else memset(&tmv, 0, sizeof tmv);
    snprintf(out, cap, "traces/%04d-%02d-%02d.jsonl", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
}
