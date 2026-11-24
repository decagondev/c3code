/* c3code git: reviewing a folder's changes, for any front end: what changed (with lines added and removed), one file's
 * diff, putting a file back, committing. Portable C on git/git_core. The parsers are separate (and unit-tested). */
#ifndef C3_REVIEW_CORE_H
#define C3_REVIEW_CORE_H
#include <stddef.h>

typedef struct { char path[512]; char x, y; int add, del, untracked, binary; } RvChange;

/* The changes since the last commit (untracked files too), sorted by path. *out is a new array; returns how many, or -1
 * if the folder isn't in a git repository. */
int review_changes(const char *folder, RvChange **out);
char *review_diff(const char *folder, const char *path);   /* the unified diff (a new string), or NULL */
int review_revert(const char *folder, const char *path, char *err, size_t errcap);   /* back as committed (new files: gone) */
int review_commit(const char *folder, const char *message, char *err, size_t errcap); /* everything, with the message */

/* The parsers: git status --porcelain=v1 -z, and git diff --numstat -z, merged. */
int review_parse_status(const char *z, size_t len, RvChange **out);
void review_apply_numstat(RvChange *c, int n, const char *z, size_t len);
int review_path_ok(const char *path);   /* inside the repository: no absolute paths, no "..", no options */

#endif
