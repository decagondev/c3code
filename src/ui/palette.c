#include "app/c3.h"
#include "work/intent.h"
#include "work/rewind.h"

/* this file's own functions */
static int cmd_cmp(const void *a, const void *b);
static int cmp_thread_recent(const void *a, const void *b);
static void pal_build(void);
static int pal_score(const PalItem *it, wchar_t words[][64], int nw);
static void pal_filter(void);
static void pal_close(void);
static void pal_run(const PalItem *it);
static void pal_paint(HDC dc, RECT *rc);
static LRESULT CALLBACK pal_edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
static LRESULT CALLBACK pal_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

/* c3code: ui/palette.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- command palette (Ctrl+K): every action and thread, searchable ---------- */




/* the command registry (ui/commands.h): filled at start-up, sorted by order the first time the palette opens */
static const Command *g_cmds[256];
static int g_ncmds, g_cmds_sorted;
void cmd_register(const Command *c) { if (g_ncmds < 256) { g_cmds[g_ncmds++] = c; g_cmds_sorted = 0; } }
int cmd_count(void) { return g_ncmds; }
const Command *cmd_at(int i) { return i >= 0 && i < g_ncmds ? g_cmds[i] : NULL; }   /* (for help: what can be done now) */
void cmd_unregister(const Command *c)
{
    for (int i = 0; i < g_ncmds; i++) if (g_cmds[i] == c) { memmove(g_cmds + i, g_cmds + i + 1, (size_t)(g_ncmds - i - 1) * sizeof g_cmds[0]); g_ncmds--; break; }
}
static int cmd_cmp(const void *a, const void *b) { return (*(const Command *const *)a)->order - (*(const Command *const *)b)->order; }
HWND g_pal, g_pal_edit;
static PalItem g_pal_all[600], g_pal_show[12];
int g_pal_nall, g_pal_n, g_pal_sel;

void pal_add(int act, int arg, const wchar_t *label, const wchar_t *sub, const wchar_t *key)
{
    if (g_pal_nall >= 600) return;
    PalItem *it = &g_pal_all[g_pal_nall++];
    it->act = act;
    it->arg = arg;
    wcsncpy(it->label, label, 159); it->label[159] = 0;
    wcsncpy(it->sub, sub ? sub : L"", 159); it->sub[159] = 0;
    wcsncpy(it->key, key ? key : L"", 23); it->key[23] = 0;
}

static int cmp_thread_recent(const void *a, const void *b)
{
    const Thread *x = *(Thread *const *)a, *y = *(Thread *const *)b;
    return (y->updated > x->updated) - (y->updated < x->updated);
}

/* Everything that applies right now: actions first (common ones on top), then threads, most recent first. */
static void pal_build(void)
{
    g_pal_nall = 0;
    Thread *t = g_cur;
    if (!g_cmds_sorted) { qsort(g_cmds, (size_t)g_ncmds, sizeof g_cmds[0], cmd_cmp); g_cmds_sorted = 1; }
    wchar_t lab[160];
    pal_add(PA_NEW, 0, L"New thread", NULL, L"Ctrl+N");
    for (int i = 0; i < g_ncmds; i++) {   /* the features' own commands (ui/commands.h), in their order */
        const Command *c = g_cmds[i];
        if (c->when && !c->when(t)) continue;
        if (c->when_ctx && !c->when_ctx(t, c->ctx)) continue;
        pal_add(PA_CMD, i, c->label_fn ? c->label_fn(t) : c->label, c->sub_fn ? c->sub_fn(t) : c->sub, c->key);
    }
    for (int pv = 0; pv < PROV_COUNT; pv++) {
        _snwprintf(lab, 159, L"New %ls thread", k_prov_names[pv]); lab[159] = 0;
        pal_add(PA_NEW_PROV, pv, lab, L"in this thread's folder", NULL);
    }
    if (t) {
        pal_add(PA_MODEL, 0, L"Choose model\x2026", NULL, L"Ctrl+M");
        pal_add(PA_MODE, 0, L"Choose mode\x2026", NULL, L"Ctrl+Shift+M");
        if (t->session.busy) pal_add(PA_STOP, 0, L"Stop the turn", NULL, L"Esc");
        if (t->session.agent.running) pal_add(PA_END, 0, L"End session", NULL, NULL);
        if (!t->session.agent.running)
            for (int pv = 0; pv < PROV_COUNT; pv++) if (pv != t->provider) {
                _snwprintf(lab, 159, L"Switch this thread to %ls", k_prov_names[pv]); lab[159] = 0;
                pal_add(PA_SWITCH_PROV, pv, lab, NULL, NULL);
            }
        if (!t->session.agent.running) pal_add(PA_BROWSE, 0, L"Change project folder\x2026", NULL, NULL);
        pal_add(PA_FIND, 0, L"Find in transcript", NULL, L"Ctrl+F");
        for (int i = 0; i < g_ntabs; i++)
            if (g_tabs_list[i] != t) {
                wchar_t sl[160];
                _snwprintf(sl, 159, L"Split view with \x201C%ls\x201D", WT(g_tabs_list[i]->title));
                sl[159] = 0;
                pal_add(PA_SPLIT_WITH, g_tabs_list[i]->id, sl, NULL, NULL);
            }
        pal_add(PA_OPEN_CODE, 0, L"Open project in VS Code", NULL, NULL);
        pal_add(PA_OPEN_TERM, 0, L"Open project in a terminal", NULL, NULL);
        pal_add(PA_OPEN_EXPLORER, 0, L"Open project in Explorer", NULL, NULL);
        pal_add(PA_EXPORT, 0, L"Export thread as Markdown\x2026", NULL, NULL);
        pal_add(PA_COPY_MD, 0, L"Copy thread as Markdown", NULL, NULL);
        if (t->session.id[0] && !t->session.busy && !IS_ACP(t->provider)) pal_add(PA_FORK, 0, L"Fork thread", NULL, NULL);
        pal_add(PA_PIN, 0, t->pinned ? L"Unpin thread" : L"Pin thread to top", NULL, NULL);
        pal_add(PA_ARCHIVE, 0, L"Archive thread", NULL, NULL);
        pal_add(PA_CLOSE_TAB, 0, L"Close tab", NULL, L"Ctrl+W");
    }
    pal_add(PA_REASONING, 0, g_show_reasoning ? L"Hide reasoning" : L"Show reasoning", NULL, L"Ctrl+Shift+R");
    pal_add(PA_USAGE, 0, L"Usage\x2026", L"cost and tokens", NULL);
    pal_add(PA_PROMPTS, 0, L"Edit saved prompts\x2026", NULL, NULL);
    pal_add(PA_ZOOM_IN, 0, L"Zoom in", NULL, L"Ctrl+=");
    pal_add(PA_ZOOM_OUT, 0, L"Zoom out", NULL, L"Ctrl+\x2212");
    pal_add(PA_ZOOM_RESET, 0, L"Reset zoom", NULL, L"Ctrl+0");
    pal_add(PA_NOTIFY, 0, g_notifications ? L"Turn desktop notifications off" : L"Turn desktop notifications on", NULL, NULL);
    pal_add(PA_DATADIR, 0, L"Open data folder", NULL, NULL);
    if (t) {
        recipes_load();
        for (int i = 0; i < g_nrecipes; i++) {
            wchar_t rlab[140], *wn = utf8_to_wide(g_recipes[i].name);
            _snwprintf(rlab, 139, L"Recipe: %ls", wn ? wn : L"");
            rlab[139] = 0;
            free(wn);
            wchar_t sub[160];
            _snwprintf(sub, 159, L"%hs%hs%hs", g_recipes[i].loop[0] && _stricmp(g_recipes[i].loop, "none") ? g_recipes[i].loop : "a thread",
                       g_recipes[i].worktree ? ", in a worktree" : "", g_recipes[i].check[0] ? ", with a check" : "");
            sub[159] = 0;
            pal_add(PA_RECIPE, i, rlab, sub, NULL);
        }
    }
    pal_add(PA_HIDE, 0, g_close_to_tray ? L"Hide c3code to the tray" : L"Minimise c3code",
            g_hotkey > 0 && !g_hotkey_failed ? k_hotkeys[g_hotkey].name : NULL, NULL);
    pal_add(PA_QUIT, 0, L"Quit c3code", NULL, NULL);
    Thread *list[MAX_THREADS];
    int n = 0;
    for (int i = 0; i < g_nthreads; i++) list[n++] = g_threads[i];
    qsort(list, n, sizeof list[0], cmp_thread_recent);
    for (int i = 0; i < n; i++) {
        wchar_t sub[160];
        _snwprintf(sub, 159, L"%ls  \x00B7  %ls%ls", k_prov_names[list[i]->provider], path_basename(WT(list[i]->folder)),
                   list[i]->archived ? L"  \x00B7  archived" : list[i]->stashed ? L"  \x00B7  stashed" : L"");
        sub[159] = 0;
        _snwprintf(lab, 159, L"%ls", WT(list[i]->title)); lab[159] = 0;
        pal_add(PA_GOTO, list[i]->id, lab, sub, list[i] == g_cur ? L"current" : NULL);
    }
}

static void no_apostrophes(wchar_t *s)   /* "whats" finds "What's": nobody types the apostrophe into a search */
{
    wchar_t *o = s;
    for (; *s; s++) if (*s != L'\'' && *s != 0x2019) *o++ = *s;
    *o = 0;
}

/* Every word must appear (in the label, or a thread's folder/agent); label prefixes and word starts rank first. */
static int pal_score(const PalItem *it, wchar_t words[][64], int nw)
{
    if (!nw) return 1;
    wchar_t l[160], s2[160];
    wcscpy(l, it->label); CharLowerW(l); no_apostrophes(l);
    wcscpy(s2, it->sub); CharLowerW(s2); no_apostrophes(s2);
    int score = 0;
    for (int k = 0; k < nw; k++) {
        const wchar_t *hit = wcsstr(l, words[k]);
        if (hit) score += hit == l ? 30 : (hit[-1] == L' ' || hit[-1] == L'(') ? 20 : 10;
        else if (wcsstr(s2, words[k])) score += 4;
        else return 0;
    }
    return score;
}

static Intent g_intent;   /* what the typed words ask for (work/intent): shown first, run only on Enter */
static char g_mode_alias[8][32];   /* this agent's modes, as people say them ("acceptEdits": "accept edits") */
static int g_nmode_alias;
static wchar_t g_intent_label[340];

static void run_cmd_named(Thread *t, const wchar_t *label)   /* an existing command, by its name: the same behaviour, not a copy */
{
    for (int i = 0; i < cmd_count(); i++) {
        const Command *c = cmd_at(i);
        if (c && c->label && !wcscmp(c->label, label) && (!c->when || c->when(t))) { if (c->run) c->run(t); return; }
    }
    MessageBeep(MB_OK);
}

static void intent_run(Thread *t)
{
    switch (g_intent.kind) {
    case IN_SWITCH_AGENT: if (t) set_provider(t, g_intent.agent); break;
    case IN_MODE:
        for (int m = 0; t && m < g_nmode_alias; m++) if (!strcmp(g_mode_alias[m], g_intent.arg)) { if (t->provider == PROV_CODEX && m == 4 && t->mode != 4) t->mode_before_plan = t->mode + 1; t->mode = m; mode_changed(t); }
        break;
    case IN_COMMIT: if (t) commit_open_with(t, g_intent.arg); break;
    case IN_NEW_THREAD:
        thread_new_and_select();
        if (g_cur && g_intent.agent >= 0) set_provider(g_cur, g_intent.agent);
        if (g_intent.arg[0]) composer_set(g_intent.arg);
        SetFocus(g_input);
        break;
    case IN_NEW_WORKTREE: {
        if (!t) break;
        wchar_t *name = utf8_to_wide(g_intent.arg[0] ? g_intent.arg : "work");
        Thread *n = worktree_thread(WT(t->folder), g_intent.agent >= 0 ? g_intent.agent : t->provider, name ? name : L"work", FALSE);
        free(name);
        if (n) { thread_select(n); if (g_intent.arg[0]) composer_set(g_intent.arg); SetFocus(g_input); }
        break;
    }
    case IN_NEEDS_ME: inbox_open(); break;
    case IN_REVIEW: run_cmd_named(t, L"Explain the last turn's changes"); break;
    case IN_OUTLINE: run_cmd_named(t, L"Outline of this thread"); break;
    case IN_CONTEXT: run_cmd_named(t, L"What's in the agent's context?"); break;
    case IN_REWIND: run_cmd_named(t, L"Rewind to before the last turn\x2026"); break;
    case IN_STOP: if (t) interrupt_turn(t); break;
    case IN_FIND: find_open(); if (g_find_edit) { wchar_t *w = utf8_to_wide(g_intent.arg); if (w) { SetWindowTextW(g_find_edit, w); free(w); } } break;
    case IN_UNDO: {   /* the last turn's checkpoint, through the usual undo (it asks first) */
        if (!t) break;
        int n = 0;
        char *storage = NULL, **v = log_lines(t, &n, &storage);
        RewindPoint p;
        if (rewind_point(v, n, -1, &p) && p.commit[0]) undo_to(t, p.commit, FALSE); else MessageBeep(MB_OK);
        rewind_free(&p);
        free(v);
        free(storage);
        break;
    }
    }
}

static void pal_intent(const wchar_t *typed)   /* the typed words as a request: at the top, as a preview */
{
    if (g_pal_mode != 0 || !wcschr(typed, L' ')) return;   /* a phrase, in the command palette */
    static char names[PROV_COUNT][24];
    static const char *agents[PROV_COUNT];
    for (int p = 0; p < PROV_COUNT; p++) {   /* "qwen code" is "qwen" */
        snprintf(names[p], sizeof names[p], "%s", k_prov_names_a[p]);
        for (char *c = names[p]; *c; c++) { if (*c == ' ') { *c = 0; break; } if (*c >= 'A' && *c <= 'Z') *c += 32; }
        agents[p] = names[p];
    }
    const char *modes[8];
    g_nmode_alias = 0;
    for (int m = 0; g_cur && m < mode_count(g_cur->provider) && m < 8; m++) {   /* the current agent's modes, readable */
        char *n8 = wide_to_utf8(mode_name(g_cur->provider, m)), *o = g_mode_alias[m];
        size_t k = 0;
        for (const char *c = n8 ? n8 : ""; *c && k + 2 < sizeof g_mode_alias[0]; c++) {
            if (*c >= 'A' && *c <= 'Z') { o[k++] = ' '; o[k++] = (char)(*c + 32); }
            else o[k++] = *c == '-' ? ' ' : *c;
        }
        o[k] = 0;
        free(n8);
        modes[m] = g_mode_alias[m];
        g_nmode_alias++;
    }
    char *t8 = wide_to_utf8(typed);
    int kind = t8 ? intent_parse(t8, agents, PROV_COUNT, modes, g_nmode_alias, &g_intent) : IN_NONE;
    free(t8);
    if (kind == IN_NONE) {   /* not one the rules know: a quick model may, if you ask (it costs a moment and a little) */
        int words = 1;
        for (const wchar_t *c = typed; *c; c++) if (*c == L' ' && c[1] && c[1] != L' ') words++;
        if (words < 3 || !g_cur) return;
        snprintf(g_intent.arg, sizeof g_intent.arg, "%s", "");
        char *p8 = wide_to_utf8(typed);
        if (p8) { snprintf(g_intent.arg, sizeof g_intent.arg, "%s", p8); free(p8); }
        int last = g_pal_n < 12 ? g_pal_n : 11;   /* last in the list: the ordinary matches come first */
        g_pal_show[last] = (PalItem){ 0 };
        g_pal_show[last].act = PA_INTENT_MODEL;
        wcsncpy(g_pal_show[last].label, L"? Ask a quick model which command you meant", 159);
        wcsncpy(g_pal_show[last].sub, L"your words go to this agent's quick model; it only picks a command, which you then confirm", 159);
        if (g_pal_n < 12) g_pal_n++;
        return;
    }
    _snwprintf(g_intent_label, 339, L"\x2192 %ls", WT(g_intent.preview));
    g_intent_label[339] = 0;
    int last = g_pal_n < 12 ? g_pal_n : 11;
    for (int k = last; k > 0; k--) g_pal_show[k] = g_pal_show[k - 1];
    g_pal_show[0] = (PalItem){ 0 };
    g_pal_show[0].act = PA_INTENT;
    wcsncpy(g_pal_show[0].label, g_intent_label, 159);   /* (bounded: a long task fits the label's 160) */
    g_pal_show[0].label[159] = 0;
    wcsncpy(g_pal_show[0].sub, L"what you asked for: Enter does it", 159);
    if (g_pal_n < 12) g_pal_n++;
}

static void pal_filter(void)
{
    wchar_t q[128] = L"", words[8][64];
    GetWindowTextW(g_pal_edit, q, 128);
    CharLowerW(q);
    no_apostrophes(q);
    int nw = 0;
    for (wchar_t *w = q; *w && nw < 8; ) {
        while (*w == L' ') w++;
        if (!*w) break;
        int k = 0;
        while (*w && *w != L' ' && k < 63) words[nw][k++] = *w++;
        words[nw++][k] = 0;
        while (*w && *w != L' ') w++;
    }
    int sc[12];
    g_pal_n = 0;
    for (int i = 0; i < g_pal_nall; i++) {   /* keep the 12 best, stable by list order */
        int v = pal_score(&g_pal_all[i], words, nw);
        if (!v) continue;
        if (!nw && g_pal_all[i].act == PA_GOTO && g_pal_n >= 12) continue;
        int at = g_pal_n;
        while (at > 0 && sc[at - 1] < v) at--;
        if (at >= 12) continue;
        int last = g_pal_n < 12 ? g_pal_n : 11;
        for (int k = last; k > at; k--) { g_pal_show[k] = g_pal_show[k - 1]; sc[k] = sc[k - 1]; }
        g_pal_show[at] = g_pal_all[i];
        sc[at] = v;
        if (g_pal_n < 12) g_pal_n++;
    }
    if (!nw && g_pal_mode == 1) {   /* past messages: the most recent first */
        g_pal_n = 0;
        for (int i = 0; i < g_pal_nall && g_pal_n < 12; i++) g_pal_show[g_pal_n++] = g_pal_all[i];
    } else if (!nw) {   /* nothing typed: a few common actions, then recent threads */
        g_pal_n = 0;
        int acts = 0;
        for (int i = 0; i < g_pal_nall && g_pal_n < 12; i++)
            if (g_pal_all[i].act != PA_GOTO && g_pal_all[i].act != PA_NEW_PROV && g_pal_all[i].act != PA_SWITCH_PROV && acts < 6) {
                g_pal_show[g_pal_n++] = g_pal_all[i];
                acts++;
            }
        for (int i = 0; i < g_pal_nall && g_pal_n < 12; i++)
            if (g_pal_all[i].act == PA_GOTO && g_cur && g_pal_all[i].arg != g_cur->id) g_pal_show[g_pal_n++] = g_pal_all[i];
    }
    wchar_t typed[128] = L"";   /* as typed (case and all): a request, as a preview at the top (work/intent) */
    GetWindowTextW(g_pal_edit, typed, 128);
    pal_intent(typed);
    g_pal_sel = 0;
    RECT rc;
    GetWindowRect(g_pal, &rc);
    int h = S(56) + (g_pal_n ? g_pal_n : 1) * S(40) + S(10);
    SetWindowPos(g_pal, NULL, 0, 0, rc.right - rc.left, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(g_pal, NULL, FALSE);
    acc_event(g_pal, EVENT_OBJECT_REORDER, -1);   /* (a screen reader: the list changed, the first one's chosen) */
    if (g_pal_n) acc_event(g_pal, EVENT_OBJECT_SELECTION, 0);
}

static void pal_close(void)
{
    g_pal_mode = 0;
    if (!g_pal || !IsWindowVisible(g_pal)) return;
    ShowWindow(g_pal, SW_HIDE);
    SetForegroundWindow(g_hwnd);   /* give the main window back its activation, then the message box its focus */
    if (g_input) SetFocus(g_input);
}

/* ---- picking a thread (mode 2): a feature asks, the palette lists threads, Enter calls it back ---- */

static void (*g_pick_cb)(Thread *picked, void *ctx);
static void *g_pick_ctx;
static int g_pick_exclude;
static wchar_t g_pick_banner[160];

static void pick_build(void)   /* the threads, working ones first */
{
    g_pal_nall = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < g_nthreads; i++) {
            Thread *a = g_threads[i];
            if (a->id == g_pick_exclude || a->archived || a->scratch_for || (pass == 0) != (a->session.busy != 0)) continue;
            wchar_t sub[200];
            _snwprintf(sub, 199, L"%ls  \x00B7  %ls", k_prov_names[a->provider], a->session.busy ? L"working" : L"idle");
            pal_add(PA_PICK, a->id, WT(a->title), sub, a->session.busy ? L"working" : NULL);
        }
}

void palette_pick_thread(const wchar_t *banner, void (*cb)(Thread *picked, void *ctx), void *ctx, Thread *exclude)
{
    g_pick_cb = cb;
    g_pick_ctx = ctx;
    g_pick_exclude = exclude ? exclude->id : 0;
    wcsncpy(g_pick_banner, banner ? banner : L"Choose a thread\x2026", 159);
    g_pal_mode = 2;
    pal_open();
}

static void pal_run(const PalItem *it)
{
    PalItem a = *it;   /* closing can rebuild the list */
    void (*pick)(Thread *, void *) = g_pick_cb;
    g_pick_cb = NULL;
    pal_close();
    MSG km;
    while (PeekMessageW(&km, NULL, WM_CHAR, WM_CHAR, PM_REMOVE)) {}   /* the Enter that ran it: not the next thing's (a menu it opens would close at once) */
    if (a.act == PA_PICK) { Thread *g = thread_by_id(a.arg); if (g && pick) pick(g, g_pick_ctx); return; }
    Thread *t = g_cur;
    switch (a.act) {
    case PA_CMD:
        if (a.arg >= 0 && a.arg < g_ncmds) { const Command *c = g_cmds[a.arg]; if (c->run_ctx) c->run_ctx(g_cur, c->ctx); else if (c->run) c->run(g_cur); }
        break;
    case PA_NEW: thread_new_and_select(); break;
    case PA_NEW_PROV: thread_new_and_select(); if (g_cur) set_provider(g_cur, a.arg); break;
    case PA_SWITCH_PROV: set_provider(t, a.arg); break;
    case PA_MODEL: show_model_menu(); break;
    case PA_MODE: show_mode_menu(); break;
    case PA_STOP: if (t) interrupt_turn(t); break;
    case PA_INTENT: intent_run(t); break;
    case PA_INTENT_MODEL: if (t) intent_ask_model(t, g_intent.arg); break;
    case PA_END: if (t) { agent_stop(t); update_controls(); invalidate_chrome(); } break;
    case PA_BROWSE: show_browse_menu(); break;
    case PA_FIND: find_open(); break;
    case PA_RECIPE: if (t) recipe_run(a.arg, t); break;
    case PA_BOOKMARKS: bookmarks_menu(t); break;
    case PA_PROMPT_TEXT: if (a.arg >= 0 && a.arg < g_nhist_all) { composer_set(g_hist_all[a.arg]); SetFocus(g_input); } break;
    case PA_SPLIT_WITH: { Thread *o = thread_by_id(a.arg); if (t && o) split_open(t, o); break; }
    case PA_OPEN_CODE: case PA_OPEN_TERM: case PA_OPEN_EXPLORER: if (t) open_project_in(t, a.act - PA_OPEN_CODE); break;
    case PA_EXPORT: if (t) export_thread(t); break;
    case PA_COPY_MD: if (t) { char *md = thread_to_markdown(t); clipboard_set_utf8(md); free(md); } break;
    case PA_FORK: if (t) thread_fork(t); break;
    case PA_PIN: if (t) { t->pinned = !t->pinned; t->pinned_at = now_unix(); save_index(); invalidate_chrome(); } break;
    case PA_ARCHIVE: if (t) thread_set_flags(t, 0, 1); break;
    case PA_CLOSE_TAB: if (t) tab_close(t); break;
    case PA_REASONING: toggle_reasoning(); break;
    case PA_USAGE: usage_open(); break;
    case PA_PROMPTS: { wchar_t pp[MAX_PATH]; prompts_path(pp); prompts_load(); open_path(NULL, pp); break; }
    case PA_ZOOM_IN: set_zoom(g_zoom + 10); break;
    case PA_ZOOM_OUT: set_zoom(g_zoom - 10); break;
    case PA_ZOOM_RESET: set_zoom(100); break;
    case PA_NOTIFY: g_notifications = !g_notifications; save_index(); break;
    case PA_DATADIR: ShellExecuteW(g_hwnd, L"open", g_data_dir, NULL, NULL, SW_SHOWNORMAL); break;
    case PA_HIDE: hide_main(); break;
    case PA_QUIT: quit_app(); break;
    case PA_GOTO: { Thread *g = thread_by_id(a.arg); if (g) { if (g->archived || g->stashed) thread_set_flags(g, 0, 0); thread_select(g); } break; }
    }
}

static void pal_paint(HDC dc, RECT *rc)
{
    fill_rect(dc, rc, C_BG);
    fill_round(dc, rc, C_PANEL, C_BORDER, S(12));
    RECT box = { S(10), S(10), rc->right - S(10), S(46) };
    fill_round(dc, &box, C_BG, C_ACCENT, S(10));
    int y = S(56);
    if (!g_pal_n) {
        RECT t1 = { S(20), y, rc->right - S(20), y + S(40) };
        draw_text(dc, L"Nothing matches", &t1, g_small_font, C_DIM, DT_LEFT | DT_VCENTER);
        return;
    }
    for (int i = 0; i < g_pal_n; i++, y += S(40)) {
        const PalItem *it = &g_pal_show[i];
        RECT row = { S(6), y, rc->right - S(6), y + S(40) };
        if (i == g_pal_sel) fill_round(dc, &row, C_HOVER, C_HOVER, S(8));
        int kx = rc->right - S(20);
        if (it->key[0]) {
            HGDIOBJ of = SelectObject(dc, g_small_font);
            SIZE sz;
            GetTextExtentPoint32W(dc, it->key, (int)wcslen(it->key), &sz);
            SelectObject(dc, of);
            RECT kr = { kx - sz.cx, y, kx, y + S(40) };
            draw_text(dc, it->key, &kr, g_small_font, C_DIM, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            kx -= sz.cx + S(16);
        }
        if (it->sub[0]) {
            RECT t1 = { S(20), y + S(3), kx, y + S(21) };
            draw_text(dc, it->label, &t1, it->act == PA_GOTO ? g_ui_font : g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE);
            RECT t2 = { S(20), y + S(20), kx, y + S(37) };
            draw_text(dc, it->sub, &t2, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE);
        } else {
            RECT t1 = { S(20), y, kx, y + S(40) };
            draw_text(dc, it->label, &t1, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE);
        }
    }
}

/* ---- for screen readers (ui/accessible.c, roadmap 30a): the matches, a list; the one Enter runs has the focus while
 * you type (the arrows move it, and a screen reader says it) ---- */
static int pal_acc_count(HWND h) { (void)h; return g_pal_n; }
static BOOL pal_acc_item(HWND h, int i, AccItem *o)
{
    if (i < 0 || i >= g_pal_n) return FALSE;
    RECT cr;
    GetClientRect(h, &cr);
    const PalItem *it = &g_pal_show[i];
    _snwprintf(o->name, 399, L"%ls", it->label);
    _snwprintf(o->desc, 399, L"%ls", it->sub);
    _snwprintf(o->keys, 47, L"%ls", it->key);
    o->role = ROLE_SYSTEM_LISTITEM;
    o->state = STATE_SYSTEM_SELECTABLE | STATE_SYSTEM_FOCUSABLE | (i == g_pal_sel ? STATE_SYSTEM_SELECTED : 0);
    wcscpy(o->action, L"Run");
    SetRect(&o->rc, S(6), S(56) + i * S(40), cr.right - S(6), S(56) + (i + 1) * S(40));
    return TRUE;
}
static int pal_acc_focus(HWND h) { (void)h; return GetFocus() == g_pal_edit && g_pal_n ? g_pal_sel : -1; }
static int pal_acc_hit(HWND h, POINT p) { (void)h; int r = (p.y - S(56)) / S(40); return p.y >= S(56) && r < g_pal_n ? r : -1; }
static BOOL pal_acc_act(HWND h, int i) { if (i < 0 || i >= g_pal_n) return FALSE; PostMessageW(h, WM_APP + 41, (WPARAM)i, 0); return TRUE; }
static const wchar_t *pal_acc_name(HWND h) { (void)h; return g_pal_mode == 1 ? L"Your past messages" : g_pal_mode == 2 ? L"Choices" : L"Commands and threads"; }
static const AccSource k_pal_acc = { ROLE_SYSTEM_LIST, pal_acc_name, pal_acc_count, pal_acc_item, pal_acc_focus, pal_acc_hit, pal_acc_act, NULL };

static void pal_moved(void) { InvalidateRect(g_pal, NULL, FALSE); acc_event(g_pal, EVENT_OBJECT_FOCUS, g_pal_sel); acc_event(g_pal, EVENT_OBJECT_SELECTION, g_pal_sel); }

static LRESULT CALLBACK pal_edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN) {
        if (wp == VK_ESCAPE) { pal_close(); return 0; }
        if (wp == VK_DOWN && g_pal_n) { g_pal_sel = (g_pal_sel + 1) % g_pal_n; pal_moved(); return 0; }
        if (wp == VK_UP && g_pal_n) { g_pal_sel = (g_pal_sel + g_pal_n - 1) % g_pal_n; pal_moved(); return 0; }
        if (wp == VK_RETURN) { if (g_pal_n) pal_run(&g_pal_show[g_pal_sel]); return 0; }
    }
    if (msg == WM_CHAR && (wp == '\r' || wp == 27)) return 0;
    if (msg == WM_KILLFOCUS && (HWND)wp != g_pal) { LRESULT r = DefSubclassProc(h, msg, wp, lp); PostMessageW(g_hwnd, WM_APP + 14, 0, 0); return r; }
    return DefSubclassProc(h, msg, wp, lp);
}

static LRESULT CALLBACK pal_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_GETOBJECT: { LRESULT r = acc_window(h, wp, lp, &k_pal_acc); if (r) return r; break; }
    case WM_APP + 41: if ((int)wp < g_pal_n) pal_run(&g_pal_show[wp]); return 0;
    case WM_PAINT: buffered_paint(h, pal_paint); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_COMMAND: if (HIWORD(wp) == EN_CHANGE) pal_filter(); return 0;
    case WM_CTLCOLOREDIT: {
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_BG);
        return (LRESULT)g_br_bg;
    }
    case WM_MOUSEMOVE: {
        int r = (GET_Y_LPARAM(lp) - S(56)) / S(40);
        if (GET_Y_LPARAM(lp) >= S(56) && r < g_pal_n && r != g_pal_sel) { g_pal_sel = r; InvalidateRect(h, NULL, FALSE); }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int r = (GET_Y_LPARAM(lp) - S(56)) / S(40);
        if (GET_Y_LPARAM(lp) >= S(56) && r < g_pal_n) pal_run(&g_pal_show[r]);
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void pal_open(void)
{
    if (GetForegroundWindow() != g_hwnd) SetForegroundWindow(g_hwnd);   /* opened from a tool window: the keys follow the palette */
    if (!g_pal) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = pal_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3Palette";
        RegisterClassExW(&wc);
        g_pal = CreateWindowExW(WS_EX_TOOLWINDOW, L"C3Palette", NULL, WS_POPUP, 0, 0, 10, 10, g_hwnd, NULL,
                                GetModuleHandleW(NULL), NULL);
        g_pal_edit = CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, g_pal, NULL,
                                     GetModuleHandleW(NULL), NULL);
        SendMessageW(g_pal_edit, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        SendMessageW(g_pal_edit, EM_SETCUEBANNER, TRUE, (LPARAM)L"Type a command or a thread name\x2026");
        SetWindowSubclass(g_pal_edit, pal_edit_proc, 1, 0);
        acc_label(g_pal_edit, NULL, L"Command palette: type a command or a thread name");
    }
    if (g_pal_mode == 1) hist_build(); else if (g_pal_mode == 2) pick_build(); else pal_build();
    SendMessageW(g_pal_edit, EM_SETCUEBANNER, TRUE, (LPARAM)(g_pal_mode == 1 ? L"Search your past messages\x2026" : g_pal_mode == 2 ? g_pick_banner : L"Type a command or a thread name\x2026"));
    RECT mr;
    GetWindowRect(g_hwnd, &mr);
    int w = S(620);
    if (w > mr.right - mr.left - S(40)) w = mr.right - mr.left - S(40);
    int x = mr.left + (mr.right - mr.left - w) / 2, y = mr.top + S(70);
    SetWindowPos(g_pal, HWND_TOP, x, y, w, S(100), SWP_SHOWWINDOW);
    int fh = font_height(g_ui_font);
    MoveWindow(g_pal_edit, S(22), S(10) + (S(36) - fh) / 2, w - S(44), fh, TRUE);
    SetWindowTextW(g_pal_edit, L"");
    pal_filter();
    SetForegroundWindow(g_pal);
    SetFocus(g_pal_edit);
}

void pal_open_with(const char *query)   /* the palette, with words already typed (a suggestion to confirm) */
{
    pal_open();
    if (!g_pal_edit || !query) return;
    wchar_t *w = utf8_to_wide(query);
    if (w) { SetWindowTextW(g_pal_edit, w); SendMessageW(g_pal_edit, EM_SETSEL, (WPARAM)wcslen(w), (LPARAM)wcslen(w)); free(w); }
}
