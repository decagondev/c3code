/* c3code work: the review gate (roadmap 28), portable. Before a commit goes through, a second agent reviews the diff
 * against the project's rules (AGENTS.md); APPROVE lets it through; CHANGES, or a reply with no verdict, waits for you:
 * commit anyway, send the findings to the agent, or neither. This holds what the gate says and reads; the front end
 * runs the reviewer, holds the commit, and asks (the desktop with a dialog, c3code-server as something that needs you). */
#ifndef C3_REVIEW_GATE_H
#define C3_REVIEW_GATE_H
#include <stddef.h>

enum { RG_NONE, RG_APPROVE, RG_CHANGES };            /* the verdict: none given, approved, changes asked for */
enum { RG_ASK, RG_COMMIT, RG_SEND, RG_NEITHER };     /* what you decide (RG_ASK: not yet) */

/* is there anything to review? (a diff, or new files) */
int review_gate_needed(const char *diff, const char *untracked);
/* the reviewer's prompt (a new string): the rules, the new files, the diff, each capped; says when the diff was cut */
char *review_gate_prompt(const char *agents_md, const char *untracked, const char *diff);

typedef struct {
    int verdict;          /* RG_NONE, RG_APPROVE, RG_CHANGES */
    char *findings;       /* with CHANGES: what follows the verdict, trimmed; with none: the whole reply (a new string, or NULL) */
    int nfindings;        /* the "- file:line: ..." lines in it */
} RgVerdict;

/* the verdict: the first line that is APPROVE or CHANGES (after any narration; markdown's ** and ` around it allowed) */
void review_gate_parse(const char *reply, RgVerdict *v);
void review_gate_free(RgVerdict *v);

/* what goes in the thread when the review is in (a new string) */
char *review_gate_summary(const RgVerdict *v);
/* the message that sends the findings to the agent (a new string) */
char *review_gate_fix_message(const RgVerdict *v);
/* "commit", "send", "neither" (and a few synonyms) -> RG_COMMIT, RG_SEND, RG_NEITHER; anything else RG_ASK */
int review_gate_choice(const char *s);
const char *review_gate_choice_name(int choice);
/* what c3code says once you've decided (a static string) */
const char *review_gate_choice_said(int choice);

#endif
