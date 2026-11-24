/* c3code work: sending traces to the tools you use (roadmap 22), portable. Where: Langfuse (its cloud regions or your
 * own), LangSmith (its regions or your own, and a project), any OpenTelemetry collector (an address and headers), or off;
 * for everything or per project. How: the spans work/trace wrote (a line of OTLP/JSON a turn, in the data folder's
 * traces/YYYY-MM-DD.jsonl) are read from where the last batch sent ended (a cursor beside them), batched, encoded as
 * OTLP protobuf (every OTLP/HTTP receiver must take it; JSON is optional) and posted; what wasn't sent waits in those
 * files, retried with backoff, and what a receiver won't take is said and skipped. Keys reach here only as the front
 * end's sealed strings (DPAPI, the keyring): a callback unseals one as a request is made. */
#ifndef C3_TRACE_EXPORT_H
#define C3_TRACE_EXPORT_H
#include <stddef.h>
#include "cJSON.h"

enum { TX_OFF, TX_LANGFUSE, TX_LANGSMITH, TX_COLLECTOR };
typedef struct {
    int kind;                  /* TX_* */
    char region[16];           /* Langfuse: eu, us, jp, hipaa, own; LangSmith: us, eu, apac, aws, own */
    char url[300];             /* your own Langfuse's or LangSmith's address, or the collector's */
    char public_key[128];      /* Langfuse's public key (pk-lf-...): not a secret */
    char project[128];         /* LangSmith's project ("" its default) */
    char headers[600];         /* a collector's headers that aren't secret, "Name: value" a line */
    char sealed[2400];         /* the secret, sealed by the front end: Langfuse's secret key, LangSmith's API key, a
                                * collector's secret headers ("Authorization: Bearer ...") */
} TraceDest;
#define TRACE_PROJECTS 32
typedef struct { char folder[600]; TraceDest d; } TraceProjDest;
typedef struct { TraceDest all; TraceProjDest proj[TRACE_PROJECTS]; int nproj; } TraceExportCfg;

const char *trace_dest_name(int kind);                    /* "Langfuse", "LangSmith", "an OpenTelemetry collector", "off" */
const char *const *trace_dest_regions(int kind);          /* the regions it has (NULL-ended), "own" last */
void trace_dest_describe(const TraceDest *d, char *out, size_t cap);   /* "Langfuse (EU)", "LangSmith (own: https://...), project x" */
/* {"all": {...}, "projects": [{"folder", ...}]}; 0: err (cfg as it was) */
int trace_export_parse(TraceExportCfg *cfg, const char *json, char *err, size_t cap);
cJSON *trace_export_to_json(const TraceExportCfg *cfg);
/* a destination's pieces all there? 0: what's missing */
int trace_dest_valid(const TraceDest *d, char *why, size_t cap);
/* a project's own (NULL d: back to the one for everything); 0 if there's no room */
int trace_dest_set_project(TraceExportCfg *cfg, const char *folder, const TraceDest *d);
/* where a project's traces go: its own (the nearest folder above it with one), else the one for everything */
const TraceDest *trace_dest_for(const TraceExportCfg *cfg, const char *project);
const TraceDest *trace_dest_own(const TraceExportCfg *cfg, const char *folder);   /* its own only, or NULL */
int trace_export_any(const TraceExportCfg *cfg);          /* anything sent anywhere */

/* the request: its address and headers (with the secret, unsealed: wipe them after). 0: why */
int trace_dest_request(const TraceDest *d, const char *secret, char *url, size_t ucap, char *headers, size_t hcap, char *why, size_t wcap);

/* one turn's OTLP/JSON (trace_otlp's) appended as OTLP protobuf: its ResourceSpans, a field of the request (so turns'
 * encodings concatenated are one request). kind: the destination's (a few attributes it reads are added: Langfuse's
 * session and cost). 0 if it isn't one */
typedef struct { unsigned char *b; size_t n, cap; } TxBuf;
int trace_otlp_proto(const char *otlp_json, int kind, TxBuf *out);
void txbuf_free(TxBuf *b);
/* the receiver's answer (protobuf or JSON): spans it rejected, and why ("" none) */
long long trace_export_rejected(const char *body, size_t len, char *msg, size_t cap);

/* what an answer means: sent; try again later (it's down, busy, or it's this machine that's offline); the keys were
 * refused (waits for new ones, trying now and then); it won't take these (skipped, said) */
enum { TXV_SENT, TXV_RETRY, TXV_KEYS, TXV_SKIP };
int trace_export_verdict(int status);
unsigned trace_export_backoff_ms(int attempt);   /* 2 s, doubling, up to 5 minutes */

/* ---- sending what's been recorded ---- */
typedef struct { char file[64]; long long offset; } TraceCursor;   /* in traces/export_cursor.json */
int trace_cursor_load(const char *traces_dir, TraceCursor *c);    /* 0: none yet */
int trace_cursor_save(const char *traces_dir, const TraceCursor *c);
void trace_cursor_to_end(const char *traces_dir);   /* from now on (export just turned on: what was recorded before isn't sent) */

typedef struct {
    int attempt;                   /* tries of the batch now waiting */
    unsigned long long next_ms;    /* not before (pl_now_ms) */
    int sent, skipped;             /* turns, since it started */
    int pending;                   /* turns waiting, as last seen (at least) */
    int keys_refused;              /* the last answer refused the keys */
    char last[900];                /* what happened last, in words */
} TraceExportState;
typedef char *(*TraceUnsealFn)(void *ctx, const char *sealed);   /* the plain secret (a new string), NULL if it can't */
/* one batch (up to max_bytes of spans, the turns in a row going to the same place): 1 if something was sent or skipped
 * (call again), 0 if there's nothing to send now or it's waiting to try again */
int trace_export_step(const char *traces_dir, const TraceExportCfg *cfg, TraceUnsealFn unseal, void *ctx, TraceExportState *st,
                      unsigned long long now_ms, size_t max_bytes);

/* a test trace to d, now: whether it arrived, in plain words. 1 if it did */
int trace_export_test(const TraceDest *d, const char *secret, const char *version, const char *host, char *msg, size_t cap);

#endif
