/* c3code work: everything that needs you, in one ordered list (approvals and questions first, then what isn't done,
 * errors, and replies you haven't read; oldest first within each), and quiet hours for notifications. Portable C. */
#ifndef C3_FOCUS_H
#define C3_FOCUS_H

enum { FI_APPROVAL, FI_QUESTION, FI_NOT_DONE, FI_CI_FAILING, FI_ERROR, FI_UNREAD, FI_LOST, FI_TASK_FAILED, FI_MCP };
typedef struct { int id; const char *title; int approval, question, not_done, ci_failing, error, unread; long long since;
                 int lost, task_failed, mcp; } FocusThread;   /* lost: its session couldn't be saved, so it can't be resumed (roadmap 43); task_failed: a background task failed (44); mcp: an MCP server
                                  * it was given didn't start, or needs signing in (45) */
typedef struct { int id, kind, priority; long long since; char reason[120]; } FocusItem;

/* The items for these threads (one per thread: its most pressing), most pressing first. Returns how many. */
int focus_items(const FocusThread *t, int n, FocusItem *out, int max);
/* Quiet hours "22:00-08:00" (may cross midnight): is minute-of-day m inside? 0 if spec is empty or wrong. */
int quiet_hours_now(const char *spec, int minute_of_day);
int quiet_hours_valid(const char *spec);

#endif
