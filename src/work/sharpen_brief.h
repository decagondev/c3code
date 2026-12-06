/* c3code work: the prompt sharpener's request (roadmap 112), as the desktop asks it (features/sharpener): a rough request
 * rewritten by a helper as a clear brief for a coding agent: the goal, acceptance criteria, the likely files it checked
 * exist, at most three open questions. Its reply goes back into the message box for you to check. Portable C. */
#ifndef C3_SHARPEN_BRIEF_H
#define C3_SHARPEN_BRIEF_H

/* What the helper is asked, for `text` (malloc'd; NULL on no memory). */
char *sharpen_brief_prompt(const char *text);

/* The helper's reply made ready for the message box: in place, the blank lines and spaces at its end taken off, and a
 * fence around the whole of it (```...```) taken away. Returns `reply`. */
char *sharpen_brief_clean(char *reply);

#endif
