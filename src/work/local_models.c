/* c3code work: local and private models (see local_models.h). */
#include "work/local_models.h"
#include "platform/platform.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *k_kinds[] = { "ollama", "lmstudio", "openai" };
static const char *k_kind_names[] = { "Ollama", "LM Studio", "OpenAI-compatible" };
const char *local_kind_name(int k) { return k >= 0 && k <= LE_OPENAI ? k_kind_names[k] : "?"; }
int local_kind_parse(const char *s) { for (int i = 0; s && i <= LE_OPENAI; i++) if (!strcasecmp(s, k_kinds[i])) return i; return -1; }

static void cpy(char *d, size_t cap, const char *s) { snprintf(d, cap, "%s", s ? s : ""); }

void local_defaults(LocalEndpoints *L)
{
    memset(L, 0, sizeof *L);
    LocalEndpoint *e = &L->e[L->n++];
    cpy(e->name, sizeof e->name, "ollama");
    e->kind = LE_OLLAMA;
    cpy(e->url, sizeof e->url, "http://localhost:11434");
    e = &L->e[L->n++];
    cpy(e->name, sizeof e->name, "lmstudio");
    e->kind = LE_LMSTUDIO;
    cpy(e->url, sizeof e->url, "http://localhost:1234");
}

const LocalEndpoint *local_find(const LocalEndpoints *L, const char *name)
{
    for (int i = 0; name && i < L->n; i++) if (!strcasecmp(L->e[i].name, name)) return &L->e[i];
    return NULL;
}

static int name_ok(const char *n)
{
    if (!n[0]) return 0;
    for (const char *p = n; *p; p++) if (!isalnum((unsigned char)*p) && *p != '-' && *p != '_' && *p != '.') return 0;
    return 1;
}

int local_add(LocalEndpoints *L, const LocalEndpoint *e, char *err, size_t cap)
{
    if (!name_ok(e->name)) { snprintf(err, cap, "An endpoint's name is letters, digits, - _ or . (\"%.39s\" isn't)", e->name); return 0; }
    char host[200];
    int port, https;
    if (!local_url_host(e->url, host, sizeof host, &port, &https)) { snprintf(err, cap, "\"%.200s\" isn't a URL (http://host:port)", e->url); return 0; }
    LocalEndpoint *to = (LocalEndpoint *)local_find(L, e->name);
    if (!to) { if (L->n >= LOCAL_ENDPOINTS) { snprintf(err, cap, "There are %d endpoints already.", LOCAL_ENDPOINTS); return 0; } to = &L->e[L->n++]; }
    *to = *e;
    size_t u = strlen(to->url);   /* its base: no trailing slash, no /v1 */
    while (u && to->url[u - 1] == '/') to->url[--u] = 0;
    if (u >= 3 && !strcmp(to->url + u - 3, "/v1")) to->url[u - 3] = 0;
    return 1;
}

static int parse_into(LocalEndpoints *L, const char *json, char *err, size_t cap);
int local_parse(LocalEndpoints *L, const char *json, char *err, size_t cap)   /* all or nothing: refused, L stays as it was */
{
    LocalEndpoints *t = malloc(sizeof *t);
    int ok = parse_into(t, json, err, cap);
    if (ok) *L = *t;
    free(t);
    return ok;
}

static int parse_into(LocalEndpoints *L, const char *json, char *err, size_t cap)
{
    local_defaults(L);
    if (!json || !*json) return 1;
    cJSON *a = cJSON_Parse(json), *x;
    if (!cJSON_IsArray(a)) { snprintf(err, cap, "the local endpoints aren't a JSON list"); cJSON_Delete(a); return 0; }
    int ok = 1;
    cJSON_ArrayForEach(x, a) {
        LocalEndpoint e;
        memset(&e, 0, sizeof e);
        cpy(e.name, sizeof e.name, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "name")));
        e.kind = local_kind_parse(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "kind")));
        if (e.kind < 0) e.kind = LE_OPENAI;
        cpy(e.url, sizeof e.url, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "url")));
        cpy(e.key, sizeof e.key, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "key")));
        e.anthropic = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(x, "anthropic"));
        if (!local_add(L, &e, err, cap)) { ok = 0; break; }
    }
    cJSON_Delete(a);
    return ok;
}

cJSON *local_to_json(const LocalEndpoints *L)
{
    LocalEndpoints d;
    local_defaults(&d);
    cJSON *a = cJSON_CreateArray();
    for (int i = 0; i < L->n; i++) {
        const LocalEndpoint *e = &L->e[i], *df = local_find(&d, e->name);
        if (df && df->kind == e->kind && !strcmp(df->url, e->url) && !e->key[0] && !e->anthropic) continue;   /* a default, as it was */
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "name", e->name);
        cJSON_AddStringToObject(o, "kind", k_kinds[e->kind]);
        cJSON_AddStringToObject(o, "url", e->url);
        if (e->key[0]) cJSON_AddStringToObject(o, "key", e->key);
        if (e->anthropic) cJSON_AddBoolToObject(o, "anthropic", 1);
        cJSON_AddItemToArray(a, o);
    }
    return a;
}

const char *local_models_path(int kind) { return kind == LE_OLLAMA ? "/api/tags" : "/v1/models"; }

int local_models_parse(int kind, const char *json, char (*names)[96], int max)
{
    cJSON *o = json ? cJSON_Parse(json) : NULL, *x;
    int n = 0;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, kind == LE_OLLAMA ? "models" : "data")) {
        const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, kind == LE_OLLAMA ? "name" : "id"));
        if (v && *v && n < max) snprintf(names[n++], 96, "%.95s", v);
    }
    cJSON_Delete(o);
    return n;
}

int local_url_host(const char *url, char *host, size_t cap, int *port, int *https)
{
    const char *p = url;
    *https = 0;
    if (!strncasecmp(p, "http://", 7)) p += 7;
    else if (!strncasecmp(p, "https://", 8)) { p += 8; *https = 1; }
    else return 0;
    const char *end = p;
    if (*p == '[') { end = strchr(p, ']'); if (!end) return 0; snprintf(host, cap, "%.*s", (int)(end - p - 1), p + 1); end++; }
    else { while (*end && *end != ':' && *end != '/') end++; snprintf(host, cap, "%.*s", (int)(end - p), p); }
    if (!host[0]) return 0;
    *port = *https ? 443 : 80;
    if (*end == ':') { *port = atoi(end + 1); if (*port <= 0 || *port > 65535) return 0; }
    return 1;
}

int local_host_private(const char *url, const char *allow)
{
    char h[200];
    int port, https;
    if (!local_url_host(url, h, sizeof h, &port, &https)) return 0;
    for (char *q = h; *q; q++) *q = (char)tolower((unsigned char)*q);
    for (const char *a = allow; a && *a;) {   /* the hosts you named */
        while (*a == ',' || *a == ' ') a++;
        const char *e = a;
        while (*e && *e != ',') e++;
        size_t n = (size_t)(e - a);
        while (n && a[n - 1] == ' ') n--;
        if (n && n == strlen(h) && !strncasecmp(a, h, n)) return 1;
        a = e;
    }
    if (!strcmp(h, "localhost") || !strcmp(h, "::1") || !strncmp(h, "127.", 4) || !strcmp(h, "0.0.0.0")) return 1;
    int b[4];
    if (sscanf(h, "%d.%d.%d.%d", &b[0], &b[1], &b[2], &b[3]) == 4) {
        if (b[0] == 10 || (b[0] == 172 && b[1] >= 16 && b[1] <= 31) || (b[0] == 192 && b[1] == 168) || (b[0] == 169 && b[1] == 254)) return 1;
        return 0;
    }
    if (strchr(h, ':')) return !strncmp(h, "fc", 2) || !strncmp(h, "fd", 2) || !strncmp(h, "fe80", 4);   /* IPv6: unique local, link-local */
    size_t L = strlen(h);
    static const char *const suf[] = { ".local", ".lan", ".internal", ".home.arpa", ".localhost" };
    for (int i = 0; i < 5; i++) { size_t s = strlen(suf[i]); if (L > s && !strcmp(h + L - s, suf[i])) return 1; }
    return !strchr(h, '.');   /* a bare name: on this network */
}

int local_agent_ok(const char *agent, const LocalEndpoint *e, char *why, size_t cap)
{
    const char *a = agent && *agent ? agent : "claude";
    if (!strcmp(a, "claude")) {
        if (e->kind == LE_OPENAI && !e->anthropic) { snprintf(why, cap, "Claude Code needs an Anthropic-compatible endpoint: %s is OpenAI-compatible only (Ollama, LM Studio and vLLM speak both).", e->name); return 0; }
        return 1;
    }
    if (!strcmp(a, "codex") || !strcmp(a, "qwen") || !strcmp(a, "goose")) return 1;
    if (!strcmp(a, "opencode")) { snprintf(why, cap, "OpenCode chooses its own providers (Ollama and LM Studio among them): set it up there; c3code can't point it at %s.", e->name); return 0; }
    snprintf(why, cap, "%s can't use a local model.", !strcmp(a, "gemini") ? "Gemini CLI" : !strcmp(a, "cursor") ? "Cursor" : !strcmp(a, "copilot") ? "GitHub Copilot" : !strcmp(a, "grok") ? "Grok" : a);
    return 0;
}

static void env(LocalLaunch *o, const char *n, const char *v)
{
    if (o->nenv >= 8) return;
    snprintf(o->name[o->nenv], sizeof o->name[0], "%s", n);
    snprintf(o->value[o->nenv], sizeof o->value[0], "%s", v ? v : "");
    o->nenv++;
}

static void toml_lit(const char *s, char *out, size_t cap)   /* a TOML literal string ('...'): a quote or a newline in it isn't one */
{
    size_t k = 0;
    if (cap < 3) { out[0] = 0; return; }
    out[k++] = '\'';
    for (; *s && k + 2 < cap; s++) if (*s != '\'' && *s != '"' && *s != '\n' && *s != '\r') out[k++] = *s;
    out[k++] = '\'';
    out[k] = 0;
}

int local_launch(const char *agent, const LocalEndpoint *e, const char *model, LocalLaunch *o, char *why, size_t cap)
{
    memset(o, 0, sizeof *o);
    if (!local_agent_ok(agent, e, why, cap)) return 0;
    const char *a = agent && *agent ? agent : "claude", *key = e->key[0] ? e->key : k_kinds[e->kind];
    char v1[340];
    snprintf(v1, sizeof v1, "%s/v1", e->url);
    if (!strcmp(a, "claude")) {   /* its Anthropic-compatible endpoint; nothing else goes out */
        env(o, "ANTHROPIC_BASE_URL", e->url);
        env(o, "ANTHROPIC_AUTH_TOKEN", key);
        env(o, "ANTHROPIC_API_KEY", "");
        env(o, "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC", "1");
        if (model && *model) { env(o, "ANTHROPIC_MODEL", model); env(o, "ANTHROPIC_SMALL_FAST_MODEL", model); }
    } else if (!strcmp(a, "codex")) {   /* a model provider of its own (Codex's -c overrides), its key in an environment variable */
        char nm[100], url[400], md[200];
        toml_lit(e->name, nm, sizeof nm);
        toml_lit(v1, url, sizeof url);
        toml_lit(model && *model ? model : "", md, sizeof md);
        snprintf(o->args, sizeof o->args, "-c \"model_provider='c3local'\" -c \"model_providers.c3local.name=%s\" -c \"model_providers.c3local.base_url=%s\" "
                                          "-c \"model_providers.c3local.wire_api='responses'\" -c \"model_providers.c3local.env_key='C3_LOCAL_API_KEY'\" %s%s%s",
                 nm, url, model && *model ? "-c \"model=" : "", model && *model ? md : "", model && *model ? "\" " : "");
        env(o, "C3_LOCAL_API_KEY", key);
    } else if (!strcmp(a, "qwen")) {   /* its OpenAI-compatible mode */
        env(o, "OPENAI_BASE_URL", v1);
        env(o, "OPENAI_API_KEY", key);
        if (model && *model) env(o, "OPENAI_MODEL", model);
    } else if (!strcmp(a, "goose")) {
        if (e->kind == LE_OLLAMA) { env(o, "GOOSE_PROVIDER", "ollama"); env(o, "OLLAMA_HOST", e->url); }
        else { env(o, "GOOSE_PROVIDER", "openai"); env(o, "OPENAI_HOST", e->url); env(o, "OPENAI_BASE_PATH", "v1/chat/completions"); env(o, "OPENAI_API_KEY", key); }
        if (model && *model) env(o, "GOOSE_MODEL", model);
    }
    return 1;
}

int privacy_parse(const char *json, PrivacyPolicy *p)
{
    memset(p, 0, sizeof *p);
    p->found = 1;
    cJSON *o = json ? cJSON_Parse(json) : NULL, *x;
    if (!cJSON_IsObject(o)) { snprintf(p->error, sizeof p->error, ".c3code/privacy.json isn't valid JSON"); cJSON_Delete(o); return -1; }
    const char *m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "models"));
    if (m && strcmp(m, "local-only") && strcmp(m, "any")) { snprintf(p->error, sizeof p->error, "\"models\" is \"local-only\" or \"any\" (not \"%.60s\")", m); cJSON_Delete(o); return -1; }
    p->local_only = m && !strcmp(m, "local-only");
    const char *u = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "use"));
    if (u && *u) {
        const char *sl = strchr(u, '/');
        if (!sl) snprintf(p->use_ep, sizeof p->use_ep, "%.39s", u);
        else { snprintf(p->use_ep, sizeof p->use_ep, "%.*s", (int)(sl - u < 39 ? sl - u : 39), u); snprintf(p->use_model, sizeof p->use_model, "%.95s", sl + 1); }
    }
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "allow_hosts"))
        if (cJSON_IsString(x)) { size_t L = strlen(p->allow); snprintf(p->allow + L, sizeof p->allow - L, "%s%s", L ? "," : "", x->valuestring); }
    cJSON_Delete(o);
    return 1;
}

int privacy_load(const char *folder, PrivacyPolicy *p)
{
    memset(p, 0, sizeof *p);
    char path[1200], top[1100];
    snprintf(top, sizeof top, "%s", folder ? folder : "");
    for (int up = 0; up < 40 && top[0]; up++) {   /* the project's, at its top (a worktree has its own copy, as the rest) */
        snprintf(path, sizeof path, "%s%c.c3code%cprivacy.json", top, pl_sep(), pl_sep());
        char *s = pl_read_file(path, NULL);
        if (s) { int r = privacy_parse(s, p); free(s); return r; }
        char gp[1200];
        snprintf(gp, sizeof gp, "%s%c.git", top, pl_sep());
        if (pl_exists(gp)) break;   /* the repository's top: no further */
        size_t L = strlen(top);
        while (L && top[L - 1] != '/' && top[L - 1] != '\\') L--;
        if (L <= 1) break;
        top[L - 1] = 0;
    }
    return 0;
}

int privacy_allows(const PrivacyPolicy *p, const char *agent, const LocalEndpoint *e, char *why, size_t cap)
{
    if (!p || !p->found || !p->local_only) return 1;
    if (!e) {
        snprintf(why, cap, "This project's privacy policy (.c3code/privacy.json) keeps it on local models, so %s wasn't started with a cloud model. Pick a local one (Local models...)%s.",
                 agent && *agent ? agent : "the agent", p->use_ep[0] ? "" : ", or name one in the policy (\"use\": \"ollama/<model>\")");
        return 0;
    }
    if (!local_host_private(e->url, p->allow)) {
        snprintf(why, cap, "This project's privacy policy keeps it on local models, and %s (%.200s) isn't on this machine or the private network. Name it in the policy's \"allow_hosts\" if it's yours.", e->name, e->url);
        return 0;
    }
    char w2[300];
    if (!local_agent_ok(agent, e, w2, sizeof w2)) { snprintf(why, cap, "This project's privacy policy keeps it on local models: %s", w2); return 0; }
    return 1;
}
