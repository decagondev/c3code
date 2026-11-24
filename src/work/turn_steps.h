/* c3code work: the steps of an agent's turn, from a thread's log (for the replay). Portable C (cJSON), no platform. */
#ifndef C3_TURN_STEPS_H
#define C3_TURN_STEPS_H

enum { STEP_READ = 'r', STEP_EDIT = 'e', STEP_WRITE = 'w', STEP_COMMAND = 'c', STEP_OTHER = 't' };

typedef struct {
    int kind;                 /* STEP_* */
    char *name;               /* the tool's name as the agent called it */
    char *path;               /* the file, for reads, edits and writes (or NULL) */
    char *body;               /* an edit as a diff, a written file, a command; or the call's input */
    char *lang;               /* how to colour body ("diff", "sh", a file extension...) */
    char *result;             /* what came back (or NULL) */
    int event;                /* the log line it came from */
    char *parent;             /* the subagent it ran in (its Task call's id), or NULL */
} TurnStep;

/* The turn that contains log line `at` (or the last turn, at < 0): [*from, *to) are its lines; 0 if there's none. */
int turn_bounds(char **lines, int n, int at, int *from, int *to);

/* Its steps, in order: Claude's tool_use / tool_result blocks and c3's normalised tool / tool_result events (Codex, ACP).
 * *out is a new array (free with turn_steps_free); returns how many. */
int turn_steps(char **lines, int from, int to, TurnStep **out);
void turn_steps_free(TurnStep *s, int n);

#endif
