/* c3code work: agent teams across agents (roadmap 18a; race steps, on work/sched_core: 18c), portable. One goal split into tasks, each with an agent (Claude
 * for the refactor, Codex for the tests...) and the tasks it waits for. Each task runs in its own worktree; when it
 * finishes, its work is committed and lands on the team's branch (in the team's own worktree), and the tasks after it
 * start from there, with the work before them in place. A task that fails, or doesn't land (a conflict), stops the tasks
 * after it. At the end the team's branch merges into the project. This is the plan (from a planner agent or written by
 * hand), which task starts next, landing, the graph, and saving it; the front end runs the agents. */
#ifndef C3_TEAM_CORE_H
#define C3_TEAM_CORE_H
#include <stddef.h>
#include "cJSON.h"
#include "work/sched_core.h"

#define TEAM_TASKS 16
#define TEAM_AFTER SCHED_AFTER
#define TEAM_RACERS 4
/* a task's states: work/sched_core's (the batch's are the same) */
enum { TK_WAITING = SK_WAITING, TK_RUNNING = SK_RUNNING, TK_DONE = SK_DONE, TK_FAILED = SK_FAILED, TK_STOPPED = SK_STOPPED,
       TK_BLOCKED = SK_BLOCKED, TK_LANDING = SK_LANDING, TK_CONFLICT = SK_CONFLICT, TK_JUDGING = SK_JUDGING };
/* a race step's attempt: an agent trying the task in its own worktree (state: waiting, running, done, failed) */
typedef struct { char agent[16], uid[40], path[1024], branch[96]; int state; } TeamAttempt;
typedef struct {
    SCHED_NODE;                  /* the scheduler's (work/sched_core): state, key (how the plan names it), after (the tasks
                                    it waits for), uid (its thread), note (what happened: why it failed, the merge's words) */
    char title[160], agent[16];  /* agent: "claude", "codex"... (a race step's: its first) */
    char prompt[4000];
    char path[1024], branch[96]; /* its worktree (a race step's: the winner's, once picked) */
    char agents[TEAM_RACERS][16]; int nagents;   /* more than one: a race step, each agent trying it, the judge picking */
    TeamAttempt a[TEAM_RACERS];
    int winner;                  /* a race step's pick (-1 none yet) */
    int judge_asked;             /* the front end's judge is at work (not saved: asked again after a restart) */
} TeamTask;
typedef struct {
    int active, held, parallel;  /* held: nothing new starts (stopped, or back after a restart) */
    int finished;                /* the end: 1 merged into the project, -1 not (note says why) */
    char goal[2000];
    char folder[1024];           /* the project (its top folder) */
    char base[96];               /* the branch it merges back into */
    char branch[96], path[1024]; /* the team's branch and worktree: where tasks land */
    char note[600];
    TeamTask t[TEAM_TASKS]; int n;
} Team;

void team_clear(Team *T);
/* the planner's message: the goal, the agents there are; the plan in the format below */
char *team_plan_prompt(const char *goal, const char *const *agents, int nagents);
/* a plan, as text (the planner's, or yours):
 *   ## tests: Tests for the new modules
 *   agent: codex          (or "agent: claude, codex": a race step, each tries it, the judge picks)
 *   after: refactor, docs
 *   what to do (the task's prompt: the lines up to the next "## ")
 * anything before the first "## " (and code fences) is ignored. Checked: 1 to 16 tasks, names unique, "after" names
 * tasks of the plan and has no loop, agents among the ones given (none: the first). 0: err says why (T unchanged) */
int team_plan_parse(Team *T, const char *text, const char *const *agents, int nagents, char *err, size_t cap);
char *team_plan_text(const Team *T);   /* the plan, in that format (to edit; a new string) */

/* starting: the team's worktree and branch from the project's current branch; 0: err */
int team_start(Team *T, const char *folder, const char *goal, int parallel, char sep, unsigned long salt, char *err, size_t cap);
int team_next(const Team *T);          /* the next task to start: its turn has come and there's room (-1: none) */
/* the task's worktree, from the team's branch (the work of the tasks before it), and its first message (a new string,
 * NULL: err; the task has failed then) */
char *team_task_begin(Team *T, int i, char sep, unsigned long salt, char *err, size_t cap);
void team_task_started(Team *T, int i, const char *uid);
/* its threads: one, or a race step's, one per agent (each in its own worktree, from the same prompt) */
int team_attempts(const Team *T, int i);
const char *team_attempt_path(const Team *T, int i, int k);
const char *team_attempt_agent(const Team *T, int i, int k);
void team_attempt_started(Team *T, int i, int k, const char *uid);
/* a race step whose attempts are done, waiting for its judge (-1 none); its question (work/race_core's, with each
 * attempt's changes; a new string); its answer: the pick (an unclear one: the first that finished well) lands, the
 * others' worktrees go. 1 landed */
int team_judging(const Team *T);
char *team_judge_prompt(Team *T, int i);
int team_judged(Team *T, int i, const char *reply);
void team_task_failed(Team *T, int i, const char *why);   /* and the tasks after it are blocked */
/* running tasks' threads: status 0 running, 1 done, 2 failed, 3 gone. Done ones land (the git work, here): committed,
 * merged into the team's branch; a conflict is aborted and stops the tasks after it. A race step's lands when one
 * attempt finished well, or waits for its judge when several did. How many changed state */
int team_reap(Team *T, int (*status)(void *ctx, const char *uid), void *ctx);
int team_land(Team *T, int i);         /* 1 landed, 0 conflict or failure (note) */
void team_stop(Team *T);               /* nothing new starts; the waiting ones are stopped */
void team_resume(Team *T);             /* the stopped ones wait again (a stopped one that had begun goes on in its worktree) */
int team_running(const Team *T);
int team_settled(const Team *T);       /* nothing running or left to start */
/* the end: the team's branch merged into the project (when something landed and the project has no uncommitted
 * changes), the worktrees removed (a failed task's branch stays, with its work). 1 merged */
int team_finish(Team *T);
void team_counts(const Team *T, int *waiting, int *running, int *done, int *failed);
const char *team_state_word(int state);   /* work/sched_core's words */
/* the live graph: a line per task, in the plan's order, with its mark (marks: 0 none, for a font without them), agent,
 * what it waits for and its state */
char *team_graph(const Team *T, int marks);
cJSON *team_to_json(const Team *T);    /* NULL: no team */
int team_from_json(Team *T, const cJSON *o);   /* back held; running ones stopped (their agents went). 0: none */

#endif
