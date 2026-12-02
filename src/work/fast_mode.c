/* c3code work: Fast, chosen for a thread (roadmap 89). See fast_mode.h. */
#include "work/fast_mode.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

int fast_choice_valid(int sel) { return sel == FAST_AGENT || sel == FAST_ON || sel == FAST_OFF; }
const char *fast_claude_settings(int sel) { return sel == FAST_ON ? "\"fastMode\":true" : ""; }
const char *fast_codex_tier(int sel) { return sel == FAST_ON ? "priority" : sel == FAST_OFF ? "default" : NULL; }
int fast_codex_is_fast(const char *tier) { return tier && (!strcmp(tier, "priority") || !strcmp(tier, "fast")); }

static const char *str_of(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }

int fast_from_claude(const char *line, char *state, size_t scap, char *reason, size_t rcap)
{
    if (scap) state[0] = 0;
    if (rcap) reason[0] = 0;
    if (!line || !strstr(line, "fast_mode_state")) return 0;   /* cheap pre-check */
    cJSON *j = cJSON_Parse(line);
    if (!j) return 0;
    const cJSON *o = j, *r = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "response"), "response");
    if (!str_of(o, "fast_mode_state") && r) o = r;   /* the init answer: under response.response */
    const char *s = str_of(o, "fast_mode_state"), *why = str_of(o, "fast_mode_disabled_reason");
    int ok = s != NULL;
    if (ok) { snprintf(state, scap, "%s", s); snprintf(reason, rcap, "%s", why ? why : ""); }
    cJSON_Delete(j);
    return ok;
}

void fast_reason_words(const char *reason, char *out, size_t cap)
{
    static const struct { const char *k, *w; } m[] = {
        { "extra_usage_disabled", "it needs usage credits on your account" },
        { "free", "it needs a paid plan" },
        { "preference", "your organization's settings turn it off" },
        { "model_not_allowed", "this model doesn't have it, or your organization doesn't allow it" },
        { "not_first_party", "it isn't available through this provider" },
        { "disabled_by_env", "it isn't available where Claude Code runs (its provider or region)" },
        { "network_error", "Claude Code couldn't check whether it's available (a network error)" },
        { "pending", "Claude Code is still checking whether it's available" },
        { "sdk_opt_in_required", "it wasn't asked for when the session started" },
        { "unknown", "Claude Code couldn't tell whether it's available" },
    };
    for (size_t i = 0; i < sizeof m / sizeof m[0]; i++)
        if (reason && !strcmp(reason, m[i].k)) { snprintf(out, cap, "%s", m[i].w); return; }
    if (reason && *reason) snprintf(out, cap, "Claude Code says \"%s\"", reason);
    else snprintf(out, cap, "Claude Code didn't say why");
}

void fast_state_words(int codex, int sel, int on, const char *state, const char *reason, const char *words, char *out, size_t cap)
{
    out[0] = 0;
    if (codex) {
        char w[200] = "";
        if (words && *words) snprintf(w, sizeof w, " (%s)", words);
        if (on && sel == FAST_ON) snprintf(out, cap, "Fast is on: Codex runs at its fast tier%s.", w);
        else if (on && sel == FAST_AGENT) snprintf(out, cap, "Codex runs this model at its fast tier by itself%s; Fast can turn it off.", w);
        else if (!on && sel == FAST_ON) snprintf(out, cap, "Fast isn't on: Codex's model has no fast tier, so it runs at standard speed.");
        return;
    }
    if (state && !strcmp(state, "on")) snprintf(out, cap, "Fast is on: Claude Code runs in fast mode.");
    else if (sel != FAST_ON) return;
    else if (state && !strcmp(state, "cooldown")) snprintf(out, cap, "Fast is paused: Claude Code hit a rate limit in fast mode, and goes back to it by itself.");
    else { char w[200]; fast_reason_words(reason, w, sizeof w); snprintf(out, cap, "Fast isn't on: %s. Claude Code runs at standard speed.", w); }
}

void fast_choice_words(int codex, int sel, int running, int busy, const char *words, char *out, size_t cap)
{
    const char *onoff = sel == FAST_ON ? "on" : "off";
    if (codex) {
        if (sel == FAST_ON) snprintf(out, cap, "Fast is on for this thread, from your next message%s%s.", words && *words ? ": " : "", words && *words ? words : "");
        else snprintf(out, cap, "Fast is off for this thread: Codex runs at standard speed from your next message.");
    } else if (running)
        snprintf(out, cap, "Fast is %s for this thread. Claude Code's session resumes %s it %s.", onoff, sel == FAST_ON ? "with" : "without", busy ? "after this turn" : "on your next message");
    else snprintf(out, cap, "Fast is %s for this thread, from your next message.", onoff);
}
