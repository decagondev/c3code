/* c3code work: scheduled automations, the parts that decide. Portable C, no platform headers.
 * automations.md: "## name" sections; settings (folder, agent, schedule, recipe, enabled) until "---", then the prompt. */
#ifndef C3_AUTOMATIONS_CORE_H
#define C3_AUTOMATIONS_CORE_H
#include <time.h>

typedef struct {
    char name[96], folder[520], agent[16], schedule[48], recipe[96];
    int enabled;
    char *prompt;
} Automation;

extern const char *const automations_defaults;   /* what a new automations.md starts with */

int automations_parse(const char *src, Automation *list, int max);   /* returns how many; prompts are new strings */
void automations_free(Automation *a, int n);

/* A schedule: "daily 09:00", "weekdays 09:00", "every 2h", "every 30m", "hourly". 0 if it doesn't parse. */
int sched_valid(const char *spec);

/* The most recent time the schedule asked for a run, at or before now (0 if never / invalid). */
time_t sched_last_slot(const char *spec, time_t now);

/* Due: a slot came after the last run. last_run 0 means "never seen": not due (the first slot comes later). */
int sched_due(const char *spec, time_t last_run, time_t now);

/* What the desktop and c3code-server share (roadmap 114): the message an automation sends (its prompt, and the line
 * asking for exactly automations_quiet_marker when there's nothing worth a look; a new string), whether a reply is quiet
 * (its last line is the marker), the next time the schedule asks for a run (0 if it doesn't parse), and the file with one
 * automation turned off or on (a new string; NULL if there's no such automation). */
extern const char automations_quiet_marker[];
char *automations_message(const char *body, const char *name);
int automations_quiet(const char *reply);
time_t sched_next_run(const char *spec, time_t last_run, time_t now);
char *automations_set_enabled(const char *src, const char *name, int on);
#endif
