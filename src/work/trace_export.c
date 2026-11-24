/* c3code work: sending traces (see trace_export.h). */
#include "work/trace_export.h"
#include "work/trace.h"
#include "platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static void cpy(char *d, size_t cap, const char *s) { snprintf(d, cap, "%s", s ? s : ""); }
static const char *js(const cJSON *o, const char *k) { const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); return s ? s : ""; }

static const char *const k_lf_regions[] = { "eu", "us", "jp", "hipaa", "own", NULL };
static const char *const k_ls_regions[] = { "us", "eu", "apac", "aws", "own", NULL };
static const char *const k_no_regions[] = { NULL };

const char *trace_dest_name(int kind)
{
    return kind == TX_LANGFUSE ? "Langfuse" : kind == TX_LANGSMITH ? "LangSmith" : kind == TX_COLLECTOR ? "an OpenTelemetry collector" : "off";
}
const char *const *trace_dest_regions(int kind) { return kind == TX_LANGFUSE ? k_lf_regions : kind == TX_LANGSMITH ? k_ls_regions : k_no_regions; }

static const char *region_word(const char *r)
{
    return !strcmp(r, "eu") ? "EU" : !strcmp(r, "us") ? "US" : !strcmp(r, "jp") ? "Japan" : !strcmp(r, "hipaa") ? "HIPAA" : !strcmp(r, "apac") ? "APAC"
         : !strcmp(r, "aws") ? "AWS US" : "your own";
}

void trace_dest_describe(const TraceDest *d, char *out, size_t cap)
{
    if (d->kind == TX_OFF) { cpy(out, cap, "off"); return; }
    if (d->kind == TX_COLLECTOR) { snprintf(out, cap, "the collector at %s", d->url); return; }
    size_t L = (size_t)snprintf(out, cap, "%s (%s%s%s)", trace_dest_name(d->kind), region_word(d->region), !strcmp(d->region, "own") ? ": " : "", !strcmp(d->region, "own") ? d->url : "");
    if (d->kind == TX_LANGSMITH && d->project[0] && L < cap) snprintf(out + L, cap - L, ", project %s", d->project);
}

static int region_ok(int kind, const char *r)
{
    for (const char *const *p = trace_dest_regions(kind); *p; p++) if (!strcmp(*p, r)) return 1;
    return 0;
}

static int dest_valid(const TraceDest *d, char *why, size_t cap, int need_secret)
{
    if (d->kind == TX_OFF) return 1;
    if (d->kind < TX_OFF || d->kind > TX_COLLECTOR) { cpy(why, cap, "not a destination c3code knows"); return 0; }
    if (d->kind != TX_COLLECTOR && !region_ok(d->kind, d->region)) { snprintf(why, cap, "%s has no region \"%s\"", trace_dest_name(d->kind), d->region); return 0; }
    if ((d->kind == TX_COLLECTOR || !strcmp(d->region, "own")) && strncmp(d->url, "http://", 7) && strncmp(d->url, "https://", 8)) {
        snprintf(why, cap, "%s needs its address (http://... or https://...)", d->kind == TX_COLLECTOR ? "The collector" : "Your own server");
        return 0;
    }
    for (const char *c = d->url; *c; c++) if (*c == ' ' || *c == '\'' || *c == '"' || *c == '\\' || (unsigned char)*c < 32) { cpy(why, cap, "the address has a character it can't have"); return 0; }
    if (d->kind == TX_LANGFUSE && strncmp(d->public_key, "pk-", 3)) { cpy(why, cap, "Langfuse needs its public key (pk-lf-...)"); return 0; }
    if (need_secret && d->kind != TX_COLLECTOR && !d->sealed[0]) { cpy(why, cap, d->kind == TX_LANGFUSE ? "Langfuse needs its secret key (sk-lf-...)" : "LangSmith needs an API key"); return 0; }
    for (const char *c = d->headers; *c; c++) if ((unsigned char)*c < 32 && *c != '\n') { cpy(why, cap, "a header has a character it can't have"); return 0; }
    return 1;
}

int trace_dest_valid(const TraceDest *d, char *why, size_t cap) { return dest_valid(d, why, cap, 1); }

static void dest_from(TraceDest *d, const cJSON *o)
{
    memset(d, 0, sizeof *d);
    const char *k = js(o, "kind");
    d->kind = !strcmp(k, "langfuse") ? TX_LANGFUSE : !strcmp(k, "langsmith") ? TX_LANGSMITH : !strcmp(k, "collector") ? TX_COLLECTOR : TX_OFF;
    cpy(d->region, sizeof d->region, js(o, "region"));
    cpy(d->url, sizeof d->url, js(o, "url"));
    size_t n = strlen(d->url);
    while (n && d->url[n - 1] == '/') d->url[--n] = 0;
    cpy(d->public_key, sizeof d->public_key, js(o, "public_key"));
    cpy(d->project, sizeof d->project, js(o, "project"));
    cpy(d->headers, sizeof d->headers, js(o, "headers"));
    cpy(d->sealed, sizeof d->sealed, js(o, "sealed"));
}
static cJSON *dest_json(const TraceDest *d)
{
    static const char *const kinds[] = { "off", "langfuse", "langsmith", "collector" };
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "kind", kinds[d->kind >= 0 && d->kind <= 3 ? d->kind : 0]);
    if (d->region[0]) cJSON_AddStringToObject(o, "region", d->region);
    if (d->url[0]) cJSON_AddStringToObject(o, "url", d->url);
    if (d->public_key[0]) cJSON_AddStringToObject(o, "public_key", d->public_key);
    if (d->project[0]) cJSON_AddStringToObject(o, "project", d->project);
    if (d->headers[0]) cJSON_AddStringToObject(o, "headers", d->headers);
    if (d->sealed[0]) cJSON_AddStringToObject(o, "sealed", d->sealed);   /* sealed: never the key itself */
    return o;
}

int trace_export_parse(TraceExportCfg *cfg, const char *json, char *err, size_t cap)
{
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    if (!cJSON_IsObject(o)) { cJSON_Delete(o); cpy(err, cap, "not a JSON object"); return 0; }
    TraceExportCfg *n = calloc(1, sizeof *n);
    char why[300];
    dest_from(&n->all, cJSON_GetObjectItemCaseSensitive(o, "all"));
    int ok = dest_valid(&n->all, why, sizeof why, 0);   /* (a key that couldn't be kept: set again, not the whole lost) */
    const cJSON *p;
    cJSON_ArrayForEach(p, cJSON_GetObjectItemCaseSensitive(o, "projects")) {
        if (!ok || n->nproj >= TRACE_PROJECTS) break;
        TraceProjDest *x = &n->proj[n->nproj];
        cpy(x->folder, sizeof x->folder, js(p, "folder"));
        dest_from(&x->d, p);
        if (!x->folder[0]) continue;
        if (!dest_valid(&x->d, why, sizeof why, 0)) { ok = 0; break; }
        n->nproj++;
    }
    cJSON_Delete(o);
    if (!ok) { snprintf(err, cap, "%s", why); free(n); return 0; }
    *cfg = *n;
    free(n);
    return 1;
}

cJSON *trace_export_to_json(const TraceExportCfg *cfg)
{
    cJSON *o = cJSON_CreateObject(), *a;
    cJSON_AddItemToObject(o, "all", dest_json(&cfg->all));
    a = cJSON_AddArrayToObject(o, "projects");
    for (int i = 0; i < cfg->nproj; i++) {
        cJSON *x = dest_json(&cfg->proj[i].d);
        cJSON_AddStringToObject(x, "folder", cfg->proj[i].folder);
        cJSON_AddItemToArray(a, x);
    }
    return o;
}

static int same_folder(const char *a, const char *b)
{
    size_t na = strlen(a), nb = strlen(b);
    while (na && (a[na - 1] == '/' || a[na - 1] == '\\')) na--;
    while (nb && (b[nb - 1] == '/' || b[nb - 1] == '\\')) nb--;
    if (na != nb) return 0;
    for (size_t i = 0; i < na; i++) {
        char x = a[i] == '\\' ? '/' : (char)tolower((unsigned char)a[i]), y = b[i] == '\\' ? '/' : (char)tolower((unsigned char)b[i]);
        if (x != y) return 0;
    }
    return 1;
}
static size_t under(const char *folder, const char *project)   /* project is folder or inside it: folder's length (0 no) */
{
    size_t n = strlen(folder);
    while (n && (folder[n - 1] == '/' || folder[n - 1] == '\\')) n--;
    if (!n || strlen(project) < n) return 0;
    for (size_t i = 0; i < n; i++) {
        char x = folder[i] == '\\' ? '/' : (char)tolower((unsigned char)folder[i]), y = project[i] == '\\' ? '/' : (char)tolower((unsigned char)project[i]);
        if (x != y) return 0;
    }
    return project[n] == 0 || project[n] == '/' || project[n] == '\\' ? n : 0;
}

int trace_dest_set_project(TraceExportCfg *cfg, const char *folder, const TraceDest *d)
{
    int i = 0;
    while (i < cfg->nproj && !same_folder(cfg->proj[i].folder, folder)) i++;
    if (!d) {
        if (i < cfg->nproj) { memmove(&cfg->proj[i], &cfg->proj[i + 1], sizeof cfg->proj[0] * (size_t)(cfg->nproj - i - 1)); cfg->nproj--; }
        return 1;
    }
    if (i == cfg->nproj) { if (cfg->nproj >= TRACE_PROJECTS) return 0; cfg->nproj++; }
    cpy(cfg->proj[i].folder, sizeof cfg->proj[i].folder, folder);
    cfg->proj[i].d = *d;
    return 1;
}

const TraceDest *trace_dest_own(const TraceExportCfg *cfg, const char *folder)
{
    for (int i = 0; i < cfg->nproj; i++) if (same_folder(cfg->proj[i].folder, folder)) return &cfg->proj[i].d;
    return NULL;
}

const TraceDest *trace_dest_for(const TraceExportCfg *cfg, const char *project)
{
    const TraceDest *best = &cfg->all;
    size_t bl = 0;
    for (int i = 0; project && i < cfg->nproj; i++) {
        size_t n = under(cfg->proj[i].folder, project);
        if (n > bl) { bl = n; best = &cfg->proj[i].d; }
    }
    return best;
}

int trace_export_any(const TraceExportCfg *cfg)
{
    if (cfg->all.kind != TX_OFF) return 1;
    for (int i = 0; i < cfg->nproj; i++) if (cfg->proj[i].d.kind != TX_OFF) return 1;
    return 0;
}

static void b64(const unsigned char *d, size_t n, char *out, size_t cap)
{
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t k = 0;
    for (size_t i = 0; i < n && k + 5 < cap; i += 3) {
        unsigned v = (unsigned)d[i] << 16 | (i + 1 < n ? (unsigned)d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        out[k++] = t[v >> 18 & 63]; out[k++] = t[v >> 12 & 63];
        out[k++] = i + 1 < n ? t[v >> 6 & 63] : '='; out[k++] = i + 2 < n ? t[v & 63] : '=';
    }
    out[k] = 0;
}

int trace_dest_request(const TraceDest *d, const char *secret, char *url, size_t ucap, char *headers, size_t hcap, char *why, size_t wcap)
{
    if (!trace_dest_valid(d, why, wcap)) return 0;
    if (d->kind == TX_OFF) { cpy(why, wcap, "export is off"); return 0; }
    if (d->kind != TX_COLLECTOR && (!secret || !*secret)) { cpy(why, wcap, "its key couldn't be unsealed (set it again)"); return 0; }
    for (const char *c = secret ? secret : ""; *c; c++) if ((unsigned char)*c < 32 && !(d->kind == TX_COLLECTOR && *c == '\n')) { cpy(why, wcap, "the key has a character it can't have"); return 0; }
    size_t H = (size_t)snprintf(headers, hcap, "Content-Type: application/x-protobuf\nUser-Agent: c3code\n");
    if (d->kind == TX_LANGFUSE) {
        const char *base = !strcmp(d->region, "us") ? "https://us.cloud.langfuse.com" : !strcmp(d->region, "jp") ? "https://jp.cloud.langfuse.com"
                         : !strcmp(d->region, "hipaa") ? "https://hipaa.cloud.langfuse.com" : !strcmp(d->region, "own") ? d->url : "https://cloud.langfuse.com";
        snprintf(url, ucap, "%s/api/public/otel/v1/traces", base);
        char pair[700], enc[1000];
        snprintf(pair, sizeof pair, "%s:%s", d->public_key, secret);
        b64((const unsigned char *)pair, strlen(pair), enc, sizeof enc);
        memset(pair, 0, sizeof pair);
        if (H < hcap) H += (size_t)snprintf(headers + H, hcap - H, "Authorization: Basic %s\nx-langfuse-ingestion-version: 4\n", enc);   /* (4: shown at once) */
        memset(enc, 0, sizeof enc);
    } else if (d->kind == TX_LANGSMITH) {
        const char *base = !strcmp(d->region, "eu") ? "https://eu.api.smith.langchain.com/otel" : !strcmp(d->region, "apac") ? "https://apac.api.smith.langchain.com/otel"
                         : !strcmp(d->region, "aws") ? "https://aws.api.smith.langchain.com/otel" : "https://api.smith.langchain.com/otel";
        if (!strcmp(d->region, "own")) snprintf(url, ucap, "%s/api/v1/otel/v1/traces", d->url);
        else snprintf(url, ucap, "%s/v1/traces", base);
        if (H < hcap) H += (size_t)snprintf(headers + H, hcap - H, "x-api-key: %s\n", secret);
        if (d->project[0] && H < hcap) H += (size_t)snprintf(headers + H, hcap - H, "Langsmith-Project: %s\n", d->project);
    } else {
        size_t n = strlen(d->url);
        snprintf(url, ucap, "%s%s", d->url, n >= 10 && !strcmp(d->url + n - 10, "/v1/traces") ? "" : "/v1/traces");
        if (d->headers[0] && H < hcap) H += (size_t)snprintf(headers + H, hcap - H, "%s\n", d->headers);
        if (secret && *secret && H < hcap) H += (size_t)snprintf(headers + H, hcap - H, "%s\n", secret);
    }
    if (H >= hcap) { cpy(why, wcap, "the headers are too long"); return 0; }
    return 1;
}

/* ---- OTLP protobuf (opentelemetry/proto/collector/trace/v1, trace/v1, common/v1) ---- */

static void put(TxBuf *b, const void *d, size_t n)
{
    if (b->n + n > b->cap) {
        size_t c = b->cap ? b->cap : 256;
        while (c < b->n + n) c *= 2;
        unsigned char *x = realloc(b->b, c);
        if (!x) return;
        b->b = x;
        b->cap = c;
    }
    memcpy(b->b + b->n, d, n);
    b->n += n;
}
static void varint(TxBuf *b, unsigned long long v) { unsigned char t[10]; int k = 0; do { t[k] = (unsigned char)(v & 127); v >>= 7; if (v) t[k] |= 128; k++; } while (v); put(b, t, (size_t)k); }
static void tag(TxBuf *b, int field, int wire) { varint(b, (unsigned long long)field << 3 | (unsigned)wire); }
static void lenfield(TxBuf *b, int field, const void *d, size_t n) { tag(b, field, 2); varint(b, n); put(b, d, n); }
static void strfield(TxBuf *b, int field, const char *s) { if (s && *s) lenfield(b, field, s, strlen(s)); }
static void fixed64(TxBuf *b, int field, unsigned long long v) { unsigned char t[8]; for (int i = 0; i < 8; i++) t[i] = (unsigned char)(v >> (8 * i)); tag(b, field, 1); put(b, t, 8); }
static void sub(TxBuf *b, int field, TxBuf *m) { lenfield(b, field, m->b ? m->b : (unsigned char *)"", m->n); txbuf_free(m); }
void txbuf_free(TxBuf *b) { free(b->b); b->b = NULL; b->n = b->cap = 0; }

static int hexid(TxBuf *b, int field, const char *h, size_t bytes)   /* a hex id, as its bytes */
{
    unsigned char raw[16];
    if (!h || strlen(h) != bytes * 2 || bytes > 16) return 0;
    for (size_t i = 0; i < bytes; i++) {
        unsigned v;
        if (sscanf(h + 2 * i, "%2x", &v) != 1 || !isxdigit((unsigned char)h[2 * i]) || !isxdigit((unsigned char)h[2 * i + 1])) return 0;
        raw[i] = (unsigned char)v;
    }
    lenfield(b, field, raw, bytes);
    return 1;
}

static void anyvalue(TxBuf *out, const cJSON *v)   /* AnyValue: 1 string, 2 bool, 3 int, 4 double, 5 array */
{
    const cJSON *x;
    if ((x = cJSON_GetObjectItemCaseSensitive(v, "stringValue")) && cJSON_IsString(x)) lenfield(out, 1, x->valuestring, strlen(x->valuestring));
    else if ((x = cJSON_GetObjectItemCaseSensitive(v, "boolValue")) && cJSON_IsBool(x)) { tag(out, 2, 0); varint(out, cJSON_IsTrue(x)); }
    else if ((x = cJSON_GetObjectItemCaseSensitive(v, "intValue"))) {
        long long n = cJSON_IsString(x) ? strtoll(x->valuestring, NULL, 10) : (long long)cJSON_GetNumberValue(x);
        tag(out, 3, 0);
        varint(out, (unsigned long long)n);
    } else if ((x = cJSON_GetObjectItemCaseSensitive(v, "doubleValue")) && cJSON_IsNumber(x)) {
        double d = x->valuedouble;
        unsigned long long u;
        memcpy(&u, &d, 8);
        fixed64(out, 4, u);
    } else if ((x = cJSON_GetObjectItemCaseSensitive(v, "arrayValue"))) {
        TxBuf arr = { 0 };
        const cJSON *e;
        cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(x, "values")) { TxBuf one = { 0 }; anyvalue(&one, e); sub(&arr, 1, &one); }
        sub(out, 5, &arr);
    }
}
static void kv(TxBuf *out, int field, const char *key, const cJSON *value)
{
    TxBuf m = { 0 }, v = { 0 };
    strfield(&m, 1, key);
    anyvalue(&v, value);
    sub(&m, 2, &v);
    sub(out, field, &m);
}
static void attrs(TxBuf *out, int field, const cJSON *arr)
{
    const cJSON *a;
    cJSON_ArrayForEach(a, arr) kv(out, field, js(a, "key"), cJSON_GetObjectItemCaseSensitive(a, "value"));
}
static const cJSON *attr(const cJSON *arr, const char *key)
{
    const cJSON *a;
    cJSON_ArrayForEach(a, arr) if (!strcmp(js(a, "key"), key)) return cJSON_GetObjectItemCaseSensitive(a, "value");
    return NULL;
}

static int span_proto(TxBuf *out, const cJSON *s, int kind)   /* Span */
{
    TxBuf m = { 0 };
    if (!hexid(&m, 1, js(s, "traceId"), 16) || !hexid(&m, 2, js(s, "spanId"), 8)) { txbuf_free(&m); return 0; }
    const char *parent = js(s, "parentSpanId");
    if (*parent && !hexid(&m, 4, parent, 8)) { txbuf_free(&m); return 0; }
    strfield(&m, 5, js(s, "name"));
    const cJSON *k = cJSON_GetObjectItemCaseSensitive(s, "kind");
    if (cJSON_IsNumber(k) && k->valueint) { tag(&m, 6, 0); varint(&m, (unsigned)k->valueint); }
    fixed64(&m, 7, strtoull(js(s, "startTimeUnixNano"), NULL, 10));
    fixed64(&m, 8, strtoull(js(s, "endTimeUnixNano"), NULL, 10));
    const cJSON *at = cJSON_GetObjectItemCaseSensitive(s, "attributes");
    attrs(&m, 9, at);
    if (kind == TX_LANGFUSE && !*parent) {   /* what Langfuse reads for a trace's session and cost, its input and output */
        const cJSON *v;
        if ((v = attr(at, "gen_ai.conversation.id"))) kv(&m, 9, "session.id", v);
        if ((v = attr(at, "c3code.cost.usd"))) kv(&m, 9, "gen_ai.usage.cost", v);
        if ((v = attr(at, "gen_ai.input.messages"))) kv(&m, 9, "langfuse.observation.input", v);
        if ((v = attr(at, "gen_ai.output.messages"))) kv(&m, 9, "langfuse.observation.output", v);
    }
    const cJSON *st = cJSON_GetObjectItemCaseSensitive(s, "status");
    if (st) {
        TxBuf sm = { 0 };
        strfield(&sm, 2, js(st, "message"));
        const cJSON *c = cJSON_GetObjectItemCaseSensitive(st, "code");
        if (cJSON_IsNumber(c) && c->valueint) { tag(&sm, 3, 0); varint(&sm, (unsigned)c->valueint); }
        sub(&m, 15, &sm);
    }
    sub(out, 2, &m);
    return 1;
}

int trace_otlp_proto(const char *otlp_json, int kind, TxBuf *out)
{
    cJSON *root = otlp_json ? cJSON_Parse(otlp_json) : NULL;
    const cJSON *rs, *ss, *s;
    int spans = 0, bad = 0;
    cJSON_ArrayForEach(rs, cJSON_GetObjectItemCaseSensitive(root, "resourceSpans")) {
        TxBuf r = { 0 }, res = { 0 };
        attrs(&res, 1, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(rs, "resource"), "attributes"));
        sub(&r, 1, &res);
        cJSON_ArrayForEach(ss, cJSON_GetObjectItemCaseSensitive(rs, "scopeSpans")) {
            TxBuf sc = { 0 }, scope = { 0 };
            const cJSON *so = cJSON_GetObjectItemCaseSensitive(ss, "scope");
            strfield(&scope, 1, js(so, "name"));
            strfield(&scope, 2, js(so, "version"));
            sub(&sc, 1, &scope);
            cJSON_ArrayForEach(s, cJSON_GetObjectItemCaseSensitive(ss, "spans")) { if (span_proto(&sc, s, kind)) spans++; else bad++; }
            sub(&r, 2, &sc);
        }
        sub(out, 1, &r);
    }
    cJSON_Delete(root);
    return spans > 0 && !bad;
}

static int rd_varint(const unsigned char *b, size_t n, size_t *i, unsigned long long *v)
{
    *v = 0;
    for (int sh = 0; *i < n && sh < 64; sh += 7) { unsigned char c = b[(*i)++]; *v |= (unsigned long long)(c & 127) << sh; if (!(c & 128)) return 1; }
    return 0;
}

long long trace_export_rejected(const char *body, size_t len, char *msg, size_t cap)
{
    if (msg && cap) msg[0] = 0;
    if (!body || !len) return 0;
    if (body[0] == '{') {   /* JSON: {"partialSuccess": {"rejectedSpans", "errorMessage"}} */
        cJSON *o = cJSON_Parse(body);
        const cJSON *p = cJSON_GetObjectItemCaseSensitive(o, "partialSuccess"), *r = cJSON_GetObjectItemCaseSensitive(p, "rejectedSpans");
        long long n = cJSON_IsString(r) ? strtoll(r->valuestring, NULL, 10) : cJSON_IsNumber(r) ? (long long)r->valuedouble : 0;
        if (msg) cpy(msg, cap, js(p, "errorMessage"));
        cJSON_Delete(o);
        return n;
    }
    const unsigned char *b = (const unsigned char *)body;   /* protobuf: 1 partial_success { 1 rejected_spans, 2 error_message } */
    size_t i = 0;
    long long rej = 0;
    while (i < len) {
        unsigned long long t, l;
        if (!rd_varint(b, len, &i, &t)) break;
        if ((t & 7) != 2) { unsigned long long x; if ((t & 7) == 0 && rd_varint(b, len, &i, &x)) continue; break; }
        if (!rd_varint(b, len, &i, &l) || i + l > len) break;
        if (t >> 3 == 1) {
            size_t j = i, e = i + (size_t)l;
            while (j < e) {
                unsigned long long t2, v;
                if (!rd_varint(b, e, &j, &t2)) break;
                if ((t2 & 7) == 0 && rd_varint(b, e, &j, &v)) { if (t2 >> 3 == 1) rej = (long long)v; }
                else if ((t2 & 7) == 2 && rd_varint(b, e, &j, &v) && j + v <= e) { if (t2 >> 3 == 2 && msg) snprintf(msg, cap, "%.*s", (int)v, (const char *)b + j); j += (size_t)v; }
                else break;
            }
        }
        i += (size_t)l;
    }
    return rej;
}

int trace_export_verdict(int status)
{
    if (status >= 200 && status < 300) return TXV_SENT;
    if (status == 401 || status == 403) return TXV_KEYS;
    if (status == 0 || status == 408 || status == 429 || status == 502 || status == 503 || status == 504) return TXV_RETRY;   /* as OTLP says */
    return TXV_SKIP;
}

unsigned trace_export_backoff_ms(int attempt)
{
    unsigned long long ms = 2000;
    for (int i = 1; i < attempt && ms < 300000; i++) ms *= 2;
    return (unsigned)(ms > 300000 ? 300000 : ms);
}

/* ---- the cursor, and sending ---- */

static void cursor_path(const char *dir, char *out, size_t cap) { snprintf(out, cap, "%s/export_cursor.json", dir); }

int trace_cursor_load(const char *dir, TraceCursor *c)
{
    char p[1200];
    cursor_path(dir, p, sizeof p);
    memset(c, 0, sizeof *c);
    char *s = pl_read_file(p, NULL);
    cJSON *o = s ? cJSON_Parse(s) : NULL;
    free(s);
    if (!o) return 0;
    cpy(c->file, sizeof c->file, js(o, "file"));
    const cJSON *off = cJSON_GetObjectItemCaseSensitive(o, "offset");
    c->offset = cJSON_IsNumber(off) ? (long long)off->valuedouble : 0;
    cJSON_Delete(o);
    return c->file[0] != 0;
}

int trace_cursor_save(const char *dir, const TraceCursor *c)
{
    char p[1200], s[200];
    cursor_path(dir, p, sizeof p);
    int n = snprintf(s, sizeof s, "{\"file\":\"%s\",\"offset\":%lld}\n", c->file, c->offset);
    pl_make_dir(dir);
    return pl_write_file(p, s, (size_t)n);
}

static int is_day_file(const char *n) { return strlen(n) == 16 && isdigit((unsigned char)n[0]) && n[4] == '-' && n[7] == '-' && !strcmp(n + 10, ".jsonl"); }
static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static int day_files(const char *dir, char ***out)   /* the day files, oldest first */
{
    char **names = NULL;
    int n = pl_list_dir(dir, 0, &names), k = 0;
    for (int i = 0; i < n; i++) { if (is_day_file(names[i])) names[k++] = names[i]; else free(names[i]); }
    if (k > 1) qsort(names, (size_t)k, sizeof *names, cmp_str);
    *out = names;
    return k;
}
static void free_names(char **names, int n) { for (int i = 0; i < n; i++) free(names[i]); free(names); }

void trace_cursor_to_end(const char *dir)
{
    char **names, p[1200];
    int n = day_files(dir, &names);
    TraceCursor c;
    memset(&c, 0, sizeof c);
    if (n) {
        long long size = 0;
        size_t got;
        snprintf(p, sizeof p, "%s/%s", dir, names[n - 1]);
        free(pl_read_file_at(p, 0, 0, &got, &size));
        cpy(c.file, sizeof c.file, names[n - 1]);
        c.offset = size > 0 ? size : 0;
    } else {
        char rel[64];
        trace_day_file(pl_wall_ms(), rel, sizeof rel);
        cpy(c.file, sizeof c.file, rel + 7);
    }
    trace_cursor_save(dir, &c);
    free_names(names, n);
}

static const char *line_project(const char *line, char *buf, size_t cap)   /* the turn's c3code.project */
{
    buf[0] = 0;
    const char *k = strstr(line, "\"key\":\"c3code.project\"");
    if (!k) return buf;
    const char *v = strstr(k, "\"stringValue\":\"");
    if (!v) return buf;
    v += 15;
    size_t n = 0;
    while (*v && *v != '"' && n + 1 < cap) {
        if (*v == '\\' && v[1]) { v++; buf[n++] = *v == '/' ? '/' : *v == '\\' ? '\\' : *v; v++; continue; }
        buf[n++] = *v++;
    }
    buf[n] = 0;
    return buf;
}

static void say_dest(const TraceDest *d, char *out, size_t cap) { trace_dest_describe(d, out, cap); }

int trace_export_step(const char *dir, const TraceExportCfg *cfg, TraceUnsealFn unseal, void *ctx, TraceExportState *st, unsigned long long now_ms, size_t max_bytes)
{
    if (now_ms < st->next_ms) return 0;
    TraceCursor c;
    if (!trace_cursor_load(dir, &c)) { trace_cursor_to_end(dir); return 0; }
    char **names;
    int nf = day_files(dir, &names), fi = 0, result = 0;
    while (fi < nf && strcmp(names[fi], c.file) < 0) fi++;   /* (a day file gone: the next one) */
    if (fi < nf && strcmp(names[fi], c.file)) { cpy(c.file, sizeof c.file, names[fi]); c.offset = 0; }
    for (; fi < nf; fi++) {
        char p[1200];
        snprintf(p, sizeof p, "%s/%s", dir, names[fi]);
        size_t got = 0;
        long long size = 0;
        char *chunk = pl_read_file_at(p, c.offset, max_bytes + (4u << 20), &got, &size);   /* (room for a long line) */
        char *last_nl = chunk && got ? memchr(chunk, '\n', got) : NULL;
        if (!last_nl) {   /* nothing whole here: the next day's file, once this one is read to its end */
            free(chunk);
            if (fi + 1 < nf && c.offset >= size) { cpy(c.file, sizeof c.file, names[fi + 1]); c.offset = 0; trace_cursor_save(dir, &c); continue; }
            st->pending = 0;
            break;
        }
        /* the lines: off ones are passed over; a batch is the turns in a row for one destination */
        const TraceDest *dest = NULL;
        TxBuf body = { 0 };
        int nb = 0, waiting = 0;
        size_t used = 0, i = 0;
        char proj[700];
        while (i < got) {
            char *nl = memchr(chunk + i, '\n', got - i);
            if (!nl) break;
            *nl = 0;
            const char *line = chunk + i;
            size_t next = (size_t)(nl - chunk) + 1;
            if (!*line) { if (!dest) used = next; i = next; continue; }
            const TraceDest *d = trace_dest_for(cfg, line_project(line, proj, sizeof proj));
            if (d->kind == TX_OFF) { if (!dest) used = next; else waiting++; i = next; if (dest) break; continue; }
            if (dest && (d != dest || body.n >= max_bytes)) { waiting++; break; }
            if (!dest) dest = d;
            if (!trace_otlp_proto(line, d->kind, &body)) { st->skipped++; }   /* not a span c3code wrote: passed over */
            else nb++;
            used = next;
            i = next;
        }
        for (size_t j = i; j < got; j++) if (chunk[j] == '\n') waiting++;
        st->pending = nb + waiting;
        free(chunk);
        if (!dest || !nb) {   /* only lines that go nowhere: passed */
            txbuf_free(&body);
            c.offset += (long long)used;
            trace_cursor_save(dir, &c);
            result = used > 0;
            if (result) break;
            continue;
        }
        char url[800], headers[4000], why[300], where[500];
        say_dest(dest, where, sizeof where);
        char *secret = dest->sealed[0] && unseal ? unseal(ctx, dest->sealed) : NULL;
        int ok = trace_dest_request(dest, secret, url, sizeof url, headers, sizeof headers, why, sizeof why);
        if (secret) { memset(secret, 0, strlen(secret)); free(secret); }
        if (!ok) {   /* it can't be sent there as it's set: wait (it may be fixed), say why */
            memset(headers, 0, sizeof headers);
            txbuf_free(&body);
            st->attempt++;
            st->next_ms = now_ms + 300000;
            st->keys_refused = 1;
            snprintf(st->last, sizeof st->last, "Traces wait for %s: %s.", where, why);
            break;
        }
        int status = 0;
        char err[300] = "";
        size_t rlen = 0;
        char *resp = pl_https_request_bin("POST", url, headers, body.b, body.n, &status, err, sizeof err, &rlen);
        memset(headers, 0, sizeof headers);
        txbuf_free(&body);
        int v = trace_export_verdict(resp ? status : 0);
        char rej[200] = "";
        long long nrej = v == TXV_SENT ? trace_export_rejected(resp, rlen, rej, sizeof rej) : 0;
        free(resp);
        if (v == TXV_SENT || v == TXV_SKIP) {
            c.offset += (long long)used;
            trace_cursor_save(dir, &c);
            st->attempt = 0;
            st->next_ms = 0;
            st->keys_refused = 0;
            st->pending = waiting;
            if (v == TXV_SENT) {
                st->sent += nb;
                if (nrej > 0) snprintf(st->last, sizeof st->last, "Sent %d turn%s to %s; it rejected %lld span%s%s%s.", nb, nb == 1 ? "" : "s", where, nrej, nrej == 1 ? "" : "s", rej[0] ? ": " : "", rej);
                else snprintf(st->last, sizeof st->last, "Sent %d turn%s to %s.", nb, nb == 1 ? "" : "s", where);
            } else {
                st->skipped += nb;
                snprintf(st->last, sizeof st->last, "%s won't take %d turn%s (HTTP %d), so they were skipped.", where, nb, nb == 1 ? "" : "s", status);
            }
            result = 1;
        } else {
            st->attempt++;
            st->keys_refused = v == TXV_KEYS;
            st->next_ms = now_ms + (v == TXV_KEYS ? 300000 : trace_export_backoff_ms(st->attempt));
            if (v == TXV_KEYS) snprintf(st->last, sizeof st->last, "%s refused the keys (HTTP %d): the traces wait until they're right.", where, status);
            else if (!status) snprintf(st->last, sizeof st->last, "Couldn't reach %s (%s): the traces wait, and it tries again in %u s.", where, err[0] ? err : "no answer", (unsigned)((st->next_ms - now_ms) / 1000));
            else snprintf(st->last, sizeof st->last, "%s is busy or down (HTTP %d): the traces wait, and it tries again in %u s.", where, status, (unsigned)((st->next_ms - now_ms) / 1000));
        }
        break;
    }
    free_names(names, nf);
    return result;
}

int trace_export_test(const TraceDest *d, const char *secret, const char *version, const char *host, char *msg, size_t cap)
{
    char url[800], headers[4000], why[300], where[500];
    say_dest(d, where, sizeof where);
    if (!trace_dest_request(d, secret, url, sizeof url, headers, sizeof headers, why, sizeof why)) { snprintf(msg, cap, "Not sent: %s.", why); return 0; }
    TraceTurn *t = calloc(1, sizeof *t);
    unsigned char rnd[24], r8[8];
    pl_random(rnd, sizeof rnd);
    pl_random(r8, sizeof r8);
    unsigned long long now = pl_wall_ms();
    trace_begin(t, 0, "c3code", "", "", "c3code-test", "test", "", NULL, now - 1200, rnd);
    trace_tool_start(t, "test-1", "test", "other", NULL, now - 800, r8);
    trace_tool_end(t, "test-1", 0, NULL, now - 300);
    trace_end(t, 0, NULL, 0, now);
    char *j = trace_otlp(t, version, host);
    char tid[33];
    cpy(tid, sizeof tid, t->trace_id);
    trace_free(t);
    free(t);
    TxBuf body = { 0 };
    trace_otlp_proto(j, d->kind, &body);
    free(j);
    int status = 0;
    char err[300] = "";
    size_t rlen = 0;
    char *resp = pl_https_request_bin("POST", url, headers, body.b, body.n, &status, err, sizeof err, &rlen);
    memset(headers, 0, sizeof headers);
    txbuf_free(&body);
    int v = trace_export_verdict(resp ? status : 0), ok = 0;
    char rej[200] = "";
    long long nrej = v == TXV_SENT ? trace_export_rejected(resp, rlen, rej, sizeof rej) : 0;
    if (!resp) snprintf(msg, cap, "It didn't arrive: couldn't reach %s (%s).", where, err[0] ? err : "no answer");
    else if (v == TXV_SENT && nrej > 0) snprintf(msg, cap, "It reached %s, but it rejected the test trace%s%s.", where, rej[0] ? ": " : "", rej);
    else if (v == TXV_SENT) { ok = 1; snprintf(msg, cap, "It arrived: %s took the test trace (HTTP %d). Look for \"invoke_agent c3code\", trace %s.", where, status, tid); }
    else if (v == TXV_KEYS) snprintf(msg, cap, "It didn't arrive: %s refused the keys (HTTP %d).%s", where, status, d->kind == TX_LANGFUSE ? " Check the public and the secret key, and the region." : d->kind == TX_LANGSMITH ? " Check the API key and the region." : "");
    else if (status == 404) snprintf(msg, cap, "It didn't arrive: %s answered HTTP 404 at %s: is the address right?", where, url);
    else snprintf(msg, cap, "It didn't arrive: %s answered HTTP %d.", where, status);
    free(resp);
    return ok;
}
