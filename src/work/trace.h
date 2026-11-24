/* c3code work: traces from what c3code knows (roadmap 21), portable. Each turn becomes an OpenTelemetry span,
 * `invoke_agent <agent>` (the agent, its provider, the model, tokens, cost, how it ended), and each tool step an
 * `execute_tool <tool>` child (its name, id, kind, status, how long it took), built from the engine's events
 * (engine/turn), so the desktop and c3code-server record the same. The span's shape follows the OpenTelemetry GenAI
 * conventions (gen_ai.*: still "Development", so they're mapped here, in one place, to follow them as they settle).
 * Prompts, outputs, tool arguments and results are left out unless capture is on: they can hold code and secrets. Out as
 * OTLP/JSON (an ExportTraceServiceRequest), a line a turn: what an OTLP/HTTP collector takes, and what c3code keeps. */
#ifndef C3_TRACE_H
#define C3_TRACE_H
#include <stddef.h>

#define TRACE_TOOLS 128
typedef struct {
    char span_id[17], call_id[96], name[64], kind[24];
    unsigned long long start_ms, end_ms;   /* wall clock (ms since 1970) */
    int status;                /* 0 running, 1 done, 2 failed */
    char *args, *result;       /* with capture only (new strings) */
} TraceTool;
typedef struct TraceTurn_ {
    int active, capture;
    char trace_id[33], span_id[17];
    char agent[32], provider[40], model[96], conversation[128], thread[64], project[200];
    unsigned long long start_ms, end_ms;
    long long in_tokens, out_tokens, cache_read_tokens, total_tokens;   /* -1: not said */
    double cost;
    int failed;
    char error[200];           /* why it failed ("interrupted", "the agent stopped"...) */
    char *input, *output;      /* with capture only */
    TraceTool tool[TRACE_TOOLS]; int ntool, dropped;
    unsigned seq;              /* for tool steps without an id of the agent's */
} TraceTurn;

/* the agent's provider, as the conventions name them ("claude" -> "anthropic", "codex" -> "openai"...); "" unknown */
const char *trace_provider(const char *agent);
/* a turn starts. rnd: 24 random bytes (the trace's id and the span's). prompt: kept only with capture */
void trace_begin(TraceTurn *t, int capture, const char *agent, const char *provider, const char *model, const char *conversation,
                 const char *thread, const char *project, const char *prompt, unsigned long long now_ms, const unsigned char *rnd);
/* a tool step starts (call_id NULL or "": its own), and ends (call_id NULL: the last one still running). rnd: 8 bytes */
void trace_tool_start(TraceTurn *t, const char *call_id, const char *name, const char *kind, const char *args, unsigned long long now_ms, const unsigned char *rnd);
void trace_tool_end(TraceTurn *t, const char *call_id, int failed, const char *result, unsigned long long now_ms);
void trace_text(TraceTurn *t, const char *text);   /* the agent's words (kept with capture only) */
void trace_model(TraceTurn *t, const char *model); /* the model it says it runs */
void trace_usage(TraceTurn *t, long long in, long long out, long long cache_read, long long total);   /* -1: not said */
/* it ends: steps still running end with it (failed when it did) */
void trace_end(TraceTurn *t, int failed, const char *why, double cost, unsigned long long now_ms);
/* the turn as OTLP/JSON: resource (service.name c3code, its version, host.name), the scope, the spans (a new string,
 * one line) */
char *trace_otlp(const TraceTurn *t, const char *version, const char *host);
void trace_free(TraceTurn *t);
/* where a day's traces go: "traces/2026-11-22.jsonl" under the data folder (out: that relative path) */
void trace_day_file(unsigned long long now_ms, char *out, size_t cap);

#endif
