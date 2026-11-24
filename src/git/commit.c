#include "app/c3.h"

/* this file's own functions */
static void commit_result_deliver(void *x);
static void commit_worker(void *arg);

/* c3code: git/commit.c. Committing, pushing and pull requests: the message's first draft, the work in the background,
 * the result, and the review-gate hook. The dialog is ui/commit_dialog.c. */

/* ---------- commit / push / pull request ---------- */

#define WM_APP_COMMIT (WM_APP + 16)


/* A first draft of the message (git/git_core's): the thread's subject, then the files with their +/- counts. */
char *commit_draft(Thread *t, BOOL staged_only)   /* shared: the dialog (ui/commit_dialog.c) starts from it; \r\n for the edit box */
{
    char *d = git_commit_draft(t->folder, t->title, staged_only), *b = NULL;
    size_t l = 0, c = 0;
    char one[2] = { 0 };
    md_add(&b, &l, &c, "");
    for (const char *p = d ? d : ""; *p; p++) { if (*p == '\n') md_add(&b, &l, &c, "\r"); one[0] = *p; md_add(&b, &l, &c, one); }
    free(d);
    return b;
}

static void commit_result_deliver(void *x) { commit_result((CommitJob *)x); }   /* on the main thread (platform/pl_post_main) */

static void commit_worker(void *arg)   /* a background thread (platform/pl_thread_start): git/git_core does it */
{
    CommitJob *j = arg;
    wchar_t gh[MAX_PATH];
    BOOL have_gh = j->action == 3 && SearchPathW(NULL, L"gh", L".exe", MAX_PATH, gh, NULL) != 0;   /* the GitHub CLI, if it's there */
    if (j->action == 3 && !have_gh) {
        wchar_t pf[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROGRAM_FILES, NULL, 0, pf))) {
            _snwprintf(gh, MAX_PATH - 1, L"%ls\\GitHub CLI\\gh.exe", pf);
            have_gh = GetFileAttributesW(gh) != INVALID_FILE_ATTRIBUTES;
        }
    }
    char *folder = wide_to_utf8(j->folder), *ghu = have_gh ? wide_to_utf8(gh) : NULL;
    GitFlowReq rq = { j->msg, j->before_commit, ghu, j->action, j->stage_all, j->skip_commit };
    GitFlowRes res;
    git_flow_run(folder ? folder : "", &rq, &res);
    free(folder);
    free(ghu);
    snprintf(j->out, sizeof j->out, "%s", res.out);
    snprintf(j->pr_url, sizeof j->pr_url, "%s", res.pr_url);
    j->ok = res.ok;
    j->pushed = res.pushed;
    if (!pl_post_main(commit_result_deliver, j)) { free(j->msg); free(j->before_commit); free(j); }
}

void worktree_pr(Thread *t)
{
    DWORD code;
    char *dirty = gitf(WT(t->folder), &code, NULL, L"status --porcelain");
    BOOL has = dirty && *dirty;
    free(dirty);
    if (has) { commit_ask(t); return; }   /* the dialog's "Commit, push & PR" covers it */
    CommitJob *j = calloc(1, sizeof *j);
    j->tid = t->id;
    j->action = 3;
    j->skip_commit = TRUE;
    j->msg = xstrdup("");
    wcsncpy(j->folder, WT(t->folder), MAX_PATH - 1);
    wcscpy(g_flash, L"Pushing\x2026");
    g_flash_tick = GetTickCount();
    pl_thread_start(commit_worker, j);
}

void (*g_commit_gate)(Thread *t, CommitJob *j);   /* a feature may look at a commit first (features/review_gate.c) */

void (*g_commit_ui)(Thread *t);   /* the commit dialog: the UI sets it (ui/commit_dialog.c) */
void commit_ask(Thread *t) { if (g_commit_ui) g_commit_ui(t); }   /* "commit first": the core asks, the UI shows the dialog */

void commit_job_start(CommitJob *j) { pl_thread_start(commit_worker, j); }   /* the commit itself, in the background */

void commit_result(CommitJob *j)
{
    if (j->pushed) ev_publish(EV_PUSHED, j->tid, NULL, NULL);   /* features may follow up (CI watching) */
    free(j->before_commit);
    Thread *t = thread_by_id(j->tid);
    if (t) {
        log_c3(t, j->ok ? "info" : "error", j->out);
        git_refresh(t, TRUE);
        if (g_reviewwin && g_review_tid == t->id) review_reload();
    }
    if (j->pr_url[0]) pl_open(j->pr_url);   /* platform */
    free(j->msg);
    free(j);
}

/* The commit dialog: message (drafted), "include all changes", then Commit / + push / + PR. */