/* c3code work: a thread's other repositories (roadmap 100, 101). Up to four folders beside the thread's own, one a
 * line, that its agent works in too: Claude Code gets them as --add-dir, Codex as its thread's writable roots and
 * skills' folders (engine/agent_cmd, engine/turn), the other agents are told them in the first message. The rules for
 * attaching and removing one, and the words, shared by c3code-server (and so the remote page and c3 tui). Portable C. */
#ifndef C3_EXTRA_REPOS_H
#define C3_EXTRA_REPOS_H
#include <stddef.h>

enum { REPOS_MAX = 4 };

/* How many there are ("" or NULL: none). */
int repos_count(const char *dirs);
/* Is this folder one of them? */
int repos_has(const char *dirs, const char *dir);
/* Attach one: 1 and dirs has it at the end; 0 and why, in plain words (the thread's own folder, already there, four
 * already, none given). Whether it exists is the caller's to check. */
int repos_add(char *dirs, size_t cap, const char *folder, const char *dir, char *why, size_t wcap);
/* Remove one: 1 if it was there. */
int repos_remove(char *dirs, size_t cap, const char *dir);
/* What the thread says. added: attached (else removed); agent: "claude", "codex" or another; running: its session is. */
void repos_said(int added, const char *dir, const char *agent, int running, char *out, size_t cap);
/* Does the agent need its session started again to take them (Claude Code's --add-dir, Codex's thread config)? */
int repos_need_restart(const char *agent);
/* The first message to an agent that isn't told otherwise: the note and the text; NULL when there's none to add
 * (malloc'd). */
char *repos_first_note(const char *dirs, const char *text);

#endif
