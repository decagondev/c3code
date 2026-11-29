/* c3code work: what the agent may do here (roadmap 65). See perm_rules.h. */
#include "work/perm_rules.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); }
static const cJSON *jo(const cJSON *o, const char *k) { return cJSON_GetObjectItemCaseSensitive(o, k); }

typedef struct { char *b; size_t n, cap; } Buf;
static void put(Buf *b, const char *s)
{
    size_t L = strlen(s);
    if (b->n + L + 1 > b->cap) { size_t c = (b->n + L + 1) * 2 + 256; char *x = realloc(b->b, c); if (!x) return; b->b = x; b->cap = c; }
    memcpy(b->b + b->n, s, L + 1);
    b->n += L;
}
static void putf(Buf *b, const char *fmt, const char *a, const char *c, const char *d)
{
    char t[2400];
    snprintf(t, sizeof t, fmt, a ? a : "", c ? c : "", d ? d : "");
    put(b, t);
}
static void code(Buf *b, const char *s)   /* `s`, with any backtick in it made safe */
{
    int ticks = s && strchr(s, '`');
    put(b, ticks ? "`` " : "`");
    put(b, s ? s : "");
    put(b, ticks ? " ``" : "`");
}

/* ---- Claude Code ---- */

static const char *claude_source(const char *s)
{
    static const char *const k[][2] = {
        { "userSettings", "your settings" }, { "projectSettings", "the project's settings" }, { "localSettings", "the project's local settings" },
        { "flagSettings", "its flag settings" }, { "policySettings", "your organization's managed settings" }, { "cliArg", "its command line" },
        { "command", "a command" }, { "session", "this session" }, { "mcpMount", "an MCP server" }, { "toolsNarrowing", "its tool list" },
        { "mcpServerPolicy", "an MCP server policy" }, { "hostCredential", "the host's credentials" } };
    for (size_t i = 0; s && i < sizeof k / sizeof k[0]; i++) if (!strcmp(s, k[i][0])) return k[i][1];
    return s && *s ? s : "somewhere it didn't say";
}

static void claude_rule(Buf *b, const cJSON *r)
{
    put(b, "- ");
    code(b, js(r, "rule"));
    const cJSON *d = jo(r, "description");
    if (cJSON_IsObject(d) && js(d, "prefix")) {
        put(b, ": ");
        put(b, js(d, "prefix"));
        if (js(d, "emphasis") && *js(d, "emphasis")) { put(b, "**"); put(b, js(d, "emphasis")); put(b, "**"); }
        if (js(d, "suffix")) put(b, js(d, "suffix"));
    }
    put(b, " \xC2\xB7 ");
    put(b, claude_source(js(r, "source")));
    const char *ed = js(r, "editability");
    if (ed && !strcmp(ed, "session")) put(b, ", for this session only");
    else if (ed && !strcmp(ed, "readonly")) put(b, ", fixed");
    if (cJSON_IsTrue(jo(r, "notInEffect"))) put(b, " \xC2\xB7 **not in effect** (only your organization's rules apply)");
    put(b, "\n");
}

char *perms_claude_markdown(const char *response_json)
{
    cJSON *j = response_json ? cJSON_Parse(response_json) : NULL;
    const cJSON *st = jo(j, "state");
    if (!cJSON_IsObject(st)) st = j;   /* (the state, or the response holding it) */
    const cJSON *rules = jo(st, "rules");
    if (!cJSON_IsArray(rules)) { cJSON_Delete(j); return NULL; }
    Buf b = { 0 };
    int n = cJSON_GetArraySize(rules);
    char t[200];
    if (!n) put(&b, "**Claude Code has no rules here**: it asks, or doesn't, as its mode says.\n");
    else { snprintf(t, sizeof t, "**Claude Code has %d rule%s here.** Its mode decides the rest.\n", n, n == 1 ? "" : "s"); put(&b, t); }
    if (cJSON_IsTrue(jo(st, "managedOnly"))) put(&b, "\nYour organization's settings allow only its own rules: the others are listed, not in effect.\n");
    static const char *const beh[][2] = { { "allow", "Allowed without asking" }, { "ask", "Asks you first" }, { "deny", "Never allowed" } };
    for (int k = 0; k < 3; k++) {
        int any = 0;
        const cJSON *r;
        cJSON_ArrayForEach(r, rules) {
            const char *be = js(r, "behavior");
            if (!be || strcmp(be, beh[k][0])) continue;
            if (!any) { putf(&b, "\n### %s\n\n", beh[k][1], NULL, NULL); any = 1; }
            claude_rule(&b, r);
        }
    }
    const cJSON *dirs = jo(st, "workspaceDirectories"), *d;
    if (cJSON_GetArraySize(dirs) > 0) {
        put(&b, "\n### Folders it may use besides ");
        code(&b, js(st, "originalCwd") ? js(st, "originalCwd") : "the project");
        put(&b, "\n\n");
        cJSON_ArrayForEach(d, dirs) { put(&b, "- "); code(&b, js(d, "path")); put(&b, " \xC2\xB7 "); put(&b, claude_source(js(d, "source"))); put(&b, "\n"); }
    }
    const cJSON *errs = jo(st, "errors"), *e;
    if (cJSON_GetArraySize(errs) > 0) {
        put(&b, "\n### Settings files it skipped\n\nTheir rules aren't in this session.\n\n");
        cJSON_ArrayForEach(e, errs) {
            put(&b, "- ");
            code(&b, js(e, "file") ? js(e, "file") : "a settings file");
            if (js(e, "path") && *js(e, "path")) { put(&b, " (at "); code(&b, js(e, "path")); put(&b, ")"); }
            putf(&b, ": %s\n", js(e, "message") ? js(e, "message") : "it couldn't be read", NULL, NULL);
        }
    }
    if (cJSON_IsTrue(jo(st, "withheld"))) put(&b, "\n(Claude Code cut this list short: only the rules from settings files are shown.)\n");
    cJSON_Delete(j);
    return b.b;
}

/* ---- Codex ---- */

const char *perms_codex_approval_words(const char *p)
{
    if (!p) return "as its settings say";
    if (!strcmp(p, "untrusted")) return "asks before running anything it doesn't know to be safe";
    if (!strcmp(p, "on-request")) return "asks when it needs more than its sandbox allows";
    if (!strcmp(p, "on-failure")) return "asks when a command fails in its sandbox";
    if (!strcmp(p, "never")) return "never asks";
    if (!strcmp(p, "granular")) return "asks for some things, as its own rules say";
    return p;
}

const char *perms_codex_sandbox_words(const char *m)
{
    if (!m) return "as its settings say";
    if (!strcmp(m, "read-only")) return "reads only";
    if (!strcmp(m, "workspace-write")) return "writes in the project only";
    if (!strcmp(m, "danger-full-access")) return "no sandbox: anything on this computer";
    return m;
}

static void codex_origin(Buf *b, const cJSON *origins, const char *key)
{
    const cJSON *o = jo(origins, key), *nm = jo(o, "name");
    const char *ty = js(nm, "type");
    if (!ty) return;
    put(b, " \xC2\xB7 set in ");
    if (!strcmp(ty, "user")) { put(b, "your config"); if (js(nm, "file")) { put(b, " ("); code(b, js(nm, "file")); put(b, ")"); } }
    else if (!strcmp(ty, "project")) { put(b, "the project's "); code(b, js(nm, "dotCodexFolder") ? js(nm, "dotCodexFolder") : ".codex"); }
    else if (!strcmp(ty, "system") || !strncmp(ty, "legacyManaged", 13)) { put(b, "your computer's managed config"); if (js(nm, "file")) { put(b, " ("); code(b, js(nm, "file")); put(b, ")"); } }
    else if (!strcmp(ty, "enterpriseManaged") || !strcmp(ty, "mdm")) put(b, "your organization's managed settings");
    else if (!strcmp(ty, "sessionFlags")) put(b, "its command line");
    else if (!strcmp(ty, "packagedDefaults")) put(b, "Codex's own defaults");
    else put(b, ty);
}

char *perms_codex_markdown(const char *result_json, const char *ta, const char *ts)
{
    cJSON *j = result_json ? cJSON_Parse(result_json) : NULL;
    const cJSON *cfg = jo(j, "config"), *org = jo(j, "origins");
    if (!cJSON_IsObject(cfg)) { cJSON_Delete(j); return NULL; }
    Buf b = { 0 };
    putf(&b, "**This thread:** it %s; its sandbox: %s. That's c3code's mode for the thread, which wins over Codex's settings.\n",
         perms_codex_approval_words(ta), perms_codex_sandbox_words(ts), NULL);
    put(&b, "\n### What Codex's settings say\n\n");
    const cJSON *ap = jo(cfg, "approval_policy");
    const char *aps = cJSON_IsString(ap) ? ap->valuestring : cJSON_IsObject(ap) && jo(ap, "granular") ? "granular" : NULL;
    put(&b, "- Asking: ");
    put(&b, aps ? perms_codex_approval_words(aps) : "not set (c3code's mode decides)");
    codex_origin(&b, org, "approval_policy");
    put(&b, "\n- Sandbox: ");
    put(&b, js(cfg, "sandbox_mode") ? perms_codex_sandbox_words(js(cfg, "sandbox_mode")) : "not set (c3code's mode decides)");
    codex_origin(&b, org, "sandbox_mode");
    put(&b, "\n");
    const cJSON *ww = jo(cfg, "sandbox_workspace_write"), *r;
    const cJSON *roots = jo(ww, "writable_roots"), *net = jo(ww, "network_access");
    if (cJSON_GetArraySize(roots) > 0) {
        put(&b, "- Folders it may also write in (when it writes in the project): ");
        int k = 0;
        cJSON_ArrayForEach(r, roots) { if (k++) put(&b, ", "); code(&b, cJSON_GetStringValue(r)); }
        codex_origin(&b, org, "sandbox_workspace_write.writable_roots");
        put(&b, "\n");
    }
    put(&b, "- Network, from its sandbox: ");
    put(&b, cJSON_IsTrue(net) ? "allowed" : "not allowed");
    if (cJSON_IsBool(net)) codex_origin(&b, org, "sandbox_workspace_write.network_access");
    else put(&b, " (not set)");
    put(&b, "\n");
    const char *rv = js(cfg, "approvals_reviewer");
    if (rv && strcmp(rv, "user")) { put(&b, "- Who answers its questions: "); put(&b, !strcmp(rv, "auto_review") || !strcmp(rv, "guardian_subagent") ? "a reviewer agent of its own, not you" : rv); codex_origin(&b, org, "approvals_reviewer"); put(&b, "\n"); }
    cJSON_Delete(j);
    return b.b;
}
