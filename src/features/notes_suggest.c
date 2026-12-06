/* c3code: features/notes_suggest.c. Suggested project notes: after real work, a helper proposes rules for AGENTS.md. */
#include "app/c3.h"
#include "work/project_notes.h"

/* ---------- suggested project notes ---------- */


void notes_suggest(Thread *t, BOOL quiet)   /* a hidden read-only helper reads the last exchange and AGENTS.md */
{
    if (!t || t->scratch_for) return;
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->scratch_for == t->id) return;   /* already on it */
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL, *asked = NULL;
    if (from >= 0 && from < n) {
        cJSON *u = cJSON_Parse(v[from]);
        if (u && jstr(u, "text")) asked = xstrdup(jstr(u, "text"));
        cJSON_Delete(u);
    }
    free(v);
    free(storage);
    if (!reply || !*reply) {
        if (!quiet) { wcscpy(g_flash, L"Nothing to learn from yet: no finished reply in this thread"); g_flash_tick = GetTickCount(); }
        free(reply); free(asked); return;
    }
    wchar_t path[MAX_PATH];
    _snwprintf(path, MAX_PATH - 1, L"%ls\\AGENTS.md", t->wt_main[0] ? WT(t->wt_main) : WT(t->folder));
    path[MAX_PATH - 1] = 0;
    char *agents = read_file(path, NULL);
    Thread *sc = thread_new(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), t->provider == PROV_CLAUDE || t->provider == PROV_CODEX ? 2 : 0, t->provider);
    if (!sc) { free(reply); free(asked); free(agents); return; }
    sc->scratch_for = t->id;
    sc->scratch_done = notes_done;
    strcpy(sc->model_sel, t->model_sel);
    const char *q = route_model(sc->provider, ROLE_QUICK);
    if (q) snprintf(sc->model_sel, sizeof sc->model_sel, "%s", q);
    char *pr = notes_prompt(agents, asked, reply);   /* (work/project_notes: c3code-server asks the same) */
    if (pr) send_text(sc, pr, NULL, NULL);
    free(pr); free(reply); free(asked); free(agents);
    t->notes_turns = 0;
    if (!quiet) { wcscpy(g_flash, L"Looking for project notes worth keeping\x2026"); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); }
}

void notes_after_turn(Thread *t)   /* after real work, now and then, if the setting is on */
{
    if (!g_suggest_notes || !t || t->scratch_for || t->loop_id || t->offer == 1) return;
    if (++t->notes_turns < 4 && t->notes_turns != 1) return;   /* the first turn, then every fourth */
    if (GetTickCount() - t->session.turn_start < 15000) return;   /* a quick answer: nothing to learn */
    notes_suggest(t, TRUE);
}

static void notes_offer_run(Thread *t)   /* the chip: pick a rule, edit it, keep it; the rest stay offered */
{
    if (!t->offer_data) return;
    char *rules = xstrdup(t->offer_data), *list[3];
    int n = 0;
    for (char *p = strtok(rules, "\n"); p && n < 3; p = strtok(NULL, "\n")) list[n++] = p;
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < n; i++) { wchar_t *w = utf8_to_wide(list[i]); AppendMenuW(m, MF_STRING, 1 + i, w ? w : L""); free(w); }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 9, L"None of these");
    POINT pt;
    GetCursorPos(&pt);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd >= 1 && cmd <= n) {
        remember_rule(t, list[cmd - 1]);   /* the usual box: edit it, then it goes into AGENTS.md */
        size_t cap = strlen(t->offer_data) + 1, len = 0;
        char *rest = malloc(cap);
        rest[0] = 0;
        for (int i = 0; i < n; i++) if (i != cmd - 1) len += (size_t)snprintf(rest + len, cap - len, "%s%s", len ? "\n" : "", list[i]);
        if (len) {
            wchar_t lab[120], *w = utf8_to_wide(rest);
            _snwprintf(lab, 119, L"\x270E  More project notes to keep (%d)", n - 1);
            free(w);
            offer_set(t, lab, notes_offer_run, rest);
        } else free(rest);
    }
    free(rules);
}

void notes_done(Thread *sc)   /* the helper's answer: rules become a chip on the thread it read */
{
    Thread *t = thread_by_id(sc->scratch_for);
    int n = 0;
    char *storage = NULL, **v = log_lines(sc, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    char *rules = NULL, list[NOTES_MAX][NOTES_RULE];
    size_t len = 0, cap = 0;
    int count = notes_parse(reply, list, NOTES_MAX);   /* (work/project_notes) */
    for (int i = 0; i < count; i++) {
        size_t need = len + strlen(list[i]) + 2;
        if (need > cap) { cap = need * 2; rules = realloc(rules, cap); }
        len += (size_t)snprintf(rules + len, cap - len, "%s%s", len ? "\n" : "", list[i]);
    }
    if (t && count) {
        wchar_t lab[120], *w = NULL;
        char first[80];
        u8_set(first, sizeof first, rules);
        char *nl = strchr(first, '\n');
        if (nl) *nl = 0;
        w = utf8_to_wide(first);
        if (count > 1) _snwprintf(lab, 119, L"\x270E  Remember for this project: \x201C%.50ls\x2026\x201D (+%d)", w ? w : L"", count - 1);
        else _snwprintf(lab, 119, L"\x270E  Remember for this project: \x201C%.60ls\x201D", w ? w : L"");
        free(w);
        offer_set(t, lab, notes_offer_run, rules);
        rules = NULL;
        if (t != g_cur) t->unread = TRUE;
        invalidate_chrome();
    }
    free(rules);
    free(reply);
    sc->scratch_for = -1;   /* still hidden while it's deleted */
    PostMessageW(g_hwnd, WM_APP + 22, (WPARAM)sc->id, 0);
}

/* ---- its command and setting ---- */

static BOOL cmd_notes_when(Thread *t) { return t && t->has_messages && !t->scratch_for; }
static void cmd_notes_run(Thread *t) { notes_suggest(t, FALSE); }
CMD(k_cmd_notes, 53, L"Suggest project notes from this thread", L"rules for AGENTS.md from the last exchange", NULL, NULL, NULL, cmd_notes_when, cmd_notes_run)

static BOOL mi_notes_checked(const MenuCtx *c) { (void)c; return g_suggest_notes; }
static void mi_notes_run(const MenuCtx *c) { (void)c; g_suggest_notes = !g_suggest_notes; save_index(); }
MENU_ITEM(k_mi_notes, MENU_SETTINGS, 45, L"Suggest project notes after real work", NULL, NULL, NULL, mi_notes_checked, mi_notes_run)

/* after every turn (core/events.h): maybe suggest notes */
static void notes_on_turn_done(const Event *e, void *ctx) { (void)ctx; Thread *t = thread_by_id(e->thread); if (t) notes_after_turn(t); }
__attribute__((constructor)) static void notes_listen(void) { ev_subscribe(EV_TURN_DONE, notes_on_turn_done, NULL); }
