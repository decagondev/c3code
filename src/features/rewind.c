/* c3code: features/rewind.c. Rewind to before any message (work/rewind): the folder's files go back to that turn's
 * checkpoint (Redo in the original brings them back), a new thread holds the conversation before it, and your request is
 * in the message box to change and send again; the agent starts afresh, with the conversation so far as context. */
#include "app/c3.h"
#include "work/rewind.h"

static void rewind_to(Thread *t, int at)
{
    if (!t || t->session.busy) { wcscpy(g_flash, L"Wait for the turn to finish (or stop it) first"); g_flash_tick = GetTickCount(); return; }
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    RewindPoint p;
    if (!rewind_point(v, n, at, &p)) { free(v); free(storage); wcscpy(g_flash, L"No turn there to rewind to"); g_flash_tick = GetTickCount(); return; }
    wchar_t q[900], *req = utf8_to_wide(p.request ? p.request : "");
    if (req && wcslen(req) > 120) wcscpy(req + 117, L"\x2026");
    _snwprintf(q, 899, L"Rewind to before \x201C%ls\x201D?\n\n%ls\n\nA new thread starts from that point with your request in the message box, to change and send again. "
                       L"The original thread stays as it is.", req ? req : L"",
               p.commit[0] ? L"The folder's files go back to how they were then (Redo in the original thread brings them back)."
                           : L"No checkpoint was taken at that turn, so only the conversation is rewound: the files stay as they are.");
    free(req);
    if (MessageBoxW(g_hwnd, q, L"Rewind", MB_ICONQUESTION | MB_YESNO) != IDYES) { rewind_free(&p); free(v); free(storage); return; }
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
    char *ctx = rewind_context(v, p.from, 24000);
    if (ctx) {   /* the agent starts afresh: the conversation so far goes with your next message */
        size_t L = strlen(ctx) + 120;
        nt->carry = malloc(L);
        snprintf(nt->carry, L, "the conversation before the rewind\nEarlier in this conversation (for context; the files are as they were then):\n\n%s", ctx);
        free(ctx);
    }
    char *ut = xstrdup(t->title), msg[600];
    snprintf(msg, sizeof msg, "Rewound from \xE2\x80\x9C%s\xE2\x80\x9D to before your request. %s Your request is in the message box: change it, or send it as it is.",
             ut ? ut : "", p.commit[0] ? "The files are back as they were then." : "The files weren't changed (there was no checkpoint).");
    free(ut);
    log_c3(nt, "info", msg);
    int pos = tab_index(t) + 1;   /* right after the original */
    if (pos <= 0 || pos > g_ntabs) pos = g_ntabs;
    memmove(&g_tabs_list[pos + 1], &g_tabs_list[pos], (size_t)(g_ntabs - pos) * sizeof(Thread *));
    g_tabs_list[pos] = nt;
    g_ntabs++;
    thread_select(nt);
    if (p.request) composer_set(p.request);
    SetFocus(g_input);   /* ready to change it and send: no click needed */
    save_index();
    rewind_free(&p);
    free(v);
    free(storage);
}

/* ---- its menu item and command ---- */

static BOOL mi_rewind_when(const MenuCtx *c) { return c->t && c->event >= 0 && !c->t->session.busy; }
static void mi_rewind_run(const MenuCtx *c) { rewind_to(c->t, c->event); }
MENU_ITEM(k_mi_rewind, MENU_TRANSCRIPT, 42, L"Rewind to before this\x2026", NULL, mi_rewind_when, NULL, NULL, mi_rewind_run)
static BOOL cmd_rewind_when(Thread *t) { return t && t->has_messages && !t->session.busy; }
static void cmd_rewind_run(Thread *t) { rewind_to(t, -1); }
CMD(k_cmd_rewind, 67, L"Rewind to before the last turn\x2026", L"files back to that point; a new thread from there, your request ready to change", NULL, NULL, NULL, cmd_rewind_when, cmd_rewind_run)
