/* c3code git: running git, and checkpoints (a snapshot of the working tree, restorable). Portable C on platform.h. */
#ifndef C3_GIT_CORE_H
#define C3_GIT_CORE_H
#include <stddef.h>

/* git <args> in cwd, with extra "NAME=value" environment (NULL-terminated, or NULL). printf-style args, UTF-8.
 * Returns the output (stdout + stderr; free it) or NULL if git isn't there; *code = git's exit code. */
char *git_run(const char *cwd, const char *const *env, int *code, const char *fmt, ...);

/* The repository's top folder, with native separators; 0 if folder isn't in a repository. */
int git_toplevel(const char *folder, char *top, size_t cap);

/* The first 40-hex-digit token in s (a commit or tree id) into out (41 bytes); 0 if none. */
int git_first_hash(const char *s, char *out);

/* A checkpoint: a commit of the whole working tree (tracked and untracked, not ignored files), made with a temporary
 * index, so the real index, branch, history and stash are untouched; kept alive by refs/c3code/checkpoints/<id>. */
int git_checkpoint(const char *folder, char *commit);

/* Put the working tree back to a checkpoint: its files restored, files created since removed (ignored files are left
 * alone). It checkpoints first, into redo (empty if that failed), so the restore can be undone. */
int git_restore(const char *folder, const char *commit, char *redo, int *removed, char *err, size_t errcap);

/* What a turn changed: the tree now, as a checkpoint (*after: it, for a redo), against before (the turn's start).
 * "2 files changed, +5 -1" into line; how many files (0: nothing), or -1 if it can't tell. */
int git_turn_summary(const char *folder, const char *before, char *after, char *line, size_t cap);
/* The repository's state as a short hash (HEAD, status, the diff's stat): two equal means nothing changed. 0 if not a repo. */
int git_fingerprint(const char *folder, char *out, size_t cap);

/* Worktrees: a thread on its own branch and folder (<repo>.worktrees<sep><slug>, branch c3/<slug>), and back. */
int  git_current_branch(const char *folder, char *out, size_t cap);   /* "" when detached */
int  git_is_dirty(const char *folder);
int  git_worktree_add(const char *folder, const char *name, char sep, unsigned long salt, char *path, size_t pcap,
                      char *branch, size_t bcap, char *base, size_t basecap, char *err, size_t errcap);
/* the same, its branch starting from another one (an agent team's: the tasks before it landed there); base: the folder's */
int  git_worktree_add_from(const char *folder, const char *from, const char *name, char sep, unsigned long salt, char *path, size_t pcap,
                           char *branch, size_t bcap, char *base, size_t basecap, char *err, size_t errcap);
int  git_worktree_merge(const char *main_folder, const char *branch, char *msg, size_t cap, int *conflict);   /* msg: what happened */
void git_worktree_remove(const char *main_folder, const char *path, const char *branch, int delete_branch);

/* Committing, pushing, a pull request (roadmap 3i). The message's first draft: the thread's subject, then the files with
 * their +/- counts ("\n" lines; a new string). */
char *git_commit_draft(const char *folder, const char *title, int staged_only);
enum { GF_COMMIT = 1, GF_PUSH = 2, GF_PR = 3 };   /* each does the ones before it */
typedef struct {
    const char *msg;             /* the commit message (\r dropped) */
    const char *before_commit;   /* the project's pre-commit check (a shell line), NULL for none: it must pass */
    const char *gh;              /* the GitHub CLI, NULL when there's none: then GitHub's compare page */
    int action, stage_all, skip_commit;   /* skip_commit: nothing to commit (a worktree's branch, ready) */
} GitFlowReq;
typedef struct { int ok, pushed; char out[700], pr_url[300]; } GitFlowRes;   /* out: what happened, as said to you */
void git_flow_run(const char *folder, const GitFlowReq *rq, GitFlowRes *res);   /* blocks: run it in the background */

/* git's `diff --shortstat` read (roadmap 125): files changed, lines added and removed (0 for what it doesn't say). */
void git_shortstat_parse(const char *out, int *files, int *add, int *del);

#endif
