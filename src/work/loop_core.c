/* c3code work: a loop's core (see loop_core.h). Every message as the desktop always said it (work/loops.c). */
#include "work/loop_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const k_loop_core_stage[5] = { "Understand", "Plan", "Plan review", "Execute", "Reflect" };

static void say(LoopStep *st, int err, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
#include <stdarg.h>
static void say(LoopStep *st, int err, const char *fmt, ...)
{
    if (st->nsay >= 3) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(st->say[st->nsay], sizeof st->say[0], fmt, ap);
    va_end(ap);
    st->say_error[st->nsay++] = err;
}
static void finish(LoopStep *st, LoopCore *L, int state, const char *why)
{
    st->action = LA_FINISH;
    st->state = state;
    snprintf(st->why, sizeof st->why, "%s", why);
    L->state = state;
}

void loop_core_after_check(LoopCore *L, int code, const char *out, const char *hash, int marked, int stage_marked,
                           double cost, int minutes, LoopStep *st)
{
    memset(st, 0, sizeof *st);
    free(L->last_check);
    L->last_check = NULL;
    L->last_check_code = code;
    if (out) {   /* keep the end: that's where failures are */
        const char *tail = out;
        int lines = 0;
        for (const char *q = out + strlen(out); q > out; q--) if (q[-1] == '\n' && ++lines >= 60) { tail = q; break; }
        size_t n = strlen(tail);
        L->last_check = malloc(n + 1);
        memcpy(L->last_check, tail, n + 1);
        say(st, code != 0, "Check `%s`: %s (exit code %d)", L->check, code == 0 ? "passed" : "failed", code);
    }
    int changed = !hash || !hash[0] || strcmp(hash, L->state_hash) != 0;
    if (hash && hash[0]) snprintf(L->state_hash, sizeof L->state_hash, "%s", hash);
    L->stall = changed ? 0 : L->stall + 1;
    if (!changed) say(st, 0, "No file changes in this iteration (%d in a row).", L->stall);   /* so "stuck" never comes out of nowhere */
    if (L->kind == LCK_QA && L->precheck) {   /* before any turn: maybe it's green already */
        L->precheck = 0;
        if (code == 0) { finish(st, L, LCS_DONE, "the tests already pass: nothing to fix"); return; }
        L->state = LCS_RUNNING;
        st->action = LA_NEXT;
        return;
    }
    if (L->kind == LCK_QA && L->check[0]) {
        if (L->reverify > 0) {   /* confirming a pass that changed nothing */
            if (code != 0) { finish(st, L, LCS_STUCK, "flaky: the tests passed once without any change, then failed again"); return; }
            if (--L->reverify == 0) { finish(st, L, LCS_DONE, "the tests pass (confirmed by re-running them)"); return; }
            L->state = LCS_CHECKING;
            st->action = LA_RECHECK;
            return;
        }
        if (code == 0) {
            if (!changed) {   /* green without touching anything: suspicious, check twice more */
                say(st, 0, "The tests passed but nothing changed: re-running them to rule out a flaky test.");
                L->reverify = 2;
                L->state = LCS_CHECKING;
                st->action = LA_RECHECK;
                return;
            }
            finish(st, L, LCS_DONE, "the tests pass");
            return;
        }
    }
    if (L->kind == LCK_TRIAGE) {   /* this batch's results; the next batch, or the results */
        st->collect = 1;
        L->state = LCS_RUNNING;
        if (L->iter * 10 >= L->ntickets) { finish(st, L, LCS_DONE, "every ticket is triaged"); st->show_results = 1; return; }
        st->action = LA_NEXT;
        return;
    }
    if (L->kind == LCK_UPER) {
        int stage_done = stage_marked || marked;
        L->state = LCS_RUNNING;
        if (L->stage == 4 && marked) { finish(st, L, LCS_DONE, "Reflect found the goal complete"); return; }
        if (L->max_iter && L->iter >= L->max_iter) { finish(st, L, LCS_LIMIT, "reached the iteration limit"); return; }
        if (L->stage == 3 && L->stall_limit && L->stall >= L->stall_limit) { finish(st, L, LCS_STUCK, "several Execute iterations in a row changed nothing"); return; }
        if (stage_done && (L->stage != 3 || !L->check[0] || code == 0)) {
            if (L->stage == 1) {   /* the plan is ready: your turn to look at it */
                L->stage = 2;
                finish(st, L, LCS_PAUSED, "the plan is ready: review PLAN.md (edit it if you like), then approve it to execute");
                st->plan_ready = 1;
                return;
            }
            if (L->stage == 4) {
                if (++L->reflect_rounds > 3) { finish(st, L, LCS_LIMIT, "Reflect sent work back three times; over to you"); return; }
                L->stage = 3;
            } else L->stage = L->stage == 0 ? 1 : 4;
            say(st, 0, "Stage: %s", k_loop_core_stage[L->stage]);
        }
        st->action = LA_NEXT;
        return;
    }
    L->state = LCS_RUNNING;
    LoopFacts lf = { marked, L->check[0] != 0, code, L->iter, L->max_iter, L->stall, L->stall_limit, minutes, L->max_minutes, cost, L->max_cost };
    LoopDecision ld = loop_decide(&lf);   /* work/loop_rules */
    if (ld != LD_NEXT) { finish(st, L, ld == LD_DONE ? LCS_DONE : ld == LD_STUCK ? LCS_STUCK : LCS_LIMIT, loop_decision_reason(ld, lf.has_check)); return; }
    st->action = LA_NEXT;
    st->stop_session = L->fresh;   /* fresh context: the next one in a new session */
}

typedef struct { char *b; size_t len, cap; } Buf;
static void add(Buf *b, const char *s)
{
    size_t k = strlen(s);
    if (b->len + k + 1 > b->cap) { b->cap = (b->len + k + 1) * 2; b->b = realloc(b->b, b->cap); }
    memcpy(b->b + b->len, s, k + 1);
    b->len += k;
}

char *loop_core_prompt(const LoopCore *L, const char *base, const char *const *tickets)
{
    const char *goal = base ? base : "";
    if (L->kind == LCK_GOAL) { size_t n = strlen(goal); char *g = malloc(n + 1); memcpy(g, goal, n + 1); return g; }   /* (work/goal_core wrote it) */
    size_t cap = strlen(goal) + (L->last_check ? strlen(L->last_check) : 0) + 2400;
    char *p = malloc(cap);
    int n = 0;
    if (L->kind == LCK_TRIAGE) {   /* ten tickets a turn, a JSON line back for each */
        free(p);
        Buf b = { 0 };
        add(&b, "Triage these tickets against this codebase. Read the code where it helps; don't change any files.\n\n"
                "For each ticket, output one JSON object per line, all inside a ```jsonl block, like:\n"
                "{\"id\":\"12\",\"title\":\"...\",\"type\":\"bug|feature|question|chore\",\"priority\":\"P0|P1|P2|P3\",\"area\":\"...\","
                "\"effort\":\"S|M|L\",\"duplicate_of\":null,\"next\":\"one sentence: the next action\"}\n"
                "P0 = broken for users now, P3 = nice to have. Use the ticket's id as given.\n\nThe tickets:\n");
        int from = (L->iter - 1) * 10, to = from + 10 < L->ntickets ? from + 10 : L->ntickets;
        for (int i = from; i < to && tickets; i++) { add(&b, "\n---\n"); add(&b, tickets[i]); add(&b, "\n"); }
        return b.b;
    }
    if (L->kind == LCK_UPER) {   /* a prompt per stage */
        switch (L->stage) {
        case 0:
            snprintf(p, cap, "Stage 1 of 4: Understand.\n\nThe goal:\n%s\n\nDon't change any code yet. Study the relevant code and write "
                     "UNDERSTANDING.md: how things work today, the constraints and risks, and a clear list of open questions (if any). "
                     "When it's written, end your reply with a line containing only STAGE_DONE.", goal);
            break;
        case 1:
            snprintf(p, cap, "Stage 2 of 4: Plan.\n\nThe goal:\n%s\n\nUsing UNDERSTANDING.md, write PLAN.md: a checklist of small, verifiable "
                     "steps (\"- [ ] ...\"), each saying how you'll check it. Don't change code yet. When it's written, end your reply with a "
                     "line containing only STAGE_DONE.", goal);
            break;
        case 3:
            n = snprintf(p, cap, "Stage 3 of 4: Execute (iteration %d).\n\nDo the next unchecked step in PLAN.md completely, verify it, tick it off in "
                         "PLAN.md, and commit. One step per iteration. When every step in PLAN.md is ticked, end your reply with a line "
                         "containing only STAGE_DONE.", L->iter);
            if (L->check[0] && L->last_check && L->last_check_code > 0)
                snprintf(p + n, cap - (size_t)n, "\n\nThe check `%s` failed after the last step (exit code %d). Its output ends with:\n```\n%s\n```\n"
                         "Fix that first.", L->check, L->last_check_code, L->last_check);
            break;
        default:
            snprintf(p, cap, "Stage 4 of 4: Reflect.\n\nThe goal:\n%s\n\nCompare what was done (the changes and commits since the plan) with the "
                     "goal and PLAN.md. List anything missing, wrong or risky, and what looks right. If everything is complete, end your "
                     "reply with a line containing only LOOP_DONE. Otherwise add the missing work to PLAN.md as new unchecked steps and end "
                     "with a line containing only STAGE_DONE.", goal);
            break;
        }
        return p;
    }
    n = L->max_iter ? snprintf(p, cap, "%s\n\n---\nLoop iteration %d of at most %d.", goal, L->iter, L->max_iter)
                    : snprintf(p, cap, "%s\n\n---\nLoop iteration %d.", goal, L->iter);
    if (L->check[0] && L->last_check && L->last_check_code != 0 && L->last_check_code != -1)
        n += snprintf(p + n, cap - (size_t)n, "\nThe check `%s` failed after the last iteration (exit code %d). Its output ends with:\n```\n%s\n```\nFix that first.",
                      L->check, L->last_check_code, L->last_check);
    else if (L->check[0] && L->last_check_code == 0)
        n += snprintf(p + n, cap - (size_t)n, "\nThe check `%s` passed after the last iteration.", L->check);
    if (L->kind == LCK_QA && L->check[0])   /* QA: done is "the check passes", not a marker */
        snprintf(p + n, cap - (size_t)n, "\nThe loop ends when `%s` passes. Fix the cause in the code; don't weaken or skip tests (if a test itself "
                 "is wrong, fix it and say why).", L->check);
    else
        snprintf(p + n, cap - (size_t)n, "\nWhen the whole task is complete%s, end your reply with a line containing only %s.",
                 L->check[0] ? " and the check passes" : "", L->marker);
    return p;
}

void loop_core_free(LoopCore *L) { free(L->last_check); L->last_check = NULL; }
