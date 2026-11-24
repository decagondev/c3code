/* c3code work: the first steps: what kind of project a folder is (from its marker files), safe starter tasks that suit
 * it, and the welcome a new thread shows (the agents found, or how to get one). Portable C. */
#ifndef C3_ONBOARDING_H
#define C3_ONBOARDING_H

const char *project_kind(const char *folder);   /* "Node.js", "Python", "Rust", ... or "" if it can't tell */
/* Three first tasks for this kind of project: safe ones (they ask for understanding before changes). */
void starter_tasks(const char *kind, const char *out[3]);
/* The welcome for an empty thread (Markdown, a new string): agents: the ones found (NULL-terminated, may be empty). */
char *welcome_markdown(const char *const *agents, const char *kind, const char *folder_name);

#endif
