/* c3code: features/ci_checks.c. A pull request's CI checks: their state, and the failing logs for the agent. */
#include "app/c3.h"

/* ---------- CI checks for a thread's branch (GitHub, through gh) ---------- */

typedef struct { int tid; char folder[MAX_PATH * 3]; char *summary; char *fix; int failing, pending, passed; } CiJob;

static char *ci_failed_log(const char *folder, const char *run)   /* the failed steps' last lines */
{
    char cmd[200];
    int code;
    snprintf(cmd, sizeof cmd, "gh run view %s --log-failed", run);
    char *o = pl_run(cmd, folder, NULL, 1u << 20, 60000, &code);
    if (!o) return NULL;
    char *tail = tu_tail_lines(o, 60);
    free(o);
    return tail;
}

static void ci_worker(void *arg);
static void ci_deliver(void *arg);

void ci_check(Thread *t)   /* ask gh about this branch's pull request, in the background */
{
    if (!t) return;
    CiJob *j = calloc(1, sizeof *j);
    j->tid = t->id;
    u8_set(j->folder, sizeof j->folder, t->folder);
    log_c3(t, "info", "Checking CI for this branch\xE2\x80\xA6");
    pl_thread_start(ci_worker, j);
}

static void ci_worker(void *arg)
{
    CiJob *j = arg;
    int code;
    char *o = pl_run("gh pr checks --json name,state,bucket,link", j->folder, NULL, 1u << 20, 60000, &code);
    cJSON *arr = o ? cJSON_Parse(o) : NULL;
    if (!cJSON_IsArray(arr)) {
        char msg[400];
        snprintf(msg, sizeof msg, "CI: %.300s", o && *o ? o : "gh isn't installed or isn't signed in");
        for (char *c = msg; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
        j->summary = xstrdup(msg);
    } else {
        int pass = 0, fail = 0, pending = 0;
        char failing[600] = "", runs[2][24] = { "", "" };
        int nruns = 0;
        size_t fl = 0;
        const cJSON *c;
        cJSON_ArrayForEach(c, arr) {
            const char *b = jstr(c, "bucket"), *nm = jstr(c, "name"), *link = jstr(c, "link");
            if (b && !strcmp(b, "pass")) pass++;
            else if (b && (!strcmp(b, "fail") || !strcmp(b, "cancel"))) {
                fail++;
                fl += (size_t)snprintf(failing + fl, fl < sizeof failing ? sizeof failing - fl : 0, "%s%s", fl ? ", " : "", nm ? nm : "?");
                const char *r = link ? strstr(link, "/actions/runs/") : NULL;
                if (r && nruns < 2) {
                    char id[24];
                    snprintf(id, sizeof id, "%.*s", (int)strspn(r + 14, "0123456789"), r + 14);
                    if (id[0] && strcmp(id, runs[0])) snprintf(runs[nruns++], 24, "%s", id);
                }
            } else if (b && !strcmp(b, "pending")) pending++;
        }
        j->failing = fail; j->pending = pending; j->passed = pass;
        char msg[800];
        if (fail) snprintf(msg, sizeof msg, "CI: %d failing (%s), %d passed, %d pending", fail, failing, pass, pending);
        else if (pending) snprintf(msg, sizeof msg, "CI: %d passed, %d still running", pass, pending);
        else snprintf(msg, sizeof msg, "CI: all %d checks passed", pass);
        j->summary = xstrdup(msg);
        if (fail) {   /* the message for the agent: what failed, and the logs */
            size_t cap = 4096, len = 0;
            char *m = malloc(cap);
            len = (size_t)snprintf(m, cap, "The CI checks on this branch's pull request are failing: %s.\n", failing);
            for (int k = 0; k < nruns; k++) {
                char *log = ci_failed_log(j->folder, runs[k]);
                if (!log) continue;
                size_t need = len + strlen(log) + 120;
                if (need > cap) { cap = need * 2; m = realloc(m, cap); }
                len += (size_t)snprintf(m + len, cap - len, "\nThe end of the failed log (run %s):\n```\n%s\n```\n", runs[k], log);
                free(log);
            }
            if (len + 200 > cap) { cap = len + 200; m = realloc(m, cap); }
            snprintf(m + len, cap - len, "\nPlease find the cause, fix it, run the relevant checks locally, and tell me what it was.");
            j->fix = m;
        }
    }
    cJSON_Delete(arr);
    free(o);
    pl_post_main(ci_deliver, j);
}

static void ci_fix_run(Thread *t)   /* the chip: hand the failure to the agent */
{
    if (!t->offer_data) return;
    if (t->session.busy) { composer_set(t->offer_data); wcscpy(g_flash, L"The CI failure is in the message box: send it when the turn ends"); g_flash_tick = GetTickCount(); }
    else send_text(t, t->offer_data, NULL, NULL);
}

static void ci_merge_run(Thread *t);
static void ci_watch_stop(Thread *t, const char *why) { t->ci_watch = FALSE; t->ci_fixing = FALSE; if (why) log_c3(t, "info", why); }

static void ci_deliver(void *arg)   /* main thread */
{
    CiJob *j = arg;
    Thread *t = thread_by_id(j->tid);
    if (t) {
        log_c3(t, "info", j->summary);
        u8_set(t->ci_summary, sizeof t->ci_summary, j->summary);   /* for the changes overview */
        if (t->ci_watch && j->fix) {   /* watching: the agent gets the failure itself, a few times */
            if (t->ci_attempts < 3 && !t->session.busy) {
                t->ci_attempts++;
                t->ci_fixing = TRUE;
                char m[120];
                snprintf(m, sizeof m, "Watching CI: fix attempt %d of 3; c3code commits and pushes the agent's changes when its turn ends.", t->ci_attempts);
                log_c3(t, "info", m);
                send_text(t, j->fix, NULL, NULL);
            } else if (t->ci_attempts >= 3) {
                ci_watch_stop(t, "Watching CI: still failing after 3 fixes, so watching stopped. The chip hands the failure to the agent once more.");
                offer_set(t, L"\x25B8  Ask the agent to fix the failing checks", ci_fix_run, j->fix); j->fix = NULL;
            }
        } else if (j->fix) { offer_set(t, L"\x25B8  Ask the agent to fix the failing checks", ci_fix_run, j->fix); j->fix = NULL; }
        else if (t->ci_watch && j->passed && !j->pending && !j->failing) {   /* green: offer to merge */
            ci_watch_stop(t, "Watching CI: every check passed.");
            offer_set(t, L"\x25B8  Merge the pull request (squash)", ci_merge_run, NULL);
        }
        invalidate_chrome();
    }
    free(j->summary);
    free(j->fix);
    free(j);
}

/* ---- its command and menu item ---- */

static BOOL cmd_ci_when(Thread *t) { return t && t->git_repo; }
static void cmd_ci_run(Thread *t) { ci_check(t); }
CMD(k_cmd_ci, 52, L"Check CI for this branch", L"its pull request's checks; failing logs to the agent", NULL, NULL, NULL, cmd_ci_when, cmd_ci_run)

static BOOL mi_ci_git(const MenuCtx *c) { return c->t && c->t->git_repo; }
static void mi_ci_run(const MenuCtx *c) { if (c->t) ci_check(c->t); }
MENU_ITEM(k_mi_ci, MENU_PROJECT, 125, L"Check CI for this branch", NULL, NULL, mi_ci_git, NULL, mi_ci_run)

/* ---------- watching CI: fix failures (commit and push the agent's fix), then offer the merge ---------- */



static void ci_tick(HWND h, UINT m, UINT_PTR id, DWORD tm)   /* every so often: the watched branches that aren't busy */
{
    (void)h; (void)m; (void)id; (void)tm;
    BOOL any = FALSE;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (!t->ci_watch) continue;
        any = TRUE;
        if (!t->session.busy && !t->ci_fixing) ci_check(t);
    }
    if (!any) KillTimer(g_hwnd, 0xC1C1);
}

static void ci_watch_start(Thread *t)
{
    t->ci_watch = TRUE;
    t->ci_attempts = 0;
    t->ci_fixing = FALSE;
    log_c3(t, "info", "Watching CI for this branch: failing checks go to the agent (up to 3 fixes), and you'll be offered the merge when they pass.");
    SetTimer(g_hwnd, 0xC1C1, (UINT)(g_ci_watch_seconds > 0 ? g_ci_watch_seconds : 60) * 1000, (TIMERPROC)ci_tick);
    ci_check(t);
}

typedef struct { int tid; char folder[MAX_PATH * 3]; int attempt; char out[600]; } FixPush;

static void ci_fixpush_deliver(void *arg)
{
    FixPush *f = arg;
    Thread *t = thread_by_id(f->tid);
    if (t) { log_c3(t, "info", f->out); invalidate_chrome(); }
    free(f);
}

static void ci_fixpush_worker(void *arg)   /* commit and push what the agent changed (in the background) */
{
    FixPush *f = arg;
    int code;
    char *st = git_run(f->folder, NULL, &code, "status --porcelain");
    if (!st || !*st) snprintf(f->out, sizeof f->out, "Watching CI: the agent changed nothing, so there's nothing to push; checking CI again.");
    else {
        free(git_run(f->folder, NULL, &code, "add -A"));
        char *c = git_run(f->folder, NULL, &code, "commit -q -m \"Fix failing CI checks (attempt %d, by c3code)\"", f->attempt);
        int committed = code == 0;
        free(c);
        char *p = committed ? git_run(f->folder, NULL, &code, "push") : NULL;
        if (!committed) snprintf(f->out, sizeof f->out, "Watching CI: committing the fix failed.");
        else if (code != 0) snprintf(f->out, sizeof f->out, "Watching CI: the fix is committed, but the push failed: %.400s", p ? p : "");
        else snprintf(f->out, sizeof f->out, "Watching CI: the fix (attempt %d) is committed and pushed; waiting for the checks.", f->attempt);
        free(p);
    }
    free(st);
    if (!pl_post_main(ci_fixpush_deliver, f)) free(f);
}

static void ci_on_turn_done(const Event *e, void *ctx)   /* a fix turn ended: commit and push it */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t || !t->ci_fixing) return;
    t->ci_fixing = FALSE;
    if (projset_get(t, "review_gate")) { log_c3(t, "info", "Watching CI: this project reviews commits first, so commit the fix yourself (the review gate)."); commit_ask(t); return; }
    FixPush *f = calloc(1, sizeof *f);
    f->tid = t->id;
    f->attempt = t->ci_attempts;
    u8_set(f->folder, sizeof f->folder, t->folder);
    pl_thread_start(ci_fixpush_worker, f);
}

static void ci_on_pushed(const Event *e, void *ctx)   /* after a push: watch, if the project asks for it */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (t && !t->ci_watch && projset_get(t, "ci_autofix")) ci_watch_start(t);
}

__attribute__((constructor)) static void ci_listen(void) { ev_subscribe(EV_TURN_DONE, ci_on_turn_done, NULL); ev_subscribe(EV_PUSHED, ci_on_pushed, NULL); }

typedef struct { int tid; char folder[MAX_PATH * 3]; char out[600]; } MergeJob;
static void ci_merge_deliver(void *arg) { MergeJob *m = arg; Thread *t = thread_by_id(m->tid); if (t) { log_c3(t, "info", m->out); invalidate_chrome(); } free(m); }
static void ci_merge_worker(void *arg)
{
    MergeJob *m = arg;
    int code;
    char *o = pl_run("gh pr merge --squash --delete-branch", m->folder, NULL, 1u << 16, 120000, &code);
    if (code == 0) snprintf(m->out, sizeof m->out, "Merged: %.400s", o && *o ? o : "the pull request was merged");
    else snprintf(m->out, sizeof m->out, "The merge didn't go through: %.400s", o && *o ? o : "gh isn't installed or isn't signed in");
    for (char *c = m->out; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
    free(o);
    if (!pl_post_main(ci_merge_deliver, m)) free(m);
}
static void ci_merge_run(Thread *t)
{
    MergeJob *m = calloc(1, sizeof *m);
    m->tid = t->id;
    u8_set(m->folder, sizeof m->folder, t->folder);
    log_c3(t, "info", "Merging the pull request\xE2\x80\xA6");
    pl_thread_start(ci_merge_worker, m);
}

static BOOL cmd_ci_watch_when(Thread *t) { return t && t->git_repo; }
static const wchar_t *cmd_ci_watch_label(Thread *t) { return t && t->ci_watch ? L"Stop watching CI for this branch" : L"Watch CI for this branch (fix failures, then merge)"; }
static void cmd_ci_watch_run(Thread *t) { if (!t) return; if (t->ci_watch) ci_watch_stop(t, "Stopped watching CI."); else ci_watch_start(t); }
CMD(k_cmd_ci_watch, 52, NULL, L"failing checks go to the agent (up to 3 fixes, committed and pushed); the merge when they pass", NULL, cmd_ci_watch_label, NULL, cmd_ci_watch_when, cmd_ci_watch_run)

static BOOL mi_autofix_git(const MenuCtx *c) { return c->t && c->t->git_repo; }
static BOOL mi_autofix_checked(const MenuCtx *c) { return c->t && projset_get(c->t, "ci_autofix"); }
static void mi_autofix_run(const MenuCtx *c) { if (c->t) projset_set(c->t, "ci_autofix", projset_get(c->t, "ci_autofix") ? NULL : "yes"); }
MENU_ITEM(k_mi_autofix, MENU_PROJECT, 126, L"Auto-fix CI after each push", NULL, NULL, mi_autofix_git, mi_autofix_checked, mi_autofix_run)
