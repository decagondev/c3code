/* c3code: work/cross_review.h. Cross-agent review (roadmap 131; the desktop's features/cross_review before): the request
 * to the reviewing agent (the task the turn was given and its diff), and the message that sends its feedback back.
 * Portable: the desktop and c3code-server use it. */
#ifndef C3_CROSS_REVIEW_H
#define C3_CROSS_REVIEW_H

#include <stddef.h>

#define XR_DIFF_MAX 60000   /* the diff sent: its first 60 kB */

/* The request (a new string): who made the changes, the task (NULL: not recorded), the diff (cut at XR_DIFF_MAX). */
char *xr_request(const char *agent, const char *task, const char *diff);

/* The message for the thread that made the changes (a new string): the reviewer's name and its feedback. */
char *xr_feedback(const char *reviewer, const char *feedback);

#endif
