/* c3code: features/fallback_model.c. Another model when Claude's fails (roadmap 90a): an app-wide setting, chosen in
 * Ctrl+K ("Another model when Claude's fails"): None (the default), or one of Claude Code's models. Each Claude Code
 * session is started with it (--fallback-model, engine/agent_cmd), so a turn whose model is unavailable, not allowed
 * or overloaded goes on with it; what Claude Code says of it is said in the thread (work/agent_say), and the turn's
 * line says the model it ran on (ui/render). */
#include "app/c3.h"
#include "work/agent_say.h"

static void fb_save(cJSON *st) { if (g_claude_fallback[0]) cJSON_AddStringToObject(st, "claude_fallback", g_claude_fallback); }
static void fb_load(const cJSON *st)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(st, "claude_fallback");
    snprintf(g_claude_fallback, sizeof g_claude_fallback, "%s", cJSON_IsString(v) ? v->valuestring : "");
}
SETTINGS_HOOK(k_fallback_settings, fb_save, fb_load)

static void fb_label(const char *value, wchar_t *out, size_t cap)   /* its name in c3code's list of Claude's models, else as it is */
{
    for (int i = 0; i < N_CLAUDE_MODELS; i++)
        if (k_claude_models[i].value[0] && !strcmp(k_claude_models[i].value, value)) { _snwprintf(out, cap - 1, L"%ls", k_claude_models[i].label); out[cap - 1] = 0; return; }
    wchar_t *w = utf8_to_wide(value);
    _snwprintf(out, cap - 1, L"%ls", w ? w : L"");
    out[cap - 1] = 0;
    free(w);
}

static void fb_choose(Thread *t, const char *value)
{
    if (!strcmp(value, g_claude_fallback)) return;
    snprintf(g_claude_fallback, sizeof g_claude_fallback, "%s", value);
    char m[400];
    if (!value[0]) snprintf(m, sizeof m, "No other model when Claude's fails: a turn whose model is unavailable or overloaded stops, as it did. Each Claude Code session takes this when it next starts.");
    else {
        wchar_t w[96];
        fb_label(value, w, 96);
        char *n = wide_to_utf8(w);
        snprintf(m, sizeof m, "When Claude's model fails (unavailable, not allowed, overloaded), a turn goes on with %s. Each Claude Code session takes this when it next starts.", n ? n : value);
        free(n);
    }
    if (t) log_c3(t, "info", m);
    acc_announce_a(m);
    save_index();
    if (t) ev_publish(EV_CHANGED, t->id, NULL, NULL);
    invalidate_chrome();
}

/* A turn that failed because its model did, with no other model set: where to choose one, after Claude Code's words */
static void fb_on_recorded(const Event *e, void *ctx)
{
    (void)ctx;
    const cJSON *j = e->data;
    const char *ty = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "type")), *res = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "result"));
    if (g_claude_fallback[0] || !ty || strcmp(ty, "result") || !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "is_error")) || !res || !fallback_would_help(res)) return;
    Thread *t = thread_by_id(e->thread);
    if (t && t->provider == PROV_CLAUDE) log_c3(t, "info", "Its model failed. \"Another model when Claude's fails\" in Ctrl+K lets a turn go on with another model.");
}
__attribute__((constructor)) static void fb_listen(void) { ev_subscribe(EV_RECORDED, fb_on_recorded, NULL); }

static void run_fallback(Thread *t)
{
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (!g_claude_fallback[0] ? MF_CHECKED : 0), 1, L"None: the turn stops, as it did");
    int map[64], n = 0;
    for (int i = 0; i < N_CLAUDE_MODELS && n < 63; i++) {
        if (!k_claude_models[i].value[0] || !strcmp(k_claude_models[i].value, "default")) continue;   /* (not "the default model": a model) */
        AppendMenuW(m, MF_STRING | (!strcmp(g_claude_fallback, k_claude_models[i].value) ? MF_CHECKED : 0), (UINT_PTR)(n + 2), k_claude_models[i].label);
        map[n++] = i;
    }
    menu_test_dump(m);
    RECT r;
    GetWindowRect(g_input, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_NONOTIFY, r.left, r.top - S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd == 1) fb_choose(t, "");
    else if (cmd >= 2 && cmd - 2 < n) fb_choose(t, k_claude_models[map[cmd - 2]].value);
}
static const wchar_t *fb_sub(Thread *t)
{
    (void)t;
    static wchar_t s[160];
    if (!g_claude_fallback[0]) return L"for a turn whose model is unavailable or overloaded (now: none)";
    wchar_t w[96];
    fb_label(g_claude_fallback, w, 96);
    _snwprintf(s, 159, L"for a turn whose model is unavailable or overloaded (now: %ls)", w);
    s[159] = 0;
    return s;
}
CMD(k_cmd_fallback, 116, L"Another model when Claude's fails\x2026", NULL, NULL, NULL, fb_sub, NULL, run_fallback)
