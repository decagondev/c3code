#include "app/c3.h"
#include "work/loop_core.h"
#include "work/goal_core.h"
#include "work/done_checks.h"

/* this file's own functions */
static void loop_board_refresh(void);
static char *loop_prompt(Loop *L);
static void loop_start_iteration(Loop *L);
static void loop_check_result_deliver(void *x);
static void loop_check_worker(void *arg);
static BOOL reply_has_marker(Thread *t, const char *marker);
static void ralph_files(const wchar_t *folder, const char *goal);

/* c3code: work/loops.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- loops: repeat agent turns under rules, until done, stuck or a limit ---------- */

const wchar_t *k_loop_kinds[LK_COUNT] = { L"Custom loop", L"Ralph loop", L"Understand \x2192 Plan \x2192 Execute \x2192 Reflect", L"QA loop", L"Ticket triage", L"Goal" };

const wchar_t *k_loop_states[] = { L"Starting", L"Working", L"Checking", L"Paused", L"Done", L"Stuck", L"Limit reached", L"Stopped", L"Failed" };



Loop g_loops[MAX_LOOPS];
static int g_next_loop_id = 1;
HWND g_loopwin, g_loop_list;

Loop *loop_by_id(int id) { for (int i = 0; i < MAX_LOOPS; i++) if (g_loops[i].used && g_loops[i].id == id) return &g_loops[i]; return NULL; }
BOOL loop_active(const Loop *L) { return L->state == LS_STARTING || L->state == LS_RUNNING || L->state == LS_CHECKING; }
static void loop_board_refresh(void) { if (g_loop_list) InvalidateRect(g_loop_list, NULL, FALSE); if (g_loopwin) InvalidateRect(g_loopwin, NULL, FALSE); }

/* ---- the portable core (work/loop_core): the Loop's decision fields in, its changes back ---- */

static void core_from(LoopCore *c, Loop *L)
{
    memset(c, 0, sizeof *c);
    c->kind = L->kind; c->state = L->state; c->iter = L->iter; c->max_iter = L->max_iter; c->stall = L->stall; c->stall_limit = L->stall_limit;
    c->max_minutes = L->max_minutes; c->stage = L->stage; c->reflect_rounds = L->reflect_rounds; c->precheck = L->precheck; c->reverify = L->reverify;
    c->ntickets = L->ntickets; c->fresh = L->fresh; c->max_cost = L->max_cost;
    snprintf(c->marker, sizeof c->marker, "%s", L->marker);
    snprintf(c->check, sizeof c->check, "%s", L->check);
    snprintf(c->state_hash, sizeof c->state_hash, "%s", L->state_hash);
    c->last_check = L->last_check;   /* (handed over: the core frees or keeps it) */
    L->last_check = NULL;
    c->last_check_code = L->last_check_code;
}

static void core_to(Loop *L, LoopCore *c)
{
    L->state = c->state; L->stall = c->stall; L->stage = c->stage; L->reflect_rounds = c->reflect_rounds;
    L->precheck = c->precheck; L->reverify = c->reverify;
    snprintf(L->state_hash, sizeof L->state_hash, "%s", c->state_hash);
    L->last_check = c->last_check;   /* (handed back) */
    c->last_check = NULL;
    L->last_check_code = c->last_check_code;
}

void loop_finish(Loop *L, int state, const char *why)
{
    L->state = state;
    L->ended = GetTickCount();
    snprintf(L->why, sizeof L->why, "%s", why ? why : "");
    Thread *t = thread_by_id(L->tid);
    if (t) {
        char line[300];
        snprintf(line, sizeof line, "Loop %s after %d iteration%s: %s", state == LS_DONE ? "finished" : state == LS_PAUSED ? "paused" : "stopped",
                 L->iter, L->iter == 1 ? "" : "s", why ? why : "");
        log_c3(t, state == LS_DONE ? "info" : "error", line);
        set_notice(t, state == LS_DONE ? L"loop finished" : L"loop needs you");
        desktop_notify(t, state == LS_DONE ? L"loop finished" : L"loop needs you", why ? why : "");
    }
    loop_board_refresh();
}

/* The prompt for this iteration: the file (re-read every time, so you can edit it mid-loop) or the text,
 * plus what the engine knows: the iteration, the last check, and how to say "done". */


static char *loop_prompt(Loop *L)   /* the core's prompt (work/loop_core); the file re-read every time, so you can edit it mid-loop */
{
    char *base = NULL;
    if (L->kind != LK_TRIAGE && L->kind != LK_UPER && L->prompt_file[0]) {
        wchar_t full[MAX_PATH];
        _snwprintf(full, MAX_PATH - 1, L"%ls\\%ls", L->folder, L->prompt_file);
        full[MAX_PATH - 1] = 0;
        base = read_file(full, NULL);
    }
    if (L->kind == LK_GOAL && L->goal) {   /* the goal's own prompt (work/goal_core): its journal, its checks */
        free(base);
        char *f8 = wide_to_utf8(L->folder);
        static DoneDef dd;
        const char *names[DONE_MAX];
        int nn = 0;
        if (f8 && done_load(f8, &dd) == 1) for (int k = 0; k < dd.n; k++) names[nn++] = dd.c[k].name;
        free(f8);
        return goal_prompt((GoalCore *)L->goal, L->iter, names, nn, L->last_check, L->fresh);
    }
    LoopCore c;
    core_from(&c, L);
    char *p = loop_core_prompt(&c, base ? base : L->prompt ? L->prompt : "", (const char *const *)L->tickets);
    core_to(L, &c);
    free(base);
    return p;
}

static void loop_start_iteration(Loop *L)
{
    Thread *t = thread_by_id(L->tid);
    if (!t) { loop_finish(L, LS_FAILED, "its thread is gone"); return; }
    L->iter++;
    L->state = LS_RUNNING;
    char div[120];
    snprintf(div, sizeof div, "\xE2\x80\x94 Loop iteration %d%s \xE2\x80\x94", L->iter, L->fresh && L->iter > 1 ? " (fresh session)" : "");
    log_c3(t, "info", div);
    char *pr = loop_prompt(L);
    L->awaiting = TRUE;
    send_text(t, pr, NULL, NULL);
    free(pr);
    if (L->title[0]) { wset(t->title, sizeof t->title, L->title); invalidate_chrome(); }   /* keep the loop's name */
    loop_board_refresh();
}

/* Between iterations: run the check and fingerprint the git state, off the UI thread. */
#define WM_APP_LOOPCHK (WM_APP + 20)



static void loop_check_result_deliver(void *x) { loop_check_result((LoopCheck *)x); }   /* on the main thread (platform/pl_post_main) */

static void loop_check_worker(void *arg)   /* a background thread (platform/pl_thread_start) */
{
    LoopCheck *c = arg;
    c->code = -1;
    if (c->goal) {   /* a goal's check: the definition of done (work/done_checks), every check */
        char *f8 = wide_to_utf8(c->folder);
        DoneDef *dd = calloc(1, sizeof *dd);
        if (f8 && done_load(f8, dd) == 1 && dd->n) {
            DoneResult *r = calloc((size_t)dd->n, sizeof *r);
            int failed = done_run(f8, dd, "cmd.exe /d /s /c \"%s\"", r);
            char *sum = done_summary(dd, r);
            c->out = failed ? done_report(dd, r) : NULL;
            snprintf(c->summary, sizeof c->summary, "%s", sum ? sum : "");
            free(sum);
            c->code = failed;
            c->total = dd->n;
            c->passed = dd->n - failed;
            done_results_free(r, dd->n);
            free(r);
        } else c->total = 0;   /* no definition of done: the agent's word, and your own words, decide */
        free(dd);
        free(f8);
    } else if (c->check[0]) {
        wchar_t *wc = utf8_to_wide(c->check), line[1200];
        _snwprintf(line, 1199, L"cmd.exe /d /s /c \"%ls\"", wc ? wc : L"");
        line[1199] = 0;
        free(wc);
        DWORD code = 1;
        char *raw = run_capture(line, c->folder, 1 << 20, 10 * 60 * 1000, &code);
        c->out = console_to_utf8(raw ? raw : "");
        free(raw);
        c->code = (int)code;
    }
    char *f8 = wide_to_utf8(c->folder);   /* "did anything change?": the git core's, as the server's loops (git_fingerprint) */
    if (f8) { git_fingerprint(f8, c->hash, sizeof c->hash); free(f8); }
    if (!pl_post_main(loop_check_result_deliver, c)) { free(c->out); free(c); }
    return;
}

/* A loop thread's turn ended (from turn_finished). */
void loop_turn_done(Thread *t)
{
    Loop *L = loop_by_id(t->loop_id);
    if (!L || L->state != LS_RUNNING || !L->awaiting) return;   /* only the end of a turn this loop started (not a session exiting) */
    L->awaiting = FALSE;
    if (t->offer == 1) { loop_finish(L, LS_PAUSED, "the turn failed or was interrupted; resume when ready"); return; }
    L->state = LS_CHECKING;
    LoopCheck *c = calloc(1, sizeof *c);
    c->loop_id = L->id;
    wcsncpy(c->folder, L->folder, MAX_PATH - 1);
    snprintf(c->check, sizeof c->check, "%s", L->check);
    if (L->kind == LK_GOAL && L->goal) {   /* the reply's PROGRESS and MILESTONE lines, into the goal's journal */
        c->goal = 1;
        int n = 0;
        char *storage = NULL, **v = log_lines(t, &n, &storage);
        int from = n - 1;
        while (from > 0 && !line_is_user(v[from])) from--;
        char *r = n ? reply_text(v, from, n) : NULL;
        free(v);
        free(storage);
        GoalCore *g = L->goal;
        int before = g->nm;
        goal_reply(g, L->iter, r ? r : "", t->cost_total - L->cost_at_start, (long long)time(NULL));
        free(r);
        for (int k = before; k < g->nm; k++) { char m[400]; snprintf(m, sizeof m, "Milestone: %s", g->m[k].text); log_c3(t, "info", m); }
        if (g->nm > before) desktop_notify(t, L"goal milestone", g->m[g->nm - 1].text);
    }
    pl_thread_start(loop_check_worker, c);
    loop_board_refresh();
}

static BOOL reply_has_marker(Thread *t, const char *marker)
{
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *r = n ? reply_text(v, from, n) : NULL;
    BOOL yes = r && strstr(r, marker) != NULL;
    free(r);
    free(v);
    free(storage);
    return yes;
}

static void loop_recheck(Loop *L)   /* the check again, in the background */
{
    LoopCheck *again = calloc(1, sizeof *again);
    again->loop_id = L->id;
    wcsncpy(again->folder, L->folder, MAX_PATH - 1);
    snprintf(again->check, sizeof again->check, "%s", L->check);
    pl_thread_start(loop_check_worker, again);
}

void loop_check_result(LoopCheck *c)   /* the core decides (work/loop_core); this shows and does */
{
    Loop *L = loop_by_id(c->loop_id);
    Thread *t = L ? thread_by_id(L->tid) : NULL;
    if (!L || !t || L->state != LS_CHECKING) { free(c->out); free(c); return; }
    BOOL marked = L->kind == LK_GOAL && L->goal ? ((GoalCore *)L->goal)->claimed : reply_has_marker(t, L->marker), stage_marked = L->kind == LK_UPER && reply_has_marker(t, "STAGE_DONE");
    if (L->kind == LK_GOAL && L->goal && g_goal_after_checks) g_goal_after_checks(L, t, c);   /* the checks' result, the checkpoint, the report (features/goal.c, a hook) */
    double cost = t->cost_total - L->cost_at_start;
    DWORD mins = (GetTickCount() - L->started) / 60000;
    LoopCore core;
    LoopStep st;
    core_from(&core, L);
    int gcode = L->kind == LK_GOAL ? (c->total > 0 ? c->code : 0) : c->code;   /* a goal without checks: its word decides */
    loop_core_after_check(&core, gcode, L->kind == LK_GOAL ? NULL : c->out, c->hash, marked, stage_marked, cost, (int)mins, &st);
    core_to(L, &core);
    if (L->kind == LK_GOAL) { free(L->last_check); L->last_check = c->out; c->out = NULL; }   /* what failed: for the next prompt */
    free(c->out);
    free(c);
    for (int i = 0; i < st.nsay; i++) log_c3(t, st.say_error[i] ? "error" : "info", st.say[i]);
    if (st.collect) triage_collect(L, t);
    if (st.action == LA_RECHECK) { L->state = LS_CHECKING; loop_recheck(L); return; }
    if (st.action == LA_FINISH) {
        loop_finish(L, st.state, st.why);
        if (L->kind == LK_GOAL && g_goal_write_report) g_goal_write_report(L);
        if (st.plan_ready) { t->offer = 5; if (t == g_cur) update_attach_ui(); }   /* the plan: your turn */
        if (st.show_results) triage_show(L);
        return;
    }
    L->state = LS_RUNNING;
    L->want_next = TRUE;   /* the tick starts the next one (after the old session has ended, if fresh) */
    if (st.stop_session) L->want_stop_session = TRUE;
    loop_board_refresh();
}

void loop_tick(void)
{
    BOOL any = FALSE;
    for (int i = 0; i < MAX_LOOPS; i++) {
        Loop *L = &g_loops[i];
        if (!L->used || !loop_active(L)) continue;
        any = TRUE;
        Thread *t = thread_by_id(L->tid);
        if (!t) { loop_finish(L, LS_FAILED, "its thread is gone"); continue; }
        if (!L->want_next || t->session.busy) continue;
        if (L->want_stop_session) {   /* fresh context: end this session first */
            L->want_stop_session = FALSE;
            if (t->session.agent.running) { t->session.quiet_stop = TRUE; agent_stop(t); }
            t->session.id[0] = 0;
            continue;
        }
        if (t->session.agent.running && L->fresh && !t->session.id[0]) continue;   /* still exiting */
        if (!L->routed) {   /* model routing for what comes next; a running Claude restarts with it (same session) */
            L->routed = TRUE;
            if (L->kind == LK_UPER) route_apply(t, L->stage == 3 ? ROLE_QUICK : ROLE_DEEP, L->stage == 3 ? "executing plan steps" : "this stage");
            if (L->kind == LK_TRIAGE && L->iter == 0) route_apply(t, ROLE_QUICK, "triage");
        }
        if (t->session.restart_pending && t->session.agent.running) { t->session.restart_pending = FALSE; t->session.quiet_stop = TRUE; agent_stop(t); continue; }
        if (t->session.agent.running && t->session.quiet_stop) continue;   /* waiting for it to exit */
        if (L->spec) {   /* a spec loop is done when the spec is */
            SpecInfo si;
            if (spec_read(L->folder, &si) && spec_complete(&si)) { loop_finish(L, LS_DONE, "every spec item is done"); continue; }
        }
        L->want_next = FALSE;
        L->routed = FALSE;
        loop_start_iteration(L);
    }
    if (!any) KillTimer(g_hwnd, TIMER_LOOP);
    if (g_loop_list) InvalidateRect(g_loop_list, NULL, FALSE);
}

void loop_pause_resume(Loop *L)
{
    if (loop_active(L)) {
        L->want_next = FALSE;
        L->state = LS_PAUSED;
        snprintf(L->why, sizeof L->why, "paused by you");
    } else if (L->state == LS_PAUSED || L->state == LS_STUCK || L->state == LS_LIMIT) {
        if (L->kind == LK_UPER && L->stage == 2) {   /* the plan is approved */
            L->stage = 3;
            Thread *t2 = thread_by_id(L->tid);
            if (t2) { t2->offer = 0; log_c3(t2, "info", "Plan approved. Stage: Execute"); if (t2 == g_cur) update_attach_ui(); }
        }
        if (L->state == LS_LIMIT && L->max_iter && L->iter >= L->max_iter) L->max_iter += 5;   /* resuming past a limit: a few more */
        L->stall = 0;
        L->state = LS_RUNNING;
        L->want_next = TRUE;
        L->why[0] = 0;
        L->ended = 0;
        SetTimer(g_hwnd, TIMER_LOOP, 1000, NULL);
    }
    loop_board_refresh();
}

/* Ralph: PROMPT.md and fix_plan.md hold the state; every iteration starts fresh and re-reads them. */
static const char *k_ralph_prompt =
    "# Ralph loop prompt\n\n"
    "You are working in a loop. Each iteration starts with no memory of the previous ones: everything you need is in "
    "this file, in fix_plan.md, and in the code.\n\n"
    "1. Read fix_plan.md. Pick the single most important item that isn't done.\n"
    "2. Study the relevant code before changing it. Don't assume something isn't implemented: search first.\n"
    "3. Implement that one item completely. No placeholders or stubs.\n"
    "4. Run the tests or build for what you changed, and fix what you broke.\n"
    "5. Update fix_plan.md: tick the item off, and add anything new you discovered (bugs, missing pieces) as items.\n"
    "6. Commit your work with a clear message.\n\n"
    "Keep fix_plan.md short and current. If every item in it is done, say so.\n";

static void ralph_files(const wchar_t *folder, const char *goal)
{
    wchar_t pf[MAX_PATH], fp[MAX_PATH];
    _snwprintf(pf, MAX_PATH - 1, L"%ls\\PROMPT.md", folder);
    _snwprintf(fp, MAX_PATH - 1, L"%ls\\fix_plan.md", folder);
    pf[MAX_PATH - 1] = fp[MAX_PATH - 1] = 0;
    if (GetFileAttributesW(pf) == INVALID_FILE_ATTRIBUTES) {
        FILE *f = _wfopen(pf, L"wb");
        if (f) { fputs(k_ralph_prompt, f); if (goal && *goal) fprintf(f, "\n## The goal\n\n%s\n", goal); fclose(f); }
    }
    if (GetFileAttributesW(fp) == INVALID_FILE_ATTRIBUTES) {
        FILE *f = _wfopen(fp, L"wb");
        if (f) {
            fputs("# Plan\n\n", f);
            if (goal && *goal) fprintf(f, "- [ ] Break this goal into concrete items in this file, then start on the first: %s\n", goal);
            else fputs("- [ ] (add the work to do here)\n", f);
            fclose(f);
        }
    }
}

/* Start a loop in a thread (a new one, in the folder, or a worktree). */
Loop *loop_start(int kind, const wchar_t *folder, int provider, const char *goal, const char *check, int max_iter, int stall_limit,
                        BOOL fresh, BOOL worktree, const wchar_t *name)
{
    int slot = -1;
    for (int i = 0; i < MAX_LOOPS; i++) if (!g_loops[i].used || !loop_active(&g_loops[i])) { if (!g_loops[i].used || slot < 0) slot = i; if (!g_loops[i].used) break; }
    if (slot < 0) { wcscpy(g_flash, L"Too many loops running"); g_flash_tick = GetTickCount(); return NULL; }
    Loop *L = &g_loops[slot];
    free(L->prompt);
    free(L->last_check);
    if (L->goal) { goal_free(L->goal); free(L->goal); }
    memset(L, 0, sizeof *L);
    L->used = TRUE;
    L->id = g_next_loop_id++;
    L->kind = kind;
    L->max_iter = max_iter;
    L->stall_limit = stall_limit;
    L->fresh = fresh;
    L->last_check_code = -1;
    snprintf(L->check, sizeof L->check, "%s", check ? check : "");
    snprintf(L->marker, sizeof L->marker, "LOOP_DONE");
    char *un = wide_to_utf8(name);
    snprintf(L->name, sizeof L->name, "%s", un && *un ? un : "Loop");
    free(un);
    Thread *t = worktree ? worktree_thread(folder, provider, name, TRUE) : NULL;
    if (!t) {
        t = thread_new(folder, 0, provider);
        if (!t) { L->used = FALSE; return NULL; }
        folder_defaults_apply(t);
        t->provider = provider;
        tab_open(t);
    }
    wcsncpy(L->folder, WT(t->folder), MAX_PATH - 1);
    if (kind == LK_RALPH) {   /* the files are the state; the prompt is PROMPT.md */
        ralph_files(L->folder, goal);
        wcscpy(L->prompt_file, L"PROMPT.md");
    } else if (kind == LK_TRIAGE) {
        if (!triage_load(L, goal, L->folder)) {
            log_c3(t, "error", "No tickets: paste them in the goal box, or (with the GitHub CLI, gh) leave it empty to triage open issues.");
            L->used = FALSE;
            return NULL;
        }
        L->max_iter = (L->ntickets + 9) / 10;
        if (t->provider == PROV_CLAUDE || t->provider == PROV_CODEX) t->mode = 2;   /* read-only: triage changes nothing */
    } else {
        if (kind == LK_QA && (!goal || !*goal) && check && *check)   /* QA with only a test command */
            L->prompt = xstrdup("The tests are failing. Find the root cause of the failures and fix it.");
        else if (kind == LK_QA)
            L->prompt = malloc(strlen(goal ? goal : "") + 400), sprintf(L->prompt, "Check each of these acceptance criteria against the code (and the "
                        "running app if there is one). Give a table: criterion, PASS or FAIL, and the evidence. Then fix every failure.\n\nThe "
                        "acceptance criteria:\n%s", goal ? goal : "");
        else L->prompt = xstrdup(goal ? goal : "");
    }
    if (kind == LK_QA && check && *check) L->precheck = TRUE;
    L->tid = t->id;
    t->loop_id = L->id;
    static const wchar_t *k_short[LK_COUNT] = { L"Loop", L"Ralph", L"UPER", L"QA", L"Triage", L"Goal" };
    wsetf(t->title, sizeof t->title, L"%ls: %ls", k_short[kind], name);
    wcscpy(L->title, WT(t->title));
    L->started = GetTickCount();
    L->cost_at_start = t->cost_total;
    thread_select(t);
    char info[400];
    snprintf(info, sizeof info, "%s started%s%s. It stops when the agent ends a reply with LOOP_DONE%s, after %d iterations, or after %d "
             "iterations in a row that change nothing. Pause or stop it from the Loops board (Ctrl+K > Loops).",
             kind == LK_RALPH ? "Ralph loop (PROMPT.md + fix_plan.md, a fresh session each iteration)" : "Loop",
             L->check[0] ? ", checking with " : "", L->check[0] ? L->check : "", L->check[0] ? " and the check passes" : "", max_iter, stall_limit);
    if (kind == LK_GOAL) snprintf(info, sizeof info, "Goal started, in its own worktree: a turn at a time, the project's definition of done after each, a checkpoint "
                                  "(a commit) after each turn that changed something. It stops when the agent says GOAL DONE and the checks pass, or at its "
                                  "budget, its time, %d turns, or %d turns in a row that change nothing.", max_iter, stall_limit);
    else if (kind == LK_UPER) snprintf(info, sizeof info, "Understand \xE2\x86\x92 Plan \xE2\x86\x92 Execute \xE2\x86\x92 Reflect started. It pauses after Plan for you to review PLAN.md.");
    else if (kind == LK_QA) snprintf(info, sizeof info, "QA loop started%s%s.", L->check[0] ? ": fixing until this passes: " : " (acceptance criteria)", L->check);
    else if (kind == LK_TRIAGE) snprintf(info, sizeof info, "Triaging %d ticket%s, ten at a time, without changing files.", L->ntickets, L->ntickets == 1 ? "" : "s");
    log_c3(t, "info", info);
    L->state = LS_STARTING;
    L->want_next = TRUE;
    if (kind == LK_UPER) log_c3(t, "info", "Stage: Understand");
    if (L->precheck) {   /* QA: run the tests before anything else */
        L->want_next = FALSE;
        L->state = LS_CHECKING;
        LoopCheck *c = calloc(1, sizeof *c);
        c->loop_id = L->id;
        wcsncpy(c->folder, L->folder, MAX_PATH - 1);
        snprintf(c->check, sizeof c->check, "%s", L->check);
        pl_thread_start(loop_check_worker, c);
    }
    SetTimer(g_hwnd, TIMER_LOOP, 1000, NULL);
    save_index();
    invalidate_chrome();
    return L;
}

/* ---------- surviving a restart: active loops are saved with the settings, and come back paused ---------- */

static cJSON *wstr(const wchar_t *w) { char *u = wide_to_utf8(w ? w : L""); cJSON *j = cJSON_CreateString(u ? u : ""); free(u); return j; }

cJSON *loops_to_json(void)
{
    cJSON *a = cJSON_CreateArray();
    for (int i = 0; i < MAX_LOOPS; i++) {
        Loop *L = &g_loops[i];
        if (!L->used || !(loop_active(L) || L->state == LS_PAUSED)) continue;   /* running or paused; finished loops stay in the history */
        Thread *t = thread_by_id(L->tid);
        if (!t) continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "thread", t->uid);
        cJSON_AddNumberToObject(o, "kind", L->kind);
        cJSON_AddNumberToObject(o, "iter", L->iter);
        cJSON_AddNumberToObject(o, "max_iter", L->max_iter);
        cJSON_AddNumberToObject(o, "stall", L->stall);
        cJSON_AddNumberToObject(o, "stall_limit", L->stall_limit);
        cJSON_AddNumberToObject(o, "max_minutes", L->max_minutes);
        cJSON_AddNumberToObject(o, "stage", L->stage);
        cJSON_AddBoolToObject(o, "fresh", L->fresh);
        cJSON_AddNumberToObject(o, "max_cost", L->max_cost);
        cJSON_AddNumberToObject(o, "cost_so_far", t->cost_total - L->cost_at_start);
        cJSON_AddNumberToObject(o, "elapsed_s", (double)((GetTickCount() - L->started) / 1000));
        cJSON_AddStringToObject(o, "name", L->name);
        cJSON_AddStringToObject(o, "marker", L->marker);
        if (L->prompt) cJSON_AddStringToObject(o, "prompt", L->prompt);
        cJSON_AddItemToObject(o, "prompt_file", wstr(L->prompt_file));
        cJSON_AddItemToObject(o, "folder", wstr(L->folder));
        cJSON_AddItemToObject(o, "title", wstr(L->title));
        cJSON_AddStringToObject(o, "check", L->check);
        cJSON_AddNumberToObject(o, "last_check_code", L->last_check_code);
        cJSON_AddStringToObject(o, "state_hash", L->state_hash);
        cJSON_AddNumberToObject(o, "reflect_rounds", L->reflect_rounds);
        cJSON_AddBoolToObject(o, "precheck", L->precheck);
        cJSON_AddNumberToObject(o, "reverify", L->reverify);
        if (L->spec) cJSON_AddBoolToObject(o, "spec", 1);
        if (L->goal) { cJSON_AddItemToObject(o, "goal", goal_to_json(L->goal)); cJSON_AddItemToObject(o, "report", wstr(L->report)); cJSON_AddBoolToObject(o, "was_running", loop_active(L)); }
        if (L->ntickets) {
            cJSON *tk = cJSON_AddArrayToObject(o, "tickets"), *rs = cJSON_AddArrayToObject(o, "results");
            for (int k = 0; k < L->ntickets; k++) cJSON_AddItemToArray(tk, cJSON_CreateString(L->tickets[k]));
            for (int k = 0; k < L->nresults; k++) cJSON_AddItemToArray(rs, cJSON_CreateString(L->results[k]));
        }
        cJSON_AddItemToArray(a, o);
    }
    return a;
}

static const char *gs(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : ""; }
static double gn(const cJSON *o, const char *k) { double d = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, k)); return d == d ? d : 0; }

void loops_from_json(const cJSON *a)   /* after the threads are loaded: each loop paused, with the reason */
{
    const cJSON *o;
    int restored = 0;
    cJSON_ArrayForEach(o, a) {
        Thread *t = thread_by_uid(gs(o, "thread"));
        int slot = -1;
        for (int i = 0; i < MAX_LOOPS && slot < 0; i++) if (!g_loops[i].used) slot = i;
        if (!t || slot < 0) continue;
        Loop *L = &g_loops[slot];
        memset(L, 0, sizeof *L);
        L->used = TRUE;
        L->id = g_next_loop_id++;
        L->tid = t->id;
        L->kind = (int)gn(o, "kind");
        L->iter = (int)gn(o, "iter"); L->max_iter = (int)gn(o, "max_iter");
        L->stall = (int)gn(o, "stall"); L->stall_limit = (int)gn(o, "stall_limit");
        L->max_minutes = (int)gn(o, "max_minutes"); L->stage = (int)gn(o, "stage");
        L->fresh = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "fresh"));
        L->max_cost = gn(o, "max_cost");
        L->cost_at_start = t->cost_total - gn(o, "cost_so_far");
        L->started = GetTickCount() - (DWORD)(gn(o, "elapsed_s") * 1000);
        snprintf(L->name, sizeof L->name, "%s", gs(o, "name"));
        snprintf(L->marker, sizeof L->marker, "%s", gs(o, "marker"));
        if (*gs(o, "prompt")) L->prompt = xstrdup(gs(o, "prompt"));
        utf8_to_wbuf(gs(o, "prompt_file"), L->prompt_file, MAX_PATH);
        utf8_to_wbuf(gs(o, "folder"), L->folder, MAX_PATH);
        utf8_to_wbuf(gs(o, "title"), L->title, 128);
        snprintf(L->check, sizeof L->check, "%s", gs(o, "check"));
        L->last_check_code = (int)gn(o, "last_check_code");
        snprintf(L->state_hash, sizeof L->state_hash, "%s", gs(o, "state_hash"));
        L->reflect_rounds = (int)gn(o, "reflect_rounds");
        L->precheck = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "precheck"));
        L->reverify = (int)gn(o, "reverify");
        L->spec = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "spec"));
        const cJSON *x;
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "tickets")) if (cJSON_IsString(x)) {
            L->tickets = realloc(L->tickets, (size_t)(L->ntickets + 1) * sizeof *L->tickets); L->tickets[L->ntickets++] = xstrdup(x->valuestring); }
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "results")) if (cJSON_IsString(x)) {
            L->results = realloc(L->results, (size_t)(L->nresults + 1) * sizeof *L->results); L->results[L->nresults++] = xstrdup(x->valuestring); }
        L->state = LS_PAUSED;   /* never silently: you say when it goes on */
        snprintf(L->why, sizeof L->why, "c3code was restarted");
        t->loop_id = L->id;
        const cJSON *gj = cJSON_GetObjectItemCaseSensitive(o, "goal");
        if (L->kind == LK_GOAL && gj) {   /* a goal goes on by itself: it was meant to run for hours or days */
            GoalCore *g = calloc(1, sizeof *g);
            if (goal_from_json(g, gj)) L->goal = g; else free(g);
            utf8_to_wbuf(gs(o, "report"), L->report, MAX_PATH);
            L->last_check_code = -1;
            if (L->goal && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "was_running"))) {
                L->state = LS_RUNNING;
                L->want_next = TRUE;
                L->why[0] = 0;
                char m[300];
                snprintf(m, sizeof m, "Goal \"%s\" goes on after the restart, in a fresh session: its journal says where it stands.", L->name);
                log_c3(t, "info", m);
                t->session.id[0] = 0;
                SetTimer(g_hwnd, TIMER_LOOP, 1000, NULL);
                continue;
            }
        }
        char m[200];
        snprintf(m, sizeof m, "Loop \"%s\" paused: c3code was restarted. Resume it from the Loops board, or with the button below.", L->name);
        log_c3(t, "info", m);
        t->offer = 5;   /* the loop's own chip: resume */
        restored++;
    }
    if (restored) {
        _snwprintf(g_flash, 119, L"%d loop%ls paused by the restart: resume from the Loops board", restored, restored == 1 ? L"" : L"s");
        g_flash_tick = GetTickCount();
    }
}
