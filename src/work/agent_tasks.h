/* c3code work: an agent's background work that outlives the turn (roadmap 44), portable. Claude Code runs subagents and
 * long commands in the background and says, as it happens and between turns too, when one starts (`task_started`),
 * how it goes (`task_progress`), how it ended (`task_notification`: completed, failed or stopped, with a summary and
 * its output file) and which are still running (`background_tasks_changed`). This reads them as one list per thread;
 * the front ends show it under the thread, and say each end. Claude Code's own housekeeping (`ambient`) is left out. */
#ifndef C3_AGENT_TASKS_H
#define C3_AGENT_TASKS_H
#include <stddef.h>

typedef struct cJSON cJSON;

enum { AT_RUNNING, AT_DONE, AT_FAILED, AT_STOPPED };
#define AT_MAX 12

typedef struct {
    char id[64], tool_use_id[96];
    char desc[200], kind[40];    /* what it is ("Run the full test suite"); the subagent's type or the task's kind */
    int state;                   /* AT_* */
    int background;              /* it went on in the background (else it's the turn's own) */
    int tool_uses; long long tokens, ms;
    char last_tool[64];
    char summary[600], output[400];   /* at its end */
    int stopping;                /* you asked it to stop (roadmap 56): until it says it ended */
} AtTask;

typedef struct { AtTask t[AT_MAX]; int n; } AtList;

enum { AT_NONE, AT_CHANGED, AT_ENDED };
/* One of Claude Code's messages: AT_NONE (not one of these, or ambient), AT_CHANGED (the list changed), or AT_ENDED (a
 * task ended: *which is its index) */
int at_apply(AtList *l, const cJSON *msg, int *which);
/* How many are running */
int at_running(const AtList *l);
/* Its end, as words: "A background task finished: Run the full test suite. 212 passed. Its output: /tmp/x.txt"; one of
 * Codex's subagents (kind "Codex subagent", roadmap 93): "A subagent finished: lint. style ok."; a command of Codex's that
 * outlived its turn (kind "Codex command", roadmap 98): "A background command finished: npm run dev. Exit code 0." */
void at_end_words(const AtTask *t, char *out, size_t cap);
/* Ended ones go (a new turn): what's still running stays */
void at_forget_ended(AtList *l);
/* You asked this one to stop (roadmap 56): its index, marked stopping, or -1 (not one that's running) */
int at_stopping(AtList *l, const char *id);

#endif
