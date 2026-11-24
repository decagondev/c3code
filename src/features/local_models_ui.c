/* c3code: features/local_models_ui.c. Local and private models (roadmap 20a): the endpoints (Ollama and LM Studio on
 * this machine to start with; add yours: any OpenAI-compatible server, on your network or a host you trust), and a
 * thread on one of their models. Where agents start (core/agent_process.c) work/local_models points the agent at it and
 * holds the project's privacy policy (.c3code/privacy.json); here you pick, and the policy is said as you do. */
#include "app/c3.h"

static const char *const k_slug[PROV_COUNT] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };

static void lm_flash(const wchar_t *w) { _snwprintf(g_flash, 119, L"%ls", w); g_flash[119] = 0; g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); }

/* what an endpoint offers: "qwen3-coder:30b, gpt-oss:20b", or why not ("not running") */
static void lm_offers(const LocalEndpoint *e, char *out, size_t cap, char *first, size_t fcap)
{
    char host[200], err[120];
    int port, https, status;
    out[0] = 0;
    if (first) first[0] = 0;
    if (!local_url_host(e->url, host, sizeof host, &port, &https)) { snprintf(out, cap, "not a URL"); return; }
    if (https) { snprintf(out, cap, "https: not asked (type its model's name)"); return; }
    char *body = http_request(host, port, "GET", local_models_path(e->kind), e->key[0] ? e->key : NULL, NULL, &status, err, sizeof err);
    if (!body || status != 200) { snprintf(out, cap, "not running"); free(body); return; }
    char (*names)[96] = calloc(24, 96);
    int n = local_models_parse(e->kind, body, names, 24);
    free(body);
    if (!n) snprintf(out, cap, "no models yet");
    size_t L = 0;
    for (int i = 0; i < n && L + 4 < cap; i++) L += (size_t)snprintf(out + L, cap - L, "%s%s", i ? ", " : "", names[i]);
    if (n && first) snprintf(first, fcap, "%s", names[0]);
    free(names);
}

static BOOL cmd_lm_use_when(Thread *t) { return t && !t->remote_id; }
static void cmd_lm_use_run(Thread *t)
{
    PrivacyPolicy pp;
    int pg = privacy_load(t->folder, &pp);
    char text[2400], first_ep[40] = "", first_model[96] = "";
    size_t L = (size_t)snprintf(text, sizeof text, "Local models%s:\n", pg == 1 && pp.local_only ? " (this project's privacy policy keeps it on them)" : "");
    for (int i = 0; i < g_local.n && L + 200 < sizeof text; i++) {
        char off[700], first[96];
        lm_offers(&g_local.e[i], off, sizeof off, first, sizeof first);
        L += (size_t)snprintf(text + L, sizeof text - L, "- %s (%s): %s\n", g_local.e[i].name, local_kind_name(g_local.e[i].kind), off);
        if (!first_ep[0] && first[0]) { snprintf(first_ep, sizeof first_ep, "%s", g_local.e[i].name); snprintf(first_model, sizeof first_model, "%s", first); }
    }
    if (L && text[L - 1] == '\n') text[--L] = 0;
    log_c3(t, "info", text);   /* what each endpoint offers, in the thread: the question stays short */
    thread_render_all(t);
    char q[300];
    snprintf(q, sizeof q, "endpoint/model (what each offers is in the thread), or nothing for %s's own models", k_prov_names_a[t->provider]);
    wchar_t *wq = utf8_to_wide(q), val[200];
    char cur[200];
    if (t->local_ep[0]) snprintf(cur, sizeof cur, "%s/%s", t->local_ep, t->model_sel);
    else if (first_ep[0]) snprintf(cur, sizeof cur, "%s/%s", first_ep, first_model);
    else cur[0] = 0;
    utf8_to_wbuf(cur, val, 200);
    g_prompt_ok_label = L"Use it";
    BOOL ok = prompt_text(L"Use a local model", wq, val, 200);
    g_prompt_ok_label = NULL;
    free(wq);
    if (!ok) return;
    char *v8 = wide_to_utf8(val), why[600], m[600];
    char *a = v8 ? v8 : (char *)"";
    while (*a == ' ') a++;
    if (!*a) {   /* the agent's own models again */
        if (pg == 1 && pp.local_only) { log_c3(t, "error", "This project's privacy policy (.c3code/privacy.json) keeps it on local models: it stays on its local one."); free(v8); thread_render_all(t); return; }
        t->local_ep[0] = 0;
        t->model_sel[0] = 0;
        snprintf(m, sizeof m, "Back on %s's own models.", k_prov_names_a[t->provider]);
        log_c3(t, "info", m);
    } else {
        char ep[40] = "", model[96] = "";
        const char *sl = strchr(a, '/');
        if (sl) { snprintf(ep, sizeof ep, "%.*s", (int)(sl - a < 39 ? sl - a : 39), a); snprintf(model, sizeof model, "%s", sl + 1); }
        else snprintf(ep, sizeof ep, "%.39s", a);
        const LocalEndpoint *e = local_find(&g_local, ep);
        if (!e) { snprintf(m, sizeof m, "There's no local endpoint called \"%s\" (Local models: add an endpoint...).", ep); log_c3(t, "error", m); free(v8); thread_render_all(t); return; }
        if (!local_agent_ok(k_slug[t->provider], e, why, sizeof why) || !privacy_allows(&pp, k_slug[t->provider], e, why, sizeof why)) { log_c3(t, "error", why); free(v8); thread_render_all(t); return; }
        snprintf(t->local_ep, sizeof t->local_ep, "%s", e->name);
        snprintf(t->model_sel, sizeof t->model_sel, "%s", model);
        snprintf(m, sizeof m, "This thread now uses %s on %s (%s)%s. It takes effect from the next message.", model[0] ? model : "the default model", e->name, e->url,
                 local_host_private(e->url, NULL) ? ": nothing leaves your network" : "");
        log_c3(t, "info", m);
    }
    free(v8);
    agent_kill_sync(t);   /* the next message starts it on the model chosen */
    model_changed(t);
    save_index();
    thread_render_all(t);
}
CMD(k_cmd_lm_use, 84, L"Local models: use one on this thread\x2026", L"Ollama, LM Studio or your own server: Claude, Codex, Qwen Code and Goose can run on them", NULL, NULL, NULL, cmd_lm_use_when, cmd_lm_use_run)

static void cmd_lm_add_run(Thread *t)
{
    (void)t;
    wchar_t val[600] = L"";
    g_prompt_ok_label = L"Add it";
    BOOL ok = prompt_text(L"Add a local model endpoint", L"name, kind (ollama, lmstudio or openai), URL, then its API key if it wants one, and \"anthropic\" if it speaks Anthropic's API too "
                          L"(Claude Code needs that). For example: gpu-box, openai, http://192.168.1.50:8000, , anthropic", val, 600);
    g_prompt_ok_label = NULL;
    if (!ok || !val[0]) return;
    char *v8 = wide_to_utf8(val), *part[5] = { 0 }, err[300];
    int np = 0;
    for (char *q = v8; q && np < 5;) {
        char *c = strchr(q, ',');
        if (c) *c = 0;
        while (*q == ' ') q++;
        size_t n = strlen(q);
        while (n && q[n - 1] == ' ') q[--n] = 0;
        part[np++] = q;
        q = c ? c + 1 : NULL;
    }
    LocalEndpoint e;
    memset(&e, 0, sizeof e);
    snprintf(e.name, sizeof e.name, "%s", part[0] ? part[0] : "");
    e.kind = part[1] ? local_kind_parse(part[1]) : -1;
    if (e.kind < 0) e.kind = LE_OPENAI;
    snprintf(e.url, sizeof e.url, "%s", part[2] ? part[2] : "");
    snprintf(e.key, sizeof e.key, "%s", part[3] ? part[3] : "");
    e.anthropic = part[4] && !_stricmp(part[4], "anthropic");
    if (local_add(&g_local, &e, err, sizeof err)) {
        save_index();
        char m[400];
        snprintf(m, sizeof m, "Local endpoint %s added (%s, %s)%s.", e.name, local_kind_name(e.kind), e.url, local_host_private(e.url, NULL) ? "" : ": it isn't on this machine or the private network, so a local-only project won't use it unless its policy names the host");
        wchar_t *w = utf8_to_wide(m);
        lm_flash(w);
        free(w);
        if (g_cur) { log_c3(g_cur, "info", m); thread_render_all(g_cur); }
    } else { wchar_t *w = utf8_to_wide(err); MessageBoxW(g_hwnd, w, APP_TITLE, MB_ICONWARNING); free(w); }
    free(v8);
}
CMD(k_cmd_lm_add, 85, L"Local models: add an endpoint\x2026", L"any OpenAI-compatible server (vLLM, llama.cpp, LiteLLM...), on your network or a host you trust", NULL, NULL, NULL, NULL, cmd_lm_add_run)

static void cmd_lm_remove_run(Thread *t)
{
    (void)t;
    wchar_t val[60] = L"";
    if (!prompt_text(L"Remove a local model endpoint", L"Its name (Ollama's and LM Studio's come back as they were):", val, 60) || !val[0]) return;
    char *n8 = wide_to_utf8(val);
    for (int i = 0; i < g_local.n; i++)
        if (!_stricmp(g_local.e[i].name, n8)) { memmove(&g_local.e[i], &g_local.e[i + 1], sizeof g_local.e[0] * (size_t)(g_local.n - i - 1)); g_local.n--; break; }
    cJSON *js = local_to_json(&g_local);   /* (and the defaults put back) */
    char *s = cJSON_PrintUnformatted(js), err[200];
    local_parse(&g_local, s, err, sizeof err);
    free(s);
    cJSON_Delete(js);
    save_index();
    free(n8);
    lm_flash(L"Removed.");
}
CMD(k_cmd_lm_remove, 86, L"Local models: remove an endpoint\x2026", NULL, NULL, NULL, NULL, NULL, cmd_lm_remove_run)

/* ---- the endpoints, with the settings ---- */

static void lm_save(cJSON *st) { cJSON_AddItemToObject(st, "local_models", local_to_json(&g_local)); }
static void lm_load(const cJSON *st)
{
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(st, "local_models");
    char *s = a ? cJSON_PrintUnformatted(a) : NULL, err[300];
    if (!local_parse(&g_local, s, err, sizeof err)) local_defaults(&g_local);
    free(s);
}
SETTINGS_HOOK(k_sh_local_models, lm_save, lm_load)

__attribute__((constructor)) static void lm_init(void) { local_defaults(&g_local); }
