/* c3code: features/plain_trial_ui.c. Does plain language help? (roadmap 27a). One task, twice, on the thread's agent,
 * each in its own worktree: the mode off on one side, on (the level you pick) on the other. When both have settled
 * (their turns over, nothing handed back still going, a few seconds quiet), c3code gathers what it measures and puts
 * work/plain_trial's report in the thread you started from: one run of each, to weigh, not a finding. */
#include "app/c3.h"
#include "work/plain_trial.h"
#include "git/risk_rules.h"
#include "work/race_core.h"

#define TRIALS 8
typedef struct { int id, base_tid, tid[2], level, quiet, reported; char *task; } Trial;   /* tid[0]: off, tid[1]: on */
static Trial g_tr[TRIALS];
static int g_ntr, g_tr_seq;

static void pt_flash(const char *m) { wchar_t *w = utf8_to_wide(m); _snwprintf(g_flash, 119, L"%ls", w ? w : L""); g_flash[119] = 0; free(w); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); }

static void pt_side(Thread *t, int level, PtSide *s)   /* what c3code measures of one side */
{
    memset(s, 0, sizeof *s);
    s->level = level;
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    for (int i = 0; i < n; i++) if (strstr(v[i], "\"c3\":\"user\"")) s->turns++;
    free(v);
    free(storage);
    s->cost = t->cost_total;
    s->has_cost = t->cost_total > 0;
    s->done = !strcmp(t->test_summary, "done \xE2\x9C\x93") || !strcmp(t->test_summary, "tests passed") ? 1 : !strcmp(t->test_summary, "done \xE2\x9C\x97") || !strcmp(t->test_summary, "tests failing") ? 0 : -1;
    s->done_rounds = t->done_rounds;
    DWORD code;
    wchar_t base[100];
    utf8_to_wbuf(t->wt_base[0] ? t->wt_base : "HEAD", base, 100);
    char *o = gitf(WT(t->folder), &code, NULL, L"diff --shortstat %ls", base);
    char *u = gitf(WT(t->folder), &code, NULL, L"ls-files --others --exclude-standard");
    race_stats_parse(o, u, &s->files, &s->add, &s->del);
    free(o);
    char *ns = gitf(WT(t->folder), &code, NULL, L"diff --name-status %ls", base);   /* the risk rules, a file at a time */
    for (char *line = ns; line && *line; ) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        char *tab = strchr(line, '\t');
        if (tab) {
            wchar_t wf[MAX_PATH];
            utf8_to_wbuf(tab + 1, wf, MAX_PATH);
            char *d = line[0] == 'D' ? NULL : gitf(WT(t->folder), &code, NULL, L"diff %ls -- \"%ls\"", base, wf);
            for (int f = risk_flags(tab + 1, d, line[0] == 'D', NULL, 0); f; f &= f - 1) s->risks++;
            free(d);
        }
        line = nl ? nl + 1 : NULL;
    }
    free(ns);
    for (char *line = u; line && *line; ) {   /* new files: their names */
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        if (*line) for (int f = risk_flags(line, NULL, 0, NULL, 0); f; f &= f - 1) s->risks++;
        line = nl ? nl + 1 : NULL;
    }
    free(u);
    char *text = thread_last_reply(t);
    if (text) {
        SteReport r;
        ste_check(text, level > PL_OFF ? level : PL_STANDARD, NULL, &r);   /* (both sides at the trial's level) */
        s->score = r.score;
        s->sentences = r.ns;
        for (int i = 0; i < r.ns; i++) { s->marked += r.s[i].nmarks > 0; s->words += r.s[i].words; }
        ste_report_free(&r);
        free(text);
    }
}

static void pt_report(Trial *T)
{
    Thread *a = thread_by_id(T->tid[0]), *b = thread_by_id(T->tid[1]), *base = thread_by_id(T->base_tid);
    if (!a || !b) { pt_flash("A side of the trial is gone: there's nothing to compare."); T->reported = 1; return; }
    PtSide off, on;
    pt_side(a, T->level, &off);
    pt_side(b, T->level, &on);
    off.level = PL_OFF;
    on.level = T->level;
    char *md = plain_trial_report(T->task, &off, &on);
    Thread *where = base ? base : b;
    emit_c3(where, c3_event("plain_trial", md));
    thread_render_all(where);
    free(md);
    T->reported = 1;
    pt_flash("Does plain language help? The trial's report is in the thread you started it from.");
}

static BOOL pt_settled(Thread *t) { return t && !t->session.busy && t->has_messages && !t->done_sending && !t->ste_handback_sent && !t->nqueue; }

static void CALLBACK pt_timer(HWND h, UINT m, UINT_PTR id, DWORD now)   /* both sides quiet for a few seconds: the report */
{
    (void)h; (void)m; (void)id; (void)now;
    for (int i = 0; i < g_ntr; i++) {
        Trial *T = &g_tr[i];
        if (T->reported) continue;
        T->quiet = pt_settled(thread_by_id(T->tid[0])) && pt_settled(thread_by_id(T->tid[1])) ? T->quiet + 1 : 0;
        if (T->quiet >= 3) pt_report(T);
    }
}

static void pt_start(Thread *base)
{
    if (!base || !base->git_repo) return;
    wchar_t task[2000] = L"";
    g_prompt_ok_label = L"Choose the level";
    BOOL ok = prompt_text(L"Does plain language help?", L"The task: the agent does it twice, each in its own worktree, the mode off and on; then c3code compares them.", task, 2000);
    g_prompt_ok_label = NULL;
    if (!ok || !task[0]) return;
    HMENU mn = CreatePopupMenu();
    AppendMenuW(mn, MF_STRING, 1 + PL_LIGHT, L"&Light (4 rules)");
    AppendMenuW(mn, MF_STRING | MF_DEFAULT, 1 + PL_STANDARD, L"&Standard (10 rules)");
    AppendMenuW(mn, MF_STRING, 1 + PL_STRICT, L"S&trict (14 rules)");
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    int c = TrackPopupMenu(mn, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(mn);
    if (!c) return;
    if (g_ntr == TRIALS) { free(g_tr[0].task); memmove(g_tr, g_tr + 1, sizeof g_tr[0] * (TRIALS - 1)); g_ntr--; }
    Trial *T = &g_tr[g_ntr];
    memset(T, 0, sizeof *T);
    T->id = ++g_tr_seq;
    T->base_tid = base->id;
    T->level = c - 1;
    T->task = wide_to_utf8(task);
    const wchar_t *root = base->wt_main[0] ? WT(base->wt_main) : WT(base->folder);
    wchar_t rootc[MAX_PATH];
    wcsncpy(rootc, root, MAX_PATH - 1);
    rootc[MAX_PATH - 1] = 0;
    int prov = base->provider;
    for (int k = 0; k < 2; k++) {
        wchar_t name[80];
        _snwprintf(name, 79, L"plain trial %d %ls", T->id, k ? L"on" : L"off");
        Thread *t = worktree_thread(rootc, prov, name, FALSE);
        if (!t) { pt_flash("Couldn't make the trial's worktrees."); free(T->task); return; }
        t->plain_own = k ? T->level + 1 : PL_OFF + 1;   /* its own level, over the project's */
        t->plain_trial = T->id;
        snprintf(t->model_sel, sizeof t->model_sel, "%s", base->model_sel);
        snprintf(t->local_ep, sizeof t->local_ep, "%s", base->local_ep);
        T->tid[k] = t->id;
        send_text(t, T->task, NULL, NULL);
        snprintf(t->title, sizeof t->title, "Plain trial %d (%s): %.120s", T->id, k ? plain_level_name(T->level) : "off", T->task);
        t->named = TRUE;
    }
    g_ntr++;
    save_index();
    invalidate_chrome();
    char m[300];
    snprintf(m, sizeof m, "Plain trial %d: the task twice on %s, the mode off and %s. The report comes here when both have settled.", T->id, k_prov_names_a[prov], plain_level_name(T->level));
    log_c3(base, "info", m);
    thread_render_all(base);
    static BOOL timer;
    if (!timer) { SetTimer(g_hwnd, 0xC3EB, 2000, pt_timer); timer = TRUE; }
}

static BOOL cmd_pt_when(Thread *t) { return t && t->git_repo && !t->remote_id; }
static void cmd_pt_run(Thread *t) { pt_start(t); }
CMD(k_cmd_pt, 100, L"Plain language: does it help? Try a task both ways\x2026", L"the agent does it twice, in two worktrees, the mode off and on; then c3code compares what it measures", NULL, NULL, NULL, cmd_pt_when, cmd_pt_run)

static BOOL cmd_pt_now_when(Thread *t) { (void)t; return g_ntr > 0; }
static void cmd_pt_now_run(Thread *t) { (void)t; if (g_ntr) pt_report(&g_tr[g_ntr - 1]); }
CMD(k_cmd_pt_now, 101, L"Plain language: compare the trial now", L"the last trial's report, as things stand", NULL, NULL, NULL, cmd_pt_now_when, cmd_pt_now_run)
