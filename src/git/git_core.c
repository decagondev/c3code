/* c3code git: running git, checkpoints and restores (see git_core.h). */
#include "git/git_core.h"
#include "core/textutil.h"
#include "platform/platform.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_ident[] = { "GIT_AUTHOR_NAME=c3code", "GIT_AUTHOR_EMAIL=c3code@localhost",
                                       "GIT_COMMITTER_NAME=c3code", "GIT_COMMITTER_EMAIL=c3code@localhost" };

char *git_run(const char *cwd, const char *const *env, int *code, const char *fmt, ...)
{
    if (code) *code = 1;
    static char git[1024];
    if (!git[0] && !pl_find_program("git", git, sizeof git)) return NULL;
    char args[4096], cmd[4096 + 1100];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(args, sizeof args, fmt, ap);
    va_end(ap);
    snprintf(cmd, sizeof cmd, "\"%s\" -c core.quotepath=off %s", git, args);
    int c = 1;
    char *out = pl_run(cmd, cwd, env, 32u << 20, 120000, &c);
    if (code) *code = c;
    return out;
}

static void to_native(char *p) { char s = pl_sep(); for (; *p; p++) if (*p == '/' || *p == '\\') *p = s; }
static void chomp(char *s) { char *nl = strpbrk(s, "\r\n"); if (nl) *nl = 0; }

int git_toplevel(const char *folder, char *top, size_t cap)
{
    int code;
    char *o = git_run(folder, NULL, &code, "rev-parse --show-toplevel");
    int ok = o && code == 0;
    if (ok) { chomp(o); snprintf(top, cap, "%s", o); to_native(top); }
    free(o);
    return ok;
}

int git_first_hash(const char *s, char *out)
{
    for (const char *p = s; p && *p; p++) {
        int n = 0;
        while (isxdigit((unsigned char)p[n])) n++;
        if (n == 40 && (p == s || !isxdigit((unsigned char)p[-1]))) { memcpy(out, p, 40); out[40] = 0; return 1; }
        if (n) p += n - 1;
    }
    return 0;
}

static int is_abs(const char *p) { return p[0] == '/' || p[0] == '\\' || (p[0] && p[1] == ':'); }

int git_checkpoint(const char *folder, char *commit)
{
    char top[1024], tmp[1100], idx[2200], envv[1200];
    commit[0] = 0;
    if (!git_toplevel(folder, top, sizeof top)) return 0;
    pl_temp_path("c3ckpt", ".idx", tmp, sizeof tmp);
    int code;
    char *o = git_run(top, NULL, &code, "rev-parse --git-path index");   /* start from the real index: its stat cache keeps add -A fast */
    if (o && code == 0) {
        chomp(o);
        if (is_abs(o)) snprintf(idx, sizeof idx, "%s", o); else snprintf(idx, sizeof idx, "%s%c%s", top, pl_sep(), o);
        to_native(idx);
        pl_copy_file(idx, tmp);
    }
    free(o);
    snprintf(envv, sizeof envv, "GIT_INDEX_FILE=%s", tmp);
    const char *const env[] = { envv, k_ident[0], k_ident[1], k_ident[2], k_ident[3], NULL };
    int ok = 0;
    free(git_run(top, env, &code, "add -A"));
    char tree[48];
    o = git_run(top, env, &code, "write-tree");
    if (o && code == 0 && git_first_hash(o, tree)) {
        free(o);
        char parent[48] = "";
        o = git_run(top, NULL, &code, "rev-parse -q --verify HEAD");
        if (o && code == 0) git_first_hash(o, parent);
        free(o);
        o = parent[0] ? git_run(top, env, &code, "commit-tree %s -p %s -m \"c3code checkpoint\"", tree, parent)
                      : git_run(top, env, &code, "commit-tree %s -m \"c3code checkpoint\"", tree);
        if (o && code == 0 && git_first_hash(o, commit)) {
            free(git_run(top, NULL, &code, "update-ref refs/c3code/checkpoints/%s %s", commit, commit));   /* survives gc */
            ok = 1;
        }
    }
    free(o);
    pl_delete_file(tmp);
    return ok;
}

typedef struct { char **v; int n; } Lines;
static void split_lines(char *buf, Lines *L)
{
    L->v = NULL; L->n = 0;
    int cap = 0;
    for (char *p = buf; p && *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        size_t len = strlen(p);
        if (len && p[len - 1] == '\r') p[--len] = 0;
        if (len) { if (L->n == cap) { cap = cap ? cap * 2 : 256; L->v = realloc(L->v, (size_t)cap * sizeof *L->v); } L->v[L->n++] = p; }
        if (!nl) break;
        p = nl + 1;
    }
}
static int cmp_s(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

int git_restore(const char *folder, const char *commit, char *redo, int *removed, char *err, size_t errcap)
{
    char top[1024], tmp[1100], envv[1200];
    *removed = 0;
    if (!git_toplevel(folder, top, sizeof top)) { snprintf(err, errcap, "not a git repository"); return 0; }
    if (!git_checkpoint(folder, redo)) redo[0] = 0;
    int code;
    char *ck = git_run(top, NULL, &code, "ls-tree -r --name-only %s", commit);
    if (!ck || code != 0) { snprintf(err, errcap, "the checkpoint is gone"); free(ck); return 0; }
    char *now = git_run(top, NULL, &code, "ls-files --cached --others --exclude-standard");
    pl_temp_path("c3undo", ".idx", tmp, sizeof tmp);
    snprintf(envv, sizeof envv, "GIT_INDEX_FILE=%s", tmp);
    const char *const env[] = { envv, NULL };
    free(git_run(top, env, &code, "read-tree %s", commit));
    char *co = git_run(top, env, &code, "checkout-index -a -f");
    int ok = code == 0;
    if (!ok) snprintf(err, errcap, "%.200s", co ? co : "checkout failed");
    free(co);
    pl_delete_file(tmp);
    if (ok && now) {   /* files that exist now but not in the checkpoint were created since: remove them */
        Lines a, b;
        split_lines(ck, &a);
        split_lines(now, &b);
        qsort(a.v, (size_t)a.n, sizeof *a.v, cmp_s);
        for (int i = 0; i < b.n; i++)
            if (!bsearch(&b.v[i], a.v, (size_t)a.n, sizeof *a.v, cmp_s)) {
                char full[2200];
                snprintf(full, sizeof full, "%s%c%s", top, pl_sep(), b.v[i]);
                to_native(full);
                if (pl_delete_file(full)) (*removed)++;
            }
        free(a.v);
        free(b.v);
    }
    free(ck);
    free(now);
    return ok;
}

int git_turn_summary(const char *folder, const char *before, char *after, char *line, size_t cap)
{
    line[0] = 0;
    if (after) after[0] = 0;
    char now[48];
    if (!before || !*before || !git_checkpoint(folder, now)) return -1;   /* the tree now, as a commit too: the two compare exactly */
    if (after) snprintf(after, 48, "%s", now);
    char top[1024];
    if (!git_toplevel(folder, top, sizeof top)) return -1;
    int code, files = 0, adds = 0, dels = 0;
    char *o = git_run(top, NULL, &code, "diff --numstat %s %s", before, now);
    if (!o || code != 0) { free(o); return -1; }
    for (char *l = o; *l; ) {   /* "added<TAB>deleted<TAB>path" ("-" for binary) */
        char *nl = strchr(l, '\n');
        if (nl) *nl = 0;
        if (*l) {
            files++;
            if (*l != '-') { adds += atoi(l); char *tab = strchr(l, '\t'); if (tab && tab[1] != '-') dels += atoi(tab + 1); }
        }
        if (!nl) break;
        l = nl + 1;
    }
    free(o);
    if (files) snprintf(line, cap, "%d file%s changed, +%d \xE2\x88\x92%d", files, files == 1 ? "" : "s", adds, dels);   /* the desktop's words */
    return files;
}

int git_fingerprint(const char *folder, char *out, size_t cap)   /* HEAD + status + the diff's stat: "did anything change?" */
{
    out[0] = 0;
    char top[1024];
    if (!git_toplevel(folder, top, sizeof top)) return 0;
    int code;
    char *a = git_run(top, NULL, &code, "rev-parse HEAD"), *b = git_run(top, NULL, &code, "status --porcelain"), *d = git_run(top, NULL, &code, "diff HEAD --stat");
    unsigned long long h = 1469598103934665603ULL;   /* FNV-1a, as the desktop's loops always hashed it */
    const char *parts[3] = { a, b, d };
    for (int k = 0; k < 3; k++) for (const char *q = parts[k]; q && *q; q++) { h ^= (unsigned char)*q; h *= 1099511628211ULL; }
    snprintf(out, cap, "%016llx", h);
    free(a); free(b); free(d);
    return 1;
}

/* ---- worktrees (roadmap 3f-2b-1): a thread on its own branch and folder, for the desktop and the server alike ---- */

static void first_line_of(char *s) { char *nl = s ? strpbrk(s, "\r\n") : NULL; if (nl) *nl = 0; }

int git_current_branch(const char *folder, char *out, size_t cap)   /* "main"; "" when HEAD is detached */
{
    int code;
    char *o = git_run(folder, NULL, &code, "rev-parse --abbrev-ref HEAD");
    snprintf(out, cap, "%s", o && code == 0 ? o : "");
    free(o);
    first_line_of(out);
    if (!strcmp(out, "HEAD")) out[0] = 0;
    return out[0] != 0;
}

int git_is_dirty(const char *folder)   /* uncommitted changes (new files too) */
{
    int code;
    char *o = git_run(folder, NULL, &code, "status --porcelain");
    int dirty = o && *o;
    free(o);
    return dirty;
}

int git_worktree_add(const char *folder, const char *name, char sep, unsigned long salt, char *path, size_t pcap,
                     char *branch, size_t bcap, char *base, size_t basecap, char *err, size_t errcap)
{
    return git_worktree_add_from(folder, "HEAD", name, sep, salt, path, pcap, branch, bcap, base, basecap, err, errcap);
}

int git_worktree_add_from(const char *folder, const char *from, const char *name, char sep, unsigned long salt, char *path, size_t pcap,
                          char *branch, size_t bcap, char *base, size_t basecap, char *err, size_t errcap)
{
    char top[1024];
    if (!git_toplevel(folder, top, sizeof top)) { snprintf(err, errcap, "this folder isn't in a git repository"); return 0; }
    git_current_branch(top, base, basecap);   /* detached: nothing to merge back into by name */
    char slug[64];
    tu_slugify(name ? name : "", slug, sizeof slug, salt);
    snprintf(branch, bcap, "c3/%s", slug);
    snprintf(path, pcap, "%s.worktrees%c%s", top, sep, slug);   /* beside the repository, never inside it */
    for (int k = 2; pl_exists(path) && k < 100; k++) {   /* taken: add a number */
        snprintf(path, pcap, "%s.worktrees%c%s-%d", top, sep, slug, k);
        snprintf(branch, bcap, "c3/%s-%d", slug, k);
    }
    int code;
    char *o = git_run(top, NULL, &code, "worktree add -b %s \"%s\" %s", branch, path, from && *from ? from : "HEAD");
    if (code != 0) { snprintf(err, errcap, "%.300s", o && *o ? o : "git worktree add failed"); free(o); return 0; }
    free(o);
    return 1;
}

int git_worktree_merge(const char *main_folder, const char *branch, char *msg, size_t cap, int *conflict)
{
    int code;
    if (conflict) *conflict = 0;
    char *o = git_run(main_folder, NULL, &code, "merge --no-ff --no-edit %s", branch);
    if (code != 0) {
        snprintf(msg, cap, "Merge didn't complete: %.500s", o && *o ? o : "git merge failed");
        if (conflict && o && strstr(o, "CONFLICT")) *conflict = 1;
        free(o);
        return 0;
    }
    free(o);
    char cur[96];
    git_current_branch(main_folder, cur, sizeof cur);
    snprintf(msg, cap, "Merged %s into %s.", branch, cur[0] ? cur : "the main working copy");   /* the desktop's words */
    return 1;
}

void git_worktree_remove(const char *main_folder, const char *path, const char *branch, int delete_branch)
{
    int code;
    free(git_run(main_folder, NULL, &code, "worktree remove --force \"%s\"", path));
    if (delete_branch && branch && *branch) free(git_run(main_folder, NULL, &code, "branch -D %s", branch));
    free(git_run(main_folder, NULL, &code, "worktree prune"));
}

/* ---- committing, pushing, a pull request (roadmap 3i): the desktop's words, the server's too ---- */

static void md_cat(char **b, size_t *l, size_t *c, const char *s)
{
    size_t n = strlen(s);
    if (*l + n + 1 > *c) { *c = (*l + n + 1) * 2; *b = realloc(*b, *c); }
    memcpy(*b + *l, s, n + 1);
    *l += n;
}

char *git_commit_draft(const char *folder, const char *title, int staged_only)
{
    char *b = NULL, subj[100], top[1024];
    size_t l = 0, c = 0;
    md_cat(&b, &l, &c, "");
    snprintf(subj, sizeof subj, "%.72s", title && *title && strcmp(title, "New thread") ? title : "Update files");
    if (subj[0] >= 'a' && subj[0] <= 'z') subj[0] = (char)(subj[0] - 32);
    md_cat(&b, &l, &c, subj);
    md_cat(&b, &l, &c, "\n\n");
    if (!git_toplevel(folder, top, sizeof top)) return b;
    int code;
    char *ns = git_run(top, NULL, &code, staged_only ? "diff --cached --numstat" : "diff HEAD --numstat");   /* what will be committed */
    int k = 0;
    for (char *p = ns; p && *p && k < 12; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        char *t1 = strchr(p, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
        if (t2) {
            char line[600], *cr = strchr(t2 + 1, '\r');
            if (cr) *cr = 0;
            snprintf(line, sizeof line, "- %s (+%d -%d)\n", t2 + 1, atoi(p), atoi(t1 + 1));
            md_cat(&b, &l, &c, line);
            k++;
        }
        p = nl ? nl + 1 : p + strlen(p);
    }
    free(ns);
    char *un = staged_only ? NULL : git_run(top, NULL, &code, "ls-files --others --exclude-standard");
    k = 0;
    for (char *p = un; p && *p && k < 8; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        char *cr = strchr(p, '\r');
        if (cr) *cr = 0;
        if (*p) { char line[600]; snprintf(line, sizeof line, "- %s (new)\n", p); md_cat(&b, &l, &c, line); k++; }
        p = nl ? nl + 1 : p + strlen(p);
    }
    free(un);
    return b;
}

static void tail15(const char *s, char *out, size_t cap)   /* the last 15 lines */
{
    const char *p = s + strlen(s);
    int n = 0;
    while (p > s && n < 16) { p--; if (*p == '\n') n++; }
    if (*p == '\n') p++;
    snprintf(out, cap, "%s", p);
}

static void cat_out(GitFlowRes *r, const char *fmt, const char *a)
{
    size_t L = strlen(r->out);
    snprintf(r->out + L, sizeof r->out - L, fmt, a ? a : "");
}

void git_flow_run(const char *folder, const GitFlowReq *rq, GitFlowRes *res)
{
    memset(res, 0, sizeof *res);
    char top[1024];
    int code;
    char *o;
    if (!git_toplevel(folder, top, sizeof top)) { snprintf(res->out, sizeof res->out, "not a git repository"); return; }
    if (rq->skip_commit) { snprintf(res->out, sizeof res->out, "Branch ready"); res->ok = 1; goto push; }
    if (rq->before_commit && *rq->before_commit) {   /* the project's pre-commit check must pass */
        int bc = 1;
        char *raw = pl_run_shell(rq->before_commit, top, NULL, 1 << 18, 10 * 60 * 1000, &bc);
        if (bc != 0) {
            char tl[460];
            tail15(raw ? raw : "", tl, sizeof tl);
            snprintf(res->out, sizeof res->out, "Not committed: the pre-commit check `%.150s` failed (exit %d):\n%.450s", rq->before_commit, bc, tl);
            free(raw);
            return;
        }
        free(raw);
    }
    if (rq->stage_all) free(git_run(top, NULL, &code, "add -A"));
    char tmp[1100];
    pl_temp_path("c3commit", ".txt", tmp, sizeof tmp);
    size_t ml = strlen(rq->msg ? rq->msg : ""), k = 0;
    char *m = malloc(ml + 1);
    for (const char *p = rq->msg ? rq->msg : ""; *p; p++) if (*p != '\r') m[k++] = *p;
    m[k] = 0;
    pl_write_file(tmp, m, k);
    free(m);
    o = git_run(top, NULL, &code, "commit -q -F \"%s\"", tmp);
    pl_delete_file(tmp);
    if (code != 0) {   /* no identity, nothing staged, a hook said no... */
        snprintf(res->out, sizeof res->out, "Commit failed: %.500s", o && *o ? o : "git commit returned an error");
        free(o);
        return;
    }
    free(o);
    char hash[48] = "";
    o = git_run(top, NULL, &code, "rev-parse HEAD");
    if (o) { snprintf(hash, sizeof hash, "%.40s", o); chomp(hash); }
    free(o);
    snprintf(res->out, sizeof res->out, "Committed %.7s", hash);
    res->ok = 1;
push:
    if (rq->action >= GF_PUSH) {
        o = git_run(top, NULL, &code, "push");
        if (code != 0 && o && (strstr(o, "no upstream") || strstr(o, "set-upstream"))) {   /* a new branch */
            free(o);
            o = git_run(top, NULL, &code, "push -u origin HEAD");
        }
        if (code == 0) { cat_out(res, ", pushed", NULL); res->pushed = 1; }
        else { cat_out(res, ". Push failed: %.300s", o); free(o); return; }
        free(o);
    }
    if (rq->action == GF_PR) {   /* a pull request: GitHub CLI if installed, else GitHub's compare page */
        if (rq->gh && *rq->gh) {
            char cmd[1200];
            snprintf(cmd, sizeof cmd, "\"%s\" pr create --fill", rq->gh);
            o = pl_run(cmd, top, NULL, 1 << 16, 120000, &code);
            const char *url = o ? strstr(o, "https://") : NULL;
            if (url) {
                size_t n = 0;
                while (url[n] && !isspace((unsigned char)url[n]) && n < sizeof res->pr_url - 1) { res->pr_url[n] = url[n]; n++; }
                res->pr_url[n] = 0;
                cat_out(res, ", pull request opened", NULL);
            } else cat_out(res, ". gh pr create: %.250s", o ? o : "failed");
            free(o);
        } else {
            char *url = git_run(top, NULL, &code, "remote get-url origin"), *br = git_run(top, NULL, &code, "rev-parse --abbrev-ref HEAD");
            char *gh_at = url ? strstr(url, "github.com") : NULL;
            if (gh_at && br) {
                char repo[300];
                snprintf(repo, sizeof repo, "%s", gh_at + 11);   /* "owner/repo(.git)" after github.com/ or github.com: */
                chomp(repo);
                size_t rl = strlen(repo);
                if (rl > 4 && !strcmp(repo + rl - 4, ".git")) repo[rl - 4] = 0;
                chomp(br);
                snprintf(res->pr_url, sizeof res->pr_url, "https://github.com/%.150s/compare/%.110s?expand=1", repo, br);
                cat_out(res, ", opening GitHub to create the pull request", NULL);
            } else cat_out(res, ". No GitHub remote (and no gh CLI) to open a pull request on", NULL);
            free(url);
            free(br);
        }
    }
}

static int gs_num_before(const char *out, const char *word)   /* the number just before " file", " insertion"... */
{
    const char *p = out ? strstr(out, word) : NULL;
    if (!p) return 0;
    const char *q = p;
    while (q > out && q[-1] >= '0' && q[-1] <= '9') q--;
    return q < p ? atoi(q) : 0;
}

void git_shortstat_parse(const char *out, int *files, int *add, int *del)   /* (roadmap 125: the desktop's overview and c3code-server's) */
{
    if (files) *files = gs_num_before(out, " file");
    if (add) *add = gs_num_before(out, " insertion");
    if (del) *del = gs_num_before(out, " deletion");
}
