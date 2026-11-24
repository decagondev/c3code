/* c3code: features/plain_ui.c. The plain-language mode (roadmap 25a): off, light, standard (about 80% of ASD-STE100
 * Simplified Technical English) or strict, for a project (.c3code/language.json, shared with the repository) or a
 * thread (its own, over the project's). core/session.c puts the rules (work/plain_lang) before what c3code sends a
 * thread's agent: the full block once, then a one-line reminder. "Tighten this to plain language" rewrites what you've
 * typed to the rules, for you to check (features/sharpener.c). */
#include "app/c3.h"

static void pl_flash(const char *m) { wchar_t *w = utf8_to_wide(m); _snwprintf(g_flash, 119, L"%ls", w ? w : L""); g_flash[119] = 0; free(w); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); }
static const char *pl_folder(Thread *t) { return t->wt_main[0] ? t->wt_main : t->folder; }

/* the levels as a menu: 1 + level, or 100 for "as the project" (thread only); 0 nothing chosen */
static int pl_menu(int cur, int with_inherit, int project_level)
{
    HMENU m = CreatePopupMenu();
    if (with_inherit) {
        wchar_t w[120];
        _snwprintf(w, 119, L"&As the project (%hs)", plain_level_name(project_level));
        w[119] = 0;
        AppendMenuW(m, MF_STRING | (cur < 0 ? MF_CHECKED : 0), 100, w);
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    }
    static const wchar_t *const lab[] = { L"&Off", L"&Light: short sentences, one instruction each, the active voice, one word for one thing",
                                          L"&Standard: about 80% of STE (10 rules)", L"S&trict: 14 rules" };
    for (int l = PL_OFF; l <= PL_STRICT; l++) AppendMenuW(m, MF_STRING | (cur == l ? MF_CHECKED : 0), 1 + l, lab[l]);
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    return c;
}

static BOOL cmd_pl_thread_when(Thread *t) { return t && !t->remote_id; }
static void cmd_pl_thread_run(Thread *t)
{
    int proj = PL_OFF;
    char err[200], m[500];
    if (plain_project_load(pl_folder(t), &proj, err, sizeof err) < 0) { log_c3(t, "error", err); thread_render_all(t); }
    int c = pl_menu(t->plain_own ? t->plain_own - 1 : -1, TRUE, proj);
    if (!c) return;
    t->plain_own = c == 100 ? 0 : c;
    int l = thread_plain_level(t);
    snprintf(m, sizeof m, "Plain-language mode for this thread: %s%s (%s). It applies from the next message, to what c3code sends the agent and the prose it writes back; never to code.",
             plain_level_name(l), c == 100 ? ", as the project" : "", plain_level_about(l));
    log_c3(t, "info", m);
    pl_flash(m);
    save_index();
    thread_render_all(t);
}
CMD(k_cmd_pl_thread, 94, L"Plain language: for this thread\x2026", L"off, light, standard (about 80% of ASD-STE100) or strict: what goes to the agent, and the prose it writes back", NULL, NULL, NULL, cmd_pl_thread_when, cmd_pl_thread_run)

static BOOL cmd_pl_project_when(Thread *t) { return t && !t->remote_id && t->folder[0]; }
static void cmd_pl_project_run(Thread *t)
{
    int proj = PL_OFF;
    char err[200], m[600];
    plain_project_load(pl_folder(t), &proj, err, sizeof err);
    int c = pl_menu(proj, FALSE, proj);
    if (!c) return;
    if (!plain_project_save(pl_folder(t), c - 1)) { log_c3(t, "error", "Couldn't write .c3code/language.json in this project."); thread_render_all(t); return; }
    snprintf(m, sizeof m, "This project's plain-language mode: %s (%s). It's in .c3code/language.json: commit it to share it. Threads with their own level keep theirs.",
             plain_level_name(c - 1), plain_level_about(c - 1));
    log_c3(t, "info", m);
    pl_flash(m);
    thread_render_all(t);
}
CMD(k_cmd_pl_project, 95, L"Plain language: for this project\x2026", L"in .c3code/language.json, shared with the repository", NULL, NULL, NULL, cmd_pl_project_when, cmd_pl_project_run)

static BOOL cmd_pl_tighten_when(Thread *t) { return t && !t->remote_id; }
static void cmd_pl_tighten_run(Thread *t) { sharpen_tighten(t); }
CMD(k_cmd_pl_tighten, 96, L"Tighten this to plain language (STE)", L"what you've typed, rewritten to the plain-language rules, for you to check before it goes", NULL, NULL, NULL, cmd_pl_tighten_when, cmd_pl_tighten_run)
