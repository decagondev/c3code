/* c3code: features/plan_usage_ui.c. How much of your plan is used (roadmap 58a), asked of Claude Code (get_usage) and
 * Codex (account/rateLimits/read) in a short conversation of their own, as signing in does (work/plan_usage): for
 * Spending (Ctrl+S) and the agent doctor, from their background threads. Nothing that costs tokens. */
#include "app/c3.h"
#include "work/plan_usage.h"
#include "core/version.h"

typedef struct { PlanAsk pa; PlProc *proc; PlSem *sem; volatile int done; int result; } PuRun;

static void pu_on_line(void *ctx, const char *line)   /* (the reader thread: the conversation goes on here) */
{
    PuRun *r = ctx;
    if (r->done) return;
    int x = pu_line(&r->pa, line);
    if (r->pa.out[0] && r->proc) pl_proc_write(r->proc, r->pa.out, strlen(r->pa.out));
    if (x != PU_NONE) { r->result = x; r->done = 1; pl_sem_post(r->sem); }
}
static void pu_on_done(void *ctx) { PuRun *r = ctx; if (!r->done) { r->done = 1; pl_sem_post(r->sem); } }

int plan_usage_sync(int p, char *out, size_t cap)   /* a background thread: 1 with the words, 0 (not installed, or no answer: out says) */
{
    out[0] = 0;
    if (p != PROV_CLAUDE && p != PROV_CODEX) return 0;
    wchar_t exe[MAX_PATH];
    if (!agent_exe_path(p, exe)) { snprintf(out, cap, "%s isn't installed.", p == PROV_CLAUDE ? "Claude Code" : "Codex"); return 0; }
    char cmd[MAX_PATH * 3 + 128], err[300];
    agent_cmdline8(exe, p == PROV_CLAUDE ? "-p --input-format stream-json --output-format stream-json --verbose" : "app-server", cmd, sizeof cmd);
    PuRun *r = calloc(1, sizeof *r);
    if (!r) return 0;
    r->sem = pl_sem_new();
    pu_start(&r->pa, p == PROV_CODEX, C3_VERSION, (long long)time(NULL));
    char first[600];
    snprintf(first, sizeof first, "%s", r->pa.out);
    r->proc = pl_proc_start(cmd, NULL, NULL, pu_on_line, pu_on_done, r, err, sizeof err);
    if (!r->proc) { snprintf(out, cap, "%s couldn't be started (%s).", p == PROV_CLAUDE ? "Claude Code" : "Codex", err); pl_sem_free(r->sem); free(r); return 0; }
    pl_proc_write(r->proc, first, strlen(first));
    pl_sem_wait_ms(r->sem, 25000);
    int ok = r->done && r->result == PU_DONE;
    if (r->done && r->result) snprintf(out, cap, "%s", r->pa.words);
    else snprintf(out, cap, "%s didn't say how much of your plan is used (no answer within 25 seconds).", p == PROV_CLAUDE ? "Claude Code" : "Codex");
    r->done = 1;
    PlProc *pr = r->proc;
    pl_proc_kill(pr);
    pl_proc_finish(pr, 3000);   /* (its reader has stopped: r is no longer touched) */
    pl_sem_free(r->sem);
    free(r);
    return ok;
}
