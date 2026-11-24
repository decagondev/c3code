/* c3code: features/explain_turn.c. Explaining the last turn's changes (work/explain): what git says changed, the files the
 * agent edited, what it said about them, the risks first; nothing invented. And, when you'd rather hear it from the agent,
 * asking it to walk you through its changes. */
#include "app/c3.h"
#include "work/explain.h"
#include "work/turn_steps.h"
#include "git/review_core.h"

typedef struct { int tid; char folder[MAX_PATH * 3]; char **edited; int nedited; char **texts; int ntexts; char *md; } ExplainJob;

static void push(char ***v, int *n, const char *s) { *v = realloc(*v, (size_t)(*n + 1) * sizeof **v); (*v)[(*n)++] = xstrdup(s); }

static void explain_deliver(void *arg)
{
    ExplainJob *j = arg;
    Thread *t = thread_by_id(j->tid);
    if (t && j->md) emit_c3(t, c3_event("explain", j->md));
    for (int i = 0; i < j->nedited; i++) free(j->edited[i]);
    for (int i = 0; i < j->ntexts; i++) free(j->texts[i]);
    free(j->edited); free(j->texts); free(j->md);
    free(j);
}

static void explain_worker(void *arg)   /* git, then the explanation */
{
    ExplainJob *j = arg;
    RvChange *c = NULL;
    int n = review_changes(j->folder, &c);
    if (n < 0) { j->md = xstrdup("This thread's folder isn't in a git repository, so c3code can't see what changed."); pl_post_main(explain_deliver, j); return; }
    if (n > 60) n = 60;   /* enough to explain; the review has them all */
    ExplainChange *ch = calloc((size_t)(n ? n : 1), sizeof *ch);
    char **diffs = calloc((size_t)(n ? n : 1), sizeof *diffs);
    for (int i = 0; i < n; i++) {
        diffs[i] = c[i].binary ? NULL : review_diff(j->folder, c[i].path);
        ch[i] = (ExplainChange){ c[i].path, c[i].add, c[i].del, c[i].untracked, c[i].x == 'D' || c[i].y == 'D', diffs[i] };
    }
    Explanation e;
    explain_build(ch, n, (const char *const *)j->edited, j->nedited, (const char *const *)j->texts, j->ntexts, &e);
    j->md = explain_markdown(&e);
    explain_free(&e);
    for (int i = 0; i < n; i++) free(diffs[i]);
    free(diffs); free(ch); free(c);
    pl_post_main(explain_deliver, j);
}

static void explain_last_turn(Thread *t)
{
    int n = 0, from, to;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    if (!turn_bounds(v, n, -1, &from, &to)) { free(v); free(storage); wcscpy(g_flash, L"No turn to explain yet"); g_flash_tick = GetTickCount(); return; }
    ExplainJob *j = calloc(1, sizeof *j);
    j->tid = t->id;
    wchar_t top[MAX_PATH];
    if (git_toplevel_w(WT(t->folder), top)) wset(j->folder, sizeof j->folder, top); else u8_set(j->folder, sizeof j->folder, t->folder);
    TurnStep *s;
    int k = turn_steps(v, from, to, &s);   /* what it edited */
    for (int i = 0; i < k; i++) if ((s[i].kind == STEP_EDIT || s[i].kind == STEP_WRITE) && s[i].path) push(&j->edited, &j->nedited, s[i].path);
    turn_steps_free(s, k);
    for (int i = from; i < to; i++) {   /* what it said: Claude's text blocks, or the others' text events */
        cJSON *e = cJSON_Parse(v[i]);
        const char *c3 = e ? jstr(e, "c3") : NULL, *type = e ? jstr(e, "type") : NULL;
        if (c3 && !strcmp(c3, "text") && jstr(e, "text")) push(&j->texts, &j->ntexts, jstr(e, "text"));
        else if (type && !strcmp(type, "assistant") && !jstr(e, "parent_tool_use_id")) {
            const cJSON *b;
            cJSON_ArrayForEach(b, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(e, "message"), "content")) {
                const char *bt = jstr(b, "type");
                if (bt && !strcmp(bt, "text") && jstr(b, "text")) push(&j->texts, &j->ntexts, jstr(b, "text"));
            }
        }
        cJSON_Delete(e);
    }
    free(v);
    free(storage);
    pl_thread_start(explain_worker, j);
}

static void walk_me_through(Thread *t)
{
    const char *m = "Walk me through the changes you made in your last turn, file by file and hunk by hunk: what each change does and "
                    "why. Point out anything you're unsure about, anything you couldn't test, and anything I should check by hand.";
    if (t->session.busy) composer_set(m); else send_text(t, m, NULL, NULL);
}

/* ---- its commands ---- */

static BOOL cmd_explain_when(Thread *t) { return t && t->has_messages; }
static void cmd_explain_run(Thread *t) { explain_last_turn(t); }
CMD(k_cmd_explain, 65, L"Explain the last turn's changes", L"what changed, what the agent edited and said about it, risks first", NULL, NULL, NULL, cmd_explain_when, cmd_explain_run)
static void cmd_walk_run(Thread *t) { walk_me_through(t); }
CMD(k_cmd_walk, 66, L"Ask the agent to walk me through its changes", L"its own account, hunk by hunk, and what to check", NULL, NULL, NULL, cmd_explain_when, cmd_walk_run)
