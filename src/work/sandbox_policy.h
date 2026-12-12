/* c3code work: a project's sandbox policy (.c3code/sandbox.json) and, for each agent on each platform, how it's enforced:
 * by the agent's own OS-level sandbox, partly, or not at all; with the launch arguments that ask for it and a plain
 * description to show. c3code builds no sandbox itself: it configures the ones the agents have, and says when there's
 * none. Portable C (cJSON). */
#ifndef C3_SANDBOX_POLICY_H
#define C3_SANDBOX_POLICY_H

typedef struct { int active;            /* there is a policy */
                 int files_project;     /* writes only inside the project folder */
                 int network;           /* network allowed */
                 int strict;            /* refuse to run an agent that can't be sandboxed */
                 char error[160]; } SandboxPolicy;

enum { SBX_NONE, SBX_PARTIAL, SBX_ENFORCED };
enum { SBA_CLAUDE, SBA_CODEX, SBA_OTHER };
typedef struct { int level; char args[600]; char describe[300]; int refuse; char settings[300]; char cx_sandbox[24], cx_config[120]; } SandboxPlan;   /* cx_*: Codex's, for thread/start: its sandbox, and its config's members as a JSON object (roadmap 161: not -c, which Codex 0.175 deprecates) */   /* settings: Claude Code's, as JSON members for its one --settings (engine/agent_cmd, roadmap 86) */

/* {"files": "project" | "anywhere", "network": false, "strict": true}. 1 usable; 0 not (p->error). */
int sandbox_parse(const char *json, SandboxPolicy *p);
int sandbox_load(const char *folder, SandboxPolicy *p);   /* 1 found, 0 none, -1 there but wrong */
/* The plan for an agent (SBA_*) on this platform (windows: native Windows). args: to add to its command line. */
void sandbox_plan(const SandboxPolicy *p, int agent, int windows, SandboxPlan *out);

#endif
