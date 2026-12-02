#include "app/c3.h"

/* this file's own functions */
static void prompt_paint(HDC dc, RECT *rc);
static LRESULT CALLBACK prompt_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

/* c3code: ui/model_menus.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- model & effort ---------- */

void menu_test_dump(HMENU m)   /* (the tests: a menu as listed, one item a line, "*" before a checked one, when C3_TEST_MENU_DUMP names a file; as C3_TEST_TERM_SCREEN is for the terminal) */
{
    const char *dump = getenv("C3_TEST_MENU_DUMP");
    FILE *df = dump && *dump ? fopen(dump, "wb") : NULL;
    for (int i = 0; df && i < GetMenuItemCount(m); i++) {
        wchar_t it[400] = L"";
        GetMenuStringW(m, (UINT)i, it, 400, MF_BYPOSITION);
        char *u = wide_to_utf8(it);
        fprintf(df, "%s%s\n", (GetMenuState(m, (UINT)i, MF_BYPOSITION) & MF_CHECKED) ? "*" : "", u ? u : "");
        free(u);
    }
    if (df) fclose(df);
}

void model_label(const Thread *t, wchar_t *out, int n)
{
    wchar_t model[120] = L"Default model", effort[60] = L"";
    if (IS_ACP(t->provider)) {
        const AcpCatalog *c = &g_acp[t->provider];
        const AcpChoice *m = acp_find(c->models, c->nmodels, t->model_sel[0] ? t->model_sel : c->model_cur);
        if (m) utf8_to_wbuf(m->name, model, 120);
        else if (t->model_sel[0]) utf8_to_wbuf(t->model_sel, model, 120);
        const AcpChoice *e = acp_find(c->thoughts, c->nthoughts, t->effort_sel);
        if (e) utf8_to_wbuf(e->name, effort, 60);
    } else if (t->provider == PROV_CLAUDE) {
        int found = 0;
        for (int i = 0; i < N_CLAUDE_MODELS; i++)
            if (!strcmp(k_claude_models[i].value, t->model_sel)) { wcscpy(model, k_claude_models[i].label); found = 1; }
        if (!found) utf8_to_wbuf(t->model_sel, model, 120);
        for (int i = 1; i < N_CLAUDE_EFFORTS; i++)
            if (!strcmp(k_claude_efforts[i].value, t->effort_sel)) wcscpy(effort, k_claude_efforts[i].label);
        if (t->effort_sel[0] && !effort[0]) utf8_to_wbuf(t->effort_sel, effort, 60);
    } else {
        if (t->model_sel[0]) {
            const CxModel *c = cx_find(t->model_sel);
            utf8_to_wbuf(c ? c->name : t->model_sel, model, 120);
        }
        if (t->effort_sel[0]) utf8_to_wbuf(t->effort_sel, effort, 60);
    }
    if (effort[0]) _snwprintf(out, n, L"%ls \x00B7 %ls", model, effort);
    else _snwprintf(out, n, L"%ls", model);
    if (t->provider == PROV_CODEX && t->cyber_sel[0] && !wcsstr(out, L"Daybreak")) {
        size_t at = wcslen(out);
        _snwprintf(out + at, n - at, L" \x00B7 %ls", !strcmp(t->cyber_sel, "daybreakRed") ? L"Daybreak Red" : L"Daybreak");
    }
    if (t->fast_on) { size_t at = wcslen(out); _snwprintf(out + at, n - at, L" \x00B7 Fast"); }   /* it runs fast (roadmap 89a) */
    out[n - 1] = 0;
}

/* --- a small dark input box (used for custom model ids) --- */
static BOOL g_prompt_done, g_prompt_ok;
static HWND g_prompt_edit;
static const wchar_t *g_prompt_title, *g_prompt_hint;

static void prompt_paint(HDC dc, RECT *rc)
{
    fill_rect(dc, rc, C_PANEL);
    RECT t1 = { S(18), S(14), rc->right - S(18), S(38) };
    draw_text(dc, g_prompt_title, &t1, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    RECT t2 = { S(18), S(38), rc->right - S(18), S(58) };
    draw_text(dc, g_prompt_hint, &t2, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    RECT box = { S(16), S(66), rc->right - S(16), S(66) + S(34) };
    fill_round(dc, &box, C_BG, C_BORDER, S(10));
}

static LRESULT CALLBACK prompt_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: buffered_paint(h, prompt_paint); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_BG);
        return (LRESULT)g_br_bg;
    case WM_DRAWITEM: draw_button((const DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) { g_prompt_ok = TRUE; g_prompt_done = TRUE; return 0; }
        if (LOWORD(wp) == IDCANCEL) { g_prompt_done = TRUE; return 0; }
        break;
    case WM_CLOSE: g_prompt_done = TRUE; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

BOOL prompt_text(const wchar_t *title, const wchar_t *hint, wchar_t *io, int cap)
{
    static BOOL registered;
    if (!registered) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = prompt_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"C3Prompt";
        RegisterClassExW(&wc);
        registered = TRUE;
    }
    g_prompt_title = title;
    g_prompt_hint = hint;
    g_prompt_done = g_prompt_ok = FALSE;
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int w = S(480), hgt = S(176);
    RECT wr = { 0, 0, w, hgt };
    AdjustWindowRectEx(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, 0);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C3Prompt", APP_TITLE, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                               pr.left + (pr.right - pr.left - ww) / 2, pr.top + (pr.bottom - pr.top - wh) / 3, ww, wh,
                               g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(dlg);
    g_prompt_edit = CreateWindowExW(0, L"EDIT", io, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP | (g_prompt_secret ? ES_PASSWORD : 0),
                                    S(28), S(66) + (S(34) - font_height(g_ui_font)) / 2, w - S(56), font_height(g_ui_font),
                                    dlg, (HMENU)(INT_PTR)ID_RENAME, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_prompt_edit, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    SendMessageW(g_prompt_edit, EM_SETSEL, 0, -1);
    HWND ok = CreateWindowExW(0, L"BUTTON", g_prompt_ok_label ? g_prompt_ok_label : L"Use model", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, w - S(16) - S(110),
                              hgt - S(16) - S(34), S(110), S(34), dlg, (HMENU)(INT_PTR)IDOK, GetModuleHandleW(NULL), NULL);
    CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, w - S(16) - S(110) - S(8) - S(90),
                    hgt - S(16) - S(34), S(90), S(34), dlg, (HMENU)(INT_PTR)IDCANCEL, GetModuleHandleW(NULL), NULL);
    (void)ok;
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(dlg, SW_SHOW);
    SetFocus(g_prompt_edit);
    MSG m;
    while (!g_prompt_done && GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN) { g_prompt_ok = TRUE; break; }
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) break;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (m.message == WM_QUIT) PostQuitMessage((int)m.wParam);
    if (g_prompt_ok) GetWindowTextW(g_prompt_edit, io, cap);
    EnableWindow(g_hwnd, TRUE);
    DestroyWindow(dlg);
    SetForegroundWindow(g_hwnd);
    return g_prompt_ok;
}

/* A model or effort changed: record it and make it take effect. */
static void mode_switch(Thread *t)   /* a running session switches in place (roadmap 57), else its next start has the mode */
{
    if (!t || !t->session.agent.running || IS_ACP(t->provider)) return;
    static const char *k_claude_words[] = { "default", "accept edits", "plan", "bypass permissions", "auto" };
    int m = t->mode >= 0 && t->mode < mode_count(t->provider) ? t->mode : 0;
    char *id = wide_to_utf8(mode_name(t->provider, m));
    const char *label = t->provider == PROV_CLAUDE ? k_claude_words[m] : id ? id : "";
    int cm = t->provider == PROV_CODEX && m < mode_count(PROV_CODEX) ? m : 0;
    if (turn_set_mode(&t->tn, id, k_codex_approval[cm], k_codex_sandbox[cm], label)) {
        if (t->provider == PROV_CLAUDE && t->session.busy) {
            char msg[200];
            snprintf(msg, sizeof msg, "Switching to %s mode when this turn ends, in place: no restart.", label);
            log_c3(t, "info", msg);
        }
    } else {
        char msg[200];
        snprintf(msg, sizeof msg, "The %s mode applies from the agent's next session.", label);
        log_c3(t, "info", msg);
    }
    free(id);
}

void mode_changed(Thread *t)   /* the mode picked: saved, shown, and switched in place */
{
    save_index();
    update_controls();
    invalidate_chrome();
    mode_switch(t);
}
__attribute__((constructor)) static void mode_switch_register(void) { g_mode_switch = mode_switch; }

void model_changed(Thread *t)
{
    wchar_t label[200];
    model_label(t, label, 200);
    char *ul = wide_to_utf8(label), msg[300];
    const ProviderOps *ops = provider_ops(t->provider);
    int how = ops->apply_model ? ops->apply_model(t) : MODEL_NEXT_MESSAGE;   /* providers/provider_ops.c */
    if (how == MODEL_IN_PLACE) {   /* (its answer says how it went) */
        if (t->session.busy) snprintf(msg, sizeof msg, "Switching to %s when this turn ends, in place: no restart", ul ? ul : "");
        else msg[0] = 0;
    } else if (how == MODEL_APPLIED) {
        snprintf(msg, sizeof msg, "Switched to %s \xE2\x80\x94 applies from your next message", ul ? ul : "");
    } else if (how == MODEL_RESTART) {   /* relaunch between turns and resume the session */
        snprintf(msg, sizeof msg, "Switched to %s \xE2\x80\x94 %s will resume with it %s", ul ? ul : "", ops->name,
                 t->session.busy ? "after this turn" : "on your next message");
        t->session.restart_pending = TRUE;
    } else if (t->has_messages) {
        snprintf(msg, sizeof msg, "Switched to %s \xE2\x80\x94 applies from your next message", ul ? ul : "");
    } else msg[0] = 0;
    if (msg[0]) log_c3(t, "info", msg);
    free(ul);
    save_index();
    update_controls();
    invalidate_chrome();
}

void show_model_menu(void)
{
    Thread *t = g_cur;
    if (!t) return;
    if (IS_ACP(t->provider)) { show_acp_model_menu(t); return; }
    HMENU m = CreatePopupMenu();
    wchar_t line[400];
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"MODEL");
    BOOL custom = TRUE;
    if (t->provider == PROV_CLAUDE) {
        for (int i = 0; i < N_CLAUDE_MODELS; i++) {
            BOOL on = !strcmp(k_claude_models[i].value, t->model_sel);
            if (on) custom = FALSE;
            _snwprintf(line, 399, L"%ls\t%ls", k_claude_models[i].label, k_claude_models[i].desc);
            line[399] = 0;
            AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0), IDM_MODEL_BASE + i, line);
        }
    } else {
        const CxModel *def = cx_default();
        wchar_t dn[100] = L"";
        if (def) utf8_to_wbuf(def->name, dn, 100);
        _snwprintf(line, 399, L"Default model\t%ls", *dn ? dn : L"Codex's configured default");
        line[399] = 0;
        AppendMenuW(m, MF_STRING | (!t->model_sel[0] ? MF_CHECKED : 0), IDM_MODEL_BASE, line);
        if (!t->model_sel[0]) custom = FALSE;
        if (!g_ncx) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"(the full list loads the first time a Codex session starts)");
        HMENU more = NULL;
        for (int i = 0; i < g_ncx; i++) {
            BOOL on = !strcmp(g_cx[i].model, t->model_sel);
            if (on) custom = FALSE;
            wchar_t nm[100], ds[200];
            utf8_to_wbuf(g_cx[i].name, nm, 100);
            utf8_to_wbuf(g_cx[i].desc, ds, 200);
            if (wcslen(ds) > 60) wcscpy(ds + 57, L"\x2026");
            BOOL db = cx_accepts(&g_cx[i], "daybreakBlue") || cx_accepts(&g_cx[i], "daybreakRed");
            _snwprintf(line, 399, L"%ls\t%ls%ls", nm, db ? L"Daybreak \x00B7 " : L"", ds);
            line[399] = 0;
            if (g_cx[i].hidden) {   /* specialised / restricted models go in a submenu */
                if (!more) more = CreatePopupMenu();
                AppendMenuW(more, MF_STRING | (on ? MF_CHECKED : 0), IDM_MODEL_BASE + 1 + i, line);
            } else {
                AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0), IDM_MODEL_BASE + 1 + i, line);
            }
        }
        if (more) AppendMenuW(m, MF_POPUP, (UINT_PTR)more, L"More models");
    }
    if (custom && t->model_sel[0]) {
        wchar_t cm[100];
        utf8_to_wbuf(t->model_sel, cm, 100);
        _snwprintf(line, 399, L"%ls\tcustom", cm);
        line[399] = 0;
        AppendMenuW(m, MF_STRING | MF_CHECKED | MF_GRAYED, 0, line);
    }
    AppendMenuW(m, MF_STRING, IDM_MODEL_CUSTOM, L"Custom model id\x2026");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);

    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"EFFORT");
    if (t->provider == PROV_CLAUDE) {
        for (int i = 0; i < N_CLAUDE_EFFORTS; i++) {
            if (!claude_effort_offered(t->model_sel, !strcmp(k_claude_efforts[i].value, "ultracode") ? "xhigh" : k_claude_efforts[i].value)) continue;   /* (the model's own levels, when Claude Code said them: roadmap 68a) */
            if (!strcmp(k_claude_efforts[i].value, "ultracode")) {
                AppendMenuW(m, MF_SEPARATOR, 0, NULL);
                AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"MODE");
            }
            _snwprintf(line, 399, L"%ls\t%ls", k_claude_efforts[i].label, k_claude_efforts[i].desc);
            line[399] = 0;
            AppendMenuW(m, MF_STRING | (!strcmp(k_claude_efforts[i].value, t->effort_sel) ? MF_CHECKED : 0),
                        IDM_EFFORT_BASE + i, line);
        }
    } else {
        const CxModel *c = t->model_sel[0] ? cx_find(t->model_sel) : cx_default();
        wchar_t de[40] = L"";
        if (c) utf8_to_wbuf(c->def_effort, de, 40);
        _snwprintf(line, 399, L"Default effort\t%ls", *de ? de : L"the model's own default");
        line[399] = 0;
        AppendMenuW(m, MF_STRING | (!t->effort_sel[0] ? MF_CHECKED : 0), IDM_EFFORT_BASE, line);
        for (int i = 0; c && i < c->neff; i++) {
            wchar_t en[40], ed[160];
            utf8_to_wbuf(c->eff[i], en, 40);
            utf8_to_wbuf(c->effdesc[i], ed, 160);
            if (wcslen(ed) > 60) wcscpy(ed + 57, L"\x2026");
            _snwprintf(line, 399, L"%ls\t%ls", en, ed);
            line[399] = 0;
            AppendMenuW(m, MF_STRING | (!strcmp(c->eff[i], t->effort_sel) ? MF_CHECKED : 0), IDM_EFFORT_BASE + 1 + i, line);
        }
        if (!c) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"(effort levels load with the model list)");

        /* Daybreak: offered when the account's catalogue advertises it */
        BOOL blue = cx_any_accepts("daybreakBlue"), red = cx_any_accepts("daybreakRed");
        if (blue || red || t->cyber_sel[0]) {
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"SECURITY");
            const CxModel *cur = t->model_sel[0] ? cx_find(t->model_sel) : cx_default();
            if (blue || !strcmp(t->cyber_sel, "daybreakBlue")) {
                BOOL ok = !cur || !cur->ncyber || cx_accepts(cur, "daybreakBlue");
                _snwprintf(line, 399, L"Daybreak Blue\t%ls", ok ? L"cyber defense mode for this thread"
                                                              : L"not supported by this model");
                line[399] = 0;
                AppendMenuW(m, MF_STRING | (!strcmp(t->cyber_sel, "daybreakBlue") ? MF_CHECKED : 0), IDM_MODEL_CUSTOM + 1, line);
            }
            if (red || !strcmp(t->cyber_sel, "daybreakRed")) {
                BOOL ok = !cur || !cur->ncyber || cx_accepts(cur, "daybreakRed");
                _snwprintf(line, 399, L"Daybreak Red\t%ls", ok ? L"specialised cyber models (approved orgs)"
                                                             : L"not supported by this model");
                line[399] = 0;
                AppendMenuW(m, MF_STRING | (!strcmp(t->cyber_sel, "daybreakRed") ? MF_CHECKED : 0), IDM_MODEL_CUSTOM + 2, line);
            }
        }
    }

    menu_test_dump(m);
    RECT r;
    GetWindowRect(g_model, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY,
                             r.left, r.bottom + S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (!cmd) return;

    char before_m[96], before_e[24], before_c[16];
    strcpy(before_m, t->model_sel);
    strcpy(before_e, t->effort_sel);
    strcpy(before_c, t->cyber_sel);
    if (cmd == IDM_MODEL_CUSTOM + 1 || cmd == IDM_MODEL_CUSTOM + 2) {   /* Daybreak toggles */
        const char *prog = cmd == IDM_MODEL_CUSTOM + 1 ? "daybreakBlue" : "daybreakRed";
        if (!strcmp(t->cyber_sel, prog)) t->cyber_sel[0] = 0;
        else strcpy(t->cyber_sel, prog);
        if (t->session.agent.running && t->session.got_init && t->session.id[0]) {   /* save the choice on the thread too */
            cJSON *p = cJSON_CreateObject();
            cJSON_AddStringToObject(p, "threadId", t->session.id);
            cJSON_AddBoolToObject(p, "daybreakEnabled", t->cyber_sel[0] != 0);
            codex_request(t, "thread/metadata/update", p);
        }
    } else if (cmd == IDM_MODEL_CUSTOM) {
        wchar_t buf[96];
        utf8_to_wbuf(t->model_sel, buf, 96);
        const wchar_t *hint = t->provider == PROV_CLAUDE
            ? L"An alias (opus, sonnet, haiku) or a full model id, e.g. claude-opus-5-5"
            : L"Any model id Codex accepts, e.g. one from the Codex docs";
        if (!prompt_text(L"Use a specific model", hint, buf, 96)) return;
        char *u = wide_to_utf8(buf);
        if (u) {
            char *a = u, *z;
            while (*a == ' ') a++;
            for (z = a + strlen(a); z > a && z[-1] == ' '; ) *--z = 0;
            strncpy(t->model_sel, a, sizeof t->model_sel - 1);
            t->model_sel[sizeof t->model_sel - 1] = 0;
        }
        free(u);
    } else if (cmd >= IDM_MODEL_BASE && cmd < IDM_EFFORT_BASE) {
        int i = cmd - IDM_MODEL_BASE;
        PrivacyPolicy pp;   /* the agent's own models: the cloud's. A local-only project says no here, where you pick */
        if (privacy_load(t->folder, &pp) == 1 && pp.local_only) {
            log_c3(t, "error", "This project's privacy policy (.c3code/privacy.json) keeps it on local models: that model is a cloud one, so it wasn't chosen. Local models: use one on this thread...");
            thread_render_all(t);
            return;
        }
        if (t->local_ep[0]) { t->local_ep[0] = 0; agent_kill_sync(t); log_c3(t, "info", "Off the local model: back on the agent's own models."); }
        if (t->provider == PROV_CLAUDE) {
            if (i < N_CLAUDE_MODELS) snprintf(t->model_sel, sizeof t->model_sel, "%s", k_claude_models[i].value);
            if (t->effort_sel[0] && !claude_effort_offered(t->model_sel, !strcmp(t->effort_sel, "ultracode") ? "xhigh" : t->effort_sel)) t->effort_sel[0] = 0;   /* drop an effort the new model doesn't take (roadmap 68a) */
        }
        else if (i == 0) t->model_sel[0] = 0;
        else if (i - 1 < g_ncx) strcpy(t->model_sel, g_cx[i - 1].model);
        if (t->provider == PROV_CODEX && t->effort_sel[0]) {   /* drop an effort the new model doesn't offer */
            const CxModel *c = t->model_sel[0] ? cx_find(t->model_sel) : cx_default();
            BOOL ok = FALSE;
            for (int k = 0; c && k < c->neff; k++) if (!strcmp(c->eff[k], t->effort_sel)) ok = TRUE;
            if (c && !ok) t->effort_sel[0] = 0;
        }
    } else if (cmd >= IDM_EFFORT_BASE && cmd < IDM_EFFORT_BASE + 100) {
        int i = cmd - IDM_EFFORT_BASE;
        if (t->provider == PROV_CLAUDE) { if (i < N_CLAUDE_EFFORTS) strcpy(t->effort_sel, k_claude_efforts[i].value); }
        else if (i == 0) t->effort_sel[0] = 0;
        else {
            const CxModel *c = t->model_sel[0] ? cx_find(t->model_sel) : cx_default();
            if (c && i - 1 < c->neff) strcpy(t->effort_sel, c->eff[i - 1]);
        }
    }
    if (strcmp(before_m, t->model_sel) || strcmp(before_e, t->effort_sel) || strcmp(before_c, t->cyber_sel)) model_changed(t);
}

/* Stop the current turn but keep the session (and its process) alive. */
void interrupt_turn(Thread *t)
{
    if (t && t->remote_id && g_remote_stop) { g_remote_stop(t); return; }   /* a thread on a c3code server (features/remote_thread.c) */
    if (!t || !t->session.busy || t->session.interrupt_tick) return;
    if (t->nqueue) t->queue_paused = TRUE;   /* you interrupted: don't fire the queue until you decide */
    if (!t->session.agent.running) { t->session.busy = FALSE; update_controls(); invalidate_chrome(); return; }
    const ProviderOps *ops = provider_ops(t->provider);
    if (ops->not_started && ops->not_started(t)) {
        if (t->session.pending_input) {   /* the turn never started: just drop the queued message */
            free(t->session.pending_input);
            t->session.pending_input = NULL;
            t->session.busy = FALSE;
            emit_c3(t, c3_event("done", "Cancelled before it started"));
            update_controls();
            invalidate_chrome();
            return;
        }
    }
    t->session.interrupt_tick = GetTickCount();
    if (!t->session.interrupt_tick) t->session.interrupt_tick = 1;
    t->session.interrupt_acked = FALSE;
    ops->interrupt(t);   /* providers/provider_ops.c */
    update_controls();
    invalidate_chrome();
}

/* Called every second: an interrupt that isn't honoured falls back to ending the session. */
void interrupt_watchdog(Thread *t)
{
    if (!t->session.interrupt_tick || !t->session.busy) { t->session.interrupt_tick = 0; return; }
    DWORD waited = GetTickCount() - t->session.interrupt_tick;
    if (t->session.interrupt_acked && waited > 5000) {
        /* acknowledged but no closing event: treat the turn as over */
        draft_commit(t);
        char buf[96];
        snprintf(buf, sizeof buf, "Interrupted after %.1fs", (GetTickCount() - t->session.turn_start) / 1000.0);
        emit_c3(t, c3_event("done", buf));
        t->session.interrupt_tick = 0;
        t->session.busy = FALSE;
        if (t->session.approval_id) { cJSON_Delete(t->session.approval_id); t->session.approval_id = NULL; if (t == g_cur) update_approval_ui(); }
        update_controls();
        invalidate_chrome();
    } else if (!t->session.interrupt_acked && waited > 8000) {
        t->session.interrupt_tick = 0;
        log_c3(t, "info", "The agent didn't respond to the interrupt, so the session was ended. "
                          "Your next message resumes it.");
        agent_stop(t);
    }
}

/* End the whole session (process). The next message resumes it. */
void end_session(Thread *t)
{
    if (!t || !t->session.agent.running) return;
    if (confirm_stop(t, L"End the session for")) agent_stop(t);
}
