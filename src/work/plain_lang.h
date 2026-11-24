/* c3code work: the plain-language mode (roadmap 25), portable. Holds what goes to the agents, and the prose they write
 * back (plans, summaries, explanations, commit messages; never code), to the core of ASD-STE100 Simplified Technical
 * English. c3code ships neither the standard's text nor its dictionary: the rules here are paraphrased, a short list of
 * the ones that matter most (too many rules backfire), more of them at each level. The full block goes with the first
 * message an agent gets (and again when the level changes); after that, a one-line reminder. A project's level is in
 * .c3code/language.json ({"plain": "standard"}), shared with the repository; a thread's own is over it. */
#ifndef C3_PLAIN_LANG_H
#define C3_PLAIN_LANG_H
#include <stddef.h>

enum { PL_OFF, PL_LIGHT, PL_STANDARD, PL_STRICT };
#define PL_INHERIT (-1)            /* a thread: as its project */

const char *plain_level_name(int level);         /* "off", "light", "standard", "strict" */
int plain_level_parse(const char *s);            /* -1 if it isn't one */
const char *plain_level_about(int level);        /* in a few words: "4 rules: short sentences, one instruction each..." */
int plain_rule_count(int level);
/* a thread's level: its own, else its project's */
int plain_level_for(int thread_level, int project_level);

/* the project's level: .c3code/language.json in folder. 1 found (level), 0 none (PL_OFF), -1 not valid (err) */
int plain_project_load(const char *folder, int *level, char *err, size_t cap);
int plain_project_save(const char *folder, int level);   /* (PL_OFF: the file says "off") */

/* the rules for a level (a new string): what they're for and what they don't touch, then the rules, numbered */
char *plain_rules(int level);
/* a message on its way to the agent (a new string): the rules first (full, when the agent hasn't had them at this
 * level), else a one-line reminder; then the message. level PL_OFF: the message as it is */
char *plain_wrap(int level, int full, const char *text);
/* the request to tighten what you wrote, for a helper (a new string): rewritten to the rules, the meaning kept, nothing
 * added; its answer is the text only */
char *plain_tighten_prompt(int level, const char *text);

#endif
