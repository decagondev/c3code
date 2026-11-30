/* c3code: features/rewind.c. Rewind to before any message (work/rewind): the folder's files go back to that turn's
 * checkpoint (Redo in the original brings them back), a new thread holds the conversation before it, and your request is
 * in the message box to change and send again. The agent goes on from its own session, up to there, when it kept the
 * ids for it (roadmap 67a: Claude Code resumes it part-way, as a fork; Codex forks the thread and cuts it before that
 * turn); else, or if it refuses, it starts afresh, with the conversation so far as context. Where c3code took no
 * checkpoint (no git), Claude Code's own checkpoints of the files it changed put them back (roadmap 71a): it's asked
 * first, as a dry run, which, and the question says so. */
#include "app/c3.h"
#include "work/rewind.h"

static struct { int tid, at, new_tid; char prompt[64]; } g_rwf;   /* a rewind waiting for Claude Code to say which files would go back; then the new thread it says it in */

static void rewind_go(Thread *t, int at, const char *files, int can);
static void rewind_to(Thread *t, int at)
{
    if (!t || t->session.busy) { wcscpy(g_flash, L"Wait for the turn to finish (or stop it) first"); g_flash_tick = GetTickCount(); return; }
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    RewindPoint p;
    if (!rewind_point(v, n, at, &p)) { free(v); free(storage); wcscpy(g_flash, L"No turn there to rewind to"); g_flash_tick = GetTickCount(); return; }
    int ask = !p.commit[0] && t->provider == PROV_CLAUDE && p.prompt[0];   /* no checkpoint of c3code's: Claude Code's own, asked first (roadmap 71a) */
    if (ask && (t->session.agent.running || agent_start(t)) && turn_rewind_files(&t->tn, p.prompt, 1)) {
        g_rwf.tid = t->id; g_rwf.at = at; g_rwf.new_tid = 0;
        snprintf(g_rwf.prompt, sizeof g_rwf.prompt, "%s", p.prompt);
        wcscpy(g_flash, L"Asking Claude Code which files it would put back\x2026"); g_flash_tick = GetTickCount();
        rewind_free(&p); free(v); free(storage);
        return;
    }
    rewind_free(&p); free(v); free(storage);
    rewind_go(t, at, NULL, 0);
}

static void rewind_go(Thread *t, int at, const char *files, int can)   /* files: what Claude Code says would go back (or why not), NULL if not asked */
{
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    RewindPoint p;
    if (!rewind_point(v, n, at, &p)) { free(v); free(storage); return; }
    wchar_t q[2600], *req = utf8_to_wide(p.request ? p.request : ""), *fw = files ? utf8_to_wide(files) : NULL, fl[1400];
    if (req && wcslen(req) > 120) wcscpy(req + 117, L"\x2026");
    if (p.commit[0]) wcscpy(fl, L"The folder's files go back to how they were then (Redo in the original thread brings them back).");
    else if (fw && can) _snwprintf(fl, 1399, L"%ls Only the files Claude Code changed itself go back: what you or other programs changed doesn't.", fw);
    else if (fw) _snwprintf(fl, 1399, L"%ls Only the conversation is rewound.", fw);
    else wcscpy(fl, L"No checkpoint was taken at that turn, so only the conversation is rewound: the files stay as they are.");
    fl[1399] = 0;
    _snwprintf(q, 2599, L"Rewind to before \x201C%ls\x201D?\n\n%ls\n\nA new thread starts from that point with your request in the message box, to change and send again. "
                        L"The original thread stays as it is.", req ? req : L"", fl);
    free(req); free(fw);
    if (MessageBoxW(g_hwnd, q, L"Rewind", MB_ICONQUESTION | MB_YESNO) != IDYES) { rewind_free(&p); free(v); free(storage); return; }
    int files_back = !p.commit[0] && can && files && strncmp(files, "Claude Code changed no files", 28) && turn_rewind_files(&t->tn, p.prompt, 0);   /* (its answer, in the new thread) */
    if (p.commit[0]) undo_restore(t, p.commit, FALSE);   /* the files, as they were (asked once, above) */
    Thread *nt = thread_new(WT(t->folder), t->mode, t->provider);
    if (!nt) { rewind_free(&p); free(v); free(storage); return; }
    strcpy(nt->model_sel, t->model_sel);
    strcpy(nt->effort_sel, t->effort_sel);
    snprintf(nt->title, sizeof nt->title, "Rewound: %.180s", t->title);
    wchar_t dst[MAX_PATH];   /* its log: the conversation before that turn */
    thread_log_path(nt, dst);
    char *d8 = wide_to_utf8(dst);
    size_t cap = 1, len = 0;
    for (int i = 0; i < p.from; i++) cap += strlen(v[i]) + 1;
    char *log = malloc(cap);
    log[0] = 0;
    for (int i = 0; i < p.from; i++) len += (size_t)snprintf(log + len, cap - len, "%s\n", v[i]);
    if (d8) pl_write_file(d8, log, len);
    free(d8); free(log);
    nt->has_messages = p.from > 0;
    char *ctx = rewind_context(v, p.from, 24000), *carry = NULL;
    if (ctx) {   /* the conversation so far, to go with your next message if the agent starts afresh */
        size_t L = strlen(ctx) + 120;
        carry = malloc(L);
        snprintf(carry, L, "the conversation before the rewind\nEarlier in this conversation (for context; the files are as they were then):\n\n%s", ctx);
        free(ctx);
    }
    BOOL own = p.session[0] && ((t->provider == PROV_CLAUDE && p.before[0]) || (t->provider == PROV_CODEX && p.turn[0]));
    if (own) {   /* the agent goes on from its own session, up to there (roadmap 67a); the conversation so far only if it can't */
        snprintf(nt->fork_from, sizeof nt->fork_from, "%s", p.session);
        snprintf(nt->fork_at, sizeof nt->fork_at, "%s", t->provider == PROV_CLAUDE ? p.before : "");
        snprintf(nt->fork_drops, sizeof nt->fork_drops, "%s", t->provider == PROV_CLAUDE ? p.prompt : "");
        snprintf(nt->fork_revert, sizeof nt->fork_revert, "%s", t->provider == PROV_CODEX ? p.turn : "");
        nt->rw_carry = carry;
    } else nt->carry = carry;
    char *ut = xstrdup(t->title), msg[600];
    snprintf(msg, sizeof msg, "Rewound from \xE2\x80\x9C%s\xE2\x80\x9D to before your request. %s %s Your request is in the message box: change it, or send it as it is.",
             ut ? ut : "", p.commit[0] ? "The files are back as they were then." : files_back ? "Claude Code is putting back the files it changed." : "The files weren't changed (there was no checkpoint).",
             own ? (t->provider == PROV_CLAUDE ? "Claude Code goes on from its own session, up to there." : "Codex goes on from its own thread, up to there.")
                 : "The agent starts afresh, with the conversation so far.");
    free(ut);
    log_c3(nt, "info", msg);
    int pos = tab_index(t) + 1;   /* right after the original */
    if (pos <= 0 || pos > g_ntabs) pos = g_ntabs;
    memmove(&g_tabs_list[pos + 1], &g_tabs_list[pos], (size_t)(g_ntabs - pos) * sizeof(Thread *));
    g_tabs_list[pos] = nt;
    g_ntabs++;
    if (files_back) g_rwf.new_tid = nt->id;   /* (where Claude Code's answer is said) */
    thread_select(nt);
    if (p.request) composer_set(p.request);
    SetFocus(g_input);   /* ready to change it and send: no click needed */
    save_index();
    rewind_free(&p);
    free(v);
    free(storage);
}

/* ---- a rewind's fork, up to there: taken, or refused (roadmap 67a) ---- */

static void rewind_files_said(void *thread, int dry, int ok, const char *json)   /* Claude Code's answer (roadmap 71a): which would go back (then the question), or which went back */
{
    Thread *t = thread;
    char w[1400];
    int can = ok && rewind_files_words(json, dry, w, sizeof w);
    if (!ok) snprintf(w, sizeof w, "Claude Code couldn't say which files would go back (%.300s), so they stay as they are.", json ? json : "no answer");
    if (dry) {
        if (g_rwf.tid != t->id) return;
        g_rwf.tid = 0;
        rewind_go(t, g_rwf.at, w, can);
        return;
    }
    Thread *nt = g_rwf.new_tid ? thread_by_id(g_rwf.new_tid) : NULL;
    g_rwf.new_tid = 0;
    log_c3(nt ? nt : t, ok && can ? "info" : "error", w);
    if (nt) thread_render_all(nt);
}

static int g_rw_pending[16], g_nrw_pending, g_rw_resend[16], g_nrw_resend;
static void CALLBACK rewind_resend(HWND h, UINT m, UINT_PTR id, DWORD tick)   /* (after the old session's end is handled: it's not taken for the new one's) */
{
    (void)h; (void)m; (void)tick;
    KillTimer(NULL, id);
    int n = g_nrw_resend;
    g_nrw_resend = 0;
    for (int i = 0; i < n; i++) {
        Thread *t = thread_by_id(g_rw_resend[i]);
        if (t && t->last_text) { char *again = xstrdup(t->last_text); send_text(t, again, t->last_images, NULL); free(again); }
    }
}
static void CALLBACK rewind_afresh(HWND h, UINT m, UINT_PTR id, DWORD tick)   /* (after the agent's line is handled: its session can go) */
{
    (void)h; (void)m; (void)tick;
    KillTimer(NULL, id);
    int n = g_nrw_pending;
    g_nrw_pending = 0;
    for (int i = 0; i < n; i++) {
        Thread *t = thread_by_id(g_rw_pending[i]);
        if (!t) continue;
        t->session.quiet_stop = TRUE;   /* (its end isn't news) */
        agent_kill_sync(t);
        t->session.id[0] = 0;
        free(t->carry);
        t->carry = t->rw_carry;   /* the conversation so far goes with it */
        t->rw_carry = NULL;
        save_index();
        if (g_nrw_resend < 16) g_rw_resend[g_nrw_resend++] = t->id;
    }
    if (g_nrw_resend) SetTimer(NULL, 0, 400, rewind_resend);
}
static void rewind_result(void *thread, int ok, const char *why)
{
    Thread *t = thread;
    const char *nm = t->provider == PROV_CLAUDE ? "Claude Code" : k_prov_names_a[t->provider];
    t->fork_at[0] = t->fork_drops[0] = t->fork_revert[0] = 0;
    if (ok) {
        free(t->rw_carry);
        t->rw_carry = NULL;
        char m[300];
        snprintf(m, sizeof m, "%s went on from its own %s, up to there: it remembers the conversation as it was.", nm, t->provider == PROV_CODEX ? "thread" : "session");
        log_c3(t, "info", m);
        save_index();
        return;
    }
    t->fork_from[0] = 0;
    char m[700];
    snprintf(m, sizeof m, "%s couldn't go on from its own %s up to there (%.400s), so it starts afresh, with the conversation so far, and your message goes again.",
             nm, t->provider == PROV_CODEX ? "thread" : "session", why && *why ? why : "it didn't say why");
    log_c3(t, "info", m);
    if (g_nrw_pending < 16) g_rw_pending[g_nrw_pending++] = t->id;
    SetTimer(NULL, 0, 50, rewind_afresh);
}
__attribute__((constructor)) static void rewind_register(void) { g_rewind_result = rewind_result; g_rewind_files_show = rewind_files_said; }

/* ---- its menu item and command ---- */

static BOOL mi_rewind_when(const MenuCtx *c) { return c->t && c->event >= 0 && !c->t->session.busy; }
static void mi_rewind_run(const MenuCtx *c) { rewind_to(c->t, c->event); }
MENU_ITEM(k_mi_rewind, MENU_TRANSCRIPT, 42, L"Rewind to before this\x2026", NULL, mi_rewind_when, NULL, NULL, mi_rewind_run)
static BOOL cmd_rewind_when(Thread *t) { return t && t->has_messages && !t->session.busy; }
static void cmd_rewind_run(Thread *t) { rewind_to(t, -1); }
CMD(k_cmd_rewind, 67, L"Rewind to before the last turn\x2026", L"files back to that point; a new thread from there, your request ready to change", NULL, NULL, NULL, cmd_rewind_when, cmd_rewind_run)
