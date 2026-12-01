/* c3code work: what a Claude step says (roadmap 82). A step is its tool's name and one detail. Most tools' input has
 * a common field that says it (a file, a command, a pattern, a path, an address, a query, a description); for those
 * that have none, the detail comes from the tool's own fields: Skill its skill, ScheduleWakeup "in 20 min: <reason>",
 * CronCreate "<cron> <prompt>", SendMessage "to <to>", TaskUpdate "#3 completed", and so on. Portable C. */
#ifndef C3_TOOL_DETAIL_H
#define C3_TOOL_DETAIL_H
#include <stddef.h>
#include "cJSON.h"

/* The tool's own detail, for the tools whose common fields don't say it: 1 and `out` filled, or 0. */
int td_own(const char *name, const cJSON *input, char *out, size_t cap);

/* A step's detail: its own (in `buf`), else the first of `keys` (NULL-ended) the input has, else NULL. */
const char *td_detail(const char *name, const cJSON *input, const char *const *keys, char *buf, size_t cap);

#endif
