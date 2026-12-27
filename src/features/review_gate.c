/* c3code: features/review_gate.c. The review gate: before a commit goes through, a second agent reviews the diff against
 * AGENTS.md; APPROVE lets it through, CHANGES shows the findings (commit anyway, send them to the agent, or neither). What it
 * says and reads is work/review_gate's (portable, shared with c3code-server); this runs the reviewer and asks. */
#include "app/c3.h"
#include "work/review_gate.h"
#include "work/review_findings.h"

typedef struct { int helper, tid; CommitJob *job; } GatePending;
static GatePending g_gate[8];
static int g_ngate;

static void gate_done(Thread *sc);

static void gate_start(Thread *t, CommitJob *j)   /* the commit waits; a read-only reviewer reads the diff */
{
    DWORD code;
    char *diff = gitf(j->folder, &code, NULL, L"diff HEAD --no-color");
    char *untracked = gitf(j->folder, &code, NULL, L"ls-files --others --exclude-standard");
    if (!review_gate_needed(diff, untracked)) { free(diff); free(untracked); commit_job_start(j); return; }   /* nothing to review */
    wchar_t path[MAX_PATH];
    _snwprintf(path, MAX_PATH - 1, L"%ls\\AGENTS.md", t->wt_main[0] ? WT(t->wt_main) : WT(t->folder));
    path[MAX_PATH - 1] = 0;
    char *agents = read_file(path, NULL);
    Thread *sc = thread_new(j->folder, t->provider == PROV_CLAUDE || t->provider == PROV_CODEX ? 2 : 0, t->provider);
    if (!sc || g_ngate == 8) { free(diff); free(untracked); free(agents); commit_job_start(j); return; }
    sc->scratch_for = t->id;
    sc->scratch_done = gate_done;
    strcpy(sc->model_sel, t->model_sel);
    const char *dm = route_model(sc->provider, ROLE_DEEP);
    if (dm) snprintf(sc->model_sel, sizeof sc->model_sel, "%s", dm);
    char *pr = review_gate_prompt(agents, untracked, diff);   /* work/review_gate */
    static const char *as = "\nWith CHANGES, give the problems not as that list but as JSON after the first line. ";
    size_t cap = strlen(pr) + strlen(as) + strlen(rf_reply_shape()) + 1;
    char *both = malloc(cap);
    snprintf(both, cap, "%s%s%s", pr, as, rf_reply_shape());
    send_text(sc, both, NULL, NULL);
    free(both);
    free(pr);
    free(diff); free(untracked); free(agents);
    g_gate[g_ngate++] = (GatePending){ sc->id, t->id, j };
    log_c3(t, "info", "Review gate: another agent is reviewing the changes before they're committed\xE2\x80\xA6");
    wcscpy(g_flash, L"Reviewing before the commit\x2026");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}

static void gate_done(Thread *sc)
{
    CommitJob *j = NULL;
    int tid = 0;
    for (int i = 0; i < g_ngate; i++) if (g_gate[i].helper == sc->id) { j = g_gate[i].job; tid = g_gate[i].tid; g_gate[i] = g_gate[--g_ngate]; break; }
    int n = 0;
    char *storage = NULL, **v = log_lines(sc, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    Thread *t = thread_by_id(tid);
    sc->scratch_for = -1;   /* the helper goes away */
    PostMessageW(g_hwnd, WM_APP + 22, (WPARAM)sc->id, 0);
    if (!j) { free(reply); return; }
    if (!t) { free(j->msg); free(j->before_commit); free(j); free(reply); return; }
    RgVerdict rv;
    review_gate_parse(reply, &rv);   /* work/review_gate: the first line that says APPROVE or CHANGES (agents may narrate before it) */
    {   /* findings, kept with the thread and said as a list (roadmap 166) */
        RfReview r;
        rf_parse(reply, &r);
        if (r.n && rv.verdict == RG_CHANGES) {
            free(rv.findings);
            rv.findings = rf_markdown(&r);
            rv.nfindings = r.n;
        }
        if (r.n || rv.verdict == RG_APPROVE) findings_set(t, &r);
        rf_free(&r);
    }
    char *said = review_gate_summary(&rv);
    log_c3(t, "info", said);
    free(said);
    if (rv.verdict == RG_APPROVE) { commit_job_start(j); j = NULL; }
    else {
        wchar_t *wf = utf8_to_wide(rv.findings ? rv.findings : ""), q[2200];
        _snwprintf(q, 2199, L"%ls\n\n%.1600ls\n\nYes: commit anyway.   No: send this to the agent instead.   Cancel: neither.",
                   rv.verdict == RG_CHANGES ? L"The review found problems:" : L"The review didn't give a clear verdict:", wf ? wf : L"");
        q[2199] = 0;
        free(wf);
        int r = MessageBoxW(g_hwnd, q, L"Review before committing", MB_ICONWARNING | MB_YESNOCANCEL | MB_DEFBUTTON2);
        int c = r == IDYES ? RG_COMMIT : r == IDNO ? RG_SEND : RG_NEITHER;
        if (c != RG_SEND) log_c3(t, "info", review_gate_choice_said(c));
        if (c == RG_COMMIT) { commit_job_start(j); j = NULL; }
        else if (c == RG_SEND) {
            char *fix = review_gate_fix_message(&rv);
            if (t->session.busy) composer_set(fix); else { send_text(t, fix, NULL, NULL); findings_sent(t); }
            free(fix);
        }
    }
    if (j) { free(j->msg); free(j->before_commit); free(j); }
    review_gate_free(&rv);
    free(reply);
}

__attribute__((constructor)) static void gate_hook(void) { g_commit_gate = gate_start; }

/* the switch, per project */
static BOOL mi_gate_git(const MenuCtx *c) { return c->t && c->t->git_repo; }
static BOOL mi_gate_checked(const MenuCtx *c) { return c->t && projset_get(c->t, "review_gate"); }
static void mi_gate_run(const MenuCtx *c) { if (c->t) projset_set(c->t, "review_gate", projset_get(c->t, "review_gate") ? NULL : "yes"); }
MENU_ITEM(k_mi_gate, MENU_PROJECT, 127, L"Review with another agent before committing", NULL, NULL, mi_gate_git, mi_gate_checked, mi_gate_run)

static BOOL cmd_gate_when(Thread *t) { return t && t->git_repo; }
static const wchar_t *cmd_gate_label(Thread *t) { return t && projset_get(t, "review_gate") ? L"Turn off the review gate for this project" : L"Turn on the review gate for this project"; }
static void cmd_gate_run(Thread *t) { if (t) projset_set(t, "review_gate", projset_get(t, "review_gate") ? NULL : "yes"); }
CMD(k_cmd_gate, 55, NULL, L"a second agent reviews the diff before each commit", NULL, cmd_gate_label, NULL, cmd_gate_when, cmd_gate_run)
