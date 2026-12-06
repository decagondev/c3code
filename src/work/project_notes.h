/* c3code work: project notes (roadmap 118), as the desktop keeps them (features/notes_suggest, features/project_context):
 * the request to a read-only helper that proposes at most three new, durable rules from a thread's last exchange and the
 * repository's AGENTS.md; its answer read (one JSON object a line, {"rule": "..."}, or NONE); and one rule added under
 * "## Notes" in the project's main context file. Portable C (cJSON). */
#ifndef C3_PROJECT_NOTES_H
#define C3_PROJECT_NOTES_H
#include <stddef.h>

#define NOTES_MAX 3
#define NOTES_RULE 400

/* What the helper is asked (a new string): AGENTS.md as it is now (NULL or "": none yet), the request and the reply. */
char *notes_prompt(const char *agents_md, const char *asked, const char *reply);
/* The rules in the helper's answer, at most max (one line each; none: 0). */
int notes_parse(const char *answer, char rules[][NOTES_RULE], int max);
/* The context file with the rule added under "## Notes" (made, with a title, where there's none): a new string. */
char *notes_add(const char *cur, const char *rule);
/* Which file holds the project's context: CLAUDE.md where it's there and AGENTS.md isn't (1), else AGENTS.md (0). */
int notes_claude_main(int agents_there, int claude_there);

#endif
