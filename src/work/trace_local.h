/* c3code work: running a tracing tool on your own machine (roadmap 24), portable. For each one c3code knows (Langfuse,
 * Jaeger, Arize Phoenix): what it takes and the commands to start it (c3code doesn't install it for you), a check that
 * it's there and answering, and the export preset that sends traces to it (work/trace_export). */
#ifndef C3_TRACE_LOCAL_H
#define C3_TRACE_LOCAL_H
#include <stddef.h>
#include "work/trace_export.h"

typedef struct {
    const char *id, *name;
    const char *about;         /* what it is, in a sentence */
    const char *needs;         /* what it takes */
    const char *steps;         /* the commands, a line each */
    const char *ready;         /* how you know it's started */
    const char *base;          /* where it answers by default ("http://localhost:3000") */
    const char *health;        /* a GET there that answers 2xx when it's up ("/api/public/health") */
    const char *otlp;          /* where it takes OTLP over HTTP, from base ("/v1/traces"; NULL: through the preset's own path) */
    int kind;                  /* the preset: TX_LANGFUSE (own) or TX_COLLECTOR */
    const char *after;         /* what's left to do in its UI before traces go there ("" nothing) */
} TraceLocalTool;

int trace_local_count(void);
const TraceLocalTool *trace_local_at(int i);
const TraceLocalTool *trace_local_find(const char *id);   /* "langfuse", "jaeger", "phoenix" (any case) */
/* the guide, markdown (a new string): what it is, what it takes, the commands, how you know it's up, what's next */
char *trace_local_guide(const TraceLocalTool *t);
/* where it is: base, or the address you gave ("" or NULL: its default); 0 if that isn't an http(s) address */
int trace_local_base(const TraceLocalTool *t, const char *given, char *out, size_t cap);
/* is it there? its health check, then (a collector) whether it takes OTLP: 1 if it's ready for traces; msg in words,
 * with what to do if it isn't */
int trace_local_check(const TraceLocalTool *t, const char *given, char *msg, size_t cap);
/* the export preset for it (no keys: Langfuse's come from its UI); 0 if given isn't an address */
int trace_local_preset(const TraceLocalTool *t, const char *given, TraceDest *d);

#endif
