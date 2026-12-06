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
/* A thread saved as a prompt (roadmap 120), as the desktop saves one as a recipe: {{task}}, the line naming the earlier
 * thread, and your messages in it numbered, one line each, eight at most (a new string; NULL with none). */
char *sp_steps_body(const char *title, const char *const *msgs, int n);
/* A name not taken among the prompts (want, or "want (2)", ...); "#" and line breaks made spaces. */
void sp_unique_name(const SavedPrompt *p, int n, const char *want, char *out, int cap);

#endif
