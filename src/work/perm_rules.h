/* c3code work: what the agent may do here (roadmap 65), as a list in Markdown. Claude Code's list_permission_rules
 * answer (its rules by allow, ask and deny, each with its reading and where it's set; the extra folders; the settings
 * files it skipped) and Codex's config/read answer (its approval policy, sandbox, writable folders and network, and the
 * file each is set in), after what the thread itself runs with (c3code's mode). Portable C. */
#ifndef C3_PERM_RULES_H
#define C3_PERM_RULES_H

/* list_permission_rules' response (its "state"), as Markdown; NULL if it isn't one. malloc'd. */
char *perms_claude_markdown(const char *response_json);
/* config/read's result, as Markdown, after the thread's own approval policy and sandbox (c3code's mode: "on-request",
 * "workspace-write"...; either may be NULL). NULL if it isn't one. malloc'd. */
char *perms_codex_markdown(const char *result_json, const char *thread_approval, const char *thread_sandbox);

/* In words: a Codex approval policy and sandbox mode ("asks when it needs more than its sandbox allows"...) */
const char *perms_codex_approval_words(const char *policy);
const char *perms_codex_sandbox_words(const char *mode);

#endif
