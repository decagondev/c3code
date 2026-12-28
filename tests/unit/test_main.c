#pragma GCC diagnostic ignored "-Wmissing-field-initializers"   /* (the tests list structs positionally, leaving later fields zero) */
#define _XOPEN_SOURCE 700   /* nanosleep, for the platform tests */
/* c3code unit tests: the portable modules, built and run natively (make test). */
#include <ctype.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "core/textutil.h"
#include "core/placeholders.h"
#include "work/recipe_parse.h"
#include "work/loop_rules.h"
#include "work/triage_parse.h"
#include "work/board_rules.h"
#include "cJSON.h"
#include "text/lexer.h"
#include "core/events.h"
#include "work/turn_steps.h"
#include "text/md_html.h"
#include "work/push_req.h"
#include "work/usage_line.h"
#include "work/update_check.h"
#include "core/sha256.h"
#include "work/plugin_manifest.h"
#include "core/sse_hub.h"
#include "text/wcwidth.h"
#include "tui/keys.h"
#include "tui/screen.h"
#include "tui/widgets.h"
#include "tui/md_term.h"
#include "tui/main_screen.h"
#include "git/review_core.h"
#include "tui/keymap.h"
#include "work/done_checks.h"
#include "work/explain.h"
#include "work/rewind.h"
#include "work/sandbox_policy.h"
#include "work/context_report.h"
#include "work/plan_usage.h"
#include "work/hooks_list.h"
#include "work/win_sandbox.h"
#include "work/perm_rules.h"
#include "work/settings_edit.h"
#include "work/running_now.h"
#include "work/claude_models.h"
#include "work/fast_mode.h"
#include "work/extra_repos.h"
#include "work/saved_prompts.h"
#include "work/ci_checks.h"
#include "work/pull_reqs.h"
#include "work/thread_budget.h"
#include "work/next_steps.h"
#include "work/sharpen_brief.h"
#include "work/project_notes.h"
#include "work/agent_git.h"
#include "work/ext_import.h"
#include "work/onboarding.h"
#include "work/focus.h"
#include "work/outline.h"
#include "work/intent.h"
#include "engine/turn.h"
#include "engine/agent_cmd.h"
#include "work/loop_core.h"
#include "work/race_core.h"
#include "work/board_core.h"
#include "work/plugins_core.h"
#include "work/share_core.h"
#include "work/mirror_core.h"
#include "work/handoff_core.h"
#include "work/team_core.h"
#include "work/sched_core.h"
#include "work/goal_core.h"
#include "work/local_models.h"
#include "work/trace.h"
#include "work/trace_export.h"
#include "work/trace_view.h"
#include "work/trace_local.h"
#include "work/plain_lang.h"
#include "work/ste_check.h"
#include "work/plain_trial.h"
#include "work/review_gate.h"
#include "work/review_findings.h"
#include "work/agent_health.h"
#include "work/agent_signin.h"
#include "work/agent_limits.h"
#include "work/agent_say.h"
#include "work/agent_tasks.h"
#include "work/mcp_status.h"
#include "work/agent_commands.h"
#include "work/mcp_ask.h"
#include "work/pack_core.h"
#include "core/fuzzy.h"
#include "text/lexer.h"
#include "work/automations_core.h"
#include "core/http.h"
#include "providers/claude_stream.h"
#include "providers/codex_rpc.h"
#include "providers/acp_rpc.h"
#include "text/vt.h"
#include "git/risk_rules.h"
#include "work/spec_parse.h"
#include "work/memory_rank.h"
#include "work/linear_api.h"
#include "work/away_digest.h"
#include "work/convo_search.h"
#include "work/share_page.h"
#include "work/agent_doctor.h"
#include "work/cross_review.h"
#include "work/insights_calc.h"
#include "work/tool_detail.h"
#include "git/git_core.h"
#include "platform/platform.h"
#include <unistd.h>
#include <sys/stat.h>

static int g_run, g_failed;
#define CHECK(cond) do { g_run++; if (!(cond)) { g_failed++; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_STR(a, b) do { g_run++; const char *a_ = (a), *b_ = (b); if (strcmp(a_ ? a_ : "(null)", b_)) { g_failed++; \
    printf("  FAIL %s:%d  \"%s\" != \"%s\"\n", __FILE__, __LINE__, a_ ? a_ : "(null)", b_); } } while (0)

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
static void wait_port(int port)   /* a fake server the test started: until it answers (up to 8 s), not a fixed wait, which a loaded machine can outlast */
{
    for (int i = 0; i < 160; i++) {
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in a = { 0 };
        a.sin_family = AF_INET;
        a.sin_port = htons((unsigned short)port);
        a.sin_addr.s_addr = htonl(0x7F000001);
        int ok = fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof a) == 0;
        if (fd >= 0) close(fd);
        if (ok) return;
        struct timespec ts = { 0, 50 * 1000000 };
        nanosleep(&ts, NULL);
    }
}

static void test_textutil(void)
{
    char b[64];
    tu_slugify("Fix the login bug!", b, sizeof b, 7); CHECK_STR(b, "fix-the-login-bug");
    tu_slugify("  --Héllo   Wörld--  ", b, sizeof b, 7); CHECK_STR(b, "h-llo-w-rld");   /* non-ASCII is a separator */
    tu_slugify("!!!", b, sizeof b, 42); CHECK_STR(b, "task-42");
    tu_slugify("a very long name that goes on and on and on past forty", b, sizeof b, 1); CHECK(strlen(b) <= 40);
    char *t = tu_tail_lines("one\ntwo\nthree\nfour\n", 2); CHECK_STR(t, "four\n"); free(t);
    t = tu_tail_lines("one\ntwo\nthree", 2); CHECK_STR(t, "two\nthree"); free(t);
    t = tu_tail_lines(NULL, 3); CHECK_STR(t, ""); free(t);
    tu_rule_for_command("npm test -- --runInBand", b, sizeof b); CHECK_STR(b, "npm test");
    tu_rule_for_command("   pytest", b, sizeof b); CHECK_STR(b, "pytest");
    tu_rule_for_command("git  status\nrm -rf /", b, sizeof b); CHECK_STR(b, "git  status");   /* never past the first line; spacing kept (stricter) */
    CHECK(tu_rule_matches("npm test -- --x", "npm test"));
    CHECK(tu_rule_matches("  npm test", "npm test"));
    CHECK(!tu_rule_matches("npm tester", "npm test"));     /* whole words only */
    CHECK(!tu_rule_matches("npm", "npm test"));
    CHECK(!tu_rule_matches("npm test", ""));               /* an empty rule allows nothing */
    CHECK(tu_rule_matches("npm test\nrm -rf /", "npm test"));   /* the first line decides (the agent shows the rest) */
}

static char *lookup(const char *name, void *ctx)
{
    (void)ctx;
    if (!strcmp(name, "branch")) { char *r = malloc(8); strcpy(r, "main"); return r; }
    if (!strcmp(name, "empty")) { char *r = malloc(1); r[0] = 0; return r; }
    return NULL;
}

static void test_placeholders(void)
{
    char *r = ph_expand("on {{branch}} now", lookup, NULL); CHECK_STR(r, "on main now"); free(r);
    r = ph_expand("{{unknown}} stays", lookup, NULL); CHECK_STR(r, "{{unknown}} stays"); free(r);
    r = ph_expand("a{{empty}}b", lookup, NULL); CHECK_STR(r, "ab"); free(r);
    r = ph_expand("broken {{branch", lookup, NULL); CHECK_STR(r, "broken {{branch"); free(r);
    r = ph_expand("{{branch}}{{branch}}", lookup, NULL); CHECK_STR(r, "mainmain"); free(r);
    r = ph_expand(NULL, lookup, NULL); CHECK_STR(r, ""); free(r);
}

static void test_recipes(void)
{
    Recipe r[10];
    int n = recipe_parse(recipe_defaults, r, 10);
    CHECK(n == 3);
    CHECK_STR(r[0].name, "Fix failing tests");
    CHECK_STR(r[0].loop, "qa"); CHECK(r[0].worktree); CHECK_STR(r[0].check, "npm test");
    CHECK_STR(r[0].prompt, "The tests are failing. {{task}}");
    CHECK_STR(r[2].name, "Quick question"); CHECK_STR(r[2].mode, "read-only"); CHECK(!r[2].worktree);
    recipe_free(r, n);
    n = recipe_parse("## A\r\nagent: codex\r\nworktree: TRUE\r\n---\r\nline one\r\nline two\r\n\r\n\r\n## B\n---\n", r, 10);
    CHECK(n == 2);
    CHECK_STR(r[0].agent, "codex"); CHECK(r[0].worktree); CHECK_STR(r[0].prompt, "line one\nline two");   /* CRLF, trailing blank lines */
    CHECK_STR(r[1].prompt, "");
    recipe_free(r, n);
    n = recipe_parse("## X\n---\nx\n## Y\n---\ny\n## Z\n---\nz\n", r, 2); CHECK(n == 2);   /* the limit holds */
    recipe_free(r, n);
    CHECK(recipe_parse(NULL, r, 10) == 0);
}

static void test_loop_rules(void)
{
    LoopFacts f = { 0 };
    f.max_iter = 5; f.stall_limit = 3; f.iter = 1;
    CHECK(loop_decide(&f) == LD_NEXT);
    f.marked = 1; CHECK(loop_decide(&f) == LD_DONE);                        /* no check: the marker is enough */
    f.has_check = 1; f.check_code = 1; CHECK(loop_decide(&f) == LD_NEXT);   /* a failing check overrules the marker */
    f.check_code = 0; CHECK(loop_decide(&f) == LD_DONE);
    f.marked = 0; f.iter = 5; CHECK(loop_decide(&f) == LD_LIMIT_ITERATIONS);
    f.marked = 1; CHECK(loop_decide(&f) == LD_DONE);                        /* done beats the limit */
    f.marked = 0; f.iter = 2; f.stall = 3; CHECK(loop_decide(&f) == LD_STUCK);
    f.stall = 2; f.max_cost = 1.0; f.cost = 1.5; CHECK(loop_decide(&f) == LD_LIMIT_COST);
    f.cost = 0; f.max_minutes = 30; f.minutes = 31; CHECK(loop_decide(&f) == LD_LIMIT_TIME);
    CHECK_STR(loop_decision_reason(LD_DONE, 1), "the agent said it's done and the check passes");
    CHECK_STR(loop_decision_reason(LD_STUCK, 0), "several iterations in a row changed nothing");
}

static void test_triage(void)
{
    char **v;
    int n = triage_split("Login fails\nAdd dark mode\n#42 Crash on start", &v);
    CHECK(n == 3);
    if (n == 3) { CHECK_STR(v[0], "#T1 Login fails"); CHECK_STR(v[1], "#T2 Add dark mode"); CHECK_STR(v[2], "#42 Crash on start"); }
    triage_free(v, n);
    n = triage_split("#1 First\nmore about it\n---\n#2 Second\n\n#3 Third", &v);
    CHECK(n == 3);
    if (n == 3) { CHECK_STR(v[0], "#1 First\nmore about it"); CHECK_STR(v[1], "#2 Second"); CHECK_STR(v[2], "#3 Third"); }
    triage_free(v, n);
    n = triage_split("", &v); CHECK(n == 0); triage_free(v, n);
    n = triage_results("Here:\n```jsonl\n{\"id\":\"T1\",\"priority\":\"P1\"}\n  {\"id\":12,\"priority\":\"P0\"}\n{\"no\":\"id\"}\nnot json {\n```", &v);
    CHECK(n == 2);
    if (n == 2) {
        CHECK(strstr(v[0], "\"T1\"") != NULL);
        cJSON *j = cJSON_Parse(v[1]);
        CHECK(j && cJSON_IsString(cJSON_GetObjectItemCaseSensitive(j, "id")));   /* numbers become strings */
        CHECK_STR(cJSON_GetObjectItemCaseSensitive(j, "id")->valuestring, "12");
        cJSON_Delete(j);
    }
    triage_free(v, n);
    CHECK(triage_priority_rank("P0") == 0); CHECK(triage_priority_rank("P3") == 3);
    CHECK(triage_priority_rank("P9") == 9); CHECK(triage_priority_rank(NULL) == 9);
}

static void test_board_rules(void)
{
    BoardFacts f = { 0 };
    CHECK(board_column(&f) == BC_DONE);
    f.worktree_work = 1; CHECK(board_column(&f) == BC_REVIEW);
    f.stage = BOARD_STAGE_DONE; CHECK(board_column(&f) == BC_DONE);   /* your stage wins over "worktree work" */
    f.busy = 1; CHECK(board_column(&f) == BC_WORKING);                /* but live state wins over your stage */
    f.waiting = 1; CHECK(board_column(&f) == BC_NEEDS);
    f.waiting = 0; f.busy = 0; f.loop_paused = 1; CHECK(board_column(&f) == BC_NEEDS);
    f.loop_paused = 0; f.loop_active = 1; CHECK(board_column(&f) == BC_WORKING);
    f.loop_active = 0; f.stage = BOARD_STAGE_REVIEW; f.worktree_work = 0; CHECK(board_column(&f) == BC_REVIEW);
}


typedef struct { char text[4096]; int toks[256], ntok; size_t lens[256]; int rows; } LexOut;
static void on_tok(const char *s, size_t n, int tok, void *ctx)
{
    LexOut *o = ctx;
    if (tok >= HL_ROW_PLAIN) { o->rows++; return; }
    strncat(o->text, s, n);
    if (o->ntok < 256) { o->lens[o->ntok] = n; o->toks[o->ntok++] = tok; }
}
static int has_tok(const LexOut *o, const char *code, const char *word, int tok)   /* is word lexed as tok? */
{
    size_t at = 0;
    for (int i = 0; i < o->ntok; i++) {
        if (o->toks[i] == tok && o->lens[i] == strlen(word) && !strncmp(code + at, word, o->lens[i])) return 1;
        at += o->lens[i];
    }
    return 0;
}

static void test_lexer(void)
{
    const char *c = "int main(void) {\n    return 42; // done\n}\n";
    LexOut o = { 0 };
    hl_lex("c", 1, c, strlen(c), on_tok, &o);
    CHECK_STR(o.text, c);                          /* every byte once, in order */
    CHECK(has_tok(&o, c, "int", T_TYPE));
    CHECK(has_tok(&o, c, "return", T_KW));
    CHECK(has_tok(&o, c, "42", T_NUM));
    CHECK(has_tok(&o, c, "// done", T_COMMENT));
    const char *d = "@@ -1 +1 @@\n-old\n+new\n same\n";
    LexOut od = { 0 };
    hl_lex("diff", 4, d, strlen(d), on_tok, &od);
    CHECK_STR(od.text, d);
    CHECK(od.rows == 4);                           /* one row marker per diff line */
    CHECK(has_tok(&od, d, "-old", T_DEL) && has_tok(&od, d, "+new", T_ADD));
    LexOut ou = { 0 };
    hl_lex("nosuchlang", 10, "x = 1\n", 6, on_tok, &ou);
    CHECK_STR(ou.text, "x = 1\n");                 /* unknown languages still pass everything through */
    CHECK(hl_lang_len("js {1,3}", 8) == 2);
    size_t n;
    char *e = hl_expand_tabs("a\tb\r\n", 5, &n); CHECK_STR(e, "a   b\n"); free(e);
}

static void test_insights(void)
{
    TurnUsage t[4] = { { 1000, 4000, 0, 300, 0.012 }, { 1000, 4000, 0, 300, 0.012 }, { 1000, 4000, 0, 300, 0.012 }, { 50000, 0, 20000, 900, 0.30 } };
    UsageSummary s;
    int hot[4];
    usage_summarise(t, 4, &s, hot);
    CHECK(s.turns == 4 && s.cache_known);
    CHECK(s.read_total == 53000 + 12000 + 20000);
    CHECK(s.cache_share > 0.14 && s.cache_share < 0.15);    /* 12000 / 85000 */
    CHECK(s.flagged == 1 && hot[3] && !hot[0]);            /* the cold, expensive turn */
    TurnUsage u[2] = { { 100, -1, 0, 10, 0 }, { 100, -1, 0, 10, 0 } };
    usage_summarise(u, 2, &s, NULL);
    CHECK(!s.cache_known && s.cache_share == 0 && s.flagged == 0);
    usage_summarise(NULL, 0, &s, NULL);
    CHECK(s.turns == 0 && s.cost == 0);
}

static void sh(const char *cmd) { int c; free(pl_run(cmd, NULL, NULL, 1 << 16, 30000, &c)); }
static char *slurp(const char *dir, const char *name) { char p[600]; snprintf(p, sizeof p, "%s/%s", dir, name); return pl_read_file(p, NULL); }

static void test_git_core(void)
{
    char dir[512], cmd[1400];
    pl_temp_path("c3gittest", "", dir, sizeof dir);
    snprintf(cmd, sizeof cmd, "mkdir -p %s && cd %s && git init -q -b main && printf 'v1\\n' > app.txt && printf 'tmp\\n' > .gitignore && "
             "git add -A && git -c user.name=t -c user.email=t@t commit -q -m init", dir, dir);
    sh(cmd);
    char top[1024];
    CHECK(git_toplevel(dir, top, sizeof top));
    char ck[48];
    CHECK(git_checkpoint(dir, ck) && strlen(ck) == 40);
    snprintf(cmd, sizeof cmd, "cd %s && printf 'v2\\n' > app.txt && printf 'new\\n' > notes.txt && printf 'ignored\\n' > tmp", dir);
    sh(cmd);   /* "the agent" edits a file, adds one, and makes an ignored one */
    char redo[48], err[256];
    int removed = 0;
    CHECK(git_restore(dir, ck, redo, &removed, err, sizeof err));
    char *a = slurp(dir, "app.txt"), *nt = slurp(dir, "notes.txt"), *ig = slurp(dir, "tmp");
    CHECK_STR(a, "v1\n");                  /* back to the checkpoint */
    CHECK(nt == NULL && removed == 1);     /* the new file is gone */
    CHECK(ig != NULL);                     /* ignored files are left alone */
    free(a); free(nt); free(ig);
    CHECK(strlen(redo) == 40);
    removed = 0;
    CHECK(git_restore(dir, redo, ck, &removed, err, sizeof err));   /* redo */
    a = slurp(dir, "app.txt"); nt = slurp(dir, "notes.txt");
    CHECK_STR(a, "v2\n");
    CHECK(nt != NULL);
    free(a); free(nt);
    int code;
    char *log = git_run(dir, NULL, &code, "log --oneline");
    CHECK(log && strstr(log, "init") && !strstr(log, "checkpoint"));   /* history untouched */
    free(log);
    char *refs = git_run(dir, NULL, &code, "for-each-ref refs/c3code");
    CHECK(refs && strstr(refs, ck));       /* kept alive by a ref */
    free(refs);
    CHECK(!git_restore(dir, "0000000000000000000000000000000000000000", redo, &removed, err, sizeof err));
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    sh(cmd);
    CHECK(!git_toplevel("/", top, sizeof top));
}

#include <pthread.h>
#include <time.h>
int pl_run_posted(void);   /* POSIX platform: run what was posted */
typedef struct { pthread_mutex_t m; char lines[16][64]; int n, done; } ProcOut;
static void p_line(void *ctx, const char *line) { ProcOut *o = ctx; pthread_mutex_lock(&o->m); if (o->n < 16) snprintf(o->lines[o->n++], 64, "%s", line); pthread_mutex_unlock(&o->m); }
static void p_done(void *ctx) { ProcOut *o = ctx; pthread_mutex_lock(&o->m); o->done = 1; pthread_mutex_unlock(&o->m); }
static int g_posted_runs;
static void bump(void *arg) { g_posted_runs += (int)(intptr_t)arg; }
static void post_from_thread(void *arg) { pl_post_main(bump, arg); }

static void test_platform(void)
{
    ProcOut o = { PTHREAD_MUTEX_INITIALIZER, { { 0 } }, 0, 0 };
    char err[80];
    PlProc *p = pl_proc_start("cat", NULL, NULL, p_line, p_done, &o, err, sizeof err);
    CHECK(p != NULL);
    CHECK(pl_proc_write(p, "first\nsecond\r\n", 14));
    CHECK(pl_proc_write(p, "no newline at the end", 21));
    pl_proc_close_input(p);
    int code = pl_proc_finish(p, 5000);
    CHECK(code == 0 && o.done);
    CHECK(o.n == 3);
    if (o.n == 3) { CHECK_STR(o.lines[0], "first"); CHECK_STR(o.lines[1], "second"); CHECK_STR(o.lines[2], "no newline at the end"); }
    ProcOut k = { PTHREAD_MUTEX_INITIALIZER, { { 0 } }, 0, 0 };
    time_t t0 = time(NULL);
    p = pl_proc_start("sleep 30 & sleep 30", NULL, NULL, p_line, p_done, &k, err, sizeof err);   /* a parent and a child */
    CHECK(p != NULL);
    pl_proc_kill(p);
    pl_proc_finish(p, 5000);
    CHECK(time(NULL) - t0 < 5 && k.done);   /* the whole tree went (or the reader would wait for the child) */
    int c2;
    char *out = pl_run("echo $C3TEST", NULL, (const char *const[]){ "C3TEST=hello", NULL }, 1024, 5000, &c2);
    CHECK(out && !strncmp(out, "hello", 5) && c2 == 0);   /* extra environment */
    free(out);
    out = pl_run("exit 3", NULL, NULL, 1024, 5000, &c2); CHECK(c2 == 3); free(out);
    g_posted_runs = 0;
    pl_thread_start(post_from_thread, (void *)(intptr_t)5);
    for (int i = 0; i < 200 && !g_posted_runs; i++) { struct timespec ts = { 0, 5000000 }; nanosleep(&ts, NULL); pl_run_posted(); }
    CHECK(g_posted_runs == 5);   /* thread -> main loop */
}

static char g_evlog[256];
static int g_unsub_id = -1;
static void ev_a(const Event *e, void *ctx) { char b[64]; snprintf(b, sizeof b, "a%d:%s:%s;", e->thread, e->text ? e->text : "-", (const char *)ctx); strncat(g_evlog, b, sizeof g_evlog - strlen(g_evlog) - 1); }
static void ev_b(const Event *e, void *ctx) { (void)ctx; char b[32]; snprintf(b, sizeof b, "b%d;", e->thread); strncat(g_evlog, b, sizeof g_evlog - strlen(g_evlog) - 1); }
static void ev_self_remove(const Event *e, void *ctx) { (void)e; (void)ctx; strncat(g_evlog, "s;", sizeof g_evlog - strlen(g_evlog) - 1); ev_unsubscribe(g_unsub_id); }

static void test_events(void)
{
    g_evlog[0] = 0;
    int a = ev_subscribe(EV_CHANGED, ev_a, "x"), b = ev_subscribe(EV_CHANGED, ev_b, NULL), c = ev_subscribe(EV_TURN_DONE, ev_b, NULL);
    CHECK(a >= 0 && b >= 0 && c >= 0);
    ev_publish(EV_CHANGED, 7, "hi", NULL);
    CHECK_STR(g_evlog, "a7:hi:x;b7;");                       /* every listener of that kind, in order */
    g_evlog[0] = 0;
    ev_publish(EV_TURN_DONE, 3, NULL, NULL);
    CHECK_STR(g_evlog, "b3;");                               /* only that kind */
    g_evlog[0] = 0;
    ev_unsubscribe(a);
    ev_publish(EV_CHANGED, 1, NULL, NULL);
    CHECK_STR(g_evlog, "b1;");
    g_evlog[0] = 0;
    g_unsub_id = ev_subscribe(EV_APPROVAL, ev_self_remove, NULL);
    ev_publish(EV_APPROVAL, 1, NULL, NULL);
    ev_publish(EV_APPROVAL, 1, NULL, NULL);
    CHECK_STR(g_evlog, "s;");                                /* a listener can unsubscribe itself while being called */
    CHECK(ev_subscribe(EV_COUNT, ev_b, NULL) == -1 && ev_subscribe(EV_CHANGED, NULL, NULL) == -1);
    ev_unsubscribe(b); ev_unsubscribe(c);
    int ids[70], n = 0;
    while (n < 70 && (ids[n] = ev_subscribe(EV_STREAM, ev_b, NULL)) >= 0) n++;
    CHECK(n == 64);                                          /* the limit holds, without overflowing */
    for (int i = 0; i < n; i++) ev_unsubscribe(ids[i]);
}

static time_t at(int y, int mo, int d, int h, int mi) { struct tm tm = { 0 }; tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d; tm.tm_hour = h; tm.tm_min = mi; tm.tm_isdst = -1; return mktime(&tm); }

static void test_push_words(void)   /* roadmap 115: the desktop's words for each push, shared with c3code-server */
{
    char w[700];
    push_words_title("fix the login", w, sizeof w); CHECK(!strcmp(w, "c3code: fix the login"));
    push_words_title("", w, sizeof w); CHECK(!strcmp(w, "c3code: New thread"));
    push_words_needs("Codex", "needs approval", NULL, w, sizeof w); CHECK(!strcmp(w, "Codex needs approval"));
    push_words_needs("Claude", NULL, NULL, w, sizeof w); CHECK(!strcmp(w, "Claude needs you"));
    push_words_needs("Claude", "automation finished: Triage", "Two issues need you.", w, sizeof w); CHECK(!strcmp(w, "Claude automation finished: Triage: Two issues need you."));
    push_words_turn("Claude", 0, w, sizeof w); CHECK(!strcmp(w, "Claude finished its turn."));
    push_words_turn("Codex", 1, w, sizeof w); CHECK(!strcmp(w, "Codex's turn failed."));
    push_words_digest(2, 1, 1, w, sizeof w); CHECK(!strcmp(w, "While you were away: 2 finished, 1 failed, 1 needs you"));
    push_words_digest(0, 0, 3, w, sizeof w); CHECK(!strcmp(w, "While you were away: 3 need you"));
    push_words_digest(1, 0, 0, w, sizeof w); CHECK(!strcmp(w, "While you were away: 1 finished"));
    push_words_digest(0, 2, 0, w, sizeof w); CHECK(!strcmp(w, "While you were away: 2 failed"));
    char sm[30]; push_words_digest(12, 34, 56, sm, sizeof sm); CHECK(strlen(sm) == 29);   /* (cut, not overrun) */
    CHECK(!strcmp(PUSH_TAG_NEEDS, "raising_hand") && !strcmp(PUSH_TAG_DONE, "white_check_mark") && !strcmp(PUSH_TAG_FAILED, "x"));
}

static void test_automations_shared(void)   /* roadmap 114: what the desktop and c3code-server share */
{
    char *m = automations_message("Check the issues.", "Triage");
    CHECK(m && !strcmp(m, "Check the issues.\n\n(This is the scheduled automation \"Triage\". If there is nothing worth my attention, reply with exactly NOTHING_TO_REPORT and nothing else.)"));
    free(m);
    CHECK(automations_quiet("NOTHING_TO_REPORT"));
    CHECK(automations_quiet("I looked at the issues.\n`NOTHING_TO_REPORT`.\n"));
    CHECK(!automations_quiet("NOTHING_TO_REPORT, but one thing: the build is red."));
    CHECK(!automations_quiet("Two issues need you."));
    CHECK(!automations_quiet(NULL) && !automations_quiet(""));
    time_t now = 1765000000;   /* (a Saturday, in December 2025, UTC) */
    CHECK(sched_next_run("every 2h", now - 600, now) == now - 600 + 7200);
    CHECK(sched_next_run("every 2h", 0, now) == now + 7200);
    CHECK(sched_next_run("every 2h", now - 9000, now) == now);   /* overdue: now */
    time_t d = sched_next_run("daily 09:00", 0, now);
    struct tm tm;
    localtime_r(&d, &tm);
    CHECK(d > now && d - now <= 86400 && tm.tm_hour == 9 && tm.tm_min == 0);
    time_t w = sched_next_run("weekdays 09:00", 0, now);
    localtime_r(&w, &tm);
    CHECK(w > now && tm.tm_wday >= 1 && tm.tm_wday <= 5 && tm.tm_hour == 9);
    CHECK(sched_next_run("sometimes", 0, now) == 0);
    const char *f = "# x\n\n## A\nfolder: /p\nenabled: yes\n---\nDo A.\n## B\nschedule: hourly\n---\nenabled: keep this, it's the prompt\n";
    char *o = automations_set_enabled(f, "A", 0);
    CHECK(o && !strcmp(o, "# x\n\n## A\nfolder: /p\nenabled: no\n---\nDo A.\n## B\nschedule: hourly\n---\nenabled: keep this, it's the prompt\n"));
    free(o);
    o = automations_set_enabled(f, "B", 0);   /* none there: added after its name, the prompt untouched */
    CHECK(o && !strcmp(o, "# x\n\n## A\nfolder: /p\nenabled: yes\n---\nDo A.\n## B\nenabled: no\nschedule: hourly\n---\nenabled: keep this, it's the prompt\n"));
    Automation a[4];
    int n = o ? automations_parse(o, a, 4) : 0;
    CHECK(n == 2 && a[0].enabled && !a[1].enabled && !strcmp(a[1].prompt, "enabled: keep this, it's the prompt"));
    automations_free(a, n);
    free(o);
    CHECK(!automations_set_enabled(f, "C", 1) && !automations_set_enabled(f, "", 1));
    o = automations_set_enabled("## A\r\nenabled: no\r\n---\r\nx\r\n", "A", 1);
    CHECK(o && !strcmp(o, "## A\r\nenabled: yes\r\n---\r\nx\r\n"));
    free(o);
}

static void test_automations(void)
{
    Automation a[8];
    int n = automations_parse(automations_defaults, a, 8);
    CHECK(n == 1 && !a[0].enabled && !strcmp(a[0].schedule, "weekdays 09:00") && strstr(a[0].prompt, "gh issue list"));
    CHECK_STR(a[0].folder, "C:\\\\path\\\\to\\\\project");
    automations_free(a, n);
    n = automations_parse("## A\r\nfolder: C:\\proj\r\nagent: codex\r\nschedule: every 2h\r\n---\r\nCheck things.\r\n## B\nrecipe: Fix failing tests\n---\n", a, 8);
    CHECK(n == 2 && a[0].enabled && !strcmp(a[0].folder, "C:\\proj") && !strcmp(a[0].agent, "codex") && !strcmp(a[0].prompt, "Check things."));
    CHECK(!strcmp(a[1].recipe, "Fix failing tests") && a[1].prompt[0] == 0);
    automations_free(a, n);
    CHECK(sched_valid("daily 09:00") && sched_valid("weekdays 17:30") && sched_valid("every 30m") && sched_valid("every 2h") && sched_valid("hourly"));
    CHECK(!sched_valid("daily 25:00") && !sched_valid("every 2m") && !sched_valid("sometimes") && !sched_valid(NULL));
    time_t wed10 = at(2026, 10, 28, 10, 0), wed9 = at(2026, 10, 28, 9, 0), tue9 = at(2026, 10, 27, 9, 0);
    CHECK(sched_last_slot("daily 09:00", wed10) == wed9);
    CHECK(sched_last_slot("daily 09:00", at(2026, 10, 28, 8, 0)) == tue9);
    CHECK(sched_last_slot("weekdays 09:00", at(2026, 11, 1, 12, 0)) == at(2026, 10, 30, 9, 0));   /* Sunday: Friday's */
    CHECK(sched_due("daily 09:00", tue9 + 60, wed10));          /* ran yesterday; today's slot passed */
    CHECK(!sched_due("daily 09:00", wed9 + 60, wed10));         /* already ran today */
    CHECK(!sched_due("daily 09:00", 0, wed10));                 /* never seen: wait for the first slot */
    CHECK(!sched_due("daily 09:00", tue9 + 60, at(2026, 10, 28, 22, 0)));   /* missed by over 12 hours: skipped */
    CHECK(sched_due("every 2h", wed10 - 7200, wed10) && !sched_due("every 2h", wed10 - 3600, wed10));
}

static void test_http(void)
{
    HttpReq r;
    const char *g = "GET /api/thread?id=7&t=ab%20c+d HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer s3cret\r\n\r\n";
    CHECK(http_parse(g, strlen(g), &r) == 1);
    CHECK_STR(r.method, "GET"); CHECK_STR(r.path, "/api/thread"); CHECK_STR(r.token, "s3cret");
    char v[64];
    CHECK(http_query_get(r.query, "id", v, sizeof v) && !strcmp(v, "7"));
    CHECK(http_query_get(r.query, "t", v, sizeof v) && !strcmp(v, "ab c d"));
    CHECK(!http_query_get(r.query, "x", v, sizeof v));
    const char *p = "POST /api/send HTTP/1.1\r\nX-C3-Token: tok\r\nContent-Length: 11\r\n\r\n{\"id\":3,";
    CHECK(http_parse(p, strlen(p), &r) == 0);   /* the body isn't all there yet */
    char full[200];
    snprintf(full, sizeof full, "%s\"a\"}", p);
    CHECK(http_parse(full, strlen(full), &r) == 1 && r.body_len == 11 && !strncmp(r.body, "{\"id\":3,\"a\"}", 11) && !strcmp(r.token, "tok"));
    CHECK(http_parse("GET /\r\n\r\n", 9, &r) == -1);   /* not HTTP/1.x */
    CHECK(http_parse("GET / HTTP/1.1\r\nHost: x", 23, &r) == 0);
    size_t n;
    char *resp = http_response(200, "text/plain", "hi", 2, &n);
    CHECK(strstr(resp, "HTTP/1.1 200 OK\r\n") == resp && strstr(resp, "Content-Length: 2\r\n") && !strcmp(resp + n - 2, "hi"));
    free(resp);
    CHECK(http_token_equal("abc", "abc") && !http_token_equal("abc", "abd") && !http_token_equal("abc", "ab") && !http_token_equal("", ""));
}

static void test_claude_stream(void)
{
    CsEvent ev[8];
    int n = cs_parse("{\"type\":\"system\",\"subtype\":\"init\",\"session_id\":\"abc-123\"}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CS_INIT && !strcmp(ev[0].session, "abc-123"));
    n = cs_parse("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Reading it.\"},"
                 "{\"type\":\"tool_use\",\"name\":\"Read\",\"input\":{\"file_path\":\"src/app.js\"}}]}}", ev, 8);
    CHECK(n == 2 && ev[0].kind == CS_TEXT && !strcmp(ev[0].text, "Reading it.") && ev[1].kind == CS_TOOL && !strcmp(ev[1].text, "Read src/app.js"));
    cs_free(ev, n);
    n = cs_parse("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"content\":[{\"type\":\"text\",\"text\":\"2 lines\"}]}]}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CS_TOOL_RESULT && !strcmp(ev[0].text, "2 lines") && !ev[0].is_error);
    cs_free(ev, n);
    n = cs_parse("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"thinking\",\"thinking\":\"Check the layout first.\",\"signature\":\"x\"},{\"type\":\"redacted_thinking\",\"data\":\"enc\"},{\"type\":\"thinking\",\"thinking\":\"\"},{\"type\":\"text\",\"text\":\"Done.\"}]}}", ev, 8);
    CHECK(n == 2 && ev[0].kind == CS_THOUGHT && !strcmp(ev[0].text, "Check the layout first.") && ev[1].kind == CS_TEXT);   /* its thinking (roadmap 103): a redacted or empty one, nothing */
    cs_free(ev, n);
    n = cs_parse("{\"type\":\"result\",\"subtype\":\"success\",\"total_cost_usd\":0.0123,\"duration_ms\":6100,\"is_error\":false,\"result\":\"Done.\"}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CS_RESULT && ev[0].cost > 0.012 && ev[0].duration_ms == 6100 && !ev[0].is_error && !strcmp(ev[0].text, "Done."));
    cs_free(ev, n);
    n = cs_parse("{\"type\":\"result\",\"subtype\":\"error_max_turns\"}", ev, 8);
    CHECK(n == 1 && ev[0].is_error && ev[0].max_turns);
    cs_free(ev, n);
    n = cs_parse("{\"type\":\"result\",\"subtype\":\"success_with_notes\",\"is_error\":false}", ev, 8);
    CHECK(n == 1 && !ev[0].is_error && !ev[0].max_turns);   /* any success... subtype is a success */
    cs_free(ev, n);
    CHECK(cs_parse("{\"type\":\"stream_event\",\"event\":{}}", ev, 8) == 0);   /* deltas: callers' own business */
    CHECK(cs_parse("not json", ev, 8) == 0);
    char *m = cs_user_message("hi \"there\"", NULL);
    cJSON *j = cJSON_Parse(m);
    CHECK(j && !strcmp(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "message"), "content")->valuestring, "hi \"there\""));
    cJSON_Delete(j); free(m);
    char a[300];
    cs_args(a, sizeof a, "acceptEdits", "s1");
    CHECK(strstr(a, "--permission-mode acceptEdits --resume s1") != NULL);
    cs_args(a, sizeof a, NULL, NULL);
    CHECK(strstr(a, "--permission-mode default") && !strstr(a, "--resume"));
    CsImage im[1] = { { "image/png", "QUJD" } };
    m = cs_user_message_images("see this", "s9", im, 1);
    CHECK(strstr(m, "\"type\":\"image\"") && strstr(m, "\"media_type\":\"image/png\"") && strstr(m, "\"data\":\"QUJD\"") && strstr(m, "\"text\":\"see this\"") && strstr(m, "\"session_id\":\"s9\""));
    CHECK(strstr(m, "image") < strstr(m, "see this"));   /* images first */
    free(m);
}

static void test_codex_rpc(void)
{
    CxConn c = { 0 };
    CxEvent ev[8];
    char *m = cx_initialize(&c);
    CHECK(strstr(m, "\"method\":\"initialize\"") && strstr(m, "\"id\":1") && c.rpc_init == 1);
    CHECK(!strstr(m, "jsonrpc")); free(m);   /* the app-server's dialect */
    m = cx_initialized(); CHECK(!strcmp(m, "{\"method\":\"initialized\"}")); free(m);
    int n = cx_parse(&c, "{\"id\":1,\"result\":{\"userAgent\":\"x\"}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_READY);
    m = cx_thread_start(&c, "/w", "on-request", "workspace-write", NULL);
    CHECK(strstr(m, "\"cwd\":\"/w\"") && strstr(m, "\"approvalPolicy\":\"on-request\"") && c.rpc_thread == 2); free(m);
    n = cx_parse(&c, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_9\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_THREAD && !strcmp(ev[0].id, "th_9"));
    m = cx_turn_start(&c, "th_9", "fix it"); CHECK(strstr(m, "\"text\":\"fix it\"") && c.rpc_turn == 3); free(m);
    const char *paths[1] = { "C:\\shot.png" };
    CxTurnOpts o = { "gpt-5-codex", "high", NULL, NULL, paths, 1 };
    m = cx_turn_start_opts(&c, "th_9", "", &o);
    CHECK(strstr(m, "\"localImage\"") && strstr(m, "\"model\":\"gpt-5-codex\"") && strstr(m, "\"effort\":\"high\"") && !strstr(m, "\"type\":\"text\"") && !strstr(m, "cyber"));
    free(m);
    c.rpc_turn = 3;   /* the test's next response answers turn 3 */
    m = cx_turn_interrupt(&c, "th_9", "turn_1"); CHECK(c.rpc_interrupt == c.next && strstr(m, "turn/interrupt")); free(m);
    n = cx_parse(&c, "{\"id\":3,\"result\":{\"turn\":{\"id\":\"turn_1\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TURN_STARTED && !strcmp(ev[0].id, "turn_1"));
    n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"command\":[\"npm\",\"test\"]}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TOOL && !strcmp(ev[0].text, "Shell npm test")); cx_free(ev, n);
    n = cx_parse(&c, "{\"id\":\"srv-1\",\"method\":\"item/commandExecution/requestApproval\",\"params\":{\"command\":\"rm -rf build\",\"reason\":\"cleans\"}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_APPROVAL && !ev[0].file && !strcmp(ev[0].request_id, "\"srv-1\"") && !strcmp(ev[0].text, "rm -rf build") && !strcmp(ev[0].reason, "cleans"));
    m = cx_approval_answer(ev[0].request_id, 1);
    CHECK(strstr(m, "\"id\":\"srv-1\"") && strstr(m, "\"decision\":\"acceptForSession\"")); free(m);
    cx_free(ev, n);
    n = cx_parse(&c, "{\"id\":7,\"method\":\"item/fileChange/requestApproval\",\"params\":{}}", ev, 8);
    CHECK(n == 1 && ev[0].file && !strcmp(ev[0].request_id, "7") && !strcmp(ev[0].text, "file changes") && !ev[0].reason); cx_free(ev, n);
    cJSON *pp = cJSON_Parse("{\"itemId\":\"fc1\"}"), *rid = cJSON_CreateNumber(8);
    CxEvent ce;
    cx_request_from("item/fileChange/requestApproval", rid, pp, "fc1", "Edit app.js", &ce);
    CHECK(ce.kind == CX_APPROVAL && !strcmp(ce.text, "Edit app.js")); cx_free(&ce, 1);   /* the item it refers to */
    cx_request_from("item/tool/requestUserInput", rid, pp, NULL, NULL, &ce);
    CHECK(ce.kind == CX_UNSUPPORTED && !strcmp(ce.request_id, "8"));
    m = cx_error_answer(ce.request_id, "not supported"); CHECK(strstr(m, "\"id\":8") && strstr(m, "\"error\"") && !strstr(m, "jsonrpc")); free(m);
    cx_free(&ce, 1); cJSON_Delete(pp); cJSON_Delete(rid);
    n = cx_parse(&c, "{\"id\":\"q1\",\"method\":\"account/chatgptAuthTokens/refresh\",\"params\":{}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_UNSUPPORTED); cx_free(ev, n);   /* never left unanswered */
    n = cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"text\":\"Done.\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TEXT && !strcmp(ev[0].text, "Done.")); cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"status\":\"completed\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TURN_DONE && !ev[0].failed);
    n = cx_parse(&c, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"status\":\"interrupted\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].failed); cx_free(ev, n);
    n = cx_parse(&c, "{\"id\":9,\"error\":{\"message\":\"no such thread\"}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_ERROR && !strcmp(ev[0].text, "no such thread")); cx_free(ev, n);
}

static void test_acp_rpc(void)
{
    AcConn c = { 0 };
    AcEvent ev[8];
    char *m = ac_initialize(&c); CHECK(strstr(m, "\"protocolVersion\":1") && c.rpc_init == 1); free(m);
    int n = ac_parse(&c, "{\"id\":1,\"result\":{\"agentCapabilities\":{\"loadSession\":true},\"authMethods\":[{\"id\":\"cursor_login\"}]}}", "cursor_login", ev, 8);
    CHECK(n == 1 && ev[0].kind == AC_READY && ev[0].can_load && ev[0].auth);
    n = ac_parse(&c, "{\"id\":1,\"result\":{\"authMethods\":[{\"id\":\"other\"}]}}", "cursor_login", ev, 8);
    CHECK(n == 1 && !ev[0].auth && !ev[0].can_load);
    m = ac_authenticate(&c, "cursor_login"); CHECK(strstr(m, "\"methodId\":\"cursor_login\"") && c.rpc_auth == 2); free(m);
    CHECK(ac_parse(&c, "{\"id\":2,\"result\":{}}", NULL, ev, 8) == 1 && ev[0].kind == AC_AUTHED);
    m = ac_session_new(&c, "/w"); CHECK(strstr(m, "session/new") && strstr(m, "\"cwd\":\"/w\"") && strstr(m, "mcpServers")); free(m);
    n = ac_parse(&c, "{\"id\":3,\"result\":{\"sessionId\":\"ses_1\"}}", NULL, ev, 8);
    CHECK(n == 1 && ev[0].kind == AC_SESSION && !strcmp(ev[0].id, "ses_1"));
    m = ac_session_open(&c, "ses_1", "/w", 0); CHECK(strstr(m, "session/resume") && strstr(m, "\"sessionId\":\"ses_1\"")); free(m);
    AcImage ai[1] = { { "image/jpeg", "WFla" } };
    m = ac_prompt_images(&c, "ses_1", "go", ai, 1);
    CHECK(strstr(m, "session/prompt") && strstr(m, "\"mimeType\":\"image/jpeg\"") && strstr(m, "\"data\":\"WFla\"") && strstr(m, "\"text\":\"go\"") && strstr(m, "\"jsonrpc\":\"2.0\""));
    free(m);
    n = ac_parse(&c, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"Hel\"}}}}", NULL, ev, 8);
    CHECK(n == 1 && ev[0].kind == AC_TEXT && !strcmp(ev[0].text, "Hel")); ac_free(ev, n);
    n = ac_parse(&c, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"tool_call\",\"title\":\"Run npm test\"}}}", NULL, ev, 8);
    CHECK(n == 1 && ev[0].kind == AC_TOOL && !strcmp(ev[0].text, "Run npm test")); ac_free(ev, n);
    n = ac_parse(&c, "{\"id\":5,\"method\":\"session/request_permission\",\"params\":{\"toolCall\":{\"kind\":\"execute\",\"title\":\"t\",\"rawInput\":{\"command\":\"npm test\"}},"
                 "\"options\":[{\"optionId\":\"a1\",\"kind\":\"allow_once\"},{\"optionId\":\"a2\",\"kind\":\"allow_always\"},{\"optionId\":\"r1\",\"kind\":\"reject_once\"}]}}", NULL, ev, 8);
    CHECK(n == 1 && ev[0].kind == AC_PERMISSION && !strcmp(ev[0].request_id, "5") && !strcmp(ev[0].text, "npm test") && !ev[0].file);
    CHECK(!strcmp(ev[0].opt_allow, "a1") && !strcmp(ev[0].opt_always, "a2") && !strcmp(ev[0].opt_deny, "r1"));
    m = ac_permission_answer(ev[0].request_id, ev[0].opt_always);
    CHECK(strstr(m, "\"id\":5") && strstr(m, "\"outcome\":\"selected\"") && strstr(m, "\"optionId\":\"a2\"")); free(m);
    m = ac_permission_answer(ev[0].request_id, NULL); CHECK(strstr(m, "\"outcome\":\"cancelled\"")); free(m);
    CHECK(ev[0].command && !ev[0].file);   /* execute, with a command line */
    ac_free(ev, n);
    n = ac_parse(&c, "{\"id\":6,\"method\":\"session/request_permission\",\"params\":{\"toolCall\":{\"kind\":\"edit\",\"title\":\"Edit app.js\"},"
                 "\"options\":[{\"optionId\":\"never\",\"kind\":\"reject_always\"},{\"optionId\":\"no\",\"kind\":\"reject_once\"}]}}", NULL, ev, 8);
    CHECK(n == 1 && !strcmp(ev[0].opt_deny, "no") && ev[0].file && !ev[0].command && !strcmp(ev[0].text, "Edit app.js"));   /* deny once, even listed second */
    ac_free(ev, n);
    char done[100];
    CHECK(c.rpc_prompt == 5);   /* init 1, authenticate 2, session/new 3, session/resume 4, prompt 5 */
    snprintf(done, sizeof done, "{\"id\":%d,\"result\":{\"stopReason\":\"end_turn\"}}", c.rpc_prompt);
    n = ac_parse(&c, done, NULL, ev, 8);
    CHECK(n == 1 && ev[0].kind == AC_TURN_DONE && !ev[0].failed); ac_free(ev, n);
    snprintf(done, sizeof done, "{\"id\":%d,\"result\":{\"stopReason\":\"cancelled\"}}", c.rpc_prompt);
    n = ac_parse(&c, done, NULL, ev, 8);
    CHECK(n == 1 && ev[0].failed); ac_free(ev, n);
    CHECK(ac_parse(&c, "{\"id\":4,\"result\":{}}", NULL, ev, 8) == 1 && ev[0].kind == AC_SESSION);   /* 4 was the resume */
    m = ac_cancel("ses_1"); CHECK(strstr(m, "session/cancel") && !strstr(m, "\"id\"")); free(m);
    cJSON *mcp = ac_mcp_from_json("{\"mcpServers\":{\"fs\":{\"command\":\"npx\",\"args\":[\"-y\",\"server-fs\"],\"env\":{\"ROOT\":\"/w\"}},\"web\":{\"url\":\"http://x\"}}}");
    CHECK(cJSON_GetArraySize(mcp) == 1);   /* the command server; a URL one isn't passed yet */
    m = ac_session_new_mcp(&c, "/w", mcp);
    CHECK(strstr(m, "\"name\":\"fs\"") && strstr(m, "\"command\":\"npx\"") && strstr(m, "\"args\":[\"-y\",\"server-fs\"]") && strstr(m, "{\"name\":\"ROOT\",\"value\":\"/w\"}"));
    free(m);
    cJSON_Delete(mcp);
    mcp = ac_mcp_from_json("not json"); CHECK(cJSON_GetArraySize(mcp) == 0); cJSON_Delete(mcp);
}

static int row_is(Vt *v, int y, const char *want) { char *r = vt_row_text(v, y); int ok = !strcmp(r, want); if (!ok) printf("    row %d: \"%s\" (want \"%s\")\n", y, r, want); free(r); return ok; }
#define FEED(v, s) vt_feed(v, s, strlen(s))

static void test_vt(void)
{
    Vt *v = vt_new(10, 4, 100);
    FEED(v, "hello\r\nworld");
    CHECK(row_is(v, 0, "hello") && row_is(v, 1, "world"));
    int x, y, vis;
    vt_cursor(v, &x, &y, &vis); CHECK(x == 5 && y == 1 && vis);
    FEED(v, "\x1b[2J\x1b[H0123456789AB");          /* clear, home, then wrap at 10 */
    CHECK(row_is(v, 0, "0123456789") && row_is(v, 1, "AB"));
    FEED(v, "\x1b[1;3H\x1b[K");                    /* row 1, column 3: erase to the end of the line */
    CHECK(row_is(v, 0, "01"));
    FEED(v, "\x1b[31;1mR\x1b[0m\x1b[38;5;196mX\x1b[38;2;1;2;3mY");
    const VtCell *r0 = vt_row(v, 0);
    CHECK(r0[2].ch == 'R' && r0[2].fg == 0xCD3131 && (r0[2].attr & VT_BOLD) && r0[3].fg == 0xFF0000 && r0[4].fg == 0x010203 && !(r0[3].attr & VT_BOLD));
    vt_free(v);
    v = vt_new(10, 4, 100);                        /* scrolling: lines leave the top into the scrollback */
    FEED(v, "1\r\n2\r\n3\r\n4\r\n5");
    CHECK(row_is(v, 0, "2") && row_is(v, 3, "5") && vt_scrollback(v) == 1 && vt_scrollback_row(v, 0)[0].ch == '1');
    FEED(v, "\x1b[2;3r\x1b[3;1H\n");               /* a scroll region (rows 2-3): only it scrolls */
    CHECK(row_is(v, 0, "2") && row_is(v, 1, "4") && row_is(v, 2, "") && row_is(v, 3, "5") && vt_scrollback(v) == 1);
    vt_free(v);
    v = vt_new(10, 3, 0);                          /* a full-screen program: the alternate screen, then back */
    FEED(v, "shell$ ");
    FEED(v, "\x1b[?1049h\x1b[H~ vim");
    CHECK(vt_alt_screen(v) && row_is(v, 0, "~ vim"));
    FEED(v, "\x1b[?1049l");
    vt_cursor(v, &x, &y, &vis);
    CHECK(!vt_alt_screen(v) && row_is(v, 0, "shell$") && x == 7 && y == 0);   /* the shell's screen and cursor are back */
    FEED(v, "\x1b[?25l"); vt_cursor(v, NULL, NULL, &vis); CHECK(!vis);
    vt_free(v);
    v = vt_new(10, 2, 0);
    FEED(v, "abcdef\x1b[1;3H\x1b[2P");             /* delete two characters at column 3 */
    CHECK(row_is(v, 0, "abef"));
    FEED(v, "\x1b[1;2H\x1b[1@");                   /* insert one at column 2 */
    CHECK(row_is(v, 0, "a bef"));
    FEED(v, "\x1b[2;1H\xc3\xa9t\xc3\xa9 \xe2\x9c\x93"); /* UTF-8 */
    CHECK(row_is(v, 1, "\xc3\xa9t\xc3\xa9 \xe2\x9c\x93"));
    FEED(v, "\x1b]0;my title\x07");
    CHECK(!strcmp(vt_title(v), "my title"));
    CHECK(!strcmp(vt_key(VT_KEY_UP, 0), "\x1b[A") && !strcmp(vt_key(VT_KEY_UP, 1), "\x1bOA"));
    FEED(v, "\x1b[?1h"); CHECK(vt_app_cursor(v));
    vt_resize(v, 20, 5);
    CHECK(vt_cols(v) == 20 && vt_rows(v) == 5 && row_is(v, 0, "a bef"));
    FEED(v, "\x1b[99;99H"); vt_cursor(v, &x, &y, NULL); CHECK(x == 19 && y == 4);   /* clamped */
    vt_free(v);
}

typedef struct { Vt *vt; pthread_mutex_t m; int done; } PtyOut;
static void pty_data(void *ctx, const char *d, size_t n) { PtyOut *o = ctx; pthread_mutex_lock(&o->m); vt_feed(o->vt, d, n); pthread_mutex_unlock(&o->m); }
static void pty_done(void *ctx) { PtyOut *o = ctx; pthread_mutex_lock(&o->m); o->done = 1; pthread_mutex_unlock(&o->m); }
static int pty_wait_row(PtyOut *o, int y, const char *want, int ms)   /* until row y reads `want` */
{
    for (int t = 0; t < ms; t += 20) {
        pthread_mutex_lock(&o->m);
        char *r = vt_row_text(o->vt, y);
        int ok = strstr(r, want) != NULL;
        free(r);
        pthread_mutex_unlock(&o->m);
        if (ok) return 1;
        struct timespec ts = { 0, 20 * 1000000 }; nanosleep(&ts, NULL);
    }
    return 0;
}

static int pty_wait_any(PtyOut *o, const char *want, int ms)   /* until any row reads `want` */
{
    for (int t = 0; t < ms; t += 20) {
        int ok = 0;
        pthread_mutex_lock(&o->m);
        for (int y = 0; y < vt_rows(o->vt) && !ok; y++) { char *r = vt_row_text(o->vt, y); ok = strstr(r, want) != NULL; free(r); }
        pthread_mutex_unlock(&o->m);
        if (ok) return 1;
        struct timespec ts = { 0, 20 * 1000000 }; nanosleep(&ts, NULL);
    }
    return 0;
}

static void test_pty(void)   /* real programs, through a real pseudo-terminal, into the emulator */
{
    CHECK(pl_pty_available());
    PtyOut o = { vt_new(40, 10, 50), PTHREAD_MUTEX_INITIALIZER, 0 };
    char err[80];
    PlPty *p = pl_pty_start("printf 'line one\\r\\n\\033[31mred\\033[0m\\033[5;10HZ'; sleep 0.3", NULL, 40, 10, pty_data, pty_done, &o, err, sizeof err);
    CHECK(p != NULL);
    CHECK(pty_wait_row(&o, 0, "line one", 15000) && pty_wait_row(&o, 4, "Z", 15000));
    pthread_mutex_lock(&o.m);
    CHECK(vt_row(o.vt, 1)[0].ch == 'r' && vt_row(o.vt, 1)[0].fg == 0xCD3131 && vt_row(o.vt, 4)[9].ch == 'Z');
    pthread_mutex_unlock(&o.m);
    CHECK(pl_pty_finish(p, 5000) == 0);
    vt_free(o.vt);
    int use_less = access("/usr/bin/less", X_OK) == 0, use_top = !use_less && access("/usr/bin/top", X_OK) == 0;
    if (use_less || use_top) {   /* a real full-screen program: the alternate screen, a key, and back */
        PtyOut q = { vt_new(80, 24, 50), PTHREAD_MUTEX_INITIALIZER, 0 };
        pl_write_file("/tmp/c3_pty_less.txt", "first line of the file\nsecond line\n", 35);
        p = pl_pty_start(use_less ? "printf 'before-less\\r\\n'; less /tmp/c3_pty_less.txt; printf 'after-less'"
                                  : "printf 'before-less\\r\\n'; top -d 1; printf 'after-less'", NULL, 80, 24, pty_data, pty_done, &q, err, sizeof err);
        CHECK(p != NULL);
        const char *want = use_less ? "first line of the file" : "top -";   /* row 0, or 1: some versions of less don't go home first */
        CHECK(pty_wait_row(&q, 0, want, 8000) || pty_wait_row(&q, 1, want, 3000));
        pthread_mutex_lock(&q.m); int alt = vt_alt_screen(q.vt); pthread_mutex_unlock(&q.m);
        if (use_less) CHECK(alt);   /* less takes the alternate screen (this top draws over the normal one) */
        pl_pty_write(p, "q", 1);   /* the key reaches the program: it quits, and the shell goes on */
        CHECK(pty_wait_any(&q, "after-less", 15000));
        if (use_less) {
            pthread_mutex_lock(&q.m); alt = vt_alt_screen(q.vt); char *r0 = vt_row_text(q.vt, 0); pthread_mutex_unlock(&q.m);
            CHECK(!alt && strstr(r0, "before-less"));   /* and the shell's screen is back */
            free(r0);
        }
        pl_pty_finish(p, 5000);
        vt_free(q.vt);
    } else printf("    (no less or top here: the full-screen check is skipped)\n");
}

static void test_risk(void)
{
    char why[200];
    CHECK(risk_flags("src/app.js", "@@ -1 +1 @@\n-a\n+b\n", 0, why, sizeof why) == 0 && !why[0]);   /* an ordinary change */
    CHECK(risk_flags("src/aws.js", "+const key = \"AKIAIOSFODNN7EXAMPLE\";\n", 0, why, sizeof why) & RISK_SECRET);
    CHECK(strstr(why, "AWS"));
    CHECK(risk_flags("x.py", "+TOKEN = \"ghp_abcdefghijklmnopqrstuvwxyz0123456789\"\n", 0, why, sizeof why) & RISK_SECRET);
    CHECK(risk_flags("k.pem.txt", "+-----BEGIN RSA PRIVATE KEY-----\n", 0, why, sizeof why) & RISK_SECRET);
    CHECK(risk_flags("db.js", "+  password: \"hunter2-prod\",\n", 0, why, sizeof why) & RISK_SECRET);
    CHECK(!(risk_flags("db.js", "+  password: process.env.DB_PASSWORD,\n", 0, why, sizeof why) & RISK_SECRET));   /* from the environment */
    CHECK(!(risk_flags("db.js", "+  password: \"<your password>\",\n", 0, why, sizeof why) & RISK_SECRET));      /* a placeholder */
    CHECK(risk_flags(".env", "+X=1\n", 0, why, sizeof why) & RISK_SECRET);
    CHECK(!(risk_flags(".env.example", "+X=\n", 0, why, sizeof why) & RISK_SECRET));
    CHECK(risk_flags("src/app.test.js", "+  it.skip('works', () => {\n", 0, why, sizeof why) & RISK_TESTS);
    CHECK(strstr(why, "skipped"));
    CHECK(risk_flags("tests/test_api.py", "-a\n-b\n-c\n-d\n-e\n-f\n-g\n", 0, why, sizeof why) & RISK_TESTS);
    CHECK(risk_flags("tests/test_api.py", NULL, 1, why, sizeof why) == (RISK_TESTS | RISK_DELETION) && strstr(why, "test file deleted"));
    CHECK(!(risk_flags("src/app.js", "+  it.skip('x')\n", 0, why, sizeof why) & RISK_TESTS));   /* only in test files */
    CHECK(risk_flags("package-lock.json", "+x\n", 0, why, sizeof why) == RISK_LOCKFILE && !strcmp(why, "lockfile"));
    CHECK(risk_flags(".github/workflows/ci.yml", "+x\n", 0, why, sizeof why) & RISK_CONFIG);
    CHECK(risk_flags("db/migrations/002_users.sql", "+x\n", 0, why, sizeof why) & RISK_MIGRATION);
    char big[4000] = "";
    for (int i = 0; i < 210; i++) strcat(big, "-x\n");
    CHECK(risk_flags("src/big.js", big, 0, why, sizeof why) & RISK_DELETION);
}

static void test_spec(void)
{
    SpecInfo s;
    char pr[1400];
    spec_parse("- [x] one\n- [ ] Log out\n", &s);
    spec_next_prompt(&s, pr, sizeof pr);
    CHECK(strstr(pr, "Work on the next item of the project spec (SPEC.md at the repository's top):\n\n  Log out\n\n") && strstr(pr, "tick it off in SPEC.md")
          && strstr(k_spec_loop_goal, "Do one item per turn"));
    spec_parse("# Spec\n\n- [x] Log in\n- [ ] Log out\n  * [ ] Remember me\n1. [X] Sign up\n- [] not an item\n- [ ]\n", &s);
    CHECK(s.total == 4 && s.done == 2 && !strcmp(s.next, "Log out") && s.next_line == 4);
    spec_parse("```\n- [ ] an example in a code block\n```\n- [x] real\n", &s);
    CHECK(s.total == 1 && s.done == 1 && spec_complete(&s) && !s.next_line);
    spec_parse("no checklist here\n", &s);
    CHECK(s.total == 0 && !spec_complete(&s));   /* nothing to complete */
    spec_parse(k_spec_template, &s);
    CHECK(s.total == 2 && s.done == 0 && !strcmp(s.next, "The first thing it must do"));
    char open_items[4][400];
    CHECK(spec_open_items("- [x] a\n- [ ] b\n```\n- [ ] not this\n```\n* [ ] c\n", open_items, 4) == 2 && !strcmp(open_items[0], "b") && !strcmp(open_items[1], "c"));
    spec_parse("- [ ] windows line\r\n- [x] done\r\n", &s);
    CHECK(s.total == 2 && !strcmp(s.next, "windows line"));
}

static void http_one_reply(void *arg)   /* a tiny server: one request, one canned answer */
{
    PlSock *l = arg, *c = pl_tcp_accept(l);
    if (!c) return;
    char req[4096];
    int len = 0;
    for (;;) {   /* the whole request: the body can come in a separate packet from the headers */
        int n = pl_sock_recv(c, req + len, (int)sizeof req - 1 - len, 3000);
        if (n <= 0) break;
        len += n;
        req[len] = 0;
        const char *he = strstr(req, "\r\n\r\n"), *cl = strstr(req, "Content-Length: ");
        if (he && (!cl || len - (int)(he + 4 - req) >= atoi(cl + 16))) break;
    }
    req[len] = 0;
    const char *ok = strstr(req, "POST /api/send HTTP/1.1") && strstr(req, "Authorization: Bearer tok9") && strstr(req, "{\"text\":\"hi\"}")
                         ? "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n\r\n{\"ok\":true}" : "HTTP/1.1 400 Bad\r\n\r\n{\"error\":\"bad request\"}";
    pl_sock_send(c, ok, strlen(ok));
    pl_sock_close(c);
}

static void test_http_client(void)
{
    char host[64], tok[64];
    int port;
    CHECK(http_parse_url("http://192.168.1.20:8765/?t=abc123", host, sizeof host, &port, tok, sizeof tok) && !strcmp(host, "192.168.1.20") && port == 8765 && !strcmp(tok, "abc123"));
    CHECK(http_parse_url("http://box/", host, sizeof host, &port, tok, sizeof tok) && port == 80 && !tok[0]);
    CHECK(!http_parse_url("ftp://x", host, sizeof host, &port, tok, sizeof tok));
    char err[100];
    PlSock *l = NULL;
    int lp = 0;
    for (int p = 38750; p < 38800 && !l; p++) { l = pl_tcp_listen(p, 0, err, sizeof err); if (l) lp = p; }
    CHECK(l != NULL);
    pl_thread_start(http_one_reply, l);
    int st = 0;
    char *body = http_request("127.0.0.1", lp, "POST", "/api/send", "tok9", "{\"text\":\"hi\"}", &st, err, sizeof err);
    CHECK(body && st == 200 && !strcmp(body, "{\"ok\":true}"));   /* the server saw the method, the token and the body */
    free(body);
    pl_sock_close(l);
    CHECK(http_request("127.0.0.1", 1, "GET", "/", NULL, NULL, &st, err, sizeof err) == NULL && err[0]);   /* nobody there */
}

static void test_memory(void)
{
    double sc[5] = { 0.5, 0, 2.0, 1.2, 0 };   /* the best, best first; nothing in common: left out */
    int top[5];
    CHECK(mem_top(sc, 5, top, 5) == 3 && top[0] == 2 && top[1] == 3 && top[2] == 0 && mem_top(sc, 5, top, 1) == 1 && top[0] == 2);
    char *dg = mem_digest("Fix the login", "- fix it\n", "Done: the token is refreshed.");
    CHECK(strstr(dg, "an earlier thread in this project (\"Fix the login\") worked on something related") && strstr(dg, "What it was asked:\n- fix it")
          && strstr(dg, "Its last answer:\nDone: the token is refreshed.") && strstr(dg, "check the code, since it may have changed since"));
    free(dg);
    dg = mem_digest("T", NULL, NULL);
    CHECK(strstr(dg, "(nothing recorded)") && strstr(dg, "(none)"));
    free(dg);
    const char *ti[5] = { "a", "b", "Websocket work", "Reconnect", "e" };
    char *ls = mem_list("reconnect", ti, top, mem_top(sc, 5, top, 5));
    CHECK(ls && !strcmp(ls, "Earlier threads in this project about \"reconnect\":\n1. Websocket work\n2. Reconnect\n3. a") && !mem_list("x", ti, top, 0));
    free(ls);
    const char *ws = "fix the websocket reconnect bug. The reconnect logic lives in src/ws.js; I added exponential backoff for reconnecting.";
    const char *css = "make the header sticky on mobile. I changed the header CSS to position: sticky.";
    double a = mem_score("the websocket reconnect is flaky again", ws), b = mem_score("the websocket reconnect is flaky again", css);
    CHECK(a > 0 && b == 0);                                    /* related, and not */
    CHECK(mem_score("sticky header on mobile safari", css) > mem_score("sticky header on mobile safari", ws));
    CHECK(mem_score("please fix this thing", ws) == 0);        /* only common words: nothing */
    CHECK(mem_score("websocket timeout handling", ws) == 0);   /* one shared word is a coincidence */
    CHECK(mem_score("", ws) == 0 && mem_score("websocket", NULL) == 0);
}

static void test_linear(void)   /* against tests/fake_linear.py */
{
    const char *log = "/tmp/c3_fake_linear_log.txt";
    remove(log);
    char err[200], cmd[300];
    snprintf(cmd, sizeof cmd, "python3 tests/fake_linear.py 38871 %s lin_api_testkey", log);
    PlProc *srv = pl_proc_start(cmd, NULL, NULL, NULL, NULL, NULL, err, sizeof err);
    CHECK(srv != NULL);
    wait_port(38871);
    LinearConn bad = { "lin_api_wrong", "http://127.0.0.1:38871/graphql" }, c = { "lin_api_testkey", "http://127.0.0.1:38871/graphql" };
    char name[80];
    CHECK(!linear_viewer(&bad, name, sizeof name, err, sizeof err) && strstr(err, "refused"));
    CHECK(linear_viewer(&c, name, sizeof name, err, sizeof err) && !strcmp(name, "Test User"));
    cJSON *mine = linear_issues(&c, NULL, err, sizeof err);
    CHECK(cJSON_GetArraySize(mine) == 2);
    cJSON_Delete(mine);
    cJSON *is = linear_issue(&c, "ENG-42", err, sizeof err);
    CHECK(is && !strcmp(cJSON_GetObjectItemCaseSensitive(is, "title")->valuestring, "Validate the PORT setting"));
    char *task = linear_task_text(is);
    CHECK(strstr(task, "ENG-42") && strstr(task, "Seen in production") && strstr(task, "commit message"));
    free(task);
    cJSON_Delete(is);
    CHECK(linear_issue(&c, "ENG-999", err, sizeof err) == NULL && strstr(err, "no Linear issue"));
    CHECK(linear_move(&c, "ENG-42", "In Review", "started", err, sizeof err));
    CHECK(linear_attach(&c, "ENG-42", "https://github.com/acme/app/pull/7", "Pull request #7", err, sizeof err));
    CHECK(linear_comment(&c, "ENG-42", "Done in c3code.", err, sizeof err));
    char *id = linear_create(&c, "ENG", "Add a health check", "From c3code.", err, sizeof err);
    CHECK(id && !strncmp(id, "ENG-1", 5));
    free(id);
    CHECK(linear_create(&c, "NOPE", "x", "y", err, sizeof err) == NULL && strstr(err, "no Linear team"));
    char *l = pl_read_file(log, NULL);
    CHECK(l && strstr(l, "\"state\": \"In Review\"") && strstr(l, "pull/7") && strstr(l, "Done in c3code.") && strstr(l, "Add a health check"));
    free(l);
    pl_proc_kill(srv);
    pl_proc_finish(srv, 2000);
}

static void test_turn_steps(void)
{
    char *log[] = {
        "{\"c3\":\"user\",\"text\":\"first\"}",
        "{\"c3\":\"text\",\"text\":\"ok\"}",
        "{\"c3\":\"user\",\"text\":\"fix the port\"}",
        "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Looking\"},{\"type\":\"tool_use\",\"id\":\"a\",\"name\":\"Read\",\"input\":{\"file_path\":\"C:\\\\p\\\\app.js\"}}]}}",
        "{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"a\",\"content\":\"const port = 3000;\"}]}}",
        "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"b\",\"name\":\"Edit\",\"input\":{\"file_path\":\"C:\\\\p\\\\app.js\",\"old_string\":\"const port = 3000;\",\"new_string\":\"const port = env;\\nexport default port;\"}},"
            "{\"type\":\"tool_use\",\"id\":\"c\",\"name\":\"Bash\",\"input\":{\"command\":\"npm test\"}}]}}",
        "{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"c\",\"content\":[{\"type\":\"text\",\"text\":\"1 passing\"}]},{\"type\":\"tool_result\",\"tool_use_id\":\"b\",\"content\":\"done\"}]}}",
        "{\"c3\":\"tool\",\"name\":\"Shell\",\"body\":\"git status\",\"lang\":\"sh\"}",
        "{\"c3\":\"tool_result\",\"text\":\"clean\"}",
        "{\"c3\":\"tool\",\"name\":\"Edit\",\"detail\":\"app.js\",\"body\":\"@@ -1 +1 @@\\n-a\\n+b\"}",
        "{\"type\":\"result\",\"subtype\":\"success\"}",
    };
    int n = (int)(sizeof log / sizeof log[0]), from, to;
    CHECK(turn_bounds(log, n, -1, &from, &to) && from == 2 && to == n);   /* the last turn */
    CHECK(turn_bounds(log, n, 1, &from, &to) && from == 0 && to == 2);    /* the turn containing line 1 */
    TurnStep *s;
    int k = turn_steps(log, 2, n, &s);
    CHECK(k == 5);
    if (k == 5) {
        CHECK(s[0].kind == STEP_READ && s[0].path && !strcmp(s[0].path, "C:\\p\\app.js") && s[0].result && !strcmp(s[0].result, "const port = 3000;"));
        CHECK(s[1].kind == STEP_EDIT && !strcmp(s[1].lang, "diff") && !strcmp(s[1].body, "-const port = 3000;\n+const port = env;\n+export default port;\n"));
        CHECK(s[1].result && !strcmp(s[1].result, "done"));              /* matched by id, out of order */
        CHECK(s[2].kind == STEP_COMMAND && !strcmp(s[2].body, "npm test") && !strcmp(s[2].result, "1 passing"));   /* text blocks */
        CHECK(s[3].kind == STEP_COMMAND && !strcmp(s[3].result, "clean"));   /* Codex / ACP, normalised */
        CHECK(s[4].kind == STEP_EDIT && !strcmp(s[4].path, "app.js") && !strcmp(s[4].lang, "diff") && !s[4].result);
    }
    turn_steps_free(s, k);
    char *sub[] = {   /* a subagent's steps carry its Task call's id */
        "{\"c3\":\"user\",\"text\":\"look\"}",
        "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"t1\",\"name\":\"Task\",\"input\":{\"description\":\"Find it\"}}]}}",
        "{\"type\":\"assistant\",\"parent_tool_use_id\":\"t1\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"r1\",\"name\":\"Read\",\"input\":{\"file_path\":\"a.js\"}}]}}",
    };
    k = turn_steps(sub, 0, 3, &s);
    CHECK(k == 2 && !s[0].parent && s[1].parent && !strcmp(s[1].parent, "t1"));
    turn_steps_free(s, k);
    char *none[] = { "{\"c3\":\"info\",\"text\":\"x\"}" };
    CHECK(!turn_bounds(none, 1, -1, &from, &to));
    CHECK(turn_steps(none, 0, 1, &s) == 0); turn_steps_free(s, 0);
}

static void test_md_html(void)
{
    const char *md = "# Title\n\nSome **bold** and `code`.\n\n```js\nconst x = 1;\n```\n\n<script>alert(1)</script>\n\n"
                     "[bad](javascript:alert(1)) [good](https://example.com) [rel](docs/a.md)\n\n- [x] done\n- [ ] todo\n\n| a | b |\n|---|---|\n| 1 | 2 |\n";
    char *h = md_to_html(md, strlen(md));
    CHECK(h != NULL);
    if (h) {
        CHECK(strstr(h, "<h1>Title</h1>") != NULL);
        CHECK(strstr(h, "<strong>bold</strong>") && strstr(h, "<code>code</code>"));
        CHECK(strstr(h, "<span class=\"kw\">const</span>") != NULL);         /* code coloured by the lexer */
        CHECK(!strstr(h, "<script>") && strstr(h, "&lt;script&gt;"));        /* raw HTML: shown, never run */
        CHECK(!strstr(h, "javascript:") || !strstr(h, "href=\"javascript"));  /* no unsafe link */
        CHECK(!strstr(h, "href=\"javascript"));
        CHECK(strstr(h, "href=\"https://example.com\"") && strstr(h, "href=\"docs/a.md\""));
        CHECK(strstr(h, "checked disabled") && strstr(h, "<table>") && strstr(h, "<td>1</td>"));
    }
    free(h);
    char *e = html_escape("a<b & \"c\""); CHECK_STR(e, "a&lt;b &amp; &quot;c&quot;"); free(e);
}

static void test_push_req(void)
{
    PushReq r;
    CHECK(push_ntfy("https://ntfy.sh/my-topic", "c3code: T\r\nX-Evil: 1", "Turn finished", "white_check_mark", &r));
    CHECK_STR(r.url, "https://ntfy.sh/my-topic");
    CHECK(strstr(r.headers, "Title: c3code: T  X-Evil: 1\r\n") != NULL);   /* one header line: no injection */
    CHECK(strstr(r.headers, "Tags: white_check_mark\r\n") && !strcmp(r.body, "Turn finished"));
    push_req_free(&r);
    CHECK(!push_ntfy("file:///etc/passwd", "t", "m", NULL, &r));            /* web addresses only */
    CHECK(push_telegram(NULL, "123:ABC", "42", "c3code", "Needs you: \"approve\"", &r));
    CHECK_STR(r.url, "https://api.telegram.org/bot123:ABC/sendMessage");
    cJSON *j = cJSON_Parse(r.body);
    CHECK(j && !strcmp(cJSON_GetObjectItemCaseSensitive(j, "chat_id")->valuestring, "42"));
    CHECK(j && !strcmp(cJSON_GetObjectItemCaseSensitive(j, "text")->valuestring, "c3code\nNeeds you: \"approve\""));   /* JSON-escaped properly */
    cJSON_Delete(j);
    push_req_free(&r);
    CHECK(push_telegram("http://127.0.0.1:9", "1:x", "7", NULL, "m", &r) && !strcmp(r.url, "http://127.0.0.1:9/bot1:x/sendMessage"));
    push_req_free(&r);
    CHECK(!push_telegram(NULL, "../x", "7", "t", "m", &r) && !push_telegram(NULL, "1:x", "", "t", "m", &r));   /* no path tricks; needs a chat */
}

static void test_usage_line(void)
{
    double c, k;
    long long ts;
    CHECK(usage_line("{\"type\":\"result\",\"total_cost_usd\":0.25,\"usage\":{\"input_tokens\":100,\"output_tokens\":50,\"cache_read_input_tokens\":1000},\"c3ts\":1790000000}", &c, &k, &ts));
    CHECK(c == 0.25 && k == 1150 && ts == 1790000000);
    CHECK(usage_line("{\"c3\":\"done\",\"text\":\"Done\",\"cost\":0.1,\"tokens\":500}", &c, &k, &ts) && c == 0.1 && k == 500 && ts == -1);
    CHECK(!usage_line("{\"c3\":\"user\",\"text\":\"the result is done\"}", &c, &k, &ts));   /* words in text aren't events */
    CHECK(!usage_line("not json \"result\"", &c, &k, &ts) && !usage_line(NULL, &c, &k, &ts));
    CHECK(usage_days_between(1790000000, 1790000000 + 3600) <= 1 && usage_days_between(1790000000, 1790000000 + 3 * 86400) == 3);
}

static void test_update_check(void)
{
    char u[600];
    CHECK(update_feed_url("me/c3code", u, sizeof u) && !strcmp(u, "https://api.github.com/repos/me/c3code/releases/latest"));
    CHECK(update_feed_url("https://example.com/feed.json", u, sizeof u) && !strcmp(u, "https://example.com/feed.json"));
    CHECK(!update_feed_url("", u, sizeof u) && !update_feed_url("me/c3code/x", u, sizeof u) && !update_feed_url("me/c3 code", u, sizeof u));
    UpdateInfo i;
    const char *gh = "{\"tag_name\":\"v0.83\",\"body\":\"New: things.\",\"assets\":[{\"name\":\"c3code-v0.83.zip\",\"browser_download_url\":\"https://g/x.zip\"},"
                     "{\"name\":\"c3code.exe\",\"browser_download_url\":\"https://g/c3code.exe\",\"digest\":\"sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"}]}";
    CHECK(update_parse(gh, &i) && !strcmp(i.version, "v0.83") && !strcmp(i.url, "https://g/c3code.exe") && !strcmp(i.notes, "New: things.") && strlen(i.sha256) == 64);
    CHECK(update_parse("{\"version\":\"0.84\",\"url\":\"http://127.0.0.1:1/c3code.exe\",\"notes\":\"n\"}", &i) && !strcmp(i.version, "0.84") && !i.sha256[0]);
    CHECK(!update_parse("{\"version\":\"0.84\",\"url\":\"file:///c:/evil.exe\"}", &i));   /* web addresses only */
    CHECK(!update_parse("{\"tag_name\":\"v1\",\"assets\":[]}", &i) && !update_parse("nope", &i));
    CHECK(update_newer("v0.83", "0.82") && update_newer("0.10", "0.9") && update_newer("1.0", "0.99") && update_newer("0.82.1", "0.82"));
    CHECK(!update_newer("0.82", "0.82") && !update_newer("0.81", "0.82") && !update_newer("v0.82", "0.82.0"));
}

static void test_sha256(void)
{
    char h[65];
    sha256_hex("", 0, h); CHECK_STR(h, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    sha256_hex("abc", 3, h); CHECK_STR(h, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";   /* two blocks */
    sha256_hex(two, strlen(two), h); CHECK_STR(h, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

static void test_keyring(void)   /* the POSIX platform's secrets, against a stand-in secret-tool */
{
    char dir[256], path[1200], *old = getenv("PATH") ? strdup(getenv("PATH")) : strdup("/usr/bin:/bin");
    snprintf(dir, sizeof dir, "/tmp/c3keyring-%d", (int)getpid());
    mkdir(dir, 0700);
    setenv("FAKE_KEYRING_DIR", dir, 1);
    snprintf(path, sizeof path, "%s/tests/fake_bin:%s", getenv("PWD") ? getenv("PWD") : ".", old);
    setenv("PATH", path, 1);
    const char *secret = "lin_api_TOP-SECRET \"quoted\" value";
    char *ref = pl_protect(secret);
    CHECK(ref && !strncmp(ref, "keyring:", 8) && strlen(ref) == 40 && !strstr(ref, "SECRET"));   /* a reference, not the secret */
    char *back = ref ? pl_unprotect(ref) : NULL;
    CHECK(back && !strcmp(back, secret));
    char logp[300];
    snprintf(logp, sizeof logp, "%s/argv.log", dir);
    char *log = pl_read_file(logp, NULL);
    CHECK(log && strstr(log, "store") && !strstr(log, "SECRET"));   /* never on a command line */
    CHECK(!pl_unprotect("keyring:../../etc/passwd0000000000000000") && !pl_unprotect("keyring:abc") && !pl_unprotect(secret));
    CHECK(!pl_unprotect("keyring:00000000000000000000000000000000"));   /* not in the keyring */
    setenv("PATH", "/nonexistent", 1);
    CHECK(pl_protect(secret) == NULL);   /* no keyring: nothing sealed, never plain text */
    setenv("PATH", old, 1);
    free(ref); free(back); free(log); free(old);
    char cmd[400];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    int c;
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &c));
}

static void test_pack_core(void)
{
    PackManifest m;
    CHECK(pack_manifest_parse("{\"name\":\"Acme Team\",\"version\":\"1.4.0\",\"description\":\"Our ways\"}", &m) && !strcmp(m.name, "Acme Team") && !strcmp(m.version, "1.4.0"));
    CHECK(!pack_manifest_parse("{\"version\":\"1\"}", &m) && strstr(m.error, "\"name\"") && !pack_manifest_parse("{\"name\":\"x\"}", &m) && strstr(m.error, "version") && !pack_manifest_parse("nope", &m));
    CHECK(pack_version_newer("1.10.0", "1.9.2") && !pack_version_newer("1.9.2", "1.10.0") && !pack_version_newer("2.0", "2.0.0") && pack_version_newer("2.0.1", "2.0") && pack_version_newer("1", "0"));
    char sl[64];
    pack_slug("Acme Team / Web!", sl, sizeof sl);
    CHECK(!strcmp(sl, "acme-team-web"));
    char *t1 = pack_section_merge("# Our project\n\nUse tabs.\n", "Acme", "1.0.0", "- Write tests first.\n");
    CHECK(strstr(t1, "# Our project\n\nUse tabs.\n\n<!-- c3code team pack: Acme (1.0.0). Kept up to date") && strstr(t1, "-->\n- Write tests first.\n<!-- end of team pack: Acme -->") && pack_section_has(t1, "Acme"));
    char *t1b = malloc(strlen(t1) + 40);
    sprintf(t1b, "%s\nMine after.\n", t1);
    char *t2 = pack_section_merge(t1b, "Acme", "1.1.0", "- Write tests first.\n- Small commits.\n");   /* replaced in place; the rest kept */
    CHECK(strstr(t2, "(1.1.0)") && strstr(t2, "- Small commits.") && !strstr(t2, "(1.0.0)") && strstr(t2, "Use tabs.") && strstr(t2, "Mine after.") && strstr(t2, "<!-- end of team pack: Acme -->\n\nMine after."));
    char *t3 = pack_section_merge(t2, "Acme", NULL, NULL);   /* taken out */
    CHECK(!pack_section_has(t3, "Acme") && strstr(t3, "Use tabs.") && strstr(t3, "Mine after.") && !strstr(t3, "Write tests first"));
    free(t1); free(t1b); free(t2); free(t3);
    char *nt = pack_section_merge(NULL, "Acme", "1.0.0", "x");
    CHECK(!strncmp(nt, "<!-- c3code team pack: Acme (1.0.0)", 35));
    free(nt);
    const char *pk[2] = { "{\"mcpServers\":{\"db\":{\"command\":\"pack-db\"},\"search\":{\"command\":\"s\"}}}", "{\"mcpServers\":{\"wiki\":{\"command\":\"w\"}}}" };
    char *mj = pack_mcp_merge("{\"mcpServers\":{\"db\":{\"command\":\"mine-db\"}}}", pk, 2);
    CHECK(mj && strstr(mj, "mine-db") && !strstr(mj, "pack-db") && strstr(mj, "\"search\"") && strstr(mj, "\"wiki\""));   /* the project's win */
    free(mj);
    CHECK(!pack_mcp_merge(NULL, pk, 0));
    mj = pack_mcp_merge(NULL, pk, 1);
    CHECK(mj && strstr(mj, "pack-db"));
    free(mj);
    cJSON *mine = cJSON_Parse("{\"0\":{\"quick\":\"haiku\"}}"), *pr = cJSON_Parse("{\"0\":{\"quick\":\"x\"},\"1\":{\"deep\":\"gpt\"}}");
    CHECK(pack_routing_merge(mine, pr) == 1 && !strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(mine, "0"), "quick")), "haiku")
          && cJSON_GetObjectItemCaseSensitive(mine, "1"));
    cJSON_Delete(mine); cJSON_Delete(pr);
    char src[200], dst[220], cmd[1800];   /* a pack in a git repository: fetched, then a newer version */
    snprintf(src, sizeof src, "/tmp/c3pack-%d", (int)getpid());
    snprintf(dst, sizeof dst, "%s-clone", src);
    snprintf(cmd, sizeof cmd, "rm -rf %s %s && mkdir -p %s/plugins/hi && cd %s && git init -q -b main && git config user.email t@t && git config user.name T && "
             "printf '{\"name\":\"Acme\",\"version\":\"1.0.0\"}' > pack.json && printf -- '- tests first\\n' > AGENTS.md && printf '## Fix\\nx\\n## Ship\\ny\\n' > recipes.md && "
             "printf '{\"name\":\"Hi\",\"commands\":[{\"title\":\"Hi\",\"run\":\"echo hi\"}]}' > plugins/hi/plugin.json && printf '{\"claude\":{\"quick\":\"h\"}}' > routing.json && "
             "printf '{\"mcpServers\":{\"a\":{\"command\":\"a\"},\"b\":{\"command\":\"b\"}}}' > mcp.json && git add -A && git commit -qm v1", src, dst, src, src);
    CHECK(system(cmd) == 0);
    char err[300] = "", nv[32] = "";
    CHECK(pack_fetch(src, dst, err, sizeof err));
    PackContents c;
    pack_contents(dst, &c);
    CHECK(c.rules && c.recipes == 2 && c.plugins == 1 && c.routing_agents == 1 && c.mcp_servers == 2);
    char *pj = pack_file(dst, "pack.json"), sum[400];
    pack_manifest_parse(pj, &m);
    free(pj);
    pack_summary(&m, &c, sum, sizeof sum);
    CHECK(!strcmp(sum, "Acme 1.0.0 brings: the team's rules (AGENTS.md), 2 recipes, 1 plugin, model routing for 1 agent and 2 MCP servers."));
    CHECK(pack_update_check(dst, "1.0.0", nv, sizeof nv, err, sizeof err) == 0 && !strcmp(nv, "1.0.0"));   /* up to date */
    snprintf(cmd, sizeof cmd, "cd %s && printf '{\"name\":\"Acme\",\"version\":\"1.1.0\"}' > pack.json && printf -- '- tests first\\n- small commits\\n' > AGENTS.md && git commit -qam v1.1", src);
    CHECK(system(cmd) == 0);
    CHECK(pack_update_check(dst, "1.0.0", nv, sizeof nv, err, sizeof err) == 1 && !strcmp(nv, "1.1.0") && pack_update(dst));
    char *ag = pack_file(dst, "AGENTS.md");
    CHECK(ag && strstr(ag, "small commits"));
    free(ag);
    CHECK(!pack_fetch("/nowhere/at/all", "/tmp/c3pack-none", err, sizeof err) && strstr(err, "git couldn't fetch it"));
    char top[240], fp[300];   /* its rules in a project: AGENTS.md's part, CLAUDE.md importing it (what was there stays) */
    snprintf(top, sizeof top, "%s-proj", src);
    pl_make_dir(top);
    snprintf(fp, sizeof fp, "%s/CLAUDE.md", top);
    pl_write_file(fp, "Mine.\n", 6);
    CHECK(pack_rules_apply(top, "Acme", "1.1.0", "- small commits\n"));
    char *cl = pl_read_file(fp, NULL);
    snprintf(fp, sizeof fp, "%s/AGENTS.md", top);
    char *agm = pl_read_file(fp, NULL);
    CHECK(cl && !strcmp(cl, "@AGENTS.md\n\nMine.\n") && agm && pack_section_has(agm, "Acme") && strstr(agm, "- small commits"));
    free(cl); free(agm);
    CHECK(pack_rules_apply(top, "Acme", NULL, NULL));
    agm = pl_read_file(fp, NULL);
    CHECK(agm && !pack_section_has(agm, "Acme"));
    free(agm);
    CHECK(pack_remove_dir(dst) && !pl_exists(dst) && pack_remove_dir(top) && !pl_exists(top));   /* a pack's folder, with all in it (.git too) */
    snprintf(cmd, sizeof cmd, "rm -rf %s %s", src, dst);
    CHECK(system(cmd) == 0);
}

static int team_status_cb(void *ctx, const char *uid) { const char *done = ctx; return strstr(done, uid) ? (strstr(uid, "bad") ? 2 : 1) : 0; }

static void test_team_core(void)
{
    static Team T;
    const char *ag[] = { "claude", "codex" };
    char err[300];
    memset(&T, 0, sizeof T);
    team_clear(&T);
    char *pp = team_plan_prompt("Split the parser and test it", ag, 2);
    CHECK(strstr(pp, "Split the parser and test it") && strstr(pp, ": claude, codex.") && strstr(pp, "## <name>: <title>") && strstr(pp, "after: <"));
    free(pp);
    const char *plan = "Here's the plan.\n```\n## Refactor: Split the parser\nagent: Claude\nafter: -\nMove the lexer into lexer.c.\nKeep the API.\n\n"
                       "## api tests: Tests for the parser\nagent: codex\nafter: refactor\nTest every function.\n\n## docs: Write the docs\nafter: none\n```\n";
    CHECK(team_plan_parse(&T, plan, ag, 2, err, sizeof err) && T.n == 3);
    CHECK(!strcmp(T.t[0].key, "refactor") && !strcmp(T.t[0].title, "Split the parser") && !strcmp(T.t[0].agent, "claude") && T.t[0].nafter == 0);
    CHECK(!strcmp(T.t[0].prompt, "Move the lexer into lexer.c.\nKeep the API."));
    CHECK(!strcmp(T.t[1].key, "api-tests") && !strcmp(T.t[1].agent, "codex") && T.t[1].nafter == 1 && !strcmp(T.t[1].after[0], "refactor"));
    CHECK(!strcmp(T.t[2].agent, "claude") && !strcmp(T.t[2].prompt, "Write the docs") && T.t[2].nafter == 0);   /* no agent: the first; no prompt: its title */
    char *txt = team_plan_text(&T);
    static Team U;
    memset(&U, 0, sizeof U);
    CHECK(strstr(txt, "## api-tests: Tests for the parser\nagent: codex\nafter: refactor\nTest every function.\n") && team_plan_parse(&U, txt, ag, 2, err, sizeof err) && U.n == 3 && !strcmp(U.t[1].after[0], "refactor"));
    free(txt);
    CHECK(!team_plan_parse(&U, "## a: x\nafter: b\n## b: y\nafter: a\n", ag, 2, err, sizeof err) && strstr(err, "in a loop") && U.n == 3);   /* refused: the old plan stays */
    CHECK(!team_plan_parse(&U, "## a: x\nafter: nope\n", ag, 2, err, sizeof err) && strstr(err, "waits for \"nope\", which isn't in the plan"));
    CHECK(!team_plan_parse(&U, "## a: x\nagent: gemini\n", ag, 2, err, sizeof err) && strstr(err, "isn't one of the agents here (claude, codex)"));
    CHECK(!team_plan_parse(&U, "## a: x\n## a: y\n", ag, 2, err, sizeof err) && strstr(err, "Two tasks are called \"a\""));
    CHECK(!team_plan_parse(&U, "just words", ag, 2, err, sizeof err) && strstr(err, "no tasks"));
    CHECK(!team_plan_parse(&U, "## a: x\nafter: a\n", ag, 2, err, sizeof err) && strstr(err, "waits for itself"));
    /* a run, with git: refactor and docs at once; api-tests after refactor, from its work; then the merge */
    char dir[] = "/tmp/c3teamXXXXXX", cmd[1400], p[1400];
    if (!mkdtemp(dir)) { CHECK(0); return; }
    int code;
    snprintf(cmd, sizeof cmd, "cd %s && mkdir proj && cd proj && git init -q -b main && git config user.email t@t && git config user.name T && echo a > a.txt && git add -A && git commit -qm first", dir);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    char proj[1100];
    snprintf(proj, sizeof proj, "%s/proj", dir);
    CHECK(team_start(&T, proj, "Split the parser", 2, '/', 1, err, sizeof err) && T.active && !strcmp(T.base, "main") && !strncmp(T.branch, "c3/team-split-the-parser", 24) && pl_exists(T.path));
    int i = team_next(&T);
    CHECK(i == 0);
    char *pr = team_task_begin(&T, i, '/', 2, err, sizeof err);
    CHECK(pr && strstr(pr, "Your task (\"refactor\"): Split the parser") && strstr(pr, "Move the lexer") && strstr(pr, "Don't commit") && !strstr(pr, "already in this folder") && pl_exists(T.t[0].path));
    free(pr);
    team_task_started(&T, 0, "u-ref");
    CHECK(team_next(&T) == 2);   /* docs doesn't wait: it runs too; api-tests waits */
    pr = team_task_begin(&T, 2, '/', 3, err, sizeof err);
    free(pr);
    team_task_started(&T, 2, "u-docs");
    CHECK(team_next(&T) == -1 && team_running(&T) == 2);   /* two at a time */
    snprintf(p, sizeof p, "%s/lexer.c", T.t[0].path);
    pl_write_file(p, "lexer\n", 6);
    snprintf(p, sizeof p, "%s/docs.md", T.t[2].path);
    pl_write_file(p, "docs\n", 5);
    CHECK(team_reap(&T, team_status_cb, "u-ref") == 1 && T.t[0].state == TK_DONE && T.t[2].state == TK_RUNNING);
    i = team_next(&T);
    CHECK(i == 1);
    pr = team_task_begin(&T, i, '/', 4, err, sizeof err);
    snprintf(p, sizeof p, "%s/lexer.c", T.t[1].path);
    CHECK(pr && strstr(pr, "already in this folder: \"refactor\" (Split the parser)") && pl_exists(p));   /* it starts from refactor's work */
    free(pr);
    team_task_started(&T, 1, "u-tests");
    snprintf(p, sizeof p, "%s/test.c", T.t[1].path);
    pl_write_file(p, "test\n", 5);
    CHECK(team_reap(&T, team_status_cb, "u-docs u-tests") == 2 && T.t[1].state == TK_DONE && T.t[2].state == TK_DONE && team_settled(&T));
    char *g = team_graph(&T, 1);
    CHECK(strstr(g, "\xE2\x9C\x93 api-tests [codex] Tests for the parser (after refactor): done\n") != NULL);
    free(g);
    g = team_graph(&T, 0);
    CHECK(strstr(g, "\nrefactor [claude] Split the parser: done\n") || !strncmp(g, "refactor [claude] Split the parser: done\n", 41));
    free(g);
    cJSON *js = team_to_json(&T);
    memset(&U, 0, sizeof U);
    CHECK(js && team_from_json(&U, js) && U.n == 3 && U.held && U.t[1].state == TK_DONE && !strcmp(U.t[1].after[0], "refactor") && !strcmp(U.branch, T.branch));
    cJSON_Delete(js);
    char tp[1024];
    snprintf(tp, sizeof tp, "%s", T.path);
    CHECK(team_finish(&T) == 1 && T.finished == 1 && strstr(T.note, "3 of 3 tasks landed") && !pl_exists(tp));
    snprintf(p, sizeof p, "%s/test.c", proj);
    char p2[1400];
    snprintf(p2, sizeof p2, "%s/docs.md", proj);
    CHECK(pl_exists(p) && pl_exists(p2));   /* all of it, in the project */
    /* a failure stops what's after it; a conflict too */
    memset(&T, 0, sizeof T);
    team_clear(&T);
    CHECK(team_plan_parse(&T, "## one: x\n## two: y\nafter: one\n## three: z\nafter: two\n## other: w\n", ag, 2, err, sizeof err));
    CHECK(team_start(&T, proj, "Second", 4, '/', 5, err, sizeof err));
    free(team_task_begin(&T, 0, '/', 6, err, sizeof err));
    team_task_started(&T, 0, "u-bad");
    free(team_task_begin(&T, 3, '/', 7, err, sizeof err));
    team_task_started(&T, 3, "u-other");
    team_reap(&T, team_status_cb, "u-bad");
    CHECK(T.t[0].state == TK_FAILED && T.t[1].state == TK_BLOCKED && T.t[2].state == TK_BLOCKED && T.t[3].state == TK_RUNNING && strstr(T.t[2].note, "\"two\" didn't land"));
    team_stop(&T);
    CHECK(team_next(&T) == -1 && !team_settled(&T));
    snprintf(p, sizeof p, "%s/a.txt", T.t[3].path);
    pl_write_file(p, "changed by other\n", 17);
    snprintf(p, sizeof p, "%s/a.txt", T.path);   /* the team's branch changed the same line meanwhile: a conflict */
    pl_write_file(p, "changed on the team branch\n", 27);
    snprintf(cmd, sizeof cmd, "cd '%s' && git -c user.name=t -c user.email=t@t commit -qam meanwhile", T.path);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    team_reap(&T, team_status_cb, "u-other");
    CHECK(T.t[3].state == TK_CONFLICT && strstr(T.t[3].note, "conflicts") && team_settled(&T));
    snprintf(cmd, sizeof cmd, "cd '%s' && git status --porcelain | wc -l", T.path);
    char *st = pl_run(cmd, NULL, NULL, 4096, 20000, &code);
    CHECK(st && atoi(st) == 0);   /* the merge was taken back */
    free(st);
    CHECK(team_finish(&T) == 0 && strstr(T.note, "Nothing landed"));
    snprintf(cmd, sizeof cmd, "cd '%s' && git branch --list 'c3/*' | wc -l", proj);
    st = pl_run(cmd, NULL, NULL, 4096, 20000, &code);
    CHECK(st && atoi(st) == 2);   /* the branches of the two that didn't land stay, with their work */
    free(st);
    snprintf(cmd, sizeof cmd, "rm -rf %s %s/../proj.worktrees", dir, proj);
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

typedef struct { SCHED_NODE; char extra[8]; } SchedT;   /* a task of one's own, as the scheduler's node */

static void test_sched_core(void)
{
    SchedT n[5];
    memset(n, 0, sizeof n);
    const char *keys[5] = { "a", "b", "c", "d", "e" };
    for (int i = 0; i < 5; i++) snprintf(n[i].key, sizeof n[i].key, "%s", keys[i]);
    snprintf(n[1].after[n[1].nafter++], 24, "a");   /* b after a, c after b, e after c and d */
    snprintf(n[2].after[n[2].nafter++], 24, "b");
    snprintf(n[4].after[n[4].nafter++], 24, "c");
    snprintf(n[4].after[n[4].nafter++], 24, "d");
    SchedSet S = SCHED_SET(n, 5);
    char err[200];
    CHECK(sched_at(S, 3) == &n[3].node && sched_find(S, "c") == 2 && sched_find(S, "z") == -1 && sched_check(S, err, sizeof err));
    CHECK(sched_next(S, 2, 0) == 0 && sched_ready(S, 3) && !sched_ready(S, 1));
    sched_started(S, 0, "ua");
    CHECK(sched_next(S, 2, 0) == 3 && !strcmp(n[0].uid, "ua"));
    sched_started(S, 3, "ud");
    CHECK(sched_next(S, 2, 0) == -1 && sched_running(S) == 2 && sched_next(S, 3, 1) == -1);   /* no room; held: nothing */
    n[3].state = SK_DONE;
    CHECK(sched_fail(S, 0, SK_FAILED, "its turn failed") == 3 && n[1].state == SK_BLOCKED && n[2].state == SK_BLOCKED && n[4].state == SK_BLOCKED);   /* and after them */
    CHECK(!strcmp(n[0].note, "its turn failed") && !strcmp(n[2].note, "\"b\" didn't land") && sched_settled(S, 0));
    int w, r, d, f;
    sched_counts(S, &w, &r, &d, &f);
    CHECK(w == 0 && r == 0 && d == 1 && f == 4);
    for (int i = 0; i < 5; i++) n[i].state = SK_WAITING;
    sched_stop(S);
    CHECK(n[0].state == SK_STOPPED && sched_next(S, 2, 0) == -1 && sched_settled(S, 1));
    sched_resume(S);
    CHECK(n[0].state == SK_WAITING && !n[0].note[0] && sched_next(S, 2, 0) == 0 && !sched_settled(S, 0));
    snprintf(n[0].after[n[0].nafter++], 24, "c");   /* a after c: a loop */
    CHECK(!sched_check(S, err, sizeof err) && strstr(err, "in a loop"));
    CHECK(sched_busy(SK_JUDGING) && sched_busy(SK_LANDING) && !sched_busy(SK_DONE) && sched_ended(SK_CONFLICT) && !sched_ended(SK_STOPPED));
    CHECK(!strcmp(sched_word(SK_JUDGING), "judging") && sched_word_state("blocked") == SK_BLOCKED && sched_word_state("x") == -1);
    CHECK(sched_after_verdict(0, 0) == SA_GO && sched_after_verdict(0, 1) == SA_WAIT && sched_after_verdict(1, 0) == SA_GIVE_BACK);
    CHECK(BT_QUEUED == 0 && BT_RUNNING == 1 && BT_DONE == 2 && BT_FAILED == 3 && BT_STOPPED == 4 && (int)TK_DONE == (int)SK_DONE);   /* (a batch's saved states stay as they were) */
}

static void test_team_race(void)   /* a race step: each agent tries it, the judge picks, the winner lands */
{
    static Team T;
    const char *ag[] = { "claude", "codex" };
    char err[300], dir[] = "/tmp/c3raceXXXXXX", cmd[1400], p[1400], proj[1100];
    memset(&T, 0, sizeof T);
    team_clear(&T);
    CHECK(team_plan_parse(&T, "## fix: Fix the bug\nagent: claude, codex\nFix it.\n\n## docs: Write it up\nafter: fix\n", ag, 2, err, sizeof err));
    CHECK(T.t[0].nagents == 2 && !strcmp(T.t[0].agents[1], "codex") && !strcmp(T.t[0].agent, "claude") && T.t[1].nagents == 1);
    char *txt = team_plan_text(&T);
    CHECK(strstr(txt, "## fix: Fix the bug\nagent: claude, codex\n") != NULL);
    free(txt);
    static Team U;
    memset(&U, 0, sizeof U);
    CHECK(!team_plan_parse(&U, "## a: x\nagent: claude, claude\n", ag, 2, err, sizeof err) && strstr(err, "names claude twice"));
    if (!mkdtemp(dir)) { CHECK(0); return; }
    int code;
    snprintf(cmd, sizeof cmd, "cd %s && mkdir proj && cd proj && git init -q -b main && git config user.email t@t && git config user.name T && echo a > a.txt && git add -A && git commit -qm first", dir);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    snprintf(proj, sizeof proj, "%s/proj", dir);
    CHECK(team_start(&T, proj, "Fix it", 2, '/', 11, err, sizeof err));
    CHECK(team_next(&T) == 0);
    char *pr = team_task_begin(&T, 0, '/', 12, err, sizeof err);
    CHECK(pr && team_attempts(&T, 0) == 2 && pl_exists(team_attempt_path(&T, 0, 0)) && pl_exists(team_attempt_path(&T, 0, 1)) && strcmp(team_attempt_path(&T, 0, 0), team_attempt_path(&T, 0, 1)));
    CHECK(!strcmp(team_attempt_agent(&T, 0, 1), "codex") && team_attempts(&T, 1) == 1);
    free(pr);
    team_attempt_started(&T, 0, 0, "r-claude");
    team_attempt_started(&T, 0, 1, "r-codex");
    CHECK(T.t[0].state == TK_RUNNING && team_next(&T) == -1);
    snprintf(p, sizeof p, "%s/claude.txt", team_attempt_path(&T, 0, 0));
    pl_write_file(p, "claude's fix\n", 13);
    snprintf(p, sizeof p, "%s/codex.txt", team_attempt_path(&T, 0, 1));
    pl_write_file(p, "codex's fix\n", 12);
    team_reap(&T, team_status_cb, "r-claude");
    CHECK(T.t[0].state == TK_RUNNING && T.t[0].a[0].state == TK_DONE && T.t[0].a[1].state == TK_RUNNING);   /* one's done: the other's still trying */
    char *g = team_graph(&T, 0);
    CHECK(strstr(g, "fix [claude, codex] Fix the bug: running (claude done, codex running)") != NULL);
    free(g);
    team_reap(&T, team_status_cb, "r-claude r-codex");
    CHECK(T.t[0].state == TK_JUDGING && team_judging(&T) == 0 && team_running(&T) == 1 && !team_settled(&T));
    char *jp = team_judge_prompt(&T, 0);
    CHECK(jp && strstr(jp, "WINNER: <number>") && strstr(jp, "Attempt 1 (claude)") && strstr(jp, "+claude's fix") && strstr(jp, "Attempt 2 (codex)") && strstr(jp, "+codex's fix"));
    free(jp);
    T.t[0].judge_asked = 1;
    CHECK(team_judging(&T) == -1);
    char loser[1024];
    snprintf(loser, sizeof loser, "%s", T.t[0].a[0].path);
    CHECK(team_judged(&T, 0, "Comparing...\nWINNER: 2\nCodex's is smaller.") && T.t[0].state == TK_DONE && T.t[0].winner == 1 && strstr(T.t[0].note, "codex won: Codex's is smaller."));
    CHECK(!pl_exists(loser));   /* the one that didn't win: gone */
    snprintf(p, sizeof p, "%s/codex.txt", T.path);
    char p2[1400];
    snprintf(p2, sizeof p2, "%s/claude.txt", T.path);
    CHECK(pl_exists(p) && !pl_exists(p2));   /* the winner's work landed on the team's branch, the other's didn't */
    cJSON *js = team_to_json(&T);
    memset(&U, 0, sizeof U);
    CHECK(team_from_json(&U, js) && U.t[0].nagents == 2 && U.t[0].winner == 1 && !strcmp(U.t[0].a[1].agent, "codex") && U.t[0].a[1].state == TK_DONE);
    cJSON_Delete(js);
    CHECK(team_next(&T) == 1);   /* what waited for it goes on */
    free(team_task_begin(&T, 1, '/', 13, err, sizeof err));
    team_task_started(&T, 1, "r-docs");
    team_reap(&T, team_status_cb, "r-docs");
    CHECK(T.t[1].state == TK_DONE && team_settled(&T) && team_finish(&T) == 1);
    snprintf(p, sizeof p, "%s/codex.txt", proj);
    CHECK(pl_exists(p));
    /* one attempt fails: the other lands without a judge; an unclear judge: the first that finished well */
    memset(&T, 0, sizeof T);
    team_clear(&T);
    team_plan_parse(&T, "## one: x\nagent: claude, codex\n## two: y\nagent: codex, claude\n", ag, 2, err, sizeof err);
    CHECK(team_start(&T, proj, "Again", 2, '/', 14, err, sizeof err));
    free(team_task_begin(&T, 0, '/', 15, err, sizeof err));
    team_attempt_started(&T, 0, 0, "q-bad");
    team_attempt_started(&T, 0, 1, "q-ok1");
    free(team_task_begin(&T, 1, '/', 16, err, sizeof err));
    team_attempt_started(&T, 1, 0, "q-ok2");
    team_attempt_started(&T, 1, 1, "q-ok3");
    team_reap(&T, team_status_cb, "q-bad q-ok1 q-ok2 q-ok3");
    CHECK(T.t[0].state == TK_DONE && T.t[0].winner == 1 && strstr(T.t[0].note, "the only one that finished well") && T.t[1].state == TK_JUDGING);
    CHECK(team_judged(&T, 1, "I can't tell.") && T.t[1].winner == 0 && strstr(T.t[1].note, "the judge didn't pick one"));
    team_finish(&T);
    snprintf(cmd, sizeof cmd, "rm -rf %s %s/../proj.worktrees", dir, proj);
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

static void test_goal_core(void)
{
    GoalCore g;
    goal_init(&g, "Make the importer handle CSV, JSON and XML", "all three sample files import");
    CHECK(g.last_total == -1 && !g.journal);
    const char *names[] = { "tests", "lint" };
    char *p = goal_prompt(&g, 1, names, 2, NULL, 0);
    CHECK(strstr(p, "this is turn 1)") && strstr(p, "Make the importer handle CSV") && strstr(p, "these checks pass (they run after every turn): tests, lint, and all three sample files import")
          && strstr(p, "PROGRESS: <one line") && strstr(p, "GOAL DONE") && !strstr(p, "journal"));
    free(p);
    CHECK(goal_reply(&g, 1, "Did the CSV part.\n**PROGRESS:** CSV import works\nMILESTONE: CSV done\n", 0.5, 1000) == 1 && !g.claimed);
    CHECK(!strcmp(g.progress, "CSV import works") && g.nm == 1 && !strcmp(g.m[0].text, "CSV done") && g.m[0].iter == 1 && g.m[0].cost == 0.5);
    CHECK(strstr(g.journal, "1: CSV import works\n1: milestone: CSV done\n") != NULL);
    goal_checks(&g, 1, 2, "\xE2\x9C\x93 tests \xC2\xB7 \xE2\x9C\x97 lint");
    p = goal_prompt(&g, 2, names, 2, "lint: unused variable x", 1);
    CHECK(strstr(p, "in a fresh session") && strstr(p, "1: CSV import works") && strstr(p, "- CSV done (turn 1)") && strstr(p, "1 of 2 passed") && strstr(p, "What failed:\nlint: unused variable x"));
    free(p);
    CHECK(goal_reply(&g, 2, "- PROGRESS: JSON and XML too\nAll good: GOAL DONE", 1.2, 2000) == 0 && g.claimed);
    p = goal_prompt(&g, 3, NULL, 0, NULL, 0);   /* no checks: as you judge it, with your words */
    CHECK(strstr(p, "It's done when all three sample files import") != NULL);
    free(p);
    for (int i = 0; i < 400; i++) goal_reply(&g, 3 + i, "PROGRESS: one more small step forward in the long journal of this goal", 2, 3000);
    CHECK(strlen(g.journal) <= GOAL_JOURNAL && g.journal[strlen(g.journal) - 1] == '\n' && isdigit((unsigned char)g.journal[0]));   /* its start cut, at a line */
    /* checkpoints and going back, with git */
    char dir[] = "/tmp/c3goalXXXXXX", cmd[1400], f[1400];
    if (!mkdtemp(dir)) { CHECK(0); return; }
    int code;
    snprintf(cmd, sizeof cmd, "cd %s && git init -q -b main && git config user.email t@t && git config user.name T && echo a > a.txt && git add -A && git commit -qm first", dir);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    GoalCore h;
    goal_init(&h, "x", "");
    CHECK(goal_checkpoint(&h, dir, 1) == 0 && h.ncp == 0);   /* nothing changed: none */
    snprintf(f, sizeof f, "%s/b.txt", dir);
    pl_write_file(f, "b\n", 2);
    goal_reply(&h, 1, "PROGRESS: added b", 0, 0);
    goal_checks(&h, 1, 1, "ok");
    CHECK(goal_checkpoint(&h, dir, 1) == 1 && h.ncp == 1 && h.cp[0].sha[0] && !strcmp(h.cp[0].text, "added b") && h.cp[0].passed == 1);
    snprintf(cmd, sizeof cmd, "cd %s && git log -1 --format=%%s && git status --porcelain | wc -l", dir);
    char *o = pl_run(cmd, NULL, NULL, 4096, 20000, &code);
    CHECK(o && strstr(o, "Goal checkpoint 1: added b\n0"));
    free(o);
    snprintf(f, sizeof f, "%s/c.txt", dir);
    pl_write_file(f, "c\n", 2);
    goal_reply(&h, 2, "PROGRESS: added c", 0, 0);
    CHECK(goal_checkpoint(&h, dir, 2) == 1 && h.ncp == 2);
    char err[200];
    CHECK(goal_rollback(&h, dir, 0, err, sizeof err) && h.ncp == 1 && !pl_exists(f) && strstr(h.journal, "went back to checkpoint 1 (turn 1)"));
    CHECK(!goal_rollback(&h, dir, 5, err, sizeof err) && strstr(err, "no checkpoint 6"));
    char *r = goal_report(&h, "importer", "paused", 2, 75, 600, 1.5, 10);
    CHECK(strstr(r, "# Goal: importer") && strstr(r, "**paused** after 2 turns \xC2\xB7 1h15m of 10h00m \xC2\xB7 $1.50 of $10.00") && strstr(r, "turn 1: added b (checks 1/1)") && strstr(r, "- None yet.\n"));
    free(r);
    cJSON *js = goal_to_json(&g);
    GoalCore k;
    CHECK(goal_from_json(&k, js) && !strcmp(k.objective, g.objective) && k.nm == 1 && !strcmp(k.journal, g.journal) && k.last_passed == 1 && k.last_total == 2);
    cJSON_Delete(js);
    goal_free(&k);
    CHECK(!goal_from_json(&k, NULL));
    LoopCore lc;   /* a goal is a kind of loop: its prompt is the goal's; done when it says so and the checks pass */
    memset(&lc, 0, sizeof lc);
    lc.kind = LCK_GOAL;
    snprintf(lc.marker, sizeof lc.marker, "%s", k_goal_marker);
    snprintf(lc.check, sizeof lc.check, "the definition of done");
    lc.stall_limit = 3;
    char *lp = loop_core_prompt(&lc, "the goal's own prompt", NULL);
    CHECK(!strcmp(lp, "the goal's own prompt"));
    free(lp);
    LoopStep st;
    lc.iter = 1;
    loop_core_after_check(&lc, 1, NULL, "h1", 1, 0, 0.1, 5, &st);
    CHECK(st.action == LA_NEXT);   /* it says done, but a check fails: on */
    lc.iter = 2;
    loop_core_after_check(&lc, 0, NULL, "h2", 1, 0, 0.2, 9, &st);
    CHECK(st.action == LA_FINISH && st.state == LCS_DONE);
    memset(&lc, 0, sizeof lc);
    lc.kind = LCK_GOAL;
    lc.max_cost = 1.0;
    lc.iter = 4;
    loop_core_after_check(&lc, 1, NULL, "h3", 0, 0, 1.5, 9, &st);
    CHECK(st.action == LA_FINISH && st.state == LCS_LIMIT);   /* over the budget */
    goal_free(&g);
    goal_free(&h);
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

static void test_local_models(void)
{
    LocalEndpoints L;
    char err[300];
    local_defaults(&L);
    CHECK(L.n == 2 && local_find(&L, "ollama")->kind == LE_OLLAMA && !strcmp(local_find(&L, "LMStudio")->url, "http://localhost:1234"));
    CHECK(local_parse(&L, "[{\"name\":\"gpu-box\",\"kind\":\"openai\",\"url\":\"http://192.168.1.50:8000/v1/\",\"key\":\"k1\",\"anthropic\":true},{\"name\":\"ollama\",\"kind\":\"ollama\",\"url\":\"http://ollama.lan:11434\"}]", err, sizeof err));
    CHECK(L.n == 3 && !strcmp(local_find(&L, "gpu-box")->url, "http://192.168.1.50:8000") && local_find(&L, "gpu-box")->anthropic && !strcmp(local_find(&L, "ollama")->url, "http://ollama.lan:11434"));   /* /v1 off; yours replaces a default */
    cJSON *js = local_to_json(&L);
    char *jt = cJSON_PrintUnformatted(js);
    CHECK(strstr(jt, "gpu-box") && strstr(jt, "ollama.lan") && !strstr(jt, "lmstudio"));   /* the defaults as they were: left out */
    free(jt);
    cJSON_Delete(js);
    CHECK(!local_parse(&L, "[{\"name\":\"bad name\",\"url\":\"http://x\"}]", err, sizeof err) && strstr(err, "letters, digits"));
    CHECK(!local_parse(&L, "[{\"name\":\"x\",\"url\":\"ftp://x\"}]", err, sizeof err) && strstr(err, "isn't a URL"));
    CHECK(!local_parse(&L, "{}", err, sizeof err) && L.n == 3 && local_find(&L, "gpu-box"));   /* refused: as it was */
    char names[8][96];
    CHECK(local_models_parse(LE_OLLAMA, "{\"models\":[{\"name\":\"qwen3-coder:30b\"},{\"name\":\"gpt-oss:20b\"}]}", names, 8) == 2 && !strcmp(names[1], "gpt-oss:20b"));
    CHECK(local_models_parse(LE_LMSTUDIO, "{\"data\":[{\"id\":\"openai/gpt-oss-20b\"}]}", names, 8) == 1 && !strcmp(names[0], "openai/gpt-oss-20b") && !strcmp(local_models_path(LE_OPENAI), "/v1/models"));
    char h[100];
    int port, https;
    CHECK(local_url_host("https://[fd00::1]:9000/x", h, sizeof h, &port, &https) && !strcmp(h, "fd00::1") && port == 9000 && https);
    CHECK(local_url_host("http://box/x", h, sizeof h, &port, &https) && port == 80 && !local_url_host("box:80", h, sizeof h, &port, &https));
    CHECK(local_host_private("http://localhost:11434", NULL) && local_host_private("http://127.0.0.1:1", NULL) && local_host_private("http://10.2.3.4", NULL) && local_host_private("http://172.20.0.1", NULL));
    CHECK(local_host_private("http://192.168.1.5", NULL) && local_host_private("http://gpu.lan:8000", NULL) && local_host_private("http://gpubox:8000", NULL) && local_host_private("http://[::1]:80", NULL));
    CHECK(!local_host_private("https://api.example.com", NULL) && !local_host_private("http://172.32.0.1", NULL) && !local_host_private("http://8.8.8.8", NULL));
    CHECK(local_host_private("https://gpu.example.com:443", "other.org, GPU.example.com"));   /* a host you named */
    const LocalEndpoint *ol = local_find(&L, "ollama"), *gb = local_find(&L, "gpu-box");
    LocalEndpoint plain = { "plain", LE_OPENAI, "http://localhost:8080", "", 0 };
    CHECK(local_agent_ok("claude", ol, err, sizeof err) && local_agent_ok("claude", gb, err, sizeof err) && !local_agent_ok("claude", &plain, err, sizeof err) && strstr(err, "Anthropic-compatible"));
    CHECK(local_agent_ok("codex", &plain, err, sizeof err) && !local_agent_ok("gemini", ol, err, sizeof err) && strstr(err, "Gemini CLI can't use a local model") && !local_agent_ok("opencode", ol, err, sizeof err));
    LocalLaunch ll;
    CHECK(local_launch("claude", ol, "qwen3-coder:30b", &ll, err, sizeof err) && ll.nenv == 6 && !strcmp(ll.name[0], "ANTHROPIC_BASE_URL") && !strcmp(ll.value[0], "http://ollama.lan:11434")
          && !strcmp(ll.value[1], "ollama") && !strcmp(ll.name[2], "ANTHROPIC_API_KEY") && !ll.value[2][0] && !strcmp(ll.name[3], "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC") && !strcmp(ll.value[4], "qwen3-coder:30b"));
    CHECK(local_launch("codex", gb, "gpt-oss:120b", &ll, err, sizeof err) && !ll.args[0] && strstr(ll.cx_config, "\"model_provider\":\"c3local\"") && strstr(ll.cx_config, "\"base_url\":\"http://192.168.1.50:8000/v1\"")
          && strstr(ll.cx_config, "\"wire_api\":\"responses\"") && strstr(ll.cx_config, "\"env_key\":\"C3_LOCAL_API_KEY\"") && !strcmp(ll.cx_model, "gpt-oss:120b") && ll.nenv == 1 && !strcmp(ll.value[0], "k1"));   /* (in thread/start's config, not -c: roadmap 161) */
    CHECK(local_launch("qwen", ol, "m", &ll, err, sizeof err) && !strcmp(ll.value[0], "http://ollama.lan:11434/v1") && !strcmp(ll.value[1], "ollama") && !strcmp(ll.name[2], "OPENAI_MODEL"));
    CHECK(local_launch("goose", ol, "m", &ll, err, sizeof err) && !strcmp(ll.value[0], "ollama") && !strcmp(ll.name[1], "OLLAMA_HOST"));
    CHECK(local_launch("goose", gb, "m", &ll, err, sizeof err) && !strcmp(ll.value[0], "openai") && !strcmp(ll.value[2], "v1/chat/completions"));
    CHECK(!local_launch("copilot", ol, "m", &ll, err, sizeof err));
    PrivacyPolicy pp;
    CHECK(privacy_parse("{\"models\":\"local-only\",\"use\":\"ollama/qwen3-coder:30b\",\"allow_hosts\":[\"gpu.example.com\"]}", &pp) == 1 && pp.local_only && !strcmp(pp.use_ep, "ollama")
          && !strcmp(pp.use_model, "qwen3-coder:30b") && !strcmp(pp.allow, "gpu.example.com"));
    CHECK(!privacy_allows(&pp, "claude", NULL, err, sizeof err) && strstr(err, "keeps it on local models, so claude wasn't started with a cloud model"));
    CHECK(privacy_allows(&pp, "claude", ol, err, sizeof err) && !privacy_allows(&pp, "gemini", ol, err, sizeof err) && strstr(err, "Gemini CLI can't"));
    LocalEndpoint cloud = { "cloud", LE_OPENAI, "https://api.example.com", "", 1 }, mine = { "mine", LE_OPENAI, "https://gpu.example.com", "", 1 };
    CHECK(!privacy_allows(&pp, "claude", &cloud, err, sizeof err) && strstr(err, "isn't on this machine or the private network") && privacy_allows(&pp, "claude", &mine, err, sizeof err));
    CHECK(privacy_parse("{\"models\":\"sometimes\"}", &pp) == -1 && strstr(pp.error, "local-only"));
    CHECK(privacy_parse("{\"models\":\"any\"}", &pp) == 1 && privacy_allows(&pp, "claude", NULL, err, sizeof err));
    char dir[] = "/tmp/c3privXXXXXX", p2[600];
    if (!mkdtemp(dir)) { CHECK(0); return; }
    snprintf(p2, sizeof p2, "%s/.git", dir);
    pl_make_dir(p2);
    snprintf(p2, sizeof p2, "%s/.c3code", dir);
    pl_make_dir(p2);
    snprintf(p2, sizeof p2, "%s/.c3code/privacy.json", dir);
    pl_write_file(p2, "{\"models\":\"local-only\"}", 23);
    snprintf(p2, sizeof p2, "%s/src", dir);
    pl_make_dir(p2);
    CHECK(privacy_load(p2, &pp) == 1 && pp.local_only);   /* from a folder inside it: the project's */
    PrivacyPolicy none;
    CHECK(privacy_load("/tmp", &none) == 0 && privacy_allows(&none, "claude", NULL, err, sizeof err));
    char cmd[700];
    int code;
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

static void test_handoff_core(void)
{
    Handoff h;
    handoff_init(&h, "Fix the login", "Ana", "Bo", "2026-11-21", "/home/ana/src/shop/");
    CHECK(!strcmp(h.project, "shop") && !strcmp(h.recipient, "Bo"));
    CHECK(handoff_add_thread(&h, 12, "Fix the login", "c3/fix-the-login", "http://team:8765/?t=12"));
    CHECK(handoff_commits_parse(&h, "abc1234\tCheck the session cookie\r\ndef5678\tAdd a login test\nbroken line\n") == 2);
    CHECK(!strcmp(h.c[0].sha, "abc1234") && !strcmp(h.c[0].subject, "Check the session cookie") && !strcmp(h.c[1].subject, "Add a login test"));
    char *pr = handoff_prompt(&h, "**You:** fix the login\n\n**Claude:** done");
    CHECK(strstr(pr, "for Bo, a teammate") && strstr(pr, "## Next steps") && strstr(pr, "- abc1234 Check the session cookie") && strstr(pr, "**Claude:** done") && strstr(pr, "don't change any files"));
    free(pr);
    Handoff me;
    handoff_init(&me, "", "Ana", "", "2026-11-21", "C:\\proj");
    CHECK(!strcmp(me.title, "New thread") && !strcmp(me.project, "proj"));
    pr = handoff_prompt(&me, "x");
    CHECK(strstr(pr, "Ana a week from now") != NULL);
    free(pr);
    const char *reply = "Sure, here it is.\n\n## What was done\nThe cookie is checked in `auth.c`; `make test` passes.\n\n### Decisions\n- Kept the old token format.\n\n## Open questions\nNone.\n\n## Next steps\n1. Ship it.\n";
    CHECK(handoff_reply_parts(reply) == 4 && handoff_reply_parts("## Decisions\nx") == 1 && handoff_reply_parts("") == 0);
    char *md = handoff_compose(&h, reply);
    CHECK(strstr(md, "# Handoff: Fix the login\n\n*From Ana to Bo \xC2\xB7 2026-11-21 \xC2\xB7 shop*") == md);
    CHECK(strstr(md, "## What was done\n\nThe cookie is checked in `auth.c`; `make test` passes.\n\n## Decisions\n\n- Kept the old token format.\n") != NULL);
    CHECK(strstr(md, "## Next steps\n\n1. Ship it.\n") && !strstr(md, "Sure, here it is"));
    CHECK(strstr(md, "- [Fix the login](http://team:8765/?t=12) (thread 12, branch `c3/fix-the-login`)") && strstr(md, "- `def5678` Add a login test"));
    free(md);
    md = handoff_compose(&h, "## Decisions\nUse Redis.");   /* a part left out says so */
    CHECK(strstr(md, "## What was done\n\n*Not written: the helper left this part out.*") && strstr(md, "## Decisions\n\nUse Redis.\n"));
    free(md);
    md = handoff_compose(&h, NULL);   /* no answer: the commits say what was done */
    CHECK(strstr(md, "*The helper didn't write this handoff. What was committed:*\n\n- Check the session cookie\n") != NULL);
    free(md);
    md = handoff_compose(&me, "It was all about the port.");   /* prose without parts: kept, as what was done */
    CHECK(strstr(md, "*From Ana, for whoever picks this up next") && strstr(md, "## What was done\n\nIt was all about the port.\n") && strstr(md, "- None.\n") && strstr(md, "- None yet: nothing was committed."));
    free(md);
    char fn[200];
    handoff_file_name(&h, fn, sizeof fn);
    CHECK(!strcmp(fn, "2026-11-21-fix-the-login-for-bo.md"));
    handoff_file_name(&me, fn, sizeof fn);
    CHECK(!strcmp(fn, "2026-11-21-new-thread.md"));
    char dir[] = "/tmp/c3handoffXXXXXX", cmd[1400];   /* the commits since a branch started */
    if (!mkdtemp(dir)) { CHECK(0); return; }
    int code;
    snprintf(cmd, sizeof cmd, "cd %s && git init -q -b main && git config user.email t@t && git config user.name T && echo a > a && git add -A && git commit -qm first "
                              "&& git checkout -qb c3/x && echo b > b && git add -A && git commit -qm 'Add b' && echo c > c && git add -A && git commit -qm 'Add c'", dir);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    Handoff g;
    handoff_init(&g, "x", "Ana", "", "", dir);
    CHECK(handoff_commits(&g, dir, "main", 0) == 2 && !strcmp(g.c[0].subject, "Add c") && !strcmp(g.c[1].subject, "Add b"));
    handoff_init(&g, "x", "Ana", "", "", dir);
    CHECK(handoff_commits(&g, dir, "", 0) == 3);   /* no branch of its own: the last week's */
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

static void test_mirror_core(void)
{
    MirrorPull p, q;
    mirror_pull_clear(&p);
    CHECK(p.answer == -1 && !p.nn);
    mirror_pull_add(&p, MN_COMMENT, "Bo", "Check the tests");
    mirror_pull_add(&p, MN_SEND, "Bo", "Run them again");
    mirror_pull_add(&p, MN_STOP, "Cy", "");
    p.answer = 2;
    snprintf(p.answer_who, sizeof p.answer_who, "Bo");
    snprintf(p.took_who, sizeof p.took_who, "Cy");
    p.took_thread = 9;
    char *js = mirror_pull_json(&p);
    CHECK(mirror_pull_parse(js, &q) && q.nn == 3 && q.n[1].kind == MN_SEND && !strcmp(q.n[1].text, "Run them again") && q.n[2].kind == MN_STOP
          && q.answer == 2 && !strcmp(q.answer_who, "Bo") && !strcmp(q.took_who, "Cy") && q.took_thread == 9);
    free(js);
    CHECK(mirror_pull_parse("{\"notes\":[]}", &q) && q.nn == 0 && q.answer == -1 && !q.took_who[0] && !mirror_pull_parse("nope", &q));
    for (int i = 0; i < MIRROR_NOTES; i++) mirror_pull_add(&q, MN_COMMENT, "x", "y");
    CHECK(q.nn == MIRROR_NOTES && !mirror_pull_add(&q, MN_COMMENT, "x", "y"));
    char *l = mirror_note_line(&p.n[0]);
    CHECK(!strcmp(l, "\xF0\x9F\x92\xAC Bo commented on the team server: Check the tests"));
    free(l);
    l = mirror_note_line(&p.n[2]);
    CHECK(!strcmp(l, "Cy stopped the turn from the team server."));
    free(l);
    char big[20000];
    memset(big, 'a', sizeof big - 1);
    big[sizeof big - 1] = 0;
    memcpy(big + sizeof big - 6, "LAST!", 5);
    l = mirror_takeover_prompt("Ana", "Fix login", big);
    CHECK(strstr(l, "continuing a thread Ana started on their desktop (\"Fix login\")") && strstr(l, "(its last part)") && strstr(l, "LAST!") && strlen(l) < 13000);
    free(l);
}

static void test_share_core(void)
{
    const char *why;
    CHECK(share_level_parse("approve") == SH_APPROVE && share_level_parse("Watch") == SH_WATCH && share_level_parse("x") == -1 && !strcmp(share_level_name(SH_CONTROL), "control"));
    CHECK(share_allows(SH_PRIVATE, 1, 0, SA_MANAGE, &why) && share_allows(SH_PRIVATE, 0, 1, SA_SEND, &why));   /* the owner; the server's owner */
    CHECK(!share_allows(SH_PRIVATE, 0, 0, SA_READ, &why) && !strcmp(why, "That thread isn't shared with you."));
    CHECK(share_allows(SH_WATCH, 0, 0, SA_READ, &why) && !share_allows(SH_WATCH, 0, 0, SA_COMMENT, &why) && strstr(why, "hasn't allowed comments"));
    CHECK(share_allows(SH_COMMENT, 0, 0, SA_COMMENT, &why) && !share_allows(SH_COMMENT, 0, 0, SA_APPROVE, &why) && strstr(why, "answer approvals"));
    CHECK(share_allows(SH_APPROVE, 0, 0, SA_APPROVE, &why) && !share_allows(SH_APPROVE, 0, 0, SA_SEND, &why) && strstr(why, "control"));
    CHECK(share_allows(SH_CONTROL, 0, 0, SA_SEND, &why) && !share_allows(SH_CONTROL, 0, 0, SA_MANAGE, &why) && strstr(why, "Only the thread's owner"));
    CHECK(share_visible(SH_WATCH, 0, 0) && !share_visible(SH_PRIVATE, 0, 0) && share_visible(SH_PRIVATE, 1, 0));
    Person ps[PEOPLE_MAX];
    int n = 0;
    unsigned char r1[16] = { 1, 2, 3 }, r2[16] = { 9 };
    CHECK(people_add(ps, &n, PEOPLE_MAX, "Ana", r1, &why) == 0 && strlen(ps[0].token) == 32 && people_add(ps, &n, PEOPLE_MAX, "Bo Li", r2, &why) == 1);
    CHECK(people_add(ps, &n, PEOPLE_MAX, "ana", r2, &why) == -1 && strstr(why, "has that name"));
    CHECK(people_add(ps, &n, PEOPLE_MAX, "", r2, &why) == -1 && people_add(ps, &n, PEOPLE_MAX, "a/b", r2, &why) == -1 && people_add(ps, &n, PEOPLE_MAX, " x", r2, &why) == -1);
    CHECK(people_find(ps, n, ps[1].token) == 1 && people_find(ps, n, "nope") == -1 && people_find(ps, n, "") == -1 && people_by_name(ps, n, "BO LI") == 1);
    char *js = people_json(ps, n);
    Person back[PEOPLE_MAX];
    CHECK(people_parse(js, back, PEOPLE_MAX) == 2 && !strcmp(back[1].name, "Bo Li") && !strcmp(back[0].token, ps[0].token));
    free(js);
    CHECK(people_remove(ps, &n, "Ana") && n == 1 && !strcmp(ps[0].name, "Bo Li") && !people_remove(ps, &n, "Ana"));
}

static void test_plugins_core(void)
{
    char dir[200], pd[260], mf[300];
    snprintf(dir, sizeof dir, "/tmp/c3plug-%d", (int)getpid());
    snprintf(pd, sizeof pd, "%s/hello", dir);
    pl_make_dir(dir);
    pl_make_dir(pd);
    snprintf(mf, sizeof mf, "%s/plugin.json", pd);
    const char *js = "{\"name\":\"Hello\",\"version\":\"1.0\",\"commands\":[{\"title\":\"Say where\",\"run\":\"echo \\\"$C3_THREAD_TITLE in $C3_THREAD_FOLDER\\\"; pwd\"},"
                     "{\"title\":\"Fails\",\"run\":\"echo bad; exit 4\"}]}";
    pl_write_file(mf, js, strlen(js));
    pl_make_dir("/tmp/c3plug-none-xyz");
    PluginInfo *ps;
    int n = plugins_scan(dir, &ps);
    CHECK(n == 1 && ps[0].ok && !strcmp(ps[0].def.name, "Hello") && ps[0].def.n == 2 && strlen(ps[0].hash) == 64);
    char *tr = plugin_trust_add(NULL, ps[0].hash), *tr2 = plugin_trust_add(tr, "abc");
    CHECK(!plugin_trusted(NULL, ps[0].hash) && plugin_trusted(tr, ps[0].hash) && plugin_trusted(tr2, "abc") && strchr(tr2, '\n'));
    free(tr); free(tr2);
    char q[1400];
    plugin_question(&ps[0], 0, "your computer", q, sizeof q);
    CHECK(strstr(q, "Run the plugin \xE2\x80\x9CHello\xE2\x80\x9D? It runs this on your computer:") && strstr(q, "Only run plugins you trust"));
    PluginCtx c = { NULL, "/p/app", "Fix it", "claude", NULL, NULL };
    int code, ran;
    char *o = plugin_run(&ps[0], 0, &c, &code, &ran), *text;
    CHECK(ran && code == 0 && o && strstr(o, "Fix it in /p/app") && strstr(o, "/hello"));   /* the env, and in the plugin's folder */
    CHECK(plugin_result("Say where", PO_INFO, ran, code, o, 1, &text) == PR_INFO && !strncmp(text, "Say where:\nFix it in /p/app", 27));
    free(text);
    CHECK(plugin_result("Say where", PO_INFO, ran, code, o, 0, &text) == PR_NOTIFY);   /* no thread: the status */
    free(text);
    CHECK(plugin_result("S", PO_SEND, 1, 0, "go on\n", 1, &text) == PR_SEND && !strcmp(text, "go on"));
    free(text);
    CHECK(plugin_result("S", PO_COMPOSER, 1, 0, "draft", 1, &text) == PR_COMPOSER && !strcmp(text, "draft"));
    free(text);
    CHECK(plugin_result("S", PO_INFO, 1, 0, "", 1, &text) == PR_INFO && !strcmp(text, "S:\n(no output)"));
    free(text);
    free(o);
    o = plugin_run(&ps[0], 1, &c, &code, &ran);
    CHECK(code == 4 && plugin_result("Fails", PO_INFO, ran, code, o, 1, &text) == PR_ERROR && !strcmp(text, "The plugin command \"Fails\" failed (exit code 4):\nbad"));
    free(text);
    free(o);
    CHECK(plugin_result("X", PO_INFO, 0, -1, NULL, 1, &text) == PR_ERROR && strstr(text, "didn't start"));
    free(text);
    free(ps);
    pl_delete_file(mf);
    rmdir(pd);
    rmdir(dir);
    rmdir("/tmp/c3plug-none-xyz");
}

static void test_plugin_manifest(void)
{
    PluginDef p;
    const char *ok = "{\"name\":\"Lint\",\"version\":\"1.0\",\"commands\":[{\"title\":\"Lint and fix\",\"run\":\"lint.cmd\",\"output\":\"send\",\"when\":\"git\"}],"
                     "\"menu\":[{\"menu\":\"transcript\",\"title\":\"Explain\",\"run\":\"python explain.py\"}]}";
    CHECK(plugin_parse(ok, &p) && p.n == 2 && !strcmp(p.name, "Lint"));
    CHECK(p.e[0].menu == PM_PALETTE && p.e[0].output == PO_SEND && p.e[0].when == PW_GIT && !strcmp(p.e[0].run, "lint.cmd"));
    CHECK(p.e[1].menu == PM_TRANSCRIPT && p.e[1].output == PO_INFO && p.e[1].when == PW_ALWAYS);   /* the defaults */
    CHECK(!plugin_parse("{\"commands\":[{\"title\":\"x\",\"run\":\"y\"}]}", &p) && strstr(p.error, "name"));
    CHECK(!plugin_parse("{\"name\":\"N\",\"commands\":[{\"title\":\"x\"}]}", &p) && strstr(p.error, "run"));
    CHECK(!plugin_parse("{\"name\":\"N\",\"commands\":[{\"title\":\"x\",\"run\":\"a\\nb\"}]}", &p));   /* one line: no hidden second command */
    CHECK(!plugin_parse("{\"name\":\"N\",\"commands\":[{\"title\":\"x\",\"run\":\"a\",\"output\":\"shell\"}]}", &p) && strstr(p.error, "output"));
    CHECK(!plugin_parse("{\"name\":\"N\",\"menu\":[{\"menu\":\"desktop\",\"title\":\"x\",\"run\":\"a\"}]}", &p));
    CHECK(!plugin_parse("{\"name\":\"N\"}", &p) && strstr(p.error, "no commands"));
    CHECK(!plugin_parse("not json", &p) && strstr(p.error, "JSON"));
}

static void test_sse_hub(void)
{
    SseHub *h = sse_hub_new();
    SseSub *a = sse_subscribe(h), *b = sse_subscribe(h);
    CHECK(a && b && sse_subscribers(h) == 2);
    int lost = -1;
    CHECK(sse_take(a, 10, &lost) == NULL && lost == 0);   /* nothing yet: a timeout */
    sse_publish(h, "{\"type\":\"thread\",\"id\":1}");
    sse_publish(h, "{\"type\":\"entry\",\"id\":1}");
    char *e = sse_take(a, 100, &lost);
    CHECK(e && !strcmp(e, "data: {\"type\":\"thread\",\"id\":1}\n\ndata: {\"type\":\"entry\",\"id\":1}\n\n") && !lost);   /* both, in order */
    free(e);
    e = sse_take(b, 100, &lost); CHECK(e && strstr(e, "thread") && strstr(e, "entry")); free(e);   /* every subscriber gets them */
    for (int i = 0; i < 300; i++) sse_publish(h, "{\"type\":\"x\"}");   /* more than the queue holds */
    e = sse_take(a, 100, &lost);
    int count = 0;
    for (char *p = e; p && (p = strstr(p, "data: ")); p += 6) count++;
    CHECK(lost == 1 && count == 256);   /* the oldest dropped, and it's told */
    free(e);
    sse_unsubscribe(h, a);
    CHECK(sse_subscribers(h) == 1);
    sse_unsubscribe(h, b);
    CHECK(sse_subscribers(h) == 0);
}

static void test_wcwidth(void)
{
    CHECK(cp_width('a') == 1 && cp_width(0x4E2D) == 2 && cp_width(0x1F600) == 2 && cp_width(0x0301) == 0 && cp_width(0x200B) == 0);
    CHECK(utf8_columns("abc") == 3 && utf8_columns("\xE4\xB8\xAD\xE6\x96\x87") == 4 && utf8_columns("e\xCC\x81") == 1);   /* 中文; e + combining acute */
    uint32_t cp; char o[4];
    CHECK(utf8_next("\xF0\x9F\x98\x80", 4, &cp) == 4 && cp == 0x1F600 && utf8_put(cp, o) == 4 && !memcmp(o, "\xF0\x9F\x98\x80", 4));
    CHECK(utf8_next("\xC3", 1, &cp) == 1 && cp == 0xFFFD);   /* cut off: replaced */
}

static int dk(const char *s, size_t n, TermKey *k) { size_t u = 0; int r = keys_decode(s, n, k, &u); return r == 1 ? (int)u : r == 0 ? 0 : -1; }
static void test_keys(void)
{
    TermKey k;
    CHECK(dk("a", 1, &k) == 1 && k.key == K_CHAR && k.ch == 'a' && !k.mods);
    CHECK(dk("\x01", 1, &k) == 1 && k.key == K_CHAR && k.ch == 'a' && k.mods == KM_CTRL);   /* Ctrl+A */
    CHECK(dk("\r", 1, &k) == 1 && k.key == K_ENTER && dk("\x7f", 1, &k) == 1 && k.key == K_BACKSPACE && dk("\t", 1, &k) == 1 && k.key == K_TAB);
    CHECK(dk("\x1b[A", 3, &k) == 3 && k.key == K_UP);
    CHECK(dk("\x1b[1;5C", 6, &k) == 6 && k.key == K_RIGHT && k.mods == KM_CTRL);   /* Ctrl+Right */
    CHECK(dk("\x1bOB", 3, &k) == 3 && k.key == K_DOWN);
    CHECK(dk("\x1b[3~", 4, &k) == 4 && k.key == K_DELETE && dk("\x1b[5;2~", 6, &k) == 6 && k.key == K_PGUP && k.mods == KM_SHIFT);
    CHECK(dk("\x1b[15~", 5, &k) == 5 && k.key == K_F5 && dk("\x1bOP", 3, &k) == 3 && k.key == K_F1 && dk("\x1b[Z", 3, &k) == 3 && k.key == K_BACKTAB);
    CHECK(dk("\x1bx", 2, &k) == 2 && k.key == K_CHAR && k.ch == 'x' && k.mods == KM_ALT);   /* Alt+X */
    CHECK(dk("\x1b", 1, &k) == 0);   /* a lone ESC: wait */
    size_t u; CHECK(keys_flush("\x1b", 1, &k, &u) == 1 && k.key == K_ESC && u == 1);
    CHECK(dk("\x1b[1;5", 5, &k) == 0);   /* a sequence still arriving */
    CHECK(dk("\xE4\xB8\xAD", 3, &k) == 3 && k.ch == 0x4E2D && dk("\xE4\xB8", 2, &k) == 0);
    CHECK(dk("\x1b[<0;10;5M", 10, &k) == 10 && k.key == K_MOUSE && k.button == MBT_LEFT && k.mx == 9 && k.my == 4 && !k.release);
    CHECK(dk("\x1b[<64;1;1M", 10, &k) == 10 && k.button == MBT_WHEEL_UP && dk("\x1b[<0;3;4m", 9, &k) == 9 && k.release);
    const char *paste = "\x1b[200~hello\nworld\x1b[201~";
    CHECK(dk(paste, strlen(paste), &k) == (int)strlen(paste) && k.key == K_PASTE && !strcmp(k.paste, "hello\nworld"));
    free(k.paste);
    CHECK(dk("\x1b[200~partial", 13, &k) == 0);   /* a paste still arriving */
}

static void test_screen(void)
{
    Screen *s = screen_new(10, 3);
    screen_clear(s, STYLE_PLAIN);
    CHECK(screen_text(s, 0, 0, "hello", STYLE_PLAIN, 0) == 5);
    CHECK(screen_text(s, 0, 1, "\xE4\xB8\xAD\xE6\x96\x87x", STYLE_PLAIN, 0) == 5);   /* two wide characters, then x */
    CHECK(screen_text(s, 8, 2, "abcdef", STYLE_PLAIN, 0) == 2);                       /* clipped at the edge */
    char *d = screen_dump(s);
    CHECK(!strcmp(d, "hello     \n\xE4\xB8\xAD\xE6\x96\x87x     \n        ab\n"));
    free(d);
    Vt *v = vt_new(10, 3, 0);   /* what the terminal would show, through c3code's own VT parser */
    size_t n;
    char *f = screen_flush(s, &n);
    vt_feed(v, f, n);
    CHECK(vt_row(v, 0)[0].ch == 'h' && vt_row(v, 0)[4].ch == 'o' && vt_row(v, 1)[0].ch == 0x4E2D && vt_row(v, 1)[4].ch == 'x' && vt_row(v, 2)[9].ch == 'b');
    free(f);
    f = screen_flush(s, &n);   /* nothing changed: next to nothing written */
    CHECK(n < 20 && !strstr(f, "hello"));
    free(f);
    Style red = { 0xFF0000, VT_DEFAULT, VT_BOLD };
    screen_text(s, 1, 0, "E", red, 0);   /* one cell changes */
    f = screen_flush(s, &n);
    CHECK(strstr(f, "\x1b[1;2H") && strstr(f, ";38;2;255;0;0") && !strstr(f, "hello") && n < 60);   /* only that cell, in its colour */
    vt_feed(v, f, n);
    CHECK(vt_row(v, 0)[1].ch == 'E' && vt_row(v, 0)[1].fg == 0xFF0000 && (vt_row(v, 0)[1].attr & VT_BOLD) && vt_row(v, 0)[2].ch == 'l');
    free(f);
    screen_resize(s, 4, 2);   /* a resize redraws everything */
    screen_clear(s, STYLE_PLAIN);
    screen_text(s, 0, 0, "ok", STYLE_PLAIN, 0);
    f = screen_flush(s, &n);
    CHECK(strstr(f, "\x1b[2J") != NULL);
    free(f);
    vt_free(v);
    screen_free(s);
}

static void test_fuzzy(void)
{
    CHECK(fuzzy_score("", "anything") == 0 && fuzzy_score("xyz", "New thread") < 0);
    CHECK(fuzzy_score("nt", "New thread") > fuzzy_score("nt", "Commit and push"));   /* word starts win */
    CHECK(fuzzy_score("RP", "Reload plugins") > 0 && fuzzy_score("rlp", "Reload plugins") > 0);
    CHECK(fuzzy_score("sp", "Spending") > fuzzy_score("sp", "Share as a web page"));
}

static TermKey key_(int key, uint32_t ch, int mods) { TermKey k; memset(&k, 0, sizeof k); k.key = key; k.ch = ch; k.mods = mods; return k; }
static char *line_text(const TLine *l) { static char b[2048]; b[0] = 0; for (int i = 0; i < l->n; i++) strncat(b, l->spans[i].text, sizeof b - strlen(b) - 1); return b; }

static void test_contrast_theme(void)   /* high contrast in a terminal: no colours of its own, emphasis by bold / inverse */
{
    const Theme *c = theme_get("contrast");
    CHECK(c && !strcmp(c->name, "contrast"));
    const Style *all[] = { &c->text, &c->dim, &c->accent, &c->title, &c->sel, &c->frame, &c->code, &c->link, &c->ok, &c->warn, &c->err };
    int plain = 1;
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) if (all[i]->fg != VT_DEFAULT || all[i]->bg != VT_DEFAULT) plain = 0;
    CHECK(plain);                                         /* the terminal's own colours, everywhere */
    CHECK((c->sel.attr & VT_INVERSE) && (c->err.attr & VT_BOLD) && (c->link.attr & VT_UNDERLINE));
    for (int i = 0; i < 24; i++) if (c->tok[i] != VT_DEFAULT) plain = 0;
    CHECK(plain);                                         /* code: no syntax hues */
    CHECK(theme_get("nonsense") == theme_get("dark"));
}

static void test_widgets(void)
{
    const Theme *th = theme_get("dark");
    ListItem items[20];
    char names[20][16];
    for (int i = 0; i < 20; i++) { snprintf(names[i], 16, "item %d", i); items[i] = (ListItem){ names[i], NULL, 0, 0 }; }
    ListView lv = { items, 20, 0, 0 };
    Rect r = { 0, 0, 20, 5 };
    TermKey k = key_(K_END, 0, 0);
    CHECK(list_key(&lv, &k, r) && lv.sel == 19 && lv.top == 15);   /* the end, and scrolled to show it */
    k = key_(K_PGUP, 0, 0); list_key(&lv, &k, r); CHECK(lv.sel == 15 && lv.top == 15);
    k = key_(K_MOUSE, 0, 0); k.button = MBT_LEFT; k.mx = 3; k.my = 2;
    CHECK(list_key(&lv, &k, r) && lv.sel == 17);   /* a click on the third row shown */
    Screen *s = screen_new(20, 5);
    screen_clear(s, STYLE_PLAIN);
    list_draw(&lv, s, r, th, 1);
    char *d = screen_dump(s);
    CHECK(strstr(d, "item 15") && strstr(d, "item 17") && !strstr(d, "item 14"));
    CHECK(screen_style(s, 1, 2).bg == th->sel.bg);   /* the selected row is highlighted */
    free(d);
    {   /* a right-hand text wider than the row stays in it, and leaves the label room (roadmap 104: a saved prompt's first line) */
        ListItem wide[1] = { { "/plan", "Your saved prompt: Before changing anything, write a step-by-step plan", 0, 0 } };
        ListView wv = { wide, 1, 0, 0 };
        Screen *s2 = screen_new(40, 3);
        screen_clear(s2, STYLE_PLAIN);
        screen_fill(s2, 0, 0, 40, 3, '#', STYLE_PLAIN);
        Rect wr = { 5, 0, 30, 1 };
        list_draw(&wv, s2, wr, th, 0);
        char *d2 = screen_dump(s2);
        CHECK(!strncmp(d2, "#####", 5) && strstr(d2, "/plan") && !strncmp(d2 + 35, "#####", 5) && strstr(d2, "Your saved"));   /* (nothing drawn outside the row) */
        free(d2);
        ListItem side[1] = { { "A long thread title here", "can't resume", 0, 0 } };   /* (one that fits goes first, as ever: the label is cut) */
        ListView sv = { side, 1, 0, 0 };
        Rect sr = { 0, 1, 25, 1 };
        list_draw(&sv, s2, sr, th, 0);
        d2 = screen_dump(s2);
        CHECK(strstr(d2, "A long thr can't resume"));
        free(d2);
        screen_free(s2);
    }

    TLines ls = { 0 };
    for (int i = 0; i < 10; i++) { char t[16]; snprintf(t, 16, "line %d", i); tlines_add_text(&ls, t, th->text); }
    TextView tv = { &ls, 0, 1 };
    screen_clear(s, STYLE_PLAIN);
    textview_draw(&tv, s, r, th);
    CHECK(tv.top == 5);   /* following: the last lines */
    k = key_(K_UP, 0, 0); textview_key(&tv, &k, r);
    CHECK(tv.top == 4 && !tv.follow);   /* scrolled up: stops following */
    tlines_add_text(&ls, "line 10", th->text);
    textview_draw(&tv, s, r, th);
    CHECK(tv.top == 4);   /* new lines don't pull you down while you read */
    k = key_(K_END, 0, 0); textview_key(&tv, &k, r);
    CHECK(tv.follow);
    tlines_clear(&ls);

    TextInput in = { 0 };
    const char *word = "h\xC3\xA9llo w\xC3\xB6rld";   /* héllo wörld */
    for (const char *p = word; *p; ) { uint32_t cp; int n = utf8_next(p, 4, &cp); k = key_(K_CHAR, cp, 0); input_key(&in, &k); p += n; }
    CHECK(!strcmp(in.buf, word) && in.cur == strlen(word));
    k = key_(K_LEFT, 0, KM_CTRL); input_key(&in, &k); CHECK(in.cur == 7);       /* back a word */
    k = key_(K_RIGHT, 0, 0); input_key(&in, &k); k = key_(K_RIGHT, 0, 0); input_key(&in, &k);
    CHECK(in.cur == 10);   /* w, then ö (two bytes) as one step */
    k = key_(K_BACKSPACE, 0, 0); input_key(&in, &k); CHECK(!strcmp(in.buf, "h\xC3\xA9llo wrld"));   /* ö gone, whole */
    k = key_(K_ENTER, 0, KM_ALT); input_key(&in, &k);
    k = key_(K_CHAR, 'x', 0); input_key(&in, &k);
    CHECK(strstr(in.buf, "w\nxrld") != NULL);   /* Alt+Enter: a new line */
    k = key_(K_CHAR, 'w', KM_CTRL); input_key(&in, &k);
    CHECK(strstr(in.buf, "w\nrld") != NULL);   /* Ctrl+W: the word before */
    k = key_(K_ENTER, 0, 0); CHECK(input_key(&in, &k) == 2);   /* Enter: send */
    input_remember(&in);
    CHECK(in.len == 0);
    k = key_(K_UP, 0, 0); input_key(&in, &k); CHECK(strstr(in.buf, "rld") != NULL);   /* history */
    k = key_(K_DOWN, 0, 0); input_key(&in, &k); CHECK(in.len == 0);
    TermKey pk = key_(K_PASTE, 0, 0); pk.paste = strdup("a\r\nb"); input_key(&in, &pk); free(pk.paste);
    CHECK(!strcmp(in.buf, "a\n\nb") || !strcmp(in.buf, "a\nb") || strstr(in.buf, "a\n") != NULL);
    input_free(&in);

    PalItem pi[] = { { "New thread", "Ctrl+N", 1 }, { "Reload plugins", NULL, 2 }, { "Spending", NULL, 3 }, { "Share as a web page", NULL, 4 } };
    Palette pal;
    memset(&pal, 0, sizeof pal);
    palette_open(&pal, pi, 4);
    CHECK(pal.list.n == 4);
    k = key_(K_CHAR, 's', 0); palette_key(&pal, &k);
    k = key_(K_CHAR, 'p', 0); palette_key(&pal, &k);
    CHECK(pal.list.n >= 2 && !strcmp(pal.li[0].text, "Spending"));   /* best first */
    k = key_(K_ENTER, 0, 0); CHECK(palette_key(&pal, &k) == 3);
    palette_open(&pal, pi, 4);
    k = key_(K_ESC, 0, 0); CHECK(palette_key(&pal, &k) == -2);
    input_free(&pal.q);

    Modal m = { "Approve?", "Run npm test", { "Yes", "Always", "No" }, 3, 0 };
    k = key_(K_CHAR, 'n', 0); CHECK(modal_key(&m, &k) == 2);
    k = key_(K_CHAR, 'a', 0); CHECK(modal_key(&m, &k) == 1);
    k = key_(K_ESC, 0, 0); CHECK(modal_key(&m, &k) == -2);
    screen_free(s);
}

static void test_md_term(void)
{
    const Theme *th = theme_get("dark");
    TLines ls = { 0 };
    const char *md = "# Title\n\nThis paragraph is long enough that it has to wrap at twenty columns.\n\n- one\n- two\n\n1. first\n2. second\n\n"
                     "```js\nconst x = 1;\n```\n\n| a | b |\n|---|---|\n| 1 | 2 |\n\nSome `code` and [a link](https://x.y).\n";
    md_term(md, strlen(md), 20, th, &ls);
    CHECK(ls.n > 10);
    CHECK(!strcmp(line_text(&ls.lines[0]), "Title") && (ls.lines[0].spans[0].st.attr & VT_BOLD));
    int wraps = 0, all_fit = 1, bullet = 0, number = 0, kw = 0, table = 0, sep = 0, inline_code = 0, link = 0, padded = 0;
    for (int i = 0; i < ls.n; i++) {
        const char *t = line_text(&ls.lines[i]);
        if (tline_width(&ls.lines[i]) > 20) all_fit = 0;
        if (strstr(t, "paragraph") || strstr(t, "columns")) wraps++;
        if (!strncmp(t, "\xE2\x80\xA2 one", 5)) bullet = 1;
        if (!strncmp(t, "2. second", 9)) number = 1;
        for (int k2 = 0; k2 < ls.lines[i].n; k2++) {
            Span *sp = &ls.lines[i].spans[k2];
            if (!strcmp(sp->text, "const") && sp->st.fg == th->tok[T_KW] && sp->st.bg == th->code.bg) kw = 1;
            if (!strcmp(sp->text, "code") && sp->st.bg == th->code.bg) inline_code = 1;
            if (strstr(sp->text, "link") && (sp->st.attr & VT_UNDERLINE)) link = 1;
        }
        if (strstr(t, "const x = 1;") && tline_width(&ls.lines[i]) == 20) padded = 1;
        if (strstr(t, "a \xE2\x94\x82 b")) table = 1;
        if (strstr(t, "\xE2\x94\xBC")) sep = 1;
    }
    CHECK(all_fit);                  /* nothing wider than the width */
    CHECK(wraps >= 2);               /* the paragraph wrapped */
    CHECK(bullet && number);         /* lists, with their markers */
    CHECK(kw && padded);             /* code coloured by the lexer, the block full width */
    CHECK(table && sep);             /* a table: columns and the line under its header */
    CHECK(inline_code && link);
    tlines_clear(&ls);
    md_term("averyveryverylongwordthatcannotfit here", 39, 12, th, &ls);
    int fit = 1;
    for (int i = 0; i < ls.n; i++) if (tline_width(&ls.lines[i]) > 12) fit = 0;
    CHECK(fit && ls.n >= 3);         /* a word longer than the width is split, not overflowing */
    tlines_clear(&ls);
}

/* A fake engine: two threads, and a record of what the screen asked it to do. */
static EngThread g_fk[3];
static int g_fk_n = 2, g_fk_send_id, g_fk_answer_id = -1, g_fk_answer_choice = -1, g_fk_flags, g_fk_created;
static char g_fk_sent[200], g_fk_agent[32], g_fk_folder[200];
static const EngThread *fk_threads(Engine *e, int *n) { (void)e; *n = g_fk_n; return g_fk; }
static char *fk_markdown(Engine *e, int id)
{
    (void)e;
    const char *md = id == 1 ? "**You**\n\nfix the login\n\nThe port is set." : id == 2 ? "**You**\n\nadd tests" : "";
    size_t L = strlen(md); char *r = malloc(L + 1); memcpy(r, md, L + 1); return r;
}
static int fk_approval(Engine *e, int id, EngApproval *a) { (void)e; if (id != 2 || !g_fk[1].waiting) return 0; snprintf(a->text, sizeof a->text, "Run npm test"); a->file = 0; return 1; }
static int fk_send(Engine *e, int id, const char *t, char *err, unsigned c) { (void)e; (void)err; (void)c; g_fk_send_id = id; snprintf(g_fk_sent, sizeof g_fk_sent, "%s", t); return 1; }
static int fk_answer(Engine *e, int id, int ch, char *err, unsigned c) { (void)e; (void)err; (void)c; g_fk_answer_id = id; g_fk_answer_choice = ch; g_fk[1].waiting = 0; return 1; }
static int fk_stop(Engine *e, int id, char *err, unsigned c) { (void)e; (void)id; (void)err; (void)c; return 1; }
static int fk_create(Engine *e, const char *folder, const char *agent, int *id, char *err, unsigned c)
{
    (void)e; (void)err; (void)c;
    snprintf(g_fk_agent, sizeof g_fk_agent, "%s", agent);
    snprintf(g_fk_folder, sizeof g_fk_folder, "%s", folder);
    g_fk[2] = (EngThread){ 3, "New thread", "Codex", "", "/w", 0, 0, 0, -1, "Rust", "", "", 1, "" };
    g_fk_n = 3; g_fk_created = 1; *id = 3;
    return 1;
}
static int fk_poll(Engine *e, int *t) { (void)e; int f = g_fk_flags; g_fk_flags = 0; if (t) *t = 0; return f; }
static int g_fk_nchg = 2, g_fk_reverted, g_fk_committed;
static char g_fk_revert_path[64], g_fk_commit_msg[128];
static int fk_changes(Engine *e, int id, EngChange **out)
{
    (void)e; (void)id;
    *out = calloc(2, sizeof **out);
    snprintf((*out)[0].path, 512, "app.js"); (*out)[0].add = 2; (*out)[0].del = 1;
    snprintf((*out)[1].path, 512, "new.txt"); (*out)[1].add = 1; (*out)[1].untracked = 1;
    return g_fk_nchg;
}
static char *fk_diff(Engine *e, int id, const char *path)
{
    (void)e; (void)id;
    const char *d = !strcmp(path, "app.js") ? "--- a/app.js\n+++ b/app.js\n@@ -1,2 +1,3 @@\n one\n-two\n+TWO\n+three\n" : "+x\n";
    size_t L = strlen(d); char *r = malloc(L + 1); memcpy(r, d, L + 1); return r;
}
static int fk_revert(Engine *e, int id, const char *path, char *err, unsigned c) { (void)e; (void)id; (void)err; (void)c; g_fk_reverted = 1; snprintf(g_fk_revert_path, sizeof g_fk_revert_path, "%s", path); return 1; }
static int fk_spending(Engine *e, EngSpending *o)
{
    (void)e;
    memset(o, 0, sizeof *o);
    o->nagents = 2; snprintf(o->agent[0], 24, "Claude"); snprintf(o->agent[1], 24, "Codex");
    o->day[29][0] = 0.30; o->day[29][1] = 0.10; o->day[27][1] = 0.20;
    o->agent_total[0] = 0.30; o->agent_total[1] = 0.30; o->total = 0.60;
    o->nproj = 1; snprintf(o->proj[0], 64, "proj"); o->proj_cost[0] = 0.60;
    snprintf(o->first, 16, "2026-10-04"); snprintf(o->last, 16, "2026-11-02");
    return 1;
}
static char *fk_explain(Engine *e, int id) { (void)e; (void)id; const char *md = "**2 files changed** (+3 \xE2\x88\x92" "1)\n\n### app.js\n\n+2 \xE2\x88\x92" "1 \xC2\xB7 1 edit this turn"; size_t L = strlen(md); char *r = malloc(L + 1); memcpy(r, md, L + 1); return r; }
static int g_fk_rewound_entry = -1;
static int fk_requests(Engine *e, int id, EngRequest **out) { (void)e; (void)id; *out = calloc(2, sizeof **out); (*out)[0].entry = 0; snprintf((*out)[0].text, 400, "fix the login"); (*out)[1].entry = 4; snprintf((*out)[1].text, 400, "now add a test"); return 2; }
static int fk_rewind(Engine *e, int id, int entry, int files, int *nid, char *req, unsigned rc, char *err, unsigned ec)
{
    (void)e; (void)id; (void)files; (void)err; (void)ec;
    g_fk_rewound_entry = entry;
    g_fk[2] = (EngThread){ 3, "Rewound: Fix login", "Claude", "", "/w", 0, 0, 0, -1, "", "", "", 1, "" };
    g_fk_n = 3; *nid = 3;
    snprintf(req, rc, "%s", entry == 4 ? "now add a test" : "fix the login");
    return 1;
}
static char *fk_context(Engine *e, int id) { (void)e; (void)id; const char *md = "**The agent hasn't reported how much of its context is in use**\n\n### Instructions it reads\n\n- CLAUDE.md: about 1.0k tokens"; size_t L = strlen(md); char *r = malloc(L + 1); memcpy(r, md, L + 1); return r; }
static char *fk_outline(Engine *e, int id) { (void)e; (void)id; const char *md = "**2 requests** in this thread.\n\n1. **fix the login**\n   1 file changed\n\n2. **now add a test**"; size_t L = strlen(md); char *r = malloc(L + 1); memcpy(r, md, L + 1); return r; }
static int g_fk_undo = -1;   /* -1 none; 0 undo; 1 redo */
static int fk_undo(Engine *e, int id, int redo, char *err, unsigned ec) { (void)e; (void)id; (void)err; (void)ec; g_fk_undo = redo; return 1; }
static char g_fk_lkind[12], g_fk_lcheck[64];
static int g_fk_lact = -1, g_fk_lstop = -1;
static int fk_loops(Engine *e, EngLoop **out) { (void)e; *out = calloc(1, sizeof **out); (*out)[0] = (EngLoop){ .id = 7, .thread = 1, .kind = "qa", .state = "done", .why = "the tests already pass: nothing to fix" }; return 1; }
static int fk_loop_start(Engine *e, int id, const char *kind, const char *goal, const char *check, char *err, unsigned ec)
{ (void)e; (void)id; (void)goal; (void)err; (void)ec; snprintf(g_fk_lkind, sizeof g_fk_lkind, "%s", kind); snprintf(g_fk_lcheck, sizeof g_fk_lcheck, "%s", check ? check : ""); return 7; }
static int fk_loop_act(Engine *e, int loop, int stop, char *err, unsigned ec) { (void)e; (void)err; (void)ec; g_fk_lact = loop; g_fk_lstop = stop; return 1; }
static int fk_commit(Engine *e, int id, const char *msg, char *err, unsigned c) { (void)e; (void)id; (void)err; (void)c; g_fk_committed = 1; snprintf(g_fk_commit_msg, sizeof g_fk_commit_msg, "%s", msg); g_fk_nchg = 0; return 1; }
static void fk_close(Engine *e) { (void)e; }

static void typeit(MainScreen *m, const char *s) { for (; *s; s++) { TermKey k = key_(K_CHAR, (uint32_t)*s, 0); ms_key(m, &k); } }

static int g_fk_fset = -1, g_fk_fstate = -1;
static int fk_findings(Engine *e, int id, int set, const char *state, RfReview *out, char *err, unsigned cap)
{
    (void)e; (void)id; (void)err; (void)cap;
    rf_parse("{\"findings\":[{\"file\":\"app.js\",\"line\":2,\"severity\":\"major\",\"title\":\"Shout less\",\"explanation\":\"Capitals are loud.\"},"
             "{\"file\":\"gone.c\",\"line\":9,\"severity\":\"trivial\",\"title\":\"A far nit\"}]}", out);
    if (set >= 0) { g_fk_fset = set; g_fk_fstate = rf_state_of(state); }
    if (g_fk_fset >= 0 && g_fk_fset < out->n) out->f[g_fk_fset].state = g_fk_fstate;
    return out->n;
}

/* c3 tui's review findings (roadmap 166c): listed by severity, filtered, each on its line in the diff */
static void test_tui_findings(void)
{
    g_fk[0] = (EngThread){ 1, "Fix login", "Claude", "", "/w", 0, 0, 0, 2, "", "", "", 1, "" };
    Engine fe = { .threads = fk_threads, .markdown = fk_markdown, .approval = fk_approval, .changes = fk_changes, .diff = fk_diff, .findings = fk_findings, .poll = fk_poll, .close = fk_close };
    int was = g_fk_nchg;
    g_fk_nchg = 2;
    MainScreen *m = ms_new(&fe, theme_get("dark"), "/w");
    Screen *s = screen_new(110, 30);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    TermKey k = key_(K_CHAR, 'r', KM_CTRL); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    char *d = screen_dump(s);
    CHECK(strstr(d, "f findings"));
    free(d);
    k = key_(K_CHAR, 'f', 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "major: Shout less") && strstr(d, "app.js:2") && strstr(d, "trivial: A far nit") && strstr(d, "all open"));
    CHECK(strstr(d, "major: Shout less") < strstr(d, "trivial: A far nit"));
    free(d);
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);   /* the first: its file, its line */
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Shout less") && strstr(d, "Capitals are loud.") && strstr(d, "app.js:2 \xC2\xB7 major, correctness \xC2\xB7 open"));
    int lit = 0;
    for (int y = 0; y < 30; y++) for (int x = 0; x + 3 < 110; x++)
        if (screen_char(s, x, y) == '+' && screen_char(s, x + 1, y) == 'T' && screen_style(s, x, y).bg == theme_get("dark")->sel.bg) lit = 1;
    CHECK(lit);   /* line 2 of the file, highlighted */
    free(d);
    k = key_(K_CHAR, 'd', 0); ms_key(m, &k);
    CHECK(g_fk_fset == 0 && g_fk_fstate == RF_DISMISSED);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "correctness \xC2\xB7 dismissed"));
    free(d);
    k = key_(K_CHAR, 'f', 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(!strstr(d, "major: Shout less") && strstr(d, "trivial: A far nit"));   /* the dismissed one is filtered out */
    free(d);
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);   /* a file with no changes: said all the same */
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "A far nit") && strstr(d, "no uncommitted changes"));
    free(d);
    screen_free(s);
    ms_free(m);
    g_fk_nchg = was;
}

static void test_main_screen(void)
{
    g_fk[0] = (EngThread){ 1, "Fix login", "Claude", "", "/w", 0, 0, 0, 2, "", "", "", 1, "" };
    g_fk[1] = (EngThread){ 2, "Add tests", "Codex", "", "/w", 0, 1, 0, -1, "", "", "", 1, "" };
    Engine fe = { .threads = fk_threads, .markdown = fk_markdown, .approval = fk_approval, .send = fk_send, .answer = fk_answer, .stop = fk_stop,
                  .create = fk_create, .changes = fk_changes, .diff = fk_diff, .revert = fk_revert, .commit = fk_commit, .spending = fk_spending, .explain = fk_explain, .requests = fk_requests, .context = fk_context, .outline = fk_outline, .undo = fk_undo, .loops = fk_loops, .loop_start = fk_loop_start, .loop_act = fk_loop_act, .rewind = fk_rewind, .poll = fk_poll, .close = fk_close };
    MainScreen *m = ms_new(&fe, theme_get("dark"), "/w");
    Screen *s = screen_new(100, 30);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    char *d = screen_dump(s);
    CHECK(strstr(d, "Fix login") && strstr(d, "Add tests") && strstr(d, "needs you"));   /* the threads, and their states */
    CHECK(strstr(d, "The port is set.") && strstr(d, "fix the login"));                    /* the first one's conversation */
    CHECK(strstr(d, "Ctrl+K commands"));
    CHECK(strstr(d, "\xF0\x9F\x94\x92 sandboxed") != NULL);   /* its policy's protection, on the status line */
    free(d);
    snprintf(g_fk[0].fill, sizeof g_fk[0].fill, "Context 85%% \xC2\xB7 compacts at 92%%"); g_fk[0].full = 2;   /* how full, by Claude Code's own measure (roadmap 85b) */
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s); d = screen_dump(s);
    CHECK(strstr(d, "sandboxed \xC2\xB7 Context 85% \xC2\xB7 compacts at 92%, soon") != NULL);
    free(d);
    g_fk[0].fill[0] = 0; g_fk[0].full = 0;
    typeit(m, "hi there");
    TermKey k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    CHECK(g_fk_send_id == 1 && !strcmp(g_fk_sent, "hi there"));   /* sent to the thread shown */
    k = key_(K_DOWN, 0, KM_ALT); ms_key(m, &k);
    CHECK(ms_current(m) == 2);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Needs your approval") && strstr(d, "Run npm test") && strstr(d, "Always"));   /* the question, in front */
    free(d);
    k = key_(K_ESC, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(!strstr(d, "Needs your approval") && strstr(d, "Ctrl+Y"));   /* hidden, with the way back */
    free(d);
    k = key_(K_CHAR, 'y', KM_CTRL); ms_key(m, &k);
    k = key_(K_CHAR, 'y', 0); ms_key(m, &k);
    CHECK(g_fk_answer_id == 2 && g_fk_answer_choice == 0);   /* answered: yes */
    screen_resize(s, 60, 24);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(!strstr(d, "Threads 2") && strstr(d, "add tests"));   /* narrow: no sidebar, the conversation keeps its room */
    free(d);
    k = key_(K_CHAR, 'n', KM_CTRL); ms_key(m, &k);
    typeit(m, "codex");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);   /* the agent */
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);   /* the folder, as offered */
    CHECK(g_fk_created && !strcmp(g_fk_agent, "codex") && !strcmp(g_fk_folder, "/w") && ms_current(m) == 3);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "a Rust project") && strstr(d, "Explain how this Rust project"));   /* an empty thread: where it is, safe first tasks */
    free(d);
    k = key_(K_CHAR, 'k', KM_CTRL); ms_key(m, &k);
    typeit(m, "suggested explain");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Explain how this Rust project is organised") != NULL);   /* in the composer, ready */
    free(d);

    g_fk_flags = ENG_CHANGED_LIST;
    CHECK(ms_tick(m) == 1);   /* the engine said something changed: redraw */
    screen_resize(s, 110, 30);
    k = key_(K_CHAR, 'r', KM_CTRL); ms_key(m, &k);   /* the review */
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Changes \xC2\xB7 2 files") && strstr(d, "app.js") && strstr(d, "new.txt") && strstr(d, "+2 \xE2\x88\x92" "1") && strstr(d, "new +1"));
    CHECK(strstr(d, "+TWO") && strstr(d, "-two") && strstr(d, "c commit"));
    int green = 0;
    for (int y = 0; y < 30 && !green; y++) for (int x = 0; x + 3 < 110; x++) if (screen_char(s, x, y) == '+' && screen_char(s, x + 1, y) == 'T' && screen_style(s, x, y).fg == theme_get("dark")->ok.fg) { green = 1; break; }
    CHECK(green);   /* additions in green */
    free(d);
    k = key_(K_CHAR, 'r', 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Revert a file") && strstr(d, "changes will be lost"));   /* it asks first */
    free(d);
    k = key_(K_CHAR, 'n', 0); ms_key(m, &k);
    CHECK(!g_fk_reverted);   /* No: nothing done */
    k = key_(K_CHAR, 'r', 0); ms_key(m, &k);
    k = key_(K_CHAR, 'y', 0); ms_key(m, &k);
    CHECK(g_fk_reverted && !strcmp(g_fk_revert_path, "app.js"));
    k = key_(K_CHAR, 'e', 0); ms_key(m, &k);   /* the explanation, in the diff's place */
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Explanation (e: the diff)") && strstr(d, "2 files changed") && strstr(d, "1 edit this turn"));
    free(d);
    k = key_(K_CHAR, 'e', 0); ms_key(m, &k);   /* and back */
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(!strstr(d, "Explanation (e: the diff)") && strstr(d, "e explain"));
    free(d);
    k = key_(K_CHAR, 'c', 0); ms_key(m, &k);
    typeit(m, "Fix the port");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    CHECK(g_fk_committed && !strcmp(g_fk_commit_msg, "Fix the port"));
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Nothing changed.") && strstr(d, "as it was in the last commit"));   /* short in the list, in full beside it */
    free(d);
    k = key_(K_ESC, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Message") && !strstr(d, "Changes \xC2\xB7"));   /* back to the conversation */
    free(d);
    g_fk[0].done = 2;   /* the definition of done: not met */
    g_fk_flags = ENG_CHANGED_LIST; ms_tick(m);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "\xE2\x9C\x97 not done") != NULL);
    int red = 0;
    for (int y = 0; y < 30 && !red; y++) for (int x = 0; x < 40; x++) if (screen_char(s, x, y) == 0x25CF && screen_style(s, x, y).fg == theme_get("dark")->err.fg) { red = 1; break; }
    CHECK(red);   /* a red dot beside it */
    free(d);
    g_fk[0].done = 0;
    k = key_(K_CHAR, 'k', KM_CTRL); ms_key(m, &k);   /* the palette: Rewind to before... */
    typeit(m, "rewind");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    char *newest = strstr(d, "now add a test"), *oldest = strstr(d, "fix the login");
    CHECK(newest && oldest);   /* your requests to pick from */
    free(d);
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);   /* the newest */
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Rewind to before") && strstr(d, "files go back"));   /* it asks first */
    free(d);
    CHECK(g_fk_rewound_entry == -1);
    k = key_(K_CHAR, 'r', 0); ms_key(m, &k);   /* "Rewind" */
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Rewinding") && !strstr(d, "files go back") && g_fk_rewound_entry == -1);   /* first it says so (the dialog gone) */
    free(d);
    ms_tick(m);   /* then it happens */
    CHECK(g_fk_rewound_entry == 4 && ms_current(m) == 3);   /* the new thread, open */
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "now add a test") && strstr(d, "Rewound: change the request"));   /* the request, back in the message box */
    free(d);
    k = key_(K_CHAR, 'k', KM_CTRL); ms_key(m, &k);   /* a loop: the kind, then the check */
    typeit(m, "start a loop");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    typeit(m, "qa");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "The test command, run after each iteration") != NULL);
    free(d);
    typeit(m, "npm test");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    CHECK(!strcmp(g_fk_lkind, "qa") && !strcmp(g_fk_lcheck, "npm test"));
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Loops") && strstr(d, "#7") && strstr(d, "done") && strstr(d, "nothing to fix"));   /* the Loops view, with it */
    free(d);
    k = key_(K_CHAR, 'p', 0); ms_key(m, &k);
    CHECK(g_fk_lact == 7 && g_fk_lstop == 0);
    k = key_(K_CHAR, 's', 0); ms_key(m, &k);
    CHECK(g_fk_lact == 7 && g_fk_lstop == 1);
    k = key_(K_ESC, 0, 0); ms_key(m, &k);
    k = key_(K_CHAR, 'k', KM_CTRL); ms_key(m, &k);   /* undo: it asks first */
    typeit(m, "undo the last");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Undo the last turn? Its files go back") && g_fk_undo == -1);   /* asked; nothing done yet */
    free(d);
    k = key_(K_CHAR, 'u', 0); ms_key(m, &k);   /* "Undo" */
    CHECK(g_fk_undo == 0);
    g_fk_undo = -1;
    k = key_(K_CHAR, 'k', KM_CTRL); ms_key(m, &k);   /* redo: no question */
    typeit(m, "redo the undo");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    CHECK(g_fk_undo == 1);
    k = key_(K_CHAR, 'k', KM_CTRL); ms_key(m, &k);   /* a request in plain words */
    g_fk_created = 0;
    typeit(m, "new codex thread for the login bug");
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "\xE2\x86\x92 New thread with Codex: the login bug") != NULL);   /* what it understood, first */
    free(d);
    CHECK(!g_fk_created);   /* nothing done yet */
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    CHECK(g_fk_created && !strcmp(g_fk_agent, "codex"));
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "the login bug") != NULL);   /* the task, in the composer */
    free(d);
    k = key_(K_CHAR, 'k', KM_CTRL); ms_key(m, &k);   /* the palette: Outline of this thread */
    typeit(m, "outline");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Outline") && strstr(d, "2 requests") && strstr(d, "fix the login") && strstr(d, "now add a test") && !strstr(d, "**"));   /* rendered */
    free(d);
    k = key_(K_ESC, 0, 0); ms_key(m, &k);
    k = key_(K_CHAR, 'k', KM_CTRL); ms_key(m, &k);   /* the palette: What's in the context? */
    typeit(m, "context");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "What's in the context") && strstr(d, "Instructions it reads") && strstr(d, "CLAUDE.md: about 1.0k tokens") && !strstr(d, "###"));   /* rendered */
    free(d);
    k = key_(K_ESC, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(!strstr(d, "Instructions it reads"));   /* back */
    free(d);
    k = key_(K_CHAR, 'k', KM_CTRL); ms_key(m, &k);   /* the palette: Spending */
    typeit(m, "spending");
    k = key_(K_ENTER, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(strstr(d, "Spending \xC2\xB7 last 30 days \xC2\xB7 $0.60") && strstr(d, "Claude $0.30") && strstr(d, "Codex $0.30") && strstr(d, "By project") && strstr(d, "2026-11-02"));
    free(d);
    int today = -1, claude_cells = 0, codex_cells = 0, claude_low = 0;   /* today's bar (the rightmost): Claude under Codex, three to one */
    for (int x = 109; x >= 0 && today < 0; x--) for (int y = 0; y < 30; y++) if (screen_char(s, x, y) == 0x2588) { today = x; break; }
    int lowest_claude = -1, highest_codex = 99;
    for (int y = 0; y < 30 && today >= 0; y++) if (screen_char(s, today, y) == 0x2588) {
        uint32_t fg = screen_style(s, today, y).fg;
        if (fg == 0xD97757) { claude_cells++; if (y > lowest_claude) lowest_claude = y; }
        else if (fg == 0x10A37F) { codex_cells++; if (y < highest_codex) highest_codex = y; }
    }
    claude_low = lowest_claude > highest_codex;   /* stacked: Claude at the bottom */
    CHECK(today >= 0 && codex_cells > 0 && claude_cells >= 2 * codex_cells && claude_low);
    k = key_(K_ESC, 0, 0); ms_key(m, &k);
    screen_clear(s, STYLE_PLAIN); ms_draw(m, s);
    d = screen_dump(s);
    CHECK(!strstr(d, "Spending \xC2\xB7"));
    free(d);
    ms_free(m);
    screen_free(s);
}

static void test_review_core(void)
{
    RvChange *c;
    const char st[] = " M src/app.js\0?? new file.txt\0R  b.txt\0a.txt\0";
    int n = review_parse_status(st, sizeof st - 1, &c);
    CHECK(n == 3 && !strcmp(c[0].path, "b.txt") && c[0].x == 'R' && !strcmp(c[1].path, "new file.txt") && c[1].untracked && !strcmp(c[2].path, "src/app.js") && c[2].y == 'M');
    const char ns[] = "3\t1\tsrc/app.js\0-\t-\tb.txt\0";
    review_apply_numstat(c, n, ns, sizeof ns - 1);
    CHECK(c[2].add == 3 && c[2].del == 1 && c[0].binary);
    free(c);
    CHECK(review_path_ok("src/app.js") && review_path_ok("a b/c..d.txt"));
    CHECK(!review_path_ok("/etc/passwd") && !review_path_ok("../x") && !review_path_ok("a/../../x") && !review_path_ok("-rf") && !review_path_ok("C:/x") && !review_path_ok("a\"b"));

    char dir[] = "/tmp/c3rv-XXXXXX";   /* a real repository */
    if (!mkdtemp(dir)) { CHECK(0); return; }
    char cmd[600];
    int code;
    snprintf(cmd, sizeof cmd, "cd %s && git init -q && git config user.email t@t && git config user.name T && printf 'one\\ntwo\\nthree\\n' > app.js && git add -A && git commit -qm init", dir);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    snprintf(cmd, sizeof cmd, "cd %s && printf 'one\\nTWO\\nthree\\nfour\\n' > app.js && printf 'a\\nb\\n' > 'new file.txt'", dir);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    n = review_changes(dir, &c);
    CHECK(n == 2);
    if (n == 2) {
        CHECK(!strcmp(c[0].path, "app.js") && c[0].add == 2 && c[0].del == 1);   /* TWO for two, and four */
        CHECK(!strcmp(c[1].path, "new file.txt") && c[1].untracked && c[1].add == 2);
    }
    free(c);
    char *d = review_diff(dir, "app.js");
    CHECK(d && strstr(d, "-two") && strstr(d, "+TWO") && strstr(d, "+four"));
    free(d);
    d = review_diff(dir, "new file.txt");
    CHECK(d && strstr(d, "+a") && strstr(d, "+b"));   /* a new file, shown whole */
    free(d);
    CHECK(review_diff(dir, "../etc/passwd") == NULL);
    char err[200];
    CHECK(review_revert(dir, "app.js", err, sizeof err));
    char p[300];
    snprintf(p, sizeof p, "%s/app.js", dir);
    char *b = pl_read_file(p, NULL);
    CHECK(b && !strcmp(b, "one\ntwo\nthree\n"));   /* back as committed */
    free(b);
    CHECK(review_revert(dir, "new file.txt", err, sizeof err));
    snprintf(p, sizeof p, "%s/new file.txt", dir);
    b = pl_read_file(p, NULL);
    CHECK(b == NULL);   /* never committed: gone */
    free(b);
    snprintf(cmd, sizeof cmd, "cd %s && echo more >> app.js", dir);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    CHECK(review_commit(dir, "Add \"more\"; it's fine", err, sizeof err));   /* quotes in the message: no trouble */
    n = review_changes(dir, &c);
    CHECK(n == 0);
    free(c);
    snprintf(cmd, sizeof cmd, "cd %s && git log -1 --format=%%s", dir);
    char *msg = pl_run(cmd, NULL, NULL, 4096, 20000, &code);
    CHECK(msg && strstr(msg, "Add \"more\"; it's fine"));
    free(msg);
    CHECK(review_changes("/tmp", &c) == -1);   /* not a repository */
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
}

static void test_keymap(void)
{
    Keymap km;
    keymap_defaults(&km);
    TermKey k = key_(K_CHAR, 'r', KM_CTRL);
    CHECK(keymap_action(&km, &k) == A_REVIEW && !strcmp(keymap_label(&km, A_REVIEW), "Ctrl+R"));
    k = key_(K_DOWN, 0, KM_ALT); CHECK(keymap_action(&km, &k) == A_NEXT_THREAD);
    k = key_(K_BACKTAB, 0, 0); CHECK(keymap_action(&km, &k) == A_FOCUS_PREV);
    k = key_(K_F1, 0, 0); CHECK(keymap_action(&km, &k) == A_HELP);
    k = key_(K_CHAR, 'z', 0); CHECK(keymap_action(&km, &k) == -1);
    char err[300];
    CHECK(keymap_load(&km, "{\"review\": \"Ctrl+E\", \"help\": \"F2\"}", err, sizeof err) && !err[0]);
    k = key_(K_CHAR, 'e', KM_CTRL); CHECK(keymap_action(&km, &k) == A_REVIEW && !strcmp(keymap_label(&km, A_REVIEW), "Ctrl+E"));
    k = key_(K_CHAR, 'r', KM_CTRL); CHECK(keymap_action(&km, &k) == -1);   /* the old key is free now */
    CHECK(!keymap_load(&km, "{\"stop\": \"Ctrl+K\", \"nonsense\": \"F3\", \"quit\": \"Ctrl+1\", \"spending\": \"F9\"}", err, sizeof err));
    CHECK(strstr(err, "stop: already used by palette") && strstr(err, "nonsense: no such action") && strstr(err, "quit: not a key"));
    k = key_(K_CHAR, 'x', KM_CTRL); CHECK(keymap_action(&km, &k) == A_STOP);   /* refused: the default stays */
    k = key_(K_F9, 0, 0); CHECK(keymap_action(&km, &k) == A_SPENDING);        /* the good one still applies */
    CHECK(!keymap_load(&km, "not json", err, sizeof err) && strstr(err, "JSON"));
    TermKey p; CHECK(key_parse("Ctrl+Alt+Up", &p) && p.key == K_UP && p.mods == (KM_CTRL | KM_ALT) && !key_parse("Ctrl+", &p));
}

static void test_done_command(void)   /* roadmap 113: a project's test command as the one check, said as it always was */
{
    DoneDef d;
    done_from_command(&d, "npm test");
    CHECK(d.n == 1 && !strcmp(d.c[0].name, "tests") && !strcmp(d.c[0].run, "npm test") && d.c[0].timeout_s == 600 && d.fix_rounds == 0);
    DoneResult r[1] = { { 0, 1, 4.24, NULL } };
    char *w = done_command_words(&d, r);
    CHECK(w && !strcmp(w, "Tests passed (npm test, 4.2s)"));
    free(w);
    r[0].code = 1; r[0].secs = 0.5; r[0].tail = "1 failing\n  login works";
    w = done_command_words(&d, r);
    CHECK(w && !strcmp(w, "Tests failed (npm test, exit 1, 0.5s):\n1 failing\n  login works"));
    free(w);
    r[0].tail = NULL;
    w = done_command_words(&d, r);
    CHECK(w && !strcmp(w, "Tests failed (npm test, exit 1, 0.5s):\n"));
    free(w);
    done_from_command(&d, NULL);
    CHECK(d.n == 1 && !d.c[0].run[0]);
}

static void test_done_checks(void)
{
    DoneDef d;
    CHECK(done_parse("{\"checks\":[{\"name\":\"tests\",\"run\":\"npm test\"},{\"name\":\"types\",\"run\":\"tsc\",\"timeout\":30}],\"fix_rounds\":9}", &d));
    CHECK(d.n == 2 && !strcmp(d.c[1].name, "types") && d.c[1].timeout_s == 30 && d.c[0].timeout_s == 600 && d.fix_rounds == 5);   /* bounded */
    CHECK(!done_parse("{\"checks\":[]}", &d) && strstr(d.error, "no checks"));
    CHECK(!done_parse("{\"checks\":[{\"name\":\"x\",\"run\":\"a\\nb\"}]}", &d));   /* one line: no hidden second command */
    CHECK(!done_parse("nope", &d) && strstr(d.error, "JSON"));

    char dir[] = "/tmp/c3done-XXXXXX";
    if (!mkdtemp(dir)) { CHECK(0); return; }
    char p[300];
    CHECK(done_load(dir, &d) == 0);   /* none: no definition */
    snprintf(p, sizeof p, "%s/.c3code", dir); mkdir(p, 0700);
    snprintf(p, sizeof p, "%s/.c3code/done.json", dir);
    const char *def = "{\"checks\":[{\"name\":\"tests\",\"run\":\"echo all good\"},{\"name\":\"lint\",\"run\":\"echo line1; echo bad style; exit 3\"},"
                      "{\"name\":\"build\",\"run\":\"true\"}],\"fix_rounds\":2}";
    pl_write_file(p, def, strlen(def));
    CHECK(done_load(dir, &d) == 1 && d.n == 3 && d.fix_rounds == 2);
    DoneResult r[DONE_MAX];
    memset(r, 0, sizeof r);
    CHECK(done_run(dir, &d, "%s", r) == 1);   /* one failed */
    CHECK(r[0].code == 0 && r[1].code == 3 && r[2].code == 0 && strstr(r[1].tail, "bad style"));
    char *sum = done_summary(&d, r), *rep = done_report(&d, r);
    CHECK(strstr(sum, "\xE2\x9C\x93 tests") && strstr(sum, "\xE2\x9C\x97 lint (exit 3)") && strstr(sum, "\xE2\x9C\x93 build"));
    CHECK(strstr(rep, "lint failed: `echo line1; echo bad style; exit 3` (exit 3)") && strstr(rep, "bad style") && !strstr(rep, "tests failed"));
    free(sum); free(rep);
    done_results_free(r, d.n);
    pl_write_file(p, "{oops", 5);
    CHECK(done_load(dir, &d) == -1 && d.error[0]);   /* there, but wrong: said so */
    char cmd[300]; int code;
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

static void test_explain(void)
{
    ExplainChange ch[] = {
        { "src/app.js", 3, 1, 0, 0, "@@ -1 +1 @@\n-const port = 3000;\n+const port = Number(process.env.PORT) || 3000;\n" },
        { "README.md", 2, 0, 0, 0, NULL },
        { ".env", 1, 0, 1, 0, "+API_KEY=sk-live-abcdefghijklmnopqrstuvwxyz1234\n" },
        { "tests/old.test.js", 0, 40, 0, 1, NULL } };
    const char *edited[] = { "C:\\proj\\src\\app.js", "C:\\proj\\src\\app.js", "/proj/.env", "README.md" };
    const char *texts[] = { "I'll make the port configurable.", "I changed app.js to read PORT from the environment. Version 1.2 stays. I also noted it in README.md.\n\nAnything else?" };
    Explanation e;
    CHECK(explain_build(ch, 4, edited, 4, texts, 2, &e) == 4);
    CHECK(!strcmp(e.f[0].path, ".env") && (e.f[0].risk & RISK_SECRET) && e.f[0].created);   /* the riskiest first */
    CHECK(!strcmp(e.f[1].path, "tests/old.test.js") && e.f[1].deleted);                      /* then a deletion */
    const ExplainFile *app = NULL;
    for (int i = 0; i < e.n; i++) if (!strcmp(e.f[i].path, "src/app.js")) app = &e.f[i];
    CHECK(app && app->edits == 2 && app->add == 3 && app->words && strstr(app->words, "read PORT from the environment"));   /* both edits; its words */
    CHECK(app && !strstr(app->words, "Version 1.2"));   /* only sentences about it ("1.2" isn't a sentence end) */
    CHECK(e.summary && !strncmp(e.summary, "I changed app.js", 16) && !strstr(e.summary, "Anything else"));   /* the last message, first paragraph */
    CHECK(e.add == 6 && e.del == 41);
    char *md = explain_markdown(&e);
    CHECK(strstr(md, "**4 files changed** (+6 \xE2\x88\x92" "41), riskiest first.") && strstr(md, "### .env \xC2\xB7 \xE2\x9A\xA0"));
    CHECK(strstr(md, "Created (1 lines)") && strstr(md, "Deleted (40 lines)") && strstr(md, "2 edits this turn") && strstr(md, "**Risk:**"));
    CHECK(strstr(md, "not edited by the agent this turn"));   /* tests/old.test.js: changed, but not by an edit we saw */
    CHECK(strstr(md, "**In the agent's words:** I changed app.js"));
    free(md);
    explain_free(&e);
    CHECK(explain_build(NULL, 0, NULL, 0, NULL, 0, &e) == 0);
    md = explain_markdown(&e); CHECK(!strcmp(md, "Nothing changed in this turn.")); free(md);
    explain_free(&e);
}

static void test_rewind(void)
{
    char *log[] = {
        "{\"c3\":\"user\",\"text\":\"make the port configurable\"}",                                            /* 0: turn 1 */
        "{\"c3\":\"checkpoint\",\"commit\":\"aaaa1111\"}",
        "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Done: PORT is read from the environment.\"},{\"type\":\"tool_use\",\"id\":\"x\",\"name\":\"Edit\",\"input\":{}}]}}",
        "{\"type\":\"assistant\",\"parent_tool_use_id\":\"t\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"subagent chatter\"}]}}",
        "{\"type\":\"result\",\"subtype\":\"success\"}",
        "{\"c3\":\"user\",\"text\":\"now add a test\"}",                                                         /* 5: turn 2 */
        "{\"c3\":\"checkpoint\",\"commit\":\"bbbb2222\"}",
        "{\"c3\":\"text\",\"text\":\"Added test/port.test.js.\"}",
    };
    RewindPoint p;
    CHECK(rewind_point(log, 8, 7, &p) && p.from == 5 && !strcmp(p.commit, "bbbb2222") && !strcmp(p.request, "now add a test"));   /* a reply: its turn */
    rewind_free(&p);
    CHECK(rewind_point(log, 8, 2, &p) && p.from == 0 && !strcmp(p.commit, "aaaa1111") && !strcmp(p.request, "make the port configurable"));
    rewind_free(&p);
    char *ctx = rewind_context(log, 5, 0);   /* the conversation before turn 2 */
    CHECK(ctx && !strcmp(ctx, "You: make the port configurable\n\nAgent: Done: PORT is read from the environment."));   /* no tool or subagent chatter */
    free(ctx);
    CHECK(rewind_context(log, 0, 0) == NULL);   /* nothing before the first turn */
    ctx = rewind_context(log, 8, 40);   /* capped: the latest, from a message boundary */
    CHECK(ctx && !strncmp(ctx, "(earlier messages left out)", 27) && strstr(ctx, "Added test/port.test.js.") && !strstr(ctx, "make the port"));
    free(ctx);
    char *none[] = { "{\"c3\":\"info\",\"text\":\"x\"}" };
    CHECK(!rewind_point(none, 1, 0, &p));
}

static void test_sandbox_policy(void)
{
    SandboxPolicy p;
    SandboxPlan o;
    CHECK(sandbox_parse("{}", &p) && p.active && p.files_project && !p.network && !p.strict);   /* the safe defaults */
    CHECK(!sandbox_parse("{\"files\":\"everywhere\"}", &p) && strstr(p.error, "files"));
    CHECK(!sandbox_parse("{\"network\":\"yes\"}", &p) && !sandbox_parse("[1]", &p));
    sandbox_parse("{\"files\":\"project\",\"network\":false}", &p);
    sandbox_plan(&p, SBA_CODEX, 0, &o);
    CHECK(o.level == SBX_ENFORCED && !o.args[0] && !strcmp(o.cx_sandbox, "workspace-write") && !strcmp(o.cx_config, "{\"sandbox_workspace_write\":{\"network_access\":false}}") && strstr(o.describe, "no network"));   /* (in thread/start: roadmap 161) */
    sandbox_plan(&p, SBA_CODEX, 1, &o);
    CHECK(o.level == SBX_PARTIAL && strstr(o.describe, "weaker"));   /* Windows: said so */
    sandbox_plan(&p, SBA_CLAUDE, 0, &o);
    CHECK(o.level == SBX_ENFORCED && strstr(o.settings, "\"enabled\":true") && strstr(o.settings, "\"allowUnsandboxedCommands\":false") && !strstr(o.settings, "failIfUnavailable") && !o.args[0]);   /* (in its one --settings, roadmap 86) */
    sandbox_plan(&p, SBA_CLAUDE, 1, &o);
    CHECK(o.level == SBX_NONE && !o.args[0] && strstr(o.describe, "native Windows") && !o.refuse);   /* none, and it says why */
    sandbox_plan(&p, SBA_OTHER, 0, &o);
    CHECK(o.level == SBX_NONE && !o.refuse);
    sandbox_parse("{\"strict\":true}", &p);
    sandbox_plan(&p, SBA_CLAUDE, 1, &o);
    CHECK(o.refuse && strstr(o.describe, "won't start"));   /* strict: not unprotected */
    sandbox_plan(&p, SBA_CLAUDE, 0, &o);
    CHECK(!o.refuse && strstr(o.settings, "failIfUnavailable"));   /* strict on Linux: Claude fails closed if its sandbox is missing */
    sandbox_parse("{\"files\":\"anywhere\",\"network\":true}", &p);
    sandbox_plan(&p, SBA_CODEX, 0, &o);
    CHECK(!strcmp(o.cx_sandbox, "danger-full-access") && strstr(o.cx_config, "\"network_access\":true") && !o.args[0] && o.level == SBX_ENFORCED);
    SandboxPolicy none = { 0 };
    sandbox_plan(&none, SBA_CODEX, 0, &o);
    CHECK(o.level == SBX_NONE && !o.args[0] && strstr(o.describe, "No sandbox policy"));
}

static void test_context_report(void)
{
    const char *pf[8], *uf[4];
    int nu;
    int n = context_instruction_files(CA_CLAUDE, pf, 8, uf, 4, &nu);
    CHECK(n >= 1 && !strcmp(pf[0], "CLAUDE.md") && nu == 1 && !strcmp(uf[0], ".claude/CLAUDE.md"));
    n = context_instruction_files(CA_CODEX, pf, 8, uf, 4, &nu);
    CHECK(!strcmp(pf[0], "AGENTS.md") && !strcmp(uf[0], ".codex/AGENTS.md"));
    n = context_instruction_files(CA_COPILOT, pf, 8, uf, 4, &nu);
    CHECK(!strcmp(pf[0], ".github/copilot-instructions.md"));
    CHECK(context_tokens(4000) == 1000 && context_tokens(1) == 1);
    CtxReport r;
    memset(&r, 0, sizeof r);
    r.used = 84000; r.window = 100000;
    context_add(&r, CK_INSTRUCTIONS, "CLAUDE.md", "C:/p/CLAUDE.md", 8000, 0);
    context_add(&r, CK_CONVERSATION, "Your messages and its replies", NULL, 40000, 0);
    context_add(&r, CK_ADDED, "Context carried from a rewind", NULL, 4000, 0);   /* 13k known, 71k not: no halves to round */
    context_add(&r, CK_TOOLS, "MCP", NULL, 0, 2);
    char *md = context_markdown(&r);
    CHECK(strstr(md, "**84k tokens in use** of 100k") && strstr(md, "CLAUDE.md: about 2.0k tokens") && strstr(md, "Your messages and its replies: about 10k tokens"));
    CHECK(strstr(md, "MCP: 2 servers") && strstr(md, "**Accounted for:** about 13k") && strstr(md, "**The other 71k** is the agent's own system prompt"));
    CHECK(strstr(md, "over 70% full") != NULL);   /* and what helps */
    free(md);
    memset(&r, 0, sizeof r);
    md = context_markdown(&r);
    CHECK(strstr(md, "hasn't reported") && strstr(md, "None found"));   /* nothing known: said so */
    free(md);
}

static void test_onboarding(void)
{
    char dir[] = "/tmp/c3ob-XXXXXX";
    if (!mkdtemp(dir)) { CHECK(0); return; }
    CHECK(!strcmp(project_kind(dir), ""));   /* nothing to tell by */
    char p[300];
    snprintf(p, sizeof p, "%s/Cargo.toml", dir); pl_write_file(p, "[package]\n", 10);
    CHECK(!strcmp(project_kind(dir), "Rust"));
    snprintf(p, sizeof p, "%s/package.json", dir); pl_write_file(p, "{}", 2);
    CHECK(!strcmp(project_kind(dir), "Node.js"));   /* package.json first: the usual front of a mixed repo */
    const char *t[3];
    starter_tasks("Rust", t);
    CHECK(strstr(t[0], "this Rust project") && strstr(t[1], "Don't change anything yet") && strstr(t[2], "without writing them"));
    starter_tasks("", t);
    CHECK(strstr(t[0], "this project is organised"));   /* no kind: still reads well */
    const char *ag[] = { "Claude", "Codex", NULL }, *none[] = { NULL };
    char *w = welcome_markdown(ag, "Rust", "myapp");
    CHECK(strstr(w, "In **myapp**, a Rust project") && strstr(w, "**Agents found:** Claude, Codex") && strstr(w, "1. Explain how this Rust project") && strstr(w, "**F1**"));
    free(w);
    w = welcome_markdown(none, "", NULL);
    CHECK(strstr(w, "**No agent found yet.**") && strstr(w, "Pick a project folder above"));
    free(w);
    char cmd[300]; int code; snprintf(cmd, sizeof cmd, "rm -rf %s", dir); free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

static void test_focus(void)
{
    FocusThread t[] = {
        { 1, "Unread one", 0, 0, 0, 0, 0, 1, 100 },
        { 2, "Old approval", 1, 0, 0, 0, 0, 0, 50 },
        { 3, "Fine", 0, 0, 0, 0, 0, 0, 10 },
        { 4, "Failing checks", 0, 0, 1, 0, 0, 1, 80 },     /* its most pressing: not done (not unread) */
        { 5, "New approval", 1, 0, 0, 0, 0, 0, 200 },
        { 6, "Broke", 0, 0, 0, 0, 1, 0, 30 } };
    FocusItem it[8];
    int n = focus_items(t, 6, it, 8);
    CHECK(n == 5);   /* "Fine" needs nothing */
    CHECK(it[0].id == 2 && it[1].id == 5);   /* approvals first, the oldest first */
    CHECK(it[2].id == 4 && it[2].kind == FI_NOT_DONE && strstr(it[2].reason, "checks fail"));
    CHECK(it[3].id == 6 && it[3].kind == FI_ERROR && it[4].id == 1 && it[4].kind == FI_UNREAD);
    CHECK(quiet_hours_valid("22:00-08:00") && quiet_hours_valid("12:30-13:15") && !quiet_hours_valid("25:00-08:00") && !quiet_hours_valid("22:00") && !quiet_hours_valid("09:00-09:00") && !quiet_hours_valid(""));
    CHECK(quiet_hours_now("22:00-08:00", 23 * 60) && quiet_hours_now("22:00-08:00", 7 * 60 + 59) && !quiet_hours_now("22:00-08:00", 8 * 60) && !quiet_hours_now("22:00-08:00", 12 * 60));   /* across midnight */
    CHECK(quiet_hours_now("12:30-13:15", 13 * 60) && !quiet_hours_now("12:30-13:15", 13 * 60 + 15) && !quiet_hours_now("nonsense", 0));
}

static void test_outline(void)
{
    char *log[] = {
        "{\"c3\":\"user\",\"text\":\"make the port configurable\\nand keep 3000 as the default\"}",
        "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Looking at app.js. I'll read PORT from the environment instead of hard-coding it. Done.\"}]}}",
        "{\"c3\":\"changes\",\"text\":\"1 file changed, +1 \xE2\x88\x92" "1\"}",
        "{\"c3\":\"info\",\"text\":\"Done: \xE2\x9C\x93 tests 1.0s\"}",
        "{\"type\":\"result\",\"subtype\":\"success\"}",
        "{\"c3\":\"user\",\"text\":\"now deploy it\"}",
        "{\"type\":\"assistant\",\"parent_tool_use_id\":\"x\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"I'll do a subagent thing.\"}]}}",
        "{\"c3\":\"error\",\"text\":\"Agent crashed\\nstack...\"}",
        "{\"type\":\"result\",\"subtype\":\"error_during_execution\"}" };
    OutlineTurn o[8];
    int n = outline_build(log, 9, o, 8);
    CHECK(n == 2 && o[0].line == 0 && o[1].line == 5);
    CHECK(!strcmp(o[0].request, "make the port configurable"));   /* the first line */
    CHECK(strstr(o[0].result, "1 file changed") && strstr(o[0].result, "Done: \xE2\x9C\x93 tests") && !o[0].failed);
    CHECK(o[0].ndec == 1 && !strcmp(o[0].decision[0], "I'll read PORT from the environment instead of hard-coding it."));   /* its words */
    CHECK(o[1].failed && strstr(o[1].result, "Agent crashed") && o[1].ndec == 0);   /* not the subagent's */
    char *md = outline_markdown(o, n);
    CHECK(strstr(md, "**2 requests**") && strstr(md, "1. **make the port configurable**") && strstr(md, "> I'll read PORT") && strstr(md, "\xE2\x9C\x97 Agent crashed"));
    free(md);
}

static void test_intent(void)
{
    const char *ag[] = { "claude", "codex", "gemini", "cursor" }, *md[] = { "plan", "default", "auto" };
    Intent it;
    CHECK(intent_parse("switch to codex", ag, 4, md, 3, &it) == IN_SWITCH_AGENT && it.agent == 1 && !strcmp(it.preview, "Switch this thread's agent to Codex"));
    CHECK(intent_parse("Use Gemini", ag, 4, md, 3, &it) == IN_SWITCH_AGENT && it.agent == 2);
    CHECK(intent_parse("new worktree thread for the login bug", ag, 4, md, 3, &it) == IN_NEW_WORKTREE && it.agent == -1 && !strcmp(it.arg, "the login bug") && !strcmp(it.preview, "New worktree thread: the login bug"));
    CHECK(intent_parse("new codex worktree thread for the Login Bug", ag, 4, md, 3, &it) == IN_NEW_WORKTREE && it.agent == 1 && !strcmp(it.arg, "the Login Bug") && strstr(it.preview, "with Codex: the Login Bug"));   /* as typed */
    CHECK(intent_parse("start a thread about caching", ag, 4, md, 3, &it) == IN_NEW_THREAD && !strcmp(it.arg, "caching"));
    CHECK(intent_parse("new thread", ag, 4, md, 3, &it) == IN_NEW_THREAD && !it.arg[0] && !strcmp(it.preview, "New thread"));
    CHECK(intent_parse("new thread for fixing codex output", ag, 4, md, 3, &it) == IN_NEW_THREAD && it.agent == -1);   /* named after "thread": the task, not the agent */
    CHECK(intent_parse("show me what failed", ag, 4, md, 3, &it) == IN_NEEDS_ME);
    CHECK(intent_parse("What failed?", ag, 4, md, 3, &it) == IN_NEEDS_ME);
    CHECK(intent_parse("switch to plan mode", ag, 4, md, 3, &it) == IN_MODE && !strcmp(it.arg, "plan"));
    CHECK(intent_parse("undo that", ag, 4, md, 3, &it) == IN_UNDO && strstr(it.preview, "asks first"));
    CHECK(intent_parse("find PORT", ag, 4, md, 3, &it) == IN_FIND && !strcmp(it.arg, "PORT"));
    CHECK(intent_parse("commit as Fix the port", ag, 4, md, 3, &it) == IN_COMMIT && !strcmp(it.arg, "Fix the port"));
    CHECK(intent_parse("outline", ag, 4, md, 3, &it) == IN_OUTLINE && intent_parse("what changed", ag, 4, md, 3, &it) == IN_REVIEW);
    const char *cm[] = { "default", "accept edits", "plan", "bypass permissions" };   /* Claude's, as people say them */
    CHECK(intent_parse("switch to accept edits mode", ag, 4, cm, 4, &it) == IN_MODE && !strcmp(it.arg, "accept edits"));
    CHECK(intent_parse("plan mode", ag, 4, cm, 4, &it) == IN_MODE && !strcmp(it.arg, "plan"));
    CHECK(intent_parse("bypass permissions mode", ag, 4, cm, 4, &it) == IN_MODE && !strcmp(it.arg, "bypass permissions"));
    CHECK(intent_parse("read only mode", ag, 4, cm, 4, &it) == IN_NONE);   /* not one of this agent's */
    CHECK(intent_parse("explain quantum physics to me", ag, 4, md, 3, &it) == IN_NONE);   /* not a command: no guess */
    CHECK(intent_parse("stopwatch", ag, 4, md, 3, &it) == IN_NONE && intent_parse("use something else", ag, 4, md, 3, &it) == IN_NONE);
    const char *names[] = { "Outline of this thread", "What's in the agent's context?", "Keys\xE2\x80\xA6" };
    CHECK(intent_pick("Outline of this thread", names, 3) == 0);
    CHECK(intent_pick("  \"what's in the agent's context?\".\n", names, 3) == 1);   /* quotes, case, a full stop */
    CHECK(intent_pick("- Keys\xE2\x80\xA6", names, 3) == 2);
    CHECK(intent_pick("NONE", names, 3) == -1 && intent_pick("Delete everything", names, 3) == -1 && intent_pick("", names, 3) == -1 && intent_pick(NULL, names, 3) == -1);   /* no guess */
    CHECK(intent_pick("I think you meant the outline", names, 3) == -1);   /* not a name: not an answer */
    CHECK(intent_pick("Sure.\n\nOutline of this thread\n\n", names, 3) == 0);   /* the last line is the answer */
    CHECK(intent_pick("Outline of this thread\nor maybe not", names, 3) == -1);   /* ...and only the last */
}

static char g_tw[8192], g_te[8192];   /* what the engine wrote to the agent; what it told the front end */
static void tw_add(char *b, const char *s) { size_t L = strlen(b); snprintf(b + L, 8192 - L, "%s\n", s); }
static void ts_write(void *c, const char *l) { (void)c; tw_add(g_tw, l); }
static void ts_session(void *c, const char *id) { (void)c; char m[200]; snprintf(m, sizeof m, "session %s", id); tw_add(g_te, m); }
static void ts_text(void *c, const char *x) { (void)c; char m[300]; snprintf(m, sizeof m, "text %s", x); tw_add(g_te, m); }
static void ts_tool(void *c, const char *x) { (void)c; char m[300]; snprintf(m, sizeof m, "tool %s", x); tw_add(g_te, m); }
static void ts_gone(void *c) { (void)c; tw_add(g_te, "approval gone"); }
static void ts_ask(void *c, const TurnAsk *q) { (void)c; char m[600]; snprintf(m, sizeof m, "ask %s: %s [%s] %s %s", q->server, q->message, q->url_mode ? "link" : "form", q->url_mode ? (q->url ? q->url : "") : (q->schema ? q->schema : "-"), q->order ? q->order : "-"); tw_add(g_te, m); }
static void ts_ask_gone(void *c) { (void)c; tw_add(g_te, "ask gone"); }
static void ts_appr(void *c, const TurnApproval *a) { (void)c; char m[300]; snprintf(m, sizeof m, "approval %s%s%s", a->file ? "edit " : "", a->command ? "command " : "", a->text); tw_add(g_te, m); }
static void ts_done(void *c, int failed, const char *why, double cost, double secs) { (void)c; (void)secs; char m[200]; snprintf(m, sizeof m, "done %d %s %.2f", failed, why ? why : "-", cost); tw_add(g_te, m); }
static void ts_err(void *c, const char *x) { (void)c; char m[300]; snprintf(m, sizeof m, "error %s", x); tw_add(g_te, m); }
static void ts_step(void *c, const TurnToolStep *x) { (void)c; char m[600]; snprintf(m, sizeof m, "step %s %s %d %s [%s]", x->id ? x->id : "", x->kind ? x->kind : "", x->status, x->lang ? x->lang : "-", x->body ? x->body : ""); tw_add(g_te, m); }
static void ts_thought(void *c, const char *x) { (void)c; char m[300]; snprintf(m, sizeof m, "thought %s", x); tw_add(g_te, m); }
static void ts_plan(void *c, const char *x) { (void)c; char m[300]; snprintf(m, sizeof m, "plan [%s]", x); tw_add(g_te, m); }
static void ts_mode(void *c, const char *x) { (void)c; char m[100]; snprintf(m, sizeof m, "mode %s", x); tw_add(g_te, m); }
static void ts_opts(void *c, const char *x) { (void)c; char m[300]; snprintf(m, sizeof m, "options %s", x); tw_add(g_te, m); }
static void ts_cat(void *c, const char *x) { (void)c; char m[400]; snprintf(m, sizeof m, "catalog %s", x); tw_add(g_te, m); }
static void ts_model(void *c, const char *x) { (void)c; char m[200]; snprintf(m, sizeof m, "model %s", x); tw_add(g_te, m); }
static void ts_resp(void *c, int id, const char *x) { (void)c; char m[400]; snprintf(m, sizeof m, "response %d %s", id, x); tw_add(g_te, m); }
static void ts_usage(void *c, double tok) { (void)c; char m[100]; snprintf(m, sizeof m, "usage %.0f", tok); tw_add(g_te, m); }
static void ts_notice(void *c, const char *x) { (void)c; char m[600]; snprintf(m, sizeof m, "notice %s", x); tw_add(g_te, m); }
static void ts_opened(void *c, int r, int f) { (void)c; char m[60]; snprintf(m, sizeof m, "opened resumed=%d forked=%d", r, f); tw_add(g_te, m); }
static void ts_iack(void *c) { (void)c; tw_add(g_te, "interrupt taken"); }
static int g_ts_take;   /* the front end takes the agent's request */
static int ts_request(void *c, const char *id, const char *method, const char *line) { (void)c; (void)line; char m[200]; snprintf(m, sizeof m, "request %s %s", id, method); tw_add(g_te, m); return g_ts_take; }
static TurnSink ts_sink(void) { return (TurnSink){ .request = ts_request, .interrupt_ack = ts_iack, .notice = ts_notice, .opened = ts_opened, .model = ts_model, .response = ts_resp, .usage = ts_usage, .write = ts_write, .session = ts_session, .text = ts_text, .tool = ts_tool, .approval = ts_appr, .approval_gone = ts_gone, .ask = ts_ask, .ask_gone = ts_ask_gone, .turn_done = ts_done, .error = ts_err,
                                                   .step = ts_step, .thought = ts_thought, .plan = ts_plan, .mode = ts_mode, .options = ts_opts, .catalog = ts_cat }; }

static char *tx_unseal(void *c, const char *sealed) { (void)c; return !strncmp(sealed, "sealed:", 7) ? strdup(sealed + 7) : NULL; }   /* the tests' "sealing" */
static void tx_line(const char *dir, const char *day, const char *project, const char *agent, int n)   /* n turns' spans, in a day file */
{
    char p[600];
    snprintf(p, sizeof p, "%s/%s", dir, day);
    FILE *f = fopen(p, "ab");
    for (int i = 0; f && i < n; i++) {
        TraceTurn *t = calloc(1, sizeof *t);
        unsigned char rnd[24];
        pl_random(rnd, sizeof rnd);
        trace_begin(t, 0, agent, NULL, "m1", "conv-1", "t1", project, NULL, 1700000000000ULL, rnd);
        trace_tool_start(t, "x", "Bash", "command", NULL, 1700000000100ULL, rnd);
        trace_end(t, 0, NULL, 0.02, 1700000000500ULL);
        char *j = trace_otlp(t, "1.34", "box");
        fprintf(f, "%s\n", j);
        free(j);
        trace_free(t);
        free(t);
    }
    if (f) fclose(f);
}
static int tx_count(const char *log, const char *what)   /* lines of the stand-in's log with what in them */
{
    char *l = pl_read_file(log, NULL);
    int n = 0;
    for (char *q = l; q && (q = strstr(q, what)); q += strlen(what)) n++;
    free(l);
    return n;
}

static void test_trace_export(void)
{
    TraceExportCfg *cfg = calloc(1, sizeof *cfg);
    char err[300], url[800], hd[4000], why[300], d[600];
    /* where: the destinations, their requests */
    CHECK(trace_export_parse(cfg, "{\"all\":{\"kind\":\"langfuse\",\"region\":\"eu\",\"public_key\":\"pk-lf-1\",\"sealed\":\"sealed:sk-lf-2\"},"
                             "\"projects\":[{\"folder\":\"/w/app\",\"kind\":\"langsmith\",\"region\":\"eu\",\"project\":\"app\",\"sealed\":\"sealed:lsv2_k\"},{\"folder\":\"/w/app/secret\",\"kind\":\"off\"}]}", err, sizeof err));
    CHECK(cfg->all.kind == TX_LANGFUSE && cfg->nproj == 2 && trace_export_any(cfg));
    CHECK(trace_dest_for(cfg, "/w/app/src")->kind == TX_LANGSMITH && trace_dest_for(cfg, "/w/app/secret/x")->kind == TX_OFF && trace_dest_for(cfg, "/w/apple")->kind == TX_LANGFUSE
          && trace_dest_for(cfg, "C:\\W\\App")->kind == TX_LANGFUSE && trace_dest_own(cfg, "/w/app/") == &cfg->proj[0].d);   /* the nearest folder; not a prefix of a name */
    trace_dest_describe(&cfg->all, d, sizeof d);
    CHECK(!strcmp(d, "Langfuse (EU)"));
    trace_dest_describe(&cfg->proj[0].d, d, sizeof d);
    CHECK(!strcmp(d, "LangSmith (EU), project app"));
    CHECK(trace_dest_request(&cfg->all, "sk-lf-2", url, sizeof url, hd, sizeof hd, why, sizeof why) && !strcmp(url, "https://cloud.langfuse.com/api/public/otel/v1/traces")
          && strstr(hd, "Authorization: Basic cGstbGYtMTpzay1sZi0y\n") && strstr(hd, "x-langfuse-ingestion-version: 4") && strstr(hd, "Content-Type: application/x-protobuf"));
    CHECK(trace_dest_request(&cfg->proj[0].d, "lsv2_k", url, sizeof url, hd, sizeof hd, why, sizeof why) && !strcmp(url, "https://eu.api.smith.langchain.com/otel/v1/traces")
          && strstr(hd, "x-api-key: lsv2_k\n") && strstr(hd, "Langsmith-Project: app\n"));
    TraceDest own = { .kind = TX_LANGFUSE, .region = "own", .url = "http://localhost:3000", .public_key = "pk-lf-x", .sealed = "s" };
    CHECK(trace_dest_request(&own, "sk", url, sizeof url, hd, sizeof hd, why, sizeof why) && !strcmp(url, "http://localhost:3000/api/public/otel/v1/traces"));
    TraceDest lso = { .kind = TX_LANGSMITH, .region = "own", .url = "https://ls.example.com", .sealed = "s" };
    CHECK(trace_dest_request(&lso, "k", url, sizeof url, hd, sizeof hd, why, sizeof why) && !strcmp(url, "https://ls.example.com/api/v1/otel/v1/traces") && !strstr(hd, "Langsmith-Project"));
    TraceDest col = { .kind = TX_COLLECTOR, .url = "http://otel:4318", .headers = "x-team: a" };
    CHECK(trace_dest_request(&col, "Authorization: Bearer t", url, sizeof url, hd, sizeof hd, why, sizeof why) && !strcmp(url, "http://otel:4318/v1/traces") && strstr(hd, "x-team: a\nAuthorization: Bearer t\n"));
    snprintf(col.url, sizeof col.url, "http://otel:4318/v1/traces");
    CHECK(trace_dest_request(&col, NULL, url, sizeof url, hd, sizeof hd, why, sizeof why) && !strcmp(url, "http://otel:4318/v1/traces"));   /* (not twice) */
    CHECK(!trace_dest_request(&cfg->all, NULL, url, sizeof url, hd, sizeof hd, why, sizeof why) && strstr(why, "couldn't be unsealed"));
    CHECK(!trace_dest_request(&cfg->all, "sk\nx: y", url, sizeof url, hd, sizeof hd, why, sizeof why));   /* no header smuggled in a key */
    TraceExportCfg *c2 = calloc(1, sizeof *c2);
    CHECK(!trace_export_parse(c2, "{\"all\":{\"kind\":\"langfuse\",\"region\":\"mars\",\"public_key\":\"pk-lf-1\",\"sealed\":\"x\"}}", err, sizeof err) && strstr(err, "no region \"mars\""));
    CHECK(!trace_export_parse(c2, "{\"all\":{\"kind\":\"langfuse\",\"region\":\"eu\",\"sealed\":\"x\"}}", err, sizeof err) && strstr(err, "public key"));
    CHECK(!trace_export_parse(c2, "{\"all\":{\"kind\":\"collector\",\"url\":\"otel:4318\"}}", err, sizeof err) && strstr(err, "needs its address"));
    CHECK(!trace_export_parse(c2, "{\"all\":{\"kind\":\"langsmith\",\"region\":\"nowhere\"}}", err, sizeof err) && !c2->all.kind);   /* refused: as it was */
    CHECK(trace_export_parse(c2, "{\"all\":{\"kind\":\"langsmith\",\"region\":\"us\"}}", err, sizeof err) && !trace_dest_valid(&c2->all, why, sizeof why) && strstr(why, "API key"));   /* kept, said when it's used */
    memset(c2, 0, sizeof *c2);
    cJSON *js = trace_export_to_json(cfg);
    char *jt = cJSON_PrintUnformatted(js);
    CHECK(trace_export_parse(c2, jt, err, sizeof err) && c2->nproj == 2 && !strcmp(c2->proj[0].d.project, "app") && !strcmp(c2->all.sealed, "sealed:sk-lf-2") && !strstr(jt, "\"sk-lf-2\""));
    free(jt);
    cJSON_Delete(js);
    CHECK(trace_dest_set_project(c2, "/w/app", NULL) && c2->nproj == 1 && trace_dest_set_project(c2, "/w/new", &col) && c2->nproj == 2 && trace_dest_set_project(c2, "/w/new/", &own) && c2->nproj == 2 && c2->proj[1].d.kind == TX_LANGFUSE);
    /* the spans as OTLP protobuf */
    TraceTurn *t = calloc(1, sizeof *t);
    unsigned char rnd[24];
    for (int i = 0; i < 24; i++) rnd[i] = (unsigned char)(0xA0 + i);
    trace_begin(t, 0, "claude", NULL, "m", "conv-9", "", "/w", NULL, 1000, rnd);
    trace_usage(t, 5, 6, -1, -1);
    trace_end(t, 1, "interrupted", 0.5, 2000);
    char *j = trace_otlp(t, "1.34", "box");
    TxBuf b = { 0 };
    CHECK(trace_otlp_proto(j, TX_COLLECTOR, &b) && b.n > 100 && b.b[0] == 0x0A);   /* field 1, resource_spans */
    int has_id = 0, has_name = 0;
    for (size_t i = 0; i + 16 <= b.n; i++) { if (!memcmp(b.b + i, rnd, 16)) has_id = 1; if (!memcmp(b.b + i, "invoke_agent claude", 16)) has_name = 1; }
    CHECK(has_id && has_name);
    size_t one = b.n;
    CHECK(trace_otlp_proto(j, TX_COLLECTOR, &b) && b.n == 2 * one);   /* turns concatenated: one request */
    txbuf_free(&b);
    CHECK(trace_otlp_proto(j, TX_LANGFUSE, &b) && b.n > one);   /* Langfuse's session and cost besides */
    int sess = 0;
    for (size_t i = 0; i + 10 <= b.n; i++) if (!memcmp(b.b + i, "session.id", 10)) sess = 1;
    CHECK(sess);
    txbuf_free(&b);
    CHECK(!trace_otlp_proto("{\"resourceSpans\":[{\"scopeSpans\":[{\"spans\":[{\"traceId\":\"zz\",\"spanId\":\"1\"}]}]}]}", TX_COLLECTOR, &b) && !trace_otlp_proto("nope", TX_COLLECTOR, &b));
    txbuf_free(&b);
    free(j);
    trace_free(t);
    free(t);
    char m[200];
    const unsigned char pr[] = { 0x0A, 0x10, 0x08, 0x03, 0x12, 0x0C, 's', 'p', 'a', 'n', 's', ' ', 't', 'o', 'o', ' ', 'o', 'l' };
    CHECK(trace_export_rejected((const char *)pr, sizeof pr, m, sizeof m) == 3 && !strcmp(m, "spans too ol"));
    CHECK(trace_export_rejected("{\"partialSuccess\":{\"rejectedSpans\":\"2\",\"errorMessage\":\"bad\"}}", 60, m, sizeof m) == 2 && !strcmp(m, "bad") && !trace_export_rejected("", 0, m, sizeof m));
    CHECK(trace_export_verdict(200) == TXV_SENT && trace_export_verdict(0) == TXV_RETRY && trace_export_verdict(503) == TXV_RETRY && trace_export_verdict(429) == TXV_RETRY
          && trace_export_verdict(401) == TXV_KEYS && trace_export_verdict(400) == TXV_SKIP && trace_export_verdict(413) == TXV_SKIP);
    CHECK(trace_export_backoff_ms(1) == 2000 && trace_export_backoff_ms(3) == 8000 && trace_export_backoff_ms(30) == 300000);

    /* sending what's been recorded: from now on, in batches, a project's to its own, off ones passed over, retried */
    char dir[] = "/tmp/c3txXXXXXX", log[300], cmd[600];
    if (!mkdtemp(dir)) { CHECK(0); return; }
    snprintf(log, sizeof log, "%s/otlp.jsonl", dir);
    snprintf(cmd, sizeof cmd, "python3 tests/fake_otlp.py 38893 %s --fail 1", log);
    PlProc *srv = pl_proc_start(cmd, NULL, NULL, NULL, NULL, NULL, err, sizeof err);
    wait_port(38893);
    TraceExportCfg *e = calloc(1, sizeof *e);
    CHECK(trace_export_parse(e, "{\"all\":{\"kind\":\"collector\",\"url\":\"http://127.0.0.1:38893\",\"headers\":\"x-team: a\"},\"projects\":[{\"folder\":\"/w/quiet\",\"kind\":\"off\"},"
                             "{\"folder\":\"/w/lf\",\"kind\":\"langfuse\",\"region\":\"own\",\"url\":\"http://127.0.0.1:38893\",\"public_key\":\"pk-lf-1\",\"sealed\":\"sealed:sk-lf-2\"}]}", err, sizeof err));
    tx_line(dir, "2026-11-20.jsonl", "/w/app", "claude", 2);   /* before export was on: not sent */
    TraceExportState st;
    memset(&st, 0, sizeof st);
    CHECK(!trace_export_step(dir, e, tx_unseal, NULL, &st, 1000, 1u << 20));   /* no cursor yet: from now on */
    TraceCursor cur;
    CHECK(trace_cursor_load(dir, &cur) && !strcmp(cur.file, "2026-11-20.jsonl") && cur.offset > 0);
    tx_line(dir, "2026-11-20.jsonl", "/w/app", "claude", 3);
    tx_line(dir, "2026-11-20.jsonl", "/w/quiet", "codex", 1);
    tx_line(dir, "2026-11-21.jsonl", "/w/lf/x", "codex", 2);
    tx_line(dir, "2026-11-21.jsonl", "/w/app", "gemini", 1);
    CHECK(!trace_export_step(dir, e, tx_unseal, NULL, &st, 2000, 1u << 20) && st.attempt == 1 && st.next_ms == 4000 && strstr(st.last, "busy or down (HTTP 503)") && st.pending >= 3);   /* down: waits */
    CHECK(!trace_export_step(dir, e, tx_unseal, NULL, &st, 3000, 1u << 20));   /* not yet */
    CHECK(trace_export_step(dir, e, tx_unseal, NULL, &st, 4000, 1u << 20) && st.sent == 3 && !st.attempt && strstr(st.last, "Sent 3 turns to the collector at http://127.0.0.1:38893"));
    CHECK(trace_export_step(dir, e, tx_unseal, NULL, &st, 4100, 1u << 20) && st.sent == 3);   /* the quiet project's: passed over */
    CHECK(trace_export_step(dir, e, tx_unseal, NULL, &st, 4200, 1u << 20) && st.sent == 5 && strstr(st.last, "Langfuse (your own: http://127.0.0.1:38893)"));   /* the next day's; its own place */
    CHECK(trace_export_step(dir, e, tx_unseal, NULL, &st, 4300, 1u << 20) && st.sent == 6);
    CHECK(!trace_export_step(dir, e, tx_unseal, NULL, &st, 4400, 1u << 20) && st.pending == 0);   /* all sent */
    CHECK(tx_count(log, "\"answered\": 503") == 1 && tx_count(log, "\"answered\": 200") == 3 && tx_count(log, "invoke_agent codex") == 2 && tx_count(log, "invoke_agent gemini") == 1
          && tx_count(log, "\"bad\": false") == 4 && tx_count(log, "basic cGstbGYtMTpzay1sZi0y") + tx_count(log, "Basic cGstbGYtMTpzay1sZi0y") == 1 && tx_count(log, "\"x-team\": \"a\"") == 3
          && tx_count(log, "\"session.id\": \"conv-1\"") == 2 && tx_count(log, "\"/api/public/otel/v1/traces\"") == 1);
    /* the test trace: arrived, or why not */
    CHECK(trace_export_test(&e->all, NULL, "1.34", "box", m, sizeof m) && strstr(m, "It arrived: the collector at http://127.0.0.1:38893 took the test trace (HTTP 200)"));
    TraceDest none = { .kind = TX_COLLECTOR, .url = "http://127.0.0.1:38894" };
    CHECK(!trace_export_test(&none, NULL, "1.34", "box", m, sizeof m) && strstr(m, "It didn't arrive: couldn't reach the collector at http://127.0.0.1:38894"));
    CHECK(tx_count(log, "invoke_agent c3code") == 1);
    pl_proc_kill(srv);
    pl_proc_finish(srv, 2000);
    snprintf(cmd, sizeof cmd, "python3 tests/fake_otlp.py 38893 %s --need Authorization:Bearer\\ ok", log);
    srv = pl_proc_start(cmd, NULL, NULL, NULL, NULL, NULL, err, sizeof err);
    wait_port(38893);
    CHECK(!trace_export_test(&e->all, "Authorization: Bearer no", "1.34", "box", m, sizeof m) && strstr(m, "refused the keys (HTTP 401)"));
    tx_line(dir, "2026-11-21.jsonl", "/w/app", "claude", 1);
    memset(&st, 0, sizeof st);
    CHECK(!trace_export_step(dir, e, tx_unseal, NULL, &st, 5000, 1u << 20) && st.keys_refused && st.next_ms == 305000 && strstr(st.last, "refused the keys"));   /* waits for the right keys */
    pl_proc_kill(srv);
    pl_proc_finish(srv, 2000);
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    int code;
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
    free(e);
    free(c2);
    free(cfg);
}

static void tv_write(const char *dir, const char *day, const char *agent, const char *project, unsigned long long start, int failed, int capture, int steps, int step_fail)
{
    char p[600];
    snprintf(p, sizeof p, "%s/%s", dir, day);
    FILE *f = fopen(p, "ab");
    TraceTurn *t = calloc(1, sizeof *t);
    unsigned char rnd[24];
    pl_random(rnd, sizeof rnd);
    trace_begin(t, capture, agent, NULL, "model-x", "conv", "th1", project, "what's the port?", start, rnd);
    for (int i = 0; i < steps; i++) { char id[16]; snprintf(id, sizeof id, "s%d", i); trace_tool_start(t, id, i ? "Bash" : "Read", i ? "command" : "read", NULL, start + 1000 + 1000ULL * i, rnd); trace_tool_end(t, id, i == step_fail, NULL, start + 1500 + 1000ULL * i); }
    trace_text(t, "It's 3000.");
    trace_usage(t, 1200, 300, 80, -1);
    trace_end(t, failed, failed ? "interrupted" : NULL, 0.0125, start + 4100);
    char *j = trace_otlp(t, "1.36", "box");
    if (f) { fprintf(f, "%s\n", j); fclose(f); }
    free(j);
    trace_free(t);
    free(t);
}

static void test_trace_view(void)
{
    char dir[] = "/tmp/c3tvXXXXXX";
    if (!mkdtemp(dir)) { CHECK(0); return; }
    unsigned long long d1 = 1795219200000ULL, d2 = d1 + 86400000ULL;   /* 2026-11-21 and -22, 00:00 UTC */
    tv_write(dir, "2026-11-21.jsonl", "claude", "/w/app", d1 + 3600000, 0, 0, 2, -1);
    tv_write(dir, "2026-11-21.jsonl", "codex", "/w/app/sub", d1 + 7200000, 1, 0, 1, -1);
    tv_write(dir, "2026-11-22.jsonl", "claude", "/w/other", d2 + 3600000, 0, 1, 3, 1);
    tv_write(dir, "2026-11-22.jsonl", "gemini", "/w/app", d2 + 7200000, 0, 0, 0, -1);
    char p[600];
    snprintf(p, sizeof p, "%s/2026-11-22.jsonl", dir);
    FILE *f = fopen(p, "ab");
    if (f) { fputs("not a span\n{\"resourceSpans\":[]}\n", f); fclose(f); }   /* passed over */
    char days[8][11];
    CHECK(tv_days(dir, days, 8) == 2 && !strcmp(days[0], "2026-11-22") && !strcmp(days[1], "2026-11-21"));
    TvList l;
    CHECK(tv_load(dir, NULL, 100, &l) == 4 && !strcmp(l.t[0].agent, "gemini") && !strcmp(l.t[1].agent, "claude") && !strcmp(l.t[3].agent, "claude") && !l.more);   /* newest first */
    TvTurn *c = &l.t[1];
    CHECK(c->dur_ms == 4100 && c->in_tokens == 1200 && c->out_tokens == 300 && c->cache_tokens == 80 && c->cost > 0.0124 && !strcmp(c->model, "model-x") && !strcmp(c->thread, "th1")
          && !strcmp(c->day, "2026-11-22") && c->nsteps == 3 && c->failed_steps == 1 && !c->failed && c->steps[1].failed && c->steps[1].start_ms == 2000 && c->steps[1].dur_ms == 500 && !strcmp(c->steps[0].name, "Read"));
    CHECK(c->input && !strcmp(c->input, "what's the port?") && c->output && !strcmp(c->output, "It's 3000.") && !l.t[0].input);   /* content only when it was recorded */
    CHECK(l.t[2].failed && !strcmp(l.t[2].error, "interrupted") && !strcmp(l.t[2].agent, "codex"));
    TvTotals tt;
    tv_totals(&l, &tt);
    CHECK(tt.turns == 4 && tt.failed == 1 && tt.steps == 6 && tt.failed_steps == 1 && tt.dur_ms == 4 * 4100 && tt.in_tokens == 4800 && tt.cost > 0.049);
    char ag[8][32], pr[8][400];
    CHECK(tv_agents(&l, ag, 8) == 3 && !strcmp(ag[0], "gemini") && tv_projects(&l, pr, 8) == 3);
    char line[400];
    tv_line(&l.t[2], line, sizeof line);
    CHECK(strstr(line, "codex  sub  4.1 s  1.2k in / 300 out  $0.0125  1 step  failed: interrupted") != NULL);
    tv_line(c, line, sizeof line);
    CHECK(strstr(line, "3 steps  1 step failed") != NULL);
    char *tl = tv_timeline(c, 40);
    CHECK(tl && strstr(tl, "turn  4.1 s") && strstr(tl, "  Bash  500 ms  (failed)") && strstr(tl, "2.0 s  ") && strstr(tl, "model-x  \xC2\xB7  /w/other"));
    free(tl);
    cJSON *js = tv_to_json(&l, 1);
    char *jt = cJSON_PrintUnformatted(js);
    CHECK(strstr(jt, "\"turns\":[{") && strstr(jt, "\"agent\":\"gemini\"") && strstr(jt, "\"name\":\"Bash\"") && strstr(jt, "\"totals\":{\"turns\":4") && strstr(jt, "\"input\":\"what's the port?\""));
    free(jt);
    cJSON_Delete(js);
    tv_list_free(&l);
    TvFilter fl = { .agent = "claude" };
    CHECK(tv_load(dir, &fl, 100, &l) == 2);
    tv_list_free(&l);
    TvFilter fp = { .project = "/w/app/" };
    CHECK(tv_load(dir, &fp, 100, &l) == 3);   /* it, and inside it */
    tv_list_free(&l);
    TvFilter fd = { .day = "2026-11-21", .failed_only = 1 };
    CHECK(tv_load(dir, &fd, 100, &l) == 1 && !strcmp(l.t[0].agent, "codex"));
    tv_list_free(&l);
    TvFilter ff = { .failed_only = 1 };
    CHECK(tv_load(dir, &ff, 100, &l) == 2);   /* a failed turn, and a turn with a failed step */
    tv_list_free(&l);
    CHECK(tv_load(dir, NULL, 3, &l) == 3 && l.more);
    tv_list_free(&l);
    char b[32];
    tv_dur(350, b, sizeof b); CHECK(!strcmp(b, "350 ms"));
    tv_dur(125000, b, sizeof b); CHECK(!strcmp(b, "2 min 5 s"));
    tv_tokens(3400000, b, sizeof b); CHECK(!strcmp(b, "3.4M"));
    tv_tokens(-1, b, sizeof b); CHECK(!strcmp(b, "-"));
    char cmd[300];
    int code;
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

static void test_trace_local(void)
{
    CHECK(trace_local_count() == 3 && trace_local_find("Langfuse") && trace_local_find("jaeger") && trace_local_find("phoenix") && !trace_local_find("nope"));
    const TraceLocalTool *lf = trace_local_find("langfuse"), *jg = trace_local_find("jaeger"), *ph = trace_local_find("phoenix");
    char *g = trace_local_guide(lf);
    CHECK(strstr(g, "git clone https://github.com/langfuse/langfuse.git") && strstr(g, "docker compose up") && strstr(g, "doesn't install it for you") && strstr(g, "Sign up")
          && strstr(g, "http://localhost:3000/api/public/otel/v1/traces"));
    free(g);
    g = trace_local_guide(jg);
    CHECK(strstr(g, "-p 4318:4318") && strstr(g, "http://localhost:4318/v1/traces") && strstr(g, "16686") && !strstr(g, "Before traces go there"));
    free(g);
    char b[400], m[600];
    CHECK(trace_local_base(jg, NULL, b, sizeof b) && !strcmp(b, "http://localhost:4318") && trace_local_base(jg, "http://box:4318/v1/traces/", b, sizeof b) && !strcmp(b, "http://box:4318")
          && !trace_local_base(jg, "box:4318", b, sizeof b));
    TraceDest d;
    CHECK(trace_local_preset(lf, NULL, &d) && d.kind == TX_LANGFUSE && !strcmp(d.region, "own") && !strcmp(d.url, "http://localhost:3000") && !d.sealed[0]);
    CHECK(trace_local_preset(ph, "http://127.0.0.1:7000/", &d) && d.kind == TX_COLLECTOR && !strcmp(d.url, "http://127.0.0.1:7000/v1/traces"));
    /* the check: nothing there; a collector that takes OTLP; a health check that answers; something else */
    CHECK(!trace_local_check(jg, "http://127.0.0.1:38876", m, sizeof m) && strstr(m, "Nothing answers at http://127.0.0.1:38876: is Jaeger started?"));
    char log[] = "/tmp/c3_tl_otlp.jsonl", err[200], cmd[300];
    remove(log);
    snprintf(cmd, sizeof cmd, "python3 tests/fake_otlp.py 38876 %s --get /healthz", log);
    PlProc *srv = pl_proc_start(cmd, NULL, NULL, NULL, NULL, NULL, err, sizeof err);
    wait_port(38876);
    CHECK(trace_local_check(jg, "http://127.0.0.1:38876", m, sizeof m) && strstr(m, "Jaeger is running at http://127.0.0.1:38876, ready for traces"));
    CHECK(trace_local_check(ph, "http://127.0.0.1:38876", m, sizeof m) && strstr(m, "Arize Phoenix is running"));   /* its health check, then OTLP */
    CHECK(!trace_local_check(lf, "http://127.0.0.1:38876", m, sizeof m) && strstr(m, "but not as Langfuse does (HTTP 404"));
    pl_proc_kill(srv);
    pl_proc_finish(srv, 2000);
    remove(log);
}

static void test_plain_lang(void)
{
    CHECK(plain_level_parse("Standard") == PL_STANDARD && plain_level_parse("off") == PL_OFF && plain_level_parse("loud") < 0 && !strcmp(plain_level_name(PL_STRICT), "strict"));
    CHECK(plain_rule_count(PL_OFF) == 0 && plain_rule_count(PL_LIGHT) == 4 && plain_rule_count(PL_STANDARD) == 10 && plain_rule_count(PL_STRICT) == 14);
    CHECK(plain_level_for(PL_INHERIT, PL_LIGHT) == PL_LIGHT && plain_level_for(PL_STRICT, PL_LIGHT) == PL_STRICT && plain_level_for(PL_OFF, PL_STANDARD) == PL_OFF && plain_level_for(PL_INHERIT, 9) == PL_OFF);
    char *r = plain_rules(PL_LIGHT);
    CHECK(strstr(r, "Plain-language mode (light)") && strstr(r, "4. Use one word for one thing") && !strstr(r, "5.") && strstr(r, "Never apply them to code"));
    free(r);
    r = plain_rules(PL_STRICT);
    CHECK(strstr(r, "14. Give numbers") && strstr(r, "10. Use simple, specific words"));
    free(r);
    char *w = plain_wrap(PL_STANDARD, 1, "fix the port");
    CHECK(strstr(w, "(standard)") && strstr(w, "10. ") && !strcmp(w + strlen(w) - 13, "\nfix the port"));
    free(w);
    w = plain_wrap(PL_STANDARD, 0, "and the tests");
    CHECK(!strcmp(w, "(Plain-language mode, standard: keep to its rules in your prose, as before; not in code.)\n\nand the tests"));
    free(w);
    w = plain_wrap(PL_OFF, 1, "as it is");
    CHECK(!strcmp(w, "as it is"));
    free(w);
    w = plain_tighten_prompt(PL_LIGHT, "pls maybe look at the thing w/ the port");
    CHECK(strstr(w, "Keep its meaning exactly") && strstr(w, "Reply with the rewritten request only") && strstr(w, "(light)") && strstr(w, "The request:\npls maybe look at the thing w/ the port"));
    free(w);
    char dir[] = "/tmp/c3plXXXXXX", err[200];
    if (!mkdtemp(dir)) { CHECK(0); return; }
    int l = 9;
    CHECK(plain_project_load(dir, &l, err, sizeof err) == 0 && l == PL_OFF);
    CHECK(plain_project_save(dir, PL_STRICT) && plain_project_load(dir, &l, err, sizeof err) == 1 && l == PL_STRICT);
    char p[300];
    snprintf(p, sizeof p, "%s/.c3code/language.json", dir);
    pl_write_file(p, "{\"plain\":\"loud\"}", 16);
    CHECK(plain_project_load(dir, &l, err, sizeof err) == -1 && strstr(err, "off, light, standard or strict") && l == PL_OFF);
    char cmd[300];
    int code;
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

static int ste_has(const SteReport *r, int rule, const char *what)
{
    for (int i = 0; i < r->nm; i++) if (r->m[i].rule == rule && (!what || strstr(r->m[i].what, what))) return 1;
    return 0;
}

static void test_ste_check(void)
{
    SteReport r;
    /* sentences: code left out, "e.g." and app.js don't end one, a list item is one */
    const char *t1 = "Use a short name, e.g. the file app.js in the root. It works.\n\n```\nthis was changed by a very long line of code that would be far too long as a sentence of prose\n```\n\n"
                     "    indented code was written here\n\n- Open `src/x.c`\n";
    ste_check(t1, PL_STANDARD, NULL, &r);
    CHECK(r.ns == 3 && r.s[0].words == 11 && r.s[0].instruction && !r.s[1].instruction && r.s[2].instruction && r.nm == 0 && r.score == 100 && r.paragraphs == 2);
    ste_report_free(&r);
    /* a hyphen or an apostrophe standing alone isn't a word, and the checker goes past it (it looped for ever on these: v3.21) */
    static const char *const lone[] = { "Do it - then stop.", "after: -", "a- b", "-", "'", "Keep it ' now." };
    for (unsigned i = 0; i < sizeof lone / sizeof lone[0]; i++) { ste_check(lone[i], PL_STANDARD, NULL, &r); CHECK(r.score >= 0 && r.ns <= 1); ste_report_free(&r); }
    ste_check("Do it - then stop.", PL_STANDARD, NULL, &r);
    CHECK(r.ns == 1 && r.s[0].words == 4);
    ste_report_free(&r);
    /* too long, by kind */
    ste_check("Run the build with the flags from the file in the folder at the top of the tree before you open the pull request for review today.", PL_LIGHT, NULL, &r);
    CHECK(ste_has(&r, STE_LENGTH, "27 words (an instruction: at most 20)") && r.score == 0);
    ste_report_free(&r);
    ste_check("The build uses the flags from the file in the folder at the top of the tree before it opens the pull request for review.", PL_LIGHT, NULL, &r);
    CHECK(!ste_has(&r, STE_LENGTH, NULL) && r.s[0].words == 25);
    ste_report_free(&r);
    /* more than one instruction; the passive; and what light doesn't check */
    ste_check("Run the tests and push the branch. Stop; then restart it. The value was changed by the script. It is not used. The cache was written. "
              "The database connection pool timeout is basically short.", PL_LIGHT, NULL, &r);
    CHECK(ste_has(&r, STE_MULTI, "\"push\"") && ste_has(&r, STE_MULTI, "\"restart\"") && ste_has(&r, STE_PASSIVE, "\"was changed\"") && ste_has(&r, STE_PASSIVE, "\"is not used\"")
          && ste_has(&r, STE_PASSIVE, "\"was written\"") && !ste_has(&r, STE_NOUNS, NULL) && !ste_has(&r, STE_VAGUE, NULL) && r.score == 100 * 1 / 6);
    ste_report_free(&r);
    /* standard: noun clusters, vague words and phrases, a long paragraph; not contractions */
    ste_check("The database connection pool timeout is short. Check the various files and so on. It's done. A. B. C. D. E.", PL_STANDARD, NULL, &r);
    CHECK(ste_has(&r, STE_NOUNS, "4 nouns together: \"database connection pool timeout\"") && ste_has(&r, STE_VAGUE, "\"various\"") && ste_has(&r, STE_VAGUE, "\"and so on\"")
          && ste_has(&r, STE_PARAGRAPH, "7th sentence") && !ste_has(&r, STE_CONTRACTION, NULL));
    ste_report_free(&r);
    ste_check("The connection, pool, timeout and setting are short.", PL_STANDARD, NULL, &r);
    CHECK(!ste_has(&r, STE_NOUNS, NULL));   /* (a list, not a cluster) */
    ste_report_free(&r);
    /* strict: contractions */
    ste_check("Don't do it. It's done. We'll see. It isn\xE2\x80\x99t here.", PL_STRICT, NULL, &r);
    CHECK(r.count[STE_CONTRACTION] == 4 && ste_has(&r, STE_CONTRACTION, "\"isn't\""));
    ste_report_free(&r);
    /* a dictionary you provide: its forms; names and numbers left alone */
    SteDict d;
    CHECK(ste_dict_parse(&d, "# approved\nthe\nfile\nopen,v\nuse (v)\n\"test\"\n,\nit\nbe\nis\ncopy\n") == 9);
    CHECK(ste_dict_has(&d, "files") && ste_dict_has(&d, "opened") && ste_dict_has(&d, "testing") && ste_dict_has(&d, "copies") && !ste_dict_has(&d, "utilize"));
    ste_check("Open the files. Utilize the file Makefile 3 times.", PL_STANDARD, &d, &r);
    CHECK(r.count[STE_DICT] == 2 && ste_has(&r, STE_DICT, "\"utilize\"") && ste_has(&r, STE_DICT, "\"times\"") && !ste_has(&r, STE_DICT, "makefile"));
    ste_report_free(&r);
    ste_dict_free(&d);
    /* the report, the worst sentences, and the message that hands them back */
    const char *t2 = "It works. The value was changed by the deploy script that is run every night on the production database connection pool timeout setting value. Run it and push it. Fine.";
    ste_check(t2, PL_STANDARD, NULL, &r);
    int idx[4];
    CHECK(ste_worst(&r, idx, 4) == 2 && idx[0] == 1 && idx[1] == 2 && r.score == 50);
    char *md = ste_report_md(t2, &r, 0);
    CHECK(strstr(md, "**Plain language (standard): 2 of 4 sentences keep to the rules (50/100).**") && strstr(md, "**was changed**") && strstr(md, "1. The value") && strstr(md, "heuristics"));
    free(md);
    char *h = ste_handback(t2, &r, 1);
    CHECK(h && strstr(h, "1 sentence in your last reply breaks its rules") && strstr(h, "1. \"The value was changed") && !strstr(h, "Run it and push it") && strstr(h, "Reply with the rewritten sentences only"));
    free(h);
    cJSON *js = ste_report_json(t2, &r);
    char *jt = cJSON_PrintUnformatted(js);
    CHECK(strstr(jt, "\"score\":50") && strstr(jt, "\"marked\":2") && strstr(jt, "\"rule\":\"passive\""));
    free(jt);
    cJSON_Delete(js);
    ste_report_free(&r);
    ste_check("All good here.", PL_STRICT, NULL, &r);
    CHECK(!ste_handback("All good here.", &r, 3) && r.score == 100);
    md = ste_report_md("All good here.", &r, 0);
    CHECK(strstr(md, "Nothing to look at again."));
    free(md);
    ste_report_free(&r);
    ste_check("", PL_STANDARD, NULL, &r);
    CHECK(r.ns == 0 && r.score == 100);
    ste_report_free(&r);
}

static void test_review_findings(void)
{
    char big[40001];
    memset(big, 'x', 40000); big[40000] = 0;
    char *p = rf_prompt(NULL, "diff --git a/x b/x\n+1\n");
    CHECK(p && strstr(p, "\"findings\"") && strstr(p, "critical, major, minor, trivial") && strstr(p, "(none)") && strstr(p, "+1"));
    free(p);
    p = rf_prompt("Use tabs.", big);
    CHECK(p && strstr(p, "Use tabs.") && strstr(p, "it's longer") && strlen(p) < 30000);
    free(p);

    /* a good reply: only findings, so no text is kept */
    RfReview r;
    CHECK(rf_parse("```json\n{\"findings\": [{\"file\": \"src/a.c\", \"line\": 3, \"end_line\": 5, \"severity\": \"Major\", "
                   "\"category\": \"security\", \"title\": \"Leak\", \"explanation\": \"p isn't freed\", \"replacement\": \"free(p);\", "
                   "\"fix_prompt\": \"Free p\"}, {\"file\": \"b.c\", \"severity\": \"critical\", \"category\": \"data\", \"title\": \"Lost write\"}]}\n```\n", &r) == 2);
    CHECK(!r.text && !r.skipped && r.f[0].line == 3 && r.f[0].end_line == 5 && r.f[0].severity == RF_MAJOR && r.f[0].category == RF_SECURITY && r.f[0].state == RF_OPEN);
    CHECK_STR(r.f[0].replacement, "free(p);");
    CHECK_STR(r.f[0].fix_prompt, "Free p");
    CHECK(r.f[1].line == 0 && r.f[1].end_line == 0 && !r.f[1].replacement);
    CHECK(r.f[1].fix_prompt && strstr(r.f[1].fix_prompt, "b.c") && strstr(r.f[1].fix_prompt, "Lost write"));
    rf_sort(&r);
    CHECK_STR(r.f[0].file, "b.c");

    /* saved and read back */
    r.f[0].state = RF_DISMISSED;
    cJSON *j = rf_to_json(&r);
    char *s = cJSON_PrintUnformatted(j);
    cJSON *k = cJSON_Parse(s);
    RfReview back;
    CHECK(rf_from_json(k, &back) && back.n == 2 && back.f[0].state == RF_DISMISSED && back.f[1].line == 3 && !back.text);
    CHECK_STR(back.f[1].replacement, "free(p);");
    cJSON_Delete(j); cJSON_Delete(k); free(s); rf_free(&back); rf_free(&r);
    CHECK(!rf_from_json(NULL, &back) && back.n == 0);

    /* nothing found */
    CHECK(rf_parse("{\"findings\": []}", &r) == 0 && !r.text);
    rf_free(&r);

    /* narration round it, or an entry that can't be used: read what can be, keep the whole reply */
    const char *mixed = "I read it. {not json} Here:\n{\"findings\":[{\"file\":\"a.c\",\"line\":\"7\",\"title\":\"t\"},"
                        "{\"title\":\"no file\"},{\"file\":\"../etc/passwd\",\"title\":\"outside\"},42]}\nBye.";
    CHECK(rf_parse(mixed, &r) == 1 && r.skipped == 3 && r.f[0].line == 7 && r.f[0].severity == RF_MINOR && r.f[0].category == RF_CORRECTNESS);
    CHECK_STR(r.text, mixed);
    rf_free(&r);

    /* cut off in the middle: the whole findings are kept, and the text */
    const char *cut = "{\"findings\":[{\"file\":\"a.c\",\"title\":\"one } ] \\\" {\"},{\"file\":\"b.c\",\"tit";
    CHECK(rf_parse(cut, &r) == 1);
    CHECK_STR(r.f[0].title, "one } ] \" {");
    CHECK_STR(r.text, cut);
    rf_free(&r);

    /* prose only, nothing, and NULL */
    CHECK(rf_parse("Looks fine to me.", &r) == 0);
    CHECK_STR(r.text, "Looks fine to me.");
    rf_free(&r);
    CHECK(rf_parse("", &r) == 0 && !r.text);
    CHECK(rf_parse(NULL, &r) == 0 && !r.text);
}

static void test_findings_kept(void)
{
    /* the prompt a review is sent, with the shape asked for; the gate says where it goes */
    char *p = rf_prompt_also("Review this.", 0), *g = rf_prompt_also("Review this.", 1);
    CHECK(!strncmp(p, "Review this.\n\n", 14) && strstr(p, "{\"findings\"") && !strstr(p, "after the first line"));
    CHECK(strstr(g, "after the first line") && strstr(g, "{\"findings\""));
    free(p); free(g);
    /* the saved findings' states: one set, the open ones sent */
    RfReview r;
    rf_parse("{\"findings\":[{\"file\":\"a\",\"title\":\"one\"},{\"file\":\"b\",\"title\":\"two\"},{\"file\":\"c\",\"title\":\"three\"}]}", &r);
    cJSON *j = rf_to_json(&r);
    rf_free(&r);
    CHECK(rf_state_of("resolved") == RF_RESOLVED && rf_state_of("nope") == -1 && rf_state_of(NULL) == -1);
    CHECK(rf_json_set_state(j, 1, RF_DISMISSED) && !rf_json_set_state(j, 3, RF_OPEN) && !rf_json_set_state(j, -1, RF_OPEN) && !rf_json_set_state(NULL, 0, RF_OPEN));
    rf_json_sent(j);
    rf_json_sent(NULL);
    CHECK(rf_from_json(j, &r) && r.n == 3 && r.f[0].state == RF_SENT && r.f[1].state == RF_DISMISSED && r.f[2].state == RF_SENT);
    rf_free(&r);
    cJSON_Delete(j);
}

static void test_findings_shown(void)
{
    const char *d = "diff --git a/x b/x\n--- a/x\n+++ b/x\n@@ -1,3 +1,4 @@\n a\n-b\n+B\n+C\n d\n@@ -20 +21,2 @@ f()\n e\n+g\n\\ No newline at end of file\n";
    /* rows count from the first "@@", which is row 0 */
    CHECK(rf_diff_row(d, 1) == 1 && rf_diff_row(d, 2) == 3 && rf_diff_row(d, 3) == 4 && rf_diff_row(d, 4) == 5);
    CHECK(rf_diff_row(d, 21) == 7 && rf_diff_row(d, 22) == 8);
    CHECK(rf_diff_row(d, 10) == -1 && rf_diff_row(d, 0) == -1 && rf_diff_row(NULL, 1) == -1 && rf_diff_row("", 1) == -1);
    CHECK(rf_diff_row("+one\n+two\n+three\n", 3) == 2);   /* a new file: every row is a line of it */

    RfReview r;
    rf_parse("{\"findings\":[{\"file\":\"a.c\",\"line\":2,\"end_line\":4,\"severity\":\"critical\",\"title\":\"Boom\",\"explanation\":\"why\"},"
             "{\"file\":\"b.c\",\"severity\":\"minor\",\"title\":\"Nit\"}]}", &r);
    CHECK(rf_shows(&r.f[0], RF_CRITICAL) && !rf_shows(&r.f[1], RF_MAJOR) && rf_shows(&r.f[1], RF_TRIVIAL));
    r.f[0].state = RF_DISMISSED;
    CHECK(!rf_shows(&r.f[0], RF_TRIVIAL) && rf_shows(&r.f[0], RF_EVERY));
    r.f[0].state = RF_OPEN;
    char *m = rf_markdown(&r);
    CHECK(m && strstr(m, "1. [critical, correctness] a.c, lines 2-4: Boom\n   why\n") && strstr(m, "2. [minor, correctness] b.c: Nit\n"));
    free(m);
    char line[160];
    rf_counts(&r, line, sizeof line);
    CHECK_STR(line, "2 findings (1 critical, 1 minor)");
    rf_free(&r);
    rf_parse("{\"findings\":[]}", &r);
    rf_counts(&r, line, sizeof line);
    CHECK_STR(line, "no findings");
    CHECK(strstr(rf_reply_shape(), "\"findings\"") != NULL);
    rf_free(&r);
}

static void test_review_gate(void)
{
    CHECK(!review_gate_needed("", NULL) && !review_gate_needed(" \n", "") && review_gate_needed("diff --git a b", NULL) && review_gate_needed(NULL, "new.c\n"));
    char *p = review_gate_prompt(NULL, "", "diff --git a/x b/x\n+1\n");
    CHECK(p && strstr(p, "Your first line must be exactly APPROVE or CHANGES") && strstr(p, "AGENTS.md:\n(none)") && strstr(p, "New files:\n(none)") && strstr(p, "The diff:\ndiff --git a/x b/x\n+1"));
    free(p);
    char *big = malloc(25001);
    memset(big, 'x', 25000);
    big[25000] = 0;
    p = review_gate_prompt("Use tabs.", "a.c\n", big);
    CHECK(p && strstr(p, "AGENTS.md:\nUse tabs.") && strstr(p, "New files:\na.c") && strstr(p, "The diff (its first 20,000 characters") && strlen(p) < 25000);
    free(p);
    free(big);
    RgVerdict v;
    review_gate_parse("Let me look at the diff.\nI read it.\n\n**APPROVE**\n", &v);
    CHECK(v.verdict == RG_APPROVE && !v.findings);
    char *s = review_gate_summary(&v);
    CHECK(!strcmp(s, "Review gate: approved; committing"));
    free(s);
    review_gate_free(&v);
    review_gate_parse("Looking.\nCHANGES\n- a.c:3: leaks the buffer\n- b.c:9: debug print left in\n\n", &v);
    CHECK(v.verdict == RG_CHANGES && v.nfindings == 2 && !strcmp(v.findings, "- a.c:3: leaks the buffer\n- b.c:9: debug print left in"));
    s = review_gate_summary(&v);
    CHECK(!strcmp(s, "Review gate: changes requested (2 problems)\n- a.c:3: leaks the buffer\n- b.c:9: debug print left in"));
    free(s);
    s = review_gate_fix_message(&v);
    CHECK(!strcmp(s, "A review of your changes found these problems; please fix them, then tell me what you changed:\n- a.c:3: leaks the buffer\n- b.c:9: debug print left in"));
    free(s);
    review_gate_free(&v);
    review_gate_parse("`CHANGES`: 1. x.c:1: wrong", &v);
    CHECK(v.verdict == RG_CHANGES && v.nfindings == 1 && !strcmp(v.findings, "1. x.c:1: wrong"));
    review_gate_free(&v);
    review_gate_parse("CHANGESET looks fine to me\nAPPROVED", &v);   /* a word that starts with the verdict isn't one; APPROVED is */
    CHECK(v.verdict == RG_APPROVE);
    review_gate_free(&v);
    review_gate_parse("I couldn't read the diff.", &v);
    CHECK(v.verdict == RG_NONE && !strcmp(v.findings, "I couldn't read the diff."));
    s = review_gate_summary(&v);
    CHECK(!strcmp(s, "Review gate: the review didn't give a verdict\nI couldn't read the diff."));
    free(s);
    review_gate_free(&v);
    review_gate_parse(NULL, &v);
    CHECK(v.verdict == RG_NONE && !v.findings);
    s = review_gate_summary(&v);
    CHECK(strstr(s, "(no reply)") != NULL);
    free(s);
    CHECK(review_gate_choice("commit") == RG_COMMIT && review_gate_choice("send") == RG_SEND && review_gate_choice("neither") == RG_NEITHER && review_gate_choice("maybe") == RG_ASK && review_gate_choice(NULL) == RG_ASK);
    CHECK(!strcmp(review_gate_choice_name(RG_SEND), "send") && strstr(review_gate_choice_said(RG_COMMIT), "committing anyway"));
}

static void test_plain_trial(void)
{
    PtSide off = { .level = PL_OFF, .turns = 3, .cost = 0.40, .has_cost = 1, .done = 0, .done_rounds = 2, .files = 2, .add = 30, .del = 4, .risks = 2, .score = 50, .sentences = 10, .marked = 5, .words = 300 };
    PtSide on = { .level = PL_STANDARD, .turns = 2, .cost = 0.42, .has_cost = 1, .done = 1, .done_rounds = 0, .files = 2, .add = 20, .del = 4, .risks = 2, .score = 80, .sentences = 8, .marked = 2, .words = 200 };
    CHECK(plain_trial_cmp(&off, &on, PT_DONE) == 1 && plain_trial_cmp(&off, &on, PT_TURNS) == 1 && plain_trial_cmp(&off, &on, PT_COST) == 0 && plain_trial_cmp(&off, &on, PT_RISKS) == 0
          && plain_trial_cmp(&off, &on, PT_SCORE) == 1 && plain_trial_cmp(&off, &on, PT_WORDS) == 1);
    char *r = plain_trial_report("Fix the port", &off, &on);
    CHECK(strstr(r, "| without the mode | with it (standard) |") && strstr(r, "| the definition of done | not met (hand-backs) | met |") && strstr(r, "| the checker's score | 50/100 (5 of 10 marked) | 80/100 (2 of 8 marked) |")
          && strstr(r, "**With the mode, it did better on this task.** Better with it: the definition of done, turns, the checker's score, the reply's length. About the same: cost, risk flags in the change.")
          && strstr(r, "one run of each") && strstr(r, "| the change | 2 files, +30 -4 | 2 files, +20 -4 |"));
    free(r);
    on.cost = 0.80; on.done = 0; on.done_rounds = 3; on.turns = 3; on.score = 52; on.words = 290; on.risks = 3;
    r = plain_trial_report("x", &off, &on);
    CHECK(strstr(r, "**With the mode, it did worse on this task.** Worse with it: the definition of done, cost, risk flags in the change.") && strstr(r, "About the same: turns, the checker's score, the reply's length."));
    free(r);
    PtSide a = { .level = PL_OFF, .done = -1 }, b = { .level = PL_LIGHT, .done = -1 };
    r = plain_trial_report("y", &a, &b);
    CHECK(strstr(r, "**No clear difference on this task.**") && strstr(r, "| no definition | no definition |") && strstr(r, "| cost | - | - |"));
    free(r);
    cJSON *j = plain_trial_json("y", &off, &on);
    char *t = cJSON_PrintUnformatted(j);
    CHECK(strstr(t, "\"off\":{\"level\":\"off\"") && strstr(t, "\"compared\":{\"the definition of done\":-1") && strstr(t, "\"report\":\"**Does plain language help?"));
    free(t);
    cJSON_Delete(j);
}

static char g_trace_out[16384];
static void tr_sink_trace(void *c, const char *j) { (void)c; snprintf(g_trace_out, sizeof g_trace_out, "%s", j); }
static const cJSON *tr_attr(const cJSON *span, const char *key)   /* an attribute's value object */
{
    const cJSON *a;
    cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(span, "attributes")) {
        const cJSON *k = cJSON_GetObjectItemCaseSensitive(a, "key");
        if (cJSON_IsString(k) && !strcmp(k->valuestring, key)) return cJSON_GetObjectItemCaseSensitive(a, "value");
    }
    return NULL;
}
static const char *tr_s(const cJSON *span, const char *key) { const cJSON *v = tr_attr(span, key); const cJSON *x = v ? cJSON_GetObjectItemCaseSensitive(v, "stringValue") : NULL; return cJSON_IsString(x) ? x->valuestring : NULL; }
static const char *tr_i(const cJSON *span, const char *key) { const cJSON *v = tr_attr(span, key); const cJSON *x = v ? cJSON_GetObjectItemCaseSensitive(v, "intValue") : NULL; return cJSON_IsString(x) ? x->valuestring : NULL; }
static const cJSON *tr_spans(const cJSON *root) { return cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root, "resourceSpans"), 0), "scopeSpans"), 0), "spans"); }

static void test_trace(void)
{
    unsigned char rnd[24];
    for (int i = 0; i < 24; i++) rnd[i] = (unsigned char)(i * 17 + 1);
    TraceTurn *t = calloc(1, sizeof *t);
    CHECK(!strcmp(trace_provider("claude"), "anthropic") && !strcmp(trace_provider("codex"), "openai") && !strcmp(trace_provider("gemini"), "gcp.gemini") && !trace_provider("goose")[0]);
    /* a turn: two tool steps (one failed), tokens, cost; content left out */
    trace_begin(t, 0, "claude", NULL, "claude-sonnet-4-5", "sess-1", "s123", "/w/app", "the secret prompt", 1700000000000ULL, rnd);
    CHECK(strlen(t->trace_id) == 32 && strlen(t->span_id) == 16 && !strcmp(t->provider, "anthropic") && !t->input);
    trace_tool_start(t, "toolu_1", "Bash", "command", "rm -rf secrets", 1700000000100ULL, rnd + 4);
    trace_tool_start(t, NULL, "Edit", "edit", NULL, 1700000000200ULL, rnd + 8);
    trace_tool_end(t, "toolu_1", 1, "boom", 1700000000300ULL);
    trace_text(t, "the secret answer");
    trace_model(t, "claude-sonnet-4-5-20250929");
    trace_usage(t, 1200, 340, 900, -1);
    trace_end(t, 0, NULL, 0.0125, 1700000002000ULL);
    CHECK(t->tool[1].status == 1 && t->tool[1].end_ms == 1700000002000ULL && !strncmp(t->tool[1].call_id, "c3-", 3));   /* still running: ends with the turn */
    char *j = trace_otlp(t, "1.33", "box");
    CHECK(j && !strchr(j, '\n') && !strstr(j, "secret"));   /* one line; no prompt, no output, no arguments */
    cJSON *root = cJSON_Parse(j);
    const cJSON *rs = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root, "resourceSpans"), 0);
    const cJSON *res = cJSON_GetObjectItemCaseSensitive(rs, "resource");
    CHECK(tr_s(res, "service.name") && !strcmp(tr_s(res, "service.name"), "c3code") && !strcmp(tr_s(res, "service.version"), "1.33") && !strcmp(tr_s(res, "host.name"), "box"));
    const cJSON *spans = tr_spans(root), *a = cJSON_GetArrayItem(spans, 0), *b = cJSON_GetArrayItem(spans, 1), *c = cJSON_GetArrayItem(spans, 2);
    CHECK(cJSON_GetArraySize(spans) == 3);
    CHECK(!strcmp(cJSON_GetObjectItemCaseSensitive(a, "name")->valuestring, "invoke_agent claude") && cJSON_GetObjectItemCaseSensitive(a, "kind")->valueint == 1
          && !cJSON_GetObjectItemCaseSensitive(a, "parentSpanId") && !strcmp(cJSON_GetObjectItemCaseSensitive(a, "startTimeUnixNano")->valuestring, "1700000000000000000")
          && !strcmp(cJSON_GetObjectItemCaseSensitive(a, "endTimeUnixNano")->valuestring, "1700000002000000000"));
    CHECK(!strcmp(tr_s(a, "gen_ai.operation.name"), "invoke_agent") && !strcmp(tr_s(a, "gen_ai.provider.name"), "anthropic") && !strcmp(tr_s(a, "gen_ai.agent.name"), "claude")
          && !strcmp(tr_s(a, "gen_ai.request.model"), "claude-sonnet-4-5-20250929") && !strcmp(tr_s(a, "gen_ai.conversation.id"), "sess-1"));
    CHECK(!strcmp(tr_i(a, "gen_ai.usage.input_tokens"), "1200") && !strcmp(tr_i(a, "gen_ai.usage.output_tokens"), "340") && !strcmp(tr_i(a, "gen_ai.usage.cache_read.input_tokens"), "900")
          && !tr_i(a, "c3code.usage.total_tokens") && !strcmp(tr_i(a, "c3code.tool_steps"), "2"));
    const cJSON *cost = tr_attr(a, "c3code.cost.usd");
    CHECK(cost && cJSON_GetObjectItemCaseSensitive(cost, "doubleValue")->valuedouble > 0.0124 && cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(a, "status"), "code")->valueint == 1);
    const cJSON *fr = tr_attr(a, "gen_ai.response.finish_reasons");
    CHECK(fr && !strcmp(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(fr, "arrayValue"), "values"), 0), "stringValue")->valuestring, "stop"));
    CHECK(!strcmp(cJSON_GetObjectItemCaseSensitive(b, "name")->valuestring, "execute_tool Bash") && !strcmp(cJSON_GetObjectItemCaseSensitive(b, "parentSpanId")->valuestring, t->span_id)
          && !strcmp(cJSON_GetObjectItemCaseSensitive(b, "traceId")->valuestring, t->trace_id) && !strcmp(tr_s(b, "gen_ai.tool.call.id"), "toolu_1") && !strcmp(tr_s(b, "gen_ai.operation.name"), "execute_tool")
          && cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(b, "status"), "code")->valueint == 2 && !strcmp(tr_s(b, "error.type"), "tool_error") && !strcmp(tr_s(b, "c3code.tool.kind"), "command"));
    CHECK(!strcmp(tr_s(c, "gen_ai.tool.name"), "Edit") && cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(c, "status"), "code")->valueint == 1 && strcmp(cJSON_GetObjectItemCaseSensitive(b, "spanId")->valuestring, cJSON_GetObjectItemCaseSensitive(c, "spanId")->valuestring));
    cJSON_Delete(root);
    free(j);
    /* with capture: the prompt, the words, the arguments and results, as the conventions' messages; a failed turn */
    trace_begin(t, 1, "codex", NULL, "", "", "", "", "fix the port", 1000, rnd);
    trace_tool_start(t, "it_1", "command", "command", "npm test", 1100, rnd);
    trace_tool_end(t, NULL, 0, "ok 3", 1200);
    trace_text(t, "Fixed.");
    trace_usage(t, -1, -1, -1, 5000);
    trace_end(t, 1, "interrupted", 0, 1500);
    j = trace_otlp(t, "1.33", "box");
    root = cJSON_Parse(j);
    spans = tr_spans(root);
    a = cJSON_GetArrayItem(spans, 0);
    b = cJSON_GetArrayItem(spans, 1);
    CHECK(!strcmp(tr_s(a, "gen_ai.provider.name"), "openai") && !tr_s(a, "gen_ai.request.model") && !tr_s(a, "gen_ai.conversation.id") && !strcmp(tr_i(a, "c3code.usage.total_tokens"), "5000") && !tr_i(a, "gen_ai.usage.input_tokens") && !tr_attr(a, "c3code.cost.usd"));
    CHECK(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(a, "status"), "code")->valueint == 2 && !strcmp(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(a, "status"), "message")->valuestring, "interrupted")
          && !strcmp(tr_s(a, "error.type"), "interrupted"));
    const char *im = tr_s(a, "gen_ai.input.messages"), *om = tr_s(a, "gen_ai.output.messages");
    CHECK(im && strstr(im, "\"role\":\"user\"") && strstr(im, "\"type\":\"text\"") && strstr(im, "fix the port") && om && strstr(om, "\"role\":\"assistant\"") && strstr(om, "Fixed."));
    CHECK(!strcmp(tr_s(b, "gen_ai.tool.call.arguments"), "npm test") && !strcmp(tr_s(b, "gen_ai.tool.call.result"), "ok 3"));
    cJSON_Delete(root);
    free(j);
    trace_free(t);
    /* many steps: kept up to the limit, the rest counted */
    trace_begin(t, 0, "claude", NULL, "m", "", "", "", NULL, 1, rnd);
    for (int i = 0; i < TRACE_TOOLS + 5; i++) trace_tool_start(t, NULL, "Read", "read", NULL, 2, rnd);
    trace_end(t, 0, NULL, 0, 3);
    j = trace_otlp(t, NULL, NULL);
    root = cJSON_Parse(j);
    CHECK(cJSON_GetArraySize(tr_spans(root)) == TRACE_TOOLS + 1 && !strcmp(tr_i(cJSON_GetArrayItem(tr_spans(root), 0), "c3code.tool_steps"), "133"));
    cJSON_Delete(root);
    free(j);
    trace_free(t);
    char df[64];
    trace_day_file(1763769600000ULL, df, sizeof df);   /* 2025-11-22 00:00 UTC */
    CHECK(!strcmp(df, "traces/2025-11-22.jsonl"));
    free(t);

    /* from the engine: Claude's tool steps paired by id, its model and tokens; nothing without turn_trace_on */
    Turn tn;
    TurnSink sk = ts_sink();
    sk.trace = tr_sink_trace;
    g_tw[0] = g_te[0] = 0;
    g_trace_out[0] = 0;
    turn_init(&tn, TK_CLAUDE, "/w", NULL, NULL, NULL, sk);
    turn_opened(&tn);
    turn_send(&tn, "hi");
    turn_line(&tn, "{\"type\":\"result\",\"subtype\":\"success\",\"total_cost_usd\":0.1}");
    CHECK(!g_trace_out[0]);   /* off */
    turn_trace_on(&tn, 1, 0, "claude", "s77", "/w", "1.33", "box");
    turn_send(&tn, "list the files");
    turn_line(&tn, "{\"type\":\"system\",\"subtype\":\"init\",\"session_id\":\"s-1\",\"model\":\"claude-opus-4-1\"}");
    turn_line(&tn, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"toolu_a\",\"name\":\"Bash\",\"input\":{\"command\":\"ls\"}},{\"type\":\"tool_use\",\"id\":\"toolu_b\",\"name\":\"Read\",\"input\":{\"file_path\":\"x\"}}]}}");
    turn_line(&tn, "{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"toolu_b\",\"content\":\"nope\",\"is_error\":true}]}}");
    turn_line(&tn, "{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"toolu_a\",\"content\":\"a b\"}]}}");
    turn_line(&tn, "{\"type\":\"result\",\"subtype\":\"success\",\"total_cost_usd\":0.5,\"usage\":{\"input_tokens\":10,\"output_tokens\":20,\"cache_read_input_tokens\":30}}");
    root = cJSON_Parse(g_trace_out);
    spans = tr_spans(root);
    a = cJSON_GetArrayItem(spans, 0);
    b = cJSON_GetArrayItem(spans, 1);
    c = cJSON_GetArrayItem(spans, 2);
    CHECK(root && cJSON_GetArraySize(spans) == 3 && !strcmp(tr_s(a, "gen_ai.request.model"), "claude-opus-4-1") && !strcmp(tr_s(a, "gen_ai.conversation.id"), "s-1") && !strcmp(tr_s(a, "c3code.thread.id"), "s77")
          && !strcmp(tr_i(a, "gen_ai.usage.output_tokens"), "20") && !strcmp(tr_i(a, "gen_ai.usage.cache_read.input_tokens"), "30") && !strstr(g_trace_out, "list the files"));
    CHECK(!strcmp(tr_s(b, "gen_ai.tool.name"), "Bash") && !strcmp(tr_s(b, "c3code.tool.kind"), "command") && cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(b, "status"), "code")->valueint == 1
          && !strcmp(tr_s(c, "gen_ai.tool.name"), "Read") && cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(c, "status"), "code")->valueint == 2);
    cJSON_Delete(root);
    /* the process ending mid-turn: a failed span */
    g_trace_out[0] = 0;
    turn_send(&tn, "again");
    turn_closed(&tn);
    root = cJSON_Parse(g_trace_out);
    a = cJSON_GetArrayItem(tr_spans(root), 0);
    CHECK(root && !strcmp(tr_s(a, "error.type"), "the agent stopped"));
    cJSON_Delete(root);
    /* only the trace (roadmap 41: the desktop, which ends the turn itself): failed, with how; the turn left as it is; once */
    g_trace_out[0] = 0;
    turn_send(&tn, "and again");
    turn_trace_closed(&tn, "Claude stopped (exit code 1): write failed: ENOSPC");
    root = cJSON_Parse(g_trace_out);
    a = cJSON_GetArrayItem(tr_spans(root), 0);
    cJSON *st = a ? cJSON_GetObjectItemCaseSensitive(a, "status") : NULL;
    CHECK(root && !strcmp(tr_s(a, "error.type"), "Claude stopped (exit code 1): write failed: ENOSPC") && st && cJSON_GetObjectItemCaseSensitive(st, "code")->valueint == 2 && tn.busy);
    cJSON_Delete(root);
    g_trace_out[0] = 0;
    turn_trace_closed(&tn, "again");
    CHECK(!g_trace_out[0]);   /* nothing open: nothing written */
    turn_free(&tn);
    CHECK(!tn.trace);

    /* Codex: its steps by item id, the model it chose, the tokens it said; with capture */
    g_tw[0] = g_te[0] = 0;
    g_trace_out[0] = 0;
    turn_init(&tn, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_trace_on(&tn, 1, 1, "codex", "s78", "/w", "1.33", "box");
    turn_opened(&tn);
    turn_send(&tn, "run the tests");
    turn_line(&tn, "{\"id\":1,\"result\":{\"userAgent\":\"x\"}}");
    turn_line(&tn, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"},\"model\":\"gpt-5-codex\"}}");
    turn_line(&tn, "{\"id\":3,\"result\":{\"turn\":{\"id\":\"turn_1\"}}}");
    turn_line(&tn, "{\"method\":\"item/started\",\"params\":{\"item\":{\"id\":\"it_1\",\"type\":\"commandExecution\",\"command\":[\"npm\",\"test\"]}}}");
    turn_line(&tn, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"id\":\"it_1\",\"type\":\"commandExecution\",\"status\":\"completed\",\"exitCode\":0,\"aggregatedOutput\":\"3 passed\"}}}");
    turn_line(&tn, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"text\":\"All green.\"}}}");
    turn_line(&tn, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"status\":\"completed\"}}}");
    root = cJSON_Parse(g_trace_out);
    spans = tr_spans(root);
    a = cJSON_GetArrayItem(spans, 0);
    b = cJSON_GetArrayItem(spans, 1);
    CHECK(root && !strcmp(cJSON_GetObjectItemCaseSensitive(a, "name")->valuestring, "invoke_agent codex") && !strcmp(tr_s(a, "gen_ai.provider.name"), "openai") && !strcmp(tr_s(a, "gen_ai.conversation.id"), "th_1"));
    CHECK(tr_s(a, "gen_ai.input.messages") && strstr(tr_s(a, "gen_ai.input.messages"), "run the tests") && strstr(tr_s(a, "gen_ai.output.messages"), "All green."));
    CHECK(b && !strcmp(tr_s(b, "gen_ai.tool.name"), "command") && !strcmp(tr_s(b, "gen_ai.tool.call.id"), "it_1") && cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(b, "status"), "code")->valueint == 1);
    if (root && tr_s(a, "gen_ai.request.model")) CHECK(!strcmp(tr_s(a, "gen_ai.request.model"), "gpt-5-codex"));
    cJSON_Delete(root);
    turn_free(&tn);
}

static void test_turn_engine(void)
{
    Turn t;
    /* Codex: the handshake, a message waiting for the session, a tool, an approval and its answer, the turn's end */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, ts_sink());
    turn_opened(&t);
    CHECK(strstr(g_tw, "\"method\":\"initialize\"") != NULL);
    CHECK(turn_send(&t, "fix the port") && t.busy && t.pending && !strstr(g_tw, "fix the port"));   /* not ready: it waits */
    turn_line(&t, "{\"id\":1,\"result\":{\"userAgent\":\"x\"}}");
    CHECK(strstr(g_tw, "initialized") && strstr(g_tw, "thread/start") && strstr(g_tw, "workspace-write"));
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_9\"}}}");
    CHECK(strstr(g_te, "session th_9") && strstr(g_tw, "turn/start") && strstr(g_tw, "fix the port") && !t.pending);   /* sent once ready */
    turn_line(&t, "{\"id\":4,\"result\":{\"turn\":{\"id\":\"turn_1\"}}}");   /* (3 is its skills/list: roadmap 48) */
    CHECK(!strcmp(t.turn_id, "turn_1"));
    turn_line(&t, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"command\":[\"npm\",\"test\"]}}}");
    turn_line(&t, "{\"id\":\"srv-1\",\"method\":\"item/commandExecution/requestApproval\",\"params\":{\"command\":\"rm -rf build\",\"reason\":\"cleans\"}}");
    CHECK(strstr(g_te, "tool ") && strstr(g_te, "approval rm -rf build  \xC2\xB7  cleans") && t.appr.id);
    CHECK(turn_answer(&t, 0) && !t.appr.id && strstr(g_tw, "\"id\":\"srv-1\"") && !turn_answer(&t, 0));   /* answered once */
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"text\":\"Done.\"}}}");
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"status\":\"completed\"}}}");
    CHECK(strstr(g_te, "text Done.") && strstr(g_te, "done 0 -") && !t.busy && !t.turn_id[0]);
    turn_send(&t, "again");
    turn_stop(&t);
    CHECK(strstr(g_tw, "turn/interrupt") != NULL);
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"status\":\"interrupted\"}}}");
    CHECK(strstr(g_te, "done 1 interrupted") != NULL);
    turn_free(&t);

    /* Claude asks c3code (roadmap 36): can_use_tool, answered allow (its input back), always (its rules), deny; withdrawn */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, ts_sink());
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"r-1\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"Bash\",\"input\":{\"command\":\"npm test\",\"description\":\"tests\"},"
                  "\"decision_reason\":\"\x1b[1mCommand\x1b[0m not in\\nallowlist\",\"decision_reason_type\":\"rule\",\"permission_suggestions\":[{\"type\":\"addRules\",\"rules\":[{\"toolName\":\"Bash\",\"ruleContent\":\"npm test\"}],\"behavior\":\"allow\",\"destination\":\"localSettings\"}],\"tool_use_id\":\"tu_1\"}}");
    CHECK(strstr(g_te, "approval command npm test  \xC2\xB7  Command not in allowlist") && t.appr.id && !t.appr.no_always && !strcmp(t.appr.why_kind, "rule"));
    CHECK(turn_answer(&t, 1) && !t.appr.id);
    CHECK(strstr(g_tw, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"r-1\",\"response\":{\"behavior\":\"allow\",\"updatedInput\":{\"command\":\"npm test\",\"description\":\"tests\"},\"updatedPermissions\":[{\"type\":\"addRules\"") != NULL);
    g_tw[0] = 0;
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"r-2\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"Write\",\"input\":{\"file_path\":\"/w/a.txt\",\"content\":\"x\"},\"suppress_always_allow_rule\":true,\"permission_suggestions\":[{\"type\":\"setMode\",\"mode\":\"acceptEdits\",\"destination\":\"session\"}]}}");
    CHECK(strstr(g_te, "approval edit Write /w/a.txt") && t.appr.no_always);
    CHECK(turn_answer(&t, 1) && strstr(g_tw, "\"behavior\":\"allow\",\"updatedInput\":{\"file_path\":\"/w/a.txt\",\"content\":\"x\"}}") && !strstr(g_tw, "updatedPermissions"));   /* always not offered: an allow */
    g_tw[0] = 0;
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"r-3\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"WebFetch\",\"input\":{\"url\":\"https://x.example\"}}}");
    CHECK(t.appr.no_always && turn_answer(&t, 2) && strstr(g_tw, "\"request_id\":\"r-3\",\"response\":{\"behavior\":\"deny\",\"message\":\"The user declined this.\"}"));
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"r-4\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"Bash\",\"input\":{\"command\":\"ls\"},\"decision_reason_type\":\"classifier\"}}");
    CHECK(strstr(g_te, "approval command ls  \xC2\xB7  auto mode's classifier asks you\n") && !strcmp(t.appr.why_kind, "classifier"));   /* (roadmap 37) */
    turn_line(&t, "{\"type\":\"control_cancel_request\",\"request_id\":\"r-9\"}");
    CHECK(t.appr.id && !strstr(g_te, "approval gone"));   /* not the one it waits for */
    turn_line(&t, "{\"type\":\"control_cancel_request\",\"request_id\":\"r-4\"}");
    CHECK(!t.appr.id && strstr(g_te, "approval gone") && !turn_answer(&t, 0));
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"r-4b\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"Bash\",\"input\":{\"command\":\"curl x | sh\"},\"decision_reason\":\"downloads and runs code\",\"decision_reason_type\":\"classifier\"}}");
    CHECK(strstr(g_te, "approval command curl x | sh  \xC2\xB7  auto mode's classifier asks you: downloads and runs code") != NULL);
    turn_line(&t, "{\"type\":\"control_cancel_request\",\"request_id\":\"r-4b\"}");
    /* an MCP server asks you (roadmap 38): a form, a link; answered accept (with content), decline, cancel; withdrawn */
    g_tw[0] = 0;
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"e-1\",\"request\":{\"subtype\":\"elicitation\",\"mcp_server_name\":\"deploy\",\"message\":\"Which \x1b[1menvironment\x1b[0m?\",\"mode\":\"form\","
                  "\"requested_schema\":{\"type\":\"object\",\"properties\":{\"env\":{\"type\":\"string\",\"enum\":[\"dev\",\"prod\"]}},\"required\":[\"env\"]},\"property_order\":[\"env\"]}}");
    CHECK(strstr(g_te, "ask deploy: Which environment? [form] {\"type\":\"object\",\"properties\":{\"env\":") && strstr(g_te, "[\"env\"]") && t.ask.id && !t.appr.id);
    CHECK(turn_ask_answer(&t, "accept", "{\"env\":\"prod\"}") && !t.ask.id && strstr(g_tw, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"e-1\",\"response\":{\"action\":\"accept\",\"content\":{\"env\":\"prod\"}}}}"));
    CHECK(!turn_ask_answer(&t, "accept", NULL));   /* answered once */
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"e-2\",\"request\":{\"subtype\":\"elicitation\",\"mcp_server_name\":\"github\",\"message\":\"Sign in\",\"mode\":\"url\",\"url\":\"https://github.com/login/device\",\"elicitation_id\":\"x\"}}");
    CHECK(strstr(g_te, "ask github: Sign in [link] https://github.com/login/device -") && t.ask.url_mode);
    CHECK(turn_ask_answer(&t, "decline", "{\"x\":1}") && strstr(g_tw, "\"request_id\":\"e-2\",\"response\":{\"action\":\"decline\"}}"));   /* (no content but with accept) */
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"e-3\",\"request\":{\"subtype\":\"elicitation\",\"mcp_server_name\":\"x\",\"message\":\"?\"}}");
    turn_line(&t, "{\"type\":\"control_cancel_request\",\"request_id\":\"e-3\"}");
    CHECK(!t.ask.id && strstr(g_te, "ask gone"));
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"e-4\",\"request\":{\"subtype\":\"elicitation\",\"mcp_server_name\":\"x\",\"message\":\"?\"}}");
    CHECK(turn_ask_answer(&t, "whatever", NULL) && strstr(g_tw, "\"request_id\":\"e-4\",\"response\":{\"action\":\"cancel\"}}"));
    /* Claude's own question (AskUserQuestion, roadmap 39): a question, not an approval; answered with its answers, or a deny that says so */
    g_tw[0] = 0;
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"q-1\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"AskUserQuestion\",\"input\":{\"questions\":[{\"question\":\"Which database?\",\"header\":\"DB\",\"options\":[{\"label\":\"Postgres\",\"description\":\"a server\"},{\"label\":\"SQLite\",\"description\":\"a file\"}],\"multiSelect\":false}]},\"permission_suggestions\":[]}}");
    CHECK(t.ask.id && t.ask.claude && !t.appr.id && !strcmp(t.ask.server, "Claude") && strstr(g_te, "ask Claude: Which database? [form] {") && strstr(g_te, "[\"q1\"]"));
    CHECK(turn_ask_answer(&t, "accept", "{\"q1\":\"SQLite\"}") && !t.ask.id);
    CHECK(strstr(g_tw, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"q-1\",\"response\":{\"behavior\":\"allow\",\"updatedInput\":{\"questions\":[{\"question\":\"Which database?\"") && strstr(g_tw, "\"answers\":{\"Which database?\":\"SQLite\"}}}}}"));
    g_tw[0] = 0;
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"q-2\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"AskUserQuestion\",\"input\":{\"questions\":[{\"question\":\"A?\",\"options\":[{\"label\":\"x\"},{\"label\":\"y\"}]},{\"question\":\"B?\",\"options\":[{\"label\":\"x\"},{\"label\":\"y\"}],\"multiSelect\":true}]}}}");
    CHECK(strstr(g_te, "ask Claude: Claude has 2 questions for you. First: A? [form]") != NULL);
    CHECK(turn_ask_answer(&t, "decline", NULL) && strstr(g_tw, "\"request_id\":\"q-2\",\"response\":{\"behavior\":\"deny\",\"message\":\"The user chose not to answer these questions."));
    g_tw[0] = 0;
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"q-3\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"AskUserQuestion\",\"input\":{\"questions\":[{\"question\":\"A?\",\"options\":[{\"label\":\"x\"},{\"label\":\"y\"}]}]}}}");
    turn_line(&t, "{\"type\":\"control_cancel_request\",\"request_id\":\"q-3\"}");
    CHECK(!t.ask.id && !turn_ask_answer(&t, "cancel", NULL) && !g_tw[0]);   /* withdrawn: gone, nothing sent */
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"q-4\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"AskUserQuestion\",\"input\":{\"questions\":[]}}}");
    CHECK(!t.ask.id && strstr(g_tw, "\"request_id\":\"q-4\",\"response\":{\"behavior\":\"deny\",\"message\":\"There were no questions to answer.\"}"));
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"q-5\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"AskUserQuestion\",\"input\":{\"questions\":[{\"question\":\"A?\",\"options\":[{\"label\":\"x\"},{\"label\":\"y\"}]}]}}}");
    CHECK(turn_ask_answer(&t, "cancel", NULL) && strstr(g_tw, "\"request_id\":\"q-5\",\"response\":{\"behavior\":\"deny\",\"message\":\"The user dismissed the questions without answering.\"}"));
    /* Claude's plan (ExitPlanMode, roadmap 40): an approval that is the plan; approve, approve then its mode, or keep planning in your words */
    g_tw[0] = g_te[0] = 0;
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"p-1\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"ExitPlanMode\",\"input\":{\"plan\":\"# Plan\\n1. Add the table\\n2. Test it\",\"planFilePath\":\"/h/.claude/plans/p.md\"},"
                  "\"permission_suggestions\":[{\"type\":\"setMode\",\"mode\":\"acceptEdits\",\"destination\":\"session\"}]}}");
    CHECK(t.appr.id && t.appr.plan && !strcmp(t.appr.plan_mode, "acceptEdits") && !t.appr.no_always && !strcmp(t.appr.text, "# Plan\n1. Add the table\n2. Test it"));
    CHECK(turn_answer(&t, 1) && strstr(g_tw, "\"request_id\":\"p-1\",\"response\":{\"behavior\":\"allow\",\"updatedInput\":{\"plan\":\"# Plan") && strstr(g_tw, "\"updatedPermissions\":[{\"type\":\"setMode\",\"mode\":\"acceptEdits\""));
    g_tw[0] = 0;
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"p-2\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"ExitPlanMode\",\"input\":{}}}");
    CHECK(t.appr.plan && t.appr.no_always && !t.appr.plan_mode[0] && strstr(t.appr.text, "sent no plan"));
    CHECK(turn_answer_why(&t, 2, "Use SQLite, not Postgres.") && strstr(g_tw, "\"request_id\":\"p-2\",\"response\":{\"behavior\":\"deny\",\"message\":\"Use SQLite, not Postgres.\"}") && !t.appr.id);
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"status\",\"permissionMode\":\"acceptEdits\"}");
    CHECK(strstr(g_te, "mode acceptEdits") != NULL);
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"status\",\"status\":\"compacting\"}");   /* (a status without a mode: nothing) */
    CHECK(!strstr(g_te, "mode (null)"));
    turn_line(&t, "{\"type\":\"control_request\",\"request_id\":\"r-5\",\"request\":{\"subtype\":\"interrupt\"}}");
    CHECK(!t.appr.id);   /* other control requests aren't approvals */
    turn_free(&t);

    /* ACP: the handshake, text in pieces as one message, a permission with the agent's own options, the end */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_ACP, "/w", NULL, NULL, NULL, ts_sink());
    turn_opened(&t);
    turn_send(&t, "hello");
    turn_line(&t, "{\"id\":1,\"result\":{\"agentCapabilities\":{\"loadSession\":true}}}");
    CHECK(strstr(g_tw, "session/new") != NULL);
    turn_line(&t, "{\"id\":2,\"result\":{\"sessionId\":\"ses_1\"}}");
    CHECK(strstr(g_te, "session ses_1") && strstr(g_tw, "session/prompt") && strstr(g_tw, "hello"));
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"Hel\"}}}}");
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"lo.\"}}}}");
    CHECK(!strstr(g_te, "text "));   /* not yet: it comes as one */
    turn_line(&t, "{\"id\":5,\"method\":\"session/request_permission\",\"params\":{\"toolCall\":{\"kind\":\"execute\",\"title\":\"t\",\"rawInput\":{\"command\":\"npm test\"}},"
                  "\"options\":[{\"optionId\":\"a1\",\"kind\":\"allow_once\"},{\"optionId\":\"a2\",\"kind\":\"allow_always\"},{\"optionId\":\"r1\",\"kind\":\"reject_once\"}]}}");
    CHECK(strstr(g_te, "text Hello.") && strstr(g_te, "approval command npm test"));   /* the message, whole, before the question; a command */
    CHECK(turn_answer(&t, 1) && strstr(g_tw, "a2"));   /* "always": the agent's own option */
    char done[120];
    snprintf(done, sizeof done, "{\"id\":%d,\"result\":{\"stopReason\":\"end_turn\"}}", t.ac.rpc_prompt);
    turn_line(&t, done);
    CHECK(strstr(g_te, "done 0 end_turn") && !t.busy);   /* ACP: the agent's own stop reason */
    turn_send(&t, "again");
    turn_closed(&t);   /* the process died mid-turn */
    CHECK(strstr(g_te, "done 1 the agent stopped") && !t.busy && !t.ready);
    turn_free(&t);

    /* the richer events (3d-2a): structured steps, diffs, output, thinking, plans, modes, options, the catalog */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", "th_1", NULL, ts_sink());
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    turn_send(&t, "go");
    turn_line(&t, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"fileChange\",\"id\":\"i2\",\"changes\":[{\"path\":\"a.js\",\"diff\":\"-a\\n+b\"}]}}}");
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"i3\",\"aggregatedOutput\":\"1 failing\",\"exitCode\":1}}}");
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"reasoning\",\"id\":\"r1\",\"summary\":[\"Check the port first.\"]}}}");
    CHECK(strstr(g_te, "step i2 edit 0 diff [-a\n+b]") != NULL);   /* an edit, with its diff */
    CHECK(strstr(g_te, "step i3 command 3 text [1 failing]") != NULL);   /* a command that failed, and its output */
    CHECK(strstr(g_te, "thought Check the port first.") != NULL);
    turn_free(&t);
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_ACP, "/w", NULL, NULL, NULL, ts_sink());
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"sessionId\":\"s9\",\"modes\":{\"currentModeId\":\"ask\"}}}");
    CHECK(strstr(g_te, "catalog ") && strstr(g_te, "currentModeId"));   /* the session's modes and models, whole */
    turn_send(&t, "go");
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"agent_thought_chunk\",\"content\":{\"type\":\"text\",\"text\":\"Look \"}}}}");
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"agent_thought_chunk\",\"content\":{\"type\":\"text\",\"text\":\"first.\"}}}}");
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"plan\",\"entries\":[{\"content\":\"Read\",\"status\":\"completed\"},{\"content\":\"Fix\",\"status\":\"in_progress\"},{\"content\":\"Test\",\"status\":\"pending\"}]}}}");
    CHECK(strstr(g_te, "thought Look first.") && strstr(g_te, "plan [x Read\n> Fix\n  Test]") && strstr(g_te, "thought") < strstr(g_te, "plan"));   /* the thought whole, before the plan */
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"tool_call\",\"toolCallId\":\"t1\",\"title\":\"Edit a.js\",\"kind\":\"edit\",\"content\":[{\"type\":\"diff\",\"path\":\"a.js\",\"newText\":\"b\"}]}}}");
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"tool_call_update\",\"toolCallId\":\"t1\",\"status\":\"completed\"}}}");
    CHECK(strstr(g_te, "step t1 edit 0 text [--- a.js\nb]") && strstr(g_te, "step t1  2 - []"));   /* started with its diff; done */
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"current_mode_update\",\"currentModeId\":\"plan\"}}}");
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"config_option_update\",\"configOptions\":[{\"id\":\"model\"}]}}}");
    CHECK(strstr(g_te, "mode plan") && strstr(g_te, "options [{\"id\":\"model\"}]"));
    turn_free(&t);

    /* 3d-2b (i-iii): how the thread opens, a fork, the model Codex chose, images with a message */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, ts_sink());
    TurnOpts to = { .model = "gpt-5", .approval = "never", .sandbox = "danger-full-access", .daybreak = 1 };
    turn_set_options(&t, &to);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    CHECK(strstr(g_tw, "\"approvalPolicy\":\"never\"") && strstr(g_tw, "\"sandbox\":\"danger-full-access\"") && strstr(g_tw, "\"model\":\"gpt-5\"") && strstr(g_tw, "\"daybreakEnabled\":true"));
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_2\",\"model\":\"gpt-5-codex\"}}}");
    CHECK(strstr(g_te, "model gpt-5-codex") && strstr(g_te, "session th_2"));
    const char *imgs[] = { "C:/shot.png" };
    TurnSendOpts so = { .model = "gpt-5", .effort = "high", .image_paths = imgs, .nimages = 1 };
    CHECK(turn_send_with(&t, "look at this", &so) && strstr(g_tw, "shot.png") && strstr(g_tw, "look at this") && strstr(g_tw, "high"));
    turn_free(&t);
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, ts_sink());
    int rq = turn_request(&t, "model/list", "{\"includeHidden\":true}");   /* (iv) a request of the front end's own, and its answer */
    char ans[160];
    snprintf(ans, sizeof ans, "{\"id\":%d,\"result\":{\"data\":[{\"model\":\"gpt-5\"}]}}", rq);
    turn_line(&t, ans);
    CHECK(rq > 0 && strstr(g_tw, "\"model/list\"") && strstr(g_tw, "includeHidden") && strstr(g_te, "response ") && strstr(g_te, "\"data\""));
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"status\":\"failed\",\"error\":{\"message\":\"quota exceeded\"}},\"usage\":{\"totalTokens\":4321}}}");
    CHECK(strstr(g_te, "error Turn failed: quota exceeded") && strstr(g_te, "usage 4321") && strstr(g_te, "done 1 failed"));   /* (v) why, and what it used */
    CHECK(strstr(g_te, "error Turn failed") < strstr(g_te, "done 1 failed"));   /* the reason before the end */
    turn_free(&t);
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, ts_sink());
    TurnOpts fo = { .fork_from = "th_src" };
    turn_set_options(&t, &fo);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    CHECK(strstr(g_tw, "\"thread/fork\"") && strstr(g_tw, "\"threadId\":\"th_src\"") && !strstr(g_tw, "thread/start"));   /* a fork, not a new thread */
    turn_free(&t);

    /* 3d-2b (vi, vii): recovering where the desktop always has; the thread open, and how */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", "th_old", NULL, ts_sink());
    turn_opened(&t);
    turn_send(&t, "go on");
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    CHECK(strstr(g_tw, "thread/resume") != NULL);
    turn_line(&t, "{\"id\":2,\"error\":{\"message\":\"no such thread\"}}");   /* the resume failed */
    CHECK(strstr(g_te, "notice Couldn't resume the previous Codex thread (no such thread). Starting a new one.") && strstr(g_tw, "thread/start") && !t.session[0]);
    turn_line(&t, "{\"id\":3,\"result\":{\"thread\":{\"id\":\"th_new\"}}}");
    CHECK(strstr(g_te, "opened resumed=0 forked=0") && strstr(g_te, "session th_new") && strstr(g_tw, "go on"));   /* and the message that waited */
    turn_free(&t);
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, ts_sink());
    turn_opened(&t);
    turn_send(&t, "hi");
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"error\":{\"message\":\"not signed in\"}}");   /* the start failed: no thread at all */
    CHECK(strstr(g_te, "error Codex couldn't start a thread: not signed in") && !t.busy && !t.pending);   /* not stuck */
    turn_free(&t);
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", "th_x", NULL, ts_sink());
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_x\"}}}");
    CHECK(strstr(g_te, "opened resumed=1 forked=0") != NULL);   /* resumed */
    int r2 = turn_request(&t, "thread/metadata/update", "{}");
    char er[120];
    snprintf(er, sizeof er, "{\"id\":%d,\"error\":{\"message\":\"nope\"}}", r2);
    turn_line(&t, er);
    CHECK(strstr(g_te, "response ") && strstr(g_te, "nope") && !strstr(g_te, "error nope"));   /* the front end's request: its own error */
    turn_free(&t);

    /* the interrupt taken, and a turn that couldn't start (the desktop's watchdog and its busy state need both) */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, ts_sink());
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_i\"}}}");
    turn_send(&t, "go");
    turn_line(&t, "{\"id\":4,\"error\":{\"message\":\"rate limited\"}}");   /* the turn didn't start (3 is its skills/list: roadmap 48) */
    CHECK(strstr(g_te, "error Codex couldn't start the turn: rate limited") && !t.busy);
    turn_send(&t, "again");
    turn_line(&t, "{\"id\":5,\"result\":{\"turn\":{\"id\":\"tu_2\"}}}");
    turn_stop(&t);
    char ack[80];
    snprintf(ack, sizeof ack, "{\"id\":%d,\"result\":{}}", t.cx.rpc_interrupt);
    turn_line(&t, ack);
    CHECK(strstr(g_te, "interrupt taken") != NULL);
    turn_free(&t);

    /* 3d-2c (i, ii): the agent's requests the engine doesn't own; the front end's own requests, for ACP too */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_ACP, "/w", NULL, NULL, NULL, ts_sink());
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"sessionId\":\"s1\"}}");
    g_ts_take = 0;
    turn_line(&t, "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"x/unknown\",\"params\":{}}");
    CHECK(strstr(g_te, "request 7 x/unknown") && strstr(g_tw, "\"id\":7,\"error\"") && strstr(g_tw, "Method not supported by c3code"));   /* never left waiting */
    g_tw[0] = 0;
    g_ts_take = 1;
    turn_line(&t, "{\"jsonrpc\":\"2.0\",\"id\":\"q-1\",\"method\":\"cursor/ask_question\",\"params\":{\"question\":\"Which?\"}}");
    CHECK(strstr(g_te, "request \"q-1\" cursor/ask_question") && !g_tw[0]);   /* the front end's: nothing sent yet */
    CHECK(turn_respond(&t, "\"q-1\"", "{\"outcome\":{\"outcome\":\"selected\",\"optionId\":\"a\"}}") && strstr(g_tw, "\"id\":\"q-1\",\"result\"") && strstr(g_tw, "\"optionId\":\"a\""));
    int am = turn_request(&t, "session/set_mode", "{\"sessionId\":\"s1\",\"modeId\":\"plan\"}");
    char amr[80];
    snprintf(amr, sizeof amr, "{\"id\":%d,\"result\":{}}", am);
    turn_line(&t, amr);
    CHECK(am > 0 && strstr(g_tw, "session/set_mode") && strstr(g_te, "response ") != NULL);
    g_ts_take = 0;
    turn_free(&t);

    /* 3d-2c (iii-vii): recovery, the session open, history replayed once, images, the stop reason and the error */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_ACP, "/w", NULL, "ses_old", NULL, ts_sink());
    TurnOpts no = { .name = "Grok" };
    turn_set_options(&t, &no);
    turn_opened(&t);
    turn_send(&t, "continue");
    turn_line(&t, "{\"id\":1,\"result\":{\"agentCapabilities\":{\"loadSession\":true}}}");
    CHECK(strstr(g_tw, "session/load") && t.loading);   /* reopening: its history comes first */
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"old reply\"}}}}");
    turn_line(&t, "{\"id\":2,\"error\":{\"message\":\"gone\"}}");   /* couldn't reopen */
    CHECK(strstr(g_te, "notice Couldn't reopen the previous session (gone). Starting a new one.") && strstr(g_tw, "session/new") && !t.loading && !strstr(g_te, "old reply"));
    turn_line(&t, "{\"id\":3,\"result\":{\"sessionId\":\"ses_new\"}}");
    CHECK(strstr(g_te, "opened resumed=0 forked=0") && strstr(g_tw, "continue"));   /* open; what waited, sent */
    char pe[120];
    snprintf(pe, sizeof pe, "{\"id\":%d,\"error\":{\"message\":\"overloaded\"}}", t.ac.rpc_prompt);
    turn_line(&t, pe);
    CHECK(strstr(g_te, "done 1 error") && !strcmp(t.last_error, "overloaded") && !t.busy);   /* the turn's error, for the front end to word */
    AcImage im = { "image/png", "iVBOR" };
    TurnSendOpts io = { .acp_images = &im, .nacp_images = 1 };
    CHECK(turn_send_with(&t, "this one", &io) && strstr(g_tw, "iVBOR") && strstr(g_tw, "image/png") && !t.last_error[0]);
    snprintf(pe, sizeof pe, "{\"id\":%d,\"result\":{\"stopReason\":\"max_tokens\"}}", t.ac.rpc_prompt);
    turn_line(&t, pe);
    CHECK(strstr(g_te, "done 1 max_tokens") != NULL);
    turn_free(&t);
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_ACP, "/w", NULL, NULL, "cursor_login", ts_sink());
    turn_set_options(&t, &no);
    turn_opened(&t);
    turn_send(&t, "hi");
    turn_line(&t, "{\"id\":1,\"result\":{\"authMethods\":[{\"id\":\"cursor_login\"}]}}");
    turn_line(&t, "{\"id\":2,\"error\":{\"message\":\"not logged in\"}}");   /* the sign-in failed */
    CHECK(strstr(g_te, "error Grok couldn't sign in: not logged in") && !t.busy && !t.pending);
    turn_free(&t);
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_ACP, "/w", NULL, "ses_k", NULL, ts_sink());
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{\"agentCapabilities\":{\"loadSession\":true}}}");
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"history\"}}}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"sessionId\":\"ses_k\"}}");
    turn_send(&t, "next");
    turn_line(&t, "{\"method\":\"session/update\",\"params\":{\"update\":{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"new reply\"}}}}");
    snprintf(pe, sizeof pe, "{\"id\":%d,\"result\":{\"stopReason\":\"end_turn\"}}", t.ac.rpc_prompt);
    turn_line(&t, pe);
    CHECK(strstr(g_te, "opened resumed=1") && strstr(g_te, "text new reply") && !strstr(g_te, "history"));   /* reopened: its history not again */
    turn_free(&t);

    /* 3d-2c (viii-xii): the project's MCP servers, an agent that can't reopen, the command flag, images */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_ACP, "/w", NULL, "ses_x", NULL, ts_sink());
    TurnOpts mo = { .name = "Gemini", .mcp_json = "{\"mcpServers\":{\"docs\":{\"command\":\"docs-mcp\",\"args\":[\"--stdio\"]}}}" };
    turn_set_options(&t, &mo);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{\"agentCapabilities\":{\"promptCapabilities\":{\"image\":true}}}}");
    CHECK(t.can_images && strstr(g_te, "notice This agent can't reopen earlier sessions, so this continues in a new one.") && strstr(g_tw, "session/new"));
    CHECK(strstr(g_tw, "docs-mcp") && strstr(g_tw, "--stdio"));   /* the project's MCP servers, in the session */
    turn_line(&t, "{\"id\":2,\"result\":{\"sessionId\":\"s2\"}}");
    turn_line(&t, "{\"id\":9,\"method\":\"session/request_permission\",\"params\":{\"toolCall\":{\"kind\":\"execute\",\"title\":\"t\",\"rawInput\":{\"command\":\"npm test\"}},"
                  "\"options\":[{\"optionId\":\"aa\",\"kind\":\"allow_always\"},{\"optionId\":\"rr\",\"kind\":\"reject_once\"}]}}");
    CHECK(strstr(g_te, "approval command npm test") && turn_answer(&t, 0) && strstr(g_tw, "\"optionId\":\"aa\""));   /* a command; no "allow once": "always" */
    turn_free(&t);

    /* 3d-3b (i): Claude's images, in its own format */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CLAUDE, "/w", NULL, "s-9", NULL, ts_sink());
    turn_opened(&t);
    CsImage ci = { "image/png", "iVBORc" };
    TurnSendOpts co = { .claude_images = &ci, .nclaude_images = 1 };
    CHECK(turn_send_with(&t, "what's this?", &co) && strstr(g_tw, "iVBORc") && strstr(g_tw, "image/png") && strstr(g_tw, "what's this?") && t.busy);
    turn_free(&t);

    /* Claude: ready from the start, its session from the init, the cost at the end, and stopping */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CLAUDE, "/w", NULL, NULL, NULL, ts_sink());
    turn_opened(&t);
    CHECK(t.ready && strstr(g_tw, "\"subtype\":\"initialize\"") && !strstr(g_tw, "\"type\":\"user\""));   /* ready at once; the Agent SDK's handshake, for its commands (roadmap 48) */
    CHECK(turn_send(&t, "hi") && strstr(g_tw, "\"type\":\"user\"") && strstr(g_tw, "hi"));
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"init\",\"session_id\":\"s-1\"}");
    turn_line(&t, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Hello there.\"}]}}");
    turn_stop(&t);
    CHECK(strstr(g_tw, "c3s-int-1") != NULL && !strcmp(t.interrupt_id, "c3s-int-1"));   /* the id, kept: its answer names it */
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"total_cost_usd\":0.25,\"duration_ms\":1500}");
    CHECK(strstr(g_te, "session s-1") && strstr(g_te, "text Hello there.") && strstr(g_te, "done 0 - 0.25") && !t.busy);
    turn_free(&t);
}

static void ts_switched(void *c, int what, int ok, const char *w) { (void)c; char m[800]; snprintf(m, sizeof m, "switched %d %d %s", what, ok, w); tw_add(g_te, m); }

static void test_plan_usage(void)   /* roadmap 58: how much of the plan is used, as Claude Code's get_usage and Codex's account/rateLimits/read say */
{
    char w[1700], r[60];
    long long now = pu_iso_time("2026-11-28T12:00:00Z");
    CHECK(now == 1795867200LL && pu_iso_time("2026-11-28T14:00:00+02:00") == now && pu_iso_time("nope") == 0);
    pu_resets(now + 7800, now, r, sizeof r); CHECK(!strcmp(r, "in 2 h 10 min"));
    pu_resets(now + 3600, now, r, sizeof r); CHECK(!strcmp(r, "in 1 h"));
    pu_resets(now + 600, now, r, sizeof r); CHECK(!strcmp(r, "in 10 min"));
    pu_resets(now + 3 * 86400, now, r, sizeof r); CHECK(!strcmp(r, "in 3 days"));
    pu_resets(now, now, r, sizeof r); CHECK(!strcmp(r, "now"));
    CHECK(pu_claude_words("{\"session\":{},\"subscription_type\":\"max\",\"rate_limits_available\":true,\"rate_limits\":{\"five_hour\":{\"utilization\":42,\"resets_at\":\"2026-11-28T14:10:00Z\"},"
                          "\"seven_day\":{\"utilization\":18.4,\"resets_at\":\"2026-12-01T12:00:00Z\"},\"seven_day_opus\":null,\"model_scoped\":[{\"display_name\":\"Fable\",\"utilization\":30,\"resets_at\":\"2026-12-01T12:00:00Z\"}],"
                          "\"extra_usage\":{\"is_enabled\":true,\"monthly_limit\":50,\"used_credits\":6,\"utilization\":12}}}", now, w, sizeof w));
    CHECK(!strcmp(w, "Claude Code, on the Max plan:\n- The 5-hour window: 42% used, resets in 2 h 10 min.\n- The week: 18% used, resets in 3 days.\n- Fable, the week: 30% used, resets in 3 days.\n- Extra usage: on, 12% of its monthly limit used."));
    CHECK(pu_claude_words("{\"subscription_type\":null,\"rate_limits_available\":false,\"rate_limits\":null}", now, w, sizeof w) && strstr(w, "no plan limits apply here (an API key, or a cloud provider)"));
    CHECK(!pu_claude_words("{\"x\":1}", now, w, sizeof w));
    CHECK(pu_codex_words("{\"rateLimits\":{\"limitId\":\"codex\",\"planType\":\"plus\",\"primary\":{\"usedPercent\":12,\"windowDurationMins\":300,\"resetsAt\":1795871100},\"secondary\":{\"usedPercent\":40,\"windowDurationMins\":10080,\"resetsAt\":1796212800},"
                         "\"credits\":{\"hasCredits\":true,\"unlimited\":false,\"balance\":\"$4.20\"}},\"rateLimitsByLimitId\":{\"codex_other\":{\"limitId\":\"codex_other\",\"limitName\":\"GPT-5.5 Spark\",\"primary\":{\"usedPercent\":5,\"windowDurationMins\":300,\"resetsAt\":null}}}}", now, w, sizeof w));
    CHECK(!strcmp(w, "Codex, on the Plus plan:\n- The 5-hour window: 12% used, resets in 1 h 5 min.\n- The week: 40% used, resets in 4 days.\n- GPT-5.5 Spark, the 5-hour window: 5% used.\n- Credits: $4.20 left."));
    CHECK(pu_codex_words("{\"primary\":{\"usedPercent\":3,\"windowDurationMins\":300},\"planType\":\"unknown\"}", now, w, sizeof w) && !strcmp(w, "Codex:\n- The 5-hour window: 3% used."));   /* (a snapshot itself) */
    PlanAsk p;
    pu_start(&p, 0, "1.98", now);
    CHECK(strstr(p.out, "\"subtype\":\"initialize\"") && strstr(p.out, "\"subtype\":\"get_usage\",\"skip_behaviors\":true"));
    CHECK(pu_line(&p, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-usage-init\",\"response\":{}}}") == PU_NONE);
    CHECK(pu_line(&p, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-usage\",\"response\":{\"subscription_type\":null,\"rate_limits_available\":false,\"rate_limits\":null}}}") == PU_DONE && strstr(p.words, "no plan limits"));
    pu_start(&p, 1, "1.98", now);
    CHECK(strstr(p.out, "\"method\":\"initialize\""));
    CHECK(pu_line(&p, "{\"id\":1,\"result\":{\"userAgent\":\"x\"}}") == PU_NONE && strstr(p.out, "\"initialized\"") && strstr(p.out, "\"id\":2,\"method\":\"account/rateLimits/read\""));
    CHECK(pu_line(&p, "{\"id\":2,\"error\":{\"code\":-32600,\"message\":\"not signed in\"}}") == PU_FAILED && !strcmp(p.words, "Codex couldn't say how much of your plan is used (not signed in)."));
}

static char g_ctxj[3000]; static int g_ctxok = -1;
static void ts_ctx(void *c, int ok, const char *j) { (void)c; g_ctxok = ok; snprintf(g_ctxj, sizeof g_ctxj, "%s", j); }
static char g_fill[96];
static void ts_fill(void *c, double u, double w, double ca) { (void)c; snprintf(g_fill, sizeof g_fill, "%.0f %.0f %.0f", u, w, ca); }
static void test_context_claude(void)   /* roadmap 59: Claude Code's own account of its context, as 2.1.332 answers get_context_usage */
{
    char *l = cs_context_usage();
    CHECK(l && !strcmp(l, "{\"type\":\"control_request\",\"request_id\":\"c3-context\",\"request\":{\"subtype\":\"get_context_usage\",\"detail\":\"summary\"}}"));
    free(l);
    const char *ans = "{\"categories\":[{\"id\":\"system_prompt\",\"name\":\"System prompt\",\"tokens\":3961,\"kind\":\"used\"},{\"id\":\"messages\",\"name\":\"Messages\",\"tokens\":812000,\"kind\":\"used\"},"
                      "{\"id\":\"mcp_tools_deferred\",\"name\":\"MCP tools (deferred)\",\"tokens\":9410,\"isDeferred\":true,\"kind\":\"deferred\"},{\"id\":\"autocompact_buffer\",\"name\":\"Autocompact buffer\",\"tokens\":33000,\"kind\":\"buffer\"},"
                      "{\"id\":\"free_space\",\"name\":\"Free space\",\"tokens\":150000,\"kind\":\"free\"}],\"totalTokens\":815961,\"maxTokens\":1000000,\"percentage\":82,\"model\":\"claude-opus-5-5\","
                      "\"memoryFiles\":[{\"path\":\"/w/CLAUDE.md\",\"type\":\"Project\",\"tokens\":412}],\"mcpTools\":[{\"name\":\"a\",\"serverName\":\"github\",\"tokens\":5200},{\"name\":\"b\",\"serverName\":\"github\",\"tokens\":4210},{\"name\":\"c\",\"serverName\":\"db\",\"tokens\":90}]}";
    char *md = context_claude_markdown(ans);
    CHECK(md && strstr(md, "**Claude Code's own count: 816k of 1M tokens in use** (82%), on claude-opus-5-5."));
    CHECK(md && strstr(md, "### What's in it\n\n- System prompt: 4.0k tokens\n- Messages: 812k tokens\n"));
    CHECK(md && strstr(md, "### Loaded only when it's used\n\n- MCP tools (deferred): 9.4k tokens\n") && strstr(md, "### Kept free\n\n- Autocompact buffer: 33k tokens (room for compacting)\n") && strstr(md, "### Room left\n\n- Free space: 150k tokens\n"));
    CHECK(md && strstr(md, "### Memory files\n\n- `/w/CLAUDE.md`: 412 tokens\n") && strstr(md, "### MCP tools, by server\n\n- github: 9.4k tokens\n- db: 90 tokens\n") && strstr(md, "over 70% full"));
    free(md);
    CHECK(context_claude_markdown("{\"nope\":1}") == NULL && context_claude_markdown(NULL) == NULL);
    Turn t;
    TurnSink sk = ts_sink();
    sk.context = ts_ctx;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&t);
    g_tw[0] = 0;
    CHECK(turn_context(&t) && strstr(g_tw, "\"get_context_usage\""));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-context\",\"response\":{\"categories\":[],\"totalTokens\":1,\"maxTokens\":2}}}");
    CHECK(g_ctxok == 1 && strstr(g_ctxj, "\"totalTokens\":1"));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-context\",\"error\":\"not now\"}}");
    CHECK(g_ctxok == 0 && !strcmp(g_ctxj, "not now"));
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    CHECK(!turn_context(&t));   /* (c3code's estimate, for Codex) */
    turn_free(&t);
    {   /* how full, by its own measure (roadmap 85): as 2.1.334 answers, with an auto-compact window of 400K, with none, with it off */
        double u = -9, w = -9, ca = -9;
        CHECK(context_fill("{\"totalTokens\":30446,\"maxTokens\":400000,\"autoCompactThreshold\":367000,\"isAutoCompactEnabled\":true}", &u, &w, &ca) && u == 30446 && w == 400000 && ca == 367000);
        CHECK(context_fill("{\"totalTokens\":5,\"maxTokens\":1000000,\"isAutoCompactEnabled\":false}", &u, &w, &ca) && w == 1000000 && ca == -1);
        CHECK(context_fill("{\"totalTokens\":5,\"maxTokens\":1000000}", &u, &w, &ca) && ca == 0);
        CHECK(!context_fill("{\"totalTokens\":5}", &u, &w, &ca) && !context_fill(NULL, &u, &w, &ca) && !context_fill("{\"maxTokens\":0}", &u, &w, &ca));
        char cw[96];
        context_fill_words(168000, 400000, 367000, cw, sizeof cw);
        CHECK(!strcmp(cw, "Context 42% \xC2\xB7 compacts at 92%"));
        context_fill_words(168000, 400000, -1, cw, sizeof cw);
        CHECK(!strcmp(cw, "Context 42% \xC2\xB7 won't compact"));
        context_fill_words(168000, 400000, 0, cw, sizeof cw);
        CHECK(!strcmp(cw, "Context 42%"));
        context_fill_words(1, 0, 0, cw, sizeof cw);
        CHECK(!cw[0]);
        /* 37% of the model's 1M window is past where it compacts with a 400K one: by its own measure, near it */
        CHECK(context_getting_full(330000, 400000, 367000) == 2 && context_getting_full(320000, 400000, 367000) == 0);
        CHECK(context_getting_full(330000, 400000, -1) == 1 && context_getting_full(310000, 400000, -1) == 0);
        CHECK(context_getting_full(800000, 1000000, 0) == 1 && context_getting_full(0, 1000000, -1) == 0 && context_getting_full(5, 0, 0) == 0);
        /* the engine: asked after each Claude Code turn, the numbers said, nothing else */
        Turn ft;
        TurnSink fs = ts_sink();
        fs.fill = ts_fill;
        turn_init(&ft, TK_CLAUDE, "/w", "default", NULL, NULL, fs);
        turn_send(&ft, "hi");
        g_tw[0] = g_te[0] = g_fill[0] = 0;
        turn_line(&ft, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\",\"total_cost_usd\":0}");
        CHECK(strstr(g_tw, "\"request_id\":\"c3-fill\"") && strstr(g_tw, "\"get_context_usage\""));
        turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-fill\",\"response\":{\"totalTokens\":30446,\"maxTokens\":400000,\"autoCompactThreshold\":367000,\"isAutoCompactEnabled\":true}}}");
        CHECK(!strcmp(g_fill, "30446 400000 367000"));
        g_fill[0] = 0;
        turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-fill\",\"error\":\"not now\"}}");
        CHECK(!g_fill[0] && !strstr(g_te, "not now"));
        g_tw[0] = 0;   /* auto-compact off, in the running session (roadmap 86): then how full, again */
        CHECK(turn_set_autocompact(&ft, 0) && strstr(g_tw, "\"apply_flag_settings\"") && strstr(g_tw, "\"autoCompactEnabled\":false") && strstr(g_tw, "\"request_id\":\"c3-fill\""));
        turn_free(&ft);
        turn_init(&ft, TK_CLAUDE, "/w", "default", NULL, NULL, ts_sink());   /* a front end that doesn't ask: not asked */
        turn_send(&ft, "hi");
        g_tw[0] = 0;
        turn_line(&ft, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\",\"total_cost_usd\":0}");
        CHECK(!strstr(g_tw, "c3-fill"));
        turn_free(&ft);
    }
}

static char g_side[800];
static void ts_side(void *c, int ok, const char *text) { (void)c; snprintf(g_side, sizeof g_side, "%d %s", ok, text); }
static void test_side_question(void)   /* roadmap 87: a question on the side, as Claude Code 2.1.334 answers side_question */
{
    {   /* the next one's history (roadmap 87b, shared by the desktop and c3code-server): this one added, the oldest dropped past the most */
        char *h = cs_side_history_add(NULL, "a?", "A.", 2), *h2 = cs_side_history_add(h, "b?", "B.", 2), *h3 = cs_side_history_add(h2, "c?", "C.", 2), *hb = cs_side_history_add("not json", "x?", "X.", 10);
        CHECK(h && !strcmp(h, "[{\"question\":\"a?\",\"response\":\"A.\"}]"));
        CHECK(h3 && !strcmp(h3, "[{\"question\":\"b?\",\"response\":\"B.\"},{\"question\":\"c?\",\"response\":\"C.\"}]"));
        CHECK(hb && !strcmp(hb, "[{\"question\":\"x?\",\"response\":\"X.\"}]"));
        free(h); free(h2); free(h3); free(hb);
    }
    char *r = cs_side_question("what \"word\"?", "[{\"question\":\"sky?\",\"response\":\"Blue.\"}]");
    cJSON *j = cJSON_Parse(r), *q = cJSON_GetObjectItemCaseSensitive(j, "request");
    CHECK(r && !strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "request_id")), "c3-side") && !strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "subtype")), "side_question"));
    CHECK(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "question")), "what \"word\"?") && cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(q, "history")) == 1);
    cJSON_Delete(j); free(r);
    r = cs_side_question("q", "not json");   /* no earlier ones: an empty history, as its own /btw sends */
    CHECK(r && strstr(r, "\"history\":[]"));
    free(r);
    char *a = NULL;
    CHECK(cs_side_answer("{\"response\":\"2 + 2 = 4.\",\"synthetic\":false}", &a) && !strcmp(a, "2 + 2 = 4."));
    free(a);
    CHECK(!cs_side_answer("{\"response\":null,\"synthetic\":false}", &a) && !a && !cs_side_answer(NULL, &a));
    Turn ft;
    TurnSink fs = ts_sink();
    fs.side = ts_side;
    turn_init(&ft, TK_CLAUDE, "/w", "default", NULL, NULL, fs);
    turn_send(&ft, "write a story");
    g_tw[0] = g_te[0] = g_side[0] = 0;
    CHECK(turn_side_question(&ft, "what word?", NULL) && strstr(g_tw, "\"side_question\"") && strstr(g_tw, "\"what word?\""));
    CHECK(!turn_side_question(&ft, "", NULL));
    turn_line(&ft, "{\"type\":\"system\",\"subtype\":\"control_request_progress\",\"request_id\":\"c3-side\",\"status\":\"started\"}");
    CHECK(!g_side[0] && !g_te[0]);   /* (started: nothing to say yet) */
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-side\",\"response\":{\"response\":\"The word is pelican.\",\"synthetic\":false}}}");
    CHECK(!strcmp(g_side, "1 The word is pelican.") && !g_te[0]);
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-side\",\"response\":{\"response\":null,\"synthetic\":false}}}");
    CHECK(!strcmp(g_side, "0 Claude Code gave no answer."));
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-side\",\"error\":\"side_question: question must be a string\"}}");
    CHECK(!strcmp(g_side, "0 side_question: question must be a string"));
    turn_free(&ft);
    turn_init(&ft, TK_CODEX, "/w", "default", NULL, NULL, fs);   /* Codex's is a fork, asked once its thread is open (roadmap 94: test_codex_side) */
    g_tw[0] = 0;
    CHECK(turn_side_question(&ft, "what word?", NULL) && ft.cx.side.pending && !strstr(g_tw, "side_question"));
    turn_free(&ft);
}

static char g_tout[2000];
static void ts_tout(void *c, const char *task, int ok, const char *text, long long total, int trunc) { (void)c; snprintf(g_tout, sizeof g_tout, "%s %d %lld %d %s", task, ok, total, trunc, text); }
static void test_task_output(void)   /* roadmap 60: a background task's output, as Claude Code 2.1.332 answers get_task_output */
{
    char *l = cs_task_output("bg1");
    CHECK(l && !strcmp(l, "{\"type\":\"control_request\",\"request_id\":\"c3-out-bg1\",\"request\":{\"subtype\":\"get_task_output\",\"task_id\":\"bg1\"}}"));
    free(l);
    Turn t;
    TurnSink sk = ts_sink();
    sk.task_output = ts_tout;
    g_tw[0] = 0;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&t);
    g_tw[0] = 0;
    CHECK(turn_task_output(&t, "bg1") && strstr(g_tw, "\"subtype\":\"get_task_output\",\"task_id\":\"bg1\""));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-out-bg1\",\"response\":{\"output\":\"PASS a\\nPASS b\\n\",\"total_bytes\":20000,\"truncated\":true}}}");
    CHECK(!strcmp(g_tout, "bg1 1 20000 1 PASS a\nPASS b\n"));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-out-zz\",\"error\":\"get_task_output: no shell or Monitor task with that task_id in this session\"}}");
    CHECK(!strcmp(g_tout, "zz 0 0 0 get_task_output: no shell or Monitor task with that task_id in this session"));
    CHECK(!turn_task_output(&t, ""));
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    CHECK(!turn_task_output(&t, "bg1"));   /* (Claude Code's) */
    turn_free(&t);
}

static void test_mode_in_place(void)   /* roadmap 57: the mode switched in a running session, as Claude Code 2.1.332 and Codex 0.164-0.172 take it */
{
    char *l = cs_set_mode("acceptEdits");
    CHECK(l && !strcmp(l, "{\"type\":\"control_request\",\"request_id\":\"c3-set-mode\",\"request\":{\"subtype\":\"set_permission_mode\",\"mode\":\"acceptEdits\"}}"));
    free(l);
    Turn t;
    TurnSink sk = ts_sink();
    sk.switched = ts_switched;
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_session_mode(&t, "default");
    turn_opened(&t);
    g_tw[0] = 0;
    CHECK(turn_set_mode(&t, "default", NULL, NULL, "default") && !g_tw[0]);   /* nothing changed: nothing sent */
    CHECK(turn_set_mode(&t, "acceptEdits", NULL, NULL, "accept edits") && strstr(g_tw, "\"set_permission_mode\",\"mode\":\"acceptEdits\""));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-set-mode\",\"response\":{\"mode\":\"acceptEdits\"}}}");
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"status\",\"status\":null,\"permissionMode\":\"acceptEdits\",\"uuid\":\"u\",\"session_id\":\"s1\"}");
    CHECK(strstr(g_te, "switched 3 1 Claude Code is in accept edits mode now, in place: the session goes on, with no restart.") && !strcmp(t.live_mode, "acceptEdits"));
    g_te[0] = 0;
    turn_set_mode(&t, "bogus", NULL, NULL, "bogus");
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-set-mode\",\"error\":\"Cannot set permission mode: must be one of acceptEdits, auto, bypassPermissions, default, dontAsk, plan\",\"error_code\":\"invalid_mode\"}}");
    CHECK(strstr(g_te, "switched 3 0 Claude Code didn't switch to bogus mode (Cannot set permission mode: must be one of") && strstr(g_te, "It stays in the mode it had.") && !strcmp(t.live_mode, "acceptEdits"));
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"status\",\"status\":null,\"permissionMode\":\"plan\",\"uuid\":\"u\",\"session_id\":\"s1\"}");
    CHECK(!strcmp(t.live_mode, "plan"));   /* (a mode it switched to itself) */
    turn_send(&t, "go");   /* during a turn: sent when it ends */
    g_tw[0] = 0;
    CHECK(turn_set_mode(&t, "auto", NULL, NULL, "auto") && !strstr(g_tw, "set_permission_mode"));
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\",\"session_id\":\"s1\"}");
    CHECK(strstr(g_tw, "\"set_permission_mode\",\"mode\":\"auto\"") != NULL);
    turn_free(&t);
    /* Codex: on its next turn/start */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    TurnOpts o = { .approval = "on-request", .sandbox = "workspace-write", .name = "Codex" };
    turn_set_options(&t, &o);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    g_te[0] = 0;
    CHECK(turn_set_mode(&t, "auto", "on-request", "workspace-write", "auto") && !g_te[0]);   /* as it is */
    CHECK(turn_set_mode(&t, "read-only", "on-request", "read-only", "read-only") && strstr(g_te, "switched 3 1 Codex works in read-only mode from your next message, in place"));
    g_tw[0] = 0;
    turn_send(&t, "look");
    CHECK(strstr(g_tw, "\"method\":\"turn/start\"") && strstr(g_tw, "\"approvalPolicy\":\"on-request\"") && strstr(g_tw, "\"sandboxPolicy\":{\"type\":\"readOnly\"}"));
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"t1\",\"status\":\"completed\"}}}");
    g_tw[0] = 0;
    turn_send(&t, "again");
    CHECK(strstr(g_tw, "turn/start") && !strstr(g_tw, "sandboxPolicy"));   /* (once: it's the thread's from then on) */
    turn_set_mode(&t, "full-access", "never", "danger-full-access", "full-access");
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"t2\",\"status\":\"completed\"}}}");
    g_tw[0] = 0;
    turn_send(&t, "go on");
    CHECK(strstr(g_tw, "\"approvalPolicy\":\"never\"") && strstr(g_tw, "\"sandboxPolicy\":{\"type\":\"dangerFullAccess\"}"));
    turn_free(&t);
    turn_init(&t, TK_ACP, "/w", NULL, NULL, NULL, sk);
    CHECK(!turn_set_mode(&t, "x", NULL, NULL, "x"));   /* ACP: its own modes, as before */
    turn_free(&t);
}

static void test_model_in_place(void)   /* roadmap 55: a model or an effort switched in Claude Code's running session, as 2.1.332 takes it */
{
    char *l = cs_set_model("claude-sonnet-5-5");
    CHECK(l && !strcmp(l, "{\"type\":\"control_request\",\"request_id\":\"c3-set-model\",\"request\":{\"subtype\":\"set_model\",\"model\":\"claude-sonnet-5-5\"}}"));
    free(l);
    l = cs_set_model("");
    CHECK(l && strstr(l, "\"subtype\":\"set_model\"}") != NULL);   /* the default: no model named */
    free(l);
    l = cs_set_effort("high");
    CHECK(l && strstr(l, "\"subtype\":\"apply_flag_settings\",\"settings\":{\"effortLevel\":\"high\"}"));   /* (this session only) */
    free(l);
    char w[700];
    agent_model_words("nope-1", "not_found", "Model 'nope-1' not found", w, sizeof w);
    CHECK(!strcmp(w, "Claude Code didn't switch to nope-1: there's no such model for it. It stays on the model it had."));
    agent_model_words("opus", "auth_failed", NULL, w, sizeof w);
    CHECK(strstr(w, "signed out") && strstr(w, "Sign in to Claude Code"));
    agent_model_words("opus", "check_unreachable", NULL, w, sizeof w);
    CHECK(strstr(w, "couldn't check opus just now"));
    agent_model_words("opus", "weird_new", "Something", w, sizeof w);
    CHECK(!strcmp(w, "Claude Code didn't switch to opus (Something). It stays on the model it had."));
    Turn t;
    TurnSink sk = ts_sink();
    sk.switched = ts_switched;
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_session_model(&t, "claude-opus-5-5", "");
    turn_opened(&t);
    g_tw[0] = 0;
    CHECK(turn_set_model(&t, "claude-opus-5-5", "") && !g_tw[0]);   /* nothing changed: nothing sent */
    CHECK(turn_set_model(&t, "claude-sonnet-5-5", "") && strstr(g_tw, "\"set_model\",\"model\":\"claude-sonnet-5-5\""));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-set-model\",\"response\":{\"model\":\"claude-sonnet-5-5\"}}}");
    CHECK(strstr(g_te, "switched 1 1 Claude Code switched to claude-sonnet-5-5 in place: the session goes on, with no restart.") && !strcmp(t.live_model, "claude-sonnet-5-5"));
    g_tw[0] = g_te[0] = 0;
    CHECK(turn_set_model(&t, "nope-1", ""));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-set-model\",\"error\":\"Model 'nope-1' not found\",\"error_code\":\"not_found\"}}");
    CHECK(strstr(g_te, "switched 1 0 Claude Code didn't switch to nope-1") && !strcmp(t.live_model, "claude-sonnet-5-5"));   /* refused: it stays */
    g_tw[0] = g_te[0] = 0;
    CHECK(turn_set_model(&t, "claude-sonnet-5-5", "high") && strstr(g_tw, "\"effortLevel\":\"high\"") && strstr(g_tw, "\"get_settings\"") && !strstr(g_tw, "set_model"));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-set-effort\"}}");
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-get-settings\",\"response\":{\"applied\":{\"model\":\"claude-sonnet-5-5\",\"effort\":\"high\"}}}}");
    CHECK(strstr(g_te, "switched 2 1 Claude Code's effort is high now, in place") && !strcmp(t.live_effort, "high"));
    g_te[0] = 0;
    turn_set_model(&t, "claude-sonnet-5-5", "ludicrous");
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-get-settings\",\"response\":{\"applied\":{\"effort\":\"high\"}}}}");
    CHECK(strstr(g_te, "switched 2 0 Claude Code didn't take the effort ludicrous (it's on high). It stays as it was.") && !strcmp(t.live_effort, "high"));   /* (it says nothing: what it applied does) */
    CHECK(!turn_set_model(&t, "claude-sonnet-5-5", ""));   /* back to the default effort: only a new session */
    CHECK(!turn_set_model(&t, "claude-sonnet-5-5", "ultracode"));   /* (a mode too) */
    g_tw[0] = 0;   /* during a turn: sent when it ends */
    turn_send(&t, "go");
    g_tw[0] = 0;
    CHECK(turn_set_model(&t, "claude-haiku-5-5", "high") && !strstr(g_tw, "set_model"));
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\",\"session_id\":\"s1\"}");
    CHECK(strstr(g_tw, "\"set_model\",\"model\":\"claude-haiku-5-5\"") != NULL);
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    CHECK(!turn_set_model(&t, "gpt-6", ""));   /* Codex takes a model per turn already */
    turn_free(&t);
}

static void ts_mcpfix(void *c, const char *sv, int ev, const char *x) { (void)c; char m[900]; snprintf(m, sizeof m, "mcpfix %s %d %s", sv, ev, x); tw_add(g_te, m); }
static void ts_mcpst(void *c, const McpSt *st, const char *w) { (void)c; char m[400]; snprintf(m, sizeof m, "mcp %s %d %s", st->name, st->state, w); tw_add(g_te, m); }

static void test_mcp_fix(void)   /* roadmap 54: an MCP server signed in, started again or turned off, from c3code */
{
    char *l = cs_mcp("c3-mcp-auth", "mcp_authenticate", "github", -1);
    CHECK(l && !strcmp(l, "{\"type\":\"control_request\",\"request_id\":\"c3-mcp-auth\",\"request\":{\"subtype\":\"mcp_authenticate\",\"serverName\":\"github\"}}"));
    free(l);
    l = cs_mcp("c3-mcp-toggle", "mcp_toggle", "github", 0);
    CHECK(l && strstr(l, "\"serverName\":\"github\",\"enabled\":false"));
    free(l);
    Turn t;
    TurnSink sk = ts_sink();
    sk.mcp_fix = ts_mcpfix; sk.mcp = ts_mcpst;
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&t);
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"init\",\"session_id\":\"s1\",\"mcp_servers\":[{\"name\":\"github\",\"status\":\"needs-auth\"},{\"name\":\"db\",\"status\":\"failed\",\"error\":\"spawn psql-mcp ENOENT\"}]}");
    CHECK(strstr(g_te, "mcp github 3") && strstr(g_te, "mcp db 2"));
    g_tw[0] = g_te[0] = 0;
    CHECK(turn_mcp_fix(&t, "github", MCPF_SIGNIN) && strstr(g_tw, "\"subtype\":\"mcp_authenticate\",\"serverName\":\"github\""));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-mcp-auth\",\"response\":{\"authUrl\":\"https://github.com/login/oauth/authorize?x=1\",\"requiresUserAction\":true,\"callbackExpected\":true,\"redirectScheme\":\"localhost\",\"state\":\"S1\",\"callbackPort\":54321}}}");
    CHECK(strstr(g_te, "mcpfix github 1 https://github.com/login/oauth/authorize?x=1") && !strcmp(t.mcp_wait, "github"));
    g_tw[0] = 0;
    turn_tick(&t); turn_tick(&t);
    CHECK(!strstr(g_tw, "mcp_status"));
    turn_tick(&t);
    CHECK(strstr(g_tw, "\"subtype\":\"mcp_status\"") != NULL);   /* asked every few seconds */
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-mcp-status\",\"response\":{\"mcpServers\":[{\"name\":\"github\",\"status\":\"needs-auth\"}]}}}");
    CHECK(t.mcp_wait[0] && !strstr(g_te, "mcpfix github 2"));   /* not yet */
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-mcp-status\",\"response\":{\"mcpServers\":[{\"name\":\"github\",\"status\":\"connected\"}]}}}");
    CHECK(!t.mcp_wait[0] && strstr(g_te, "mcp github 0") && strstr(g_te, "mcpfix github 2 The MCP server github is connected now: Claude Code can use its tools."));
    g_tw[0] = g_te[0] = 0;
    CHECK(turn_mcp_fix(&t, "db", MCPF_RESTART) && strstr(g_tw, "\"subtype\":\"mcp_reconnect\",\"serverName\":\"db\""));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-mcp-reconnect\",\"response\":{}}}");
    CHECK(strstr(g_te, "mcpfix db 4 The MCP server db is starting again.") && strstr(g_tw, "mcp_status"));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-mcp-status\",\"response\":{\"mcpServers\":[{\"name\":\"db\",\"status\":\"failed\",\"error\":\"spawn psql-mcp ENOENT\"}]}}}");
    CHECK(t.mcp_wait[0]);   /* (its own state from before: it's only just starting) */
    turn_tick(&t);
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-mcp-status\",\"response\":{\"mcpServers\":[{\"name\":\"db\",\"status\":\"failed\",\"error\":\"spawn psql-mcp ENOENT\"}]}}}");
    CHECK(!t.mcp_wait[0] && strstr(g_te, "mcpfix db 3 The MCP server db still didn't start (spawn psql-mcp ENOENT)."));
    g_te[0] = 0;
    turn_mcp_fix(&t, "db", MCPF_OFF);
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-mcp-toggle\",\"response\":{}}}");
    CHECK(strstr(g_te, "mcp db 4") && strstr(g_te, "mcpfix db 2 The MCP server db is off for this session"));
    g_te[0] = 0;
    turn_mcp_fix(&t, "corp", MCPF_SIGNIN);
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-mcp-auth\",\"error\":\"Blocked by managed policy; auth refused\",\"error_code\":\"mcp_policy_blocked\"}}");
    CHECK(strstr(g_te, "mcpfix corp 3 Your organization's policy blocks the MCP server corp: only an administrator can allow it."));
    g_te[0] = 0;
    turn_mcp_fix(&t, "slow", MCPF_SIGNIN);
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-mcp-auth\",\"response\":{\"authUrl\":\"https://x\"}}}");
    for (int i = 0; i < 601; i++) turn_tick(&t);
    CHECK(strstr(g_te, "mcpfix slow 3 The MCP server slow didn't connect within 10 minutes") && !t.mcp_wait[0]);
    g_tw[0] = g_te[0] = 0;   /* (54b) the address a browser on another computer ended on, pasted back */
    CHECK(turn_mcp_callback(&t, "github", "http://localhost:54321/callback?code=C&state=S1") && strstr(g_tw, "\"subtype\":\"mcp_oauth_callback_url\",\"serverName\":\"github\",\"callbackUrl\":\"http://localhost:54321/callback?code=C&state=S1\"") && !strcmp(t.mcp_wait, "github"));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-mcp-callback\",\"error\":\"invalid_grant\"}}");
    CHECK(strstr(g_te, "mcpfix github 3 Signing in to the MCP server github didn't finish (invalid_grant).") && !t.mcp_wait[0]);
    CHECK(!turn_mcp_callback(&t, "github", ""));
    turn_free(&t);
    /* Codex */
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    g_tw[0] = 0;
    CHECK(turn_mcp_fix(&t, "linear", MCPF_SIGNIN) && strstr(g_tw, "\"method\":\"mcpServer/oauth/login\"") && strstr(g_tw, "\"name\":\"linear\",\"threadId\":\"th_1\""));
    char resp[300];
    snprintf(resp, sizeof resp, "{\"id\":%d,\"result\":{\"authorizationUrl\":\"https://linear.app/oauth?x=1\",\"loginId\":\"L1\"}}", t.cx_mcp_login_rid);
    turn_line(&t, resp);
    CHECK(strstr(g_te, "mcpfix linear 1 https://linear.app/oauth?x=1") != NULL);
    turn_line(&t, "{\"method\":\"mcpServer/oauthLogin/completed\",\"params\":{\"name\":\"linear\",\"success\":true,\"loginId\":\"L1\"}}");
    CHECK(strstr(g_te, "mcpfix linear 2 The MCP server linear is signed in: Codex can use its tools.") != NULL);
    g_te[0] = 0;
    turn_line(&t, "{\"method\":\"mcpServer/oauthLogin/completed\",\"params\":{\"name\":\"linear\",\"success\":false,\"error\":\"access_denied\"}}");
    CHECK(strstr(g_te, "mcpfix linear 3 Signing in to the MCP server linear didn't finish (access_denied).") != NULL);
    g_tw[0] = g_te[0] = 0;
    CHECK(turn_mcp_fix(&t, "linear", MCPF_RESTART) && strstr(g_tw, "config/mcpServer/reload"));
    snprintf(resp, sizeof resp, "{\"id\":%d,\"result\":{}}", t.cx_mcp_reload_rid);
    turn_line(&t, resp);
    CHECK(strstr(g_te, "mcpfix linear 4 Codex is reloading its MCP servers") != NULL);
    CHECK(!turn_mcp_fix(&t, "linear", MCPF_OFF));   /* Codex can't, for a session */
    CHECK(!turn_mcp_callback(&t, "linear", "http://localhost:1/cb?code=x"));   /* (Codex finishes its own sign-ins) */
    turn_free(&t);
}

static void test_stop_task(void)   /* roadmap 56: one background task stopped, as Claude Code 2.1.332 takes it */
{
    char *l = cs_stop_task("bg1");
    CHECK(l && !strcmp(l, "{\"type\":\"control_request\",\"request_id\":\"c3-stop-bg1\",\"request\":{\"subtype\":\"stop_task\",\"task_id\":\"bg1\"}}"));
    free(l);
    l = cs_initialize("c3-init");
    CHECK(l && strstr(l, "\"perTaskStopAffordance\":true"));   /* so Stop spares the tasks */
    free(l);
    Turn t;
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, ts_sink());
    turn_opened(&t);
    CHECK(!turn_stop_task(&t, "bg1"));   /* not one that's running */
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"bg1\",\"tool_use_id\":\"tu_bg\",\"description\":\"Run the full test suite\",\"task_type\":\"local_bash\"}");
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"background_tasks_changed\",\"tasks\":[{\"task_id\":\"bg1\",\"task_type\":\"local_bash\",\"description\":\"Run the full test suite\"}]}");
    g_tw[0] = 0;
    CHECK(turn_stop_task(&t, "bg1") && strstr(g_tw, "\"subtype\":\"stop_task\"") && strstr(g_tw, "\"task_id\":\"bg1\""));
    CHECK(t.tasks.n == 1 && t.tasks.t[0].stopping && t.tasks.t[0].state == AT_RUNNING);   /* until it says it ended */
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-stop-bg1\",\"response\":{}}}");
    CHECK(!strstr(g_te, "response"));   /* (its answer, taken quietly) */
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"task_notification\",\"task_id\":\"bg1\",\"tool_use_id\":\"tu_bg\",\"status\":\"stopped\",\"summary\":\"Stopped\",\"usage\":{\"total_tokens\":0,\"tool_uses\":1,\"duration_ms\":900}}");
    CHECK(t.tasks.t[0].state == AT_STOPPED);
    char w[400];
    at_end_words(&t.tasks.t[0], w, sizeof w);
    CHECK(!strncmp(w, "A background task was stopped: Run the full test suite", 54));
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, ts_sink());
    CHECK(!turn_stop_task(&t, "bg1"));   /* Claude Code's */
    turn_free(&t);
}


static char g_tmsg[2000];
static void ts_task_msg(void *c, const char *j) { (void)c; tw_add(g_tmsg, j); }
static void test_codex_commands(void)   /* roadmap 98: a command of Codex's that outlives its turn, as Codex 0.174.0 says it */
{
    CxConn c = { 0 };
    CxEvent ev[8];
    free(cx_thread_start(&c, "/w", "on-request", "workspace-write", NULL));
    int n = cx_parse(&c, "{\"id\":1,\"result\":{\"thread\":{\"id\":\"th_p\"}}}", ev, 8);
    cx_free(ev, n);
    /* one that ends in its turn: a step, as before */
    n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"commandExecution\",\"id\":\"c1\",\"command\":\"ls\",\"processId\":\"11\",\"status\":\"inProgress\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TOOL && c.nrun == 1);
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"commandExecution\",\"id\":\"c1\",\"status\":\"completed\",\"exitCode\":0,\"aggregatedOutput\":\"a\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TOOL_DONE && c.nrun == 0);
    cx_free(ev, n);
    /* one without a processId isn't kept */
    n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"commandExecution\",\"id\":\"c0\",\"command\":\"pwd\"}}}", ev, 8);
    CHECK(n == 1 && c.nrun == 0);
    cx_free(ev, n);
    /* one still running at its turn's end: its step done, a background task, then the turn's end */
    n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"commandExecution\",\"id\":\"c2\",\"command\":\"npm run dev\",\"processId\":\"4242\",\"source\":\"unifiedExecStartup\",\"status\":\"inProgress\"}}}", ev, 8);
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_p\",\"turn\":{\"id\":\"tu\",\"status\":\"completed\"}}}", ev, 8);
    CHECK(n == 3 && ev[0].kind == CX_TOOL_DONE && !strcmp(ev[0].item_id, "c2") && !ev[0].failed && ev[1].kind == CX_TASK && ev[2].kind == CX_TURN_DONE);
    CHECK(strstr(ev[1].body, "\"subtype\":\"task_started\"") && strstr(ev[1].body, "\"task_id\":\"codex-cmd-4242\"") && strstr(ev[1].body, "\"description\":\"npm run dev\"") && strstr(ev[1].body, "\"task_type\":\"Codex command\"") && strstr(ev[1].body, "\"is_backgrounded\":true"));
    cx_free(ev, n);
    CHECK(cx_parse(&c, "{\"method\":\"item/commandExecution/outputDelta\",\"params\":{\"threadId\":\"th_p\",\"itemId\":\"c2\",\"delta\":\"listening\\n\"}}", ev, 8) == 0);
    CHECK(cx_cmd_background(&c, "c2") && !cx_cmd_background(&c, "c1") && !cx_cmd_background(&c, NULL));   /* (the desktop leaves its end out of the steps) */   /* (its output: said at its end) */
    n = cx_parse(&c, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_p\",\"turn\":{\"id\":\"tu2\",\"status\":\"completed\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TURN_DONE);   /* (the next turn's end: it's background already) */
    cx_free(ev, n);
    /* stopped: thread/backgroundTerminals/terminate with its processId; its end says so */
    int id = 0;
    CHECK(!cx_cmd_stop(&c, "codex-cmd-1", &id));
    char *m = cx_cmd_stop(&c, "codex-cmd-4242", &id);
    CHECK(m && strstr(m, "\"method\":\"thread/backgroundTerminals/terminate\"") && strstr(m, "\"threadId\":\"th_p\"") && strstr(m, "\"processId\":\"4242\"") && id == c.next);
    free(m);
    n = cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"commandExecution\",\"id\":\"c2\",\"processId\":\"4242\",\"status\":\"failed\",\"exitCode\":-1,\"aggregatedOutput\":\"listening\\n\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TASK && strstr(ev[0].body, "\"subtype\":\"task_notification\"") && strstr(ev[0].body, "\"status\":\"stopped\"") && !strstr(ev[0].body, "summary") && c.nrun == 0);
    cx_free(ev, n);
    CHECK(!cx_cmd_stop(&c, "codex-cmd-4242", &id));
    /* one that ends by itself after its turn: completed or failed, its exit code and how its output ends */
    for (int k = 0; k < 2; k++) {
        n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"commandExecution\",\"id\":\"c3\",\"command\":\"npm run serve\",\"processId\":\"43\"}}}", ev, 8);
        cx_free(ev, n);
        n = cx_parse(&c, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_p\",\"turn\":{\"id\":\"tu3\",\"status\":\"completed\"}}}", ev, 8);
        cx_free(ev, n);
        n = cx_parse(&c, k ? "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"commandExecution\",\"id\":\"c3\",\"status\":\"failed\",\"exitCode\":2,\"aggregatedOutput\":\"x\\nport in use\\n\"}}}"
                           : "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"commandExecution\",\"id\":\"c3\",\"status\":\"completed\",\"exitCode\":0,\"aggregatedOutput\":\"listening\\nserved 1 request\\n\"}}}", ev, 8);
        CHECK(n == 1 && ev[0].kind == CX_TASK);
        CHECK(k ? strstr(ev[0].body, "\"status\":\"failed\"") && strstr(ev[0].body, "\"summary\":\"Exit code 2. Its output ends: x\\nport in use\"")
                : strstr(ev[0].body, "\"status\":\"completed\"") && strstr(ev[0].body, "\"summary\":\"Exit code 0. Its output ends: listening\\nserved 1 request\"") != NULL);
        cx_free(ev, n);
    }

    /* the engine: listed as a background task when its turn ends, its end said, Stop sends terminate */
    Turn t;
    TurnSink sk = ts_sink();
    sk.task_msg = ts_task_msg;
    g_tw[0] = g_te[0] = g_tmsg[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_p\"}}}");
    turn_send(&t, "go");
    turn_line(&t, "{\"id\":3,\"result\":{\"turn\":{\"id\":\"tu_p\"}}}");
    turn_line(&t, "{\"method\":\"item/started\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"commandExecution\",\"id\":\"c9\",\"command\":\"npm run dev\",\"processId\":\"77\",\"status\":\"inProgress\"}}}");
    CHECK(t.tasks.n == 0);   /* (while the turn runs, it's the turn's step) */
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_p\",\"turn\":{\"id\":\"tu_p\",\"status\":\"completed\"}}}");
    CHECK(!t.busy && t.tasks.n == 1 && t.tasks.t[0].state == AT_RUNNING && !strcmp(t.tasks.t[0].id, "codex-cmd-77") && !strcmp(t.tasks.t[0].desc, "npm run dev") && !strcmp(t.tasks.t[0].kind, "Codex command") && t.tasks.t[0].background);
    CHECK(strstr(g_tmsg, "\"task_started\"") != NULL);
    g_tw[0] = 0;
    CHECK(turn_stop_task(&t, "codex-cmd-77") && strstr(g_tw, "\"thread/backgroundTerminals/terminate\"") && strstr(g_tw, "\"processId\":\"77\"") && t.tasks.t[0].stopping);
    char resp[80];
    snprintf(resp, sizeof resp, "{\"id\":%d,\"result\":{\"terminated\":true}}", t.sub_stop_rid);
    g_te[0] = 0;
    turn_line(&t, resp);
    CHECK(!t.sub_stop_rid && !strstr(g_te, "response"));
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"commandExecution\",\"id\":\"c9\",\"status\":\"failed\",\"exitCode\":-1,\"aggregatedOutput\":\"up\\n\"}}}");
    CHECK(t.tasks.t[0].state == AT_STOPPED);
    char w[400];
    at_end_words(&t.tasks.t[0], w, sizeof w);
    CHECK(!strcmp(w, "A background command was stopped: npm run dev."));
    CHECK(!turn_stop_task(&t, "codex-cmd-77"));
    turn_free(&t);
    AtTask x = { .state = AT_DONE, .background = 1 };
    snprintf(x.kind, sizeof x.kind, "Codex command"); snprintf(x.desc, sizeof x.desc, "npm run serve"); snprintf(x.summary, sizeof x.summary, "Exit code 0. Its output ends: served 1 request");
    at_end_words(&x, w, sizeof w);
    CHECK(!strcmp(w, "A background command finished: npm run serve. Exit code 0. Its output ends: served 1 request."));
}

static void test_codex_subagents(void)   /* roadmap 93: Codex's subagents (multi_agent_v2), as Codex 0.173.0 sends them */
{
    CxConn c = { 0 };
    CxEvent ev[8];
    free(cx_thread_start(&c, "/w", "on-request", "workspace-write", NULL));
    int n = cx_parse(&c, "{\"id\":1,\"result\":{\"thread\":{\"id\":\"th_p\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_THREAD && !strcmp(c.thread, "th_p"));
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"subAgentActivity\",\"id\":\"call_0\",\"kind\":\"started\",\"agentThreadId\":\"th_c\",\"agentPath\":\"/root/lint\",\"model\":\"gpt-5.5\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TASK && strstr(ev[0].body, "\"subtype\":\"task_started\"") && strstr(ev[0].body, "\"task_id\":\"th_c\"") && strstr(ev[0].body, "\"description\":\"lint\"") && strstr(ev[0].body, "\"task_type\":\"Codex subagent\""));
    cx_free(ev, n);
    /* the subagent's own thread: none of it is the thread's */
    CHECK(cx_parse(&c, "{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_c\",\"turn\":{\"id\":\"tu_c\"}}}", ev, 8) == 0);
    CHECK(cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_c\",\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"style ok\"}}}", ev, 8) == 0);
    CHECK(cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"threadId\":\"th_c\",\"item\":{\"type\":\"commandExecution\",\"id\":\"x\",\"command\":\"ls\"}}}", ev, 8) == 0);
    CHECK(cx_parse(&c, "{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_g\",\"turn\":{\"id\":\"tu_g\"}}}", ev, 8) == 0);   /* (its own subagent's) */
    CHECK(cx_parse(&c, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_g\",\"turn\":{\"id\":\"tu_g\",\"status\":\"completed\"}}}", ev, 8) == 0);
    int id = 0;
    char *m = cx_sub_stop(&c, "th_c", &id);   /* stopping it: its thread and turn alone */
    CHECK(m && strstr(m, "\"method\":\"turn/interrupt\"") && strstr(m, "\"threadId\":\"th_c\"") && strstr(m, "\"turnId\":\"tu_c\"") && id == c.next && c.rpc_interrupt != id);
    free(m);
    CHECK(!cx_sub_stop(&c, "th_x", &id));
    n = cx_parse(&c, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_c\",\"turn\":{\"id\":\"tu_c\",\"status\":\"completed\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TASK && strstr(ev[0].body, "\"subtype\":\"task_notification\"") && strstr(ev[0].body, "\"status\":\"completed\"") && strstr(ev[0].body, "\"summary\":\"style ok\""));
    cx_free(ev, n);
    CHECK(!cx_sub_stop(&c, "th_c", &id));   /* (not running) */
    CHECK(cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"subAgentActivity\",\"id\":\"s2\",\"kind\":\"completed\",\"agentThreadId\":\"th_c\",\"agentPath\":\"/root/lint\"}}}", ev, 8) == 0);   /* (its end is its own turn's) */
    n = cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"agentMessage\",\"id\":\"m2\",\"text\":\"all done\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TEXT && !strcmp(ev[0].text, "all done"));   /* the thread's own */
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"account/rateLimits/updated\",\"params\":{\"rateLimits\":{}}}", ev, 8);   /* (no thread: as before) */
    CHECK(n == 1 && ev[0].kind == CX_LIMIT);
    cx_free(ev, n);

    /* the engine: listed as a task, its end said, a stopped one too; the turn isn't ended by the subagent's */
    Turn t;
    TurnSink sk = ts_sink();
    sk.task_msg = ts_task_msg;
    g_tw[0] = g_te[0] = g_tmsg[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_p\"}}}");
    turn_send(&t, "go");
    turn_line(&t, "{\"id\":3,\"result\":{\"turn\":{\"id\":\"tu_p\"}}}");
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"subAgentActivity\",\"id\":\"call_0\",\"kind\":\"started\",\"agentThreadId\":\"th_s\",\"agentPath\":\"/root/slow\"}}}");
    turn_line(&t, "{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_s\",\"turn\":{\"id\":\"tu_s\"}}}");
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_s\",\"item\":{\"type\":\"agentMessage\",\"id\":\"m9\",\"text\":\"not yet\"}}}");
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_x\",\"turn\":{\"id\":\"tu_x\",\"status\":\"completed\"}}}");
    CHECK(t.busy && !strstr(g_te, "text not yet") && !strstr(g_te, "done "));   /* its words aren't the thread's; another thread's end isn't the turn's */
    CHECK(t.tasks.n == 1 && t.tasks.t[0].state == AT_RUNNING && !strcmp(t.tasks.t[0].desc, "slow") && !strcmp(t.tasks.t[0].kind, "Codex subagent") && t.tasks.t[0].background);
    CHECK(strstr(g_tmsg, "\"task_started\"") != NULL);   /* (to a front end that lists them itself) */
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"agentMessage\",\"id\":\"m3\",\"text\":\"started it\"}}}");
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_p\",\"turn\":{\"id\":\"tu_p\",\"status\":\"completed\"}}}");
    CHECK(!t.busy && strstr(g_te, "text started it") && t.tasks.t[0].state == AT_RUNNING);   /* it outlives the turn */
    g_tw[0] = 0;
    CHECK(turn_stop_task(&t, "th_s") && strstr(g_tw, "\"turn/interrupt\"") && strstr(g_tw, "\"threadId\":\"th_s\"") && strstr(g_tw, "\"turnId\":\"tu_s\""));
    CHECK(t.tasks.t[0].stopping);
    char resp[80];
    snprintf(resp, sizeof resp, "{\"id\":%d,\"result\":{}}", t.sub_stop_rid);
    g_te[0] = 0;
    turn_line(&t, resp);
    CHECK(!t.sub_stop_rid && !strstr(g_te, "response"));   /* (its answer, taken quietly) */
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_s\",\"turn\":{\"id\":\"tu_s\",\"status\":\"interrupted\"}}}");
    CHECK(t.tasks.t[0].state == AT_STOPPED && !strstr(g_te, "done "));
    char w[400];
    at_end_words(&t.tasks.t[0], w, sizeof w);
    CHECK(!strcmp(w, "A subagent was stopped: slow."));
    CHECK(!turn_stop_task(&t, "th_s"));
    turn_free(&t);
    AtTask x = { .state = AT_DONE, .background = 1 };
    snprintf(x.desc, sizeof x.desc, "lint"); snprintf(x.kind, sizeof x.kind, "Codex subagent"); snprintf(x.summary, sizeof x.summary, "style ok");
    at_end_words(&x, w, sizeof w);
    CHECK(!strcmp(w, "A subagent finished: lint. style ok."));
}

static void test_codex_side(void)   /* roadmap 94: a question on the side to Codex, as 0.173.0 answers one: an ephemeral fork, asked */
{
    CxConn c = { 0 };
    CxEvent ev[8];
    char *out = NULL;
    CHECK(cx_side_ask(&c, "what now?", NULL, &out) == 1 && !out && c.side.pending);   /* (before the thread is open: forked when it is) */
    char *f = cx_side_fork(&c);
    CHECK(!f);   /* (still no thread) */
    free(cx_thread_start(&c, "/w", "on-request", "workspace-write", NULL));
    int n = cx_parse(&c, "{\"id\":1,\"result\":{\"thread\":{\"id\":\"th_p\"}}}", ev, 8);
    cx_free(ev, n);
    f = cx_side_fork(&c);
    CHECK(f && strstr(f, "\"method\":\"thread/fork\"") && strstr(f, "\"threadId\":\"th_p\"") && strstr(f, "\"ephemeral\":true") && strstr(f, "\"excludeTurns\":true") && strstr(f, "\"sandbox\":\"read-only\"") && strstr(f, "\"approvalPolicy\":\"never\"") && !c.side.pending);
    free(f);
    CHECK(cx_side_ask(&c, "another?", NULL, &out) == 0 && !out);   /* one at a time */
    char line[300];
    snprintf(line, sizeof line, "{\"id\":%d,\"result\":{\"thread\":{\"id\":\"th_side\",\"ephemeral\":true}}}", c.side.fork_rid);
    n = cx_parse(&c, line, ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_SIDE && !strcmp(ev[0].id, "th_side") && !strcmp(c.thread, "th_p"));   /* the thread stays the thread */
    cx_free(ev, n);
    char *in = cx_side_inject(&c), *tu = cx_side_turn(&c);
    CHECK(in && strstr(in, "\"thread/inject_items\"") && strstr(in, "\"threadId\":\"th_side\"") && strstr(in, "\"role\":\"developer\"") && strstr(in, "Side conversation boundary") && !strstr(in, "Earlier in this side conversation"));
    CHECK(tu && strstr(tu, "\"method\":\"turn/start\"") && strstr(tu, "\"threadId\":\"th_side\"") && strstr(tu, "what now?") && c.rpc_turn != c.side.turn_rid);
    free(in); free(tu);
    snprintf(line, sizeof line, "{\"id\":%d,\"result\":{}}", c.side.inject_rid);
    CHECK(cx_parse(&c, line, ev, 8) == 0);   /* (taken quietly) */
    snprintf(line, sizeof line, "{\"id\":%d,\"result\":{\"turn\":{\"id\":\"ts\"}}}", c.side.turn_rid);
    CHECK(cx_parse(&c, line, ev, 8) == 0);   /* (not the thread's turn) */
    /* the fork's own: none of it the thread's, nor a subagent's */
    CHECK(cx_parse(&c, "{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_side\",\"turn\":{\"id\":\"ts\"}}}", ev, 8) == 0);
    CHECK(cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"threadId\":\"th_side\",\"item\":{\"type\":\"commandExecution\",\"id\":\"x\",\"command\":\"rg --files\"}}}", ev, 8) == 0);
    CHECK(cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_side\",\"item\":{\"type\":\"agentMessage\",\"id\":\"m\",\"text\":\"Four.\"}}}", ev, 8) == 0);
    CHECK(cx_parse(&c, "{\"method\":\"thread/tokenUsage/updated\",\"params\":{\"threadId\":\"th_side\",\"tokenUsage\":{\"total\":{\"totalTokens\":9}}}}", ev, 8) == 0);
    n = cx_parse(&c, "{\"id\":\"r9\",\"method\":\"item/commandExecution/requestApproval\",\"params\":{\"threadId\":\"th_side\",\"itemId\":\"x\"}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_UNSUPPORTED);   /* (it asks nothing; if it did: not the thread's approval) */
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_side\",\"turn\":{\"id\":\"ts\",\"status\":\"completed\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_SIDE && !ev[0].failed && !ev[0].id[0] && !strcmp(ev[0].text, "Four."));
    cx_free(ev, n);
    char *cl = cx_side_close(&c);
    CHECK(cl && strstr(cl, "\"thread/unsubscribe\"") && strstr(cl, "\"threadId\":\"th_side\"") && !c.side.q && !c.side.thread[0]);
    free(cl);
    snprintf(line, sizeof line, "{\"id\":%d,\"result\":{\"status\":\"unsubscribed\"}}", c.side.close_rid);
    CHECK(cx_parse(&c, line, ev, 8) == 0);
    CHECK(!cx_side_close(&c));   /* (nothing to close) */
    /* the next: with the earlier ones; a thread with nothing in it yet; a failed one */
    CHECK(cx_side_ask(&c, "and then?", "[{\"question\":\"what now?\",\"response\":\"Four.\"}]", &out) == 1 && out);
    free(out);
    snprintf(line, sizeof line, "{\"id\":%d,\"result\":{\"thread\":{\"id\":\"th_side2\"}}}", c.side.fork_rid);
    n = cx_parse(&c, line, ev, 8); cx_free(ev, n);
    in = cx_side_inject(&c);
    CHECK(in && strstr(in, "Earlier in this side conversation:\\nQuestion: what now?\\nAnswer: Four."));
    free(in);
    n = cx_parse(&c, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_side2\",\"turn\":{\"id\":\"t2\",\"status\":\"failed\",\"error\":{\"message\":\"The model is overloaded\"}}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_SIDE && ev[0].failed && !strcmp(ev[0].text, "The model is overloaded"));
    cx_free(ev, n);
    free(cx_side_close(&c));
    CHECK(cx_side_ask(&c, "first?", NULL, &out) == 1 && out);
    free(out);
    snprintf(line, sizeof line, "{\"id\":%d,\"error\":{\"code\":-32600,\"message\":\"no rollout found for thread id th_p\"}}", c.side.fork_rid);
    n = cx_parse(&c, line, ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_SIDE && ev[0].failed && !strcmp(ev[0].text, "There's nothing in this thread to ask about yet: send Codex a message first."));
    cx_free(ev, n);
    CHECK(!cx_side_close(&c) && !c.side.q);
    n = cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_p\",\"item\":{\"type\":\"agentMessage\",\"id\":\"m2\",\"text\":\"the thread's\"}}}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CX_TEXT);
    cx_free(ev, n);

    /* the engine: asked while a turn runs; the turn goes on; the answer to the front end; the fork closed */
    Turn t;
    TurnSink sk = ts_sink();
    sk.side = ts_side;
    g_tw[0] = g_te[0] = g_side[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_p\"}}}");
    turn_send(&t, "go");
    turn_line(&t, "{\"id\":3,\"result\":{\"turn\":{\"id\":\"tu_p\"}}}");
    g_tw[0] = 0;
    CHECK(turn_side_question(&t, "what word?", NULL) && strstr(g_tw, "\"thread/fork\"") && strstr(g_tw, "\"ephemeral\":true"));
    CHECK(!turn_side_question(&t, "", NULL));
    snprintf(line, sizeof line, "{\"id\":%d,\"result\":{\"thread\":{\"id\":\"th_side\"}}}", t.cx.side.fork_rid);
    g_tw[0] = 0;
    turn_line(&t, line);
    CHECK(strstr(g_tw, "\"thread/inject_items\"") && strstr(g_tw, "\"turn/start\"") && strstr(g_tw, "what word?") && !strstr(g_te, "session th_side"));
    turn_line(&t, "{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_side\",\"turn\":{\"id\":\"ts\"}}}");
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_side\",\"item\":{\"type\":\"agentMessage\",\"id\":\"m\",\"text\":\"Blue.\"}}}");
    g_tw[0] = 0;
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_side\",\"turn\":{\"id\":\"ts\",\"status\":\"completed\"}}}");
    CHECK(!strcmp(g_side, "1 Blue.") && strstr(g_tw, "\"thread/unsubscribe\"") && t.busy && !strstr(g_te, "text Blue.") && !strstr(g_te, "done "));
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_p\",\"turn\":{\"id\":\"tu_p\",\"status\":\"completed\"}}}");
    CHECK(!t.busy);
    turn_free(&t);
}

static void test_agent_cmd(void)
{
    char out[2048];
    AgentCmd c = { .mode = "plan", .session = "s-1", .model = "opus", .effort = "high", .add_dirs = "C:\\api\nC:\\web", .mcp_path = "C:\\proj\\.mcp.json", .sandbox_args = "--settings '{}'" };
    CHECK(agent_cmd_claude(&c, out, sizeof out));
    CHECK(!strcmp(out, "-p --input-format stream-json --output-format stream-json --verbose --include-partial-messages --include-hook-events --permission-prompt-tool stdio --permission-mode plan --resume s-1 --model opus --effort high"
                       " --add-dir \"C:\\api\" --add-dir \"C:\\web\" --mcp-config \"C:\\proj\\.mcp.json\" --settings '{}'"));   /* as the desktop always built it */
    {   /* its one --settings: the sandbox's and where it compacts, joined, its quotes for Windows and a shell (roadmap 86) */
        char cmp[100], set[300];
        CHECK(compact_choice_settings("300000", cmp, sizeof cmp) && !strcmp(cmp, "\"autoCompactWindow\":300000"));
        agent_cmd_join_settings(set, sizeof set, "\"sandbox\":{\"enabled\":true}", cmp);
        AgentCmd sc = { .settings = set };
        CHECK(agent_cmd_claude(&sc, out, sizeof out) && strstr(out, " --settings \"{\\\"sandbox\\\":{\\\"enabled\\\":true},\\\"autoCompactWindow\\\":300000}\"") && !strstr(strstr(out, "--settings") + 1, "--settings"));
        agent_cmd_join_settings(set, sizeof set, "", cmp);
        CHECK(!strcmp(set, "\"autoCompactWindow\":300000"));
        AgentCmd fc = { .model = "opus", .fallback = "sonnet" };   /* another model when its fails (roadmap 90) */
        CHECK(agent_cmd_claude(&fc, out, sizeof out) && strstr(out, " --model opus --fallback-model sonnet"));
        AgentCmd fs = { .model = "sonnet", .fallback = "sonnet" };   /* (the model itself: not given) */
        CHECK(agent_cmd_claude(&fs, out, sizeof out) && !strstr(out, "--fallback-model"));
        AgentCmd fd = { .fallback = "haiku" };   /* (the thread's default model: given) */
        CHECK(agent_cmd_claude(&fd, out, sizeof out) && strstr(out, " --fallback-model haiku"));
        agent_cmd_join_settings(set, sizeof set, "\"sandbox\":{}", "");
        CHECK(!strcmp(set, "\"sandbox\":{}"));
        AgentCmd ns = { .settings = "" };
        CHECK(agent_cmd_claude(&ns, out, sizeof out) && !strstr(out, "--settings"));
        char w[60]; int on;   /* the choices, in words, and what a change needs */
        CHECK(compact_choice_settings("off", cmp, sizeof cmp) && !strcmp(cmp, "\"autoCompactEnabled\":false"));
        CHECK(compact_choice_settings("auto", cmp, sizeof cmp) && !strcmp(cmp, "\"autoCompactWindow\":\"auto\""));
        CHECK(!compact_choice_settings("", cmp, sizeof cmp) && !cmp[0] && !compact_choice_settings("5000", cmp, sizeof cmp) && !compact_choice_settings("12ab", cmp, sizeof cmp));
        CHECK(compact_choice_valid("") && compact_choice_valid("250000") && !compact_choice_valid("99999") && !compact_choice_valid("x") && !compact_choice_valid(NULL));
        compact_choice_words("300000", w, sizeof w); CHECK(!strcmp(w, "a 300K window"));
        compact_choice_words("", w, sizeof w); CHECK(!strcmp(w, "Claude Code's own setting"));
        compact_choice_words("auto", w, sizeof w); CHECK(!strcmp(w, "the window tuned for the model"));
        compact_choice_words("off", w, sizeof w); CHECK(!strcmp(w, "auto-compact off"));
        CHECK(compact_choice_change("", "off", &on) == 1 && !on && compact_choice_change("off", "", &on) == 1 && on);   /* off and on: live */
        CHECK(compact_choice_change("", "300000", &on) == 2 && compact_choice_change("300000", "off", &on) == 2 && compact_choice_change("auto", "400000", &on) == 2);   /* a window: a new session */
        CHECK(compact_choice_change("300000", "300000", &on) == 0);
    }
    AgentCmd f = { .fork_from = "parent-9" };
    CHECK(agent_cmd_claude(&f, out, sizeof out) && strstr(out, "--permission-mode default --resume parent-9 --fork-session") && !strstr(out, "--model"));
    {   /* another account's conversation, gone on with (roadmap 163): only when resuming */
        AgentCmd sw = { .session = "sess-7", .allow_switch = 1 }, nw = { .allow_switch = 1 };
        CHECK(agent_cmd_claude(&sw, out, sizeof out) && strstr(out, "--resume sess-7 --allow-account-switch"));
        CHECK(agent_cmd_claude(&nw, out, sizeof out) && !strstr(out, "allow-account-switch"));
    }
    char small[60];
    CHECK(!agent_cmd_claude(&c, small, sizeof small));   /* too long: refused, not cut short */
    AgentCmd x = { .mcp_json = "{\"mcpServers\":{\"docs\":{\"command\":\"docs-mcp\",\"args\":[\"--stdio\",\"say \\\"hi\\\"\"]}}}", .sandbox_args = "-c sandbox_mode=workspace-write" };
    CHECK(agent_cmd_codex(&x, out, sizeof out) && !strcmp(out, "-c sandbox_mode=workspace-write app-server"));   /* (its MCP servers aren't on its command line: in its thread's config, roadmap 78) */
    {   /* Codex's config with more in it (roadmap 161): the sandbox policy's network beside the other repositories' writable roots; a local model's provider */
        char *ex = codex_extra_join("{\"sandbox_workspace_write\":{\"network_access\":false}}", "{\"model_provider\":\"c3local\",\"model_providers\":{\"c3local\":{\"name\":\"o\"}}}");
        char *cfg = codex_config_ex(NULL, "/w/web", ex);
        CHECK(ex && cfg && !strcmp(cfg, "{\"sandbox_workspace_write\":{\"writable_roots\":[\"/w/web\"],\"network_access\":false},\"model_provider\":\"c3local\",\"model_providers\":{\"c3local\":{\"name\":\"o\"}}}"));
        free(cfg);
        free(ex);
        CHECK(!codex_extra_join(NULL, "") && !codex_config_ex(NULL, NULL, NULL));
    }
    {   /* a project's MCP servers as Codex's config (roadmap 78): one it runs, whole (env too); one it reaches, its headers as Codex names them */
        char *cfg = codex_mcp_config("{\"mcpServers\":{\"docs\":{\"type\":\"stdio\",\"command\":\"docs-mcp\",\"args\":[\"--stdio\"],\"env\":{\"DOCS_KEY\":\"k1\"},\"cwd\":\"/w\"},"
                                     "\"web\":{\"type\":\"http\",\"url\":\"https://mcp.example.com/mcp\",\"headers\":{\"Authorization\":\"Bearer t\"}},\"bad\":{\"type\":\"stdio\"}}}");
        CHECK(cfg && !strcmp(cfg, "{\"mcp_servers\":{\"docs\":{\"command\":\"docs-mcp\",\"args\":[\"--stdio\"],\"env\":{\"DOCS_KEY\":\"k1\"},\"cwd\":\"/w\"},"
                                  "\"web\":{\"url\":\"https://mcp.example.com/mcp\",\"http_headers\":{\"Authorization\":\"Bearer t\"}}}}"));
        free(cfg);
        CHECK(!codex_mcp_config("{\"mcpServers\":{}}") && !codex_mcp_config(NULL) && !codex_mcp_config("nope"));
        Turn ct;
        TurnSink cs = ts_sink();
        turn_init(&ct, TK_CODEX, "/w", "on-request", NULL, NULL, cs);
        TurnOpts co = { .mcp_json = "{\"mcpServers\":{\"docs\":{\"command\":\"docs-mcp\",\"env\":{\"DOCS_KEY\":\"k1\"}}}}" };
        turn_set_options(&ct, &co);
        g_tw[0] = 0;
        turn_opened(&ct);
        turn_line(&ct, "{\"id\":1,\"result\":{}}");
        CHECK(strstr(g_tw, "\"method\":\"thread/start\"") && strstr(g_tw, "\"config\":{\"mcp_servers\":{\"docs\":{\"command\":\"docs-mcp\",\"env\":{\"DOCS_KEY\":\"k1\"}}}}"));
        turn_free(&ct);
        turn_init(&ct, TK_CODEX, "/w", "on-request", "th_9", NULL, cs);   /* resumed: the same */
        turn_set_options(&ct, &co);
        g_tw[0] = 0;
        turn_opened(&ct);
        turn_line(&ct, "{\"id\":1,\"result\":{}}");
        CHECK(strstr(g_tw, "\"method\":\"thread/resume\"") && strstr(g_tw, "\"DOCS_KEY\":\"k1\""));
        turn_free(&ct);
    }
    AgentCmd none = { 0 };
    CHECK(agent_cmd_codex(&none, out, sizeof out) && !strcmp(out, "app-server"));
}

static void test_turn_summary(void)   /* a real repository: what a turn changed, new files included */
{
    char dir[] = "/tmp/c3ts-XXXXXX";
    if (!mkdtemp(dir)) { CHECK(0); return; }
    char cmd[600], p[400];
    int code;
    snprintf(cmd, sizeof cmd, "cd %s && git init -q && printf 'a\\nb\\nc\\n' > app.js && git add -A && git -c user.name=t -c user.email=t@t commit -qm i", dir);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    char before[48], after[48], line[120];
    CHECK(git_checkpoint(dir, before) && before[0]);   /* the turn starts */
    snprintf(p, sizeof p, "%s/app.js", dir); pl_write_file(p, "a\nB\n", 4);   /* edits: one line changed, one removed */
    snprintf(p, sizeof p, "%s/new.txt", dir); pl_write_file(p, "x\ny\n", 4);   /* and a new file */
    CHECK(git_turn_summary(dir, before, after, line, sizeof line) == 2 && after[0]);
    CHECK(!strcmp(line, "2 files changed, +3 \xE2\x88\x92" "2"));   /* the desktop's words */
    char again[48], line2[120];
    CHECK(git_turn_summary(dir, after, again, line2, sizeof line2) == 0 && !line2[0]);   /* nothing since */
    CHECK(git_turn_summary(dir, "", again, line2, sizeof line2) == -1);
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

static void test_loop_core(void)
{
    LoopStep st;
    /* QA: green before any turn -> done; a pass that changed nothing -> re-run twice; a later failure -> flaky */
    LoopCore q = { .kind = LCK_QA, .precheck = 1, .last_check_code = -1, .stall_limit = 3 };
    snprintf(q.check, sizeof q.check, "npm test");
    loop_core_after_check(&q, 0, "ok\n", "h1", 0, 0, 0, 0, &st);
    CHECK(st.action == LA_FINISH && st.state == LCS_DONE && !strcmp(st.why, "the tests already pass: nothing to fix") && !strcmp(st.say[0], "Check `npm test`: passed (exit code 0)"));
    LoopCore q2 = { .kind = LCK_QA, .last_check_code = -1 };
    snprintf(q2.check, sizeof q2.check, "npm test");
    snprintf(q2.state_hash, sizeof q2.state_hash, "same");
    loop_core_after_check(&q2, 0, "ok", "same", 0, 0, 0, 0, &st);
    CHECK(st.action == LA_RECHECK && q2.reverify == 2 && strstr(st.say[1], "No file changes in this iteration (1 in a row).") && strstr(st.say[2], "re-running them to rule out a flaky test"));
    loop_core_after_check(&q2, 1, "1 failing", "same", 0, 0, 0, 0, &st);
    CHECK(st.action == LA_FINISH && st.state == LCS_STUCK && strstr(st.why, "flaky") && st.say_error[0]);
    loop_core_free(&q); loop_core_free(&q2);
    /* UPER: Understand -> Plan -> (paused: review the plan) ; Reflect sends work back at most three times */
    LoopCore u = { .kind = LCK_UPER, .last_check_code = -1, .max_iter = 50 };
    loop_core_after_check(&u, -1, NULL, "a", 0, 1, 0, 0, &st);
    CHECK(st.action == LA_NEXT && u.stage == 1 && !strcmp(st.say[0], "Stage: Plan"));
    loop_core_after_check(&u, -1, NULL, "b", 0, 1, 0, 0, &st);
    CHECK(st.action == LA_FINISH && st.state == LCS_PAUSED && st.plan_ready && u.stage == 2 && strstr(st.why, "review PLAN.md"));
    u.stage = 4;
    for (int i = 0; i < 3; i++) { loop_core_after_check(&u, -1, NULL, "c", 0, 1, 0, 0, &st); u.stage = 4; }
    loop_core_after_check(&u, -1, NULL, "d", 0, 1, 0, 0, &st);
    CHECK(st.action == LA_FINISH && st.state == LCS_LIMIT && strstr(st.why, "Reflect sent work back three times"));
    LoopCore u2 = { .kind = LCK_UPER, .stage = 4, .last_check_code = -1 };
    loop_core_after_check(&u2, -1, NULL, "e", 1, 0, 0, 0, &st);
    CHECK(st.state == LCS_DONE && !strcmp(st.why, "Reflect found the goal complete"));
    /* triage: batches of ten, then the results */
    LoopCore tr = { .kind = LCK_TRIAGE, .iter = 2, .ntickets = 15, .last_check_code = -1 };
    loop_core_after_check(&tr, -1, NULL, "", 0, 0, 0, 0, &st);
    CHECK(st.action == LA_FINISH && st.collect && st.show_results && !strcmp(st.why, "every ticket is triaged"));
    /* custom: the rules (work/loop_rules) and a fresh session for the next one */
    LoopCore c = { .kind = LCK_CUSTOM, .iter = 1, .max_iter = 5, .stall_limit = 2, .fresh = 1, .last_check_code = -1 };
    snprintf(c.marker, sizeof c.marker, "LOOP_DONE");
    loop_core_after_check(&c, -1, NULL, "x", 0, 0, 0.1, 1, &st);
    CHECK(st.action == LA_NEXT && st.stop_session);
    loop_core_after_check(&c, -1, NULL, "x", 1, 0, 0.1, 1, &st);
    CHECK(st.action == LA_FINISH && st.state == LCS_DONE);
    /* the prompts, word for word */
    LoopCore pc = { .kind = LCK_CUSTOM, .iter = 2, .max_iter = 5, .last_check_code = 1 };
    snprintf(pc.marker, sizeof pc.marker, "LOOP_DONE"); snprintf(pc.check, sizeof pc.check, "make test");
    pc.last_check = strdup("FAIL x");
    char *pr = loop_core_prompt(&pc, "Fix the bug.", NULL);
    CHECK(strstr(pr, "Fix the bug.\n\n---\nLoop iteration 2 of at most 5.") && strstr(pr, "The check `make test` failed after the last iteration (exit code 1)") && strstr(pr, "FAIL x")
          && strstr(pr, "end your reply with a line containing only LOOP_DONE."));
    free(pr); loop_core_free(&pc);
    LoopCore pu = { .kind = LCK_UPER, .stage = 3, .iter = 4, .last_check_code = -1 };
    pr = loop_core_prompt(&pu, "g", NULL);
    CHECK(!strncmp(pr, "Stage 3 of 4: Execute (iteration 4).", 36));
    free(pr);
    const char *tk[] = { "#1 login broken", "#2 slow page" };
    LoopCore pt = { .kind = LCK_TRIAGE, .iter = 1, .ntickets = 2 };
    pr = loop_core_prompt(&pt, NULL, tk);
    CHECK(strstr(pr, "Triage these tickets") && strstr(pr, "#1 login broken") && strstr(pr, "#2 slow page"));
    free(pr);
}

static int bc_status(void *ctx, const char *uid) { (void)ctx; return !strcmp(uid, "t1") ? 1 : !strcmp(uid, "t2") ? 2 : !strcmp(uid, "gone") ? 3 : 0; }
static void test_board_core(void)
{
    cJSON *bl = NULL;   /* the backlog */
    cJSON *c1 = backlog_add(&bl, "Fix the login", "/p/app");
    cJSON_AddNumberToObject(c1, "issue", 42);
    cJSON_AddStringToObject(backlog_add(&bl, "Linear one", "/p/app"), "linear", "ENG-7");
    backlog_add(&bl, "Third", "/p/other");
    CHECK(cJSON_GetArraySize(bl) == 3 && backlog_has_issue(bl, 42) && !backlog_has_issue(bl, 43) && backlog_has_linear(bl, "ENG-7") && !backlog_has_linear(bl, "ENG-8"));
    CHECK(backlog_edit(bl, 2, "Third, better") && !backlog_edit(bl, 9, "x") && !backlog_edit(bl, 0, ""));
    BacklogCard bc;
    CHECK(backlog_take(bl, 0, &bc) && !strcmp(bc.text, "Fix the login") && !strcmp(bc.folder, "/p/app") && bc.issue == 42 && !bc.linear[0] && cJSON_GetArraySize(bl) == 2);
    free(bc.text);
    CHECK(backlog_take(bl, 0, &bc) && bc.issue == 0 && !strcmp(bc.linear, "ENG-7"));
    free(bc.text);
    CHECK(!backlog_take(bl, 5, &bc) && backlog_remove(bl, 0) && cJSON_GetArraySize(bl) == 0 && !backlog_remove(bl, 0));
    cJSON_Delete(bl);

    BoardThread th[40];   /* newest first; the Done ones from the last week, 30 at most */
    long long now = 1000000000;
    int n = 0;
    th[n++] = (BoardThread){ 1, BC_WORKING, now - 100 };
    th[n++] = (BoardThread){ 2, BC_DONE, now - 8 * 86400 };   /* too old */
    th[n++] = (BoardThread){ 3, BC_REVIEW, now - 10 };
    for (int i = 0; i < 32; i++) th[n++] = (BoardThread){ 10 + i, BC_DONE, now - 1000 - i };
    int k = board_pick_threads(th, n, now);
    int dn = 0, old = 0;
    for (int i = 0; i < k; i++) { dn += th[i].col == BC_DONE; old += th[i].id == 2; }
    CHECK(k == 32 && th[0].id == 3 && th[1].id == 1 && dn == 30 && !old);

    const char *why;   /* moving a card: what it does, or why not */
    CHECK(board_move_rule(BK_BACKLOG, BC_BACKLOG, BC_WORKING, &why) == BM_START && board_move_rule(BK_BACKLOG, BC_BACKLOG, BC_QUEUED, &why) == BM_START);
    CHECK(board_move_rule(BK_BACKLOG, BC_BACKLOG, BC_DONE, &why) == BM_REFUSE && strstr(why, "Drag a backlog card to Queued or Working"));
    CHECK(board_move_rule(BK_THREAD, BC_WORKING, BC_REVIEW, &why) == BM_REVIEW && board_move_rule(BK_THREAD, BC_REVIEW, BC_DONE, &why) == BM_DONE);
    CHECK(board_move_rule(BK_THREAD, BC_DONE, BC_WORKING, &why) == BM_REFUSE && strstr(why, "follow the threads themselves"));
    CHECK(board_move_rule(BK_QUEUED, BC_QUEUED, BC_WORKING, &why) == BM_REFUSE && strstr(why, "start on their own"));
    CHECK(board_move_rule(BK_THREAD, BC_DONE, BC_DONE, &why) == BM_NOTHING && board_move_rule(BK_THREAD, BC_DONE, 9, &why) == BM_REFUSE);
    CHECK(!strcmp(board_col_name(BC_NEEDS), "Needs you") && !strcmp(board_col_name(9), ""));

    BatchCore b = { 0 };   /* the task batch */
    CHECK(batch_core_set_lines(&b, "- one\n* two\r\n\n   three  \n") == 3 && !strcmp(b.tasks[0].text, "one") && !strcmp(b.tasks[1].text, "two") && !strcmp(b.tasks[2].text, "three"));
    b.parallel = 2;
    CHECK(batch_core_next(&b) == -1);   /* not active yet */
    b.active = 1;
    int i0 = batch_core_next(&b);
    batch_core_started(&b, i0, "t1");
    int i1 = batch_core_next(&b);
    batch_core_started(&b, i1, "run");
    CHECK(i0 == 0 && i1 == 1 && batch_core_next(&b) == -1 && batch_core_running(&b) == 2);   /* two at a time */
    batch_core_reap(&b, bc_status, NULL);
    CHECK(b.tasks[0].state == BT_DONE && b.tasks[1].state == BT_RUNNING && batch_core_next(&b) == 2);   /* a slot freed */
    cJSON *saved = batch_core_to_json(&b);
    BatchCore r = { 0 };
    CHECK(batch_core_from_json(&r, saved) == 1 && r.held && r.active && r.parallel == 2 && r.n == 3 && r.tasks[1].state == BT_STOPPED && !strcmp(r.tasks[0].uid, "t1")
          && batch_core_next(&r) == -1);   /* back after a restart: held, the running one stopped */
    r.held = 0;
    CHECK(batch_core_next(&r) == 2);
    cJSON_Delete(saved);
    batch_core_start_failed(&b, 2);
    snprintf(b.tasks[1].uid, sizeof b.tasks[1].uid, "t2");
    batch_core_reap(&b, bc_status, NULL);
    int d, f;
    CHECK(batch_core_finish(&b, &d, &f) == 1 && d == 1 && f == 2 && !b.active && batch_core_finish(&b, &d, &f) == 0 && !batch_core_to_json(&b));
    batch_core_clear(&r);
    batch_core_set_lines(&r, "a\nb");
    r.active = 1;
    batch_core_stop(&r);
    CHECK(r.tasks[0].state == BT_STOPPED && batch_core_next(&r) == -1 && batch_core_finish(&r, &d, &f) == 1);   /* stopped: nothing new starts */
    batch_core_clear(&r);
    batch_core_clear(&b);
}

static void test_race_core(void)
{
    int f, a, d;
    race_stats_parse(" 3 files changed, 12 insertions(+), 4 deletions(-)\n", "new.js\nnew.css\n", &f, &a, &d);
    CHECK(f == 5 && a == 12 && d == 4);   /* new files count too */
    race_stats_parse(" 1 file changed, 1 insertion(+)\n", "", &f, &a, &d);
    CHECK(f == 1 && a == 1 && d == 0);
    RaceAttempt at[3] = { { "Claude", "diff --git a/x b/x\n+1", "", 0 }, { "Codex", NULL, "y.js\n", 0 }, { "Grok", NULL, NULL, 1 } };
    char *pr = race_judge_prompt("Fix the login bug.", at, 3);
    CHECK(strstr(pr, "Your first line must be exactly \"WINNER: <number>\"") && strstr(pr, "The task:\nFix the login bug.") && strstr(pr, "--- Attempt 1 (Claude) ---")
          && strstr(pr, "--- Attempt 2 (Codex) ---\nNew files:\ny.js\n\nThe diff:\n(no changes)") && strstr(pr, "Attempt 3 (Grok): discarded."));
    free(pr);
    const char *why;
    CHECK(race_parse_winner("Let me compare them.\n**WINNER: 2**\nIt handles the edge case.", 3, &why) == 1 && !strncmp(why, "It handles", 10));
    CHECK(race_parse_winner("winner: 9\n", 3, &why) == -1 && race_parse_winner("I can't decide.", 3, &why) == -1);
    char m[300];
    race_commit_message("Codex", "say \"hi\"", m, sizeof m);
    CHECK(!strcmp(m, "Codex: say 'hi'"));
}

static void test_worktrees(void)   /* a real repository: two from one name, a merge back, dirty refused, removed */
{
    char dir[] = "/tmp/c3wt-XXXXXX";
    if (!mkdtemp(dir)) { CHECK(0); return; }
    char repo[200], cmd[2600], path[1100], path2[1100], br[96], br2[96], base[96], err[300], msg[700], p[1200];
    int code, conflict;
    snprintf(repo, sizeof repo, "%s/app", dir);
    snprintf(cmd, sizeof cmd, "mkdir -p %s && cd %s && git init -q -b main && git config user.email t@t && git config user.name T && echo v0 > a.txt && git add -A && git commit -qm i", repo, repo);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    CHECK(git_worktree_add(repo, "Fix login bug!", '/', 7, path, sizeof path, br, sizeof br, base, sizeof base, err, sizeof err));
    snprintf(p, sizeof p, "%s.worktrees/fix-login-bug", repo);
    CHECK(!strcmp(path, p) && !strcmp(br, "c3/fix-login-bug") && !strcmp(base, "main") && pl_exists(path));   /* beside the repository */
    CHECK(git_worktree_add(repo, "Fix login bug!", '/', 7, path2, sizeof path2, br2, sizeof br2, base, sizeof base, err, sizeof err) && !strcmp(br2, "c3/fix-login-bug-2"));   /* taken: numbered */
    snprintf(p, sizeof p, "%s/b.txt", path); pl_write_file(p, "new\n", 4);
    CHECK(git_is_dirty(path));
    snprintf(cmd, sizeof cmd, "cd %s && git add -A && git -c user.name=t -c user.email=t@t commit -qm b", path);
    free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
    CHECK(!git_is_dirty(path) && git_worktree_merge(repo, br, msg, sizeof msg, &conflict) && !strcmp(msg, "Merged c3/fix-login-bug into main."));
    snprintf(p, sizeof p, "%s/b.txt", repo);
    CHECK(pl_exists(p));   /* in the main working copy now */
    git_worktree_remove(repo, path2, br2, 1);
    snprintf(cmd, sizeof cmd, "cd %s && git branch --list c3/fix-login-bug-2", repo);
    char *o = pl_run(cmd, NULL, NULL, 4096, 20000, &code);
    CHECK(!pl_exists(path2) && o && !*o);   /* folder and branch gone */
    free(o);
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
}

/* ---- usage limits and retries (roadmap 42) ---- */
static char g_al_said[600], g_al_retry[300]; static int g_al_n, g_al_say, g_al_state, g_al_retry_n;
static void al_sink_limit(void *c, const AgentLimit *l, int say) { (void)c; g_al_n++; g_al_say = say; g_al_state = l->state; if (say) al_words(l, 1764000000LL, g_al_said, sizeof g_al_said); }
static void al_sink_retry(void *c, const char *line) { (void)c; g_al_retry_n++; snprintf(g_al_retry, sizeof g_al_retry, "%s", line ? line : "(none)"); }
static void test_agent_limits(void)
{
    setenv("TZ", "UTC", 1); tzset();
    long long now = 1764000000LL;   /* 2025-11-24 16:00 UTC */
    cJSON *j = cJSON_Parse("{\"status\":\"rejected\",\"rateLimitType\":\"five_hour\",\"resetsAt\":1764007800,\"utilization\":1.0}");
    AgentLimit l; char w[300];
    CHECK(al_from_claude(j, &l) && l.state == AL_REACHED && l.used == 100 && l.resets == 1764007800LL && !strcmp(l.which, "5-hour limit"));
    al_words(&l, now, w, sizeof w);
    CHECK(!strcmp(w, "Claude's 5-hour limit is reached, so it can't go on until then. It resets at 18:10 (in 2 h 10 min)."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"status\":\"allowed_warning\",\"rateLimitType\":\"seven_day\",\"resetsAt\":1764320400000,\"utilization\":0.85}");   /* (milliseconds) */
    CHECK(al_from_claude(j, &l) && l.state == AL_WARNING && l.used == 85);
    al_words(&l, now, w, sizeof w);
    CHECK(!strcmp(w, "Claude has used 85% of its weekly limit. It resets on Fri 28 Nov at 09:00."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"status\":\"rejected\",\"rateLimitType\":\"five_hour\",\"isUsingOverage\":true}");
    CHECK(al_from_claude(j, &l) && l.state == AL_WARNING && l.extra);
    al_words(&l, now, w, sizeof w);
    CHECK(!strcmp(w, "Claude's 5-hour limit is reached; it goes on with extra usage, which costs."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"status\":\"allowed\"}");
    CHECK(al_from_claude(j, &l) && l.state == AL_FINE);
    al_words(&l, now, w, sizeof w);
    CHECK(!w[0]);
    cJSON_Delete(j);
    /* Codex: its windows, by their length; 80% a warning, 100% reached */
    AgentLimit c[2];
    j = cJSON_Parse("{\"primary\":{\"usedPercent\":100,\"windowDurationMins\":300,\"resetsAt\":1764003600},\"secondary\":{\"usedPercent\":82,\"windowDurationMins\":10080,\"resetsAt\":1764500000},\"rateLimitReachedType\":\"rate_limit_reached\"}");
    CHECK(al_from_codex(j, c) == 2 && c[0].state == AL_REACHED && !strcmp(c[0].which, "5-hour limit") && c[1].state == AL_WARNING && !strcmp(c[1].which, "weekly limit"));
    al_words(&c[0], now, w, sizeof w);
    CHECK(!strcmp(w, "Codex's 5-hour limit is reached, so it can't go on until then. It resets at 17:00 (in 1 h)."));
    cJSON_Delete(j);
    /* said once per limit, state and window */
    AlMemo m; memset(&m, 0, sizeof m);
    CHECK(al_should_say(&m, &c[1]) && !al_should_say(&m, &c[1]) && al_should_say(&m, &c[0]));
    c[1].resets += 7 * 86400;   /* the next window */
    CHECK(al_should_say(&m, &c[1]));
    /* retries */
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"api_retry\",\"attempt\":2,\"max_retries\":10,\"retry_delay_ms\":8000,\"error_status\":529,\"error\":\"overloaded\"}");
    char *r = al_retry_claude(j);
    CHECK(r && !strcmp(r, "Retrying, 2 of 10, in 8s: the API is overloaded (529)."));
    free(r); cJSON_Delete(j);
    j = cJSON_Parse("{\"attempt\":1,\"max_retries\":10,\"retry_delay_ms\":500,\"error_status\":null,\"error\":\"unknown\",\"no_response\":{\"waited_ms\":45000,\"retry_wait_ms\":500}}");
    r = al_retry_claude(j);
    CHECK(r && !strcmp(r, "Retrying, 1 of 10, in a moment: the API didn't answer for 45s."));
    free(r); cJSON_Delete(j);
    j = cJSON_Parse("{\"error\":{\"message\":\"stream disconnected\",\"codexErrorInfo\":\"serverOverloaded\"},\"willRetry\":true,\"threadId\":\"t\",\"turnId\":\"u\"}");
    r = al_retry_codex(j);
    CHECK(r && !strcmp(r, "Retrying: the API is overloaded."));
    free(r); cJSON_Delete(j);
    j = cJSON_Parse("{\"error\":{\"message\":\"bad\"},\"willRetry\":false}");
    CHECK(!al_retry_codex(j));
    cJSON_Delete(j);
    /* from the engine: Claude's, then Codex's */
    Turn tn; TurnSink sk = ts_sink(); sk.limit = al_sink_limit; sk.retry = al_sink_retry;
    g_al_n = g_al_retry_n = 0; g_al_said[0] = g_al_retry[0] = 0;
    turn_init(&tn, TK_CLAUDE, "/w", NULL, NULL, NULL, sk);
    turn_opened(&tn);
    turn_send(&tn, "go");
    const char *rl = "{\"type\":\"rate_limit_event\",\"rate_limit_info\":{\"status\":\"allowed_warning\",\"rateLimitType\":\"five_hour\",\"resetsAt\":1764007800,\"utilization\":0.9},\"uuid\":\"u\",\"session_id\":\"s\"}";
    turn_line(&tn, rl);
    CHECK(g_al_n == 1 && g_al_say && g_al_state == AL_WARNING && strstr(g_al_said, "Claude has used 90% of its 5-hour limit."));
    turn_line(&tn, rl);
    CHECK(g_al_n == 2 && !g_al_say);   /* told once */
    turn_line(&tn, "{\"type\":\"system\",\"subtype\":\"api_retry\",\"attempt\":1,\"max_retries\":10,\"retry_delay_ms\":2000,\"error_status\":500,\"error\":\"server_error\"}");
    CHECK(g_al_retry_n == 1 && !strcmp(g_al_retry, "Retrying, 1 of 10, in 2s: the API had an error (500)."));
    turn_line(&tn, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Back.\"}]}}");
    CHECK(g_al_retry_n == 2 && !strcmp(g_al_retry, "(none)"));   /* moving again: the line goes */
    turn_line(&tn, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"More.\"}]}}");
    CHECK(g_al_retry_n == 2);
    turn_free(&tn);
    g_al_n = g_al_retry_n = 0;
    turn_init(&tn, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&tn);
    turn_line(&tn, "{\"method\":\"account/rateLimits/updated\",\"params\":{\"rateLimits\":{\"primary\":{\"usedPercent\":100,\"windowDurationMins\":300,\"resetsAt\":1764003600},\"secondary\":{\"usedPercent\":10,\"windowDurationMins\":10080}}}}");
    CHECK(g_al_n == 2 && strstr(g_al_said, "Codex's 5-hour limit is reached"));
    turn_line(&tn, "{\"method\":\"error\",\"params\":{\"error\":{\"message\":\"Reconnecting... 2/5\"},\"willRetry\":true,\"threadId\":\"t\",\"turnId\":\"u\"}}");
    CHECK(g_al_retry_n == 1 && !strcmp(g_al_retry, "Retrying: Reconnecting... 2/5."));
    turn_free(&tn);
    unsetenv("TZ"); tzset();
}

/* ---- what was refused or switched (roadmap 43) ---- */
static char g_as_text[800]; static int g_as_kind, g_as_n;
static void as_sink(void *c, int kind, const char *text) { (void)c; g_as_n++; g_as_kind = kind; snprintf(g_as_text, sizeof g_as_text, "%s", text); }
static char g_as_trace[20000];
static void as_trace(void *c, const char *j) { (void)c; snprintf(g_as_trace, sizeof g_as_trace, "%s", j); }
static char g_steerf[400];
static void ts_steerf(void *c, const char *text, const char *why) { (void)c; snprintf(g_steerf, sizeof g_steerf, "%s | %s", text, why ? why : ""); }
static void test_send_background(void)   /* roadmap 95: what runs in the foreground, sent to the background, as Claude Code 2.1.336 takes it */
{
    char *r = cs_background_tasks("toolu_1");
    CHECK(r && strstr(r, "\"request_id\":\"c3-bg\"") && strstr(r, "\"subtype\":\"background_tasks\"") && strstr(r, "\"tool_use_id\":\"toolu_1\""));
    free(r);
    r = cs_background_tasks(NULL);   /* (all of them, as Ctrl+B) */
    CHECK(r && strstr(r, "\"background_tasks\"") && !strstr(r, "tool_use_id"));
    free(r);
    CHECK(cs_background_answer("{\"backgrounded\":true}") && !cs_background_answer("{\"backgrounded\":false}") && cs_background_answer("{}"));
    Turn ft;
    TurnSink fs = ts_sink();
    fs.said = as_sink;
    turn_init(&ft, TK_CLAUDE, "/w", "default", NULL, NULL, fs);
    turn_send(&ft, "run the tests");
    g_tw[0] = g_te[0] = 0; g_as_n = 0;
    CHECK(!turn_foreground(&ft) && !turn_background(&ft, NULL));   /* (nothing in the foreground) */
    turn_line(&ft, "{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"bgx\",\"tool_use_id\":\"toolu_9\",\"description\":\"Run the full test suite\",\"task_type\":\"local_bash\",\"is_backgrounded\":false}");
    turn_line(&ft, "{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"bgy\",\"tool_use_id\":\"toolu_8\",\"description\":\"Watch the logs\",\"task_type\":\"local_bash\",\"is_backgrounded\":true}");
    const AtTask *f = turn_foreground(&ft);
    CHECK(f && !strcmp(f->id, "bgx"));
    CHECK(!turn_background(&ft, "bgy") && !g_tw[0]);   /* (already in the background) */
    CHECK(turn_background(&ft, NULL) && strstr(g_tw, "\"background_tasks\"") && strstr(g_tw, "\"tool_use_id\":\"toolu_9\""));
    turn_line(&ft, "{\"type\":\"system\",\"subtype\":\"task_updated\",\"task_id\":\"bgx\",\"patch\":{\"is_backgrounded\":true}}");
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-bg\",\"response\":{\"backgrounded\":true}}}");
    CHECK(g_as_n == 1 && g_as_kind == AS_NOTICE && !strcmp(g_as_text, "Sent to the background: Run the full test suite. Claude Code goes on."));
    CHECK(!turn_foreground(&ft) && ft.tasks.t[0].background);   /* (one of its background tasks now) */
    turn_line(&ft, "{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"bgz\",\"tool_use_id\":\"toolu_7\",\"description\":\"Build it\",\"task_type\":\"local_bash\",\"is_backgrounded\":false}");
    CHECK(turn_background(&ft, "bgz"));
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-bg\",\"response\":{\"backgrounded\":false}}}");
    CHECK(!strcmp(g_as_text, "It had already finished, so it wasn't sent to the background: Build it."));
    CHECK(turn_background(&ft, "bgz"));
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-bg\",\"error\":\"background_tasks is not supported in this context\"}}");
    CHECK(strstr(g_te, "error It wasn't sent to the background: background_tasks is not supported in this context"));
    turn_free(&ft);
    turn_init(&ft, TK_CODEX, "/w", "default", NULL, NULL, fs);   /* (Claude Code's alone) */
    CHECK(!turn_foreground(&ft) && !turn_background(&ft, NULL));
    turn_free(&ft);
}

static void test_claude_status(void)   /* roadmap 96: Claude Code's own /status, as 2.1.336 answers get_status */
{
    char *r = cs_status();
    CHECK(r && strstr(r, "\"request_id\":\"c3-st\"") && strstr(r, "\"subtype\":\"get_status\""));
    free(r);
    char *x = cs_status_text("{\"sections\":[{\"title\":\"Session\",\"rows\":[{\"label\":\"Version\",\"value\":\"2.1.336\"},{\"label\":\"Login method\",\"value\":\"Claude API account\"}]},{\"title\":\"Environment\",\"rows\":[{\"label\":\"Model\",\"value\":\"claude-haiku-4-5\"},{\"value\":\"A row on its own.\"},{\"label\":\"No value\"}]}]}");
    CHECK(x && !strcmp(x, "Claude Code's status\n\nSession\nVersion: 2.1.336\nLogin method: Claude API account\n\nEnvironment\nModel: claude-haiku-4-5\nA row on its own."));
    free(x);
    CHECK(!cs_status_text("{\"sections\":[]}") && !cs_status_text("{}") && !cs_status_text(NULL) && !cs_status_text("not json"));
    Turn ft;
    TurnSink fs = ts_sink();
    fs.said = as_sink;
    turn_init(&ft, TK_CLAUDE, "/w", "default", NULL, NULL, fs);
    turn_opened(&ft);
    g_tw[0] = g_te[0] = 0; g_as_n = 0;
    CHECK(turn_status(&ft) && strstr(g_tw, "\"get_status\""));
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-st\",\"response\":{\"sections\":[{\"title\":\"Session\",\"rows\":[{\"label\":\"Version\",\"value\":\"2.1.336\"}]}]}}}");
    CHECK(g_as_n == 1 && g_as_kind == AS_LOCAL && !strcmp(g_as_text, "Claude Code's status\n\nSession\nVersion: 2.1.336"));
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-st\",\"error\":\"Status is unavailable right now\"}}");
    CHECK(g_as_n == 1 && strstr(g_te, "error Claude Code's status wasn't read: Status is unavailable right now"));
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-st\",\"response\":{\"sections\":[]}}}");
    CHECK(strstr(g_te, "error Claude Code's status wasn't read: it said nothing."));
    turn_free(&ft);
    turn_init(&ft, TK_CODEX, "/w", "default", NULL, NULL, fs);   /* (Claude Code's alone) */
    CHECK(!turn_status(&ft));
    turn_free(&ft);
}

static int g_cwd_what = -9; static char g_cwd_f[300];
static void cwd_sink(void *c, int what, const char *f) { (void)c; g_cwd_what = what; snprintf(g_cwd_f, sizeof g_cwd_f, "%s", f ? f : ""); }

static void test_claude_cd(void)   /* roadmap 97: Claude Code's own /cd, as 2.1.336 answers set_cwd */
{
    char *r = cs_set_cwd("/p/b", NULL);
    CHECK(r && strstr(r, "\"request_id\":\"c3-cd\"") && strstr(r, "\"subtype\":\"set_cwd\"") && strstr(r, "\"path\":\"/p/b\"") && !strstr(r, "trust"));
    free(r);
    r = cs_set_cwd("/p/b", "/real/b");
    CHECK(r && strstr(r, "\"trust_accepted\":true") && strstr(r, "\"trusted_directory\":\"/real/b\""));
    free(r);
    char o[200];
    CHECK(cs_cwd_answer("{\"status\":\"ok\",\"cwd\":\"/real/b\",\"changed\":true,\"transcript_relocated\":true}", o, sizeof o) == CWD_MOVED && !strcmp(o, "/real/b"));
    CHECK(cs_cwd_answer("{\"status\":\"ok\",\"cwd\":\"/real/a\",\"changed\":false}", o, sizeof o) == CWD_SAME && !strcmp(o, "/real/a"));
    CHECK(cs_cwd_answer("{\"status\":\"needs_trust\",\"directory\":\"/real/u\"}", o, sizeof o) == CWD_TRUST && !strcmp(o, "/real/u"));
    CHECK(cs_cwd_answer("{\"status\":\"rejected\",\"reason\":\"not_found\",\"message\":\"Couldn't find a directory at /x.\"}", o, sizeof o) == CWD_REFUSED && !strcmp(o, "Couldn't find a directory at /x."));
    CHECK(cs_cwd_answer("{\"status\":\"rejected\",\"reason\":\"blocked_by_rule\"}", o, sizeof o) == CWD_REFUSED && !strcmp(o, "blocked_by_rule"));
    CHECK(cs_cwd_answer("not json", o, sizeof o) == CWD_REFUSED);
    Turn ft;
    TurnSink fs = ts_sink();
    fs.said = as_sink;
    fs.cwd = cwd_sink;
    turn_init(&ft, TK_CLAUDE, "/w", "default", NULL, NULL, fs);
    turn_opened(&ft);
    g_tw[0] = g_te[0] = 0; g_as_n = 0; g_cwd_what = -9;
    CHECK(!turn_set_cwd(&ft, "", NULL));
    CHECK(turn_set_cwd(&ft, "/p/b", NULL) && strstr(g_tw, "\"set_cwd\""));
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-cd\",\"response\":{\"status\":\"ok\",\"cwd\":\"/real/b\",\"changed\":true,\"transcript_relocated\":true}}}");
    CHECK(g_as_n == 1 && g_as_kind == AS_NOTICE && !strcmp(g_as_text, "Claude Code moved to /real/b.") && g_cwd_what == CWD_MOVED && !strcmp(g_cwd_f, "/real/b") && !strcmp(ft.folder, "/real/b"));
    g_cwd_what = -9;
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-cd\",\"response\":{\"status\":\"ok\",\"cwd\":\"/real/b\",\"changed\":false}}}");
    CHECK(g_as_n == 2 && !strcmp(g_as_text, "Claude Code is in /real/b already.") && g_cwd_what == -9);
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-cd\",\"response\":{\"status\":\"needs_trust\",\"directory\":\"/real/u\"}}}");
    CHECK(g_as_n == 2 && g_cwd_what == CWD_TRUST && !strcmp(g_cwd_f, "/real/u") && !strcmp(ft.folder, "/real/b"));
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-cd\",\"response\":{\"status\":\"rejected\",\"reason\":\"busy\",\"message\":\"A turn is in progress.\"}}}");
    CHECK(strstr(g_te, "error Claude Code didn't move: A turn is in progress."));
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-cd\",\"error\":\"set_cwd: request rejected\"}}");
    CHECK(strstr(g_te, "error Claude Code didn't move: set_cwd: request rejected"));
    turn_free(&ft);
    fs.cwd = NULL;   /* a front end that can't ask: said, nothing moves */
    turn_init(&ft, TK_CLAUDE, "/w", "default", NULL, NULL, fs);
    turn_opened(&ft);
    g_te[0] = 0;
    CHECK(turn_set_cwd(&ft, "/p/u", NULL));
    turn_line(&ft, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-cd\",\"response\":{\"status\":\"needs_trust\",\"directory\":\"/real/u\"}}}");
    CHECK(strstr(g_te, "error Claude Code didn't move: it hasn't been trusted in /real/u."));
    turn_free(&ft);
    turn_init(&ft, TK_CODEX, "/w", "default", NULL, NULL, fs);   /* (Claude Code's alone) */
    CHECK(!turn_set_cwd(&ft, "/p/b", NULL));
    turn_free(&ft);
}

static void test_steer(void)   /* roadmap 61: a message while it works, as Claude Code's SDK types and Codex's turn/steer say */
{
    char *l = cs_user_message_next("use port 8080", "s1", NULL);
    CHECK(l && strstr(l, "\"content\":\"use port 8080\"") && strstr(l, "\"priority\":\"next\"") && strstr(l, "\"session_id\":\"s1\"") && !strstr(l, "uuid"));
    free(l);
    Turn t;
    TurnSink sk = ts_sink();
    sk.steer_failed = ts_steerf;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&t);
    CHECK(!turn_steer(&t, "x"));   /* not working: send it as the next one */
    turn_send(&t, "go");
    g_tw[0] = 0;
    CHECK(turn_steer(&t, "use port 8080") && strstr(g_tw, "\"priority\":\"next\""));
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    turn_send(&t, "go");
    { char ts[200]; snprintf(ts, sizeof ts, "{\"id\":%d,\"result\":{\"turn\":{\"id\":\"turn_7\",\"status\":\"inProgress\"}}}", t.cx.rpc_turn); turn_line(&t, ts); }
    g_tw[0] = 0;
    CHECK(turn_steer(&t, "also the docs") && strstr(g_tw, "\"method\":\"turn/steer\"") && strstr(g_tw, "\"expectedTurnId\":\"turn_7\"") && strstr(g_tw, "\"threadId\":\"th_1\"") && strstr(g_tw, "\"text\":\"also the docs\""));
    CHECK(!turn_steer(&t, "and more"));   /* (one at a time, until it answers) */
    char resp[200];
    snprintf(resp, sizeof resp, "{\"id\":%d,\"error\":{\"code\":-32600,\"message\":\"no active turn to steer\"}}", t.steer_rid);
    g_steerf[0] = 0;
    turn_line(&t, resp);
    CHECK(!strcmp(g_steerf, "also the docs | no active turn to steer") && !t.steer_rid);
    turn_free(&t);
    turn_init(&t, TK_ACP, "/w", NULL, NULL, NULL, sk);
    CHECK(!turn_steer(&t, "x"));
    turn_free(&t);
}

static char g_sst[2000]; static int g_sst_n;
static void ts_sst(void *c, int what, const char *text) { (void)c; g_sst_n++; size_t L = strlen(g_sst); snprintf(g_sst + L, sizeof g_sst - L, "%d:%s;", what, text ? text : ""); }
static void wait_uuid(const char *w, char *u)   /* the uuid the last line written gave its message */
{
    const char *q = strstr(w, "\"uuid\":\""); u[0] = 0;
    if (q) { q += 8; int k = 0; while (*q && *q != '"' && k < 39) u[k++] = *q++; u[k] = 0; }
}
static char g_fst[400]; static int g_fst_n;
static void ts_fst(void *c, int on, const char *state, const char *reason) { (void)c; size_t L = strlen(g_fst); snprintf(g_fst + L, sizeof g_fst - L, "%d:%s:%s;", on, state, reason ? reason : "-"); g_fst_n++; }
static void test_fast(void)   /* roadmap 89: Fast, chosen for a thread, as Claude Code 2.1.334 and Codex 0.173.0 say it */
{
    char st[16], why[32], w[400];
    CHECK(fast_choice_valid(FAST_AGENT) && fast_choice_valid(FAST_ON) && fast_choice_valid(FAST_OFF) && !fast_choice_valid(3) && !fast_choice_valid(-1));
    CHECK(!strcmp(fast_claude_settings(FAST_ON), "\"fastMode\":true") && !*fast_claude_settings(FAST_OFF) && !*fast_claude_settings(FAST_AGENT));
    CHECK(!strcmp(fast_codex_tier(FAST_ON), "priority") && !strcmp(fast_codex_tier(FAST_OFF), "default") && !fast_codex_tier(FAST_AGENT));
    CHECK(fast_codex_is_fast("priority") && fast_codex_is_fast("fast") && !fast_codex_is_fast("default") && !fast_codex_is_fast("") && !fast_codex_is_fast(NULL));
    CHECK(fast_from_claude("{\"type\":\"result\",\"subtype\":\"success\",\"fast_mode_state\":\"off\",\"fast_mode_disabled_reason\":\"extra_usage_disabled\",\"usage\":{\"speed\":\"standard\"}}", st, sizeof st, why, sizeof why) && !strcmp(st, "off") && !strcmp(why, "extra_usage_disabled"));
    CHECK(fast_from_claude("{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-init\",\"response\":{\"commands\":[],\"fast_mode_state\":\"on\"}}}", st, sizeof st, why, sizeof why) && !strcmp(st, "on") && !why[0]);
    CHECK(!fast_from_claude("{\"type\":\"result\"}", st, sizeof st, why, sizeof why) && !fast_from_claude(NULL, st, sizeof st, why, sizeof why) && !fast_from_claude("{\"fast_mode_state\":", st, sizeof st, why, sizeof why));
    fast_reason_words("extra_usage_disabled", w, sizeof w); CHECK(!strcmp(w, "it needs usage credits on your account"));
    fast_reason_words("model_not_allowed", w, sizeof w); CHECK(strstr(w, "this model doesn't have it") != NULL);
    fast_reason_words("something_new", w, sizeof w); CHECK(!strcmp(w, "Claude Code says \"something_new\""));
    fast_reason_words("", w, sizeof w); CHECK(!strcmp(w, "Claude Code didn't say why"));
    fast_state_words(0, FAST_ON, 1, "on", "", NULL, w, sizeof w); CHECK(!strcmp(w, "Fast is on: Claude Code runs in fast mode."));
    fast_state_words(0, FAST_ON, 0, "off", "extra_usage_disabled", NULL, w, sizeof w); CHECK(!strcmp(w, "Fast isn't on: it needs usage credits on your account. Claude Code runs at standard speed."));
    fast_state_words(0, FAST_ON, 0, "cooldown", "", NULL, w, sizeof w); CHECK(!strncmp(w, "Fast is paused:", 15));
    fast_state_words(0, FAST_AGENT, 0, "off", "sdk_opt_in_required", NULL, w, sizeof w); CHECK(!w[0]);   /* (not chosen: nothing to say) */
    fast_state_words(1, FAST_ON, 1, "priority", NULL, "2x speed, increased usage", w, sizeof w); CHECK(!strcmp(w, "Fast is on: Codex runs at its fast tier (2x speed, increased usage)."));
    fast_state_words(1, FAST_AGENT, 1, "priority", NULL, NULL, w, sizeof w); CHECK(!strcmp(w, "Codex runs this model at its fast tier by itself; Fast can turn it off."));
    fast_state_words(1, FAST_ON, 0, "", NULL, NULL, w, sizeof w); CHECK(!strncmp(w, "Fast isn't on: Codex's model has no fast tier", 45));
    fast_state_words(1, FAST_OFF, 0, "default", NULL, NULL, w, sizeof w); CHECK(!w[0]);
    fast_choice_words(0, FAST_ON, 1, 0, NULL, w, sizeof w); CHECK(!strcmp(w, "Fast is on for this thread. Claude Code's session resumes with it on your next message."));
    fast_choice_words(0, FAST_OFF, 1, 1, NULL, w, sizeof w); CHECK(!strcmp(w, "Fast is off for this thread. Claude Code's session resumes without it after this turn."));
    fast_choice_words(0, FAST_ON, 0, 0, NULL, w, sizeof w); CHECK(!strcmp(w, "Fast is on for this thread, from your next message."));
    fast_choice_words(1, FAST_ON, 1, 0, "1.5x speed", w, sizeof w); CHECK(!strcmp(w, "Fast is on for this thread, from your next message: 1.5x speed."));
    fast_choice_words(1, FAST_OFF, 1, 0, NULL, w, sizeof w); CHECK(!strcmp(w, "Fast is off for this thread: Codex runs at standard speed from your next message."));
    /* Claude Code's --settings, joined with the others' */
    char a[200], b[200];
    agent_cmd_join_settings(a, sizeof a, "\"sandbox\":{\"enabled\":true}", "\"autoCompactEnabled\":false");
    agent_cmd_join_settings(b, sizeof b, a, fast_claude_settings(FAST_ON));
    CHECK(!strcmp(b, "\"sandbox\":{\"enabled\":true},\"autoCompactEnabled\":false,\"fastMode\":true"));
    agent_cmd_join_settings(b, sizeof b, "", fast_claude_settings(FAST_ON)); CHECK(!strcmp(b, "\"fastMode\":true"));
    /* Codex: serviceTier asked for, and the tier that applies read back */
    CxConn c; memset(&c, 0, sizeof c);
    char *l = cx_turn_start(&c, "th", "hi"); CHECK(l && !strstr(l, "serviceTier")); free(l);
    snprintf(c.tier, sizeof c.tier, "priority");
    l = cx_turn_start(&c, "th", "hi"); CHECK(l && strstr(l, "\"serviceTier\":\"priority\"")); free(l);
    l = cx_thread_start_ex(&c, "/w", "on-request", "workspace-write", NULL, 0, NULL); CHECK(l && strstr(l, "\"serviceTier\":\"priority\"")); free(l);
    l = cx_thread_resume_cfg(&c, "th", NULL); CHECK(l && strstr(l, "\"serviceTier\":\"priority\"")); free(l);
    CxEvent ev[4]; char ln[300];
    snprintf(ln, sizeof ln, "{\"id\":%d,\"result\":{\"thread\":{\"id\":\"th1\"},\"model\":\"gpt-6-sol\",\"serviceTier\":\"priority\"}}", c.rpc_thread);
    int n = cx_parse(&c, ln, ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_THREAD && !strcmp(ev[0].tier, "priority")); cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"thread/settings/updated\",\"params\":{\"threadId\":\"th1\",\"threadSettings\":{\"serviceTier\":\"default\",\"model\":\"gpt-6-sol\"}}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_TIER && !strcmp(ev[0].tier, "default")); cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"thread/settings/updated\",\"params\":{\"threadId\":\"th1\",\"threadSettings\":{\"serviceTier\":null}}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_TIER && !ev[0].tier[0]); cx_free(ev, n);
    /* the engine: said to the front end when it changes, and again for a new session or a new choice */
    Turn t;
    TurnSink sk = ts_sink();
    sk.fast_state = ts_fst;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    TurnOpts o = { .fast = FAST_ON };
    turn_set_options(&t, &o);
    turn_opened(&t);
    g_fst[0] = 0; g_fst_n = 0;
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-init\",\"response\":{\"commands\":[],\"fast_mode_state\":\"off\",\"fast_mode_disabled_reason\":\"pending\"}}}");
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"duration_ms\":5,\"total_cost_usd\":0,\"fast_mode_state\":\"off\",\"fast_mode_disabled_reason\":\"pending\"}");
    CHECK(!strcmp(g_fst, "0:off:pending;") && g_fst_n == 1);   /* (once, while it's the same) */
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"duration_ms\":5,\"total_cost_usd\":0,\"fast_mode_state\":\"on\",\"usage\":{\"speed\":\"fast\"}}");
    CHECK(!strcmp(g_fst, "0:off:pending;1:on:;"));
    CHECK(turn_set_fast(&t, FAST_OFF) && !turn_set_fast(&t, 7));
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"duration_ms\":5,\"total_cost_usd\":0,\"fast_mode_state\":\"on\"}");
    CHECK(g_fst_n == 3);   /* (said again after a new choice) */
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_set_options(&t, &o);
    CHECK(!strcmp(t.cx.tier, "priority"));
    turn_opened(&t);
    CHECK(!strcmp(t.cx.tier, "priority"));   /* (kept through a new connection) */
    g_fst[0] = 0; g_fst_n = 0;
    turn_line(&t, "{\"method\":\"thread/settings/updated\",\"params\":{\"threadId\":\"th1\",\"threadSettings\":{\"serviceTier\":\"priority\"}}}");
    CHECK(!strcmp(g_fst, "1:priority:-;"));
    CHECK(turn_set_fast(&t, FAST_OFF) && !strcmp(t.cx.tier, "default"));
    CHECK(turn_set_fast(&t, FAST_AGENT) && !t.cx.tier[0]);
    turn_free(&t);
}

static void test_unsteer(void)   /* roadmap 88: a message sent while it works, taken back while it waits, as Claude Code 2.1.334 says */
{
    char *l = cs_user_message_next("x", "s1", "11111111-1111-4111-8111-111111111111");
    CHECK(l && strstr(l, "\"uuid\":\"11111111-1111-4111-8111-111111111111\"") && strstr(l, "\"priority\":\"next\""));
    free(l);
    l = cs_cancel_async("22222222-2222-4222-8222-222222222222");
    CHECK(l && strstr(l, "\"type\":\"control_request\"") && strstr(l, "\"request_id\":\"c3-unsteer\"") && strstr(l, "\"subtype\":\"cancel_async_message\"") && strstr(l, "\"message_uuid\":\"22222222-2222-4222-8222-222222222222\""));
    free(l);
    CHECK(cs_cancel_answer("{\"cancelled\":true,\"message_uuid\":\"a\"}") == 1 && cs_cancel_answer("{\"cancelled\":false}") == 0 && cs_cancel_answer(NULL) == 0);
    char u[64];
    CHECK(cs_lifecycle("{\"type\":\"command_lifecycle\",\"command_uuid\":\"abc\",\"state\":\"started\",\"uuid\":\"z\",\"session_id\":\"s\"}", u, sizeof u) == CS_LC_STARTED && !strcmp(u, "abc"));
    CHECK(cs_lifecycle("{\"type\":\"command_lifecycle\",\"command_uuid\":\"abc\",\"state\":\"queued\"}", u, sizeof u) == CS_LC_QUEUED);
    CHECK(cs_lifecycle("{\"type\":\"command_lifecycle\",\"command_uuid\":\"abc\",\"state\":\"cancelled\"}", u, sizeof u) == CS_LC_CANCELLED);
    CHECK(cs_lifecycle("{\"type\":\"command_lifecycle\",\"command_uuid\":\"abc\",\"state\":\"completed\"}", u, sizeof u) == CS_LC_COMPLETED);
    CHECK(!cs_lifecycle("{\"type\":\"system\",\"subtype\":\"status\"}", u, sizeof u) && !cs_lifecycle(NULL, u, sizeof u) && !cs_lifecycle("{\"type\":\"command_lifecycle\",\"state\":\"started\"}", u, sizeof u));
    Turn t;
    TurnSink sk = ts_sink();
    sk.steer_state = ts_sst;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&t);
    turn_send(&t, "go");
    CHECK(!turn_unsteer(&t) && turn_steer_waiting(&t) == 0);   /* (none waits) */
    char u1[40], u2[40], ln[300];
    g_tw[0] = 0; CHECK(turn_steer(&t, "first")); wait_uuid(g_tw, u1);
    g_tw[0] = 0; CHECK(turn_steer(&t, "second")); wait_uuid(g_tw, u2);
    CHECK(strlen(u1) == 36 && strlen(u2) == 36 && strcmp(u1, u2) && turn_steer_waiting(&t) == 2);
    g_sst[0] = 0; g_sst_n = 0;
    snprintf(ln, sizeof ln, "{\"type\":\"command_lifecycle\",\"command_uuid\":\"%s\",\"state\":\"queued\"}", u1); turn_line(&t, ln);
    CHECK(g_sst_n == 0 && turn_steer_waiting(&t) == 2);
    g_tw[0] = 0;
    CHECK(turn_unsteer(&t) && strstr(g_tw, "cancel_async_message") && strstr(g_tw, u2));   /* the last one */
    CHECK(!turn_unsteer(&t) && turn_steer_waiting(&t) == 1);   /* (one at a time) */
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-unsteer\",\"response\":{\"cancelled\":true}}}");
    CHECK(!strcmp(g_sst, "3:second;") && turn_steer_waiting(&t) == 1);
    g_sst[0] = 0;
    snprintf(ln, sizeof ln, "{\"type\":\"command_lifecycle\",\"command_uuid\":\"%s\",\"state\":\"started\"}", u1); turn_line(&t, ln);
    CHECK(!strcmp(g_sst, "2:first;") && turn_steer_waiting(&t) == 0 && !turn_unsteer(&t));   /* taken in */
    g_tw[0] = 0; CHECK(turn_steer(&t, "third")); wait_uuid(g_tw, u1);
    CHECK(turn_unsteer(&t));
    g_sst[0] = 0;
    snprintf(ln, sizeof ln, "{\"type\":\"command_lifecycle\",\"command_uuid\":\"%s\",\"state\":\"started\"}", u1); turn_line(&t, ln);
    CHECK(!g_sst[0]);   /* (being taken back: its answer says) */
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-unsteer\",\"response\":{\"cancelled\":false}}}");
    CHECK(!strcmp(g_sst, "4:third;") && turn_steer_waiting(&t) == 0);
    g_tw[0] = 0; CHECK(turn_steer(&t, "fourth"));
    CHECK(turn_unsteer(&t));
    g_sst[0] = 0;
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-unsteer\",\"error\":\"Unknown subtype\"}}");
    CHECK(!strcmp(g_sst, "5:Unknown subtype;") && turn_steer_waiting(&t) == 1);   /* (it still waits) */
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    CHECK(!turn_unsteer(&t));
    turn_free(&t);    char w[400];
    turn_steer_words(TS_STEER_TAKEN, "use port 8080\nand more", 0, w, sizeof w);
    CHECK(!strcmp(w, "Claude Code took in your message: use port 8080"));
    turn_steer_words(TS_STEER_BACK, "use port 8080", 1, w, sizeof w);
    CHECK(!strcmp(w, "Taken back: Claude Code hadn't taken it in, so it isn't part of the conversation. It's back in the message box: use port 8080"));
    turn_steer_words(TS_STEER_BACK, "use port 8080", 0, w, sizeof w);
    CHECK(!strcmp(w, "Taken back: Claude Code hadn't taken it in, so it isn't part of the conversation: use port 8080"));
    turn_steer_words(TS_STEER_LATE, "use port 8080", 0, w, sizeof w);
    CHECK(!strcmp(w, "Too late to take it back: Claude Code had just taken it in. use port 8080"));
    turn_steer_words(TS_STEER_FAILED, "Unknown subtype", 0, w, sizeof w);
    CHECK(!strcmp(w, "It wasn't taken back: Unknown subtype"));
}

static char g_sbxw[800]; static int g_sbx = -1, g_sbxn;
static void ts_sbx(void *c, int ws, const char *w) { (void)c; g_sbx = ws; g_sbxn++; snprintf(g_sbxw, sizeof g_sbxw, "%s", w); }
static void test_win_sandbox(void)   /* roadmap 64: Codex's sandbox on Windows, as its windowsSandbox/* requests say */
{
    CHECK(ws_status("ready") == WS_READY && ws_status("notConfigured") == WS_NOT_SET_UP && ws_status("updateRequired") == WS_UPDATE && ws_status("x") == WS_UNKNOWN && ws_status(NULL) == WS_UNKNOWN);
    char w[800];
    ws_thread_words(WS_NOT_SET_UP, w, sizeof w);
    CHECK(strstr(w, "Codex says its sandbox isn't set up on this computer.") && strstr(w, "keeps the commands Codex runs to the folders and network its mode allows") && strstr(w, "Set up Codex's sandbox"));
    ws_thread_words(WS_READY, w, sizeof w);
    CHECK(!w[0]);
    ws_doctor_words(WS_UNKNOWN, "unknown method", w, sizeof w);
    CHECK(!strcmp(w, "it couldn't say (unknown method)"));
    ws_setup_words(WS_SETUP_STARTED, 1, NULL, w, sizeof w);
    CHECK(!strcmp(w, "Setting up Codex's sandbox as an administrator: Windows asks you first."));
    ws_setup_words(WS_SETUP_FAILED, 1, "the UAC prompt was declined", w, sizeof w);
    CHECK(!strcmp(w, "Codex couldn't set up its sandbox: the UAC prompt was declined"));
    char *p = ws_setup_params(0, "C:\\w");
    CHECK(p && !strcmp(p, "{\"mode\":\"unelevated\",\"cwd\":\"C:\\\\w\"}"));
    free(p);
    Turn t;
    TurnSink sk = ts_sink();
    sk.sandbox = ts_sbx;
    TurnOpts o = { 0 };
    o.win_sandbox = 1;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_set_options(&t, &o);
    turn_opened(&t);
    CHECK(!turn_sandbox_setup(&t, 1));   /* (not initialized yet) */
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    g_tw[0] = 0;
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    CHECK(strstr(g_tw, "\"method\":\"windowsSandbox/readiness\"") && t.sbx_rid);
    char r[300];
    snprintf(r, sizeof r, "{\"id\":%d,\"result\":{\"status\":\"updateRequired\"}}", t.sbx_rid);
    g_sbx = -1; g_sbxn = 0;
    turn_line(&t, r);
    CHECK(g_sbx == WS_UPDATE && strstr(g_sbxw, "needs setting up again") && !t.sbx_rid);
    g_tw[0] = 0;
    CHECK(turn_sandbox_setup(&t, 1) && strstr(g_tw, "\"method\":\"windowsSandbox/setupStart\"") && strstr(g_tw, "\"mode\":\"elevated\"") && strstr(g_tw, "\"cwd\":\"/w\""));
    snprintf(r, sizeof r, "{\"id\":%d,\"result\":{\"started\":true}}", t.sbx_setup_rid);
    turn_line(&t, r);
    CHECK(g_sbx == WS_SETUP_STARTED && strstr(g_sbxw, "Windows asks you first"));
    turn_line(&t, "{\"method\":\"windowsSandbox/setupCompleted\",\"params\":{\"mode\":\"elevated\",\"success\":true,\"error\":null}}");
    CHECK(g_sbx == WS_SETUP_DONE && !strcmp(g_sbxw, "Codex's sandbox is set up."));
    turn_line(&t, "{\"method\":\"windowsSandbox/setupCompleted\",\"params\":{\"mode\":\"unelevated\",\"success\":false,\"error\":\"blocked by policy\"}}");
    CHECK(g_sbx == WS_SETUP_FAILED && !strcmp(g_sbxw, "Codex couldn't set up its sandbox: blocked by policy"));
    CHECK(turn_sandbox_setup(&t, 0));
    snprintf(r, sizeof r, "{\"id\":%d,\"error\":{\"code\":-32601,\"message\":\"method not found\"}}", t.sbx_setup_rid);
    turn_line(&t, r);
    CHECK(g_sbx == WS_SETUP_FAILED && strstr(g_sbxw, "method not found") && !t.sbx_setup_rid);
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);   /* not on Windows: not asked */
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    g_tw[0] = 0;
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    CHECK(!strstr(g_tw, "windowsSandbox") && !t.sbx_rid);
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);   /* ready: nothing to say; an old Codex that doesn't know it: nothing either */
    turn_set_options(&t, &o);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    snprintf(r, sizeof r, "{\"id\":%d,\"error\":{\"code\":-32601,\"message\":\"method not found\"}}", t.sbx_rid);
    g_sbx = -1;
    turn_line(&t, r);
    CHECK(g_sbx == -1 && !t.sbx_rid);
    turn_free(&t);
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    CHECK(!turn_sandbox_setup(&t, 0));
    turn_free(&t);
}

static char g_permj[4000]; static int g_permok = -1, g_permcx = -1;
static void ts_perms(void *c, int cx, int ok, const char *j) { (void)c; g_permcx = cx; g_permok = ok; snprintf(g_permj, sizeof g_permj, "%s", j); }
static void test_perm_rules(void)   /* roadmap 65: what the agent may do here, as list_permission_rules and config/read say */
{
    char *md = perms_claude_markdown("{\"state\":{\"rules\":["
        "{\"behavior\":\"allow\",\"source\":\"projectSettings\",\"rule\":\"Bash(npm run test:*)\",\"description\":{\"prefix\":\"Any Bash command starting with \",\"emphasis\":\"npm run test\"},\"editability\":\"persistent\"},"
        "{\"behavior\":\"deny\",\"source\":\"policySettings\",\"rule\":\"WebFetch\",\"editability\":\"readonly\"},"
        "{\"behavior\":\"allow\",\"source\":\"session\",\"rule\":\"Edit\",\"editability\":\"session\"},"
        "{\"behavior\":\"ask\",\"source\":\"userSettings\",\"rule\":\"Bash(git push:*)\",\"editability\":\"persistent\",\"notInEffect\":true}],"
        "\"workspaceDirectories\":[{\"path\":\"/w/lib\",\"source\":\"cliArg\"}],\"originalCwd\":\"/w\",\"managedOnly\":false,"
        "\"errors\":[{\"file\":\"/w/.claude/settings.json\",\"path\":\"permissions.allow\",\"message\":\"Expected array\"}]}}");
    CHECK(md && strstr(md, "**Claude Code has 4 rules here.** Its mode decides the rest.\n"));
    CHECK(md && strstr(md, "### Allowed without asking\n\n- `Bash(npm run test:*)`: Any Bash command starting with **npm run test** \xC2\xB7 the project's settings\n- `Edit` \xC2\xB7 this session, for this session only\n"));
    CHECK(md && strstr(md, "### Asks you first\n\n- `Bash(git push:*)` \xC2\xB7 your settings \xC2\xB7 **not in effect**") && strstr(md, "### Never allowed\n\n- `WebFetch` \xC2\xB7 your organization's managed settings, fixed\n"));
    CHECK(md && strstr(md, "### Folders it may use besides `/w`\n\n- `/w/lib` \xC2\xB7 its command line\n") && strstr(md, "- `/w/.claude/settings.json` (at `permissions.allow`): Expected array\n"));
    CHECK(md && strstr(md, "Asks you first") < strstr(md, "Never allowed") && strstr(md, "Allowed without asking") < strstr(md, "Asks you first"));
    free(md);
    md = perms_claude_markdown("{\"state\":{\"rules\":[],\"workspaceDirectories\":[],\"originalCwd\":\"/w\",\"managedOnly\":false}}");
    CHECK(md && strstr(md, "**Claude Code has no rules here**"));
    free(md);
    CHECK(!perms_claude_markdown("{}") && !perms_codex_markdown("{}", NULL, NULL) && !perms_claude_markdown(NULL));
    md = perms_codex_markdown("{\"config\":{\"approval_policy\":\"untrusted\",\"sandbox_mode\":\"workspace-write\",\"sandbox_workspace_write\":{\"writable_roots\":[\"/tmp/out\"],\"network_access\":true},\"approvals_reviewer\":\"auto_review\"},"
        "\"origins\":{\"approval_policy\":{\"name\":{\"type\":\"user\",\"file\":\"/h/.codex/config.toml\",\"profile\":null},\"version\":\"1\"},"
        "\"sandbox_mode\":{\"name\":{\"type\":\"project\",\"dotCodexFolder\":\"/w/.codex\"},\"version\":\"1\"},"
        "\"sandbox_workspace_write.network_access\":{\"name\":{\"type\":\"sessionFlags\"},\"version\":\"1\"}},\"layers\":null}", "on-request", "read-only");
    CHECK(md && strstr(md, "**This thread:** it asks when it needs more than its sandbox allows; its sandbox: reads only. That's c3code's mode for the thread, which wins over Codex's settings.\n"));
    CHECK(md && strstr(md, "- Asking: asks before running anything it doesn't know to be safe \xC2\xB7 set in your config (`/h/.codex/config.toml`)\n- Sandbox: writes in the project only \xC2\xB7 set in the project's `/w/.codex`\n"));
    CHECK(md && strstr(md, "- Folders it may also write in (when it writes in the project): `/tmp/out`\n- Network, from its sandbox: allowed \xC2\xB7 set in its command line\n") && strstr(md, "- Who answers its questions: a reviewer agent of its own, not you"));
    free(md);
    md = perms_codex_markdown("{\"config\":{},\"origins\":{}}", NULL, NULL);
    CHECK(md && strstr(md, "- Asking: not set (c3code's mode decides)") && strstr(md, "- Network, from its sandbox: not allowed (not set)") && !strstr(md, "Who answers"));
    free(md);
    char *l = cs_permission_rules();
    CHECK(l && !strcmp(l, "{\"type\":\"control_request\",\"request_id\":\"c3-perms\",\"request\":{\"subtype\":\"list_permission_rules\"}}"));
    free(l);
    Turn t;
    TurnSink sk = ts_sink();
    sk.permissions = ts_perms;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&t);
    CHECK(turn_permissions(&t));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-perms\",\"response\":{\"state\":{\"rules\":[]}}}}");
    CHECK(g_permok == 1 && g_permcx == 0 && strstr(g_permj, "\"rules\":[]"));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-perms\",\"error\":\"Unknown subtype\"}}");
    CHECK(g_permok == 0 && !strcmp(g_permj, "Unknown subtype"));
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    CHECK(!turn_permissions(&t));   /* (no thread yet) */
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    g_tw[0] = 0;
    CHECK(turn_permissions(&t) && strstr(g_tw, "\"method\":\"config/read\"") && strstr(g_tw, "\"cwd\":\"/w\""));
    char r[200];
    snprintf(r, sizeof r, "{\"id\":%d,\"result\":{\"config\":{},\"origins\":{}}}", t.perms_rid);
    turn_line(&t, r);
    CHECK(g_permok == 1 && g_permcx == 1 && strstr(g_permj, "\"config\":{}") && !t.perms_rid);
    CHECK(turn_permissions(&t));
    snprintf(r, sizeof r, "{\"id\":%d,\"error\":{\"code\":-32603,\"message\":\"bad config\"}}", t.perms_rid);
    turn_line(&t, r);
    CHECK(g_permok == 0 && g_permcx == 1 && !strcmp(g_permj, "bad config"));
    turn_free(&t);
}

static RunNow g_rn; static int g_rnn;
static void ts_running(void *c, const RunNow *r) { (void)c; g_rn = *r; g_rnn++; }
static void test_running_now(void)   /* roadmap 66: what's running now, as tool_progress, hook_started and a command's output say */
{
    RunNow r; char w[400];
    rn_clear(&r);
    CHECK(!rn_words(&r, 1000, w, sizeof w) && !w[0]);
    rn_step(&r, "t1", "Bash npm test", 1000);
    CHECK(!rn_words(&r, 2500, w, sizeof w));   /* (under 3 seconds: nothing to say yet) */
    CHECK(rn_words(&r, 43000, w, sizeof w) && !strcmp(w, "Running Bash npm test: 42 s so far"));
    CHECK(rn_words(&r, 1000 + 125000, w, sizeof w) && !strcmp(w, "Running Bash npm test: 2 min 05 s so far"));
    rn_progress(&r, "t1", "Bash", 20, 5000);   /* Claude Code counts: 20 s so far, as of 5 s */
    CHECK(rn_words(&r, 6000, w, sizeof w) && !strcmp(w, "Running Bash npm test: 21 s so far"));
    rn_output(&r, "t1", "PASS a.test.js\n\x1b[32mPASS\x1b[0m b.test.js\n\n");
    CHECK(rn_words(&r, 6000, w, sizeof w) && !strcmp(w, "Running Bash npm test: PASS b.test.js"));
    rn_output(&r, "other", "x\n");
    CHECK(!strcmp(r.out, "PASS b.test.js"));
    rn_hook(&r, "PreToolUse", "lint");
    CHECK(rn_words(&r, 6000, w, sizeof w) && !strcmp(w, "Running the PreToolUse hook (lint)"));
    rn_hook(&r, NULL, NULL);
    rn_step_done(&r, "other");
    CHECK(r.step[0]);
    rn_step_done(&r, "t1");
    CHECK(!rn_words(&r, 99000, w, sizeof w));
    rn_progress(&r, "t9", "WebFetch", 4, 10000);   /* (its tool_use not seen: its name) */
    CHECK(rn_words(&r, 10000, w, sizeof w) && !strcmp(w, "Running WebFetch: 4 s so far"));
    rn_hook(&r, "Stop", NULL);
    CHECK(rn_words(&r, 10000, w, sizeof w) && !strcmp(w, "Running the Stop hook"));
    rn_hook(&r, "PreToolUse", "PreToolUse:Bash");   /* a hook's output as it runs (roadmap 92): named by its event and matcher */
    CHECK(!strcmp(r.hook, "the PreToolUse hook for Bash"));
    rn_hook_output(&r, "checking style 1/3\nchecking style 2/3\n\x1b[33mwarn\x1b[0m: slow\n\n");
    CHECK(rn_words(&r, 10000, w, sizeof w) && !strcmp(w, "Running the PreToolUse hook for Bash: warn: slow"));
    rn_hook_output(&r, "a\n\x1b[0m\n  \n");   /* (a last line with nothing on it: the one before) */
    CHECK(!strcmp(r.hook_out, "a"));
    rn_hook_output(&r, "");
    CHECK(rn_words(&r, 10000, w, sizeof w) && !strcmp(w, "Running the PreToolUse hook for Bash"));
    rn_hook_output(&r, "x");
    rn_hook(&r, "Stop", "Stop:");
    CHECK(!strcmp(r.hook, "the Stop hook") && !r.hook_out[0]);
    rn_hook(&r, NULL, NULL);
    CHECK(!r.hook[0] && !r.hook_out[0]);
    rn_hook(&r, "Stop", NULL);
    Turn t;
    TurnSink sk = ts_sink();
    sk.running = ts_running;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&t);
    turn_send(&t, "go");
    g_rnn = 0;
    turn_line(&t, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu1\",\"name\":\"Bash\",\"input\":{\"command\":\"npm test\"}}]}}");
    CHECK(g_rnn == 1 && !strcmp(g_rn.step, "Bash npm test") && !strcmp(g_rn.step_id, "tu1"));
    turn_line(&t, "{\"type\":\"tool_progress\",\"tool_use_id\":\"tu1\",\"tool_name\":\"Bash\",\"parent_tool_use_id\":null,\"elapsed_time_seconds\":12,\"uuid\":\"u\",\"session_id\":\"s\"}");
    CHECK(g_rnn == 2 && rn_words(&g_rn, g_rn.step_since + 12000, w, sizeof w) && !strcmp(w, "Running Bash npm test: 12 s so far"));
    turn_line(&t, "{\"type\":\"tool_progress\",\"tool_use_id\":\"sub1\",\"tool_name\":\"Read\",\"parent_tool_use_id\":\"tu0\",\"elapsed_time_seconds\":3,\"uuid\":\"u\",\"session_id\":\"s\"}");
    CHECK(!strcmp(g_rn.step_id, "tu1"));   /* (a subagent's own step: not said) */
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"hook_started\",\"hook_id\":\"h1\",\"hook_name\":\"lint\",\"hook_event\":\"PostToolUse\",\"uuid\":\"u\",\"session_id\":\"s\"}");
    CHECK(!strcmp(g_rn.hook, "the PostToolUse hook (lint)"));
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"hook_progress\",\"hook_id\":\"h1\",\"hook_name\":\"lint\",\"hook_event\":\"PostToolUse\",\"stdout\":\"a.c ok\\nb.c: 2 warnings\\n\",\"stderr\":\"\",\"output\":\"a.c ok\\nb.c: 2 warnings\\n\",\"uuid\":\"u\",\"session_id\":\"s\"}");
    CHECK(rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Running the PostToolUse hook (lint): b.c: 2 warnings"));
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"hook_response\",\"hook_id\":\"h1\",\"hook_name\":\"lint\",\"hook_event\":\"PostToolUse\",\"outcome\":\"success\",\"output\":\"\",\"stdout\":\"\",\"stderr\":\"\",\"uuid\":\"u\",\"session_id\":\"s\"}");
    CHECK(!g_rn.hook[0]);
    turn_line(&t, "{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu1\",\"content\":\"ok\"}]}}");
    CHECK(!g_rn.step[0]);
    turn_line(&t, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu2\",\"name\":\"Bash\",\"input\":{\"command\":\"sleep 60\"}}]}}");
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"done\",\"session_id\":\"s\",\"total_cost_usd\":0.01}");
    CHECK(!g_rn.step[0]);   /* (the turn ended: nothing runs) */
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    turn_line(&t, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"cmd1\",\"command\":\"npm test\",\"cwd\":\"/w\",\"status\":\"inProgress\"}}}");
    CHECK(!strcmp(g_rn.step_id, "cmd1") && strstr(g_rn.step, "npm test"));
    turn_line(&t, "{\"method\":\"item/commandExecution/outputDelta\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"itemId\":\"cmd1\",\"delta\":\"> jest\\n  PASS  a.test.js\\n\"}}");
    CHECK(!strcmp(g_rn.out, "PASS  a.test.js"));
    turn_line(&t, "{\"method\":\"hook/started\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"run\":{\"id\":\"h\",\"eventName\":\"preToolUse\",\"handlerType\":\"command\",\"executionMode\":\"sync\",\"scope\":\"turn\",\"sourcePath\":\"/w/.codex/hooks.json\",\"source\":\"project\",\"displayOrder\":1,\"status\":\"running\",\"statusMessage\":\"Checking the command\",\"startedAt\":1,\"entries\":[]}}}");
    CHECK(!strcmp(g_rn.hook, "the preToolUse hook (Checking the command)"));
    turn_line(&t, "{\"method\":\"hook/completed\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"run\":{\"id\":\"h\",\"eventName\":\"preToolUse\",\"handlerType\":\"command\",\"executionMode\":\"sync\",\"scope\":\"turn\",\"sourcePath\":\"/w/.codex/hooks.json\",\"source\":\"project\",\"displayOrder\":1,\"status\":\"completed\",\"startedAt\":1,\"entries\":[]}}}");
    CHECK(!g_rn.hook[0]);
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"cmd1\",\"command\":\"npm test\",\"status\":\"completed\",\"aggregatedOutput\":\"ok\",\"exitCode\":0}}}");
    CHECK(!g_rn.step[0]);
    /* its thinking, as it goes (roadmap 73): the heading of its summary, once it has one; gone once it's done */
    turn_line(&t, "{\"method\":\"item/reasoning/summaryPartAdded\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"itemId\":\"r1\",\"summaryIndex\":0}}");
    CHECK(g_rn.thinking && rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Thinking"));
    turn_line(&t, "{\"method\":\"item/reasoning/summaryTextDelta\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"itemId\":\"r1\",\"summaryIndex\":0,\"delta\":\"**Checking the \"}}");
    CHECK(rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Thinking"));   /* (not all of the heading yet) */
    turn_line(&t, "{\"method\":\"item/reasoning/summaryTextDelta\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"itemId\":\"r1\",\"summaryIndex\":0,\"delta\":\"build script**\\n\\nThe build fails because\"}}");
    CHECK(rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Thinking: Checking the build script"));
    turn_line(&t, "{\"method\":\"item/reasoning/summaryPartAdded\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"itemId\":\"r1\",\"summaryIndex\":1}}");
    turn_line(&t, "{\"method\":\"item/reasoning/summaryTextDelta\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"itemId\":\"r1\",\"summaryIndex\":1,\"delta\":\"**Planning the fix**\"}}");
    CHECK(rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Thinking: Planning the fix"));
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"reasoning\",\"id\":\"r1\",\"summary\":[\"**Checking the build script**\",\"**Planning the fix**\"],\"content\":[]}}}");
    CHECK(!g_rn.thinking && !rn_words(&g_rn, 0, w, sizeof w));
    /* its reasoning as text, as a local model gives it (roadmap 102): thinking, no heading; not a step's output; gone once it's done, its text the thought */
    turn_line(&t, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"reasoning\",\"id\":\"rs_1\",\"summary\":[],\"content\":[]}}}");
    turn_line(&t, "{\"method\":\"item/reasoning/textDelta\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"itemId\":\"rs_1\",\"delta\":\"**Let me look \",\"contentIndex\":0}}");
    CHECK(g_rn.thinking && rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Thinking"));
    turn_line(&t, "{\"method\":\"item/reasoning/textDelta\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"itemId\":\"rs_1\",\"delta\":\"at the files** first.\",\"contentIndex\":0}}");
    CHECK(rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Thinking") && !g_rn.out[0]);
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"reasoning\",\"id\":\"rs_1\",\"summary\":[],\"content\":[\"Let me look at the files first.\"]}}}");
    CHECK(!g_rn.thinking && !rn_words(&g_rn, 0, w, sizeof w));
    { CxConn cc = { 0 }; CxEvent ev[4]; int ne = cx_parse(&cc, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"reasoning\",\"id\":\"rs_2\",\"summary\":[],\"content\":[\"Let me look at the files first.\"]}}}", ev, 4);
      CHECK(ne == 1 && ev[0].kind == CX_THOUGHT && !strcmp(ev[0].text, "Let me look at the files first."));   /* (its text, the thought shown) */
      cx_free(ev, ne); }
    /* what Codex says while it works (roadmap 74): an MCP tool's progress; a reply held for a safety check, and a faster model said once */
    turn_line(&t, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"mcpToolCall\",\"id\":\"mc1\",\"server\":\"github\",\"tool\":\"search_issues\",\"status\":\"inProgress\",\"arguments\":{}}}}");
    turn_line(&t, "{\"method\":\"item/mcpToolCall/progress\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"itemId\":\"mc1\",\"message\":\"Fetched 40 of 120 issues\"}}");
    CHECK(rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Running MCP github.search_issues: Fetched 40 of 120 issues"));
    turn_line(&t, "{\"method\":\"item/mcpToolCall/progress\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"itemId\":\"other\",\"message\":\"not this one\"}}");
    CHECK(!strcmp(g_rn.out, "Fetched 40 of 120 issues"));
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"mcpToolCall\",\"id\":\"mc1\",\"server\":\"github\",\"tool\":\"search_issues\",\"status\":\"completed\"}}}");
    g_as_n = 0;
    t.sink.said = as_sink;
    turn_line(&t, "{\"method\":\"model/safetyBuffering/updated\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"model\":\"gpt-6.2-sol\",\"reasons\":[\"cyber\",\"\\u001b[1mbio\\u001b[0m\"],\"useCases\":[],\"showBufferingUi\":true,\"fasterModel\":\"gpt-6.2-sol-mini\"}}");
    CHECK(rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Codex is checking the reply before it shows it (cyber, bio)"));
    CHECK(g_as_n == 1 && g_as_kind == AS_NOTICE && !strcmp(g_as_text, "Codex holds gpt-6.2-sol's replies for a safety check before it shows them; gpt-6.2-sol-mini's aren't held this way."));
    turn_line(&t, "{\"method\":\"model/safetyBuffering/updated\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"model\":\"gpt-6.2-sol\",\"reasons\":[],\"useCases\":[],\"showBufferingUi\":true,\"fasterModel\":\"gpt-6.2-sol-mini\"}}");
    CHECK(g_as_n == 1 && rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Codex is checking the reply before it shows it"));   /* (said once) */
    turn_line(&t, "{\"method\":\"model/safetyBuffering/updated\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"model\":\"m\",\"reasons\":[],\"useCases\":[],\"showBufferingUi\":false}}");
    CHECK(!g_rn.held[0]);
    turn_line(&t, "{\"method\":\"model/safetyBuffering/updated\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"model\":\"m\",\"reasons\":[\"cyber\"],\"useCases\":[],\"showBufferingUi\":true}}");
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m9\",\"text\":\"Here it is.\"}}}");
    CHECK(!g_rn.held[0]);   /* (the reply came) */
    turn_free(&t);
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);   /* Claude Code: about how much so far, each thinking_tokens; gone at its reply */
    turn_opened(&t);
    turn_send(&t, "go");
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"thinking_tokens\",\"estimated_tokens\":1234,\"estimated_tokens_delta\":1234,\"uuid\":\"u\",\"session_id\":\"s\"}");
    CHECK(g_rn.thinking && rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Thinking, about 1,234 tokens so far"));
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"thinking_tokens\",\"estimated_tokens\":1250000,\"estimated_tokens_delta\":10,\"uuid\":\"u\",\"session_id\":\"s\"}");
    CHECK(rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Thinking, about 1,250,000 tokens so far") && !g_rn.hook[0]);
    turn_line(&t, "{\"type\":\"assistant\",\"uuid\":\"a\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Done thinking.\"}]}}");
    CHECK(!g_rn.thinking);
    turn_line(&t, "{\"type\":\"system\",\"subtype\":\"thinking_tokens\",\"estimated_tokens\":5,\"estimated_tokens_delta\":5,\"uuid\":\"u\",\"session_id\":\"s\"}");
    turn_line(&t, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu9\",\"name\":\"Bash\",\"input\":{\"command\":\"ls\"}}]}}");
    CHECK(!g_rn.thinking && !strcmp(g_rn.step_id, "tu9"));   /* (a step: no longer thinking) */
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"done\",\"session_id\":\"s\",\"total_cost_usd\":0.01}");
    turn_free(&t);
}

static char g_cmj[2000]; static int g_cmn;
static void ts_cmodels(void *c, const char *j) { (void)c; g_cmn++; snprintf(g_cmj, sizeof g_cmj, "%s", j); }
static void test_claude_models(void)   /* roadmap 68: Claude Code's own model list, as initialize's models say (the SDK's ModelInfo) */
{
    const char *js = "[{\"value\":\"default\",\"displayName\":\"Default (recommended)\",\"description\":\"Opus 5.5 for most work\",\"supportsEffort\":true,\"supportedEffortLevels\":[\"low\",\"medium\",\"high\"]},"
                     "{\"value\":\"opus\",\"displayName\":\"Opus 5.5\",\"description\":\"Most capable\\nfor complex work\",\"supportsEffort\":true,\"supportedEffortLevels\":[\"low\",\"medium\",\"high\",\"xhigh\",\"max\"]},"
                     "{\"value\":\"haiku\",\"displayName\":\"Haiku 5.5\",\"description\":\"Fastest\",\"supportsEffort\":false},"
                     "{\"value\":\"sonnet\",\"displayName\":\"\",\"description\":\"Fast\"},{\"displayName\":\"no value\"}]";
    ClModel l[CM_MAX], d;
    int n = cm_parse(js, l, CM_MAX, &d);
    CHECK(n == 3 && !strcmp(l[0].value, "opus") && !strcmp(l[0].name, "Opus 5.5") && !strcmp(l[0].desc, "Most capable for complex work") && l[0].neff == 5 && l[0].effort_known);
    CHECK(!strcmp(l[1].value, "haiku") && l[1].effort_known && !l[1].neff && !strcmp(l[2].name, "sonnet") && !l[2].effort_known);
    CHECK(!strcmp(d.value, "default") && d.neff == 3 && !strcmp(d.desc, "Opus 5.5 for most work"));
    CHECK(cm_find(l, n, &d, "") == &d && cm_find(l, n, &d, "default") == &d && cm_find(l, n, &d, "haiku") == &l[1] && !cm_find(l, n, &d, "claude-x"));
    CHECK(cm_takes_effort(&l[0], "max") && !cm_takes_effort(&d, "max") && !cm_takes_effort(&l[1], "low") && cm_takes_effort(&l[1], "") && cm_takes_effort(&l[2], "max") && cm_takes_effort(NULL, "max"));
    CHECK(!cm_parse("[]", l, CM_MAX, &d) && !cm_parse("nope", l, CM_MAX, NULL));
    Turn t;
    TurnSink sk = ts_sink();
    sk.claude_models = ts_cmodels;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&t);
    g_cmn = 0;
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-init\",\"response\":{\"commands\":[],\"agents\":[],\"models\":[{\"value\":\"opus\",\"displayName\":\"Opus 5.5\",\"description\":\"x\"}]}}}");
    CHECK(g_cmn == 1 && strstr(g_cmj, "\"value\":\"opus\""));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-init\",\"response\":{\"commands\":[],\"agents\":[],\"models\":[]}}}");
    CHECK(g_cmn == 1);   /* (none listed: nothing to change) */
    turn_free(&t);
}

static char g_tid[600], g_rwr[300]; static int g_rwok = -1;
static void ts_tids(void *c, const char *s, const char *b, const char *p, const char *tu) { (void)c; snprintf(g_tid, sizeof g_tid, "%s|%s|%s|%s", s ? s : "", b ? b : "", p ? p : "", tu ? tu : ""); }
static void ts_rwr(void *c, int ok, const char *why) { (void)c; g_rwok = ok; snprintf(g_rwr, sizeof g_rwr, "%s", why ? why : ""); }
static void test_rewind_remembered(void)   /* roadmap 67: a rewind the agent remembers: its ids kept per turn; a fork up to there */
{
    char out[3000];
    AgentCmd ac = { .mode = "default", .fork_from = "s-orig", .fork_at = "u-41", .fork_drops = "p-42" };
    CHECK(agent_cmd_claude(&ac, out, sizeof out) && strstr(out, " --resume s-orig --fork-session --resume-session-at u-41 --resume-drops-turn p-42"));
    AgentCmd ac2 = { .mode = "default", .fork_from = "s-orig" };
    CHECK(agent_cmd_claude(&ac2, out, sizeof out) && strstr(out, " --resume s-orig --fork-session") && !strstr(out, "--resume-session-at"));
    char *lines[] = { "{\"c3\":\"user\",\"text\":\"first\"}", "{\"c3\":\"text\",\"text\":\"one\"}",
                      "{\"c3\":\"user\",\"text\":\"second\"}", "{\"c3\":\"checkpoint\",\"commit\":\"abc\"}", "{\"c3\":\"turn_ids\",\"text\":\"\",\"session\":\"s-orig\",\"before\":\"u-41\",\"prompt\":\"p-42\"}", "{\"c3\":\"text\",\"text\":\"two\"}" };
    RewindPoint p;
    CHECK(rewind_point(lines, 6, 5, &p) && p.from == 2 && !strcmp(p.session, "s-orig") && !strcmp(p.before, "u-41") && !strcmp(p.prompt, "p-42") && !p.turn[0]);
    rewind_free(&p);
    CHECK(rewind_point(lines, 6, 1, &p) && p.from == 0 && !p.session[0]);   /* (a turn before ids were kept: none) */
    rewind_free(&p);
    char *lines2[] = { "{\"c3\":\"user\",\"text\":\"first\"}", "{\"c3\":\"text\",\"text\":\"one\"}", "{\"c3\":\"turn_ids\",\"text\":\"\",\"session\":\"s-orig\",\"before\":\"u-41\",\"prompt\":\"p-42\"}",
                       "{\"c3\":\"user\",\"text\":\"second\"}", "{\"c3\":\"text\",\"text\":\"two\"}" };   /* (sent, then logged: the ids just before the request) */
    CHECK(rewind_point(lines2, 5, 4, &p) && p.from == 3 && !strcmp(p.before, "u-41") && !strcmp(p.prompt, "p-42"));
    rewind_free(&p);
    CHECK(rewind_point(lines2, 5, 1, &p) && p.from == 0 && !p.session[0]);
    rewind_free(&p);
    Turn t;
    TurnSink sk = ts_sink();
    sk.turn_ids = ts_tids; sk.rewind_result = ts_rwr;
    turn_init(&t, TK_CLAUDE, "/w", "default", "s-orig", NULL, sk);
    turn_opened(&t);
    g_tid[0] = 0; g_tw[0] = 0;
    turn_send(&t, "first");
    CHECK(strstr(g_tw, "\"uuid\":\"") && !g_tid[0]);   /* (its own uuid; no entry before it yet: no ids) */
    turn_line(&t, "{\"type\":\"assistant\",\"uuid\":\"u-41\",\"session_id\":\"s-orig\",\"parent_tool_use_id\":null,\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"one\"}]}}");
    turn_line(&t, "{\"type\":\"assistant\",\"uuid\":\"u-sub\",\"session_id\":\"s-orig\",\"parent_tool_use_id\":\"tu9\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"a subagent\"}]}}");
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"one\",\"session_id\":\"s-orig\"}");
    g_tw[0] = 0;
    turn_send(&t, "second");
    { const char *u = strstr(g_tw, "\"uuid\":\""); char pu[40] = ""; if (u) snprintf(pu, 37, "%s", u + 8);
      char want[200]; snprintf(want, sizeof want, "s-orig|u-41|%s|", pu);
      CHECK(u && !strcmp(g_tid, want)); }
    turn_free(&t);
    turn_init(&t, TK_CLAUDE, "/w", "default", "s-new", NULL, sk);   /* a restart: the kept entry, seeded */
    turn_seed_uuid(&t, "u-77");
    turn_opened(&t);
    turn_send(&t, "third");
    CHECK(strstr(g_tid, "s-new|u-77|"));
    turn_free(&t);
    TurnOpts o = { 0 };
    o.fork_from = "s-orig"; o.fork_at = "u-41";
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);   /* a fork up to there: its first result says if it took */
    turn_set_options(&t, &o);
    turn_opened(&t);
    turn_send(&t, "again");
    g_rwok = -1;
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"result\":\"Resume rejected by --resume-drops-turn: a queued message would be dropped\",\"session_id\":\"s2\"}");
    CHECK(g_rwok == 0 && strstr(g_rwr, "Resume rejected by --resume-drops-turn:"));
    g_rwok = -1;
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"x\",\"session_id\":\"s2\"}");
    CHECK(g_rwok == -1);   /* (only its first) */
    turn_free(&t);
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_set_options(&t, &o);
    turn_opened(&t);
    turn_send(&t, "again");
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"x\",\"session_id\":\"s3\"}");
    CHECK(g_rwok == 1);
    turn_free(&t);
    /* Codex: each turn's id kept; a fork cut before that turn, before anything else */
    turn_init(&t, TK_CODEX, "/w", "on-request", "th_1", NULL, sk);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    turn_send(&t, "go");
    { char ts[200]; snprintf(ts, sizeof ts, "{\"id\":%d,\"result\":{\"turn\":{\"id\":\"turn_7\",\"status\":\"inProgress\"}}}", t.cx.rpc_turn); turn_line(&t, ts); }
    CHECK(!strcmp(g_tid, "th_1|||turn_7"));
    turn_free(&t);
    TurnOpts oc = { 0 };
    oc.fork_from = "th_1"; oc.revert_before = "turn_7";
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_set_options(&t, &oc);
    turn_opened(&t);
    turn_send(&t, "again");   /* (it waits for the session) */
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    g_tw[0] = 0;
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_2\"}}}");
    CHECK(strstr(g_tw, "\"method\":\"thread/revert\"") && strstr(g_tw, "\"threadId\":\"th_2\"") && strstr(g_tw, "\"beforeTurnId\":\"turn_7\"") && !strstr(g_tw, "turn/start") && t.rw_rid);
    char r[200];
    snprintf(r, sizeof r, "{\"id\":%d,\"result\":{\"thread\":{\"id\":\"th_2\"},\"itemsBackwardsCursor\":null,\"turnsBackwardsCursor\":null}}", t.rw_rid);
    g_rwok = -1; g_tw[0] = 0;
    turn_line(&t, r);
    CHECK(g_rwok == 1 && strstr(g_tw, "\"method\":\"turn/start\"") && strstr(g_tw, "again"));
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_set_options(&t, &oc);
    turn_opened(&t);
    turn_send(&t, "again");
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_2\"}}}");
    snprintf(r, sizeof r, "{\"id\":%d,\"error\":{\"code\":-32600,\"message\":\"turn not found\"}}", t.rw_rid);
    g_rwok = -1; g_tw[0] = 0;
    turn_line(&t, r);
    CHECK(g_rwok == 0 && !strcmp(g_rwr, "turn not found") && !strstr(g_tw, "turn/start"));
    turn_free(&t);
}

static char g_eij[3000]; static int g_eiw = -1, g_eiok = -1;
static void ts_ei(void *c, int w, int ok, const char *j) { (void)c; g_eiw = w; g_eiok = ok; snprintf(g_eij, sizeof g_eij, "%s", j); }
static void test_ext_import(void)   /* roadmap 69: Codex takes on Claude Code's setup, as externalAgentConfig/detect and /import say */
{
    const char *det = "{\"items\":[{\"itemType\":\"AGENTS_MD\",\"description\":\"Import CLAUDE.md\",\"cwd\":\"/w\",\"details\":null},"
                      "{\"itemType\":\"SKILLS\",\"description\":\"Copy skills\",\"cwd\":null,\"details\":{\"skills\":[{\"name\":\"lint\"},{\"name\":\"deploy\"}],\"hooks\":[],\"commands\":[],\"mcpServers\":[],\"plugins\":[],\"sessions\":[],\"subagents\":[]}},"
                      "{\"itemType\":\"MCP_SERVER_CONFIG\",\"description\":\"Add MCP servers\",\"cwd\":\"/w\",\"details\":{\"mcpServers\":[{\"name\":\"a\"},{\"name\":\"b\"},{\"name\":\"c\"},{\"name\":\"d\"},{\"name\":\"e\"},{\"name\":\"f\"}]}},"
                      "{\"itemType\":\"SESSIONS\",\"description\":\"Recent conversations\",\"cwd\":\"/w\",\"details\":{\"sessions\":[{\"cwd\":\"/w\",\"path\":\"/h/x.jsonl\",\"title\":\"t\"}]}}],\"connectors\":[]}";
    EiItem it[EI_MAX];
    int n = ei_parse(det, it, EI_MAX);
    CHECK(n == 4 && !strcmp(it[0].label, "CLAUDE.md, as AGENTS.md: Import CLAUDE.md \xC2\xB7 /w") && it[0].chosen);
    CHECK(!strcmp(it[1].label, "Skills (lint, deploy): Copy skills \xC2\xB7 your home") && !strcmp(it[2].label, "MCP servers (a, b, c, d and 2 more): Add MCP servers \xC2\xB7 /w"));
    CHECK(!strcmp(it[3].label, "Past conversations (1): Recent conversations \xC2\xB7 /w") && !it[3].chosen);
    char *p = ei_import_params(det, it, n);
    CHECK(p && strstr(p, "\"itemType\":\"AGENTS_MD\"") && strstr(p, "\"itemType\":\"SKILLS\"") && !strstr(p, "SESSIONS") && strstr(p, "\"source\":\"c3code\""));
    free(p);
    for (int i = 0; i < n; i++) it[i].chosen = 0;
    CHECK(!ei_import_params(det, it, n));
    char *d = ei_detect_params("/w");
    CHECK(d && !strcmp(d, "{\"includeHome\":true,\"cwds\":[\"/w\"]}"));
    free(d);
    char w[1000];
    ei_result_words("{\"importId\":\"i1\",\"itemTypeResults\":[{\"itemType\":\"SKILLS\",\"successes\":[{\"itemType\":\"SKILLS\"},{\"itemType\":\"SKILLS\"}],\"failures\":[]},"
                    "{\"itemType\":\"HOOKS\",\"successes\":[],\"failures\":[{\"itemType\":\"HOOKS\",\"failureStage\":\"write\",\"message\":\"hooks.json is read-only\"}]}]}", 1, w, sizeof w);
    CHECK(!strcmp(w, "Codex brought Claude Code's setup over: Skills (2). It couldn't bring over: Hooks: hooks.json is read-only."));
    ei_result_words("{\"importId\":\"i1\",\"itemTypeResults\":[]}", 0, w, sizeof w);
    CHECK(!strcmp(w, "Codex is bringing it over\xE2\x80\xA6"));
    Turn t;
    TurnSink sk = ts_sink();
    sk.ext_import = ts_ei;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    CHECK(!turn_ext_detect(&t));   /* (not started) */
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    g_tw[0] = 0;
    CHECK(turn_ext_detect(&t) && strstr(g_tw, "\"method\":\"externalAgentConfig/detect\"") && strstr(g_tw, "\"includeHome\":true"));
    char r[300];
    snprintf(r, sizeof r, "{\"id\":%d,\"result\":{\"items\":[],\"connectors\":[]}}", t.ext_det_rid);
    turn_line(&t, r);
    CHECK(g_eiw == EXT_FOUND && g_eiok == 1 && strstr(g_eij, "\"items\":[]"));
    CHECK(turn_ext_import(&t, "{\"migrationItems\":[]}") && strstr(g_tw, "\"method\":\"externalAgentConfig/import\""));
    snprintf(r, sizeof r, "{\"id\":%d,\"result\":{\"importId\":\"i1\"}}", t.ext_imp_rid);
    turn_line(&t, r);
    CHECK(g_eiw == EXT_STARTED && g_eiok == 1);
    turn_line(&t, "{\"method\":\"externalAgentConfig/import/completed\",\"params\":{\"importId\":\"i1\",\"itemTypeResults\":[]}}");
    CHECK(g_eiw == EXT_DONE && strstr(g_eij, "\"importId\":\"i1\""));
    CHECK(turn_ext_detect(&t));
    snprintf(r, sizeof r, "{\"id\":%d,\"error\":{\"code\":-32601,\"message\":\"method not found\"}}", t.ext_det_rid);
    turn_line(&t, r);
    CHECK(g_eiw == EXT_FOUND && g_eiok == 0 && !strcmp(g_eij, "method not found"));
    turn_free(&t);
}

static char g_skn[80], g_skw[200]; static int g_skok = -1, g_sken = -1;
static void ts_skill(void *c, const char *n, int ok, int en, const char *why) { (void)c; snprintf(g_skn, sizeof g_skn, "%s", n); g_skok = ok; g_sken = en; snprintf(g_skw, sizeof g_skw, "%s", why ? why : ""); }
static CgGoal g_cgg; static int g_cgn, g_cgc, g_agt; static char g_cgf[300];
static void ts_goal(void *c, const CgGoal *g, int changed) { (void)c; g_cgn++; g_cgc += changed; g_cgg = *g; }
static void ts_goal_failed(void *c, const char *w) { (void)c; snprintf(g_cgf, sizeof g_cgf, "%s", w); }
static void ts_agent_turn(void *c) { (void)c; g_agt++; }
static void test_codex_mcp_ask(void)   /* roadmap 79: when an MCP server asks, under Codex (as Codex 0.172.0 sent them) */
{
    CxConn c = { 0 };
    CxEvent ev[4];
    int n = cx_parse(&c, "{\"method\":\"mcpServer/elicitation/request\",\"id\":0,\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t1\",\"serverName\":\"asker\",\"environmentId\":null,\"mode\":\"form\",\"_meta\":{\"codex_approval_kind\":\"mcp_tool_call\",\"persist\":[\"session\",\"always\"],\"tool_name\":\"deploy\",\"tool_description\":\"deploys\",\"tool_params\":{\"target\":\"web-1\",\"force\":true},\"tool_params_display\":[{\"name\":\"force\",\"value\":true,\"display_name\":\"force\"},{\"name\":\"target\",\"value\":\"web-1\",\"display_name\":\"target\"}]},\"message\":\"Allow the asker MCP server to run tool \\\"deploy\\\"?\",\"requestedSchema\":{\"type\":\"object\",\"properties\":{}}}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_APPROVAL && ev[0].mcp && !ev[0].no_always && !strcmp(ev[0].request_id, "0") && !strcmp(ev[0].text, "asker's tool deploy: force true, target web-1"));
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"mcpServer/elicitation/request\",\"id\":1,\"params\":{\"threadId\":\"th_1\",\"serverName\":\"asker\",\"mode\":\"form\",\"_meta\":{\"codex_approval_kind\":\"mcp_tool_call\",\"persist\":[],\"tool_name\":\"ls\",\"tool_params\":{}},\"message\":\"?\",\"requestedSchema\":{\"type\":\"object\",\"properties\":{}}}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_APPROVAL && ev[0].no_always && !strcmp(ev[0].text, "asker's tool ls"));
    cx_free(ev, n);
    char *m = cx_mcp_approval_answer("0", 1);
    CHECK(!strcmp(m, "{\"id\":0,\"result\":{\"action\":\"accept\",\"content\":{},\"_meta\":{\"persist\":\"session\"}}}")); free(m);
    m = cx_mcp_approval_answer("0", 0); CHECK(!strcmp(m, "{\"id\":0,\"result\":{\"action\":\"accept\",\"content\":{}}}")); free(m);
    m = cx_mcp_approval_answer("0", 2); CHECK(!strcmp(m, "{\"id\":0,\"result\":{\"action\":\"decline\"}}")); free(m);
    n = cx_parse(&c, "{\"method\":\"mcpServer/elicitation/request\",\"id\":2,\"params\":{\"threadId\":\"th_1\",\"serverName\":\"asker\",\"mode\":\"form\",\"_meta\":null,\"message\":\"Which environment?\",\"requestedSchema\":{\"type\":\"object\",\"properties\":{\"env\":{\"type\":\"string\",\"enum\":[\"staging\",\"prod\"]}},\"required\":[\"env\"]}}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_ASK && !ev[0].file && !strcmp(ev[0].item_id, "asker") && !strcmp(ev[0].text, "Which environment?") && strstr(ev[0].body, "\"enum\":[\"staging\",\"prod\"]"));
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"mcpServer/elicitation/request\",\"id\":3,\"params\":{\"threadId\":\"th_1\",\"serverName\":\"docs\",\"mode\":\"url\",\"elicitationId\":\"el-9\",\"message\":\"Sign in\",\"url\":\"https://example.com/auth\"}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_ASK && ev[0].file && !strcmp(ev[0].raw, "https://example.com/auth") && !strcmp(ev[0].id, "el-9") && !ev[0].body);
    cx_free(ev, n);
    m = cx_elicit_answer("2", "accept", "{\"env\":\"prod\"}"); CHECK(!strcmp(m, "{\"id\":2,\"result\":{\"action\":\"accept\",\"content\":{\"env\":\"prod\"}}}")); free(m);
    m = cx_elicit_answer("2", "decline", NULL); CHECK(!strcmp(m, "{\"id\":2,\"result\":{\"action\":\"decline\"}}")); free(m);
    m = cx_elicit_answer("2", "whatever", NULL); CHECK(strstr(m, "\"cancel\"")); free(m);
    n = cx_parse(&c, "{\"method\":\"serverRequest/resolved\",\"params\":{\"threadId\":\"th_1\",\"requestId\":2},\"emittedAtMs\":1}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_RESOLVED && !strcmp(ev[0].request_id, "2"));
    cx_free(ev, n);
    /* through engine/turn: an approval, answered for the thread; a question, answered; one taken back */
    Turn t;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, ts_sink());
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    g_tw[0] = 0; g_te[0] = 0;
    turn_line(&t, "{\"method\":\"mcpServer/elicitation/request\",\"id\":5,\"params\":{\"threadId\":\"th_1\",\"serverName\":\"asker\",\"mode\":\"form\",\"_meta\":{\"codex_approval_kind\":\"mcp_tool_call\",\"persist\":[\"session\",\"always\"],\"tool_name\":\"deploy\",\"tool_params\":{}},\"message\":\"?\",\"requestedSchema\":{\"type\":\"object\",\"properties\":{}}}}");
    CHECK(strstr(g_te, "approval asker's tool deploy") && t.appr.id && t.appr.mcp && !t.appr.no_always);
    CHECK(turn_answer(&t, 1) && strstr(g_tw, "{\"id\":5,\"result\":{\"action\":\"accept\",\"content\":{},\"_meta\":{\"persist\":\"session\"}}}") && !t.appr.id);
    turn_line(&t, "{\"method\":\"mcpServer/elicitation/request\",\"id\":6,\"params\":{\"threadId\":\"th_1\",\"serverName\":\"asker\",\"mode\":\"form\",\"_meta\":{\"codex_approval_kind\":\"mcp_tool_call\",\"persist\":[],\"tool_name\":\"deploy\",\"tool_params\":{}},\"message\":\"?\",\"requestedSchema\":{}}}");
    g_tw[0] = 0;
    CHECK(turn_answer(&t, 1) && strstr(g_tw, "{\"id\":6,\"result\":{\"action\":\"accept\",\"content\":{}}}"));   /* (it can't keep it: allowed once) */
    g_te[0] = 0;
    turn_line(&t, "{\"method\":\"mcpServer/elicitation/request\",\"id\":7,\"params\":{\"threadId\":\"th_1\",\"serverName\":\"asker\",\"mode\":\"form\",\"_meta\":null,\"message\":\"Which environment?\",\"requestedSchema\":{\"type\":\"object\",\"properties\":{\"env\":{\"type\":\"string\"}}}}}");
    CHECK(strstr(g_te, "ask asker: Which environment? [form] {\"type\":\"object\"") && t.ask.id && t.ask.codex);
    g_tw[0] = 0;
    CHECK(turn_ask_answer(&t, "accept", "{\"env\":\"staging\"}") && strstr(g_tw, "{\"id\":7,\"result\":{\"action\":\"accept\",\"content\":{\"env\":\"staging\"}}}") && !t.ask.id);
    turn_line(&t, "{\"method\":\"mcpServer/elicitation/request\",\"id\":8,\"params\":{\"threadId\":\"th_1\",\"serverName\":\"asker\",\"mode\":\"form\",\"_meta\":null,\"message\":\"Again?\",\"requestedSchema\":{}}}");
    g_te[0] = 0;
    turn_line(&t, "{\"method\":\"serverRequest/resolved\",\"params\":{\"threadId\":\"th_1\",\"requestId\":8}}");
    CHECK(strstr(g_te, "ask gone") && !t.ask.id);
    turn_line(&t, "{\"method\":\"serverRequest/resolved\",\"params\":{\"threadId\":\"th_1\",\"requestId\":99}}");   /* (another's: nothing) */
    turn_free(&t);
}

static void test_settings_edit(void)   /* roadmap 83: a rule taken out of a Claude Code settings file, the rest as it was */
{
    struct { const char *text, *beh, *rule, *want; int r; } k[] = {
        { "{\n  \"permissions\": {\n    \"allow\": [\n      \"Bash(make:*)\",\n      \"Read(./docs/**)\"\n    ]\n  }\n}\n", "allow", "Bash(make:*)",
          "{\n  \"permissions\": {\n    \"allow\": [\n      \"Read(./docs/**)\"\n    ]\n  }\n}\n", 1 },                          /* the first of two */
        { "{\n  \"permissions\": {\n    \"allow\": [\n      \"Bash(make:*)\",\n      \"Read(./docs/**)\"\n    ]\n  }\n}\n", "allow", "Read(./docs/**)",
          "{\n  \"permissions\": {\n    \"allow\": [\n      \"Bash(make:*)\"\n    ]\n  }\n}\n", 1 },                            /* the last */
        { "{\"permissions\":{\"allow\":[\"a\", \"b\", \"c\"]}}", "allow", "b", "{\"permissions\":{\"allow\":[\"a\", \"c\"]}}", 1 },   /* the middle, on one line */
        { "{\n  \"permissions\": {\n    \"ask\": [\n      \"Bash(git push:*)\"\n    ],\n    \"deny\": [\"WebFetch\"]\n  },\n  \"model\": \"sonnet\"\n}\n", "ask", "Bash(git push:*)",
          "{\n  \"permissions\": {\n    \"ask\": [],\n    \"deny\": [\"WebFetch\"]\n  },\n  \"model\": \"sonnet\"\n}\n", 1 },     /* the only one: [] */
        { "{\r\n\t\"permissions\": {\"deny\": [\"Read(./.env)\", \"Bash(rm -rf:*)\"]}\r\n}\r\n", "deny", "Read(./.env)",
          "{\r\n\t\"permissions\": {\"deny\": [\"Bash(rm -rf:*)\"]}\r\n}\r\n", 1 },                                                /* CRLF and tabs kept */
        { "{\n  // mine\n  \"permissions\": { /* kept */ \"allow\": [\"x\", \"Bash(npm run test:*)\"] }\n}", "allow", "Bash(npm run test:*)",
          "{\n  // mine\n  \"permissions\": { /* kept */ \"allow\": [\"x\"] }\n}", 1 },                                             /* comments kept */
        { "{\"permissions\":{\"allow\":[\"Bash(echo \\\"hi\\\")\",\"Read(caf\\u00e9)\"]}}", "allow", "Read(caf\xC3\xA9)",
          "{\"permissions\":{\"allow\":[\"Bash(echo \\\"hi\\\")\"]}}", 1 },                                                          /* escapes read as they say */
        { "{\"model\":\"x\",\"permissions\":{\"deny\":[\"a\"],\"allow\":[\"b\"]}}", "allow", "a", NULL, 0 },                       /* the rule's kind: not in it */
        { "{\"model\":\"x\"}", "allow", "a", NULL, 0 },                                                                                /* no permissions */
        { "{\"permissions\":{\"allow\":[\"a\",]}}", "allow", "a", NULL, -1 },                                                         /* doesn't read as settings */
        { "not json", "allow", "a", NULL, -1 },
        { "{\"permissions\":{\"allow\":[\"a\",\"a\"]}}", "allow", "a", "{\"permissions\":{\"allow\":[\"a\"]}}", 1 },                 /* twice: once */
        { "\xEF\xBB\xBF{\"permissions\":{\"allow\":[\"a\",\"b\"]}}", "allow", "a", "\xEF\xBB\xBF{\"permissions\":{\"allow\":[\"b\"]}}", 1 },   /* a byte-order mark */
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        char *out = NULL;
        int r = se_remove_rule(k[i].text, k[i].beh, k[i].rule, &out);
        int ok = r == k[i].r && (k[i].want ? out && !strcmp(out, k[i].want) : !out);
        if (!ok) printf("    settings_edit %zu: %d \"%s\"\n", i, r, out ? out : "(none)");
        CHECK(ok);
        free(out);
    }
    char p[600];
    CHECK(se_settings_file("localSettings", "C:\\proj", "C:\\Users\\tom\\.claude", p, sizeof p) && !strcmp(p, "C:\\proj\\.claude\\settings.local.json"));
    CHECK(se_settings_file("projectSettings", "/home/a/proj/", "/home/a/.claude", p, sizeof p) && !strcmp(p, "/home/a/proj/.claude/settings.json"));
    CHECK(se_settings_file("userSettings", "/home/a/proj", "/home/a/.claude", p, sizeof p) && !strcmp(p, "/home/a/.claude/settings.json"));
    CHECK(!se_settings_file("session", "/p", "/u", p, sizeof p) && !se_settings_file("policySettings", "/p", "/u", p, sizeof p) && !se_settings_file("localSettings", "", "/u", p, sizeof p));
    char f[600], why[300];   /* the file itself: whole, or left as it was */
    pl_temp_path("c3se", ".json", f, sizeof f);
    const char *had = "{\n  \"permissions\": {\"allow\": [\"Bash(make:*)\", \"Bash(ls:*)\"]}\n}\n";
    pl_write_file(f, had, strlen(had));
    CHECK(se_forget_rule(f, "allow", "Bash(make:*)", why, sizeof why) == 1);
    char *now = pl_read_file(f, NULL);
    CHECK(now && !strcmp(now, "{\n  \"permissions\": {\"allow\": [\"Bash(ls:*)\"]}\n}\n"));
    free(now);
    CHECK(se_forget_rule(f, "allow", "Bash(make:*)", why, sizeof why) == 0 && strstr(why, "isn't in the file"));
    pl_write_file(f, "{oops", 5);
    CHECK(se_forget_rule(f, "allow", "x", why, sizeof why) == -1 && strstr(why, "left as it was"));
    now = pl_read_file(f, NULL);
    CHECK(now && !strcmp(now, "{oops"));
    free(now);
    pl_delete_file(f);
    CHECK(se_forget_rule(f, "allow", "x", why, sizeof why) == -1 && strstr(why, "isn't there"));
    const char *ans = "{\"state\":{\"rules\":[{\"behavior\":\"allow\",\"source\":\"localSettings\",\"rule\":\"Bash(make:*)\",\"editability\":\"persistent\"},"   /* what Claude Code says of them */
        "{\"behavior\":\"deny\",\"source\":\"userSettings\",\"rule\":\"Read(./.env)\",\"editability\":\"persistent\"},{\"behavior\":\"allow\",\"source\":\"session\",\"rule\":\"WebSearch\",\"editability\":\"session\"},"
        "{\"behavior\":\"deny\",\"source\":\"policySettings\",\"rule\":\"Bash(curl:*)\",\"editability\":\"readonly\"}],\"originalCwd\":\"C:\\\\proj\"}}";
    int ses = -1, fix = -1;
    char *kept = se_kept_rules(ans, &ses, &fix);
    CHECK_STR(kept, "[{\"behavior\":\"allow\",\"source\":\"localSettings\",\"rule\":\"Bash(make:*)\",\"where\":\"the project's local settings\"},{\"behavior\":\"deny\",\"source\":\"userSettings\",\"rule\":\"Read(./.env)\",\"where\":\"your settings\"}]");
    CHECK(ses == 1 && fix == 1);
    free(kept);
    CHECK(!se_kept_rules("{\"x\":1}", NULL, NULL));
    CHECK(se_original_cwd(ans, p, sizeof p) && !strcmp(p, "C:\\proj"));
    CHECK(se_rule_listed(ans, "allow", "localSettings", "Bash(make:*)") == 1 && se_rule_listed(ans, "deny", "localSettings", "Bash(make:*)") == 0 && se_rule_listed("nope", "allow", "x", "y") == -1);
    char w[1000];
    se_forgot_words(w, sizeof w, "allow", "localSettings", "Bash(make:*)", "C:\\proj\\.claude\\settings.local.json", 0);
    CHECK_STR(w, "Claude Code no longer has the rule `Bash(make:*)` (allowed without asking): it's out of the project's local settings (`C:\\proj\\.claude\\settings.local.json`).");
    se_forgot_words(w, sizeof w, "deny", "projectSettings", "WebFetch", "/p/.claude/settings.json", 0);
    CHECK(strstr(w, "(never allowed): it's out of the project's settings") && strstr(w, "the project's shared one"));
    se_forgot_words(w, sizeof w, "ask", "userSettings", "Bash(git push:*)", "/u/settings.json", 1);
    CHECK_STR(w, "The rule `Bash(git push:*)` is out of `/u/settings.json`, but Claude Code still lists it: it may take effect when its session starts again.");
    se_couldnt_words(w, sizeof w, "X", "the file isn't there, or can't be read", "/p/f.json");
    CHECK_STR(w, "c3code couldn't forget the rule `X`: the file isn't there, or can't be read (`/p/f.json`).");
}

static void test_tool_detail(void)   /* roadmap 82: a Claude step's detail, by the tool's own fields (Claude Code 2.1.332's tools) */
{
    struct { const char *name, *input, *want; } k[] = {
        { "Skill", "{\"skill\":\"pdf\",\"args\":\"report.pdf\"}", "pdf report.pdf" },
        { "ScheduleWakeup", "{\"delaySeconds\":1200,\"reason\":\"watching CI\"}", "in 20 min: watching CI" },
        { "ScheduleWakeup", "{\"delaySeconds\":5400}", "in 1 h 30 min" },
        { "ScheduleWakeup", "{\"delaySeconds\":7200,\"reason\":\"x\"}", "in 2 h: x" },
        { "ScheduleWakeup", "{\"stop\":true}", "stop" },
        { "CronCreate", "{\"cron\":\"0 9 * * 1-5\",\"prompt\":\"check the build\\nand say\"}", "0 9 * * 1-5 check the build and say" },
        { "CronDelete", "{\"id\":\"c-7\"}", "c-7" },
        { "TaskGet", "{\"taskId\":\"3\"}", "#3" },
        { "TaskStop", "{\"shell_id\":\"bash_2\"}", "bash_2" },
        { "PushNotification", "{\"message\":\"Build is done\"}", "Build is done" },
        { "SendMessage", "{\"to\":\"researcher\",\"message\":\"go on\"}", "to researcher" },
        { "NotebookEdit", "{\"notebook_path\":\"nb/a.ipynb\",\"new_source\":\"x\"}", "nb/a.ipynb" },
        { "ExitWorktree", "{\"action\":\"remove\"}", "remove it" },
        { "EnterWorktree", "{\"name\":\"fix-login\"}", "fix-login" },
        { "Workflow", "{\"title\":\"Release\",\"description\":\"the steps\"}", "Release" },
        { "TaskCreate", "{\"subject\":\"Write the tests\",\"description\":\"all of them\"}", "Write the tests" },
        { "TaskUpdate", "{\"taskId\":\"3\",\"status\":\"completed\"}", "#3 completed" },
        { "ReportFindings", "{\"findings\":[{},{},{}]}", "3 findings" },
        { "ReportFindings", "{\"findings\":[]}", "no findings" },
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        cJSON *in = cJSON_Parse(k[i].input);
        char out[200];
        int ok = td_own(k[i].name, in, out, sizeof out) && !strcmp(out, k[i].want);
        if (!ok) printf("    tool_detail %s: \"%s\"\n", k[i].name, out);
        CHECK(ok);
        cJSON_Delete(in);
    }
    static const char *const keys[] = { "file_path", "command", "description", NULL };
    char buf[100];
    cJSON *in = cJSON_Parse("{\"file_path\":\"a.c\"}");
    CHECK(!td_own("Read", in, buf, sizeof buf) && !strcmp(td_detail("Read", in, keys, buf, sizeof buf), "a.c"));   /* (the common fields, as before) */
    cJSON_Delete(in);
    in = cJSON_Parse("{\"skill\":\"\"}");
    CHECK(!td_own("Skill", in, buf, sizeof buf) && !td_detail("Skill", in, keys, buf, sizeof buf));   /* (nothing to say: a bare name) */
    cJSON_Delete(in);
    CsEvent ev[4];   /* the core's step says it */
    int n = cs_parse("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"t1\",\"name\":\"Skill\",\"input\":{\"skill\":\"pdf\"}}]}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CS_TOOL && !strcmp(ev[0].text, "Skill pdf"));
    cs_free(ev, n);
}

static void test_codex_web_steps(void)   /* roadmap 81: Codex's web searches and the images it views (as Codex 0.172.0 sent them) */
{
    CxConn c = { 0 };
    CxEvent ev[4];
    int n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"webSearch\",\"id\":\"ws_1\",\"query\":\"sqlite wal mode\",\"action\":{\"type\":\"search\",\"query\":\"sqlite wal mode\",\"queries\":null},\"results\":null},\"threadId\":\"th_1\"}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_TOOL && !strcmp(ev[0].item_id, "ws_1") && !strcmp(ev[0].step_kind, "web") && !strcmp(ev[0].text, "WebSearch sqlite wal mode"));
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"webSearch\",\"id\":\"ws_2\",\"query\":\"https://sqlite.org/wal.html\",\"action\":{\"type\":\"openPage\",\"url\":\"https://sqlite.org/wal.html\"}}}}", ev, 4);
    CHECK(n == 1 && !strcmp(ev[0].text, "WebFetch https://sqlite.org/wal.html"));
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"webSearch\",\"id\":\"ws_3\",\"query\":\"'checkpoint' in https://sqlite.org/wal.html\",\"action\":{\"type\":\"findInPage\",\"url\":\"https://sqlite.org/wal.html\",\"pattern\":\"checkpoint\"}}}}", ev, 4);
    CHECK(n == 1 && !strcmp(ev[0].text, "WebFetch 'checkpoint' in https://sqlite.org/wal.html"));
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"webSearch\",\"id\":\"ws_4\",\"query\":\"\",\"action\":{\"type\":\"other\"}}}}", ev, 4);
    CHECK(n == 1 && !strcmp(ev[0].text, "WebSearch"));   /* (nothing to say what: still a step) */
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"imageView\",\"id\":\"iv_1\",\"path\":\"/w/shot.png\"}}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_TOOL && !strcmp(ev[0].step_kind, "read") && !strcmp(ev[0].text, "ViewImage /w/shot.png"));
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"imageView\",\"id\":\"iv_1\",\"path\":\"/w/shot.png\"}}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_TOOL_DONE && !strcmp(ev[0].item_id, "iv_1") && !ev[0].failed);
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"c1\",\"command\":\"ls\"}}}", ev, 4);
    CHECK(n == 1 && !ev[0].step_kind[0]);   /* (a command keeps its own kind) */
    cx_free(ev, n);
}

static void test_codex_plan_mode(void)   /* roadmap 80: Codex's Plan mode (as Codex 0.172.0 sent its questions and plan) */
{
    CxConn c = { 0 };
    CxEvent ev[4];
    int n = cx_parse(&c, "{\"method\":\"item/tool/requestUserInput\",\"id\":0,\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t1\",\"itemId\":\"c1\",\"questions\":[{\"id\":\"db\",\"header\":\"Database\",\"question\":\"Which database should the app use?\",\"isOther\":true,\"isSecret\":false,\"options\":[{\"label\":\"SQLite (Recommended)\",\"description\":\"One file, no server.\"},{\"label\":\"Postgres\",\"description\":\"A server; more to run.\"}]}],\"isBlocking\":true,\"autoResolutionMs\":null}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_QUESTIONS && !strcmp(ev[0].request_id, "0") && strstr(ev[0].body, "{\"questions\":[{\"id\":\"db\""));
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/tool/requestUserInput\",\"id\":1,\"params\":{\"threadId\":\"th_1\",\"questions\":[]}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_UNSUPPORTED);   /* (nothing to ask: refused, not left waiting) */
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"plan\",\"id\":\"p1\",\"text\":\"# Add a database\\n\\nUse SQLite.\\n\"},\"threadId\":\"th_1\"}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_PROPOSED && !strcmp(ev[0].text, "# Add a database\n\nUse SQLite.\n"));
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"plan\",\"id\":\"p1\",\"text\":\"\"}}}", ev, 4);
    CHECK(n == 0);
    char *m = cx_user_input_answer("0", "{\"db\":{\"answers\":[\"Postgres\"]}}");
    CHECK(!strcmp(m, "{\"id\":0,\"result\":{\"answers\":{\"db\":{\"answers\":[\"Postgres\"]}}}}")); free(m);
    m = cx_user_input_answer("\"q-1\"", "nope"); CHECK(!strcmp(m, "{\"id\":\"q-1\",\"result\":{\"answers\":{}}}")); free(m);
    const char *qs = "{\"questions\":[{\"id\":\"db\",\"header\":\"Database\",\"question\":\"Which database?\",\"options\":[{\"label\":\"SQLite\",\"description\":\"a file\"},{\"label\":\"Postgres\",\"description\":\"a server\"}]},{\"id\":\"port\",\"header\":\"Port\",\"question\":\"Which port?\",\"options\":[{\"label\":\"8080\",\"description\":\"\"},{\"label\":\"443\",\"description\":\"\"}]}]}";
    m = mcp_ask_codex_answer(qs, "{\"q1\":\"Postgres\",\"q2\":\"9000, my own\"}");
    CHECK(!strcmp(m, "{\"db\":{\"answers\":[\"Postgres\"]},\"port\":{\"answers\":[\"9000, my own\"]}}")); free(m);
    m = mcp_ask_codex_answer(qs, "{\"q1\":\"\"}"); CHECK(!strcmp(m, "{}")); free(m);   /* (unanswered: left out) */
    /* turn/start in Plan mode, with the thread's model; Default once after it */
    snprintf(c.next_collab, sizeof c.next_collab, "plan");
    snprintf(c.collab_model, sizeof c.collab_model, "gpt-5.5");
    m = cx_turn_start(&c, "th_1", "plan the db");
    CHECK(strstr(m, "\"collaborationMode\":{\"mode\":\"plan\",\"settings\":{\"model\":\"gpt-5.5\",\"developer_instructions\":null}}") && !c.next_collab[0]); free(m);
    m = cx_turn_start(&c, "th_1", "again"); CHECK(!strstr(m, "collaborationMode")); free(m);
    /* through engine/turn */
    Turn t;
    TurnOpts o = { .approval = "on-request", .sandbox = "read-only", .codex_plan = 1 };
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, ts_sink());
    turn_set_options(&t, &o);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"},\"model\":\"gpt-5.5\"}}");
    g_tw[0] = 0; g_te[0] = 0;
    CHECK(turn_send(&t, "plan the db") && strstr(g_tw, "\"collaborationMode\":{\"mode\":\"plan\",\"settings\":{\"model\":\"gpt-5.5\"") && strstr(g_tw, "\"text\":\"plan the db\""));
    turn_line(&t, "{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_1\",\"turn\":{\"id\":\"tp1\",\"status\":\"inProgress\"}}}");
    turn_line(&t, "{\"method\":\"item/tool/requestUserInput\",\"id\":\"q-1\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"tp1\",\"itemId\":\"c1\",\"questions\":[{\"id\":\"db\",\"header\":\"Database\",\"question\":\"Which database should the app use?\",\"isOther\":true,\"options\":[{\"label\":\"SQLite (Recommended)\",\"description\":\"One file.\"},{\"label\":\"Postgres\",\"description\":\"A server.\"}]}],\"isBlocking\":true}}");
    CHECK(strstr(g_te, "ask Codex: Which database should the app use? [form]") && t.ask.id && t.ask.codex_own && strstr(t.ask.schema, "\"const\":\"SQLite (Recommended)\""));
    g_tw[0] = 0;
    CHECK(turn_ask_answer(&t, "accept", "{\"q1\":\"Postgres\"}") && strstr(g_tw, "{\"id\":\"q-1\",\"result\":{\"answers\":{\"db\":{\"answers\":[\"Postgres\"]}}}}") && !t.ask.id);
    turn_line(&t, "{\"method\":\"item/tool/requestUserInput\",\"id\":\"q-2\",\"params\":{\"threadId\":\"th_1\",\"questions\":[{\"id\":\"x\",\"header\":\"X\",\"question\":\"X?\",\"options\":[{\"label\":\"a\",\"description\":\"\"}]}]}}");
    g_tw[0] = 0;
    CHECK(turn_ask_answer(&t, "decline", NULL) && strstr(g_tw, "{\"id\":\"q-2\",\"result\":{\"answers\":{}}}"));   /* declined: no answers */
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"plan\",\"id\":\"p1\",\"text\":\"# Add a database\\n\"}}}");
    CHECK(!t.appr.id);   /* (asked as the turn ends) */
    g_te[0] = 0;
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"tp1\",\"status\":\"completed\",\"items\":[]}}}");
    CHECK(strstr(g_te, "approval # Add a database") && t.appr.id && t.appr.plan && t.appr.codex_plan && t.appr.no_always && !strcmp(t.appr.id, "codex-plan"));
    g_tw[0] = 0;
    CHECK(turn_answer(&t, 0) && !t.appr.id && !g_tw[0]);   /* (nothing to tell Codex: the front end carries it out) */
    CHECK(turn_set_mode(&t, "auto", "on-request", "workspace-write", "auto") && !t.cx_plan_mode);   /* back from Plan, in place */
    g_tw[0] = 0;
    CHECK(turn_send(&t, "Implement the plan.") && strstr(g_tw, "\"collaborationMode\":{\"mode\":\"default\"") && strstr(g_tw, "\"sandboxPolicy\":{\"type\":\"workspaceWrite\"}"));
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"tp2\",\"status\":\"completed\",\"items\":[]}}}");
    g_tw[0] = 0;
    CHECK(turn_send(&t, "more") && !strstr(g_tw, "collaborationMode"));   /* (Default said once) */
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"tp3\",\"status\":\"completed\",\"items\":[]}}}");
    CHECK(turn_set_mode(&t, "plan", "on-request", "read-only", "plan") && t.cx_plan_mode);   /* into Plan, in place (the same policies as read-only would be: still a change) */
    CHECK(turn_set_mode(&t, "read-only", "on-request", "read-only", "read-only") && !t.cx_plan_mode);
    turn_free(&t);
}

static void test_codex_goal(void)   /* roadmap 77: Codex's own goal, as thread/goal/set and thread/goal/updated say it (checked against Codex 0.172.0) */
{
    CgGoal g;
    char w[900];
    CHECK(cg_parse("{\"threadId\":\"t\",\"objective\":\"List the\\nfiles here\",\"status\":\"active\",\"tokenBudget\":200000,\"tokensUsed\":12400,\"timeUsedSeconds\":185,\"createdAt\":1,\"updatedAt\":2}", &g) && g.set && g.budget == 200000 && !strcmp(g.objective, "List the files here"));
    cg_running(&g, w, sizeof w);
    CHECK(!strcmp(w, "Codex's goal: 12,400 tokens of 200,000, 3 min so far"));
    cg_changed(&g, w, sizeof w);
    CHECK(!strcmp(w, "Codex is working toward its goal: List the files here (12,400 tokens of 200,000, 3 min)."));
    CHECK(cg_parse("{\"objective\":\"x\",\"status\":\"budgetLimited\",\"tokenBudget\":null,\"tokensUsed\":5,\"timeUsedSeconds\":9}", &g) && !g.budget);
    cg_running(&g, w, sizeof w);
    CHECK(!w[0]);
    cg_changed(&g, w, sizeof w);
    CHECK(!strcmp(w, "Codex's goal used its token budget, so it stopped: x (5 tokens, 9 s)."));
    CHECK(!cg_parse("{\"status\":\"active\"}", &g) && !cg_parse("nope", &g));
    Turn t;
    TurnSink sk = ts_sink();
    sk.goal = ts_goal; sk.goal_failed = ts_goal_failed; sk.agent_turn = ts_agent_turn; sk.running = ts_running;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    CHECK(!turn_goal_set(&t, "x", 0));   /* (its thread isn't open) */
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    g_tw[0] = 0; g_cgn = g_cgc = g_agt = 0;
    CHECK(!turn_goal_status(&t, "paused") && !turn_goal_clear(&t));   /* (no goal yet) */
    CHECK(turn_goal_set(&t, "List the files here", 100000) && strstr(g_tw, "\"method\":\"thread/goal/set\"") && strstr(g_tw, "\"objective\":\"List the files here\"") && strstr(g_tw, "\"tokenBudget\":100000") && strstr(g_tw, "\"origin\":\"user\"") && strstr(g_tw, "\"threadId\":\"th_1\""));
    CHECK(!turn_goal_set(&t, "again", 0));   /* (one at a time) */
    char r[600];
    snprintf(r, sizeof r, "{\"id\":%d,\"result\":{\"goal\":{\"threadId\":\"th_1\",\"objective\":\"List the files here\",\"status\":\"active\",\"tokenBudget\":100000,\"tokensUsed\":0,\"timeUsedSeconds\":0,\"createdAt\":1,\"updatedAt\":1}}}", t.goal_rid);
    turn_line(&t, r);
    CHECK(g_cgn == 1 && g_cgc == 1 && t.goal.set && !strcmp(t.goal.status, "active"));
    turn_line(&t, "{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_1\",\"turn\":{\"id\":\"tg1\",\"status\":\"inProgress\"}}}");
    CHECK(g_agt == 1 && t.busy);   /* a turn it started itself: working */
    turn_line(&t, "{\"method\":\"thread/goal/updated\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"tg1\",\"goal\":{\"threadId\":\"th_1\",\"objective\":\"List the files here\",\"status\":\"active\",\"tokenBudget\":100000,\"tokensUsed\":4200,\"timeUsedSeconds\":20,\"createdAt\":1,\"updatedAt\":2}}}");
    CHECK(g_cgn == 2 && g_cgc == 1 && rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Codex's goal: 4,200 tokens of 100,000, 20 s so far"));
    turn_line(&t, "{\"method\":\"thread/goal/updated\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"tg1\",\"goal\":{\"threadId\":\"th_1\",\"objective\":\"List the files here\",\"status\":\"complete\",\"tokenBudget\":100000,\"tokensUsed\":5000,\"timeUsedSeconds\":30,\"createdAt\":1,\"updatedAt\":3}}}");
    CHECK(g_cgc == 2 && !strcmp(g_cgg.status, "complete") && !t.rn.goal[0]);
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"tg1\",\"status\":\"completed\",\"items\":[]}}}");
    CHECK(!t.busy);
    CHECK(turn_goal_clear(&t) && strstr(g_tw, "\"method\":\"thread/goal/clear\""));
    snprintf(r, sizeof r, "{\"id\":%d,\"result\":{\"cleared\":true}}", t.goal_rid);
    turn_line(&t, r);
    CHECK(!t.goal.set && g_cgc == 3 && !g_cgg.set);
    CHECK(!turn_goal_clear(&t));
    t.goal.set = 1; snprintf(t.goal.status, sizeof t.goal.status, "active");
    CHECK(turn_goal_status(&t, "paused") && strstr(g_tw, "\"status\":\"paused\""));
    snprintf(r, sizeof r, "{\"id\":%d,\"error\":{\"code\":-32600,\"message\":\"no goal on this thread\"}}", t.goal_rid);
    turn_line(&t, r);
    CHECK(!strcmp(g_cgf, "no goal on this thread") && !t.goal_rid);
    turn_free(&t);
}

static TcSummary g_tcs; static int g_tcn;
static void ts_changes(void *c, const TcSummary *x) { (void)c; g_tcn++; g_tcs = *x; }
static void test_turn_changes(void)   /* roadmap 76: a turn's changes where there's no git, as the agent says them */
{
    TcSummary s;
    const char *d = "diff --git a/src/app.js b/src/app.js\n--- a/src/app.js\n+++ b/src/app.js\n@@ -1,3 +1,4 @@\n const a = 1;\n-const port = 3000;\n+const port = process.env.PORT || 3000;\n+app.listen(port);\n"
                    "diff --git a/notes.txt b/notes.txt\nnew file mode 100644\n--- /dev/null\n+++ b/notes.txt\n@@ -0,0 +1 @@\n+hello\n"
                    "diff --git a/old.txt b/old.txt\ndeleted file mode 100644\n--- a/old.txt\n+++ /dev/null\n@@ -1,2 +0,0 @@\n-x\n--- not a header\n";
    CHECK(tc_from_diff(d, &s) && s.files == 3 && s.add == 3 && s.del == 3);
    CHECK(!strcmp(s.f[0].path, "src/app.js") && s.f[0].add == 2 && s.f[0].del == 1 && !strcmp(s.f[1].path, "notes.txt") && s.f[1].add == 1 && !strcmp(s.f[2].path, "old.txt") && s.f[2].del == 2);
    char w[120];
    tc_line(&s, w, sizeof w);
    CHECK(!strcmp(w, "3 files changed, +3 \xE2\x88\x92" "3"));
    CHECK(!tc_from_diff("", &s) && !tc_from_diff(NULL, &s));
    CHECK(tc_from_rewind("{\"canRewind\":true,\"filesChanged\":[\"a.js\",\"b.js\"],\"insertions\":12,\"deletions\":3}", &s) && s.files == 2 && s.add == 12 && s.del == 3 && s.f[1].add == -1);
    tc_line(&s, w, sizeof w);
    CHECK(!strcmp(w, "2 files changed, +12 \xE2\x88\x92" "3"));
    CHECK(!tc_from_rewind("{\"canRewind\":true,\"filesChanged\":[]}", &s) && !tc_from_rewind("{\"canRewind\":false,\"error\":\"x\"}", &s));
    /* Codex: the turn's last diff, counted, as the turn ends; only where there's no git */
    Turn t;
    TurnSink sk = ts_sink();
    sk.changes = ts_changes;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    TurnOpts o = { .agent_changes = 1 };
    turn_set_options(&t, &o);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    turn_send(&t, "go");
    g_tcn = 0;
    turn_line(&t, "{\"method\":\"turn/diff/updated\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t1\",\"diff\":\"--- a/x\\n+++ b/x\\n@@ -1 +1 @@\\n-a\\n+b\\n\"}}");
    turn_line(&t, "{\"method\":\"turn/diff/updated\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t1\",\"diff\":\"--- a/x\\n+++ b/x\\n@@ -1 +1,2 @@\\n-a\\n+b\\n+c\\n\"}}");
    CHECK(g_tcn == 0);   /* (as the turn ends, the last one) */
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"t1\",\"status\":\"completed\",\"items\":[]}}}");
    CHECK(g_tcn == 1 && g_tcs.files == 1 && g_tcs.add == 2 && g_tcs.del == 1 && !strcmp(g_tcs.f[0].path, "x"));
    turn_send(&t, "again");
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"t2\",\"status\":\"completed\",\"items\":[]}}}");
    CHECK(g_tcn == 1);   /* (no diff this turn: nothing said) */
    turn_free(&t);
    /* Claude Code: its rewind_files dry run for the turn's own message, asked as the turn ends */
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_set_options(&t, &o);
    turn_opened(&t);
    turn_send(&t, "make it");
    char u[40] = "";
    { const char *q = strstr(g_tw, "\"uuid\":\""); if (q) snprintf(u, 37, "%s", q + 8); }
    g_tw[0] = 0;
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\",\"session_id\":\"s\",\"total_cost_usd\":0}");
    CHECK(u[0] && strstr(g_tw, "\"request_id\":\"c3-rwf-chg\"") && strstr(g_tw, "\"dry_run\":true") && strstr(g_tw, u));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-rwf-chg\",\"response\":{\"canRewind\":true,\"filesChanged\":[\"a.js\"],\"insertions\":4,\"deletions\":0}}}");
    CHECK(g_tcn == 2 && g_tcs.files == 1 && g_tcs.add == 4 && !strcmp(g_tcs.f[0].path, "a.js"));
    turn_free(&t);
    TurnOpts no = { 0 };   /* in a repository: git's, not asked */
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_set_options(&t, &no);
    turn_opened(&t);
    turn_send(&t, "make it");
    g_tw[0] = 0;
    turn_line(&t, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\",\"session_id\":\"s\",\"total_cost_usd\":0}");
    CHECK(!strstr(g_tw, "c3-rwf-chg"));
    turn_free(&t);
}

static void test_codex_review(void)   /* roadmap 75: Codex reviews the changes, as review/start and its review items say */
{
    CxConn cc;
    memset(&cc, 0, sizeof cc);
    char *l = cx_review_start(&cc, "th_1", "baseBranch", "main", NULL);
    CHECK(l && strstr(l, "\"method\":\"review/start\"") && strstr(l, "\"target\":{\"type\":\"baseBranch\",\"branch\":\"main\"}") && strstr(l, "\"delivery\":\"inline\""));
    free(l);
    l = cx_review_start(&cc, "th_1", "commit", "abc123", "Fix the login");
    CHECK(l && strstr(l, "\"target\":{\"type\":\"commit\",\"sha\":\"abc123\",\"title\":\"Fix the login\"}"));
    free(l);
    Turn t;
    TurnSink sk = ts_sink();
    sk.running = ts_running;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    CHECK(!turn_review(&t, "uncommittedChanges", NULL, NULL, "what's not committed"));   /* (its thread isn't open yet) */
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    g_tw[0] = g_te[0] = 0;
    CHECK(turn_review(&t, "uncommittedChanges", NULL, NULL, "what's not committed") && t.busy && strstr(g_tw, "\"target\":{\"type\":\"uncommittedChanges\"}") && strstr(g_tw, "\"threadId\":\"th_1\""));
    char w[300];
    CHECK(rn_words(&g_rn, 0, w, sizeof w) && !strcmp(w, "Codex is reviewing what's not committed"));
    CHECK(!turn_review(&t, "uncommittedChanges", NULL, NULL, "x"));   /* (not while it works) */
    turn_line(&t, "{\"method\":\"turn/started\",\"params\":{\"turn\":{\"id\":\"turn_9\"}}}");
    turn_line(&t, "{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"enteredReviewMode\",\"id\":\"r0\",\"review\":\"current changes\"}}}");
    turn_line(&t, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"exitedReviewMode\",\"id\":\"r1\",\"review\":\"- app.js:3: the port is read before the config loads.\"}}}");
    CHECK(strstr(g_te, "text ### Codex's review of what's not committed\n\n- app.js:3: the port is read before the config loads.") && !g_rn.review[0]);
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_9\",\"status\":\"completed\",\"items\":[]}}}");
    CHECK(!t.busy && !t.review_of[0]);
    CHECK(turn_review(&t, "commit", "abc", "x", "the last commit"));
    char r[200];
    snprintf(r, sizeof r, "{\"id\":%d,\"error\":{\"code\":-32600,\"message\":\"no changes to review\"}}", t.cx.rpc_turn);
    g_te[0] = 0;
    turn_line(&t, r);
    CHECK(strstr(g_te, "no changes to review") && !t.busy);   /* refused: why, and it's over */
    turn_free(&t);
}

static void test_skill_set(void)   /* roadmap 70: a Codex skill turned off or on, as skills/config/write says */
{
    Turn t;
    TurnSink sk = ts_sink();
    sk.skill_set = ts_skill;
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    CHECK(!turn_skill_set(&t, "lint", "/s/lint/SKILL.md", 0));   /* (not started) */
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    g_tw[0] = 0;
    CHECK(turn_skill_set(&t, "lint", "/s/lint/SKILL.md", 0) && strstr(g_tw, "\"method\":\"skills/config/write\"") && strstr(g_tw, "\"path\":\"/s/lint/SKILL.md\"") && strstr(g_tw, "\"enabled\":false"));
    CHECK(!turn_skill_set(&t, "x", "/x", 1));   /* (one at a time) */
    char r[200];
    snprintf(r, sizeof r, "{\"id\":%d,\"result\":{\"effectiveEnabled\":false}}", t.skill_rid);
    g_tw[0] = 0;
    turn_line(&t, r);
    CHECK(g_skok == 1 && g_sken == 0 && !strcmp(g_skn, "lint") && strstr(g_tw, "\"method\":\"skills/list\""));   /* (and its list, again) */
    CHECK(turn_skill_set(&t, "lint", "/s/lint/SKILL.md", 1));
    snprintf(r, sizeof r, "{\"id\":%d,\"error\":{\"code\":-32603,\"message\":\"config is read-only\"}}", t.skill_rid);
    turn_line(&t, r);
    CHECK(g_skok == 0 && !strcmp(g_skw, "config is read-only"));
    turn_free(&t);
}

static char g_rwfj[1500]; static int g_rwfd = -1, g_rwfok = -1;
static void ts_rwf(void *c, int dry, int ok, const char *j) { (void)c; g_rwfd = dry; g_rwfok = ok; snprintf(g_rwfj, sizeof g_rwfj, "%s", j); }
static void test_rewind_files(void)   /* roadmap 71: a rewind's files without git, as Claude Code's rewind_files says (RewindFilesResult) */
{
    char *l = cs_rewind_files("u-1", 1);
    CHECK(l && !strcmp(l, "{\"type\":\"control_request\",\"request_id\":\"c3-rwf-dry\",\"request\":{\"subtype\":\"rewind_files\",\"user_message_id\":\"u-1\",\"dry_run\":true}}"));
    free(l);
    l = cs_rewind_files("u-1", 0);
    CHECK(l && strstr(l, "\"request_id\":\"c3-rwf\"") && !strstr(l, "dry_run"));
    free(l);
    char w[1400];
    CHECK(rewind_files_words("{\"canRewind\":true,\"filesChanged\":[\"src/a.js\",\"README.md\"],\"insertions\":12,\"deletions\":3}", 1, w, sizeof w) && !strcmp(w, "These 2 files go back as they were then (12 added, 3 removed lines undone): src/a.js, README.md."));
    CHECK(rewind_files_words("{\"canRewind\":true,\"filesChanged\":[\"a\"],\"skippedLinks\":1}", 0, w, sizeof w) && !strcmp(w, "Claude Code put back 1 file as it was then: a. 1 link left as it is."));
    CHECK(!rewind_files_words("{\"canRewind\":false,\"error\":\"File checkpointing is not enabled\"}", 1, w, sizeof w) && !strcmp(w, "Claude Code can't put the files back (File checkpointing is not enabled), so they stay as they are."));
    CHECK(rewind_files_words("{\"canRewind\":true,\"filesChanged\":[\"b\"],\"insertions\":1,\"deletions\":0}", 1, w, sizeof w) && !strcmp(w, "This file goes back as it was then (1 added, 0 removed lines undone): b."));
    CHECK(rewind_files_words("{\"canRewind\":true,\"filesChanged\":[]}", 1, w, sizeof w) && !strcmp(w, "Claude Code changed no files since then: none go back."));
    CHECK(!rewind_files_words("nope", 1, w, sizeof w));
    Turn t;
    TurnSink sk = ts_sink();
    sk.rewind_files = ts_rwf;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&t);
    g_tw[0] = 0;
    CHECK(turn_rewind_files(&t, "u-1", 1) && strstr(g_tw, "\"subtype\":\"rewind_files\""));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-rwf-dry\",\"response\":{\"canRewind\":true,\"filesChanged\":[\"a\"]}}}");
    CHECK(g_rwfd == 1 && g_rwfok == 1 && strstr(g_rwfj, "\"filesChanged\":[\"a\"]"));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-rwf\",\"error\":\"No checkpoint for that message\"}}");
    CHECK(g_rwfd == 0 && g_rwfok == 0 && !strcmp(g_rwfj, "No checkpoint for that message"));
    CHECK(!turn_rewind_files(&t, "", 1));
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    CHECK(!turn_rewind_files(&t, "u-1", 1));
    turn_free(&t);
}

static char g_hooksj[3000]; static int g_hooksok = -1, g_hookscx = -1;
static void ts_hooks(void *c, int cx, int ok, const char *j) { (void)c; g_hookscx = cx; g_hooksok = ok; snprintf(g_hooksj, sizeof g_hooksj, "%s", j); }
static void test_hooks_list(void)   /* roadmap 62: which hooks run, as Claude Code's get_hooks_listing and Codex's hooks/list say */
{
    char *md = hooks_claude_markdown("{\"events\":[],\"hooks\":[{\"event\":\"PreToolUse\",\"matcher\":\"Bash\",\"sourceLabel\":\"Project settings\",\"type\":\"command\",\"displayText\":\"./c.sh\",\"commandText\":\"./c.sh\",\"timeout\":30},"
                                     "{\"event\":\"Stop\",\"matcher\":\"\",\"sourceLabel\":\"User settings\",\"type\":\"command\",\"commandText\":\"notify-send done\",\"disabled\":true}],\"eventCatalog\":[]}");
    CHECK(md && strstr(md, "**Claude Code runs 1 hook here** (and some that are off).") && strstr(md, "### PreToolUse\n\n- `Bash`: `./c.sh` \xC2\xB7 Project settings \xC2\xB7 times out after 30 s\n") && strstr(md, "### Stop\n\n- `notify-send done` \xC2\xB7 User settings \xC2\xB7 **off**\n"));
    free(md);
    md = hooks_claude_markdown("{\"hooks\":[]}");
    CHECK(md && strstr(md, "**No hooks run here**"));
    free(md);
    CHECK(!hooks_claude_markdown("{}") && !hooks_codex_markdown("{}"));
    md = hooks_codex_markdown("{\"data\":[{\"cwd\":\"/w\",\"hooks\":[{\"eventName\":\"preToolUse\",\"matcher\":\"shell\",\"handlerType\":\"command\",\"command\":\"python lint.py\",\"source\":\"project\",\"sourcePath\":\"/w/.codex/hooks.json\",\"enabled\":true,\"trustStatus\":\"untrusted\"},"
                              "{\"eventName\":\"stop\",\"handlerType\":\"mcpTool\",\"server\":\"gh\",\"tool\":\"notify\",\"source\":\"user\",\"enabled\":false,\"trustStatus\":\"trusted\"}],\"errors\":[{\"path\":\"/w/bad.json\",\"message\":\"expected a list\"}],\"warnings\":[\"Hooks are experimental\"]}]}");
    CHECK(md && strstr(md, "**Codex runs 1 hook here** (and some that are off).") && strstr(md, "- `shell`: `python lint.py` \xC2\xB7 the project's settings (`/w/.codex/hooks.json`) \xC2\xB7 **not trusted yet: it doesn't run until you trust it**\n"));
    CHECK(md && strstr(md, "- `gh.notify (an MCP tool)` \xC2\xB7 your settings \xC2\xB7 **off**\n") && strstr(md, "**Couldn't read** `/w/bad.json`: expected a list") && strstr(md, "Hooks are experimental"));
    free(md);
    char *l = cs_hooks_listing();
    CHECK(l && !strcmp(l, "{\"type\":\"control_request\",\"request_id\":\"c3-hooks\",\"request\":{\"subtype\":\"get_hooks_listing\"}}"));
    free(l);
    Turn t;
    TurnSink sk = ts_sink();
    sk.hooks = ts_hooks;
    turn_init(&t, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&t);
    CHECK(turn_hooks(&t));
    turn_line(&t, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-hooks\",\"response\":{\"hooks\":[]}}}");
    CHECK(g_hooksok == 1 && g_hookscx == 0 && strstr(g_hooksj, "\"hooks\":[]"));
    turn_free(&t);
    turn_init(&t, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&t);
    CHECK(!turn_hooks(&t));   /* (no thread yet) */
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    g_tw[0] = 0;
    CHECK(turn_hooks(&t) && strstr(g_tw, "\"method\":\"hooks/list\"") && strstr(g_tw, "\"threadId\":\"th_1\""));
    char resp[200];
    snprintf(resp, sizeof resp, "{\"id\":%d,\"result\":{\"data\":[]}}", t.hooks_rid);
    turn_line(&t, resp);
    CHECK(g_hooksok == 1 && g_hookscx == 1 && strstr(g_hooksj, "\"data\":[]"));
    turn_free(&t);
}

static void test_setup_warnings(void)   /* roadmap 63: the agents' warnings about their own setup, in words */
{
    char w[900];
    cJSON *p = cJSON_Parse("{\"summary\":\"Unknown key `sandbox_mod` in config.\",\"details\":\"Did you mean `sandbox_mode`?\",\"path\":\"/home/me/.codex/config.toml\",\"range\":{\"start\":{\"line\":4,\"column\":1},\"end\":{\"line\":4,\"column\":12}}}");
    CHECK(as_codex("configWarning", p, w, sizeof w) == AS_WARNING && !strcmp(w, "Codex's settings: Unknown key `sandbox_mod` in config (in /home/me/.codex/config.toml, line 4). Did you mean `sandbox_mode`?"));
    cJSON_Delete(p);
    p = cJSON_Parse("{\"samplePaths\":[\"C:\\\\proj\\\\build\",\"C:\\\\tools\"],\"extraCount\":2,\"failedScan\":false}");
    CHECK(as_codex("windows/worldWritableWarning", p, w, sizeof w) == AS_WARNING && !strcmp(w, "Codex's sandbox can't protect folders that anyone on this computer can write to: C:\\proj\\build, C:\\tools, and 2 more. Make them writable only by you (their Properties, Security)."));
    cJSON_Delete(p);
    p = cJSON_Parse("{\"samplePaths\":[],\"extraCount\":0,\"failedScan\":true}");
    CHECK(as_codex("windows/worldWritableWarning", p, w, sizeof w) == AS_WARNING && strstr(w, "couldn't check which folders"));
    cJSON_Delete(p);
    p = cJSON_Parse("{\"message\":\"This thread asked to read files outside the project\",\"threadId\":\"t\"}");
    CHECK(as_codex("guardianWarning", p, w, sizeof w) == AS_WARNING && !strcmp(w, "Codex's safety checks warn: This thread asked to read files outside the project."));
    cJSON_Delete(p);
    char id[64];
    cJSON *m = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"notification\",\"key\":\"k\",\"text\":\"Claude Code 2.1.333 is available\",\"priority\":\"low\",\"uuid\":\"u\",\"session_id\":\"s\"}");
    CHECK(as_claude(m, w, sizeof w, id, sizeof id) == AS_NOTICE && !strcmp(w, "Claude Code 2.1.333 is available."));
    cJSON_Delete(m);
    m = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"notification\",\"key\":\"k\",\"text\":\"A rule was skipped\",\"priority\":\"immediate\",\"uuid\":\"u\",\"session_id\":\"s\"}");
    CHECK(as_claude(m, w, sizeof w, id, sizeof id) == AS_WARNING);
    cJSON_Delete(m);
    CsEvent ev[4];
    int n = cs_parse("{\"type\":\"system\",\"subtype\":\"notification\",\"key\":\"k\",\"text\":\"x\",\"priority\":\"low\",\"uuid\":\"u\",\"session_id\":\"s\"}", ev, 4);
    CHECK(n == 1);   /* (passed on, to be said) */
    cs_free(ev, n);
}

/* ---- what Claude Code did to the repository (roadmap 91), as Claude Code 2.1.334 says it ---- */
static int g_ag_n; static char g_ag_kind[24], g_ag_br[160], g_ag_words[1200]; static int g_ag_what;
static void ag_sink(void *c, const char *kind, const char *branch, const char *words, int what)
{
    (void)c; g_ag_n++;
    snprintf(g_ag_kind, sizeof g_ag_kind, "%s", kind ? kind : ""); snprintf(g_ag_br, sizeof g_ag_br, "%s", branch ? branch : "");
    snprintf(g_ag_words, sizeof g_ag_words, "%s", words ? words : ""); g_ag_what = what;
}
static void test_agent_git(void)
{
    char w[1200], k[24], b[160];
    cJSON *j = cJSON_Parse("{\"commit\":{\"sha\":\"fc86089\",\"kind\":\"committed\",\"branch\":\"main\"},\"push\":{\"branch\":\"main\"}}");   /* (as it said it here) */
    CHECK(ag_words(j, w, sizeof w) == (AG_COMMIT | AG_PUSH) && !strcmp(w, "Claude Code committed fc86089 on main and pushed main."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"commit\":{\"sha\":\"0123456789abcdef\",\"kind\":\"amended\"}}");
    CHECK(ag_words(j, w, sizeof w) == AG_COMMIT && !strcmp(w, "Claude Code amended its last commit (now 0123456)."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"commit\":{\"sha\":\"abc1234\",\"kind\":\"cherry-picked\",\"branch\":\"fix\"},\"branch\":{\"ref\":\"main\",\"action\":\"rebased\"},\"push\":{}}");
    CHECK(ag_words(j, w, sizeof w) == (AG_COMMIT | AG_PUSH | AG_BRANCH) && !strcmp(w, "Claude Code cherry-picked a commit as abc1234 on fix, pushed and rebased onto main."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"pr\":{\"number\":12,\"url\":\"https://github.com/o/r/pull/12\",\"action\":\"created\"},\"push\":{\"branch\":\"feat\"}}");
    CHECK(ag_words(j, w, sizeof w) == (AG_PUSH | AG_PR) && !strcmp(w, "Claude Code pushed feat and opened pull request #12 (https://github.com/o/r/pull/12)."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"branch\":{\"ref\":\"feat\",\"action\":\"merged\"},\"pr\":{\"number\":3,\"action\":\"ready\"}}");
    CHECK(ag_words(j, w, sizeof w) == (AG_BRANCH | AG_PR) && !strcmp(w, "Claude Code merged feat and marked pull request #3 ready for review."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"pr\":{\"number\":3,\"action\":\"merged\",\"changed\":false}}");   /* (gh had nothing to do: nothing said) */
    CHECK(ag_words(j, w, sizeof w) == 0 && !w[0]);
    cJSON_Delete(j);
    j = cJSON_Parse("{}");
    CHECK(ag_words(j, w, sizeof w) == 0 && ag_words(NULL, w, sizeof w) == 0);
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"vcs_state_changed\",\"kind\":\"push\",\"branch\":\"main\",\"cwd\":\"/w\"}");
    CHECK(ag_vcs(j, k, sizeof k, b, sizeof b) == 1 && !strcmp(k, "push") && !strcmp(b, "main"));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"vcs_state_changed\",\"kind\":\"merge\",\"cwd\":\"/w\"}");
    CHECK(ag_vcs(j, k, sizeof k, b, sizeof b) == 1 && !strcmp(k, "merge") && !b[0]);
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"status\"}");
    CHECK(ag_vcs(j, k, sizeof k, b, sizeof b) == 0);
    cJSON_Delete(j);
    /* read from Claude Code's lines, and passed on by the engine: the signal as it comes; the words with the tool's result */
    CsEvent ev[8];
    int n = cs_parse("{\"type\":\"system\",\"subtype\":\"vcs_state_changed\",\"kind\":\"commit\",\"branch\":\"main\",\"cwd\":\"/w\",\"uuid\":\"u\",\"session_id\":\"s\"}", ev, 8);
    CHECK(n == 1 && ev[0].kind == CS_GIT && !strcmp(ev[0].tool, "vcs"));
    cs_free(ev, n);
    n = cs_parse("{\"type\":\"user\",\"message\":{\"role\":\"user\",\"content\":[{\"tool_use_id\":\"tu1\",\"type\":\"tool_result\",\"content\":\"[main fc86089] add b\",\"is_error\":false}]},\"tool_use_result\":{\"stdout\":\"[main fc86089] add b\",\"gitOperation\":{\"commit\":{\"sha\":\"fc86089\",\"kind\":\"committed\",\"branch\":\"main\"},\"push\":{\"branch\":\"main\"}}}}", ev, 8);
    CHECK(n == 2 && ev[0].kind == CS_TOOL_RESULT && ev[1].kind == CS_GIT && !strcmp(ev[1].tool, "op"));
    cs_free(ev, n);
    Turn tg; TurnSink sg = ts_sink(); sg.git = ag_sink;
    g_ag_n = 0;
    turn_init(&tg, TK_CLAUDE, "/w", NULL, NULL, NULL, sg);
    turn_opened(&tg);
    turn_send(&tg, "commit and push");
    turn_line(&tg, "{\"type\":\"system\",\"subtype\":\"vcs_state_changed\",\"kind\":\"push\",\"branch\":\"main\",\"cwd\":\"/w\"}");
    CHECK(g_ag_n == 1 && !strcmp(g_ag_kind, "push") && !strcmp(g_ag_br, "main") && !g_ag_words[0]);
    turn_line(&tg, "{\"type\":\"user\",\"message\":{\"role\":\"user\",\"content\":[{\"tool_use_id\":\"tu1\",\"type\":\"tool_result\",\"content\":\"ok\"}]},\"tool_use_result\":{\"gitOperation\":{\"commit\":{\"sha\":\"fc86089\",\"kind\":\"committed\",\"branch\":\"main\"},\"push\":{\"branch\":\"main\"}}}}");
    CHECK(g_ag_n == 2 && !g_ag_kind[0] && !strcmp(g_ag_words, "Claude Code committed fc86089 on main and pushed main.") && g_ag_what == (AG_COMMIT | AG_PUSH));
    turn_free(&tg);
}

static char g_fbn[400], g_fb_ran[96];   /* (roadmap 90b) */
static void fb_notice(void *c, const char *text) { (void)c; snprintf(g_fbn, sizeof g_fbn, "%s", text); }
static void fb_done(void *c, int failed, const char *why, double cost, double secs) { (void)failed; (void)why; (void)cost; (void)secs; snprintf(g_fb_ran, sizeof g_fb_ran, "%s", ((Turn *)c)->ran_on); }
static void test_agent_say(void)
{
    char w[700], id[96];
    cJSON *j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"permission_denied\",\"tool_name\":\"Bash\",\"tool_use_id\":\"tu_9\",\"decision_reason_type\":\"classifier\",\"decision_reason\":\"\\u001b[1mIt deletes files\\u001b[0m outside the project\",\"message\":\"Permission denied\"}");
    CHECK(as_claude(j, w, sizeof w, id, sizeof id) == AS_REFUSED && !strcmp(w, "Auto mode didn't allow Bash: It deletes files outside the project.") && !strcmp(id, "tu_9"));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"permission_denied\",\"tool_name\":\"Edit\",\"tool_use_id\":\"t\",\"decision_reason_type\":\"rule\",\"message\":\"Denied by rule Edit(.env)\"}");
    CHECK(as_claude(j, w, sizeof w, id, sizeof id) == AS_REFUSED && !strcmp(w, "A permission rule didn't allow Edit: Denied by rule Edit(.env)."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"model_refusal_fallback\",\"trigger\":\"refusal\",\"direction\":\"retry\",\"original_model\":\"claude-opus-5-5\",\"fallback_model\":\"claude-sonnet-5-5\",\"request_id\":null,\"api_refusal_explanation\":\"The request touched a restricted topic\",\"content\":\"x\"}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_SWITCHED && !strcmp(w, "Claude switched from claude-opus-5-5 to claude-sonnet-5-5 after the model declined a request: The request touched a restricted topic."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"model_refusal_fallback\",\"direction\":\"revert\",\"original_model\":\"a\",\"fallback_model\":\"claude-opus-5-5\",\"content\":\"x\"}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_SWITCHED && !strcmp(w, "Claude switched back to claude-opus-5-5."));
    cJSON_Delete(j);
    /* the turn's model failed, and it went on with the other one (roadmap 90): Claude Code's words, as Claude Code 2.1.334 said them; for this turn only */
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"model_fallback\",\"trigger\":\"model_not_found\",\"original_model\":\"claude-nonexistent-9\",\"fallback_model\":\"claude-sonnet-5-5\",\"content\":\"Switched to Sonnet 5.5 because claude-nonexistent-9 is not available\"}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_SWITCHED && !strcmp(w, "Switched to Sonnet 5.5 because claude-nonexistent-9 is not available. Only for this turn: your next message tries claude-nonexistent-9 first."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"model_fallback\",\"trigger\":\"overloaded\",\"original_model\":\"claude-opus-5-5\",\"fallback_model\":\"claude-sonnet-5-5\"}");   /* (no words: c3code's, from its trigger) */
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_SWITCHED && !strcmp(w, "Claude Code went on with claude-sonnet-5-5: claude-opus-5-5 is overloaded. Only for this turn: your next message tries claude-opus-5-5 first."));
    cJSON_Delete(j);
    CHECK(fallback_would_help("There's an issue with the selected model (claude-nonexistent-9). It may not exist or you may not have access to it.") && fallback_would_help("API Error: 529 Overloaded")
          && !fallback_would_help("You've hit your weekly limit.") && !fallback_would_help(NULL));   /* (a failure another model would have taken) */
    /* declined, and no other model took it (roadmap 72): said, with why; the request back in the message box when it was yours */
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"model_refusal_no_fallback\",\"original_model\":\"claude-opus-5-5\",\"request_id\":null,\"api_refusal_category\":\"cyber\",\"api_refusal_explanation\":\"\\u001b[2mIt asked for working malware\\u001b[0m\",\"refused_user_message_uuid\":\"u-7\",\"content\":\"x\",\"uuid\":\"z\",\"session_id\":\"s\"}");
    CHECK(as_claude(j, w, sizeof w, id, sizeof id) == AS_DECLINED && !strcmp(id, "u-7")
          && !strcmp(w, "The model (claude-opus-5-5) declined your request (cyber): It asked for working malware. Your request is back in the message box: change it and send it again."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"model_refusal_no_fallback\",\"original_model\":\"m\",\"refused_user_message_uuid\":null,\"content\":\"x\"}");
    CHECK(as_claude(j, w, sizeof w, id, sizeof id) == AS_WARNING && !strcmp(w, "The model (m) declined to go on."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"informational\",\"content\":\"Effort lowered to high: your admin caps it\",\"level\":\"warning\"}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_WARNING && !strcmp(w, "Effort lowered to high: your admin caps it."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"informational\",\"content\":\"Tip.\",\"level\":\"suggestion\"}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_NOTICE && !strcmp(w, "Tip."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"session_writes_lost\",\"error_code\":\"ENOSPC\",\"lost\":[\"transcript\"]}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_LOST && strstr(w, "couldn't save this session (the disk is full), so it can't be resumed later"));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"init\"}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_NONE);
    cJSON_Delete(j);
    j = cJSON_Parse("{\"fromModel\":\"gpt-5.5\",\"toModel\":\"gpt-5.5-safe\",\"reason\":\"highRiskCyberActivity\",\"threadId\":\"t\",\"turnId\":\"u\"}");
    CHECK(as_codex("model/rerouted", j, w, sizeof w) == AS_SWITCHED && !strcmp(w, "Codex switched from gpt-5.5 to gpt-5.5-safe: its safety checks saw the request as high-risk cyber activity."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"summary\":\"The chat completions wire API\",\"details\":\"Use responses instead.\"}");
    CHECK(as_codex("deprecationNotice", j, w, sizeof w) == AS_NOTICE && !strcmp(w, "Codex says this is going away: The chat completions wire API Use responses instead."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"message\":\"Sandbox is off\"}");
    CHECK(as_codex("warning", j, w, sizeof w) == AS_WARNING && !strcmp(w, "Sandbox is off."));
    cJSON_Delete(j);
    /* a conversation that started again (roadmap 49): said, with why; its new id */
    {
        char rid[96];
        j = cJSON_Parse("{\"type\":\"conversation_reset\",\"new_conversation_id\":\"c-new\",\"uuid\":\"c-new\",\"session_id\":\"old\",\"trigger\":\"clear\"}");
        CHECK(as_claude(j, w, sizeof w, rid, sizeof rid) == AS_RESET && !strcmp(rid, "c-new") && !strcmp(w, "Claude's context was cleared (/clear): it starts again from here, without what came before."));
        cJSON_Delete(j);
        j = cJSON_Parse("{\"type\":\"conversation_reset\",\"new_conversation_id\":\"c2\",\"trigger\":\"plan_mode_exit\"}");
        CHECK(as_claude(j, w, sizeof w, rid, sizeof rid) == AS_RESET && strstr(w, "as the plan was approved with a fresh context"));
        cJSON_Delete(j);
        Turn tr; TurnSink sr = ts_sink();
        g_te[0] = 0;
        turn_init(&tr, TK_CLAUDE, "/w", NULL, "s-old", NULL, sr);
        turn_opened(&tr);
        turn_line(&tr, "{\"type\":\"conversation_reset\",\"new_conversation_id\":\"s-new\",\"uuid\":\"s-new\",\"trigger\":\"clear\"}");
        CHECK(!strcmp(tr.session, "s-new") && strstr(g_te, "session s-new"));   /* what's resumed next */
        turn_free(&tr);
    }
    /* what Claude recalled; a link question that's done (roadmap 50) */
    {
        char eid[96];
        j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"memory_recall\",\"mode\":\"select\",\"memories\":[{\"path\":\"/home/me/.claude/memory/style.md\",\"scope\":\"personal\"},{\"path\":\"C:\\\\team\\\\review-rules.md\",\"scope\":\"team\"}]}");
        CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_MEMORY && !strcmp(w, "Claude recalled 2 memories: style.md (yours), review-rules.md (your team's)."));
        cJSON_Delete(j);
        j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"elicitation_complete\",\"mcp_server_name\":\"github\",\"elicitation_id\":\"e7\"}");
        CHECK(as_claude(j, w, sizeof w, eid, sizeof eid) == AS_SIGNED_IN && !strcmp(eid, "e7") && !strcmp(w, "The MCP server github says what its link asked for is done."));
        cJSON_Delete(j);
        Turn te; TurnSink se = ts_sink(); se.said = as_sink;
        g_tw[0] = g_te[0] = 0; g_as_n = 0;
        turn_init(&te, TK_CLAUDE, "/w", NULL, NULL, NULL, se);
        turn_opened(&te);
        turn_line(&te, "{\"type\":\"control_request\",\"request_id\":\"el-1\",\"request\":{\"subtype\":\"elicitation\",\"mcp_server_name\":\"github\",\"message\":\"Sign in\",\"mode\":\"url\",\"url\":\"https://github.com/login/device\",\"elicitation_id\":\"e7\"}}");
        CHECK(te.ask.id && !strcmp(te.ask.elicit_id, "e7"));
        turn_line(&te, "{\"type\":\"system\",\"subtype\":\"elicitation_complete\",\"mcp_server_name\":\"github\",\"elicitation_id\":\"e7\"}");
        CHECK(!te.ask.id && strstr(g_tw, "\"request_id\":\"el-1\"") && strstr(g_tw, "\"action\":\"accept\"") && g_as_n == 1 && g_as_kind == AS_SIGNED_IN && strstr(g_te, "ask gone"));   /* answered for you, and closed */
        turn_free(&te);
    }
    /* hooks (roadmap 47): one that blocked or failed, said; one that succeeded, not */
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"hook_response\",\"hook_id\":\"h\",\"hook_name\":\"check-secrets\",\"hook_event\":\"PreToolUse\",\"output\":\"\",\"stdout\":\"\",\"stderr\":\"Refusing: .env would be committed\\n\",\"exit_code\":2,\"outcome\":\"error\"}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_HOOK && !strcmp(w, "A PreToolUse hook (check-secrets) blocked a step: Refusing: .env would be committed."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"hook_response\",\"hook_name\":\"fmt\",\"hook_event\":\"PostToolUse\",\"output\":\"\",\"stdout\":\"\",\"stderr\":\"\",\"exit_code\":127,\"outcome\":\"error\"}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_HOOK && !strcmp(w, "A PostToolUse hook (fmt) failed (exit code 127)."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"hook_response\",\"hook_name\":\"ok\",\"hook_event\":\"Stop\",\"output\":\"\",\"stdout\":\"\",\"stderr\":\"\",\"exit_code\":0,\"outcome\":\"success\"}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_NONE);
    cJSON_Delete(j);
    j = cJSON_Parse("{\"run\":{\"id\":\"r\",\"eventName\":\"preToolUse\",\"status\":\"blocked\",\"entries\":[{\"kind\":\"stderr\",\"text\":\"No pushes on Friday\"}],\"startedAt\":1},\"threadId\":\"t\"}");
    CHECK(as_codex("hook/completed", j, w, sizeof w) == AS_HOOK && !strcmp(w, "A Codex preToolUse hook blocked a step: No pushes on Friday."));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"run\":{\"id\":\"r\",\"eventName\":\"stop\",\"status\":\"completed\",\"entries\":[]},\"threadId\":\"t\"}");
    CHECK(as_codex("hook/completed", j, w, sizeof w) == AS_NONE);
    cJSON_Delete(j);
    /* what needs you: a session that can't be resumed */
    FocusThread ft[1] = { { 1, "A", 0, 0, 0, 0, 0, 0, 10, 1 } };
    FocusItem fi[2];
    CHECK(focus_items(ft, 1, fi, 2) == 1 && fi[0].kind == FI_LOST && strstr(fi[0].reason, "can't be resumed"));
    FocusThread ft2[1] = { { 2, "B", 0, 0, 0, 0, 0, 0, 10, 0, 1 } };
    CHECK(focus_items(ft2, 1, fi, 2) == 1 && fi[0].kind == FI_TASK_FAILED && !strcmp(fi[0].reason, "a background task failed"));
    /* from the engine: the words, and the refused step failed in the trace */
    Turn tn; TurnSink sk = ts_sink(); sk.said = as_sink; sk.trace = as_trace;
    g_as_n = 0; g_as_trace[0] = 0;
    turn_init(&tn, TK_CLAUDE, "/w", NULL, NULL, NULL, sk);
    turn_trace_on(&tn, 1, 0, "claude", "s1", "/w", "1.67", "box");
    turn_opened(&tn);
    turn_send(&tn, "clean up");
    turn_line(&tn, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu_r\",\"name\":\"Bash\",\"input\":{\"command\":\"rm -rf /\"}}]}}");
    turn_line(&tn, "{\"type\":\"system\",\"subtype\":\"permission_denied\",\"tool_name\":\"Bash\",\"tool_use_id\":\"tu_r\",\"decision_reason_type\":\"classifier\",\"decision_reason\":\"It deletes everything\",\"message\":\"m\"}");
    CHECK(g_as_n == 1 && g_as_kind == AS_REFUSED && !strcmp(g_as_text, "Auto mode didn't allow Bash: It deletes everything."));
    turn_line(&tn, "{\"type\":\"result\",\"subtype\":\"success\",\"total_cost_usd\":0.1}");
    CHECK(strstr(g_as_trace, "execute_tool Bash") && strstr(g_as_trace, "\"code\":2"));
    {   /* a fallback's taken-back reply (roadmap 72): said, where it was shown; replies it didn't take back, not */
        Turn tf; TurnSink sf = ts_sink(); sf.said = as_sink;
        g_as_n = 0;
        turn_init(&tf, TK_CLAUDE, "/w", NULL, NULL, NULL, sf);
        turn_opened(&tf);
        turn_line(&tf, "{\"type\":\"assistant\",\"uuid\":\"a-1\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Sure, here is how\"}]}}");
        CHECK(tf.ntext_uuid == 1 && !strcmp(tf.text_uuid[0], "a-1"));
        turn_line(&tf, "{\"type\":\"system\",\"subtype\":\"model_refusal_fallback\",\"direction\":\"retry\",\"original_model\":\"a\",\"fallback_model\":\"b\",\"retracted_message_uuids\":[\"a-1\",\"tr-9\"],\"content\":\"x\"}");
        CHECK(g_as_n == 1 && g_as_kind == AS_SWITCHED && !strcmp(g_as_text, "Claude switched from a to b after the model declined a request. The reply it began above is taken back: what follows is the new model's."));
        turn_line(&tf, "{\"type\":\"system\",\"subtype\":\"model_refusal_fallback\",\"direction\":\"retry\",\"original_model\":\"a\",\"fallback_model\":\"b\",\"retracted_message_uuids\":[\"q\"],\"content\":\"x\"}");
        CHECK(g_as_n == 2 && !strstr(g_as_text, "taken back"));
        turn_line(&tf, "{\"type\":\"system\",\"subtype\":\"model_refusal_no_fallback\",\"original_model\":\"a\",\"refused_user_message_uuid\":\"u\",\"content\":\"x\"}");
        CHECK(g_as_n == 3 && g_as_kind == AS_DECLINED && strstr(g_as_text, "back in the message box"));
        turn_free(&tf);
    }
    {   /* another model when its fails (roadmap 90b): said; the turn's end knows the model it ran on, then forgets it; with none set, a failed turn gets the front end's hint */
        Turn tb; TurnSink sb = ts_sink(); sb.said = as_sink; sb.notice = fb_notice; sb.turn_done = fb_done; sb.ctx = &tb;
        g_as_n = 0; g_fbn[0] = g_fb_ran[0] = 0;
        turn_init(&tb, TK_CLAUDE, "/w", NULL, NULL, NULL, sb);
        TurnOpts bo = { .fallback_hint = "Choose another model." };
        turn_set_options(&tb, &bo);
        turn_opened(&tb);
        turn_send(&tb, "hello");
        turn_line(&tb, "{\"type\":\"system\",\"subtype\":\"model_fallback\",\"trigger\":\"model_not_found\",\"original_model\":\"m-gone\",\"fallback_model\":\"claude-sonnet-5-5\",\"content\":\"Switched to Sonnet 5.5 because m-gone is not available\"}");
        CHECK(g_as_n == 1 && g_as_kind == AS_SWITCHED && !strncmp(g_as_text, "Switched to Sonnet 5.5 because m-gone is not available. Only for this turn", 74));
        turn_line(&tb, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"total_cost_usd\":0.1}");
        CHECK(!strcmp(g_fb_ran, "claude-sonnet-5-5") && !tb.ran_on[0] && !g_fbn[0]);
        turn_send(&tb, "again");
        turn_line(&tb, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"There's an issue with the selected model (m-gone). It may not exist or you may not have access to it.\",\"total_cost_usd\":0}");
        CHECK(!g_fb_ran[0] && !strcmp(g_fbn, "Choose another model."));
        g_fbn[0] = 0;
        turn_send(&tb, "and again");
        turn_line(&tb, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"You've hit your weekly limit.\",\"total_cost_usd\":0}");
        CHECK(!g_fbn[0]);   /* (another model wouldn't have taken it) */
        turn_free(&tb);
    }
    turn_free(&tn);
    g_as_n = 0;
    turn_init(&tn, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&tn);
    turn_line(&tn, "{\"method\":\"model/rerouted\",\"params\":{\"fromModel\":\"a\",\"toModel\":\"b\",\"reason\":\"highRiskCyberActivity\",\"threadId\":\"t\",\"turnId\":\"u\"}}");
    CHECK(g_as_n == 1 && g_as_kind == AS_SWITCHED && !strncmp(g_as_text, "Codex switched from a to b", 26));
    turn_free(&tn);
}

/* ---- work that outlives the turn (roadmap 44) ---- */
static int g_at_n, g_at_ended;
static void at_sink(void *c, const AtList *l, int ended) { (void)c; (void)l; g_at_n++; g_at_ended = ended; }
static void test_agent_tasks(void)
{
    AtList l; memset(&l, 0, sizeof l);
    int w = -1;
    cJSON *j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"b1\",\"tool_use_id\":\"tu_1\",\"description\":\"Run the full\\ntest suite\",\"task_type\":\"local_bash\",\"is_backgrounded\":true}");
    CHECK(at_apply(&l, j, &w) == AT_CHANGED && l.n == 1 && !strcmp(l.t[0].desc, "Run the full test suite") && !strcmp(l.t[0].kind, "local_bash") && l.t[0].background && at_running(&l) == 1);
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"amb\",\"description\":\"housekeeping\",\"ambient\":true}");
    CHECK(at_apply(&l, j, &w) == AT_NONE && l.n == 1);   /* Claude Code's own: left out */
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"s1\",\"description\":\"Find the auth code\",\"subagent_type\":\"Explore\"}");
    CHECK(at_apply(&l, j, &w) == AT_CHANGED && l.n == 2 && !l.t[1].background && !strcmp(l.t[1].kind, "Explore"));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"task_progress\",\"task_id\":\"b1\",\"description\":\"x\",\"usage\":{\"total_tokens\":900,\"tool_uses\":3,\"duration_ms\":4000},\"last_tool_name\":\"Bash\"}");
    CHECK(at_apply(&l, j, &w) == AT_CHANGED && l.t[0].tool_uses == 3 && l.t[0].tokens == 900 && !strcmp(l.t[0].last_tool, "Bash"));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"background_tasks_changed\",\"tasks\":[{\"task_id\":\"s1\",\"task_type\":\"local_agent\",\"description\":\"Find the auth code\"},{\"task_id\":\"b1\",\"task_type\":\"local_bash\",\"description\":\"x\"}]}");
    CHECK(at_apply(&l, j, &w) == AT_CHANGED && l.t[1].background);   /* moved to the background */
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"task_notification\",\"task_id\":\"b1\",\"status\":\"completed\",\"output_file\":\"/tmp/b1.out\",\"summary\":\"212 passed\",\"usage\":{\"total_tokens\":1000,\"tool_uses\":4,\"duration_ms\":9000}}");
    CHECK(at_apply(&l, j, &w) == AT_ENDED && w == 0 && l.t[0].state == AT_DONE && l.t[0].tool_uses == 4 && at_running(&l) == 1);
    cJSON_Delete(j);
    char m[800];
    at_end_words(&l.t[0], m, sizeof m);
    CHECK(!strcmp(m, "A background task finished: Run the full test suite. 212 passed. Its output: /tmp/b1.out"));
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"task_notification\",\"task_id\":\"s1\",\"status\":\"failed\",\"output_file\":\"\",\"summary\":\"It couldn't read the folder.\"}");
    CHECK(at_apply(&l, j, &w) == AT_ENDED && w == 1 && l.t[1].state == AT_FAILED);
    cJSON_Delete(j);
    at_end_words(&l.t[1], m, sizeof m);
    CHECK(!strcmp(m, "A background task failed: Find the auth code. It couldn't read the folder."));
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"b2\",\"description\":\"Watch the build\",\"is_backgrounded\":true}");
    at_apply(&l, j, &w);
    cJSON_Delete(j);
    at_forget_ended(&l);
    CHECK(l.n == 1 && !strcmp(l.t[0].id, "b2"));   /* a new turn: what's still running stays */
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"task_notification\",\"task_id\":\"early\",\"description\":\"Before c3code\",\"status\":\"stopped\",\"output_file\":\"\",\"summary\":\"\"}");
    CHECK(at_apply(&l, j, &w) == AT_ENDED && l.t[w].state == AT_STOPPED && !strcmp(l.t[w].desc, "Before c3code"));
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"init\"}");
    CHECK(at_apply(&l, j, &w) == AT_NONE);
    cJSON_Delete(j);
    /* from the engine: each change, and which ended; ended ones go at the next turn */
    Turn tn; TurnSink sk = ts_sink(); sk.tasks = at_sink;
    g_at_n = 0; g_at_ended = -2;
    turn_init(&tn, TK_CLAUDE, "/w", NULL, NULL, NULL, sk);
    turn_opened(&tn);
    turn_send(&tn, "go");
    turn_line(&tn, "{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"b1\",\"description\":\"Run the tests\",\"is_backgrounded\":true}");
    CHECK(g_at_n == 1 && g_at_ended == -1 && tn.tasks.n == 1);
    turn_line(&tn, "{\"type\":\"result\",\"subtype\":\"success\",\"total_cost_usd\":0}");
    turn_line(&tn, "{\"type\":\"system\",\"subtype\":\"task_notification\",\"task_id\":\"b1\",\"status\":\"completed\",\"output_file\":\"\",\"summary\":\"ok\"}");
    CHECK(g_at_n == 2 && g_at_ended == 0 && tn.tasks.t[0].state == AT_DONE);   /* between turns too */
    turn_send(&tn, "next");
    CHECK(tn.tasks.n == 0);
    turn_free(&tn);
}

/* ---- MCP servers that didn't start (roadmap 45) ---- */
static char g_ms_words[600]; static int g_ms_n, g_ms_state;
static void ms_sink(void *c, const McpSt *st, const char *w) { (void)c; g_ms_n++; g_ms_state = st->state; snprintf(g_ms_words, sizeof g_ms_words, "%s", w); }
static char g_cp_plan[600], g_cp_note[600]; static int g_cp_n;
static void cp_plan(void *c, const char *l) { (void)c; g_cp_n++; snprintf(g_cp_plan, sizeof g_cp_plan, "%s", l); }
static void cp_note(void *c, const char *x) { (void)c; snprintf(g_cp_note, sizeof g_cp_note, "%s", x); }
static void test_codex_plan(void)   /* Codex's plan (roadmap 46): kept as it changes; passed on once, as the turn ends, with why it last changed */
{
    Turn tn; TurnSink sk = ts_sink(); sk.plan = cp_plan; sk.notice = cp_note;
    g_cp_n = 0; g_cp_note[0] = 0;
    turn_init(&tn, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&tn);
    turn_line(&tn, "{\"method\":\"turn/plan/updated\",\"params\":{\"threadId\":\"t\",\"turnId\":\"u\",\"explanation\":null,\"plan\":[{\"step\":\"Read it\",\"status\":\"inProgress\"},{\"step\":\"Fix it\",\"status\":\"pending\"}]}}");
    turn_line(&tn, "{\"method\":\"turn/plan/updated\",\"params\":{\"threadId\":\"t\",\"turnId\":\"u\",\"explanation\":\"It reads PORT as a string\",\"plan\":[{\"step\":\"Read it\",\"status\":\"completed\"},{\"step\":\"Fix it\",\"status\":\"inProgress\"},{\"step\":\"Test it\",\"status\":\"pending\"}]}}");
    CHECK(g_cp_n == 0);   /* not yet */
    turn_line(&tn, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"u\",\"status\":\"completed\"}}}");
    CHECK(g_cp_n == 1 && !strcmp(g_cp_plan, "x Read it\n> Fix it\n  Test it") && !strcmp(g_cp_note, "Why Codex changed its plan: It reads PORT as a string"));
    turn_line(&tn, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"v\",\"status\":\"completed\"}}}");
    CHECK(g_cp_n == 1);   /* a turn with no plan: none */
    turn_free(&tn);
}
static void test_mcp_status(void)
{
    McpSt m[8];
    char w[600];
    cJSON *j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"init\",\"mcp_servers\":[{\"name\":\"github\",\"status\":\"needs-auth\"},{\"name\":\"db\",\"status\":\"failed\",\"error\":\"spawn psql-mcp ENOENT\"},{\"name\":\"docs\",\"status\":\"connected\"},{\"name\":\"old\",\"status\":\"disabled\"}]}");
    CHECK(ms_from_claude_init(j, m, 8) == 4 && m[0].state == MS_SIGNIN && m[1].state == MS_FAILED && m[2].state == MS_OK && m[3].state == MS_OFF);
    cJSON_Delete(j);
    ms_words(&m[0], "Claude", "claude", w, sizeof w);
    CHECK(!strcmp(w, "The MCP server github needs signing in, so Claude can't use its tools: run claude mcp login github, then send your next message."));
    ms_words(&m[1], "Claude", "claude", w, sizeof w);
    CHECK(!strcmp(w, "The MCP server db didn't start, so Claude can't use its tools: spawn psql-mcp ENOENT."));
    ms_words(&m[2], "Claude", "claude", w, sizeof w);
    CHECK(!w[0]);
    McpSt c;
    j = cJSON_Parse("{\"name\":\"linear\",\"status\":\"failed\",\"error\":null,\"failureReason\":\"reauthenticationRequired\",\"threadId\":\"t\"}");
    CHECK(ms_from_codex(j, &c) && c.state == MS_SIGNIN);
    cJSON_Delete(j);
    j = cJSON_Parse("{\"name\":\"fs\",\"status\":\"failed\",\"error\":null}");
    CHECK(ms_from_codex(j, &c) && c.state == MS_FAILED);
    ms_words(&c, "Codex", "codex", w, sizeof w);
    CHECK(!strcmp(w, "The MCP server fs didn't start, so Codex can't use its tools. Check how it's set up: its command, and that it runs on its own."));
    cJSON_Delete(j);
    /* from the engine: each said once a session; one that's fine again, said as fine */
    Turn tn; TurnSink sk = ts_sink(); sk.mcp = ms_sink;
    g_ms_n = 0;
    turn_init(&tn, TK_CLAUDE, "/w", NULL, NULL, NULL, sk);
    turn_opened(&tn);
    const char *init = "{\"type\":\"system\",\"subtype\":\"init\",\"session_id\":\"s\",\"model\":\"m\",\"mcp_servers\":[{\"name\":\"github\",\"status\":\"needs-auth\"},{\"name\":\"docs\",\"status\":\"connected\"}]}";
    turn_line(&tn, init);
    CHECK(g_ms_n == 1 && g_ms_state == MS_SIGNIN && strstr(g_ms_words, "claude mcp login github"));
    turn_line(&tn, init);
    CHECK(g_ms_n == 1);   /* once */
    turn_free(&tn);
    g_ms_n = 0;
    turn_init(&tn, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&tn);
    turn_line(&tn, "{\"method\":\"mcpServer/startupStatus/updated\",\"params\":{\"name\":\"fs\",\"status\":\"starting\",\"threadId\":\"t\"}}");
    CHECK(g_ms_n == 0);
    turn_line(&tn, "{\"method\":\"mcpServer/startupStatus/updated\",\"params\":{\"name\":\"fs\",\"status\":\"failed\",\"error\":\"timed out\",\"threadId\":\"t\"}}");
    CHECK(g_ms_n == 1 && g_ms_state == MS_FAILED && !strcmp(g_ms_words, "The MCP server fs didn't start, so Codex can't use its tools: timed out."));
    turn_line(&tn, "{\"method\":\"mcpServer/startupStatus/updated\",\"params\":{\"name\":\"fs\",\"status\":\"ready\",\"threadId\":\"t\"}}");
    CHECK(g_ms_n == 2 && g_ms_state == MS_OK && !g_ms_words[0]);   /* fine again */
    turn_line(&tn, "{\"method\":\"mcpServer/startupStatus/updated\",\"params\":{\"name\":\"other\",\"status\":\"ready\",\"threadId\":\"t\"}}");
    CHECK(g_ms_n == 2);   /* fine, and never wasn't: nothing */
    turn_free(&tn);
    FocusThread ft[1] = { { 3, "C", 0, 0, 0, 0, 0, 0, 10, 0, 0, 1 } };
    FocusItem fi[2];
    CHECK(focus_items(ft, 1, fi, 2) == 1 && fi[0].kind == FI_MCP && !strcmp(fi[0].reason, "an MCP server didn't start"));
}

/* ---- the agents' own commands and skills (roadmap 48) ---- */
static int g_ac_n; static AcList g_ac_last;
static void ac_sink(void *c, const AcList *l) { (void)c; g_ac_n++; g_ac_last = *l; }
static void test_agent_commands(void)
{
    static AcList l;
    memset(&l, 0, sizeof l);
    cJSON *j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"init\",\"slash_commands\":[\"compact\",\"usage\",\"review-pr\",\"exit\"],\"terminal_slash_commands\":[\"exit\"]}");
    CHECK(ac_from_claude(&l, j) && l.n == 3 && !strcmp(l.c[2].name, "review-pr") && !l.c[0].desc[0]);   /* names; the terminal's own left out */
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-init\",\"response\":{\"commands\":[{\"name\":\"compact\",\"description\":\"Clear the conversation\\nbut keep a summary\",\"argumentHint\":\"<instructions>\"},{\"name\":\"review-pr\",\"description\":\"Review a pull request (skill)\",\"argumentHint\":\"<number>\"}],\"agents\":[],\"models\":[]}}}");
    CHECK(ac_from_claude(&l, j) && l.n == 2 && !strcmp(l.c[0].desc, "Clear the conversation but keep a summary") && !strcmp(l.c[1].hint, "<number>"));
    CHECK(!ac_from_claude(&l, j));   /* the same again: no change */
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"init\",\"slash_commands\":[\"compact\"]}");
    CHECK(!ac_from_claude(&l, j) && l.n == 2);   /* names only, after the fuller list: kept */
    cJSON_Delete(j);
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"commands_changed\",\"commands\":[{\"name\":\"compact\",\"description\":\"c\",\"argumentHint\":\"\"},{\"name\":\"deploy-staging\",\"description\":\"Deploy to staging\",\"argumentHint\":\"\"},{\"name\":\"review-pr\",\"description\":\"r\",\"argumentHint\":\"\"}]}");
    CHECK(ac_from_claude(&l, j) && l.n == 3);
    cJSON_Delete(j);
    int idx[8];
    CHECK(ac_match(&l, "re", idx, 8) == 1 && idx[0] == 2);
    CHECK(ac_match(&l, "", idx, 8) == 3);
    CHECK(ac_match(&l, "stag", idx, 8) == 1 && !strcmp(l.c[idx[0]].name, "deploy-staging"));
    CHECK(ac_match(&l, "DEP", idx, 8) == 1);
    /* Codex's skills: one that's off kept, marked, and not offered in the "/" menu (roadmap 70) */
    static AcList k;
    memset(&k, 0, sizeof k);
    j = cJSON_Parse("{\"data\":[{\"cwd\":\"/w\",\"errors\":[],\"skills\":[{\"name\":\"pdf\",\"description\":\"Long one\",\"shortDescription\":\"Read PDFs\",\"path\":\"/s/pdf/SKILL.md\",\"scope\":\"user\",\"enabled\":true},{\"name\":\"off\",\"description\":\"x\",\"path\":\"/s/off\",\"scope\":\"user\",\"enabled\":false}]}]}");
    CHECK(ac_from_codex(&k, j) && k.n == 2 && k.skills && !strcmp(k.c[0].desc, "Read PDFs") && !strcmp(k.c[0].path, "/s/pdf/SKILL.md") && !k.c[0].off && k.c[1].off);
    { int ix[4]; CHECK(ac_match(&k, "o", ix, 4) == 0 && ac_match(&k, "p", ix, 4) == 1); }
    cJSON_Delete(j);
    /* a local command's answer */
    char w[400];
    j = cJSON_Parse("{\"type\":\"system\",\"subtype\":\"local_command_output\",\"content\":\"\\u001b[1mUsage\\u001b[0m\\n5-hour: 42%\\r\\nWeekly: 10%\\n\"}");
    CHECK(as_claude(j, w, sizeof w, NULL, 0) == AS_LOCAL && !strcmp(w, "Usage\n5-hour: 42%\nWeekly: 10%"));
    cJSON_Delete(j);
    /* from the engine: Claude's handshake, then its commands; Codex's skills asked for once its thread starts, and a skill sent with the turn that names it */
    Turn tn; TurnSink sk = ts_sink(); sk.commands = ac_sink;
    g_ac_n = 0; g_tw[0] = 0;
    turn_init(&tn, TK_CLAUDE, "/w", NULL, NULL, NULL, sk);
    turn_opened(&tn);
    CHECK(strstr(g_tw, "\"request_id\":\"c3-init\"") && strstr(g_tw, "\"subtype\":\"initialize\""));
    turn_line(&tn, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-init\",\"response\":{\"commands\":[{\"name\":\"usage\",\"description\":\"Show usage\",\"argumentHint\":\"\"}]}}}");
    CHECK(g_ac_n == 1 && g_ac_last.n == 1 && !strcmp(g_ac_last.c[0].desc, "Show usage"));
    turn_free(&tn);
    g_ac_n = 0; g_tw[0] = 0;
    turn_init(&tn, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&tn);
    turn_line(&tn, "{\"id\":1,\"result\":{}}");
    turn_line(&tn, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_s\"}}}");
    CHECK(strstr(g_tw, "\"method\":\"skills/list\"") && strstr(g_tw, "\"cwds\":[\"/w\"]"));
    turn_line(&tn, "{\"id\":3,\"result\":{\"data\":[{\"cwd\":\"/w\",\"errors\":[],\"skills\":[{\"name\":\"pdf\",\"description\":\"Read PDFs\",\"path\":\"/s/pdf/SKILL.md\",\"scope\":\"user\",\"enabled\":true}]}]}}");
    CHECK(g_ac_n == 1 && tn.cmds.n == 1);
    g_tw[0] = 0;
    turn_send(&tn, "$pdf read the spec");
    CHECK(strstr(g_tw, "\"type\":\"skill\",\"name\":\"pdf\",\"path\":\"/s/pdf/SKILL.md\"") && strstr(g_tw, "$pdf read the spec"));
    g_tw[0] = 0;
    turn_line(&tn, "{\"method\":\"skills/changed\",\"params\":{}}");
    CHECK(strstr(g_tw, "\"method\":\"skills/list\"") != NULL);   /* asked again */
    turn_free(&tn);
}

static void ts_account(void *c, const char *w) { (void)c; char m[500]; snprintf(m, sizeof m, "account %s", w); tw_add(g_te, m); }
static void ts_cred(void *c, long long x, int so) { (void)c; char m[80]; snprintf(m, sizeof m, "cred %lld %d", x, so); tw_add(g_te, m); }

static void test_agent_signin(void)   /* roadmap 52: signing in, as Claude Code 2.1.332 and Codex 0.164.0 answer */
{
    SignIn s;
    si_start(&s, 0, "1.84");
    CHECK(strstr(s.out, "\"subtype\":\"claude_authenticate\"") && strstr(s.out, "\"loginWithClaudeAi\":true") && s.out[strlen(s.out) - 1] == '\n');
    CHECK(si_line(&s, "{\"type\":\"system\",\"subtype\":\"init\"}") == SI_NONE && !s.out[0]);
    CHECK(si_line(&s, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-signin\",\"response\":{\"manualUrl\":\"https://m\",\"automaticUrl\":\"https://a\"}}}") == SI_URL);
    CHECK(!strcmp(s.url, "https://a") && strstr(s.out, "claude_oauth_wait_for_completion"));
    CHECK(si_line(&s, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-signin-wait\",\"response\":{\"account\":{\"email\":\"me@example.com\",\"subscriptionType\":\"max\"}}}}") == SI_DONE);
    CHECK(!strcmp(s.words, "Claude Code is signed in as me@example.com (Claude Max)."));
    CHECK(si_line(&s, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-signin-wait\"}}") == SI_NONE);   /* once */
    si_start(&s, 0, "1.84");
    si_line(&s, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-signin\",\"response\":{\"manualUrl\":\"https://m\"}}}");
    CHECK(!strcmp(s.url, "https://m"));   /* (only the manual link: that one) */
    CHECK(si_line(&s, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-signin-wait\",\"error\":\"proxy refused the connection\"}}") == SI_FAILED);
    CHECK(!strcmp(s.words, "Signing in to Claude Code didn't finish (proxy refused the connection)"));
    si_start(&s, 0, "1.84");
    CHECK(si_line(&s, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"c3-signin\",\"error\":\"Unknown subtype\"}}") == SI_FAILED && !strcmp(s.words, "Claude Code couldn't start signing in (Unknown subtype)"));
    si_start(&s, 0, "1.84");
    CHECK(si_gave_up(&s, 1) == SI_FAILED && !strcmp(s.words, "Signing in to Claude Code took more than ten minutes, so c3code stopped waiting"));
    /* Codex */
    si_start(&s, 1, "1.84");
    CHECK(strstr(s.out, "\"method\":\"initialize\"") && strstr(s.out, "\"version\":\"1.84\""));
    CHECK(si_line(&s, "{\"id\":1,\"result\":{\"userAgent\":\"c3code/0.164.0\"}}") == SI_NONE && strstr(s.out, "\"initialized\"") && strstr(s.out, "account/login/start") && strstr(s.out, "\"type\":\"chatgpt\""));
    CHECK(si_line(&s, "{\"method\":\"configWarning\",\"params\":{}}") == SI_NONE);
    CHECK(si_line(&s, "{\"id\":2,\"result\":{\"type\":\"chatgpt\",\"loginId\":\"L1\",\"authUrl\":\"https://auth.openai.com/x\"}}") == SI_URL && !strcmp(s.url, "https://auth.openai.com/x") && !strcmp(s.login_id, "L1"));
    CHECK(si_line(&s, "{\"method\":\"account/login/completed\",\"params\":{\"loginId\":\"L1\",\"success\":true,\"error\":null}}") == SI_NONE && strstr(s.out, "account/read"));
    CHECK(si_line(&s, "{\"id\":3,\"result\":{\"account\":{\"type\":\"chatgpt\",\"email\":\"me@example.com\",\"planType\":\"plus\"}}}") == SI_DONE && !strcmp(s.words, "Codex is signed in as me@example.com (ChatGPT Plus)."));
    si_start(&s, 1, "1.84");
    si_line(&s, "{\"id\":1,\"result\":{}}");
    si_line(&s, "{\"id\":2,\"result\":{\"type\":\"chatgpt\",\"loginId\":\"L1\",\"authUrl\":\"https://x\"}}");
    CHECK(si_line(&s, "{\"method\":\"account/login/completed\",\"params\":{\"success\":false,\"error\":\"Login was cancelled\"}}") == SI_FAILED && !strcmp(s.words, "Signing in to Codex didn't finish (Login was cancelled)"));
    si_start(&s, 1, "1.84");
    si_line(&s, "{\"id\":1,\"result\":{}}");
    CHECK(si_line(&s, "{\"id\":2,\"error\":{\"code\":-32600,\"message\":\"login already in progress\"}}") == SI_FAILED && strstr(s.words, "login already in progress"));
    CHECK(si_gave_up(&s, 0) == SI_FAILED);
    si_start(&s, 1, "1.84");
    CHECK(si_gave_up(&s, 0) == SI_FAILED && !strcmp(s.words, "Codex stopped before it was signed in"));
    /* remote (52b): Claude Code's manual link, and its code pasted back (with the state its link carries); Codex's device code */
    si_start_remote(&s, 0, "1.85");
    CHECK(si_code(&s, "abc") == 0);   /* (not waiting for one yet) */
    CHECK(si_line(&s, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-signin\",\"response\":{\"manualUrl\":\"https://claude.com/cai/oauth/authorize?code=true&state=ST1&x=1\",\"automaticUrl\":\"https://a\"}}}") == SI_URL);
    CHECK(!strcmp(s.url, "https://claude.com/cai/oauth/authorize?code=true&state=ST1&x=1") && s.needs_code && !strcmp(s.state, "ST1") && strstr(s.out, "claude_oauth_wait_for_completion"));
    CHECK(si_code(&s, "   ") == 0 && s.needs_code);
    CHECK(si_code(&s, "  CODE9#ST2 \n") == 1 && strstr(s.out, "\"subtype\":\"claude_oauth_callback\"") && strstr(s.out, "\"authorizationCode\":\"CODE9\"") && strstr(s.out, "\"state\":\"ST2\"") && !s.needs_code);
    CHECK(si_code(&s, "again") == 0);   /* once */
    CHECK(si_line(&s, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-signin-code\"}}") == SI_NONE);
    CHECK(si_line(&s, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-signin-wait\",\"response\":{}}}") == SI_DONE && !strcmp(s.words, "Claude Code is signed in."));
    si_start_remote(&s, 0, "1.85");
    si_line(&s, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-signin\",\"response\":{\"manualUrl\":\"https://c/a?state=ST1\"}}}");
    CHECK(si_code(&s, "JUSTCODE") == 1 && strstr(s.out, "\"authorizationCode\":\"JUSTCODE\"") && strstr(s.out, "\"state\":\"ST1\""));   /* the code alone: the link's state */
    si_start_remote(&s, 1, "1.85");
    si_line(&s, "{\"id\":1,\"result\":{}}");
    CHECK(strstr(s.out, "\"type\":\"chatgptDeviceCode\"") != NULL);
    CHECK(si_line(&s, "{\"id\":2,\"result\":{\"type\":\"chatgptDeviceCode\",\"loginId\":\"L2\",\"verificationUrl\":\"https://auth.openai.com/codex/device\",\"userCode\":\"ABCD-1234\"}}") == SI_URL && !strcmp(s.url, "https://auth.openai.com/codex/device") && !strcmp(s.code, "ABCD-1234") && !s.needs_code);
    si_start_remote(&s, 1, "1.85");
    si_line(&s, "{\"id\":1,\"result\":{}}");
    CHECK(si_line(&s, "{\"error\":{\"code\":-32603,\"message\":\"failed to request device code: error sending request\"},\"id\":2}") == SI_FAILED && !strcmp(s.words, "Codex couldn't start signing in (failed to request device code: error sending request)"));   /* (as 0.164.0 says it, offline) */
    /* an ACP agent: its command, from what c3code says when it isn't signed in */
    char c[100];
    si_terminal_command("Sign in first: run  grok  once in a terminal (it opens a browser sign-in), then try again.", c, sizeof c);
    CHECK(!strcmp(c, "grok"));
    si_terminal_command("Sign in first: run  opencode auth login  in a terminal, then try again.", c, sizeof c);
    CHECK(!strcmp(c, "opencode auth login"));
    si_terminal_command("Sign in with your browser.", c, sizeof c);
    CHECK(!c[0]);
}

static void test_agent_account(void)   /* roadmap 53: why Claude Code failed, as a code; when its sign-in ends; which account */
{
    char w[800];
    CHECK(agent_error_words("billing_error", "Your credit balance is too low", 1, w, sizeof w) && !strcmp(w, "Claude Code couldn't bill its account (a payment, a plan or its credit), so it didn't answer. Check the account's billing, then send again. Claude Code said: \"Your credit balance is too low\""));
    CHECK(agent_error_words("authentication_failed", "x", 1, w, sizeof w) && !strncmp(w, "Claude Code is signed out (its sign-in ended", 44) && !strstr(w, "said:"));
    CHECK(agent_error_words("model_not_found", NULL, 0, w, sizeof w) && !strcmp(w, "The model this thread asks for isn't there for Claude Code's account, so it didn't answer. Choose another model, then send again."));
    CHECK(agent_error_words("account_on_hold", "", 1, w, sizeof w) && strstr(w, "on hold"));
    CHECK(agent_error_words("cloud_credential_error", "", 1, w, sizeof w) && strstr(w, "aws sso login"));
    CHECK(agent_error_words("server_error", "Internal error", 1, w, sizeof w) && !strcmp(w, "Claude Code couldn't answer (server_error). Claude Code said: \"Internal error\""));
    CHECK(!agent_error_words("max_output_tokens", "...", 0, w, sizeof w) && !w[0]);
    CHECK(agent_error_words("rate_limit", "You've hit your limit", 1, w, sizeof w) && !strcmp(w, "Claude Code hit a usage limit, so it didn't answer. Claude Code said: \"You've hit your limit\""));   /* with a reply of its own: nothing more to say */
    CHECK(!agent_error_words(NULL, "x", 1, w, sizeof w) && !agent_error_words("", "x", 1, w, sizeof w));
    cJSON *a = cJSON_Parse("{\"email\":\"me@example.com\",\"organization\":\"Acme\",\"subscriptionType\":\"max\",\"apiProvider\":\"firstParty\"}");
    CHECK(agent_account_claude(a, w, sizeof w) && !strcmp(w, "Claude Code is signed in as me@example.com (Claude Max, Acme)"));
    cJSON_Delete(a);
    a = cJSON_Parse("{\"subscriptionType\":\"Claude API\",\"apiProvider\":\"firstParty\"}");   /* (signed out, or an API key: as 2.1.332 says it) */
    CHECK(!agent_account_claude(a, w, sizeof w) && !w[0]);
    cJSON_Delete(a);
    a = cJSON_Parse("{\"apiProvider\":\"bedrock\"}");
    CHECK(agent_account_claude(a, w, sizeof w) && !strcmp(w, "Claude Code works through Amazon Bedrock (its cloud credentials, not a claude.ai sign-in)"));
    cJSON_Delete(a);
    CHECK(!agent_account_claude(NULL, w, sizeof w));
    a = cJSON_Parse("{\"account\":{\"type\":\"chatgpt\",\"email\":\"me@example.com\",\"planType\":\"plus\"},\"requiresOpenaiAuth\":true}");
    CHECK(agent_account_codex(a, w, sizeof w) && !strcmp(w, "Codex is signed in as me@example.com (ChatGPT Plus)"));
    cJSON_Delete(a);
    a = cJSON_Parse("{\"account\":{\"type\":\"apiKey\"}}");
    CHECK(agent_account_codex(a, w, sizeof w) && !strcmp(w, "Codex uses an API key (not a ChatGPT sign-in)"));
    cJSON_Delete(a);
    a = cJSON_Parse("{\"account\":null,\"requiresOpenaiAuth\":true}");
    CHECK(!agent_account_codex(a, w, sizeof w));
    cJSON_Delete(a);
    AhAuth au;   /* the doctor's: which account `claude auth status` names */
    CHECK(agent_auth_parse("{\"loggedIn\":true,\"authMethod\":\"claude.ai\",\"email\":\"me@example.com\",\"orgName\":\"Acme\",\"subscriptionType\":\"max\"}", &au) && !strcmp(au.email, "me@example.com") && !strcmp(au.org, "Acme") && !strcmp(au.plan, "max"));
    /* the parser: an error code; Claude Code's own words for it aren't a reply; the date on a result */
    CsEvent ev[4];
    int n = cs_parse("{\"type\":\"assistant\",\"message\":{\"model\":\"<synthetic>\",\"content\":[{\"type\":\"text\",\"text\":\"Credit balance is too low\"}]},\"error\":\"billing_error\"}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CS_AGENT_ERROR && !strcmp(ev[0].err, "billing_error") && ev[0].synthetic && !strcmp(ev[0].text, "Credit balance is too low"));
    cs_free(ev, n);
    n = cs_parse("{\"type\":\"assistant\",\"message\":{\"model\":\"claude-opus-5-5\",\"content\":[{\"type\":\"text\",\"text\":\"Half a reply\"}]},\"error\":\"max_output_tokens\"}", ev, 4);
    CHECK(n == 2 && ev[0].kind == CS_AGENT_ERROR && !ev[0].synthetic && ev[1].kind == CS_TEXT);   /* a real reply stays */
    cs_free(ev, n);
    n = cs_parse("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\",\"credential_expires_at\":\"2026-12-20T10:00:00.000Z\"}", ev, 4);
    CHECK(n == 1 && !strcmp(ev[0].expires, "2026-12-20T10:00:00.000Z"));
    cs_free(ev, n);
    /* the turn: said once, with its fix; the date and "signed out" to the front end; the account, from initialize's reply */
    Turn st;
    TurnSink sk = ts_sink();
    sk.account = ts_account; sk.credential = ts_cred;
    g_tw[0] = g_te[0] = 0;
    turn_init(&st, TK_CLAUDE, "/w", "default", NULL, NULL, sk);
    turn_opened(&st);
    turn_line(&st, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"c3-init\",\"response\":{\"commands\":[],\"account\":{\"email\":\"me@example.com\",\"subscriptionType\":\"pro\"}}}}");
    CHECK(strstr(g_te, "account Claude Code is signed in as me@example.com (Claude Pro)") != NULL);
    turn_send(&st, "hi");
    turn_line(&st, "{\"type\":\"assistant\",\"message\":{\"model\":\"<synthetic>\",\"content\":[{\"type\":\"text\",\"text\":\"Credit balance is too low\"}]},\"error\":\"billing_error\",\"session_id\":\"s1\"}");
    turn_line(&st, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"Credit balance is too low\",\"session_id\":\"s1\"}");
    CHECK(strstr(g_te, "error Claude Code couldn't bill its account") && !strstr(g_te, "text Credit balance") && strstr(g_te, "done 1"));
    g_te[0] = 0;
    turn_send(&st, "again");
    turn_line(&st, "{\"type\":\"assistant\",\"message\":{\"model\":\"<synthetic>\",\"content\":[{\"type\":\"text\",\"text\":\"Failed to authenticate\"}]},\"error\":\"authentication_failed\",\"session_id\":\"s1\"}");
    turn_line(&st, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"Failed to authenticate: OAuth session expired and could not be refreshed\",\"session_id\":\"s1\"}");
    const char *f = strstr(g_te, "signed out");
    CHECK(f && !strstr(f + 1, "signed out") && strstr(g_te, "cred 0 1"));   /* said once (fix 51's words don't say it again); signed out to the front end */
    g_te[0] = 0;
    turn_send(&st, "and now");
    turn_line(&st, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\",\"session_id\":\"s1\",\"credential_expires_at\":\"2026-12-20T10:00:00.000Z\"}");
    char want[40];
    snprintf(want, sizeof want, "cred %lld 0", agent_iso_time("2026-12-20T10:00:00.000Z"));
    CHECK(strstr(g_te, want) != NULL);
    g_te[0] = 0;
    turn_send(&st, "an API key");
    turn_line(&st, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\",\"session_id\":\"s1\"}");
    CHECK(strstr(g_te, "cred 0 0") != NULL);   /* it answered: signed in, no date */
    turn_free(&st);
    /* Codex: asked at the thread's start, before the turn, when the front end wants it */
    g_tw[0] = g_te[0] = 0;
    turn_init(&st, TK_CODEX, "/w", "on-request", NULL, NULL, sk);
    turn_opened(&st);
    turn_send(&st, "fix it");
    turn_line(&st, "{\"id\":1,\"result\":{\"userAgent\":\"x\"}}");
    turn_line(&st, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_9\"}}}");
    const char *ar = strstr(g_tw, "\"account/read\""), *ts = strstr(g_tw, "turn/start");
    CHECK(ar && ts && ar < ts);
    turn_line(&st, "{\"id\":4,\"result\":{\"account\":{\"type\":\"chatgpt\",\"email\":\"me@example.com\",\"planType\":\"pro\"}}}");
    CHECK(strstr(g_te, "account Codex is signed in as me@example.com (ChatGPT Pro)") && !strstr(g_te, "response 4"));
    turn_free(&st);
}

static void test_agent_health(void)
{
    {   /* Claude Code's error result (roadmap 84): its words, the reason's fix, and a conversation that's gone */
        char w[1500], f[700];
        cJSON *r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"errors\":[\"The current directory no longer exists (it was deleted or moved). Start Claude Code from an existing directory.\"],\"startup_failure_reason\":\"cwd_unavailable\"}");
        CHECK(agent_result_failure(r, w, sizeof w, f, sizeof f) == (AR_WORDS | AR_STARTUP));
        CHECK_STR(w, "The current directory no longer exists (it was deleted or moved). Start Claude Code from an existing directory.");
        CHECK(!strncmp(f, "The thread's folder is gone", 27));
        cJSON_Delete(r);
        r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"errors\":[\"No conversation found with session ID: abc\"]}");   /* before 2.1.334: no reason */
        CHECK(agent_result_failure(r, w, sizeof w, f, sizeof f) == (AR_WORDS | AR_STARTUP | AR_GONE) && strstr(f, "Your next message starts a new one"));
        cJSON_Delete(r);
        r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"errors\":[\"gone\"],\"startup_failure_reason\":\"resume_target_not_found\"}");
        CHECK(agent_result_failure(r, w, sizeof w, f, sizeof f) == (AR_WORDS | AR_STARTUP | AR_GONE));
        cJSON_Delete(r);
        r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"errors\":[\"This session belongs to another account.\"],\"startup_failure_reason\":\"account_switch_unconfirmed\"}");   /* another account's conversation (2.1.341, roadmap 163): by its reason */
        CHECK(agent_result_failure(r, w, sizeof w, f, sizeof f) == (AR_WORDS | AR_STARTUP | AR_ACCOUNT) && strstr(f, "Send again to go on with it under this account"));
        cJSON_Delete(r);
        r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"errors\":[\"Run with --allow-account-switch to continue it.\"]}");   /* ...or by its words */
        CHECK(agent_result_failure(r, w, sizeof w, f, sizeof f) == (AR_WORDS | AR_STARTUP | AR_ACCOUNT));
        cJSON_Delete(r);
        r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"errors\":[\"Configuration error in /h/.claude.json\",\"more\"],\"startup_failure_reason\":\"config_file_invalid\",\"invalid_config_file\":{\"path\":\"/h/.claude.json\",\"is_global\":true,\"backup_path\":\"/h/b.1\"}}");
        CHECK(agent_result_failure(r, w, sizeof w, f, sizeof f) == (AR_WORDS | AR_STARTUP));
        CHECK_STR(w, "Configuration error in /h/.claude.json\nmore");
        CHECK_STR(f, "Claude Code won't start while /h/.claude.json isn't valid JSON. It found a backup, /h/b.1: check that it's whole, then copy it over the file (or mend the file), and send again.");
        cJSON_Delete(r);
        r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"errors\":[\"Pinned org\"],\"startup_failure_reason\":\"org_pin_mismatch\"}");   /* no fix of c3code's: its words alone */
        CHECK(agent_result_failure(r, w, sizeof w, f, sizeof f) == (AR_WORDS | AR_STARTUP) && !f[0]);
        cJSON_Delete(r);
        r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"error_max_turns\",\"is_error\":true,\"errors\":[\"Reached maximum number of turns (5)\"]}");   /* mid-session: words, not a start */
        CHECK(agent_result_failure(r, w, sizeof w, f, sizeof f) == AR_WORDS && !f[0]);
        cJSON_Delete(r);
        r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\"}");
        CHECK(agent_result_failure(r, w, sizeof w, f, sizeof f) == 0 && !w[0]);
        cJSON_Delete(r);
    }
    {   /* the engine (roadmap 84b): its words and the fix said, the turn ended as "didn't start"; a conversation gone, forgotten */
        Turn st;
        g_tw[0] = g_te[0] = 0;
        turn_init(&st, TK_CLAUDE, "/w", "default", NULL, NULL, ts_sink());
        snprintf(st.session, sizeof st.session, "old-1");
        turn_send(&st, "hi");
        turn_line(&st, "{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"total_cost_usd\":0,\"errors\":[\"No conversation found with session ID: old-1\"],\"startup_failure_reason\":\"resume_target_not_found\"}");
        CHECK(strstr(g_te, "error Claude Code didn't start: No conversation found with session ID: old-1") && strstr(g_te, "notice Claude Code no longer has this conversation"));
        CHECK(!st.session[0] && strstr(g_te, "session "));
        CHECK(strstr(g_te, "done 1 didn't start"));
        turn_free(&st);
        g_tw[0] = g_te[0] = 0;   /* mid-session: its words, once */
        turn_init(&st, TK_CLAUDE, "/w", "default", NULL, NULL, ts_sink());
        turn_send(&st, "hi");
        turn_line(&st, "{\"type\":\"result\",\"subtype\":\"error_max_budget_usd\",\"is_error\":true,\"total_cost_usd\":1,\"errors\":[\"Reached maximum budget ($1)\"]}");
        CHECK(strstr(g_te, "error The turn failed: Reached maximum budget ($1)") && strstr(g_te, "done 1 stopped"));
        turn_free(&st);
    }
    /* signed out (roadmap 51): the words Claude Code and Codex use, read as such; others not */
    CHECK(agent_signed_out("Failed to authenticate: OAuth session expired and could not be refreshed"));
    CHECK(agent_signed_out("Your access token could not be refreshed. Please log out and sign in again."));
    CHECK(agent_signed_out("unexpected status 401 Unauthorized: Provided authentication token is expired. auth error code: token_expired"));
    CHECK(agent_signed_out("Authentication required"));
    CHECK(!agent_signed_out("Credit balance is too low") && !agent_signed_out("write failed: ENOSPC") && !agent_signed_out(NULL));
    CHECK(agent_exit_hint("Failed to authenticate: OAuth session expired", "claude auth login") && strstr(agent_exit_hint("Failed to authenticate: OAuth session expired", "claude auth login"), "Sign in again"));
    {
        Turn st;
        g_tw[0] = g_te[0] = 0;   /* Claude Code: its assistant message says it, and the result is an error */
        turn_init(&st, TK_CLAUDE, "/w", "default", NULL, NULL, ts_sink());
        turn_send(&st, "what is the project about?");
        turn_line(&st, "{\"type\":\"assistant\",\"message\":{\"model\":\"<synthetic>\",\"role\":\"assistant\",\"content\":[{\"type\":\"text\",\"text\":\"Failed to authenticate: OAuth session expired and could not be refreshed\"}]},\"error\":\"authentication_failed\",\"session_id\":\"s1\"}");
        turn_line(&st, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"Failed to authenticate: OAuth session expired and could not be refreshed\",\"session_id\":\"s1\",\"total_cost_usd\":0}");
        CHECK(strstr(g_te, "error Claude Code is signed out (its sign-in ended and couldn't be renewed), so it didn't answer. Sign in again: claude auth login") != NULL);
        CHECK(strstr(g_te, "done 1 stopped") != NULL);
        turn_line(&st, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"Failed to authenticate: OAuth session expired\",\"session_id\":\"s1\"}");
        const char *f = strstr(g_te, "signed out");
        CHECK(f && !strstr(f + 1, "signed out"));   /* once a turn */
        g_te[0] = 0;
        turn_send(&st, "again");
        turn_line(&st, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"Credit balance is too low\",\"session_id\":\"s1\"}");
        CHECK(!strstr(g_te, "signed out"));   /* another error isn't */
        turn_free(&st);
        g_tw[0] = g_te[0] = 0;   /* Codex: the turn failed with its 401 */
        turn_init(&st, TK_CODEX, "/w", "on-request", NULL, NULL, ts_sink());
        turn_send(&st, "read it");
        turn_line(&st, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"t1\",\"status\":\"failed\",\"error\":{\"message\":\"unexpected status 401 Unauthorized: Provided authentication token is expired. auth error code: token_expired\"}}}}");
        CHECK(strstr(g_te, "error Turn failed: unexpected status 401") && strstr(g_te, "error Codex is signed out (its sign-in ended and couldn't be renewed). Sign in again: codex logout, then codex login"));
        turn_free(&st);
    }
    char *m = agent_exit_message("Claude Code", 0, 1, "Error: Invalid API key \xC2\xB7 Please run /login\n    at foo (x.js:1)\n    at bar (y.js:2)\nNode.js v22.1.0\n");
    CHECK_STR(m, "Claude Code failed to start (exit code 1): Invalid API key \xC2\xB7 Please run /login");
    CHECK_STR(agent_exit_hint(m, "claude auth login"), "Sign in again: claude auth login in a terminal.");
    free(m);
    m = agent_exit_message("Codex", 1, 2, NULL);
    CHECK_STR(m, "Codex stopped (exit code 2), and didn't say why.");
    CHECK(!agent_exit_hint(m, "codex login"));
    free(m);
    m = agent_exit_message("Claude Code", 1, 1, "warming up\nwrite failed: ENOSPC: no space left on device, write\n");
    CHECK_STR(m, "Claude Code stopped (exit code 1): write failed: ENOSPC: no space left on device, write");
    CHECK(agent_exit_hint(m, NULL) && strstr(agent_exit_hint(m, NULL), "disk is full"));
    free(m);
    m = agent_exit_message("Claude Code", 0, 126, "npm skipped Claude Code's install script. Run: npm rebuild -g @anthropic-ai/claude-code\n");   /* 2.1.346 under npm 12 (roadmap 165) */
    CHECK_STR(m, "Claude Code failed to start (exit code 126): npm skipped Claude Code's install script. Run: npm rebuild -g @anthropic-ai/claude-code");
    CHECK(agent_exit_hint(m, "claude auth login") && strstr(agent_exit_hint(m, "claude auth login"), "installed but couldn't run") && strstr(agent_exit_hint(m, NULL), "npm 12") && strstr(agent_exit_hint(m, NULL), "Do what its message says"));
    free(m);
    m = agent_exit_message("Codex", 0, 126, NULL);   /* a file it can't run, said by nothing but its code */
    CHECK(agent_exit_hint(m, NULL) && strstr(agent_exit_hint(m, NULL), "installed but couldn't run"));
    free(m);
    m = agent_exit_message("Codex", 1, 12, "it ended");   /* another code: no such hint */
    CHECK(!agent_exit_hint(m, NULL));
    free(m);
    m = agent_exit_message("Claude Code", 0, 1, "Error: Invalid API key \xB7 caf\xE9\n");   /* the console's code page, not UTF-8 */
    CHECK_STR(m, "Claude Code failed to start (exit code 1): Invalid API key \xC2\xB7 caf\xC3\xA9");
    free(m);
    m = agent_exit_message("Gemini", 1, -1, "one\ntwo\nthree\nfour\nfive\n");   /* no error line: the last four */
    CHECK_STR(m, "Gemini stopped: two\nthree\nfour\nfive");
    free(m);
    char big[2000];
    memset(big, 'e', sizeof big - 1);
    big[sizeof big - 1] = 0;
    memcpy(big, "Error: ", 7);
    m = agent_exit_message("Claude Code", 1, 1, big);
    CHECK(m && strlen(m) < 700 && strstr(m, "\xE2\x80\xA6"));
    free(m);
    CHECK(agent_iso_time("1970-01-02T00:00:00Z") == 86400 && agent_iso_time("2026-12-03T20:14:46.229Z") == 1796328886LL && !agent_iso_time("soon"));
    AhAuth a;
    char msg[400];
    CHECK(agent_auth_parse("{\"loggedIn\": true, \"authMethod\": \"claude.ai\", \"loginExpiresAt\": \"2026-12-03T20:14:46.229Z\"}", &a) && a.logged_in == 1 && a.expires == 1796328886LL && !strcmp(a.method, "claude.ai"));
    long long ex = a.expires;
    CHECK(agent_auth_state(&a, ex - 10 * 86400, msg, sizeof msg) == AH_FINE && !msg[0]);
    CHECK(agent_auth_state(&a, ex - 5 * 86400, msg, sizeof msg) == AH_SOON && !strncmp(msg, "Sign in to Claude Code again soon: claude auth login", 52) && strstr(msg, "ends between 2026-11-30 and 2026-12-03 (in 2 days at the earliest)."));
    CHECK(agent_auth_state(&a, ex - 86400, msg, sizeof msg) == AH_SOON && strstr(msg, "can end any time now, by 2026-12-03."));
    CHECK(agent_auth_state(&a, ex - 3 * 86400 - 3600, msg, sizeof msg) == AH_SOON && strstr(msg, "(today at the earliest)"));
    CHECK(agent_auth_state(&a, ex + 60, msg, sizeof msg) == AH_ENDED && strstr(msg, "may have ended, between 2026-11-30 and 2026-12-03."));
    CHECK(agent_auth_parse("note: something\n{\"loggedIn\": true, \"authMethod\": \"api_key\", \"loginExpiresAt\": null}", &a) && a.logged_in == 1 && !a.expires);
    CHECK(agent_auth_state(&a, ex, msg, sizeof msg) == AH_FINE);
    CHECK(agent_auth_parse("{\"loggedIn\": false, \"authMethod\": \"none\"}", &a) && agent_auth_state(&a, ex, msg, sizeof msg) == AH_SIGNED_OUT && strstr(msg, "isn't signed in"));
    CHECK(!agent_auth_parse("Not logged in", &a) && agent_auth_state(&a, ex, msg, sizeof msg) == AH_UNKNOWN);
}

static void test_mcp_ask(void)
{
    MaForm f;
    const char *schema = "{\"type\":\"object\",\"properties\":{"
        "\"port\":{\"type\":\"integer\",\"title\":\"Port\",\"minimum\":1,\"maximum\":65535,\"default\":8080},"
        "\"name\":{\"type\":\"string\",\"description\":\"who\",\"minLength\":2,\"maxLength\":5},"
        "\"env\":{\"type\":\"string\",\"enum\":[\"dev\",\"prod\"],\"enumNames\":[\"Development\",\"Production\"]},"
        "\"tier\":{\"type\":\"string\",\"oneOf\":[{\"const\":\"s\",\"title\":\"Small\"},{\"const\":\"l\",\"title\":\"Large\"}]},"
        "\"ok\":{\"type\":\"boolean\",\"default\":true},\"ratio\":{\"type\":\"number\"},\"tags\":{\"type\":\"array\"}},"
        "\"required\":[\"port\",\"env\"]}";
    CHECK(mcp_ask_parse(schema, "[\"env\",\"port\"]", &f) && f.n == 7 && f.can_accept);
    CHECK(!strcmp(f.f[0].name, "env") && !strcmp(f.f[1].name, "port") && !strcmp(f.f[2].name, "name"));   /* the server's order, then the rest */
    CHECK(f.f[0].type == MA_CHOICE && f.f[0].nopts == 2 && !strcmp(f.f[0].opt_label[1], "Production") && f.f[0].required);
    CHECK(f.f[1].type == MA_INTEGER && f.f[1].required && !strcmp(f.f[1].def, "8080") && f.f[1].has_min && f.f[1].max == 65535);
    CHECK(f.f[2].type == MA_TEXT && !strcmp(f.f[2].title, "name") && f.f[2].min_len == 2 && !f.f[2].required);
    CHECK(f.f[3].type == MA_CHOICE && !strcmp(f.f[3].opt[1], "l") && !strcmp(f.f[3].opt_label[1], "Large"));
    CHECK(f.f[4].type == MA_BOOL && !strcmp(f.f[4].def, "true") && f.f[5].type == MA_NUMBER && f.f[6].type == MA_UNSUPPORTED);
    char why[200], lab[200];
    const char *v1[7] = { "", "80", "", "", "", "", "" };
    CHECK(mcp_ask_check(&f, v1, why, sizeof why) == 0 && !strcmp(why, "env is required."));
    const char *v2[7] = { "Production", "70000", "", "", "", "", "" };
    CHECK(mcp_ask_check(&f, v2, why, sizeof why) == 1 && !strcmp(why, "Port must be from 1 to 65535."));
    const char *v3[7] = { "prod", "8.5", "", "", "", "", "" };
    CHECK(mcp_ask_check(&f, v3, why, sizeof why) == 1 && !strcmp(why, "Port must be a whole number."));
    const char *v4[7] = { "prod", "443", "x", "", "", "", "" };
    CHECK(mcp_ask_check(&f, v4, why, sizeof why) == 2 && !strcmp(why, "name must be at least 2 characters."));
    const char *v5[7] = { "staging", "443", "", "", "", "", "" };
    CHECK(mcp_ask_check(&f, v5, why, sizeof why) == 0 && strstr(why, "one of the choices"));
    const char *v6[7] = { "Production", " 443 ", "Tom", "Large", "no", "0.5", "" };
    CHECK(mcp_ask_check(&f, v6, why, sizeof why) == -1);
    char *c = mcp_ask_content(&f, v6);
    CHECK_STR(c, "{\"env\":\"prod\",\"port\":443,\"name\":\"Tom\",\"tier\":\"l\",\"ok\":false,\"ratio\":0.5}");
    free(c);
    const char *v7[7] = { "dev", "1", "", "", "maybe", "", "" };
    CHECK(mcp_ask_check(&f, v7, why, sizeof why) == 4 && !strcmp(why, "ok must be yes or no."));
    mcp_ask_label(&f.f[1], lab, sizeof lab);
    CHECK_STR(lab, "Port (a whole number, 1 to 65535; required)");
    mcp_ask_label(&f.f[2], lab, sizeof lab);
    CHECK_STR(lab, "name");
    CHECK(mcp_ask_parse("{\"properties\":{\"files\":{\"type\":\"array\"}},\"required\":[\"files\"]}", NULL, &f) && f.n == 1 && !f.can_accept);   /* only decline or cancel */
    CHECK(mcp_ask_parse(NULL, NULL, &f) == 0 && f.n == 0 && f.can_accept);   /* a link: no form */
    c = mcp_ask_content(&f, NULL);
    CHECK_STR(c, "{}");
    free(c);

    /* several of a list (roadmap 39): items' enum, or anyOf with titles; how many; one per line; an array back */
    CHECK(mcp_ask_parse("{\"properties\":{\"langs\":{\"type\":\"array\",\"title\":\"Languages\",\"minItems\":1,\"maxItems\":2,\"items\":{\"anyOf\":[{\"const\":\"c\",\"title\":\"C\"},{\"const\":\"py\",\"title\":\"Python\"},{\"const\":\"go\",\"title\":\"Go\"}]},\"default\":[\"c\"]},"
                        "\"days\":{\"type\":\"array\",\"items\":{\"type\":\"string\",\"enum\":[\"mon\",\"tue\"]}}},\"required\":[\"langs\"]}", NULL, &f) && f.n == 2 && f.can_accept);
    CHECK(f.f[0].type == MA_MULTI && f.f[0].nopts == 3 && f.f[0].min_len == 1 && f.f[0].max_len == 2 && !strcmp(f.f[0].def, "c") && !f.f[0].other);
    CHECK(f.f[1].type == MA_MULTI && f.f[1].nopts == 2 && !strcmp(f.f[1].opt_label[1], "tue"));
    const char *m1[2] = { "", "" };
    CHECK(mcp_ask_check(&f, m1, why, sizeof why) == 0 && !strcmp(why, "Languages: choose one or more."));
    const char *m2[2] = { "c\nPython\ngo", "" };
    CHECK(mcp_ask_check(&f, m2, why, sizeof why) == 0 && !strcmp(why, "Languages: choose at most 2."));
    const char *m3[2] = { "c\nRust", "" };
    CHECK(mcp_ask_check(&f, m3, why, sizeof why) == 0 && !strcmp(why, "Languages: \"Rust\" isn't one of the choices."));
    const char *m4[2] = { " Python \n\nc", "tue" };
    CHECK(mcp_ask_check(&f, m4, why, sizeof why) == -1);
    c = mcp_ask_content(&f, m4);
    CHECK_STR(c, "{\"langs\":[\"py\",\"c\"],\"days\":[\"tue\"]}");
    free(c);
    mcp_ask_label(&f.f[0], lab, sizeof lab);
    CHECK_STR(lab, "Languages (any of 3 choices; required)");

    /* Claude's questions (AskUserQuestion, roadmap 39): a form of choices that take your own words; the answer as Claude Code takes it */
    const char *aq = "{\"questions\":[{\"question\":\"How should I format the output?\",\"header\":\"Format\",\"options\":[{\"label\":\"Summary\",\"description\":\"Brief overview\"},{\"label\":\"Detailed\",\"description\":\"Full explanation\"}],\"multiSelect\":false},"
                     "{\"question\":\"Which sections should I include?\",\"header\":\"\",\"options\":[{\"label\":\"Introduction\"},{\"label\":\"Conclusion\",\"description\":\"Final summary\"}],\"multiSelect\":true}]}";
    char first[200], *ord = NULL, *sch = mcp_ask_claude_schema(aq, &ord);
    CHECK(mcp_ask_claude_count(aq, first, sizeof first) == 2 && !strcmp(first, "How should I format the output?"));
    CHECK(sch && ord && !strcmp(ord, "[\"q1\",\"q2\"]"));
    CHECK(mcp_ask_parse(sch, ord, &f) && f.n == 2 && f.can_accept);
    CHECK(f.f[0].type == MA_CHOICE && f.f[0].other && f.f[0].required && !strcmp(f.f[0].title, "Format") && !strcmp(f.f[0].desc, "How should I format the output?"));
    CHECK(!strcmp(f.f[0].opt[0], "Summary") && !strcmp(f.f[0].opt_label[0], "Summary \xE2\x80\x94 Brief overview"));   /* what each means, shown with it */
    CHECK(f.f[1].type == MA_MULTI && f.f[1].other && !strcmp(f.f[1].title, "Question 2") && !strcmp(f.f[1].opt_label[0], "Introduction") && !strcmp(f.f[1].opt_label[1], "Conclusion \xE2\x80\x94 Final summary"));
    mcp_ask_label(&f.f[0], lab, sizeof lab);
    CHECK_STR(lab, "Format (one of 2 choices, or your own words; required)");
    const char *q1[2] = { "", "" };
    CHECK(mcp_ask_check(&f, q1, why, sizeof why) == 0 && !strcmp(why, "Format: choose one, or answer in your own words."));
    const char *q2[2] = { "Summary \xE2\x80\x94 Brief overview", "Conclusion\nAn appendix too" };   /* (as the list shows it; and your own words with a choice) */
    CHECK(mcp_ask_check(&f, q2, why, sizeof why) == -1);
    c = mcp_ask_content(&f, q2);
    CHECK_STR(c, "{\"q1\":\"Summary\",\"q2\":[\"Conclusion\",\"An appendix too\"]}");
    char *ans = mcp_ask_claude_answer(aq, c);
    CHECK(ans && strstr(ans, "{\"questions\":[{\"question\":\"How should I format the output?\"") && strstr(ans, "\"answers\":{\"How should I format the output?\":\"Summary\",\"Which sections should I include?\":\"Conclusion, An appendix too\"}}"));
    free(ans);
    free(c);
    const char *q3[2] = { "Plain text, please", "Introduction" };   /* your own words in place of a choice */
    CHECK(mcp_ask_check(&f, q3, why, sizeof why) == -1);
    c = mcp_ask_content(&f, q3);
    ans = mcp_ask_claude_answer(aq, c);
    CHECK(ans && strstr(ans, "\"How should I format the output?\":\"Plain text, please\"") && strstr(ans, "\"Which sections should I include?\":\"Introduction\""));
    free(ans);
    free(c);
    free(sch);
    free(ord);
    CHECK(!mcp_ask_claude_schema("{\"questions\":[]}", &ord) && !ord && mcp_ask_claude_count("{}", first, sizeof first) == 0);
}

static void test_usage_report(void)   /* roadmap 110: cost and cache, as the desktop writes it */
{
    TurnUsage tu[4] = { { 2000, 18000, 500, 300, 0.010 }, { 2500, 17000, 400, 350, 0.011 }, { 30000, 1000, 9000, 900, 0.090 }, { 1800, 19000, 300, 250, 0.009 } };
    const char *whens[4] = { "2026-12-05 10:00", "2026-12-05 10:05", NULL, "2026-12-05 10:20" }, *models[4] = { "claude-opus-5-5", "claude-opus-5-5", "claude-opus-5-5", NULL };
    char *md = usage_report("Fix the port", tu, whens, models, 4, 0.7);
    CHECK(md && strstr(md, "# Cost and cache: Fix the port\n\n**4 turns**  \xC2\xB7  $0.120  \xC2\xB7  ") && strstr(md, "from the cache**"));
    CHECK(strstr(md, "| 3 |  | claude-opus-5-5 | 30.0k | 1.0k | 9.0k | 0.9k | **$0.090** \xE2\x9A\xA0 |") && strstr(md, "| 1 | 2026-12-05 10:00 | claude-opus-5-5 | 2.0k | 18.0k | 0.5k | 0.3k | $0.010 |"));
    CHECK(strstr(md, "1 turn cost more than twice the usual") && strstr(md, "The context is over 60% full"));
    free(md);
    TurnUsage nc[1] = { { 5000, -1, 0, 1000, 0 } };
    md = usage_report("T", nc, NULL, NULL, 1, 0);
    CHECK(strstr(md, "this agent doesn't report cache use") && strstr(md, "| 1 |  |  | 5.0k | ? | 0.0k | 1.0k | $0.000 |") && !strstr(md, "60% full"));
    free(md);
    md = usage_report("T", NULL, NULL, NULL, 0, 0);
    CHECK(strstr(md, "No finished turns yet."));
    free(md);
    CxConn c = { 0 };   /* Codex: the thread's own calls, summed; another thread's not */
    snprintf(c.thread, sizeof c.thread, "th_1");
    CxEvent ev[4];
    int n = cx_parse(&c, "{\"method\":\"thread/tokenUsage/updated\",\"params\":{\"threadId\":\"th_1\",\"tokenUsage\":{\"total\":{},\"last\":{\"inputTokens\":4000,\"cachedInputTokens\":3000,\"outputTokens\":1000}}}}", ev, 4);
    CHECK(n == 1 && ev[0].kind == CX_USAGE && ev[0].u_in == 4000 && ev[0].u_cached == 3000 && ev[0].u_out == 1000);
    cx_free(ev, n);
    n = cx_parse(&c, "{\"method\":\"thread/tokenUsage/updated\",\"params\":{\"threadId\":\"th_side\",\"tokenUsage\":{\"total\":{},\"last\":{\"inputTokens\":9}}}}", ev, 4);
    CHECK(n == 0 || ev[0].kind != CX_USAGE);
    cx_free(ev, n);
}

static void test_project_notes(void)   /* roadmap 118: the helper's request, its answer read, a rule added under "## Notes" */
{
    char *p = notes_prompt(NULL, "add the port check", "Done: npm run lint passes.");
    CHECK(p && strstr(p, "propose at most three NEW rules") && strstr(p, "AGENTS.md now:\n(none yet)") && strstr(p, "The request:\nadd the port check") && strstr(p, "The agent's reply:\nDone: npm run lint passes."));
    free(p);
    char r[NOTES_MAX][NOTES_RULE];
    CHECK(notes_parse("NONE", r, NOTES_MAX) == 0 && notes_parse(NULL, r, NOTES_MAX) == 0);
    int n = notes_parse("Here they are:\n{\"rule\": \"Run npm run lint before committing.\"}\n\n  `{\"rule\": \"Ports are checked in src/port.js.\"}`\n{\"rule\": \"two\\nlines\"}\n{\"nope\": 1}\n{\"rule\": \"Third.\"}\n{\"rule\": \"Fourth: too many.\"}", r, NOTES_MAX);
    CHECK(n == 3 && !strcmp(r[0], "Run npm run lint before committing.") && !strcmp(r[1], "Ports are checked in src/port.js.") && !strcmp(r[2], "Third."));
    char *o = notes_add(NULL, "Run the linter.");
    CHECK(o && !strcmp(o, "# Notes for coding agents\n\n## Notes\n\n- Run the linter.\n"));
    free(o);
    o = notes_add("# Rules\n\n## Notes\n\n- One.", "Two.");
    CHECK(o && !strcmp(o, "# Rules\n\n## Notes\n\n- One.\n- Two.\n"));
    free(o);
    o = notes_add("# Rules\nUse tabs.\n", "Two.");
    CHECK(o && !strcmp(o, "# Rules\nUse tabs.\n\n## Notes\n\n- Two.\n"));
    free(o);
    CHECK(notes_claude_main(0, 1) == 1 && notes_claude_main(1, 1) == 0 && notes_claude_main(0, 0) == 0);
}

static void test_sp_from_thread(void)   /* roadmap 120: a thread saved as a prompt: the desktop's steps; a name not taken */
{
    const char *m[] = { "fix the login\nplease", "", "now the tests" };
    char *b = sp_steps_body("Login fix", m, 3);
    CHECK(b && !strcmp(b, "{{task}}\n\nWork through it the way an earlier thread did (\"Login fix\"):\n1. fix the login please\n2. now the tests\n"));
    free(b);
    const char *none[] = { "" };
    CHECK(sp_steps_body("x", none, 1) == NULL && sp_steps_body("x", NULL, 0) == NULL);
    const char *many[] = { "1", "2", "3", "4", "5", "6", "7", "8", "9" };
    b = sp_steps_body("t", many, 9);
    CHECK(b && strstr(b, "8. 8\n") && !strstr(b, "9. 9"));
    free(b);
    SavedPrompt p[2] = { { "Login fix", NULL }, { "login fix (2)", NULL } };
    char o[64];
    sp_unique_name(p, 2, "Login fix", o, sizeof o); CHECK(!strcmp(o, "Login fix (3)"));
    sp_unique_name(p, 2, "New #one\n", o, sizeof o); CHECK(!strcmp(o, "New  one "));
    sp_unique_name(p, 0, "", o, sizeof o); CHECK(!strcmp(o, "Prompt"));
}

static void test_walk_prompt(void)   /* roadmap 133 */
{
    CHECK(!strncmp(explain_walk_prompt(), "Walk me through the changes you made in your last turn, file by file and hunk by hunk", 85));
    CHECK(strstr(explain_walk_prompt(), "anything I should check by hand.") != NULL);
}
static void test_project_context(void)   /* roadmap 132: the desktop's project context pieces */
{
    char w[300];
    CHECK(notes_lines("") == 0 && notes_lines("a") == 1 && notes_lines("a\nb\n") == 2 && notes_lines("a\nb\nc") == 3);
    notes_length_words(12, w, sizeof w);
    CHECK(!strcmp(w, "12 lines \xE2\x80\x94 short and focused: good."));
    notes_length_words(120, w, sizeof w);
    CHECK(strstr(w, "120 lines \xE2\x80\x94 fine; shorter usually works better") == w);
    notes_length_words(400, w, sizeof w);
    CHECK(strstr(w, "long: agents follow long instruction files less reliably") != NULL);
    char *c = notes_claude_import("Use tabs.\n");
    CHECK(c && !strcmp(c, "@AGENTS.md\n\nUse tabs.\n"));
    free(c);
    c = notes_claude_import(NULL);
    CHECK(c && !strcmp(c, "@AGENTS.md\n"));
    free(c);
    CHECK(notes_claude_import("@AGENTS.md\nmore\n") == NULL);
    CHECK(strstr(notes_draft_prompt(), "Write (or improve) AGENTS.md at the root of this repository") == notes_draft_prompt());
}
static void test_cross_review(void)   /* roadmap 131: the request to the reviewer, and its feedback back, in the desktop's words */
{
    char *r = xr_request("Codex", "make the port configurable", "--- a/app.js\n+++ b/app.js\n+const port = 1;\n");
    CHECK(r && !strncmp(r, "Please review changes that another coding agent (Codex) just made in this project.\n\nThe task it was given:\nmake the port configurable\n\nWhat it changed:\n```diff\n--- a/app.js", 158));
    CHECK(r && strstr(r, "Don't modify any files: only report."));
    free(r);
    r = xr_request("Claude", NULL, "x");
    CHECK(r && strstr(r, "The task it was given:\n(not recorded)\n"));
    free(r);
    char *big = malloc(70001);
    memset(big, 'a', 70000); big[70000] = 0;
    big[59999] = (char)0xC3; big[60000] = (char)0xA9;   /* (a character across the cut) */
    r = xr_request("Claude", "t", big);
    CHECK(r && strstr(r, "What it changed (truncated to the first 60 kB):") && strlen(r) < 61000 && !strstr(r, "\xC3\n"));
    free(r); free(big);
    char *f = xr_feedback("Claude", "Line 3 is wrong.");
    CHECK(f && !strcmp(f, "Claude reviewed your last changes. Their feedback:\n\nLine 3 is wrong.\n\nPlease fix the points you agree with, and tell me about any you disagree with."));
    free(f);
}
static void test_agent_doctor(void)   /* roadmap 129: the doctor's lines from given answers, in the desktop's words */
{
    char line[700], out[1500];
    ad_codex_account("{\"id\":2,\"result\":{\"account\":{\"type\":\"chatgpt\",\"email\":\"a@b.c\",\"planType\":\"pro\"}}}", line, sizeof line);
    CHECK(!strcmp(line, "- Sign-in: **signed in** with ChatGPT (a@b.c, pro)\n\n"));
    ad_codex_account("{\"id\":2,\"result\":{\"account\":{\"type\":\"apiKey\"}}}", line, sizeof line);
    CHECK(!strcmp(line, "- Sign-in: **an API key**\n\n"));
    ad_codex_account("{\"id\":2,\"result\":{\"account\":null,\"requiresOpenaiAuth\":true}}", line, sizeof line);
    CHECK(strstr(line, "**signed out**. Sign in:") != NULL);
    ad_codex_account("{\"id\":2,\"error\":{\"message\":\"token expired.\"}}", line, sizeof line);
    CHECK(strstr(line, "couldn't be renewed** (token expired). Sign in again") != NULL);
    ad_codex_account(NULL, line, sizeof line);
    CHECK(strstr(line, "no answer to `account/read`") != NULL);
    AdProbe r;
    memset(&r, 0, sizeof r);
    snprintf(r.start_err, sizeof r.start_err, "not found");
    ad_lines(AD_ACP, &r, out, sizeof out);
    CHECK(!strcmp(out, "- **Couldn't start it** in its agent mode (not found).\n\n"));
    r.started = 1; r.state = 1;
    snprintf(r.account, sizeof r.account, "- Sign-in: **an API key**\n\n");
    ad_lines(AD_CODEX, &r, out, sizeof out);
    CHECK(!strcmp(out, "- Handshake: **the app-server answers** (initialize)\n- Sign-in: **an API key**\n\n"));
    r.state = 0;
    ad_lines(AD_CODEX, &r, out, sizeof out);
    CHECK(strstr(out, "**no answer** within 15 seconds (an old version") != NULL);
    r.state = 3;
    ad_lines(AD_ACP, &r, out, sizeof out);
    CHECK(!strcmp(out, "- Handshake: **ready**: it answers and you're signed in (a session opened)\n\n"));
    r.state = 4; snprintf(r.refused, sizeof r.refused, "auth required");
    ad_lines(AD_ACP, &r, out, sizeof out);
    CHECK(strstr(out, "a session didn't open: **auth required** (signed in?)") != NULL);
    r.state = 2;
    ad_lines(AD_ACP, &r, out, sizeof out);
    CHECK(strstr(out, "**signing in failed**") != NULL);
}
static void test_shortstat(void)   /* roadmap 125: git's --shortstat read */
{
    int f = -1, a = -1, d = -1;
    git_shortstat_parse(" 3 files changed, 12 insertions(+), 4 deletions(-)\n", &f, &a, &d);
    CHECK(f == 3 && a == 12 && d == 4);
    git_shortstat_parse(" 1 file changed, 1 insertion(+)\n", &f, &a, &d);
    CHECK(f == 1 && a == 1 && d == 0);
    git_shortstat_parse(" 2 files changed, 7 deletions(-)\n", &f, &a, &d);
    CHECK(f == 2 && a == 0 && d == 7);
    git_shortstat_parse("", &f, &a, &d);
    CHECK(f == 0 && a == 0 && d == 0);
    git_shortstat_parse(NULL, &f, NULL, NULL);
    CHECK(f == 0);
}
static void test_share_page(void)   /* roadmap 137: the desktop's web page, portable: escaped, the folder's name only, no script, both themes */
{
    char *pg = share_page_html("Fix <b>the</b> \"port\"", "Claude Code", "", "/home/me/secret/proj", "# Hi\n\nSee `x < y`.\n\n<script>alert(1)</script>\n\n```c\nint x = 1;\n```\n", "2026-12-06");
    CHECK(pg != NULL);
    if (pg) {
        CHECK(strstr(pg, "<title>Fix &lt;b&gt;the&lt;/b&gt; &quot;port&quot;</title>") != NULL);
        CHECK(strstr(pg, "<p>Claude Code \xC2\xB7 default model \xC2\xB7 proj \xC2\xB7 2026-12-06</p>") != NULL);
        CHECK(strstr(pg, "/home/me") == NULL && strstr(pg, "secret") == NULL);   /* only the folder's name */
        CHECK(strstr(pg, "<script") == NULL && strstr(pg, "&lt;script&gt;") != NULL);   /* shown, never run */
        CHECK(strstr(pg, "prefers-color-scheme:dark") != NULL && strstr(pg, "<span class=\"ty\">int</span>") != NULL);
        CHECK(strstr(pg, "<footer>Shared from c3code.</footer>") != NULL && !strncmp(pg, "<!doctype html>", 15));
        free(pg);
    }
    pg = share_page_html("T", "Codex", "", "C:\\work\\app", "# T\n\n*Codex \xC2\xB7 C:\\work\\app \xC2\xB7 exported 2026-01-02 10:00*\n\n### You\n\nhello\n", "2026-01-02");   /* the export's header: left out (its path with it) */
    CHECK(pg && !strstr(pg, "work\\app") && !strstr(pg, "exported") && strstr(pg, "<h3>You</h3>") && strstr(pg, "<p>hello</p>"));
    free(pg);
    pg = share_page_html("", NULL, "opus", "C:\\work\\app\\", "", "2026-01-02");
    CHECK(pg && strstr(pg, "<title>Thread</title>") && strstr(pg, "Agent \xC2\xB7 opus \xC2\xB7 app \xC2\xB7 2026-01-02") && strstr(pg, "<p>(empty)</p>"));
    free(pg);
    char f[300];
    share_page_file("a/b: c?", f, sizeof f); CHECK_STR(f, "a_b_ c_.html");
    share_page_file("", f, sizeof f); CHECK_STR(f, "thread.html");
    char longt[400] = "";
    for (int i = 0; i < 79; i++) strcat(longt, "x");
    strcat(longt, "\xC3\xA9\xC3\xA9");   /* the 80th character whole; the 81st left out */
    share_page_file(longt, f, sizeof f); CHECK(strlen(f) == 79 + 2 + 5 && !strcmp(f + 81, ".html"));
}

static void test_convo_search(void)   /* roadmap 124: found with case folded, counted, a snippet around the first */
{
    size_t at = 99;
    CHECK(convo_find("The PORT is set; the port is read", "port", &at) == 2 && at == 4);
    CHECK(convo_find("Ünïcode ÜBER über", "über", &at) == 2 && at == 10);   /* ("Ünïcode " is 10 bytes) */
    CHECK(convo_find("ΑΒΓ and абв АБВ", "αβγ", &at) == 1 && at == 0 && convo_find("ΑΒΓ and абв АБВ", "абв", NULL) == 2);
    CHECK(convo_find("Łódź ŁÓDŹ", "łódź", NULL) == 2);
    CHECK(convo_find("aaaa", "aa", NULL) == 2 && convo_find("abc", "", NULL) == 0 && convo_find(NULL, "a", NULL) == 0 && convo_find("abc", "x", NULL) == 0);
    char sn[600];
    convo_snippet("short text\nhere", 6, sn, sizeof sn);
    CHECK(!strcmp(sn, "short text here"));
    char lng[400]; memset(lng, 'a', 100); memcpy(lng + 100, "NEEDLE", 6); memset(lng + 106, 'b', 200); lng[306] = 0;
    convo_snippet(lng, 100, sn, sizeof sn);
    CHECK(!strncmp(sn, "\xE2\x80\xA6", 3) && strlen(sn) == 3 + 110 && !strncmp(sn + 3, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaNEEDLE", 46));
    convo_snippet("\xC3\xBC\xC3\xBC\xC3\xBC", 4, sn, sizeof sn);   /* (whole characters) */
    CHECK(!strcmp(sn, "\xC3\xBC\xC3\xBC\xC3\xBC"));
    convo_snippet(lng, 100, sn, 10);
    CHECK(strlen(sn) < 10);
}
static void test_away_digest(void)   /* roadmap 123: the desktop's "while you were away", portable */
{
    const char *l1[] = { "{\"c3\":\"user\",\"text\":\"old\",\"c3ts\":100}", "{\"c3\":\"done\",\"c3ts\":100}",
                         "{\"c3\":\"changes\",\"text\":\"2 files changed, +5 -1\",\"c3ts\":2000}", "{\"c3\":\"done\",\"c3ts\":2001}", "{\"type\":\"result\",\"c3ts\":2100}" };
    const char *l2[] = { "{\"c3\":\"shell\",\"cmd\":\"npm test\\nmore\",\"exit\":1,\"text\":\"ok 1\\nFAIL port test\\n\",\"c3ts\":1500}" };
    const char *l3[] = { "{\"c3\":\"error\",\"text\":\"Claude Code stopped\\nsecond line\",\"c3ts\":1200}", "{\"c3\":\"shell\",\"cmd\":\"ls\",\"exit\":0,\"text\":\"a\",\"c3ts\":1300}" };
    AwayThread t[4] = {
        { "Fix the port", "Claude Code", AWAY_NONE, NULL, l1, 5, 0.42 },
        { "Tests", "Codex", AWAY_RUN, "npm test\nsecond", l2, 1, 0 },
        { "Ask", "Claude Code", AWAY_QUESTION, "Which port?", l3, 2, 0.001 },
        { "Quiet", "Codex", AWAY_NONE, NULL, l1, 2, 0 },
    };
    AwayCounts k;
    char *md = away_digest(t, 4, 1000, 1000 + 125 * 60, "Ctrl+J goes through them.", &k);
    CHECK(md && k.needs == 2 && k.finished == 1 && k.problems == 2);
    { const char *hd = "# While you were away (125 min)\n\n## Needs you (2)\n\n"; CHECK(md && !strncmp(md, hd, strlen(hd))); }
    CHECK(md && strstr(md, "- **Tests** (Codex): wants to run `npm test`\n- **Ask** (Claude Code): has a question: `Which port?`\n\nCtrl+J goes through them.\n\n## Problems (2)\n\n"));
    CHECK(md && strstr(md, "- **Tests**: `npm test` failed (exit 1): FAIL port test\n- **Ask**: Claude Code stopped\n\n## Done (1)\n\n- **Fix the port** (Claude Code): 2 turns \xC2\xB7 2 files changed, +5 -1 \xC2\xB7 $0.42\n"));
    CHECK(md && !strstr(md, "Quiet"));
    free(md);
    CHECK(away_digest(t + 3, 1, 1000, 5000, NULL, &k) == NULL && !k.needs && !k.finished && !k.problems);   /* nothing since then */
    CHECK(away_digest(NULL, 0, 0, 0, NULL, NULL) == NULL);
    t[1].lines = NULL; t[1].nlines = 0;
    md = away_digest(t + 1, 1, 1000, 1060, NULL, &k);   /* needs you, no hint: the list and nothing after it */
    CHECK(md && k.needs == 1 && !strcmp(md, "# While you were away (1 min)\n\n## Needs you (1)\n\n- **Tests** (Codex): wants to run `npm test`\n\n"));
    free(md);
}
static void test_linear_spec(void)   /* roadmaps 119, 122: the Done comment; sub-issues added to a spec */
{
    CHECK(linear_spec_item_from_linear("ENG-50: Reject non-numbers") && linear_spec_item_from_linear("A2-7: x"));   /* (from Linear: not sent back) */
    CHECK(!linear_spec_item_from_linear("Add the port check") && !linear_spec_item_from_linear("eng-50: lower") && !linear_spec_item_from_linear("ENG-: x") && !linear_spec_item_from_linear("ENG-5 no colon") && !linear_spec_item_from_linear("UTF-8:handle"));
    char *c = linear_done_comment("feat/port", "It checks the port now.");
    CHECK(c && !strcmp(c, "Done in c3code on branch feat/port.\n\nIt checks the port now."));
    free(c);
    c = linear_done_comment(NULL, NULL);
    CHECK(c && !strcmp(c, "Done in c3code.\n\n"));
    free(c);
    cJSON *is = cJSON_Parse("{\"children\":{\"nodes\":[{\"identifier\":\"ENG-50\",\"title\":\"Reject non-numbers\",\"state\":{\"type\":\"unstarted\"}},"
                            "{\"identifier\":\"ENG-51\",\"title\":\"Reject out-of-range ports\",\"state\":{\"type\":\"completed\"}}]}}");
    int n = -1;
    char *o = linear_spec_add_children(NULL, is, &n);
    CHECK(n == 2 && o && !strcmp(o, "# Spec\n\n## Requirements\n- [ ] ENG-50: Reject non-numbers\n- [x] ENG-51: Reject out-of-range ports\n"));
    free(o);
    o = linear_spec_add_children("# Spec\n- [ ] ENG-50: there already", is, &n);
    CHECK(n == 1 && o && !strcmp(o, "# Spec\n- [ ] ENG-50: there already\n- [x] ENG-51: Reject out-of-range ports\n"));
    free(o);
    o = linear_spec_add_children("x\n", NULL, &n);
    CHECK(n == 0 && o && !strcmp(o, "x\n"));
    free(o);
    cJSON_Delete(is);
}

static void test_sharpen_brief(void)   /* roadmap 112: the sharpener's request, and its reply made ready for the box */
{
    char *p = sharpen_brief_prompt("fix the login bug");
    CHECK(p && strstr(p, "clear brief for a coding agent") && strstr(p, "Acceptance criteria:") && strstr(p, "Likely files: @path"));
    CHECK(p && strstr(p, "at most three") && !strcmp(p + strlen(p) - strlen("The request:\nfix the login bug"), "The request:\nfix the login bug"));
    free(p);
    p = sharpen_brief_prompt(NULL);
    CHECK(p && strstr(p, "The request:\n"));
    free(p);
    char a[] = "\n  Fix the login.\n\nAcceptance criteria:\n- it works\n\n \n";
    CHECK(!strcmp(sharpen_brief_clean(a), "Fix the login.\n\nAcceptance criteria:\n- it works"));
    char b[] = "```markdown\nFix the login.\n- it works\n```\n";
    CHECK(!strcmp(sharpen_brief_clean(b), "Fix the login.\n- it works"));
    char c[] = "Use `x` here, then ```y```";   /* not fenced as a whole: kept */
    CHECK(!strcmp(sharpen_brief_clean(c), "Use `x` here, then ```y```"));
    char d[] = "```\n```";
    CHECK(sharpen_brief_clean(d) == d);
    char e[] = "  \n";
    CHECK(!strcmp(sharpen_brief_clean(e), ""));
    CHECK(sharpen_brief_clean(NULL) == NULL);
}

static void test_next_steps(void)   /* roadmap 111: what to do next after a turn, as the desktop suggests it */
{
    NsFacts f = { 0 };
    NsStep s[6];
    char w[300];
    CHECK(ns_list(&f, s, 6) == 0);
    ns_chip(s, 0, w, sizeof w);
    CHECK(!w[0]);
    f.changed = 2; f.untested = 1;
    snprintf(f.test_cmd, sizeof f.test_cmd, "npm test");
    CHECK(ns_list(&f, s, 6) == 1 && s[0].kind == NS_TESTS && !strcmp(s[0].label, "Run the tests (npm test)"));
    ns_chip(s, 1, w, sizeof w);
    CHECK(!strcmp(w, "Next: Run the tests (npm test)"));
    f.ci_failing = 1; f.worktree = 1;
    snprintf(f.risk_why, sizeof f.risk_why, "touches a migration");
    snprintf(f.spec_next, sizeof f.spec_next, "Add the login page");
    int n = ns_list(&f, s, 6);   /* best first; no commit while CI fails */
    CHECK(n == 4 && s[0].kind == NS_CI && !strcmp(s[0].label, "Check and fix the failing CI") && s[1].kind == NS_TESTS && s[2].kind == NS_RISK && !strcmp(s[2].label, "Review the risky change: touches a migration") && s[3].kind == NS_SPEC && !strcmp(s[3].label, "Next in the spec: Add the login page"));
    ns_chip(s, n, w, sizeof w);
    CHECK(!strcmp(w, "Next: Check and fix the failing CI  (+3)"));
    f.ci_failing = 0; f.untested = 0; f.test_cmd[0] = 0; f.risk_why[0] = 0; f.spec_next[0] = 0;
    CHECK(ns_list(&f, s, 6) == 1 && s[0].kind == NS_COMMIT && !strcmp(s[0].label, "Commit and open a pull request"));
    f.changed = 0;   /* nothing changed: nothing to test, review or commit */
    f.untested = 1; f.worktree = 1;
    CHECK(ns_list(&f, s, 6) == 0);
    f.changed = 1; f.untested = 1;
    CHECK(ns_list(&f, s, 6) == 2 && !strcmp(s[0].label, "Run the tests") && ns_list(&f, s, 1) == 1);
    const char *c1[] = { "ls -la", "npm test -- --watch=false" }, *c2[] = { "git status", NULL }, *c3[] = { "cargo test" };
    CHECK(ns_ran_tests(c1, 2) && !ns_ran_tests(c2, 2) && ns_ran_tests(c3, 1) && !ns_ran_tests(NULL, 0));
    ns_test_message("pytest", w, sizeof w);
    CHECK(!strcmp(w, "Run the tests (pytest) and fix anything that fails."));
    ns_test_message("", w, sizeof w);
    CHECK(!strcmp(w, "Run the tests and fix anything that fails."));
    CHECK(!strcmp(ns_kind_name(NS_COMMIT), "commit") && ns_kind("spec") == NS_SPEC && ns_kind("nope") == -1 && !*ns_kind_name(9));
    char d[] = "/tmp/c3ns_XXXXXX";
    if (mkdtemp(d)) {
        char p[200];
        CHECK(!*ns_test_guess(d) && !*ns_test_guess(NULL));
        snprintf(p, sizeof p, "%s/Makefile", d);
        FILE *fp = fopen(p, "wb"); if (fp) fclose(fp);
        CHECK(!strcmp(ns_test_guess(d), "make test"));
        snprintf(p, sizeof p, "%s/package.json", d);
        fp = fopen(p, "wb"); if (fp) fclose(fp);
        CHECK(!strcmp(ns_test_guess(d), "npm test"));   /* the first of the desktop's order */
        remove(p);
        snprintf(p, sizeof p, "%s/Makefile", d);
        remove(p);
        rmdir(d);
    }
}

static void test_thread_budget(void)   /* roadmap 108: a thread's spending limit, as the desktop keeps it */
{
    Budget b = { 0 };
    char w[300];
    CHECK(!tb_check(&b, 100, w, sizeof w) && !w[0] && !tb_refuses(&b, 100, w, sizeof w));   /* none: nothing */
    tb_set(&b, 10, 2, w, sizeof w);
    CHECK(!strcmp(w, "Spending limit: $10.00 ($2.00 spent so far).") && !b.warned && !b.hit);
    CHECK(!tb_check(&b, 7.9, w, sizeof w) && !w[0]);
    CHECK(!tb_check(&b, 8.5, w, sizeof w) && !strcmp(w, "This thread has used 80% of its spending limit ($8.50 of $10.00)."));
    CHECK(!tb_check(&b, 9, w, sizeof w) && !w[0]);   /* (once) */
    CHECK(!tb_refuses(&b, 9.99, w, sizeof w));
    CHECK(tb_check(&b, 10.25, w, sizeof w) && !strcmp(w, "This thread reached its spending limit ($10.00; $10.25 spent): nothing more is sent until you raise it."));
    CHECK(!tb_check(&b, 11, w, sizeof w) && !w[0]);   /* (once) */
    CHECK(tb_refuses(&b, 11, w, sizeof w) && !strcmp(w, "Not sent: this thread has reached its spending limit ($10.00; $11.00 spent). Raise it to go on."));
    tb_set(&b, 20, 11, w, sizeof w);   /* raised: it goes on; 80% of the new one not yet */
    CHECK(!b.hit && !b.warned && !tb_refuses(&b, 11, w, sizeof w));
    tb_set(&b, 12, 11, w, sizeof w);   /* set where 80% is passed already: not warned again */
    CHECK(b.warned && !b.hit && !tb_check(&b, 11.5, w, sizeof w) && !w[0]);
    tb_set(&b, 0, 11, w, sizeof w);
    CHECK(!strcmp(w, "No spending limit for this thread.") && b.budget == 0 && !tb_refuses(&b, 1000, w, sizeof w));
}

static void test_pull_reqs(void)   /* roadmap 107: gh's pull requests, as the desktop reads them */
{
    PrRow r[4];
    int n = pr_parse_list("[{\"number\":12,\"title\":\"Fix the port\",\"author\":{\"login\":\"ana\"},\"headRefName\":\"fix-port\",\"isDraft\":false,\"reviewDecision\":\"CHANGES_REQUESTED\",\"url\":\"https://github.com/o/r/pull/12\"},"
                          "{\"number\":13,\"title\":\"Docs\",\"author\":{\"login\":\"bo\"},\"headRefName\":\"docs\",\"isDraft\":true,\"reviewDecision\":\"\"}]", r, 4);
    CHECK(n == 2 && r[0].number == 12 && !strcmp(r[0].author, "ana") && !strcmp(r[0].branch, "fix-port") && !r[0].draft && r[1].draft && !strcmp(pr_decision_words(r[0].decision), "changes requested") && !*pr_decision_words(r[1].decision));
    CHECK(pr_parse_list("no git remotes found\n", r, 4) == -1 && pr_parse_list(NULL, r, 4) == -1 && pr_parse_list("[]", r, 4) == 0);
    CHECK(!strcmp(pr_decision_words("APPROVED"), "approved") && !strcmp(pr_decision_words("REVIEW_REQUIRED"), "review required"));
    int k = 0;
    char *t = pr_tasks("{\"number\":12,\"reviews\":[{\"author\":{\"login\":\"bo\"},\"state\":\"CHANGES_REQUESTED\",\"body\":\"Add a test.\"},{\"author\":{\"login\":\"cy\"},\"body\":\"\"}],"
                       "\"comments\":[{\"author\":{\"login\":\"ana\"},\"body\":\"Rebased.\"}]}",
                       "[{\"path\":\"src/app.js\",\"line\":2,\"user\":{\"login\":\"bo\"},\"body\":\"Use 8080 here.\"}]", &k);
    CHECK(t && k == 3 && !strcmp(t, "1. bo (review): Add a test.\n2. ana: Rebased.\n3. src/app.js, line 2 (bo): Use 8080 here.\n"));
    free(t);
    CHECK(!pr_tasks("{\"reviews\":[],\"comments\":[]}", "[]", &k) && k == 0 && !pr_tasks(NULL, NULL, NULL));
    char *m = pr_review_request(12, "Fix the port", "ana");
    CHECK(strstr(m, "Review pull request #12, \"Fix the port\" by ana; you're on its branch.") && strstr(m, "`gh pr diff 12`") && strstr(m, "Don't change any files."));
    free(m);
    m = pr_address_request(12, "Fix the port", "1. bo (review): Add a test.\n");
    CHECK(strstr(m, "Address the review comments on pull request #12, \"Fix the port\"; you're on its branch.") && strstr(m, "\n\n1. bo (review): Add a test.\n"));
    free(m);
}

static void test_unchecked(void)   /* roadmap 106: what Auto mode couldn't check, as Claude Code 2.1.337 says it */
{
    char w[800];
    int only = -1;
    cJSON *r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"I tried.\",\"errors\":[\"Auto mode could not check some actions Claude tried, so they did not run: Bash (2 calls), Write. To run them, use another permission mode. [auto_mode_unchecked]\"],"
                           "\"permission_denials\":[{\"tool_name\":\"Bash\",\"tool_use_id\":\"a\",\"tool_input\":{},\"auto_mode_unchecked\":\"no_check_in_session\"},{\"tool_name\":\"Bash\",\"tool_use_id\":\"b\",\"tool_input\":{},\"auto_mode_unchecked\":\"no_verdict\"},"
                           "{\"tool_name\":\"Write\",\"tool_use_id\":\"c\",\"tool_input\":{},\"auto_mode_unchecked\":\"no_verdict\"},{\"tool_name\":\"Edit\",\"tool_use_id\":\"d\",\"tool_input\":{}}]}");
    CHECK(as_unchecked(r, w, sizeof w, &only) && only == 1);
    CHECK(!strcmp(w, "Auto mode couldn't check some of Claude Code's steps, so they didn't run: Bash (2 calls), Write. They weren't judged unsafe. Auto mode's check doesn't run in this session: to run them, switch this thread to another mode."));
    cJSON_Delete(r);
    r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"permission_denials\":[{\"tool_name\":\"Bash\",\"tool_use_id\":\"a\",\"tool_input\":{},\"auto_mode_unchecked\":\"no_verdict\"}]}");
    CHECK(as_unchecked(r, w, sizeof w, &only) && only == 0 && strstr(w, "didn't run: Bash. They weren't judged unsafe. Its check gave no verdict (an outage, say): try again, or switch this thread to another mode."));
    cJSON_Delete(r);
    r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"errors\":[\"x [auto_mode_unchecked]\"],\"permission_denials\":[{\"tool_name\":\"Bash\",\"auto_mode_unchecked\":\"no_verdict\"}]}");
    CHECK(as_unchecked(r, w, sizeof w, &only) && only == 0);   /* (it stopped early: still a failed turn) */
    cJSON_Delete(r);
    r = cJSON_Parse("{\"type\":\"result\",\"subtype\":\"success\",\"permission_denials\":[{\"tool_name\":\"Bash\"}]}");
    CHECK(!as_unchecked(r, w, sizeof w, &only) && !w[0] && !as_unchecked(NULL, w, sizeof w, NULL));   /* (refused otherwise: as before, roadmap 43) */
    cJSON_Delete(r);
    char *fx = as_fix_request("npm ERR! build failed");   /* "Ask the agent to fix this" (roadmap 109), in the desktop's words */
    CHECK(fx && !strcmp(fx, "This error came up:\n```\nnpm ERR! build failed\n```\nPlease find the cause and fix it."));
    free(fx);
}

static void test_ci_checks(void)   /* roadmap 105: gh pr checks, as the desktop says them */
{
    CiResult r;
    char w[900];
    const char *fail = "[{\"name\":\"lint\",\"state\":\"SUCCESS\",\"bucket\":\"pass\",\"link\":\"https://github.com/me/app/actions/runs/700/job/1\"},"
                       "{\"name\":\"build\",\"state\":\"FAILURE\",\"bucket\":\"fail\",\"link\":\"https://github.com/me/app/actions/runs/701/job/2\"},"
                       "{\"name\":\"e2e\",\"state\":\"FAILURE\",\"bucket\":\"fail\",\"link\":\"https://github.com/me/app/actions/runs/701/job/3\"},"
                       "{\"name\":\"deploy\",\"state\":\"PENDING\",\"bucket\":\"pending\",\"link\":\"\"}]";
    CHECK(ci_parse(fail, &r) && r.pass == 1 && r.fail == 2 && r.pending == 1 && r.nruns == 1 && !strcmp(r.runs[0], "701") && !strcmp(r.failing, "build, e2e"));
    ci_summary(&r, fail, w, sizeof w);
    CHECK(!strcmp(w, "CI: 2 failing (build, e2e), 1 passed, 1 pending"));
    char *logs[2] = { "build\tRun npm test\t1 failing", NULL };
    char *m = ci_fix_message(&r, logs);
    CHECK(m && strstr(m, "The CI checks on this branch's pull request are failing: build, e2e.\n") == m && strstr(m, "The end of the failed log (run 701):\n```\nbuild\tRun npm test\t1 failing\n```") && strstr(m, "Please find the cause"));
    free(m);
    CHECK(ci_parse("[{\"name\":\"a\",\"bucket\":\"pass\"},{\"name\":\"b\",\"bucket\":\"pending\"}]", &r) && !ci_fix_message(&r, NULL));
    ci_summary(&r, NULL, w, sizeof w); CHECK(!strcmp(w, "CI: 1 passed, 1 still running"));
    CHECK(ci_parse("[{\"name\":\"a\",\"bucket\":\"pass\"}]", &r)); ci_summary(&r, NULL, w, sizeof w); CHECK(!strcmp(w, "CI: all 1 checks passed"));
    CHECK(!ci_parse("no pull requests found for branch \"main\"\n", &r));
    ci_summary(&r, "no pull requests found for branch \"main\"\n", w, sizeof w); CHECK(!strcmp(w, "CI: no pull requests found for branch \"main\""));
    CHECK(!ci_parse(NULL, &r)); ci_summary(&r, NULL, w, sizeof w); CHECK(!strcmp(w, "CI: gh isn't installed or isn't signed in"));
}

static void test_saved_prompts(void)   /* roadmap 104: prompts.md as the desktop reads it */
{
    SavedPrompt p[8];
    int n = sp_parse("# c3code saved prompts\n# a comment\n\n## review\r\nReview it.\nCarefully.\n\n\n## empty\n## last\n\n  Fix {{last_error}}", p, 8);
    CHECK(n == 3 && !strcmp(p[0].name, "review") && !strcmp(p[0].body, "Review it.\nCarefully.") && !strcmp(p[1].name, "empty") && !p[1].body[0] && !strcmp(p[2].name, "last") && !strcmp(p[2].body, "  Fix {{last_error}}"));
    sp_free(p, n);
    n = sp_parse(sp_starter(), p, 8);
    CHECK(n == 5 && !strcmp(p[0].name, "review") && !strcmp(p[4].name, "plan") && strstr(p[3].body, "commit message"));
    char d[16];
    sp_first_line(p[0].body, d, sizeof d);
    CHECK(strlen(d) == 15 && !strncmp(d, p[0].body, 15));
    sp_free(p, n);
    sp_first_line("caf\xC3\xA9 au lait", d, 5);   /* (cut on a character's edge) */
    CHECK(!strcmp(d, "caf"));
    CHECK(sp_parse(NULL, p, 8) == 0 && sp_parse("## a\nx\n## b\ny", p, 1) == 1 && !strcmp(p[0].body, "x"));
    sp_free(p, 1);
}

static void test_extra_repos(void)   /* roadmap 101: a thread's other repositories, beyond the desktop */
{
    char d[200] = "", why[200];
    CHECK(repos_count(d) == 0 && repos_count(NULL) == 0 && !repos_has(d, "/a"));
    CHECK(repos_add(d, sizeof d, "/proj", "/api", why, sizeof why) && !strcmp(d, "/api") && !why[0]);
    CHECK(repos_add(d, sizeof d, "/proj", "/web", why, sizeof why) && !strcmp(d, "/api\n/web") && repos_count(d) == 2);
    CHECK(!repos_add(d, sizeof d, "/proj", "/proj/", why, sizeof why) && !strcmp(why, "That's this thread's own folder."));
    CHECK(!repos_add(d, sizeof d, "/proj", "/web/", why, sizeof why) && !strcmp(why, "This thread works in /web/ already.") && repos_has(d, "/web/"));
    CHECK(!repos_add(d, sizeof d, "/proj", "", why, sizeof why) && strstr(why, "full path") && !repos_add(d, sizeof d, "/proj", "/a\nb", why, sizeof why));
    CHECK(repos_add(d, sizeof d, "/proj", "/c", why, sizeof why) && repos_add(d, sizeof d, "/proj", "/e", why, sizeof why) && repos_count(d) == 4);
    CHECK(!repos_add(d, sizeof d, "/proj", "/f", why, sizeof why) && !strcmp(why, "A thread can work in up to four other repositories."));
    CHECK(repos_remove(d, sizeof d, "/web") && !strcmp(d, "/api\n/c\n/e") && !repos_remove(d, sizeof d, "/web"));
    CHECK(repos_remove(d, sizeof d, "/api") && repos_remove(d, sizeof d, "/e") && !strcmp(d, "/c") && repos_remove(d, sizeof d, "/c") && !d[0]);
    char small[8] = "";
    CHECK(!repos_add(small, sizeof small, "/p", "/a-long-one", why, sizeof why) && !small[0]);
    char m[300];
    repos_said(1, "/api", "claude", 1, m, sizeof m); CHECK(!strcmp(m, "This thread also works in /api (Claude picks it up with your next message)."));
    repos_said(1, "/api", "codex", 1, m, sizeof m); CHECK(!strcmp(m, "This thread also works in /api (Codex picks it up with your next message)."));
    repos_said(1, "/api", "claude", 0, m, sizeof m); CHECK(!strcmp(m, "This thread also works in /api."));
    repos_said(1, "/api", "gemini", 1, m, sizeof m); CHECK(!strcmp(m, "This thread also works in /api."));
    repos_said(0, "/api", "codex", 1, m, sizeof m); CHECK(!strcmp(m, "This thread no longer works in /api."));
    CHECK(repos_need_restart("claude") && repos_need_restart("codex") && !repos_need_restart("gemini") && !repos_need_restart(NULL));
    char *n = repos_first_note("/api\n/web", "fix it");
    CHECK(n && !strcmp(n, "This task also involves these other repositories; use their full paths:\n- /api\n- /web\n\nfix it"));
    free(n);
    CHECK(!repos_first_note("", "fix it") && !repos_first_note(NULL, "x"));
    AgentCmd ac = { .add_dirs = "/api\n/web" };   /* Claude Code: --add-dir, as the desktop gives them */
    char args[2000];
    CHECK(agent_cmd_claude(&ac, args, sizeof args) && strstr(args, "--add-dir \"/api\"") && strstr(args, "--add-dir \"/web\""));
    char *cfg = codex_config(NULL, "/api\n/web");   /* Codex: its thread's writable roots */
    CHECK(cfg && strstr(cfg, "\"writable_roots\":[\"/api\",\"/web\"]"));
    free(cfg);
}

static void test_codex_roots(void)   /* roadmap 100: a Codex thread's other repositories, as Codex 0.174.0 takes them */
{
    char *c = codex_config(NULL, NULL);
    CHECK(c == NULL);   /* none: as before */
    c = codex_config(NULL, "C:\\proj2\nC:\\proj3");
    CHECK(c && !strcmp(c, "{\"sandbox_workspace_write\":{\"writable_roots\":[\"C:\\\\proj2\",\"C:\\\\proj3\"]}}"));
    free(c);
    c = codex_config("{\"mcpServers\":{\"db\":{\"command\":\"dbsrv\"}}}", "C:\\proj2");
    CHECK(c && strstr(c, "\"mcp_servers\":{\"db\":{\"command\":\"dbsrv\"}}") && strstr(c, "\"sandbox_workspace_write\":{\"writable_roots\":[\"C:\\\\proj2\"]}"));   /* beside its MCP servers (78) */
    free(c);
    c = codex_config("{\"mcpServers\":{\"db\":{\"command\":\"dbsrv\"}}}", NULL);
    CHECK(c && !strstr(c, "sandbox_workspace_write"));
    free(c);
    /* the engine: thread/start's config, skills/list's folders, and a folder sandbox switched in place */
    Turn t;
    TurnSink sk = ts_sink();
    sk.switched = ts_switched;
    g_tw[0] = g_te[0] = 0;
    turn_init(&t, TK_CODEX, "C:\\proj", "on-request", NULL, NULL, sk);
    TurnOpts o = { .approval = "on-request", .sandbox = "workspace-write", .name = "Codex", .add_dirs = "C:\\proj2" };
    turn_set_options(&t, &o);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    CHECK(strstr(g_tw, "\"method\":\"thread/start\"") && strstr(g_tw, "\"config\":{\"sandbox_workspace_write\":{\"writable_roots\":[\"C:\\\\proj2\"]}}"));
    g_tw[0] = 0;
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"},\"approvalPolicy\":\"on-request\",\"sandbox\":{\"type\":\"workspaceWrite\",\"writableRoots\":[\"C:\\\\proj2\"]}}}");
    CHECK(strstr(g_tw, "\"skills/list\"") && strstr(g_tw, "\"cwds\":[\"C:\\\\proj\",\"C:\\\\proj2\"]"));
    CHECK(turn_set_mode(&t, "read-only", "on-request", "read-only", "read-only"));
    g_tw[0] = 0;
    turn_send(&t, "look");
    CHECK(strstr(g_tw, "\"sandboxPolicy\":{\"type\":\"readOnly\"}"));   /* (read-only: nothing to write in) */
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"t1\",\"status\":\"completed\"}}}");
    CHECK(turn_set_mode(&t, "on-request", "on-request", "workspace-write", "on-request"));
    g_tw[0] = 0;
    turn_send(&t, "go");
    CHECK(strstr(g_tw, "\"sandboxPolicy\":{\"type\":\"workspaceWrite\",\"writableRoots\":[\"C:\\\\proj2\"]}"));   /* (kept: a policy without them leaves them out) */
    turn_free(&t);
    /* a thread with none: as before */
    g_tw[0] = 0;
    turn_init(&t, TK_CODEX, "C:\\proj", "on-request", NULL, NULL, sk);
    TurnOpts o2 = { .approval = "on-request", .sandbox = "workspace-write", .name = "Codex" };
    turn_set_options(&t, &o2);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"}}}");
    CHECK(!strstr(g_tw, "writable_roots") && strstr(g_tw, "\"cwds\":[\"C:\\\\proj\"]"));
    CHECK(turn_set_mode(&t, "read-only", "on-request", "read-only", "read-only") && turn_set_mode(&t, "on-request", "on-request", "workspace-write", "on-request"));
    g_tw[0] = 0;
    turn_send(&t, "go");
    CHECK(strstr(g_tw, "\"sandboxPolicy\":{\"type\":\"workspaceWrite\"}"));
    turn_free(&t);
}

static void test_codex_reqs(void)   /* roadmap 99: what an organization allows Codex, as Codex 0.174.0 says it */
{
    /* the words, alone */
    char w[600];
    CHECK(cx_req_words("never", "danger-full-access", "on-request", "read-only", "/etc/codex/requirements.toml", 0, w, sizeof w)
          && !strcmp(w, "Your organization's requirements for Codex (set by /etc/codex/requirements.toml) don't allow full access or working without asking: Codex works read-only, asking when it needs to."));
    CHECK(cx_req_words("on-request", "danger-full-access", "on-request", "workspace-write", NULL, 1, w, sizeof w)
          && !strcmp(w, "Your organization's requirements for Codex don't allow full access: Codex goes on writing only in its folder, asking when it needs to."));
    CHECK(!cx_req_words("on-request", "read-only", "on-request", "read-only", NULL, 0, w, sizeof w) && !w[0]);   /* (as asked) */
    CHECK(cx_req_words(NULL, NULL, "on-request", "read-only", "R", 0, w, sizeof w) && strstr(w, "(set by R) don't allow what this thread's mode asks for: Codex works read-only"));   /* (resumed: nothing asked) */
    /* the lists */
    CxConn c = { 0 };
    CxEvent ev[8];
    CHECK(cx_req_allowed(&c, "never", "danger-full-access", NULL, NULL));   /* none known: all */
    char *r = cx_req_read(&c);
    CHECK(r && !strcmp(r, "{\"id\":2000000099,\"method\":\"configRequirements/read\",\"params\":{}}") && c.next == 0);   /* (the others' ids don't move) */
    free(r);
    CHECK(cx_parse(&c, "{\"id\":2000000099,\"result\":{\"supportsIndependentSpeedModes\":true,\"requirements\":{\"allowedApprovalPolicies\":[\"on-request\",\"untrusted\"],\"allowedSandboxModes\":[\"read-only\",\"workspace-write\"],\"allowedWebSearchModes\":null}}}", ev, 8) == 0);
    int a, b;
    CHECK(c.req.known && !cx_req_allowed(&c, "never", "workspace-write", &a, &b) && !a && b);
    CHECK(!cx_req_allowed(&c, "untrusted", "danger-full-access", &a, &b) && a && !b);
    CHECK(cx_req_allowed(&c, "on-request", "read-only", NULL, NULL));
    CxConn d = { 0 };
    free(cx_req_read(&d));
    CHECK(cx_parse(&d, "{\"id\":2000000099,\"result\":{\"requirements\":null}}", ev, 8) == 0 && !d.req.known && cx_req_allowed(&d, "never", "danger-full-access", NULL, NULL));
    free(cx_req_read(&d));
    CHECK(cx_parse(&d, "{\"id\":2000000099,\"error\":{\"code\":-32601,\"message\":\"method not found\"}}", ev, 8) == 0 && !d.req.known);   /* an older Codex: no error said */
    /* the engine: a thread started with what isn't allowed, said once in plain words, not Codex's */
    Turn t;
    TurnSink sk = ts_sink();
    sk.switched = ts_switched;
    sk.said = as_sink;
    g_tw[0] = g_te[0] = 0; g_as_n = 0; g_as_text[0] = 0;
    turn_init(&t, TK_CODEX, "/w", "never", NULL, NULL, sk);
    TurnOpts o = { .approval = "never", .sandbox = "danger-full-access", .name = "Codex" };
    turn_set_options(&t, &o);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    CHECK(strstr(g_tw, "\"configRequirements/read\"") && strstr(g_tw, "\"id\":2,\"method\":\"thread/start\"") && strstr(g_tw, "\"approvalPolicy\":\"never\"") && strstr(g_tw, "\"sandbox\":\"danger-full-access\""));
    turn_line(&t, "{\"id\":2000000099,\"result\":{\"requirements\":{\"allowedApprovalPolicies\":[\"on-request\",\"untrusted\"],\"allowedSandboxModes\":[\"read-only\",\"workspace-write\"]}}}");
    turn_line(&t, "{\"method\":\"configWarning\",\"params\":{\"summary\":\"Configured value for `approval_policy` is disallowed by requirements; falling back to required value OnRequest. Details: invalid value for `approval_policy`: `Never` is not in the allowed set [OnRequest, UnlessTrusted] (set by C:\\\\ProgramData\\\\OpenAI\\\\Codex\\\\requirements.toml)\",\"details\":null}}");
    turn_line(&t, "{\"method\":\"configWarning\",\"params\":{\"summary\":\"Configured value for `permission_profile` is disallowed by requirements; falling back to required value Managed { file_system: Restricted { entries: [] }, network: Restricted }. Details: (set by C:\\\\ProgramData\\\\OpenAI\\\\Codex\\\\requirements.toml)\",\"details\":null}}");
    CHECK(g_as_n == 0);   /* (not yet: what it works with comes in thread/start's answer) */
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"},\"approvalPolicy\":\"on-request\",\"sandbox\":{\"type\":\"readOnly\",\"networkAccess\":false}}}");
    turn_line(&t, "{\"method\":\"warning\",\"params\":{\"threadId\":\"th_1\",\"message\":\"Configured value for `approval_policy` is disallowed by requirements; falling back to required value OnRequest. (set by C:\\\\ProgramData\\\\OpenAI\\\\Codex\\\\requirements.toml)\"}}");
    CHECK(g_as_n == 1 && g_as_kind == AS_WARNING && !strcmp(g_as_text, "Your organization's requirements for Codex (set by C:\\ProgramData\\OpenAI\\Codex\\requirements.toml) don't allow full access or working without asking: Codex works read-only, asking when it needs to."));
    turn_line(&t, "{\"method\":\"warning\",\"params\":{\"threadId\":\"th_1\",\"message\":\"Something else\"}}");
    CHECK(g_as_n == 2 && strstr(g_as_text, "Something else"));   /* (its other warnings, as before) */
    /* a mode switched in place: what isn't allowed isn't sent; said what it goes on with */
    g_te[0] = 0;
    CHECK(turn_set_mode(&t, "full", "on-request", "danger-full-access", "full") && strstr(g_te, "switched 3 0 Your organization's requirements for Codex (set by C:\\ProgramData\\OpenAI\\Codex\\requirements.toml) don't allow full access: Codex goes on read-only, asking when it needs to."));
    g_tw[0] = 0;
    turn_send(&t, "go");
    CHECK(strstr(g_tw, "\"method\":\"turn/start\"") && strstr(g_tw, "\"approvalPolicy\":\"on-request\"") && !strstr(g_tw, "sandboxPolicy"));   /* (what's allowed of it goes) */
    turn_line(&t, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"t1\",\"status\":\"completed\"}}}");
    g_te[0] = 0;
    CHECK(turn_set_mode(&t, "on-request", "on-request", "workspace-write", "on-request") && strstr(g_te, "switched 3 1 Codex works in on-request mode"));   /* allowed: as before */
    g_te[0] = 0;
    CHECK(turn_set_mode(&t, "never", "never", "danger-full-access", "never") && strstr(g_te, "don't allow full access or working without asking: Codex goes on writing only in its folder, asking when it needs to."));
    g_tw[0] = 0;
    turn_send(&t, "go");
    CHECK(strstr(g_tw, "\"approvalPolicy\":\"on-request\"") && strstr(g_tw, "\"sandboxPolicy\":{\"type\":\"workspaceWrite\"}") && !strstr(g_tw, "never") && !strstr(g_tw, "dangerFullAccess"));   /* (the allowed switch before it still goes) */
    turn_free(&t);
    /* none: nothing said, all sent */
    g_tw[0] = g_te[0] = 0; g_as_n = 0;
    turn_init(&t, TK_CODEX, "/w", "never", NULL, NULL, sk);
    turn_set_options(&t, &o);
    turn_opened(&t);
    turn_line(&t, "{\"id\":1,\"result\":{}}");
    turn_line(&t, "{\"id\":2000000099,\"result\":{\"requirements\":null}}");
    turn_line(&t, "{\"id\":2,\"result\":{\"thread\":{\"id\":\"th_1\"},\"approvalPolicy\":\"never\",\"sandbox\":{\"type\":\"dangerFullAccess\"}}}");
    CHECK(g_as_n == 0);
    CHECK(turn_set_mode(&t, "read-only", "on-request", "read-only", "read-only") && turn_set_mode(&t, "never", "never", "danger-full-access", "never") && strstr(g_te, "switched 3 1 Codex works in never mode"));
    turn_free(&t);
}

int main(void)
{
    struct { const char *name; void (*fn)(void); } tests[] = {
        { "textutil", test_textutil }, { "placeholders", test_placeholders }, { "recipe_parse", test_recipes },
        { "loop_rules", test_loop_rules }, { "triage_parse", test_triage }, { "board_rules", test_board_rules },
        { "lexer", test_lexer }, { "insights_calc", test_insights }, { "sharpen_brief", test_sharpen_brief }, { "linear_spec", test_linear_spec }, { "away_digest", test_away_digest }, { "convo_search", test_convo_search }, { "share_page", test_share_page }, { "shortstat", test_shortstat }, { "agent_doctor", test_agent_doctor }, { "cross_review", test_cross_review }, { "project_context", test_project_context }, { "walk_prompt", test_walk_prompt }, { "sp_from_thread", test_sp_from_thread }, { "project_notes", test_project_notes }, { "automations_shared", test_automations_shared }, { "push_words", test_push_words }, { "done_command", test_done_command }, { "git_core", test_git_core }, { "platform", test_platform }, { "events", test_events }, { "turn_steps", test_turn_steps }, { "md_html", test_md_html }, { "push_req", test_push_req }, { "usage_line", test_usage_line }, { "update_check", test_update_check }, { "sha256", test_sha256 }, { "keyring", test_keyring }, { "plugin_manifest", test_plugin_manifest }, { "plugins_core", test_plugins_core }, { "share_core", test_share_core }, { "mirror_core", test_mirror_core }, { "handoff_core", test_handoff_core }, { "team_core", test_team_core }, { "sched_core", test_sched_core }, { "team_race", test_team_race }, { "goal_core", test_goal_core }, { "local_models", test_local_models }, { "trace", test_trace }, { "trace_export", test_trace_export }, { "trace_view", test_trace_view }, { "trace_local", test_trace_local }, { "plain_lang", test_plain_lang }, { "ste_check", test_ste_check }, { "plain_trial", test_plain_trial }, { "review_gate", test_review_gate }, { "review_findings", test_review_findings }, { "findings_shown", test_findings_shown }, { "findings_kept", test_findings_kept }, { "agent_health", test_agent_health }, { "agent_account", test_agent_account }, { "agent_signin", test_agent_signin }, { "agent_limits", test_agent_limits }, { "agent_say", test_agent_say }, { "setup_warnings", test_setup_warnings }, { "hooks_list", test_hooks_list }, { "steer", test_steer }, { "unsteer", test_unsteer }, { "fast", test_fast }, { "agent_git", test_agent_git }, { "win_sandbox", test_win_sandbox }, { "perm_rules", test_perm_rules }, { "running_now", test_running_now }, { "claude_models", test_claude_models }, { "rewind_remembered", test_rewind_remembered }, { "ext_import", test_ext_import }, { "skill_set", test_skill_set }, { "codex_review", test_codex_review }, { "turn_changes", test_turn_changes }, { "codex_goal", test_codex_goal }, { "codex_mcp_ask", test_codex_mcp_ask }, { "codex_plan_mode", test_codex_plan_mode }, { "codex_web_steps", test_codex_web_steps }, { "tool_detail", test_tool_detail }, { "settings_edit", test_settings_edit }, { "rewind_files", test_rewind_files }, { "agent_tasks", test_agent_tasks }, { "stop_task", test_stop_task }, { "send_background", test_send_background }, { "claude_status", test_claude_status }, { "claude_cd", test_claude_cd }, { "codex_subagents", test_codex_subagents }, { "codex_commands", test_codex_commands }, { "codex_reqs", test_codex_reqs }, { "codex_roots", test_codex_roots }, { "extra_repos", test_extra_repos }, { "saved_prompts", test_saved_prompts }, { "ci_checks", test_ci_checks }, { "unchecked", test_unchecked }, { "pull_reqs", test_pull_reqs }, { "thread_budget", test_thread_budget }, { "next_steps", test_next_steps }, { "usage_report", test_usage_report }, { "codex_side", test_codex_side }, { "mcp_fix", test_mcp_fix }, { "model_in_place", test_model_in_place }, { "mode_in_place", test_mode_in_place }, { "side_question", test_side_question }, { "task_output", test_task_output }, { "context_claude", test_context_claude }, { "plan_usage", test_plan_usage }, { "mcp_status", test_mcp_status }, { "codex_plan", test_codex_plan }, { "agent_commands", test_agent_commands }, { "mcp_ask", test_mcp_ask }, { "pack_core", test_pack_core }, { "sse_hub", test_sse_hub }, { "wcwidth", test_wcwidth }, { "tui_keys", test_keys }, { "tui_screen", test_screen }, { "fuzzy", test_fuzzy }, { "tui_contrast", test_contrast_theme }, { "tui_widgets", test_widgets }, { "tui_md_term", test_md_term }, { "tui_main_screen", test_main_screen }, { "tui_findings", test_tui_findings }, { "review_core", test_review_core }, { "tui_keymap", test_keymap }, { "done_checks", test_done_checks }, { "explain", test_explain }, { "rewind", test_rewind }, { "sandbox_policy", test_sandbox_policy }, { "context_report", test_context_report }, { "onboarding", test_onboarding }, { "focus", test_focus }, { "outline", test_outline }, { "intent", test_intent }, { "turn_engine", test_turn_engine }, { "agent_cmd", test_agent_cmd }, { "turn_summary", test_turn_summary }, { "loop_core", test_loop_core }, { "race_core", test_race_core }, { "board_core", test_board_core }, { "worktrees", test_worktrees }, { "automations", test_automations }, { "http", test_http }, { "claude_stream", test_claude_stream }, { "codex_rpc", test_codex_rpc }, { "acp_rpc", test_acp_rpc }, { "vt", test_vt }, { "pty", test_pty }, { "risk", test_risk }, { "spec", test_spec }, { "http_client", test_http_client }, { "memory", test_memory }, { "linear", test_linear },
    };
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
        int before = g_failed;
        tests[i].fn();
        printf("%-14s %s\n", tests[i].name, g_failed == before ? "ok" : "FAILED");
    }
    printf("\n%d checks, %d failed\n", g_run, g_failed);
    return g_failed ? 1 : 0;
}
