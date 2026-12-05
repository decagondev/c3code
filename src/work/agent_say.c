/* c3code work: what the agents say while they work that isn't the reply (roadmap 43). See agent_say.h. */
#include "work/agent_say.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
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
    if (ty && !strcmp(ty, "conversation_reset")) {   /* the conversation started again (roadmap 49): /clear, a plan approved with a fresh context... */
        const char *tr = s_(msg, "trigger"), *nid = s_(msg, "new_conversation_id");
        snprintf(out, cap, "Claude's context was cleared%s: it starts again from here, without what came before.",
                 !tr ? "" : !strcmp(tr, "clear") ? " (/clear)" : !strcmp(tr, "plan_mode_exit") ? ", as the plan was approved with a fresh context" : !strcmp(tr, "fresh_session") ? " for a fresh session" : "");
        if (id && idcap) snprintf(id, idcap, "%s", nid ? nid : "");
        return AS_RESET;
    }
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
    if (!strcmp(st, "model_fallback")) {   /* the turn's model failed, and it went on with the other one (roadmap 90) */
        const char *from = s_(msg, "original_model"), *to = s_(msg, "fallback_model"), *tr = s_(msg, "trigger");
        plain_(s_(msg, "content"), why, sizeof why);
        size_t L;
        if (why[0]) { L = (size_t)snprintf(out, cap, "%s", why); end_(out, cap); L = strlen(out); }
        else {
            const char *w = !tr ? "failed" : !strcmp(tr, "model_not_found") ? "isn't available" : !strcmp(tr, "permission_denied") ? "isn't allowed for your organization"
                          : !strcmp(tr, "overloaded") ? "is overloaded" : !strcmp(tr, "server_error") ? "had a server error" : !strcmp(tr, "model_blocked") ? "is turned off for now" : "failed";
            L = (size_t)snprintf(out, cap, "Claude Code went on with %s: %s %s.", to ? to : "another model", from ? from : "the thread's model", w);
        }
        if (L < cap) snprintf(out + L, cap - L, " Only for this turn: your next message tries %s first.", from ? from : "the thread's model");
        return AS_SWITCHED;
    }
    if (!strcmp(st, "model_refusal_no_fallback")) {   /* declined, and no other model took it (roadmap 72) */
        const char *m = s_(msg, "original_model"), *cat = s_(msg, "api_refusal_category"), *u = s_(msg, "refused_user_message_uuid");
        plain_(s_(msg, "api_refusal_explanation"), why, sizeof why);
        size_t L = (size_t)snprintf(out, cap, "The model%s%s%s declined %s%s%s%s", m ? " (" : "", m ? m : "", m ? ")" : "", u ? "your request" : "to go on",
                                    cat ? " (" : "", cat ? cat : "", cat ? ")" : "");
        if (L < cap && why[0]) L += (size_t)snprintf(out + L, cap - L, ": %s", why);
        end_(out, cap);
        L = strlen(out);
        if (u && L < cap) snprintf(out + L, cap - L, " Your request is back in the message box: change it and send it again.");
        if (u && id && idcap) snprintf(id, idcap, "%s", u);
        return u ? AS_DECLINED : AS_WARNING;
    }
    if (!strcmp(st, "notification")) {   /* its own notices (roadmap 63): high and immediate ones, as warnings */
        plain_(s_(msg, "text"), out, cap);
        if (!out[0]) return AS_NONE;
        end_(out, cap);
        const char *pr = s_(msg, "priority");
        return pr && (!strcmp(pr, "high") || !strcmp(pr, "immediate")) ? AS_WARNING : AS_NOTICE;
    }
    if (!strcmp(st, "informational")) {
        plain_(s_(msg, "content"), out, cap);
        if (!out[0]) return AS_NONE;
        end_(out, cap);
        return s_(msg, "level") && !strcmp(s_(msg, "level"), "warning") ? AS_WARNING : AS_NOTICE;
    }
    if (!strcmp(st, "memory_recall")) {   /* the memories Claude brought into the turn (roadmap 50): which, and whose */
        const cJSON *x;
        int n = 0;
        size_t L = 0;
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(msg, "memories")) n++;
        if (!n) return AS_NONE;
        L = (size_t)snprintf(out, cap, "Claude recalled %d %s: ", n, n == 1 ? "memory" : "memories");
        int k = 0;
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(msg, "memories")) {
            const char *p = s_(x, "path"), *sc = s_(x, "scope");
            if (!p || L >= cap) continue;
            const char *base = strrchr(p, '/'), *b2 = strrchr(p, '\\');
            if (b2 && (!base || b2 > base)) base = b2;
            L += (size_t)snprintf(out + L, cap - L, "%s%s (%s)", k++ ? ", " : "", base ? base + 1 : p,
                                  sc && !strcmp(sc, "team") ? "your team's" : sc && !strcmp(sc, "organization") ? "your organization's" : "yours");
        }
        if (L < cap) snprintf(out + L, cap - L, ".");
        return AS_MEMORY;
    }
    if (!strcmp(st, "elicitation_complete")) {   /* an MCP server says what its link asked for is done (roadmap 50) */
        const char *sv = s_(msg, "mcp_server_name"), *eid = s_(msg, "elicitation_id");
        snprintf(out, cap, "The MCP server %s says what its link asked for is done.", sv ? sv : "");
        if (id && idcap) snprintf(id, idcap, "%s", eid ? eid : "");
        return AS_SIGNED_IN;
    }
    if (!strcmp(st, "local_command_output")) {   /* a command Claude Code answers itself (/usage, /cost...): its answer, as it is (roadmap 48) */
        const char *c = s_(msg, "content");
        if (!c) return AS_NONE;
        size_t L = 0;
        for (const char *p = c; *p && L + 1 < cap; p++) {   /* (its ANSI escapes out; its lines kept) */
            if (*p == 0x1b) { if (p[1] == '[') { p += 2; while (*p && !(*p >= '@' && *p <= '~')) p++; if (!*p) break; } continue; }
            if (*p != '\r') out[L++] = *p;
        }
        while (L && (out[L - 1] == '\n' || out[L - 1] == ' ')) L--;
        out[L] = 0;
        return out[0] ? AS_LOCAL : AS_NONE;
    }
    if (!strcmp(st, "hook_response")) {   /* a hook (roadmap 47): said only when it failed or blocked */
        const char *oc = s_(msg, "outcome"), *ev = s_(msg, "hook_event"), *nm = s_(msg, "hook_name");
        const cJSON *ec = cJSON_GetObjectItemCaseSensitive(msg, "exit_code");
        int code = cJSON_IsNumber(ec) ? ec->valueint : 0;
        if (!oc || strcmp(oc, "error")) return AS_NONE;
        plain_(s_(msg, "stderr") ? s_(msg, "stderr") : s_(msg, "output"), why, sizeof why);
        if (strlen(why) > 300) strcpy(why + 297, "...");
        snprintf(out, cap, "A %s hook%s%s%s %s%s%s", ev ? ev : "", nm ? " (" : "", nm ? nm : "", nm ? ")" : "", code == 2 ? "blocked a step" : "failed", why[0] ? ": " : "", why);
        if (code != 2 && code) { size_t L = strlen(out); if (!why[0] && L < cap) snprintf(out + L, cap - L, " (exit code %d)", code); }
        end_(out, cap);
        return AS_HOOK;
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
    if (!strcmp(method, "hook/completed")) {   /* a hook (roadmap 47): said only when it failed or blocked */
        const cJSON *run = cJSON_GetObjectItemCaseSensitive(params, "run"), *x;
        const char *st = s_(run, "status"), *ev = s_(run, "eventName");
        if (!st || (strcmp(st, "failed") && strcmp(st, "blocked"))) return AS_NONE;
        char outp[320] = "";
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(run, "entries")) { plain_(s_(x, "text"), outp, sizeof outp); if (outp[0]) break; }
        if (!outp[0]) plain_(s_(run, "statusMessage"), outp, sizeof outp);
        snprintf(out, cap, "A Codex %s hook %s%s%s", ev ? ev : "", !strcmp(st, "blocked") ? "blocked a step" : "failed", outp[0] ? ": " : "", outp);
        end_(out, cap);
        return AS_HOOK;
    }
    if (!strcmp(method, "configWarning")) {   /* its settings (roadmap 63): what, in which file, where */
        char sum[300], path[300] = "";
        plain_(s_(params, "summary"), sum, sizeof sum);
        plain_(s_(params, "details"), why, sizeof why);
        if (!sum[0]) return AS_NONE;
        const cJSON *ln = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(params, "range"), "start"), "line");
        if (s_(params, "path")) snprintf(path, sizeof path, " (in %.200s%s%.0d)", s_(params, "path"), cJSON_IsNumber(ln) ? ", line " : "", cJSON_IsNumber(ln) ? (int)ln->valuedouble : 0);
        while (*sum && strchr(".", sum[strlen(sum) - 1])) sum[strlen(sum) - 1] = 0;
        snprintf(out, cap, "Codex's settings: %s%s.%s%s", sum, path, why[0] ? " " : "", why);
        end_(out, cap);
        return AS_WARNING;
    }
    if (!strcmp(method, "windows/worldWritableWarning")) {   /* (roadmap 63) */
        const cJSON *x;
        size_t L = 0;
        char list[600] = "";
        int n = 0;
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(params, "samplePaths")) if (cJSON_GetStringValue(x) && L + 4 < sizeof list) { L += (size_t)snprintf(list + L, sizeof list - L, "%s%.160s", n++ ? ", " : "", x->valuestring); }
        const cJSON *ex = cJSON_GetObjectItemCaseSensitive(params, "extraCount");
        int more = cJSON_IsNumber(ex) ? (int)ex->valuedouble : 0;
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(params, "failedScan")) && !n) snprintf(out, cap, "Codex couldn't check which folders anyone on this computer can write to, so its sandbox may not protect all of them.");
        else if (!n) return AS_NONE;
        else snprintf(out, cap, "Codex's sandbox can't protect folders that anyone on this computer can write to: %s%s%.0d%s. Make them writable only by you (their Properties, Security).", list, more ? ", and " : "", more, more ? " more" : "");
        return AS_WARNING;
    }
    if (!strcmp(method, "guardianWarning")) {   /* (roadmap 63) */
        plain_(s_(params, "message"), why, sizeof why);
        if (!why[0]) return AS_NONE;
        snprintf(out, cap, "Codex's safety checks warn: %s", why);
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

/* A turn's failure that another model would have taken (roadmap 90): its model isn't available, or is overloaded, as
 * Claude Code 2.1.334 words it in an error result. */
int fallback_would_help(const char *result)
{
    return result && (strstr(result, "issue with the selected model") || strstr(result, "verloaded") || strstr(result, "model is not available"));
}

int as_unchecked(const cJSON *result, char *out, size_t cap, int *only)   /* (roadmap 106) */
{
    char names[8][64]; int counts[8], nn = 0, in_session = 0, any = 0;
    const cJSON *d;
    if (only) *only = 0;
    if (cap) out[0] = 0;
    cJSON_ArrayForEach(d, cJSON_GetObjectItemCaseSensitive(result, "permission_denials")) {
        const char *why = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(d, "auto_mode_unchecked"));
        const char *tool = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(d, "tool_name"));
        if (!why) continue;
        any++;
        if (!strcmp(why, "no_check_in_session")) in_session = 1;
        int k = 0;
        while (k < nn && strcmp(names[k], tool ? tool : "a tool")) k++;
        if (k == nn && nn < 8) { snprintf(names[nn], sizeof names[0], "%s", tool ? tool : "a tool"); counts[nn++] = 0; }
        if (k < nn) counts[k]++;
    }
    if (!any) return 0;
    size_t L = (size_t)snprintf(out, cap, "Auto mode couldn't check some of Claude Code's steps, so they didn't run: ");
    for (int k = 0; k < nn && L < cap; k++) {
        if (counts[k] > 1) L += (size_t)snprintf(out + L, cap - L, "%s%s (%d calls)", k ? ", " : "", names[k], counts[k]);
        else L += (size_t)snprintf(out + L, cap - L, "%s%s", k ? ", " : "", names[k]);
    }
    if (L < cap) snprintf(out + L, cap - L, ". They weren't judged unsafe. %s", in_session ? "Auto mode's check doesn't run in this session: to run them, switch this thread to another mode."
                                                                                             : "Its check gave no verdict (an outage, say): try again, or switch this thread to another mode.");
    if (only) {
        const cJSON *errs = cJSON_GetObjectItemCaseSensitive(result, "errors");
        const char *last = cJSON_GetStringValue(cJSON_GetArrayItem(errs, cJSON_GetArraySize(errs) - 1)), *sub = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(result, "subtype"));
        size_t ll = last ? strlen(last) : 0, tl = strlen("[auto_mode_unchecked]");
        *only = cJSON_GetArraySize(errs) == 1 && ll >= tl && !strcmp(last + ll - tl, "[auto_mode_unchecked]") && sub && !strcmp(sub, "success");
    }
    return 1;
}

char *as_fix_request(const char *error)   /* (roadmap 109) as features/fix_this says it */
{
    const char *body = error ? error : "";
    size_t cap = strlen(body) + 120;
    char *m = malloc(cap);
    if (m) snprintf(m, cap, "This error came up:\n```\n%s\n```\nPlease find the cause and fix it.", body);
    return m;
}
