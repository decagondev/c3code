/* c3code work: what the agents say while they work that isn't the reply (roadmap 43). See agent_say.h. */
#include "work/agent_say.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

static const char *s_(const cJSON *o, const char *k) { const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(x) && *x->valuestring ? x->valuestring : NULL; }

static void plain_(const char *in, char *out, size_t cap)   /* ANSI escapes out, on one line, cut short */
{
    size_t o = 0;
    for (const char *p = in; p && *p && o + 1 < cap; p++) {
        if (*p == 0x1b) { if (p[1] == '[') { p += 2; while (*p && !(*p >= '@' && *p <= '~')) p++; if (!*p) break; } continue; }
        out[o++] = (*p == '\n' || *p == '\r' || *p == '\t') ? ' ' : *p;
    }
    while (o && out[o - 1] == ' ') o--;
    out[o] = 0;
}

static void end_(char *out, size_t cap)   /* a full stop, unless it has one */
{
    size_t L = strlen(out);
    if (L && !strchr(".!?", out[L - 1]) && L + 1 < cap) { out[L] = '.'; out[L + 1] = 0; }
}

int as_claude(const cJSON *msg, char *out, size_t cap, char *id, size_t idcap)
{
    out[0] = 0;
    if (id && idcap) id[0] = 0;
    const char *ty = s_(msg, "type"), *st = s_(msg, "subtype");
    if (!ty || strcmp(ty, "system") || !st) return AS_NONE;
    char why[320];
    if (!strcmp(st, "permission_denied")) {
        const char *tool = s_(msg, "tool_name") ? s_(msg, "tool_name") : "an action", *dt = s_(msg, "decision_reason_type");
        plain_(s_(msg, "decision_reason") ? s_(msg, "decision_reason") : s_(msg, "message"), why, sizeof why);
        char head[160];
        if (!dt) snprintf(head, sizeof head, "Claude Code didn't allow %s", tool);
        else if (!strcmp(dt, "classifier")) snprintf(head, sizeof head, "Auto mode didn't allow %s", tool);
        else if (!strcmp(dt, "rule")) snprintf(head, sizeof head, "A permission rule didn't allow %s", tool);
        else if (!strcmp(dt, "mode")) snprintf(head, sizeof head, "The thread's mode didn't allow %s", tool);
        else if (!strcmp(dt, "hook")) snprintf(head, sizeof head, "A hook didn't allow %s", tool);
        else if (!strcmp(dt, "workingDir")) snprintf(head, sizeof head, "%s reaches outside the folders Claude Code may use, so it wasn't allowed", tool);
        else if (!strcmp(dt, "safetyCheck")) snprintf(head, sizeof head, "A safety check didn't allow %s", tool);
        else if (!strcmp(dt, "asyncAgent")) snprintf(head, sizeof head, "%s wasn't allowed: a background agent can't ask you", tool);
        else snprintf(head, sizeof head, "Claude Code didn't allow %s", tool);
        snprintf(out, cap, "%s%s%s", head, why[0] ? ": " : "", why);
        end_(out, cap);
        if (id && idcap && s_(msg, "tool_use_id")) snprintf(id, idcap, "%s", s_(msg, "tool_use_id"));
        return AS_REFUSED;
    }
    if (!strcmp(st, "model_refusal_fallback")) {
        const char *from = s_(msg, "original_model"), *to = s_(msg, "fallback_model"), *dir = s_(msg, "direction");
        plain_(s_(msg, "api_refusal_explanation"), why, sizeof why);
        if (dir && !strcmp(dir, "revert")) snprintf(out, cap, "Claude switched back to %s.", to ? to : "its model");
        else {
            snprintf(out, cap, "Claude switched from %s to %s after the model declined a request%s%s%s", from ? from : "its model", to ? to : "another model",
                     dir && !strcmp(dir, "sticky") ? ", for the rest of the session" : "", why[0] ? ": " : "", why);
            end_(out, cap);
        }
        return AS_SWITCHED;
    }
    if (!strcmp(st, "informational")) {
        plain_(s_(msg, "content"), out, cap);
        if (!out[0]) return AS_NONE;
        end_(out, cap);
        return s_(msg, "level") && !strcmp(s_(msg, "level"), "warning") ? AS_WARNING : AS_NOTICE;
    }
    if (!strcmp(st, "session_writes_lost")) {
        const char *ec = s_(msg, "error_code");
        snprintf(out, cap, "Claude Code couldn't save this session (%s), so it can't be resumed later. Free some space, then start a new thread to go on.",
                 ec && !strcmp(ec, "EDQUOT") ? "the disk quota is used up" : "the disk is full");
        return AS_LOST;
    }
    return AS_NONE;
}

int as_codex(const char *method, const cJSON *params, char *out, size_t cap)
{
    out[0] = 0;
    if (!method) return AS_NONE;
    char why[320];
    if (!strcmp(method, "model/rerouted")) {
        const char *from = s_(params, "fromModel"), *to = s_(params, "toModel"), *r = s_(params, "reason");
        snprintf(out, cap, "Codex switched from %s to %s%s", from ? from : "its model", to ? to : "another model",
                 r && !strcmp(r, "highRiskCyberActivity") ? ": its safety checks saw the request as high-risk cyber activity" : "");
        end_(out, cap);
        return AS_SWITCHED;
    }
    if (!strcmp(method, "warning")) {
        plain_(s_(params, "message"), out, cap);
        if (!out[0]) return AS_NONE;
        end_(out, cap);
        return AS_WARNING;
    }
    if (!strcmp(method, "deprecationNotice")) {
        char sum[300];
        plain_(s_(params, "summary"), sum, sizeof sum);
        plain_(s_(params, "details"), why, sizeof why);
        if (!sum[0]) return AS_NONE;
        snprintf(out, cap, "Codex says this is going away: %s%s%s", sum, why[0] ? " " : "", why);
        end_(out, cap);
        return AS_NOTICE;
    }
    return AS_NONE;
}
