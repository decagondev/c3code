/* c3code work: which hooks run (roadmap 62), as the agents list them: Claude Code's get_hooks_listing, Codex's
 * hooks/list. In words: each hook's event, matcher, what it runs and where it's set; those turned off, or not trusted;
 * the agent's own errors and warnings about them. Portable C. */
#ifndef C3_HOOKS_LIST_H
#define C3_HOOKS_LIST_H

/* The list as Markdown (a new string), from the answer's JSON (Claude Code: the response; Codex: the result), or NULL
 * if it isn't one */
char *hooks_claude_markdown(const char *json);
char *hooks_codex_markdown(const char *json);

#endif
