/* c3code: ui/triage_results.c. The triage results window: sorted tickets, fix selected, label on GitHub, copy, add to the board. Loading tickets and reading the results is work/triage.c. */
#include "app/c3.h"
static BOOL tri_acc_item(HWND h, int i, AccItem *o);   /* (screen readers; below) */

static void triage_action(int which);
static LRESULT CALLBACK tri_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

static HWND g_triwin, g_tri_list;
static int g_tri_loop;

static void triage_action(int which)
{
    Loop *L = loop_by_id(g_tri_loop);
    Thread *t = L ? thread_by_id(L->tid) : NULL;
    if (!L || !t) return;
    int nsel = (int)SendMessageW(g_tri_list, LB_GETSELCOUNT, 0, 0);
    int sel[200];
    if (nsel > 200) nsel = 200;
    nsel = (int)SendMessageW(g_tri_list, LB_GETSELITEMS, (WPARAM)nsel, (LPARAM)sel);
    if (which == 3) {   /* everything as a Markdown table */
        char *b = NULL;
        size_t l = 0, c = 0;
        md_add(&b, &l, &c, "| # | Title | Type | Priority | Area | Effort | Next |\n|---|---|---|---|---|---|---|\n");
        for (int i = 0; i < L->nresults; i++) {
            cJSON *j = cJSON_Parse(L->results[i]);
            char row[1200];
            snprintf(row, sizeof row, "| %s | %s | %s | %s | %s | %s | %s |\n", jstr(j, "id") ? jstr(j, "id") : "", jstr(j, "title") ? jstr(j, "title") : "",
                     jstr(j, "type") ? jstr(j, "type") : "", jstr(j, "priority") ? jstr(j, "priority") : "", jstr(j, "area") ? jstr(j, "area") : "",
                     jstr(j, "effort") ? jstr(j, "effort") : "", jstr(j, "next") ? jstr(j, "next") : "");
            md_add(&b, &l, &c, row);
            cJSON_Delete(j);
        }
        clipboard_set_utf8(b ? b : "");
        free(b);
        wcscpy(g_flash, L"Copied the triage table as Markdown");
        g_flash_tick = GetTickCount();
        return;
    }
    if (!nsel) { MessageBoxW(g_triwin, L"Select one or more tickets first (Ctrl+click for several).", APP_TITLE, MB_ICONINFORMATION); return; }
    if (which == 4) {   /* onto the board, to start when you're ready */
        char *f = wide_to_utf8(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder));
        for (int k = 0; k < nsel; k++) {
            cJSON *j = cJSON_Parse(L->results[sel[k]]);
            char task[1200];
            snprintf(task, sizeof task, "Fix ticket %s: %s\n\nTriage notes: %s, %s, area %s. Next step: %s\n\nFix it, add or update a test, and commit with a "
                     "message that references the ticket.", jstr(j, "id") ? jstr(j, "id") : "", jstr(j, "title") ? jstr(j, "title") : "",
                     jstr(j, "type") ? jstr(j, "type") : "", jstr(j, "priority") ? jstr(j, "priority") : "", jstr(j, "area") ? jstr(j, "area") : "",
                     jstr(j, "next") ? jstr(j, "next") : "");
            backlog_add(&g_backlog, task, f ? f : "");   /* work/board_core */
            cJSON_Delete(j);
        }
        free(f);
        save_index();
        _snwprintf(g_flash, 119, L"Added %d ticket%ls to the board's backlog", nsel, nsel == 1 ? L"" : L"s");
        g_flash[119] = 0;
        g_flash_tick = GetTickCount();
        board_open();
        return;
    }
    if (which == 1) {   /* fix them: a task batch, each in its own worktree */
        if (g_batch.active) { MessageBoxW(g_triwin, L"A task batch is already running.", APP_TITLE, MB_ICONINFORMATION); return; }
        batch_core_clear(&g_batch);   /* a new batch (work/board_core) */
        for (int k = 0; k < nsel; k++) {
            cJSON *j = cJSON_Parse(L->results[sel[k]]);
            const char *id = jstr(j, "id");
            char *orig = NULL;   /* the ticket's own text, for the fixer */
            for (int i = 0; i < L->ntickets && !orig; i++) if (id && strstr(L->tickets[i], id)) orig = L->tickets[i];
            size_t cap = (orig ? strlen(orig) : 0) + 800;
            char *task = malloc(cap);
            snprintf(task, cap, "Fix ticket %s: %s\n\nTriage notes: %s, %s, area %s. Next step: %s\n\nThe ticket:\n%s\n\nFix it, add or update a test, and commit "
                     "with a message that references the ticket.", id ? id : "", jstr(j, "title") ? jstr(j, "title") : "", jstr(j, "type") ? jstr(j, "type") : "",
                     jstr(j, "priority") ? jstr(j, "priority") : "", jstr(j, "area") ? jstr(j, "area") : "", jstr(j, "next") ? jstr(j, "next") : "", orig ? orig : "");
            batch_core_add(&g_batch, task);
            free(task);
            cJSON_Delete(j);
        }
        snprintf(g_batch.folder, sizeof g_batch.folder, "%s", t->wt_main[0] ? t->wt_main : t->folder);
        g_batch.provider = t->provider;
        g_batch.parallel = 2;
        g_batch.worktrees = t->git_repo;
        g_batch.active = TRUE;
        batch_board_open();
        batch_pump();
    } else if (which == 2) {   /* labels on GitHub (gh), after a confirmation */
        wchar_t q[200];
        _snwprintf(q, 199, L"Add type and priority labels to %d issue%ls on GitHub (with the gh command)?", nsel, nsel == 1 ? L"" : L"s");
        q[199] = 0;
        if (MessageBoxW(g_triwin, q, APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) != IDOK) return;
        int ok = 0;
        for (int k = 0; k < nsel; k++) {
            cJSON *j = cJSON_Parse(L->results[sel[k]]);
            if (jstr(j, "id")) {
                wchar_t cmd[400], *wi = utf8_to_wide(jstr(j, "id")), *wt = utf8_to_wide(jstr(j, "type") ? jstr(j, "type") : "triage"),
                        *wp = utf8_to_wide(jstr(j, "priority") ? jstr(j, "priority") : "P2");
                _snwprintf(cmd, 399, L"gh issue edit %ls --add-label \"%ls\" --add-label \"%ls\"", wi, wt, wp);
                cmd[399] = 0;
                DWORD code = 1;
                free(run_capture(cmd, WT(t->folder), 1 << 16, 60000, &code));
                if (code == 0) ok++;
                free(wi); free(wt); free(wp);
            }
            cJSON_Delete(j);
        }
        char line[160];
        snprintf(line, sizeof line, "Labelled %d of %d issues on GitHub.", ok, nsel);
        log_c3(t, ok == nsel ? "info" : "error", line);
    }
}

static LRESULT CALLBACK tri_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int x = S(12);
        static const int widths[4] = { 230, 200, 170, 210 };
        for (int k = 0; k < 4; k++) { MoveWindow(GetDlgItem(h, 1 + k), x, S(10), S(widths[k]), S(32), TRUE); x += S(widths[k]) + S(8); }
        MoveWindow(g_tri_list, S(12), S(52), LOWORD(lp) - S(24), HIWORD(lp) - S(64), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(48); return TRUE;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        Loop *L = loop_by_id(g_tri_loop);
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        if (!L || (int)d->itemID < 0 || (int)d->itemID >= L->nresults) return TRUE;
        cJSON *j = cJSON_Parse(L->results[d->itemID]);
        int pr = tri_prio(jstr(j, "priority"));
        COLORREF pc = pr == 0 ? C_ERROR : pr == 1 ? C_ATTENTION : pr == 2 ? C_TEXT : C_DIM;
        wchar_t *wpri = utf8_to_wide(jstr(j, "priority") ? jstr(j, "priority") : "?");
        RECT prr = { d->rcItem.left + S(10), d->rcItem.top, d->rcItem.left + S(46), d->rcItem.bottom };
        draw_text(d->hDC, wpri, &prr, g_ui_bold, pc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        free(wpri);
        wchar_t top[600], sub[800];
        _snwprintf(top, 599, L"#%hs  %hs", jstr(j, "id") ? jstr(j, "id") : "", jstr(j, "title") ? jstr(j, "title") : "");
        top[599] = 0;
        const cJSON *dup = cJSON_GetObjectItemCaseSensitive(j, "duplicate_of");
        char dupb[40] = "";
        if (cJSON_IsString(dup) && *dup->valuestring) snprintf(dupb, sizeof dupb, "  \xC2\xB7  duplicate of %s", dup->valuestring);
        else if (cJSON_IsNumber(dup)) snprintf(dupb, sizeof dupb, "  \xC2\xB7  duplicate of %d", dup->valueint);
        char subu[900];
        snprintf(subu, sizeof subu, "%s  \xC2\xB7  %s  \xC2\xB7  effort %s%s  \xC2\xB7  %s", jstr(j, "type") ? jstr(j, "type") : "?", jstr(j, "area") ? jstr(j, "area") : "?",
                 jstr(j, "effort") ? jstr(j, "effort") : "?", dupb, jstr(j, "next") ? jstr(j, "next") : "");
        utf8_to_wbuf(subu, sub, 800);
        wchar_t *wtop = NULL;
        { char *tu = wide_to_utf8(top); wtop = utf8_to_wide(tu); free(tu); }
        RECT tr = { d->rcItem.left + S(50), d->rcItem.top + S(4), d->rcItem.right - S(10), d->rcItem.top + S(26) };
        draw_text(d->hDC, wtop ? wtop : top, &tr, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        free(wtop);
        RECT sr = { d->rcItem.left + S(50), d->rcItem.top + S(24), d->rcItem.right - S(10), d->rcItem.bottom - S(4) };
        draw_text(d->hDC, sub, &sr, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        cJSON_Delete(j);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) >= 1 && LOWORD(wp) <= 4) triage_action(LOWORD(wp));
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_triwin = g_tri_list = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void triage_results_open(Loop *L)
{
    if (!L) return;
    g_tri_loop = L->id;
    qsort(L->results, (size_t)L->nresults, sizeof *L->results, cmp_tri);
    if (!g_triwin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = tri_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            wc.lpszClassName = L"C3Triage";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_triwin = CreateWindowExW(0, L"C3Triage", L"Ticket triage \x2014 c3code", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(110), pr.top + S(70),
                                   S(1000), S(600), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_triwin);
        static const wchar_t *labels[4] = { L"Fix the selected (a task batch)", L"Label them on GitHub\x2026", L"Copy as Markdown", L"Add to the board's backlog" };
        for (int k = 0; k < 4; k++) {
            HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_triwin, (HMENU)(INT_PTR)(1 + k),
                                     GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(b, button_proc, 110 + k, 0);
        }
        g_tri_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT |
                                     LBS_EXTENDEDSEL, 0, 0, 10, 10, g_triwin, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_tri_list, L"Triaged tickets", tri_acc_item);
        dark_control(g_tri_list);
        RECT rc;
        GetClientRect(g_triwin, &rc);
        SendMessageW(g_triwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
    }
    SendMessageW(g_tri_list, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < L->nresults; i++) SendMessageW(g_tri_list, LB_ADDSTRING, 0, (LPARAM)L"");
    wchar_t title[120];
    _snwprintf(title, 119, L"Ticket triage \x2014 %d ticket%ls, most urgent first", L->nresults, L->nresults == 1 ? L"" : L"s");
    title[119] = 0;
    SetWindowTextW(g_triwin, title);
    ShowWindow(g_triwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_triwin);
}

__attribute__((constructor)) static void triage_ui_hook(void) { g_triage_ui = triage_results_open; }   /* answers triage_show */

static BOOL tri_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): a ticket, as triaged */
{
    (void)h;
    Loop *L = loop_by_id(g_tri_loop);
    if (!L || i < 0 || i >= L->nresults) return FALSE;
    cJSON *j = cJSON_Parse(L->results[i]);
    char top[700], sub[900];
    snprintf(top, sizeof top, "%s: #%s %s", jstr(j, "priority") ? jstr(j, "priority") : "?", jstr(j, "id") ? jstr(j, "id") : "", jstr(j, "title") ? jstr(j, "title") : "");
    snprintf(sub, sizeof sub, "%s; %s; effort %s; %s", jstr(j, "type") ? jstr(j, "type") : "?", jstr(j, "area") ? jstr(j, "area") : "?", jstr(j, "effort") ? jstr(j, "effort") : "?", jstr(j, "next") ? jstr(j, "next") : "");
    cJSON_Delete(j);
    utf8_to_wbuf(top, o->name, 400);
    utf8_to_wbuf(sub, o->desc, 2000);
    return TRUE;
}
