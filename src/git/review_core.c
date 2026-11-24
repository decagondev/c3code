/* c3code git: reviewing changes (see review_core.h). */
#include "git/review_core.h"
#include "git/git_core.h"
#include "platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t blen(const char *s, size_t max) { size_t n = 0; while (n < max && s[n]) n++; return n; }   /* strlen, no further than max */
static int cmp(const void *a, const void *b) { return strcmp(((const RvChange *)a)->path, ((const RvChange *)b)->path); }

int review_path_ok(const char *p)
{
    if (!p || !*p || p[0] == '/' || p[0] == '\\' || p[0] == '-' || (p[1] == ':' && p[0])) return 0;
    for (const char *s = p; *s; s++) {
        if (*s == '"' || *s == '\n' || *s == '`' || *s == '$') return 0;
        if (s[0] == '.' && s[1] == '.' && (s == p || s[-1] == '/' || s[-1] == '\\') && (!s[2] || s[2] == '/' || s[2] == '\\')) return 0;
    }
    return 1;
}

int review_parse_status(const char *z, size_t len, RvChange **out)
{
    int n = 0, cap = 0;
    RvChange *v = NULL;
    for (size_t i = 0; i + 3 < len; ) {   /* "XY path\0" (renames: "R  new\0old\0") */
        char x = z[i], y = z[i + 1];
        const char *path = z + i + 3;
        size_t L = blen(path, len - i - 3);
        if (n == cap) { cap = cap ? cap * 2 : 32; v = realloc(v, (size_t)cap * sizeof *v); }
        RvChange *c = &v[n++];
        memset(c, 0, sizeof *c);
        c->x = x; c->y = y;
        c->untracked = x == '?';
        snprintf(c->path, sizeof c->path, "%.*s", (int)L, path);
        i += 3 + L + 1;
        if (x == 'R' || x == 'C') i += blen(z + i, len - i) + 1;   /* the old name */
    }
    if (n) qsort(v, (size_t)n, sizeof *v, cmp);
    *out = v;
    return n;
}

void review_apply_numstat(RvChange *c, int n, const char *z, size_t len)
{
    for (size_t i = 0; i < len; ) {   /* "add\tdel\tpath\0" ("-\t-\t" for binary files) */
        const char *rec = z + i;
        size_t L = blen(rec, len - i);
        const char *t1 = memchr(rec, '\t', L), *t2 = t1 ? memchr(t1 + 1, '\t', L - (size_t)(t1 + 1 - rec)) : NULL;
        if (t1 && t2) {
            const char *path = t2 + 1;
            for (int k = 0; k < n; k++) if (!strcmp(c[k].path, path)) {
                if (rec[0] == '-') c[k].binary = 1;
                else { c[k].add = atoi(rec); c[k].del = atoi(t1 + 1); }
            }
        }
        i += L + 1;
    }
}

static char *git_raw(const char *folder, int *code, const char *args, size_t *len)   /* output with NULs kept */
{
    static char git[1024];   /* found the way git_run finds it: Git for Windows needn't be on the PATH */
    if (!git[0] && !pl_find_program("git", git, sizeof git)) { if (code) *code = 1; if (len) *len = 0; return NULL; }
    char cmd[2400];
    snprintf(cmd, sizeof cmd, "\"%s\" -c core.quotepath=off %s", git, args);
    char *o = pl_run_len(cmd, folder, NULL, 32u << 20, 120000, code, len);
    return o;
}

int review_changes(const char *folder, RvChange **out)
{
    *out = NULL;
    char top[1024];
    if (!git_toplevel(folder, top, sizeof top)) return -1;
    int code;
    size_t len = 0;
    char *st = git_raw(top, &code, "status --porcelain=v1 -z --untracked-files=all", &len);
    if (!st || code) { free(st); return -1; }
    int n = review_parse_status(st, len, out);
    free(st);
    char *ns = git_raw(top, &code, "diff HEAD --numstat -z", &len);
    if (ns && !code) review_apply_numstat(*out, n, ns, len);
    free(ns);
    for (int i = 0; i < n; i++) if ((*out)[i].untracked) {   /* new files: count their lines */
        char p[1600];
        snprintf(p, sizeof p, "%s/%s", top, (*out)[i].path);
        size_t L = 0;
        char *b = pl_read_file(p, &L);
        int lines = 0;
        for (size_t k = 0; b && k < L; k++) { if (!b[k]) { (*out)[i].binary = 1; break; } lines += b[k] == '\n'; }
        if (b && L && b[L - 1] != '\n') lines++;
        (*out)[i].add = (*out)[i].binary ? 0 : lines;
        free(b);
    }
    return n;
}

char *review_diff(const char *folder, const char *path)
{
    if (!review_path_ok(path)) return NULL;
    char top[1024], args[1200];
    if (!git_toplevel(folder, top, sizeof top)) return NULL;
    int code;
    snprintf(args, sizeof args, "diff HEAD --no-color -- \"%s\"", path);
    char *d = git_run(top, NULL, &code, "%s", args);
    if (d && !*d) {   /* nothing tracked: a new file, shown whole */
        free(d);
        snprintf(args, sizeof args, "diff --no-color --no-index -- /dev/null \"%s\"", path);
        d = git_run(top, NULL, &code, "%s", args);
    }
    return d;
}

int review_revert(const char *folder, const char *path, char *err, size_t errcap)
{
    if (!review_path_ok(path)) { snprintf(err, errcap, "not a path in the repository"); return 0; }
    char top[1024];
    if (!git_toplevel(folder, top, sizeof top)) { snprintf(err, errcap, "not a git repository"); return 0; }
    int code;
    char *o = git_run(top, NULL, &code, "ls-files --error-unmatch -- \"%s\"", path);
    free(o);
    if (code) {   /* never committed: put back means gone */
        char p[1600];
        snprintf(p, sizeof p, "%s/%s", top, path);
        if (remove(p)) { snprintf(err, errcap, "couldn't remove %s", path); return 0; }
        return 1;
    }
    o = git_run(top, NULL, &code, "checkout HEAD -- \"%s\"", path);
    if (code) snprintf(err, errcap, "%.150s", o && *o ? o : "git couldn't put it back");
    free(o);
    return !code;
}

int review_commit(const char *folder, const char *message, char *err, size_t errcap)
{
    char top[1024];
    if (!git_toplevel(folder, top, sizeof top)) { snprintf(err, errcap, "not a git repository"); return 0; }
    if (!message || !*message) { snprintf(err, errcap, "a commit needs a message"); return 0; }
    char tmp[1100];   /* the message through a file: no quoting games */
    snprintf(tmp, sizeof tmp, "%s/.git/C3_COMMIT_MSG", top);
    if (!pl_write_file(tmp, message, strlen(message))) { snprintf(err, errcap, "couldn't write the message"); return 0; }
    int code;
    char *o = git_run(top, NULL, &code, "add -A");
    free(o);
    o = git_run(top, NULL, &code, "commit -q -F \"%s\"", tmp);
    remove(tmp);
    if (code) snprintf(err, errcap, "%.150s", o && *o ? o : "git couldn't commit");
    free(o);
    return !code;
}
