/* c3code: features/next_steps.c. After a turn, what to do next, from what c3code already knows (no model call): failing
 * CI, open review comments, changes nobody tested, a risky change, a worktree ready to commit, the spec's next item.
 * The best one is a chip; clicking it lists them all. */
#include "app/c3.h"
#include "work/turn_steps.h"

BOOL g_next_steps = TRUE;   /* a setting */

enum { NX_CI, NX_REVIEW, NX_TESTS, NX_RISK, NX_COMMIT, NX_SPEC };
typedef struct {
    int tid;
    wchar_t folder[MAX_PATH], top[MAX_PATH];
    BOOL ci_failing, untested_turn, worktree;
    int open_comments;
    /* from the worker */
    int changed, risk;
    char risk_why[160], test_cmd[120];
    SpecInfo spec;
    BOOL has_spec;
} NextJob;

static void next_worker(void *arg);
static void next_deliver(void *arg);

static BOOL turn_ran_tests(Thread *t)   /* did any command in the last turn look like a test run? */
{
    int n = 0, from, to;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    BOOL ran = FALSE;
    if (turn_bounds(v, n, -1, &from, &to)) {
        TurnStep *s;
        int k = turn_steps(v, from, to, &s);
        static const char *words[] = { " test", "pytest", "jest", "vitest", "mocha", "rspec", "phpunit", "ctest", "go test", "cargo test", "dotnet test" };
        for (int i = 0; i < k && !ran; i++)
            if (s[i].kind == STEP_COMMAND && s[i].body)
                for (size_t w = 0; w < sizeof words / sizeof words[0] && !ran; w++) if (strstr(s[i].body, words[w])) ran = TRUE;
        turn_steps_free(s, k);
    }
    free(v);
    free(storage);
    return ran;
}

static BOOL next_after_turn(Thread *t)   /* after a turn (AFTER_TURN): what to do next */
{
    if (!g_next_steps || !t || t->scratch_for || t->loop_id || t->offer || t->session.busy || t->session.approval_id) return FALSE;
    if (t->ci_fixing) return FALSE;   /* CI watching is fixing the branch: it decides what's next */
    NextJob *j = calloc(1, sizeof *j);
    j->tid = t->id;
    wcsncpy(j->folder, WT(t->folder), MAX_PATH - 1);
    if (!git_toplevel_w(j->folder, j->top)) j->top[0] = 0;
    j->ci_failing = strstr(t->ci_summary, "failing") != NULL;
    j->open_comments = rn_count(t, "open");
    j->untested_turn = !turn_ran_tests(t);
    j->worktree = t->wt_main[0] != 0;
    pl_thread_start(next_worker, j);
    return TRUE;   /* its chip comes when the checks are done */
}

static void next_worker(void *arg)   /* the slower part: git and the spec, off the main thread */
{
    NextJob *j = arg;
    if (j->top[0]) {
        DWORD code;
        char *st = gitf(j->top, &code, NULL, L"--no-optional-locks status --porcelain");   /* never takes the index lock: a commit may be running */
        for (char *c = st; c && *c; c++) if (*c == '\n') j->changed++;
        free(st);
        if (j->changed) j->risk = risk_scan_changes(j->top, j->risk_why, sizeof j->risk_why);
    }
    const char *tc = tests_guess(j->folder);
    if (tc) u8_set(j->test_cmd, sizeof j->test_cmd, tc);
    j->has_spec = spec_read(j->folder, &j->spec) && j->spec.next_line > 0;
    pl_post_main(next_deliver, j);
}

/* The suggestions, best first, as "kind\tlabel" lines in the chip's data. */
static void next_run_kind(Thread *t, int kind)
{
    switch (kind) {
    case NX_CI: ci_check(t); break;
    case NX_REVIEW: case NX_RISK: review_open(t); break;
    case NX_COMMIT: commit_open(t); break;
    case NX_SPEC: spec_send_next(t); break;
    case NX_TESTS: {
        const char *tc = tests_guess(WT(t->folder));
        char m[300];
        snprintf(m, sizeof m, "Run the tests%s%s%s and fix anything that fails.", tc ? " (" : "", tc ? tc : "", tc ? ")" : "");
        if (t->session.busy) composer_set(m); else send_text(t, m, NULL, NULL);
        break;
    }
    }
}

static void next_offer_run(Thread *t)   /* the chip: one suggestion runs; several, a menu */
{
    if (!t->offer_data) return;
    char *data = xstrdup(t->offer_data), *lines[6];
    int n = 0;
    for (char *p = strtok(data, "\n"); p && n < 6; p = strtok(NULL, "\n")) lines[n++] = p;
    int pick = 0;
    if (n > 1) {
        HMENU m = CreatePopupMenu();
        for (int i = 0; i < n; i++) { char *tab = strchr(lines[i], '\t'); AppendMenuW(m, MF_STRING, 1 + i, WT(tab ? tab + 1 : lines[i])); }
        POINT pt;
        GetCursorPos(&pt);
        pick = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL) - 1;
        DestroyMenu(m);
    }
    if (pick >= 0 && pick < n) {
        int kind = atoi(lines[pick]);
        t->offer = 0;   /* used: the chip goes */
        free(t->offer_data);
        t->offer_data = NULL;
        if (t == g_cur) update_attach_ui();
        next_run_kind(t, kind);
    }
    free(data);
}

static void next_deliver(void *arg)
{
    NextJob *j = arg;
    Thread *t = thread_by_id(j->tid);
    if (t && !t->offer && !t->session.busy) {
        size_t cap = 1500, len = 0;
        char *data = malloc(cap);
        data[0] = 0;
        #define NX(kind, ...) do { char l_[400]; snprintf(l_, sizeof l_, __VA_ARGS__); len += (size_t)snprintf(data + len, cap - len, "%s%d\t%s", len ? "\n" : "", kind, l_); } while (0)
        if (j->ci_failing) NX(NX_CI, "Check and fix the failing CI");
        if (j->open_comments) NX(NX_REVIEW, "Address %d review comment%s", j->open_comments, j->open_comments == 1 ? "" : "s");
        if (j->changed && j->untested_turn) NX(NX_TESTS, "Run the tests%s%s%s", j->test_cmd[0] ? " (" : "", j->test_cmd, j->test_cmd[0] ? ")" : "");
        if (j->risk > 0 && j->risk_why[0]) NX(NX_RISK, "Review the risky change: %.80s", j->risk_why);
        if (j->worktree && j->changed && !j->ci_failing) NX(NX_COMMIT, "Commit and open a pull request");
        if (j->has_spec) NX(NX_SPEC, "Next in the spec: %.90s", j->spec.next);
        #undef NX
        if (len) {
            char *first = strchr(data, '\t') + 1, label[120];
            u8_set(label, sizeof label, first);
            char *nl = strchr(label, '\n');
            if (nl) *nl = 0;
            int count = 1;
            for (char *c = data; *c; c++) count += *c == '\n';
            wchar_t lab[160];
            if (count > 1) _snwprintf(lab, 159, L"\x25B8  Next: %ls  (+%d)", WT(label), count - 1);
            else _snwprintf(lab, 159, L"\x25B8  Next: %ls", WT(label));
            lab[159] = 0;
            offer_set(t, lab, next_offer_run, data);
            data = NULL;
        }
        free(data);
    }
    free(j);
}

AFTER_TURN(k_at_next, 20, next_after_turn)

static void next_save(cJSON *st) { cJSON_AddBoolToObject(st, "next_steps", g_next_steps); }
static void next_load(const cJSON *st) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(st, "next_steps"); if (cJSON_IsBool(v)) g_next_steps = cJSON_IsTrue(v); }
SETTINGS_HOOK(k_sh_next, next_save, next_load)

/* ---- its setting ---- */

static BOOL mi_next_checked(const MenuCtx *c) { (void)c; return g_next_steps; }
static void mi_next_run(const MenuCtx *c) { (void)c; g_next_steps = !g_next_steps; save_index(); }
MENU_ITEM(k_mi_next, MENU_SETTINGS, 46, L"Suggest next steps after a turn", NULL, NULL, NULL, mi_next_checked, mi_next_run)
