/* c3code work: running a tracing tool locally (see trace_local.h). What each takes, from its own documentation. */
#include "work/trace_local.h"
#include "platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static const TraceLocalTool k_tools[] = {
    { "langfuse", "Langfuse",
      "An open-source LLM observability platform: traces, sessions, costs, evaluations. Its Docker Compose setup is meant for local use and testing.",
      "git, and Docker with Docker Compose (Docker Desktop on Windows and macOS). Several containers (its web app, a worker, Postgres, ClickHouse, Redis, MinIO): give Docker a few GB of memory.",
      "git clone https://github.com/langfuse/langfuse.git\ncd langfuse\n# set your own secrets where docker-compose.yml says # CHANGEME\ndocker compose up",
      "The first start takes 2 to 3 minutes; it's ready when the langfuse-web-1 container logs \"Ready\".",
      "http://localhost:3000", "/api/public/health", NULL, TX_LANGFUSE,
      "There's no default login: open it, Sign up for the first user, create an organization and a project, and in the project's settings create an API key (pk-lf-... and sk-lf-...): c3code asks for those." },
    { "jaeger", "Jaeger",
      "A distributed tracing system (a CNCF project): a timeline of each trace and its spans. Its all-in-one image keeps traces in memory, which is right for looking at your own.",
      "Docker.",
      "docker run --rm --name jaeger -p 16686:16686 -p 4317:4317 -p 4318:4318 cr.jaegertracing.io/jaegertracing/jaeger:2.9.0",
      "It's up in seconds; its UI is at http://localhost:16686, and it takes OTLP over HTTP on port 4318.",
      "http://localhost:4318", NULL, "/v1/traces", TX_COLLECTOR,
      "" },
    { "phoenix", "Arize Phoenix",
      "An open-source AI observability tool: traces of LLM and agent runs, with evaluations. It takes OTLP over HTTP on the same port as its UI.",
      "Docker.",
      "docker run -p 6006:6006 -p 4317:4317 -i -t arizephoenix/phoenix:latest",
      "It's up in seconds; its UI is at http://localhost:6006.",
      "http://localhost:6006", "/healthz", "/v1/traces", TX_COLLECTOR,
      "" },
};

int trace_local_count(void) { return (int)(sizeof k_tools / sizeof k_tools[0]); }
const TraceLocalTool *trace_local_at(int i) { return i >= 0 && i < trace_local_count() ? &k_tools[i] : NULL; }
const TraceLocalTool *trace_local_find(const char *id)
{
    for (int i = 0; id && i < trace_local_count(); i++) {
        const char *a = k_tools[i].id, *b = id;
        while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) a++, b++;
        if (!*a && !*b) return &k_tools[i];
    }
    return NULL;
}

char *trace_local_guide(const TraceLocalTool *t)
{
    size_t cap = 4096 + strlen(t->steps) + strlen(t->after);
    char *o = malloc(cap);
    int ui = !strcmp(t->id, "jaeger") ? 16686 : 0;
    snprintf(o, cap,
             "## %s, on your own machine\n\n%s\n\n**What it takes:** %s\n\n**To start it** (c3code doesn't install it for you):\n\n```\n%s\n```\n\n%s\n\n"
             "%s%s%s"
             "Then **Check it's running**, and **Use it for traces**: traces go to %s%s%s. Nothing leaves your machine.",
             t->name, t->about, t->needs, t->steps, t->ready, t->after[0] ? "**Before traces go there:** " : "", t->after, t->after[0] ? "\n\n" : "",
             t->base, t->otlp ? t->otlp : "/api/public/otel/v1/traces", ui ? " (its UI: http://localhost:16686)" : "");
    return o;
}

int trace_local_base(const TraceLocalTool *t, const char *given, char *out, size_t cap)
{
    const char *b = given && *given ? given : t->base;
    if (strncmp(b, "http://", 7) && strncmp(b, "https://", 8)) return 0;
    for (const char *c = b; *c; c++) if (*c == ' ' || *c == '\'' || *c == '"' || *c == '\\' || (unsigned char)*c < 32) return 0;
    snprintf(out, cap, "%s", b);
    size_t n = strlen(out);
    while (n && out[n - 1] == '/') out[--n] = 0;
    if (t->otlp && n >= strlen(t->otlp) && !strcmp(out + n - strlen(t->otlp), t->otlp)) out[n - strlen(t->otlp)] = 0;   /* (its OTLP address given: the base) */
    return 1;
}

int trace_local_check(const TraceLocalTool *t, const char *given, char *msg, size_t cap)
{
    char base[400], url[600], err[300] = "";
    if (!trace_local_base(t, given, base, sizeof base)) { snprintf(msg, cap, "That isn't an address (http://localhost:...)."); return 0; }
    int status = 0;
    size_t rl = 0;
    char *r = NULL;
    if (t->health) {   /* its own health check */
        snprintf(url, sizeof url, "%s%s", base, t->health);
        r = pl_https_request_bin("GET", url, "User-Agent: c3code\n", NULL, 0, &status, err, sizeof err, &rl);
    } else {   /* a collector: an empty OTLP request is a valid one; it answers 200 */
        snprintf(url, sizeof url, "%s%s", base, t->otlp);
        r = pl_https_request_bin("POST", url, "Content-Type: application/x-protobuf\nUser-Agent: c3code\n", "", 0, &status, err, sizeof err, &rl);
    }
    free(r);
    if (!r || !status) { snprintf(msg, cap, "Nothing answers at %s: is %s started? (%s)", base, t->name, t->ready); return 0; }
    if (status < 200 || status >= 300) {
        snprintf(msg, cap, "Something answers at %s, but not as %s does (HTTP %d at %s)%s", base, t->name, status, url,
                 status == 503 && !strcmp(t->id, "langfuse") ? ": it may still be starting (2 to 3 minutes the first time)." : ": is that the right address?");
        return 0;
    }
    if (t->health && t->otlp) {   /* (Phoenix: its UI is up; does it take traces?) */
        snprintf(url, sizeof url, "%s%s", base, t->otlp);
        r = pl_https_request_bin("POST", url, "Content-Type: application/x-protobuf\nUser-Agent: c3code\n", "", 0, &status, err, sizeof err, &rl);
        free(r);
        if (!r || status < 200 || status >= 300) { snprintf(msg, cap, "%s is running at %s, but doesn't take traces at %s (HTTP %d).", t->name, base, url, status); return 0; }
    }
    snprintf(msg, cap, "%s is running at %s%s", t->name, base, t->after[0] ? ". Use it for traces with a project's API key from its settings." : ", ready for traces.");
    return 1;
}

int trace_local_preset(const TraceLocalTool *t, const char *given, TraceDest *d)
{
    memset(d, 0, sizeof *d);
    char base[400];
    if (!trace_local_base(t, given, base, sizeof base)) return 0;
    d->kind = t->kind;
    if (t->kind == TX_LANGFUSE) snprintf(d->region, sizeof d->region, "own");
    snprintf(d->url, sizeof d->url, "%.280s%s", base, t->kind == TX_COLLECTOR && t->otlp ? t->otlp : "");
    return 1;
}
