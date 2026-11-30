/* c3code work: rewinding a thread to before a message: which turn it's in, that turn's checkpoint (the files then),
 * request and the agent's own ids for it (to resume part-way, roadmap 67), and the conversation before it as compact
 * context for a fresh session, when it can't. Portable C (work/turn_steps' turns, cJSON). */
#ifndef C3_REWIND_H
#define C3_REWIND_H
#include <stddef.h>

typedef struct { int from;            /* the turn's first log line (its request): the new thread keeps lines before it */
                 char commit[48];     /* the checkpoint at its start (empty if none was taken) */
                 char *request;       /* what you asked then (a new string), to ask again or change */
                 char session[128], before[64], prompt[64], turn[128]; } RewindPoint;   /* the agent's own ids for that turn, if they were kept (roadmap 67): its session; Claude Code's last entry before the turn and the turn's prompt; Codex's turn */   /* what you asked then (a new string), to ask again or change */

/* The turn containing log line at; 0 if there's no turn there. */
int rewind_point(char **lines, int n, int at, RewindPoint *out);
/* The conversation before line upto: your messages and the agent's replies (no tool chatter), the latest kept when it's
 * longer than cap bytes. A new string, or NULL if there was nothing before. */
char *rewind_context(char **lines, int upto, size_t cap);
void rewind_free(RewindPoint *p);
/* Claude Code's answer to rewind_files (its RewindFilesResult, roadmap 71), in words: for the question (dry run: which files
 * would go back), or done (which went back). 1 if it can (or did), 0 if not (out says why). */
int rewind_files_words(const char *result_json, int dry_run, char *out, size_t cap);

#endif
