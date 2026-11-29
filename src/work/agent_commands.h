/* c3code work: the agents' own commands and skills (roadmap 48), portable. Read from:
 *  - Claude Code: the reply to the `initialize` control request (`commands`: each name, description, argument hint),
 *    `system` `commands_changed` (the same, again, when it changes), and `init` (`slash_commands`: names only, until
 *    the reply comes); `terminal_slash_commands` are bound to a terminal and are left out;
 *  - Codex: the result of `skills/list` (each skill's name, description, path, and whether it's on: one that's off is kept,
 *    marked, so it can be turned on again, roadmap 70).
 * Matched as the "/" menu matches: names that start with what you typed first, then names that contain it. */
#ifndef C3_AGENT_COMMANDS_H
#define C3_AGENT_COMMANDS_H
#include <stddef.h>

typedef struct cJSON cJSON;

#define AC_MAX 96
typedef struct {
    char name[64];
    char desc[200];
    char hint[80];        /* Claude: its argument hint ("<file>") */
    char path[400];       /* Codex: the skill's file, to send it as one */
    int off;              /* Codex: a skill turned off (roadmap 70): listed, to turn it on again; not matched for the "/" menu */
} AcCmd;

typedef struct { AcCmd c[AC_MAX]; int n; int skills; } AcList;   /* skills: they're Codex's skills, not commands */

/* One of Claude Code's messages (init, commands_changed, or the initialize reply): 1 if the list changed */
int ac_from_claude(AcList *l, const cJSON *msg);
/* Codex's `skills/list` result: 1 if the list changed */
int ac_from_codex(AcList *l, const cJSON *result);
/* Up to max matches for q (without its "/"), into idx; how many */
int ac_match(const AcList *l, const char *q, int *idx, int max);
/* Is name one of them? (its index, or -1) */
int ac_find(const AcList *l, const char *name);

#endif
