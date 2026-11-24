#include "app/c3.h"

/* this file's own functions */
static void turn_bounds(char **v, int n, int e, int *from, int *to);

/* c3code: ui/transcript_menu.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- transcript context menu: copy actions ---------- */



void clipboard_set_utf8(const char *utf8) { pl_clipboard_set(utf8); }   /* platform */

/* The log as an array of its (non-empty) lines; index = event number. */
/* The turn containing event e: [from, to). */
static void turn_bounds(char **v, int n, int e, int *from, int *to)
{
    int f = e < n ? e : n - 1;
    while (f > 0 && !line_is_user(v[f])) f--;
    int t2 = f + 1;
    while (t2 < n && !line_is_user(v[t2])) t2++;
    *from = f < 0 ? 0 : f;
    *to = t2;
}

/* The agent's reply text for events [from, to), as Markdown source. */
void transcript_menu(Thread *t, HWND edit, POINT screen)
{
    if (!t) return;
    POINT cl = screen;
    ScreenToClient(edit, &cl);
    POINTL pl = { cl.x, cl.y };
    long cp = (long)SendMessageW(edit, EM_CHARFROMPOS, 0, (LPARAM)&pl);
    const struct Span *code = NULL, *ev = NULL;
    for (int i = 0; i < t->view.nspans; i++) {
        const struct Span *sp = &t->view.spans[i];
        if (cp < sp->start || cp >= sp->end) continue;
        if (sp->kind == SPAN_CODE) code = sp;
        else if (sp->kind != SPAN_LINK) ev = sp;
    }
    int nlines = 0;
    char *storage = NULL, **v = log_lines(t, &nlines, &storage);
    int e = ev ? ev->event : nlines - 1, from = 0, to = 0;
    if (nlines) turn_bounds(v, nlines, e, &from, &to);
    char *reply = nlines ? reply_text(v, from, to) : NULL;
    BOOL on_user = ev && ev->kind == SPAN_EVENT_USER;
    char undo_ck[48] = "";

    CHARRANGE sel;
    SendMessageW(edit, EM_EXGETSEL, 0, (LPARAM)&sel);
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (sel.cpMax > sel.cpMin ? 0 : MF_GRAYED), IDM_C_COPY, L"Copy\tCtrl+C");
    if (code) AppendMenuW(m, MF_STRING, IDM_C_CODE, L"Copy code");
    if (on_user) {
        AppendMenuW(m, MF_STRING, IDM_C_MESSAGE, L"Copy message");
        HMENU tw = CreatePopupMenu();   /* the same message, sent to another agent in a new thread */
        for (int pv = 0; pv < PROV_COUNT; pv++)
            if (pv != t->provider) AppendMenuW(tw, MF_STRING, IDM_C_TRY + pv, k_prov_names[pv]);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)tw, L"Try with");
        for (int k = from; k < to && k < nlines; k++)   /* this turn's checkpoint, if one was taken */
            if (strstr(v[k], "\"c3\":\"checkpoint\"")) { cJSON *cj = cJSON_Parse(v[k]); if (cj && jstr(cj, "commit")) snprintf(undo_ck, sizeof undo_ck, "%s", jstr(cj, "commit")); cJSON_Delete(cj); break; }
        if (undo_ck[0]) AppendMenuW(m, MF_STRING | (t->session.busy ? MF_GRAYED : 0), IDM_C_UNDO, L"Undo this turn (and everything after)");
        if (undo_ck[0]) {
            HMENU rvm = CreatePopupMenu();
            for (int pv = 0; pv < PROV_COUNT; pv++) AppendMenuW(rvm, MF_STRING, IDM_C_REVIEW + pv, k_prov_names[pv]);
            AppendMenuW(m, MF_POPUP, (UINT_PTR)rvm, L"Get a review of this turn from");
        }
    }
    MenuCtx mc = { t, NULL, ev ? ev->event : -1, ev && ev->event < nlines ? v[ev->event] : NULL, edit, screen };
    menu_append(m, MENU_TRANSCRIPT, &mc, MENU_BASE_TRANSCRIPT, 0, 99);   /* the features' items (ui/menus.h) */
    static char rs_vals[60][96];
    int rs_n = 0;
    if (on_user) {   /* the same message with another model, for just this turn */
        HMENU rs = CreatePopupMenu();
        if (t->provider == PROV_CLAUDE)
            for (int i = 0; i < N_CLAUDE_MODELS && rs_n < 60; i++) {
                if (!k_claude_models[i].value[0]) continue;
                snprintf(rs_vals[rs_n], 96, "%s", k_claude_models[i].value);
                AppendMenuW(rs, MF_STRING, IDM_C_RESEND + rs_n++, k_claude_models[i].label);
            }
        else if (t->provider == PROV_CODEX)
            for (int i = 0; i < g_ncx && rs_n < 60; i++) {
                if (g_cx[i].hidden) continue;
                snprintf(rs_vals[rs_n], 96, "%s", g_cx[i].model);
                wchar_t *w = utf8_to_wide(g_cx[i].name[0] ? g_cx[i].name : g_cx[i].model);
                AppendMenuW(rs, MF_STRING, IDM_C_RESEND + rs_n++, w ? w : L"");
                free(w);
            }
        else
            for (int i = 0; i < g_acp[t->provider].nmodels && rs_n < 60; i++) {
                snprintf(rs_vals[rs_n], 96, "%s", g_acp[t->provider].models[i].id);
                wchar_t *w = utf8_to_wide(g_acp[t->provider].models[i].name);
                AppendMenuW(rs, MF_STRING, IDM_C_RESEND + rs_n++, w ? w : L"");
                free(w);
            }
        if (!rs_n) AppendMenuW(rs, MF_STRING | MF_GRAYED, 0, L"(the model list loads when a session starts)");
        AppendMenuW(m, MF_POPUP | (t->session.busy ? MF_GRAYED : 0), (UINT_PTR)rs, L"Resend with");
    }
    AppendMenuW(m, MF_STRING | (reply && *reply ? 0 : MF_GRAYED), IDM_C_REPLY, L"Copy reply");
    AppendMenuW(m, MF_STRING | (nlines ? 0 : MF_GRAYED), IDM_C_TURN, L"Copy turn as Markdown");
    AppendMenuW(m, MF_STRING | (nlines ? 0 : MF_GRAYED), IDM_C_THREAD, L"Copy thread as Markdown");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_C_SELALL, L"Select all\tCtrl+A");
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screen.x, screen.y, 0, g_hwnd, NULL);
    DestroyMenu(m);

    const char *flash = NULL;
    if (menu_run(MENU_TRANSCRIPT, (UINT)cmd, MENU_BASE_TRANSCRIPT, &mc)) cmd = 0;   /* a feature's item (ui/menus.h) */
    switch (cmd) {
    case IDM_C_COPY: SendMessageW(edit, WM_COPY, 0, 0); break;
    case IDM_C_CODE: clipboard_set_utf8(code->code); flash = "Code copied"; break;
    case IDM_C_MESSAGE: {
        cJSON *j = cJSON_Parse(v[ev->event]);
        clipboard_set_utf8(j ? jstr(j, "text") : "");
        cJSON_Delete(j);
        flash = "Message copied";
        break;
    }
    case IDM_C_REPLY: clipboard_set_utf8(reply); flash = "Reply copied"; break;
    case IDM_C_TURN: { char *md = thread_to_markdown_range(t, from, to, FALSE); clipboard_set_utf8(md); free(md); flash = "Turn copied as Markdown"; break; }
    case IDM_C_THREAD: { char *md = thread_to_markdown(t); clipboard_set_utf8(md); free(md); flash = "Thread copied as Markdown"; break; }
    case IDM_C_SELALL: { CHARRANGE all = { 0, -1 }; SendMessageW(edit, EM_EXSETSEL, 0, (LPARAM)&all); break; }
    case IDM_C_UNDO: if (undo_ck[0]) undo_to(t, undo_ck, FALSE); break;
    default:
        if (cmd >= IDM_C_REVIEW && cmd < IDM_C_REVIEW + PROV_COUNT && undo_ck[0]) { start_review(t, cmd - IDM_C_REVIEW, undo_ck); break; }
        if (cmd >= IDM_C_RESEND && cmd < IDM_C_RESEND + rs_n && ev) {
            cJSON *j = cJSON_Parse(v[ev->event]);
            if (j) { resend_with(t, rs_vals[cmd - IDM_C_RESEND], j); cJSON_Delete(j); }
            break;
        }
        if (cmd >= IDM_C_TRY && cmd < IDM_C_TRY + PROV_COUNT && ev) {
            cJSON *j = cJSON_Parse(v[ev->event]);
            if (j) { try_with(t, cmd - IDM_C_TRY, j); cJSON_Delete(j); }
        }
        break;
    }
    if (flash) {
        utf8_to_wbuf(flash, g_flash, 120);
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    }
    free(reply);
    free(v);
    free(storage);
}
