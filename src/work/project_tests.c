/* c3code: work/project_tests.c. Proof of testing: after a turn that changed files, the project's test command runs in
 * the background, and the thread records the result next to the change summary ("Tests passed (npm test, 4.2s)", or
 * an error with the last lines, which "Ask the agent to fix this" picks up). The command is a project setting. */
#include "app/c3.h"
#include "work/done_checks.h"

/* The definition of done (work/done_checks): the repository's .c3code/done.json if it has one, else the project's test
 * command as a single check (with the messages it always had). After a turn that changed files, every check runs in the
 * background; failures can go back to the agent on their own, up to the definition's fix_rounds. */
typedef struct { int tid, legacy; char folder[MAX_PATH * 3]; DoneDef def; DoneResult r[DONE_MAX]; int failed; } DoneJob;

static void done_deliver(void *arg)   /* main thread */
{
    DoneJob *j = arg;
    Thread *t = thread_by_id(j->tid);
    if (t) {
        if (j->legacy) {   /* just the test command: as it always was */
            if (!j->failed) {
                char head[800];
                snprintf(head, sizeof head, "Tests passed (%s, %.1fs)", j->def.c[0].run, j->r[0].secs);
                log_c3(t, "info", head);
                u8_set(t->test_summary, sizeof t->test_summary, "tests passed");
            } else {
                size_t cap = strlen(j->r[0].tail) + 800;
                char *m = malloc(cap);
                snprintf(m, cap, "Tests failed (%s, exit %d, %.1fs):\n%s", j->def.c[0].run, j->r[0].code, j->r[0].secs, j->r[0].tail);
                emit_c3(t, c3_event("error", m));
                free(m);
                u8_set(t->test_summary, sizeof t->test_summary, "tests failing");
            }
        } else {
            char *sum = done_summary(&j->def, j->r);
            if (!j->failed) {
                size_t cap = strlen(sum) + 20;
                char *m = malloc(cap);
                snprintf(m, cap, "Done: %s", sum);
                log_c3(t, "info", m);
                free(m);
                u8_set(t->test_summary, sizeof t->test_summary, "done \xE2\x9C\x93");
            } else {
                size_t cap = strlen(sum) + 64;
                for (int i = 0; i < j->def.n; i++) if (j->r[i].code) cap += strlen(j->r[i].tail) + 80;
                char *m = malloc(cap);
                size_t len = (size_t)snprintf(m, cap, "Not done yet: %s\n", sum);
                for (int i = 0; i < j->def.n; i++) if (j->r[i].code) len += (size_t)snprintf(m + len, cap - len, "\n%s (exit %d):\n%s\n", j->def.c[i].name, j->r[i].code, j->r[i].tail);
                emit_c3(t, c3_event("error", m));
                free(m);
                u8_set(t->test_summary, sizeof t->test_summary, "done \xE2\x9C\x97");
                char *rep = done_report(&j->def, j->r);
                if (t->done_rounds < j->def.fix_rounds && !t->session.busy) {   /* back to the agent, on its own */
                    t->done_rounds++;
                    char note[120];
                    snprintf(note, sizeof note, "Handing the failures back to the agent (round %d of %d).", t->done_rounds, j->def.fix_rounds);
                    log_c3(t, "info", note);
                    t->done_sending = TRUE;
                    send_text(t, rep, NULL, NULL);
                    t->done_sending = FALSE;
                    free(rep);
                } else { ev_publish(EV_DONE_FAILED, t->id, rep, NULL); free(rep); }   /* rounds used up: you decide (features/done_ui.c) */
            }
            free(sum);
        }
        ev_publish(EV_CHANGED, t->id, NULL, NULL);
    }
    done_results_free(j->r, j->def.n);
    free(j);
}

static void done_worker(void *arg)
{
    DoneJob *j = arg;
    j->failed = done_run(j->folder, &j->def, "cmd.exe /d /s /c \"%s\"", j->r);
    if (!pl_post_main(done_deliver, j)) { done_results_free(j->r, j->def.n); free(j); }
}

static void on_sent_reset(const Event *e, void *ctx)   /* you wrote: the fix rounds start again */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (t && !t->done_sending) t->done_rounds = 0;
}
__attribute__((constructor)) static void done_listen(void) { ev_subscribe(EV_SENT, on_sent_reset, NULL); }



void tests_after_changes(Thread *t)   /* the turn changed files: the definition of done, or the project's test command */
{
    if (t->scratch_for || t->loop_id) return;   /* loops have their own check */
    DoneJob *j = calloc(1, sizeof *j);
    j->tid = t->id;
    wchar_t top[MAX_PATH];
    if (git_toplevel_w(WT(t->folder), top)) wset(j->folder, sizeof j->folder, top);   /* from the repository's top */
    else u8_set(j->folder, sizeof j->folder, t->folder);
    int got = done_load(j->folder, &j->def);
    if (got < 0) {   /* there, but wrong: say so, and fall back */
        char m[300];
        snprintf(m, sizeof m, ".c3code/done.json can't be used: %s. Using the project's test command instead, if it has one.", j->def.error);
        log_c3(t, "error", m);
    }
    if (got != 1) {
        const char *cmd = projset_get(t, "test_command");
        if (!cmd) { free(j); return; }
        memset(&j->def, 0, sizeof j->def);
        j->def.n = 1;
        snprintf(j->def.c[0].name, sizeof j->def.c[0].name, "tests");
        snprintf(j->def.c[0].run, sizeof j->def.c[0].run, "%s", cmd);
        j->def.c[0].timeout_s = 600;
        j->legacy = 1;
    }
    pl_thread_start(done_worker, j);
}


const char *tests_guess(const wchar_t *folder)   /* a likely test command, from the project's files */
{
    static const struct { const wchar_t *file; const char *cmd; } g[] = {
        { L"package.json", "npm test" }, { L"pyproject.toml", "pytest" }, { L"pytest.ini", "pytest" }, { L"setup.py", "pytest" },
        { L"Cargo.toml", "cargo test" }, { L"go.mod", "go test ./..." }, { L"pom.xml", "mvn -q test" }, { L"build.gradle", "gradle test" },
        { L"Makefile", "make test" } };
    for (size_t i = 0; i < sizeof g / sizeof g[0]; i++) {
        wchar_t p[MAX_PATH];
        _snwprintf(p, MAX_PATH - 1, L"%ls\\%ls", folder, g[i].file);
        p[MAX_PATH - 1] = 0;
        if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) return g[i].cmd;
    }
    return "";
}
