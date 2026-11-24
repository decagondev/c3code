/* c3code work: handoff notes (roadmap 17), portable. One action writes a handoff for a teammate (or yourself next week):
 * what was done, the decisions, the open questions and the next steps, with links to the threads and the commits. A
 * helper agent (read-only) writes the four parts from the conversation; this is its prompt, the commits (git/git_core),
 * and the handoff itself: the parts it wrote (or what can be said without it), then the links. The front end runs the
 * helper, keeps the handoff and says where it is. */
#ifndef C3_HANDOFF_CORE_H
#define C3_HANDOFF_CORE_H
#include <stddef.h>

#define HANDOFF_THREADS 8
#define HANDOFF_COMMITS 30
typedef struct { int id; char title[200], branch[96], link[300]; } HandoffThread;   /* link: "" when it has none */
typedef struct { char sha[16], subject[200]; } HandoffCommit;
typedef struct {
    char title[200];             /* what it's about: the first thread's title */
    char author[40], recipient[40];   /* recipient "": whoever picks it up (yourself next week, say) */
    char date[16];               /* 2026-11-21 */
    char project[200];           /* the project's folder name */
    HandoffThread th[HANDOFF_THREADS]; int nth;
    HandoffCommit c[HANDOFF_COMMITS]; int nc;
} Handoff;

extern const char *const k_handoff_parts[4];   /* "What was done", "Decisions", "Open questions", "Next steps" */

void handoff_init(Handoff *h, const char *title, const char *author, const char *recipient, const char *date, const char *folder);
int handoff_add_thread(Handoff *h, int id, const char *title, const char *branch, const char *link);   /* 0 when full */
/* "%h\t%s" lines (git log) into h's commits; how many */
int handoff_commits_parse(Handoff *h, const char *log);
/* the thread's commits: base..HEAD on its own branch (a worktree's), else the ones since it started (unix seconds; 0:
 * the last week's), newest first, at most HANDOFF_COMMITS; how many */
int handoff_commits(Handoff *h, const char *folder, const char *base, long long since);
/* the helper's message: who it's for, the conversation (its last part), the commits; the four parts, nothing changed */
char *handoff_prompt(const Handoff *h, const char *conversation);
/* how many of the four parts the reply has (its "## " headings) */
int handoff_reply_parts(const char *reply);
/* the handoff (Markdown, a new string): its heading and who and when, the four parts from the reply (a part it lacks says
 * so; without any, "What was done" lists the commits), then the links */
char *handoff_compose(const Handoff *h, const char *reply);
/* "2026-11-21-fix-the-login-for-bo.md": the handoff's file name */
void handoff_file_name(const Handoff *h, char *out, size_t cap);

#endif
