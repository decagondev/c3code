/* c3code work: agent teams across agents (see team_core.h). */
#include "work/team_core.h"
#include "git/git_core.h"
#include "work/race_core.h"
#include "platform/platform.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct { char *b; size_t len, cap; } Sb;
static void sb_add(Sb *s, const char *t, size_t n)
{
    if (s->len + n + 1 > s->cap) { s->cap = (s->len + n + 1) * 2; s->b = realloc(s->b, s->cap); }
    memcpy(s->b + s->len, t, n);
    s->len += n;
    s->b[s->len] = 0;
}
static void sb_s(Sb *s, const char *t) { sb_add(s, t, strlen(t)); }
static void sb_f(Sb *s, const char *fmt, const char *a, const char *b)   /* one or two strings into a line */
{
    char line[4400];
    snprintf(line, sizeof line, fmt, a, b ? b : "");
    sb_s(s, line);
}

static void scopy(char *dst, size_t cap, const char *src)   /* (between a struct's own fields, where snprintf would warn) */
{
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memmove(dst, src, n);
    dst[n] = 0;
}

void team_clear(Team *T) { int par = T->parallel; memset(T, 0, sizeof *T); T->parallel = par > 0 ? par : 2; }

const char *team_state_word(int s) { return sched_word(s); }
#define SET(T) SCHED_SET((T)->t, (T)->n)

char *team_plan_prompt(const char *goal, const char *const *agents, int nagents)
{
    Sb s = { 0 };
    sb_s(&s, "Plan this goal as an agent team: split it into tasks that agents can each do on their own, in their own copy of the "
             "project. Read only: don't change any files.\n\nThe goal:\n");
    sb_s(&s, goal ? goal : "");
    sb_s(&s, "\n\nThe agents there are:");
    for (int i = 0; i < nagents; i++) { sb_s(&s, i ? ", " : " "); sb_s(&s, agents[i]); }
    sb_s(&s, ". Give each task the agent best at it.\n\n"
             "Reply with the plan only, in exactly this format, one block per task:\n\n"
             "## <name>: <title>\n"
             "agent: <one of the agents (two or more, comma-separated: each tries it, a judge picks the best)>\n"
             "after: <the names of the tasks it needs done first, comma-separated, or ->\n"
             "<what to do: a few lines, enough for an agent that sees only this task>\n\n"
             "Names are one or two lowercase words with dashes (refactor, api-tests). Two to six tasks is usual, sixteen at most. "
             "Tasks that don't need each other run at the same time, so only say \"after\" where a task needs the other's work. "
             "Each task's work is merged before the tasks after it start. Give a task to two agents only where it's hard and "
             "worth trying two ways.\n");
    return s.b;
}

static void trim(char *s)
{
    size_t L = strlen(s);
    while (L && isspace((unsigned char)s[L - 1])) s[--L] = 0;
    size_t k = 0;
    while (s[k] && isspace((unsigned char)s[k])) k++;
    if (k) memmove(s, s + k, L - k + 1);
}

static void keyify(const char *in, char *out, size_t cap)   /* "API tests" -> "api-tests" */
{
    size_t k = 0;
    int dash = 0;
    for (const char *p = in; *p && k + 1 < cap; p++) {
        if (isalnum((unsigned char)*p)) { if (dash && k) out[k++] = '-'; out[k++] = (char)tolower((unsigned char)*p); dash = 0; }
        else dash = 1;
    }
    out[k] = 0;
}

int team_plan_parse(Team *T, const char *text, const char *const *agents, int nagents, char *err, size_t cap)
{
    Team *P = calloc(1, sizeof *P);
    const char *p = text ? text : "";
    TeamTask *cur = NULL;
    int in_prompt = 0, too_many = 0;
    Sb pr = { 0 };
    for (; *p;) {
        const char *e = strchr(p, '\n');
        if (!e) e = p + strlen(p);
        char line[4100];
        snprintf(line, sizeof line, "%.*s", (int)(e - p), p);
        p = *e ? e + 1 : e;
        size_t L = strlen(line);
        if (L && line[L - 1] == '\r') line[--L] = 0;
        if (!strncmp(line, "```", 3)) continue;
        if (!strncmp(line, "## ", 3)) {   /* a new task: "## name: title" */
            if (cur) { snprintf(cur->prompt, sizeof cur->prompt, "%s", pr.b ? pr.b : ""); trim(cur->prompt); pr.len = 0; if (pr.b) pr.b[0] = 0; }
            if (P->n >= TEAM_TASKS) { too_many = 1; cur = NULL; continue; }
            cur = &P->t[P->n++];
            in_prompt = 0;
            char *h = line + 3, *colon = strchr(h, ':');
            if (colon) { *colon = 0; snprintf(cur->title, sizeof cur->title, "%s", colon + 1); }
            else snprintf(cur->title, sizeof cur->title, "%.159s", h);
            trim(cur->title);
            char kb[64];
            snprintf(kb, sizeof kb, "%.63s", h);
            trim(kb);
            keyify(kb, cur->key, sizeof cur->key);
            if (!cur->key[0]) snprintf(cur->key, sizeof cur->key, "task-%d", P->n);
            continue;
        }
        if (!cur) continue;   /* before the first task: the planner's words */
        if (!in_prompt && !strncasecmp(line, "agent:", 6)) {
            char a[64];
            snprintf(a, sizeof a, "%.63s", line + 6);
            trim(a);
            for (char *q = a; *q; q++) *q = (char)tolower((unsigned char)*q);
            cur->nagents = 0;   /* "claude, codex": a race step */
            for (char *q = a; *q && cur->nagents < TEAM_RACERS;) {
                char *c = strchr(q, ',');
                if (c) *c = 0;
                char one[32];
                snprintf(one, sizeof one, "%.31s", q);
                trim(one);
                if (one[0]) snprintf(cur->agents[cur->nagents++], 16, "%.15s", one);
                if (!c) break;
                q = c + 1;
            }
            scopy(cur->agent, sizeof cur->agent, cur->nagents ? cur->agents[0] : "");
            continue;
        }
        if (!in_prompt && !strncasecmp(line, "after:", 6)) {
            for (char *q = line + 6; *q;) {
                char *c = strchr(q, ',');
                if (c) *c = 0;
                char k[64], kk[24];
                snprintf(k, sizeof k, "%.63s", q);
                trim(k);
                keyify(k, kk, sizeof kk);
                if (kk[0] && strcmp(k, "-") && strcasecmp(k, "none") && cur->nafter < TEAM_AFTER) snprintf(cur->after[cur->nafter++], 24, "%s", kk);
                if (!c) break;
                q = c + 1;
            }
            continue;
        }
        if (!in_prompt && !L) continue;
        in_prompt = 1;
        sb_add(&pr, line, L);
        sb_add(&pr, "\n", 1);
    }
    if (cur) { snprintf(cur->prompt, sizeof cur->prompt, "%s", pr.b ? pr.b : ""); trim(cur->prompt); }
    free(pr.b);
    int ok = 0;
    if (!P->n) snprintf(err, cap, "The plan has no tasks: each starts with a line \"## name: title\".");
    else if (too_many) snprintf(err, cap, "The plan has more than %d tasks: fewer, bigger ones work better.", TEAM_TASKS);
    else {
        ok = 1;
        for (int i = 0; i < P->n && ok; i++) {
            TeamTask *t = &P->t[i];
            if (!t->title[0]) scopy(t->title, sizeof t->title, t->key);
            if (!t->prompt[0]) scopy(t->prompt, sizeof t->prompt, t->title);
            if (!t->nagents && nagents) { snprintf(t->agents[0], 16, "%s", agents[0]); t->nagents = 1; }
            for (int r = 0; r < t->nagents && ok; r++) {
                int known = 0;
                for (int k = 0; k < nagents; k++) if (!strcasecmp(agents[k], t->agents[r])) { known = 1; snprintf(t->agents[r], 16, "%s", agents[k]); }
                for (int q = 0; q < r && known; q++) if (!strcmp(t->agents[q], t->agents[r])) { snprintf(err, cap, "Task \"%s\" names %s twice: a race step needs different agents.", t->key, t->agents[r]); ok = 0; }
                if (!known) {
                    char list[200] = "";
                    for (int k = 0; k < nagents; k++) { strncat(list, k ? ", " : "", sizeof list - strlen(list) - 1); strncat(list, agents[k], sizeof list - strlen(list) - 1); }
                    snprintf(err, cap, "Task \"%s\" is for \"%s\", which isn't one of the agents here (%s).", t->key, t->agents[r], list);
                    ok = 0;
                }
            }
            scopy(t->agent, sizeof t->agent, t->nagents ? t->agents[0] : "");
            t->winner = -1;
        }
        if (ok) ok = sched_check(SCHED_SET(P->t, P->n), err, cap);   /* names, what they wait for, loops: the scheduler's rules */
    }
    if (ok) {   /* the plan replaces the old one; the team's settings stay */
        memcpy(T->t, P->t, sizeof P->t);
        T->n = P->n;
    }
    free(P);
    return ok;
}

char *team_plan_text(const Team *T)
{
    Sb s = { 0 };
    for (int i = 0; i < T->n; i++) {
        const TeamTask *t = &T->t[i];
        if (i) sb_s(&s, "\n");
        sb_f(&s, "## %s: %s\n", t->key, t->title);
        sb_s(&s, "agent: ");
        for (int k = 0; k < (t->nagents ? t->nagents : 1); k++) { if (k) sb_s(&s, ", "); sb_s(&s, t->nagents ? t->agents[k] : t->agent); }
        sb_s(&s, "\n");
        sb_s(&s, "after: ");
        for (int k = 0; k < t->nafter; k++) { if (k) sb_s(&s, ", "); sb_s(&s, t->after[k]); }
        sb_s(&s, t->nafter ? "\n" : "-\n");
        sb_s(&s, t->prompt);
        sb_s(&s, "\n");
    }
    if (!s.b) sb_s(&s, "");
    return s.b;
}

int team_start(Team *T, const char *folder, const char *goal, int parallel, char sep, unsigned long salt, char *err, size_t cap)
{
    if (!T->n) { snprintf(err, cap, "The team has no plan yet."); return 0; }
    char top[1024];
    if (!git_toplevel(folder, top, sizeof top)) { snprintf(err, cap, "An agent team needs a git repository: each task gets its own worktree."); return 0; }
    char name[80];
    keyify(goal && *goal ? goal : "team", name, 40);
    char tn[100];
    snprintf(tn, sizeof tn, "team-%s", name);
    if (!git_worktree_add(top, tn, sep, salt, T->path, sizeof T->path, T->branch, sizeof T->branch, T->base, sizeof T->base, err, cap)) return 0;
    snprintf(T->folder, sizeof T->folder, "%s", top);
    snprintf(T->goal, sizeof T->goal, "%s", goal ? goal : "");
    T->parallel = parallel > 0 ? parallel : 2;
    T->active = 1;
    T->held = 0;
    T->finished = 0;
    T->note[0] = 0;
    for (int i = 0; i < T->n; i++) {
        TeamTask *t = &T->t[i];
        t->state = TK_WAITING;
        t->uid[0] = t->path[0] = t->branch[0] = t->note[0] = 0;
        t->winner = -1;
        t->judge_asked = 0;
        memset(t->a, 0, sizeof t->a);
    }
    return 1;
}

int team_running(const Team *T) { return sched_running(SET(T)); }
int team_next(const Team *T) { return T->active ? sched_next(SET(T), T->parallel, T->held) : -1; }

char *team_task_begin(Team *T, int i, char sep, unsigned long salt, char *err, size_t cap)
{
    TeamTask *t = &T->t[i];
    char base[96];
    const char *tb = T->branch[0] ? T->branch + (strncmp(T->branch, "c3/", 3) ? 0 : 3) : "team";
    if (t->nagents > 1) {   /* a race step: a worktree for each agent */
        for (int k = 0; k < t->nagents; k++) {
            TeamAttempt *at = &t->a[k];
            scopy(at->agent, sizeof at->agent, t->agents[k]);
            at->state = TK_WAITING;
            if (at->path[0] && pl_exists(at->path)) continue;
            char nm[100];
            snprintf(nm, sizeof nm, "%.40s-%.23s-%.15s", tb, t->key, at->agent);
            if (!git_worktree_add_from(T->folder, T->branch, nm, sep, salt + (unsigned long)k, at->path, sizeof at->path, at->branch, sizeof at->branch, base, sizeof base, err, cap)) {
                team_task_failed(T, i, err);
                return NULL;
            }
        }
    } else if (!t->path[0] || !pl_exists(t->path)) {   /* (stopped and resumed: its worktree is there already) */
        char nm[80];
        snprintf(nm, sizeof nm, "%.50s-%.23s", tb, t->key);
        if (!git_worktree_add_from(T->folder, T->branch, nm, sep, salt, t->path, sizeof t->path, t->branch, sizeof t->branch, base, sizeof base, err, cap)) {
            team_task_failed(T, i, err);
            return NULL;
        }
    }
    Sb s = { 0 };
    sb_f(&s, "You're one of an agent team working toward this goal: %s\n\n", T->goal, NULL);
    sb_f(&s, "Your task (\"%s\"): %s\n\n", t->key, t->title);
    sb_s(&s, t->prompt);
    sb_s(&s, "\n");
    int before = 0;
    for (int k = 0; k < T->n; k++) {
        if (T->t[k].state != TK_DONE) continue;
        sb_f(&s, before ? ", \"%s\" (%s)" : "\nThe work of the tasks before yours is already in this folder: \"%s\" (%s)", T->t[k].key, T->t[k].title);
        before = 1;
    }
    if (before) sb_s(&s, ".\n");
    sb_s(&s, "\nOther agents do the other tasks: do only yours. Don't commit or switch branches: c3code commits your work and merges "
             "it for the tasks after yours when you're done.\n");
    return s.b;
}

void team_task_started(Team *T, int i, const char *uid) { sched_started(SET(T), i, uid); }
void team_task_failed(Team *T, int i, const char *why) { sched_fail(SET(T), i, TK_FAILED, why); }

int team_attempts(const Team *T, int i) { return T->t[i].nagents > 1 ? T->t[i].nagents : 1; }
const char *team_attempt_path(const Team *T, int i, int k) { return T->t[i].nagents > 1 ? T->t[i].a[k].path : T->t[i].path; }
const char *team_attempt_agent(const Team *T, int i, int k) { return T->t[i].nagents > 1 ? T->t[i].a[k].agent : T->t[i].agent; }
void team_attempt_started(Team *T, int i, int k, const char *uid)
{
    TeamTask *t = &T->t[i];
    if (t->nagents <= 1) { team_task_started(T, i, uid); return; }
    snprintf(t->a[k].uid, sizeof t->a[k].uid, "%s", uid ? uid : "");
    t->a[k].state = TK_RUNNING;
    if (!k) sched_started(SET(T), i, uid);   /* the task runs (its uid: the first attempt's) */
}

int team_land(Team *T, int i)
{
    TeamTask *t = &T->t[i];
    int code;
    free(git_run(t->path, NULL, &code, "add -A"));
    if (git_is_dirty(t->path)) {   /* its work, committed on its branch */
        char msg[1200], mp[1100];
        snprintf(msg, sizeof msg, "%s\n\nAgent team task \"%s\" (%s), toward: %.600s\n", t->title, t->key, t->agent, T->goal);
        snprintf(mp, sizeof mp, "%s%c.c3-team-msg", T->path, pl_sep());
        pl_write_file(mp, msg, strlen(msg));
        char *o = git_run(t->path, NULL, &code, "-c user.name=c3code -c user.email=c3code@localhost commit -q -F \"%s\"", mp);
        pl_delete_file(mp);
        if (code != 0) { char nb[300]; snprintf(nb, sizeof nb, "couldn't commit its work: %.200s", o ? o : ""); free(o); sched_fail(SET(T), i, TK_FAILED, nb); return 0; }
        free(o);
    }
    char *o = git_run(T->path, NULL, &code, "-c user.name=c3code -c user.email=c3code@localhost merge --no-ff --no-edit %s", t->branch);
    if (code != 0) {
        int conflict = o && strstr(o, "CONFLICT") != NULL;
        char nb[300];
        snprintf(nb, sizeof nb, "%s: %.200s", conflict ? "its work conflicts with the tasks' before it" : "couldn't merge it", o ? o : "");
        free(o);
        free(git_run(T->path, NULL, &code, "merge --abort"));
        sched_fail(SET(T), i, conflict ? TK_CONFLICT : TK_FAILED, nb);
        return 0;
    }
    free(o);
    t->state = TK_DONE;
    if (t->nagents <= 1) snprintf(t->note, sizeof t->note, "landed on %s", T->branch);
    return 1;
}

static void attempt_drop(Team *T, TeamAttempt *at)   /* an attempt that didn't win: its worktree and branch go */
{
    if (!at->path[0]) return;
    git_worktree_remove(T->folder, at->path, at->branch, 1);
    pl_remove_dir(at->path);
    at->path[0] = 0;
}

static int race_pick(Team *T, int i, int w, const char *why)   /* the winner lands; the others go */
{
    TeamTask *t = &T->t[i];
    t->winner = w;
    scopy(t->path, sizeof t->path, t->a[w].path);
    scopy(t->branch, sizeof t->branch, t->a[w].branch);
    t->a[w].path[0] = 0;   /* (it's the task's now: it goes when the team ends) */
    for (int k = 0; k < t->nagents; k++) if (k != w) attempt_drop(T, &t->a[k]);
    char nb[300];
    snprintf(nb, sizeof nb, "%s won%s%.240s", t->a[w].agent, why && *why ? ": " : "", why ? why : "");
    for (char *q = nb; *q; q++) if (*q == '\n' || *q == '\r') *q = ' ';
    t->state = TK_LANDING;
    int ok = team_land(T, i);
    if (ok) memcpy(t->note, nb, strlen(nb) + 1);
    return ok;
}

int team_judging(const Team *T)
{
    for (int i = 0; i < T->n; i++) if (T->t[i].state == TK_JUDGING && !T->t[i].judge_asked) return i;
    return -1;
}

char *team_judge_prompt(Team *T, int i)
{
    TeamTask *t = &T->t[i];
    RaceAttempt ra[TEAM_RACERS];
    char *diffs[TEAM_RACERS] = { 0 };
    for (int k = 0; k < t->nagents; k++) {
        int code;
        ra[k].agent = t->a[k].agent;
        ra[k].untracked = "";
        ra[k].discarded = t->a[k].state != TK_DONE;
        if (!ra[k].discarded) { free(git_run(t->a[k].path, NULL, &code, "add -A")); diffs[k] = git_run(t->a[k].path, NULL, &code, "diff --cached --no-color %s", T->branch); }
        ra[k].diff = diffs[k] ? diffs[k] : "";
    }
    char task[4400];
    snprintf(task, sizeof task, "%.150s\n\n%.4000s", t->title, t->prompt);
    char *pr = race_judge_prompt(task, ra, t->nagents);
    for (int k = 0; k < t->nagents; k++) free(diffs[k]);
    return pr;
}

int team_judged(Team *T, int i, const char *reply)
{
    TeamTask *t = &T->t[i];
    t->judge_asked = 0;
    const char *why = "";
    int w = race_parse_winner(reply, t->nagents, &why);
    if (w < 0 || t->a[w].state != TK_DONE) {   /* no clear pick: the first that finished well */
        w = -1;
        for (int k = 0; k < t->nagents && w < 0; k++) if (t->a[k].state == TK_DONE) w = k;
        why = "the judge didn't pick one, so the first that finished well lands";
        if (w < 0) { team_task_failed(T, i, "none of its attempts finished well"); return 0; }
    }
    return race_pick(T, i, w, why);
}

int team_reap(Team *T, int (*status)(void *ctx, const char *uid), void *ctx)
{
    int changed = 0;
    for (int i = 0; i < T->n; i++) {
        TeamTask *t = &T->t[i];
        if (t->state != TK_RUNNING) continue;
        if (t->nagents > 1) {   /* a race step: each attempt, then the pick */
            int left = 0, ok = 0, last = -1;
            for (int k = 0; k < t->nagents; k++) {
                TeamAttempt *at = &t->a[k];
                if (at->state == TK_RUNNING) {
                    int st = status(ctx, at->uid);
                    if (st == 1) at->state = TK_DONE;
                    else if (st >= 2) at->state = TK_FAILED;
                    if (st) changed++;
                }
                if (at->state == TK_RUNNING || at->state == TK_WAITING) left++;
                if (at->state == TK_DONE) { ok++; last = k; }
            }
            if (left) continue;
            if (!ok) { for (int k = 0; k < t->nagents; k++) attempt_drop(T, &t->a[k]); team_task_failed(T, i, "none of its attempts finished well"); }
            else if (ok == 1) race_pick(T, i, last, "the only one that finished well");
            else { t->state = TK_JUDGING; snprintf(t->note, sizeof t->note, "%d attempts finished: the judge is comparing them", ok); }
            changed++;
            continue;
        }
        int st = status(ctx, t->uid);
        if (st == 0) continue;
        changed++;
        if (st == 1) { t->state = TK_LANDING; team_land(T, i); }
        else team_task_failed(T, i, st == 2 ? "its turn failed" : "its thread is gone");
    }
    return changed;
}

void team_stop(Team *T) { T->held = 1; sched_stop(SET(T)); }
void team_resume(Team *T) { T->held = 0; sched_resume(SET(T)); }
int team_settled(const Team *T) { return sched_settled(SET(T), T->held); }

int team_finish(Team *T)
{
    int done = 0, waiting = 0;
    for (int i = 0; i < T->n; i++) { done += T->t[i].state == TK_DONE; waiting += T->t[i].state == TK_WAITING || T->t[i].state == TK_STOPPED; }
    char msg[500] = "";
    int merged = 0, conflict = 0;
    if (!done) snprintf(T->note, sizeof T->note, "Nothing landed, so nothing was merged.");
    else if (git_is_dirty(T->folder)) snprintf(T->note, sizeof T->note, "The project has uncommitted changes, so the team's work wasn't merged: it's on %s. Commit or stash yours, then merge it.", T->branch);
    else if (!(merged = git_worktree_merge(T->folder, T->branch, msg, sizeof msg, &conflict)))
        snprintf(T->note, sizeof T->note, "%.400s The team's work is on %s.", msg, T->branch);
    else snprintf(T->note, sizeof T->note, "%.400s %d of %d tasks landed.", msg, done, T->n);
    for (int i = 0; i < T->n; i++) {   /* the tasks' worktrees go; the branch of one that didn't land stays, with its work */
        if (T->t[i].path[0]) { git_worktree_remove(T->folder, T->t[i].path, T->t[i].branch, T->t[i].state == TK_DONE); pl_remove_dir(T->t[i].path); T->t[i].path[0] = 0; }
        for (int k = 0; k < T->t[i].nagents; k++)   /* a race step's attempts that weren't picked (stopped before the judge): kept too */
            if (T->t[i].a[k].path[0]) { git_worktree_remove(T->folder, T->t[i].a[k].path, T->t[i].a[k].branch, 0); pl_remove_dir(T->t[i].a[k].path); T->t[i].a[k].path[0] = 0; }
    }
    git_worktree_remove(T->folder, T->path, T->branch, merged || !done);   /* kept when its work is only there */
    pl_remove_dir(T->path);   /* (git leaves the folder when something had it open) */
    (void)waiting;
    T->finished = merged ? 1 : -1;
    T->active = 0;
    return merged;
}

void team_counts(const Team *T, int *waiting, int *running, int *done, int *failed) { sched_counts(SET(T), waiting, running, done, failed); }

static const char *mark(int s)
{
    switch (s) {
    case TK_RUNNING: case TK_LANDING: case TK_JUDGING: return "\xE2\x97\x8F";   /* a filled dot */
    case TK_DONE: return "\xE2\x9C\x93";
    case TK_FAILED: case TK_CONFLICT: return "\xE2\x9C\x97";
    case TK_BLOCKED: case TK_STOPPED: return "-";
    default: return "\xE2\x97\x8B";   /* an empty dot */
    }
}

char *team_graph(const Team *T, int marks)
{
    Sb s = { 0 };
    for (int i = 0; i < T->n; i++) {
        const TeamTask *t = &T->t[i];
        char line[1200], after[220] = "";
        for (int k = 0; k < t->nafter; k++) {
            size_t L = strlen(after);
            snprintf(after + L, sizeof after - L, "%s%s", k ? ", " : " (after ", t->after[k]);
        }
        if (t->nafter) strncat(after, ")", sizeof after - strlen(after) - 1);
        char ags[80] = "", race[200] = "";
        for (int k = 0; k < (t->nagents ? t->nagents : 1); k++) { size_t L = strlen(ags); snprintf(ags + L, sizeof ags - L, "%s%s", k ? ", " : "", t->nagents ? t->agents[k] : t->agent); }
        if (t->nagents > 1 && t->state == TK_RUNNING)   /* a race step: how each attempt is doing */
            for (int k = 0; k < t->nagents; k++) { size_t L = strlen(race); snprintf(race + L, sizeof race - L, "%s%s %s", k ? ", " : " (", t->a[k].agent, team_state_word(t->a[k].state)); if (k + 1 == t->nagents) strncat(race, ")", sizeof race - strlen(race) - 1); }
        int say_note = t->note[0] && (t->state != TK_DONE || t->nagents > 1);   /* (a race step's: who won) */
        snprintf(line, sizeof line, "%s%s%s [%s] %.100s%s: %s%s%s%.200s\n", marks ? mark(t->state) : "", marks ? " " : "", t->key, ags, t->title, after, team_state_word(t->state), race,
                 say_note ? ", " : "", say_note ? t->note : "");
        sb_s(&s, line);
    }
    if (!s.b) sb_s(&s, "");
    return s.b;
}

cJSON *team_to_json(const Team *T)
{
    if (!T->n) return NULL;
    cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "tasks");
    cJSON_AddBoolToObject(o, "active", T->active);
    cJSON_AddBoolToObject(o, "held", T->held);
    cJSON_AddNumberToObject(o, "parallel", T->parallel);
    cJSON_AddNumberToObject(o, "finished", T->finished);
    cJSON_AddStringToObject(o, "goal", T->goal);
    cJSON_AddStringToObject(o, "folder", T->folder);
    cJSON_AddStringToObject(o, "base", T->base);
    cJSON_AddStringToObject(o, "branch", T->branch);
    cJSON_AddStringToObject(o, "path", T->path);
    cJSON_AddStringToObject(o, "note", T->note);
    for (int i = 0; i < T->n; i++) {
        const TeamTask *t = &T->t[i];
        cJSON *x = cJSON_CreateObject(), *af = cJSON_AddArrayToObject(x, "after");
        cJSON_AddStringToObject(x, "key", t->key);
        cJSON_AddStringToObject(x, "title", t->title);
        cJSON_AddStringToObject(x, "agent", t->agent);
        cJSON_AddStringToObject(x, "prompt", t->prompt);
        for (int k = 0; k < t->nafter; k++) cJSON_AddItemToArray(af, cJSON_CreateString(t->after[k]));
        cJSON_AddStringToObject(x, "state", team_state_word(t->state));
        cJSON_AddStringToObject(x, "uid", t->uid);
        cJSON_AddStringToObject(x, "path", t->path);
        cJSON_AddStringToObject(x, "branch", t->branch);
        cJSON_AddStringToObject(x, "note", t->note);
        if (t->nagents > 1) {   /* a race step */
            cJSON *ag = cJSON_AddArrayToObject(x, "agents"), *at = cJSON_AddArrayToObject(x, "attempts");
            for (int k = 0; k < t->nagents; k++) {
                cJSON_AddItemToArray(ag, cJSON_CreateString(t->agents[k]));
                cJSON *y = cJSON_CreateObject();
                cJSON_AddStringToObject(y, "agent", t->a[k].agent);
                cJSON_AddStringToObject(y, "uid", t->a[k].uid);
                cJSON_AddStringToObject(y, "path", t->a[k].path);
                cJSON_AddStringToObject(y, "branch", t->a[k].branch);
                cJSON_AddStringToObject(y, "state", team_state_word(t->a[k].state));
                cJSON_AddItemToArray(at, y);
            }
            cJSON_AddNumberToObject(x, "winner", t->winner);
        }
        cJSON_AddItemToArray(a, x);
    }
    return o;
}

static void cp(char *dst, size_t cap, const cJSON *o, const char *k)
{
    const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k));
    snprintf(dst, cap, "%s", v ? v : "");
}

int team_from_json(Team *T, const cJSON *o)
{
    team_clear(T);
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(o, "tasks"), *x;
    if (!cJSON_IsObject(o) || !cJSON_GetArraySize(a)) return 0;
    T->active = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "active"));
    T->parallel = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "parallel"));
    if (T->parallel <= 0) T->parallel = 2;
    T->finished = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "finished"));
    cp(T->goal, sizeof T->goal, o, "goal");
    cp(T->folder, sizeof T->folder, o, "folder");
    cp(T->base, sizeof T->base, o, "base");
    cp(T->branch, sizeof T->branch, o, "branch");
    cp(T->path, sizeof T->path, o, "path");
    cp(T->note, sizeof T->note, o, "note");
    cJSON_ArrayForEach(x, a) {
        if (T->n >= TEAM_TASKS) break;
        TeamTask *t = &T->t[T->n++];
        cp(t->key, sizeof t->key, x, "key");
        cp(t->title, sizeof t->title, x, "title");
        cp(t->agent, sizeof t->agent, x, "agent");
        cp(t->prompt, sizeof t->prompt, x, "prompt");
        cp(t->uid, sizeof t->uid, x, "uid");
        cp(t->path, sizeof t->path, x, "path");
        cp(t->branch, sizeof t->branch, x, "branch");
        cp(t->note, sizeof t->note, x, "note");
        const cJSON *f;
        cJSON_ArrayForEach(f, cJSON_GetObjectItemCaseSensitive(x, "after"))
            if (cJSON_IsString(f) && t->nafter < TEAM_AFTER) snprintf(t->after[t->nafter++], 24, "%s", f->valuestring);
        char w[24];
        cp(w, sizeof w, x, "state");
        t->state = sched_word_state(w) < 0 ? TK_WAITING : sched_word_state(w);
        t->winner = -1;
        const cJSON *ag = cJSON_GetObjectItemCaseSensitive(x, "agents"), *at = cJSON_GetObjectItemCaseSensitive(x, "attempts");
        cJSON_ArrayForEach(f, ag) if (cJSON_IsString(f) && t->nagents < TEAM_RACERS) snprintf(t->agents[t->nagents++], 16, "%.15s", f->valuestring);
        if (!t->nagents) { scopy(t->agents[0], 16, t->agent); t->nagents = 1; }
        int k = 0;
        cJSON_ArrayForEach(f, at) {
            if (k >= TEAM_RACERS) break;
            TeamAttempt *y = &t->a[k++];
            cp(y->agent, sizeof y->agent, f, "agent");
            cp(y->uid, sizeof y->uid, f, "uid");
            cp(y->path, sizeof y->path, f, "path");
            cp(y->branch, sizeof y->branch, f, "branch");
            char aw[24];
            cp(aw, sizeof aw, f, "state");
            y->state = sched_word_state(aw) < 0 ? TK_WAITING : sched_word_state(aw);
        }
        const cJSON *wn = cJSON_GetObjectItemCaseSensitive(x, "winner");
        if (cJSON_IsNumber(wn)) t->winner = wn->valueint;
        if (t->state == TK_RUNNING || t->state == TK_LANDING) { t->state = TK_STOPPED; snprintf(t->note, sizeof t->note, "c3code closed while it ran: its work so far is in its worktree"); }
        /* (judging: its attempts are done; the judge is asked again) */
    }
    if (T->active) T->held = 1;   /* back after a restart: you resume it */
    return 1;
}
