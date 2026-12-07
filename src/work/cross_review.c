/* c3code: work/cross_review.c. Cross-agent review (roadmap 131). */
#include "work/cross_review.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *xr_request(const char *agent, const char *task, const char *diff)
{
    size_t dl = diff ? strlen(diff) : 0;
    int cut = dl > XR_DIFF_MAX;
    if (cut) { dl = XR_DIFF_MAX; while (dl && ((unsigned char)diff[dl] & 0xC0) == 0x80) dl--; }   /* (no character cut in half) */
    size_t cap = dl + (task ? strlen(task) : 0) + 1200;
    char *p = malloc(cap);
    if (!p) return NULL;
    snprintf(p, cap,
             "Please review changes that another coding agent (%s) just made in this project.\n\n"
             "The task it was given:\n%s\n\n"
             "What it changed%s:\n```diff\n%.*s\n```\n\n"
             "Look for bugs, requirements it missed, risky or unnecessary edits, and anything unfinished. Be specific "
             "(file and line), most important first, and say briefly what looks fine. Don't modify any files: only report.",
             agent ? agent : "an agent", task && *task ? task : "(not recorded)", cut ? " (truncated to the first 60 kB)" : "", (int)dl, diff ? diff : "");
    return p;
}

char *xr_feedback(const char *reviewer, const char *feedback)
{
    size_t cap = (feedback ? strlen(feedback) : 0) + 400;
    char *m = malloc(cap);
    if (!m) return NULL;
    snprintf(m, cap, "%s reviewed your last changes. Their feedback:\n\n%s\n\n"
             "Please fix the points you agree with, and tell me about any you disagree with.", reviewer ? reviewer : "Another agent", feedback ? feedback : "");
    return m;
}
