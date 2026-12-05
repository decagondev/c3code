/* c3code work: saved prompts (roadmap 104). A prompts.md, as the desktop keeps it (features/saved_prompts): each prompt
 * starts with a line "## name"; everything until the next "## " is the prompt; "# " lines before the first are comments.
 * The starter set written on first use. Portable C. */
#ifndef C3_SAVED_PROMPTS_H
#define C3_SAVED_PROMPTS_H

typedef struct { char name[64]; char *body; } SavedPrompt;

/* The starter set (the desktop's), for a prompts.md that isn't there yet. */
const char *sp_starter(void);
/* The prompts in a prompts.md's text, up to max: how many. Each body is malloc'd, blank lines around it trimmed. */
int sp_parse(const char *all, SavedPrompt *out, int max);
void sp_free(SavedPrompt *p, int n);
/* The first line of a prompt, cut to cap - 1 bytes on a character's edge (a description for a menu). */
void sp_first_line(const char *body, char *out, int cap);

#endif
