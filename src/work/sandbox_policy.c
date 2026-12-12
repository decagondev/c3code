/* c3code work: sandbox policies (see sandbox_policy.h). */
#include "work/sandbox_policy.h"
#include "git/git_core.h"
#include "platform/platform.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int sandbox_parse(const char *json, SandboxPolicy *p)
{
    memset(p, 0, sizeof *p);
    cJSON *j = json ? cJSON_Parse(json) : NULL;
    if (!j || !cJSON_IsObject(j)) { snprintf(p->error, sizeof p->error, "sandbox.json isn't a JSON object"); cJSON_Delete(j); return 0; }
    const cJSON *f = cJSON_GetObjectItemCaseSensitive(j, "files"), *n = cJSON_GetObjectItemCaseSensitive(j, "network"), *s = cJSON_GetObjectItemCaseSensitive(j, "strict");
    int ok = 1;
    if (f && !(cJSON_IsString(f) && (!strcmp(f->valuestring, "project") || !strcmp(f->valuestring, "anywhere")))) { snprintf(p->error, sizeof p->error, "\"files\" is \"project\" or \"anywhere\""); ok = 0; }
    if (n && !cJSON_IsBool(n)) { snprintf(p->error, sizeof p->error, "\"network\" is true or false"); ok = 0; }
    if (s && !cJSON_IsBool(s)) { snprintf(p->error, sizeof p->error, "\"strict\" is true or false"); ok = 0; }
    p->active = ok;
    p->files_project = !f || !strcmp(f->valuestring, "project");   /* the safe defaults */
    p->network = n && cJSON_IsTrue(n);
    p->strict = s && cJSON_IsTrue(s);
    cJSON_Delete(j);
    return ok;
}

int sandbox_load(const char *folder, SandboxPolicy *p)
{
    memset(p, 0, sizeof *p);
    char top[1024], path[1200];
    if (!git_toplevel(folder, top, sizeof top)) snprintf(top, sizeof top, "%s", folder);
    snprintf(path, sizeof path, "%s/.c3code/sandbox.json", top);
    char *j = pl_read_file(path, NULL);
    if (!j) return 0;
    int ok = sandbox_parse(j, p);
    free(j);
    return ok ? 1 : -1;
}

void sandbox_plan(const SandboxPolicy *p, int agent, int windows, SandboxPlan *o)
{
    memset(o, 0, sizeof *o);
    if (!p->active) { snprintf(o->describe, sizeof o->describe, "No sandbox policy: the agent runs as you, with its own permission prompts."); return; }
    const char *what = p->files_project ? (p->network ? "files in the project only, network allowed" : "files in the project only, no network")
                                        : (p->network ? "files anywhere, network allowed" : "files anywhere, no network");
    if (agent == SBA_CODEX) {   /* Codex's own sandbox: OS-level on Linux and macOS; its Windows one is weaker on network. In thread/start, not as -c (roadmap 161) */
        snprintf(o->cx_sandbox, sizeof o->cx_sandbox, "%s", p->files_project ? "workspace-write" : "danger-full-access");
        snprintf(o->cx_config, sizeof o->cx_config, "{\"sandbox_workspace_write\":{\"network_access\":%s}}", p->network ? "true" : "false");
        if (!p->files_project && !p->network) { o->level = SBX_PARTIAL; snprintf(o->describe, sizeof o->describe, "Sandbox: %s; Codex can't block the network while writing anywhere, so it isn't blocked.", what); return; }
        o->level = windows ? SBX_PARTIAL : SBX_ENFORCED;
        snprintf(o->describe, sizeof o->describe, windows ? "Sandbox (partial): %s, by Codex's Windows sandbox (its network blocking is weaker than on Linux or macOS)."
                                                         : "Sandboxed: %s, enforced by Codex's OS-level sandbox.", what);
    } else if (agent == SBA_CLAUDE && !windows) {   /* Claude Code's sandbox: bubblewrap (Linux, WSL2) or Seatbelt (macOS) */
        snprintf(o->settings, sizeof o->settings, "\"sandbox\":{\"enabled\":true,\"allowUnsandboxedCommands\":false%s}", p->strict ? ",\"failIfUnavailable\":true" : "");   /* (in its one --settings: engine/agent_cmd) */
        o->level = p->files_project ? SBX_ENFORCED : SBX_PARTIAL;
        snprintf(o->describe, sizeof o->describe, "Sandboxed: %s, enforced by Claude Code's OS-level sandbox%s.", p->files_project ? "files in the project only" : "files anywhere",
                 p->network ? "" : " (each new network domain needs your approval)");
    } else {
        o->level = SBX_NONE;
        snprintf(o->describe, sizeof o->describe, agent == SBA_CLAUDE ? "Not sandboxed: Claude Code's sandbox isn't available on native Windows (it needs WSL2, or run it on c3code-server on Linux)."
                                                                      : "Not sandboxed: this agent has no sandbox c3code can turn on.");
    }
    if (o->level == SBX_NONE && p->strict) {   /* strict: better not to run than to run unprotected */
        o->refuse = 1;
        size_t L = strlen(o->describe);
        snprintf(o->describe + L, sizeof o->describe - L, " The project's policy is strict, so it won't start.");
    }
}
