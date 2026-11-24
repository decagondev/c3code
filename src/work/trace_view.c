/* c3code work: the trace viewer's core (see trace_view.h). */
#include "work/trace_view.h"
#include "platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

static void cpy(char *d, size_t cap, const char *s) { snprintf(d, cap, "%s", s ? s : ""); }
static const char *js(const cJSON *o, const char *k) { const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); return s ? s : ""; }

static const cJSON *attr(const cJSON *span, const char *key)
{
    const cJSON *a;
    cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(span, "attributes")) if (!strcmp(js(a, "key"), key)) return cJSON_GetObjectItemCaseSensitive(a, "value");
    return NULL;
}
static const char *astr(const cJSON *span, const char *key) { return js(attr(span, key), "stringValue"); }
static long long aint(const cJSON *span, const char *key)
{
    const cJSON *v = attr(span, key), *x = v ? cJSON_GetObjectItemCaseSensitive(v, "intValue") : NULL;
    return cJSON_IsString(x) ? strtoll(x->valuestring, NULL, 10) : cJSON_IsNumber(x) ? (long long)x->valuedouble : -1;
}
static unsigned long long ms_of(const cJSON *span, const char *k) { return strtoull(js(span, k), NULL, 10) / 1000000ULL; }

static char *message_text(const char *json)   /* the conventions' messages: their text parts, joined */
{
    cJSON *a = json && *json ? cJSON_Parse(json) : NULL, *m, *p;
    size_t cap = 256, n = 0;
    char *out = NULL;
    cJSON_ArrayForEach(m, a) cJSON_ArrayForEach(p, cJSON_GetObjectItemCaseSensitive(m, "parts")) {
        const char *c = js(p, "content");
        if (!*c) continue;
        size_t L = strlen(c);
        if (!out) out = malloc(cap);
        while (n + L + 2 > cap) cap *= 2;
        out = realloc(out, cap);
        if (n) out[n++] = '\n';
        memcpy(out + n, c, L);
        n += L;
        out[n] = 0;
    }
    cJSON_Delete(a);
    return out;
}

int tv_parse(const char *line, TvTurn *out)
{
    memset(out, 0, sizeof *out);
    cJSON *root = line ? cJSON_Parse(line) : NULL;
    const cJSON *spans = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root, "resourceSpans"), 0), "scopeSpans"), 0), "spans");
    const cJSON *top = NULL, *s;
    cJSON_ArrayForEach(s, spans) if (!*js(s, "parentSpanId") && !strcmp(astr(s, "gen_ai.operation.name"), "invoke_agent")) { top = s; break; }
    if (!top) { cJSON_Delete(root); return 0; }
    cpy(out->trace_id, sizeof out->trace_id, js(top, "traceId"));
    cpy(out->agent, sizeof out->agent, astr(top, "gen_ai.agent.name"));
    cpy(out->provider, sizeof out->provider, astr(top, "gen_ai.provider.name"));
    cpy(out->model, sizeof out->model, *astr(top, "gen_ai.response.model") ? astr(top, "gen_ai.response.model") : astr(top, "gen_ai.request.model"));
    cpy(out->project, sizeof out->project, astr(top, "c3code.project"));
    cpy(out->thread, sizeof out->thread, astr(top, "c3code.thread.id"));
    cpy(out->conversation, sizeof out->conversation, astr(top, "gen_ai.conversation.id"));
    out->start_ms = ms_of(top, "startTimeUnixNano");
    unsigned long long end = ms_of(top, "endTimeUnixNano");
    out->dur_ms = end > out->start_ms ? (long long)(end - out->start_ms) : 0;
    out->in_tokens = aint(top, "gen_ai.usage.input_tokens");
    out->out_tokens = aint(top, "gen_ai.usage.output_tokens");
    out->cache_tokens = aint(top, "gen_ai.usage.cache_read.input_tokens");
    out->total_tokens = aint(top, "c3code.usage.total_tokens");
    const cJSON *c = attr(top, "c3code.cost.usd"), *d = c ? cJSON_GetObjectItemCaseSensitive(c, "doubleValue") : NULL;
    out->cost = cJSON_IsNumber(d) ? d->valuedouble : 0;
    const cJSON *st = cJSON_GetObjectItemCaseSensitive(top, "status");
    out->failed = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(st, "code")) == 2;
    if (out->failed) cpy(out->error, sizeof out->error, *js(st, "message") ? js(st, "message") : astr(top, "error.type"));
    out->input = message_text(astr(top, "gen_ai.input.messages"));
    out->output = message_text(astr(top, "gen_ai.output.messages"));
    time_t secs = (time_t)(out->start_ms / 1000);
    struct tm tmv, *tm = gmtime(&secs);
    if (tm) { tmv = *tm; strftime(out->day, sizeof out->day, "%Y-%m-%d", &tmv); }
    int n = 0;
    cJSON_ArrayForEach(s, spans) if (s != top) n++;
    out->steps = n ? calloc((size_t)n, sizeof *out->steps) : NULL;
    cJSON_ArrayForEach(s, spans) {
        if (s == top) continue;
        TvStep *x = &out->steps[out->nsteps++];
        cpy(x->name, sizeof x->name, *astr(s, "gen_ai.tool.name") ? astr(s, "gen_ai.tool.name") : js(s, "name"));
        cpy(x->kind, sizeof x->kind, astr(s, "c3code.tool.kind"));
        unsigned long long a = ms_of(s, "startTimeUnixNano"), b = ms_of(s, "endTimeUnixNano");
        x->start_ms = a > out->start_ms ? (long long)(a - out->start_ms) : 0;
        x->dur_ms = b > a ? (long long)(b - a) : 0;
        x->failed = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(s, "status"), "code")) == 2;
        out->failed_steps += x->failed;
    }
    cJSON_Delete(root);
    return 1;
}

void tv_turn_free(TvTurn *t) { free(t->steps); free(t->input); free(t->output); t->steps = NULL; t->input = t->output = NULL; }

static int under(const char *folder, const char *project)   /* project is folder, or inside it (either slash, any case) */
{
    size_t n = strlen(folder);
    while (n && (folder[n - 1] == '/' || folder[n - 1] == '\\')) n--;
    if (!n || strlen(project) < n) return 0;
    for (size_t i = 0; i < n; i++) {
        char x = folder[i] == '\\' ? '/' : (char)tolower((unsigned char)folder[i]), y = project[i] == '\\' ? '/' : (char)tolower((unsigned char)project[i]);
        if (x != y) return 0;
    }
    return project[n] == 0 || project[n] == '/' || project[n] == '\\';
}

int tv_match(const TvTurn *t, const TvFilter *f)
{
    if (!f) return 1;
    if (f->agent[0] && strcmp(f->agent, t->agent)) return 0;
    if (f->project[0] && !under(f->project, t->project)) return 0;
    if (f->day[0] && strcmp(f->day, t->day)) return 0;
    if (f->failed_only && !t->failed && !t->failed_steps) return 0;
    return 1;
}

static int is_day_file(const char *n) { return strlen(n) == 16 && isdigit((unsigned char)n[0]) && n[4] == '-' && n[7] == '-' && !strcmp(n + 10, ".jsonl"); }
static int cmp_desc(const void *a, const void *b) { return strcmp(*(char *const *)b, *(char *const *)a); }

int tv_days(const char *dir, char (*days)[11], int max)
{
    char **names = NULL;
    int n = pl_list_dir(dir, 0, &names), k = 0;
    for (int i = 0; i < n; i++) { if (is_day_file(names[i])) names[k++] = names[i]; else free(names[i]); }
    if (k > 1) qsort(names, (size_t)k, sizeof *names, cmp_desc);
    int out = 0;
    for (int i = 0; i < k; i++) { if (out < max) { snprintf(days[out], 11, "%.10s", names[i]); out++; } free(names[i]); }
    free(names);
    return out;
}

static void push(TvList *l, TvTurn *t)
{
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 64; l->t = realloc(l->t, sizeof *l->t * (size_t)l->cap); }
    l->t[l->n++] = *t;
}

static int by_start_desc(const void *a, const void *b)
{
    unsigned long long x = ((const TvTurn *)a)->start_ms, y = ((const TvTurn *)b)->start_ms;
    return x < y ? 1 : x > y ? -1 : 0;
}

int tv_load(const char *dir, const TvFilter *f, int max, TvList *out)
{
    memset(out, 0, sizeof *out);
    char days[400][11];
    int nd = tv_days(dir, days, 400);
    for (int d = 0; d < nd && !out->more; d++) {
        if (f && f->day[0] && strcmp(f->day, days[d])) continue;   /* (a day's turns are in its file: the others aren't read) */
        char p[1200];
        snprintf(p, sizeof p, "%.1150s/%.10s.jsonl", dir, days[d]);
        size_t len = 0;
        char *all = pl_read_file(p, &len);
        if (!all) continue;
        for (size_t e = len; e > 0 && !out->more; ) {   /* newest (the end) first */
            size_t b = e;
            while (b > 0 && all[b - 1] != '\n') b--;
            if (e > b) {
                char save = all[e];
                all[e] = 0;
                TvTurn t;
                if (tv_parse(all + b, &t)) {
                    if (tv_match(&t, f) && out->n < max) push(out, &t);
                    else { if (tv_match(&t, f)) out->more = 1; tv_turn_free(&t); }
                }
                all[e] = save;
            }
            e = b ? b - 1 : 0;
        }
        free(all);
    }
    if (out->n > 1) qsort(out->t, (size_t)out->n, sizeof *out->t, by_start_desc);   /* (recorded as they ended; shown by when they started) */
    return out->n;
}

void tv_list_free(TvList *l)
{
    for (int i = 0; i < l->n; i++) tv_turn_free(&l->t[i]);
    free(l->t);
    memset(l, 0, sizeof *l);
}

void tv_totals(const TvList *l, TvTotals *o)
{
    memset(o, 0, sizeof *o);
    for (int i = 0; i < l->n; i++) {
        const TvTurn *t = &l->t[i];
        o->turns++;
        o->failed += t->failed;
        o->steps += t->nsteps;
        o->failed_steps += t->failed_steps;
        o->dur_ms += t->dur_ms;
        if (t->in_tokens > 0) o->in_tokens += t->in_tokens;
        if (t->out_tokens > 0) o->out_tokens += t->out_tokens;
        o->cost += t->cost;
    }
}

int tv_agents(const TvList *l, char (*out)[32], int max)
{
    int n = 0;
    for (int i = 0; i < l->n; i++) {
        int k = 0;
        while (k < n && strcmp(out[k], l->t[i].agent)) k++;
        if (k == n && n < max) cpy(out[n++], 32, l->t[i].agent);
    }
    return n;
}

int tv_projects(const TvList *l, char (*out)[400], int max)
{
    int n = 0;
    for (int i = 0; i < l->n; i++) {
        if (!l->t[i].project[0]) continue;
        int k = 0;
        while (k < n && strcmp(out[k], l->t[i].project)) k++;
        if (k == n && n < max) cpy(out[n++], 400, l->t[i].project);
    }
    return n;
}

void tv_dur(long long ms, char *out, size_t cap)
{
    if (ms < 0) ms = 0;
    if (ms < 1000) snprintf(out, cap, "%lld ms", ms);
    else if (ms < 60000) snprintf(out, cap, "%.1f s", ms / 1000.0);
    else if (ms < 3600000) snprintf(out, cap, "%lld min %lld s", ms / 60000, ms % 60000 / 1000);
    else snprintf(out, cap, "%lld h %lld min", ms / 3600000, ms % 3600000 / 60000);
}

void tv_tokens(long long n, char *out, size_t cap)
{
    if (n < 0) snprintf(out, cap, "-");
    else if (n < 1000) snprintf(out, cap, "%lld", n);
    else if (n < 1000000) snprintf(out, cap, "%.1fk", n / 1000.0);
    else snprintf(out, cap, "%.1fM", n / 1000000.0);
}

static const char *base_of(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, '\\'); const char *c = a > b ? a : b; return c ? c + 1 : p; }

void tv_line(const TvTurn *t, char *out, size_t cap)
{
    char d[32], in[16], ou[16], tot[16], when[16] = "";
    time_t secs = (time_t)(t->start_ms / 1000);
    struct tm tmv, *tm = localtime(&secs);
    if (tm) { tmv = *tm; strftime(when, sizeof when, "%H:%M", &tmv); }
    tv_dur(t->dur_ms, d, sizeof d);
    tv_tokens(t->in_tokens, in, sizeof in);
    tv_tokens(t->out_tokens, ou, sizeof ou);
    tv_tokens(t->total_tokens, tot, sizeof tot);
    size_t L = (size_t)snprintf(out, cap, "%s  %s  %s  %s", when, t->agent, t->project[0] ? base_of(t->project) : "-", d);
    if (L < cap && (t->in_tokens >= 0 || t->out_tokens >= 0)) L += (size_t)snprintf(out + L, cap - L, "  %s in / %s out", in, ou);
    else if (L < cap && t->total_tokens >= 0) L += (size_t)snprintf(out + L, cap - L, "  %s tokens", tot);
    if (L < cap && t->cost > 0) L += (size_t)snprintf(out + L, cap - L, "  $%.4f", t->cost);
    if (L < cap) L += (size_t)snprintf(out + L, cap - L, "  %d step%s", t->nsteps, t->nsteps == 1 ? "" : "s");
    if (L < cap && t->failed) L += (size_t)snprintf(out + L, cap - L, "  failed: %s", t->error[0] ? t->error : "error");
    else if (L < cap && t->failed_steps) snprintf(out + L, cap - L, "  %d step%s failed", t->failed_steps, t->failed_steps == 1 ? "" : "s");
}

static void bar(char *o, size_t *k, size_t cap, int width, long long total, long long start, long long dur)   /* "   ████     " */
{
    int a = total > 0 ? (int)(start * width / total) : 0, b = total > 0 ? (int)((start + dur) * width / total) : width;
    if (a >= width) a = width - 1;
    if (b <= a) b = a + 1;
    if (b > width) b = width;
    for (int x = 0; x < width && *k + 4 < cap; x++) {
        if (x >= a && x < b) { memcpy(o + *k, "\xE2\x96\x88", 3); *k += 3; }
        else o[(*k)++] = ' ';
    }
}

char *tv_timeline(const TvTurn *t, int width)
{
    if (width < 10) width = 10;
    size_t cap = (size_t)(t->nsteps + 6) * (size_t)(width * 3 + 200) + 1024, k = 0;
    char *o = malloc(cap), line[600], d[32], s0[32];
    tv_line(t, line, sizeof line);
    k += (size_t)snprintf(o + k, cap - k, "%s\n", line);
    if (t->model[0] && k < cap) k += (size_t)snprintf(o + k, cap - k, "%s%s%s\n", t->model, t->project[0] ? "  \xC2\xB7  " : "", t->project);
    tv_dur(t->dur_ms, d, sizeof d);
    k += (size_t)snprintf(o + k, cap - k, "%8s  ", "0 ms");
    bar(o, &k, cap, width, t->dur_ms, 0, t->dur_ms);
    k += (size_t)snprintf(o + k, cap - k, "  turn  %s%s\n", d, t->failed ? "  (failed)" : "");
    for (int i = 0; i < t->nsteps && k + (size_t)width * 3 + 200 < cap; i++) {
        const TvStep *x = &t->steps[i];
        tv_dur(x->start_ms, s0, sizeof s0);
        tv_dur(x->dur_ms, d, sizeof d);
        k += (size_t)snprintf(o + k, cap - k, "%8s  ", s0);
        bar(o, &k, cap, width, t->dur_ms, x->start_ms, x->dur_ms);
        k += (size_t)snprintf(o + k, cap - k, "  %s  %s%s\n", x->name, d, x->failed ? "  (failed)" : "");
    }
    o[k] = 0;
    return o;
}

cJSON *tv_to_json(const TvList *l, int steps)
{
    cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "turns");
    for (int i = 0; i < l->n; i++) {
        const TvTurn *t = &l->t[i];
        cJSON *x = cJSON_CreateObject();
        cJSON_AddStringToObject(x, "trace_id", t->trace_id);
        cJSON_AddStringToObject(x, "agent", t->agent);
        cJSON_AddStringToObject(x, "model", t->model);
        cJSON_AddStringToObject(x, "project", t->project);
        cJSON_AddStringToObject(x, "thread", t->thread);
        cJSON_AddStringToObject(x, "day", t->day);
        cJSON_AddNumberToObject(x, "start_ms", (double)t->start_ms);
        cJSON_AddNumberToObject(x, "dur_ms", (double)t->dur_ms);
        if (t->in_tokens >= 0) cJSON_AddNumberToObject(x, "in_tokens", (double)t->in_tokens);
        if (t->out_tokens >= 0) cJSON_AddNumberToObject(x, "out_tokens", (double)t->out_tokens);
        if (t->total_tokens >= 0) cJSON_AddNumberToObject(x, "total_tokens", (double)t->total_tokens);
        cJSON_AddNumberToObject(x, "cost", t->cost);
        cJSON_AddBoolToObject(x, "failed", t->failed);
        if (t->failed) cJSON_AddStringToObject(x, "error", t->error);
        cJSON_AddNumberToObject(x, "nsteps", t->nsteps);
        cJSON_AddNumberToObject(x, "failed_steps", t->failed_steps);
        if (steps) {
            cJSON *sa = cJSON_AddArrayToObject(x, "steps");
            for (int j = 0; j < t->nsteps; j++) {
                cJSON *s = cJSON_CreateObject();
                cJSON_AddStringToObject(s, "name", t->steps[j].name);
                cJSON_AddStringToObject(s, "kind", t->steps[j].kind);
                cJSON_AddNumberToObject(s, "start_ms", (double)t->steps[j].start_ms);
                cJSON_AddNumberToObject(s, "dur_ms", (double)t->steps[j].dur_ms);
                cJSON_AddBoolToObject(s, "failed", t->steps[j].failed);
                cJSON_AddItemToArray(sa, s);
            }
            if (t->input) cJSON_AddStringToObject(x, "input", t->input);
            if (t->output) cJSON_AddStringToObject(x, "output", t->output);
        }
        cJSON_AddItemToArray(a, x);
    }
    TvTotals tt;
    tv_totals(l, &tt);
    cJSON *t = cJSON_AddObjectToObject(o, "totals");
    cJSON_AddNumberToObject(t, "turns", tt.turns);
    cJSON_AddNumberToObject(t, "failed", tt.failed);
    cJSON_AddNumberToObject(t, "steps", tt.steps);
    cJSON_AddNumberToObject(t, "failed_steps", tt.failed_steps);
    cJSON_AddNumberToObject(t, "dur_ms", (double)tt.dur_ms);
    cJSON_AddNumberToObject(t, "in_tokens", (double)tt.in_tokens);
    cJSON_AddNumberToObject(t, "out_tokens", (double)tt.out_tokens);
    cJSON_AddNumberToObject(t, "cost", tt.cost);
    cJSON_AddBoolToObject(o, "more", l->more);
    return o;
}
