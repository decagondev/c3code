#include "app/c3.h"

/* this file's own functions */
static char *review_turn_request(Thread *t, const char *ckpt);

/* c3code: features/cross_review.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- cross-agent review: a second agent reviews a turn's changes ---------- */

/* The request that led to the turn with checkpoint `ckpt` (the user message before it in the log). */
static char *review_turn_request(Thread *t, const char *ckpt)
{
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage), *out = NULL;
    int at = -1;
    for (int i = 0; i < n; i++) if (strstr(v[i], "\"c3\":\"checkpoint\"") && strstr(v[i], ckpt)) { at = i; break; }
    for (int i = at; i >= 0; i--)
        if (line_is_user(v[i])) { cJSON *j = cJSON_Parse(v[i]); if (j && jstr(j, "text")) out = xstrdup(jstr(j, "text")); cJSON_Delete(j); break; }
    free(v);
    free(storage);
    return out;
}

void start_review(Thread *t, int provider, const char *ckpt)
{
    if (!ckpt || !*ckpt) return;
    SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
    char now[48] = "";
    wchar_t top[MAX_PATH], wa[48], wb[48];
    char *diff = NULL;
    if (git_toplevel_w(WT(t->folder), top) && ckpt_create(WT(t->folder), now)) {   /* before-the-turn vs now, new files included */
        MultiByteToWideChar(CP_UTF8, 0, ckpt, -1, wa, 48);
        MultiByteToWideChar(CP_UTF8, 0, now, -1, wb, 48);
        DWORD code;
        diff = gitf(top, &code, NULL, L"diff --no-color %ls %ls", wa, wb);
    }
    if (!diff || !*diff) {
        free(diff);
        wcscpy(g_flash, L"Nothing to review: the files are the same as before that turn");
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
        return;
    }
    size_t dl = strlen(diff);
    BOOL cut = dl > 60000;
    if (cut) diff[60000] = 0;
    char *req = review_turn_request(t, ckpt);
    size_t cap = strlen(diff) + (req ? strlen(req) : 0) + 1200;
    char *prompt = malloc(cap);
    snprintf(prompt, cap,
             "Please review changes that another coding agent (%s) just made in this project.\n\n"
             "The task it was given:\n%s\n\n"
             "What it changed%s:\n```diff\n%s\n```\n\n"
             "Look for bugs, requirements it missed, risky or unnecessary edits, and anything unfinished. Be specific "
             "(file and line), most important first, and say briefly what looks fine. Don't modify any files: only report.",
             k_prov_names_a[t->provider], req ? req : "(not recorded)", cut ? " (truncated to the first 60 kB)" : "", diff);
    free(req);
    free(diff);
    /* the reviewer: same folder, read-only where the agent has such a mode */
    Thread *n = thread_new(WT(t->folder), provider == PROV_CLAUDE ? 2 : provider == PROV_CODEX ? 2 : 0, provider);
    if (!n) { free(prompt); return; }
    if (IS_ACP(provider)) {
        const AcpCatalog *c = &g_acp[provider];
        for (int i = 0; i < c->nmodes; i++)
            if (!strcmp(c->modes[i].id, "plan") || !strcmp(c->modes[i].id, "ask")) { snprintf(n->acp_mode, sizeof n->acp_mode, "%s", c->modes[i].id); break; }
    }
    snprintf(n->review_of, sizeof n->review_of, "%s", t->uid);
    int at = tab_index(t) + 1;
    if (at <= 0 || at > g_ntabs) at = g_ntabs;
    memmove(&g_tabs_list[at + 1], &g_tabs_list[at], (g_ntabs - at) * sizeof(Thread *));
    g_tabs_list[at] = n;
    g_ntabs++;
    split_open(t, n);   /* the review beside the work */
    route_apply(n, ROLE_DEEP, "the review");
    send_text(n, prompt, NULL, NULL);
    free(prompt);
    snprintf(n->title, sizeof n->title, "Review: %s", t->title);   /* after the first message names it */
    save_index();
    invalidate_chrome();
}

void review_menu(Thread *t, const char *ckpt, POINT pt)
{
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"Ask for a review from");
    for (int pv = 0; pv < PROV_COUNT; pv++) {
        wchar_t lab[64];
        _snwprintf(lab, 63, pv == t->provider ? L"%ls (a fresh session)" : L"%ls", k_prov_names[pv]);
        lab[63] = 0;
        AppendMenuW(m, MF_STRING, 1 + pv, lab);
    }
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd >= 1 && cmd <= PROV_COUNT) start_review(t, cmd - 1, ckpt);
}

/* The review is done: send its feedback to the thread that made the changes. */
void send_review_back(Thread *rv)
{
    Thread *orig = thread_by_uid(rv->review_of);
    if (!orig) { wcscpy(g_flash, L"The original thread is gone"); g_flash_tick = GetTickCount(); return; }
    if (orig->session.busy) { wcscpy(g_flash, L"That thread is working: send the feedback when it's done"); g_flash_tick = GetTickCount(); return; }
    int n = 0;
    char *storage = NULL, **v = log_lines(rv, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *fb = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    if (!fb || !*fb) { free(fb); return; }
    size_t cap = strlen(fb) + 400;
    char *msg = malloc(cap);
    snprintf(msg, cap, "%s reviewed your last changes. Their feedback:\n\n%s\n\n"
             "Please fix the points you agree with, and tell me about any you disagree with.", k_prov_names_a[rv->provider], fb);
    free(fb);
    thread_select(orig);
    send_text(orig, msg, NULL, NULL);
    free(msg);
}
