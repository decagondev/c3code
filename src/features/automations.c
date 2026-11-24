/* c3code: features/automations.c. Scheduled automations: a recipe or prompt runs on a schedule in a project; quiet
 * results archive themselves, anything worth a look lands in "Needs you". The decisions are in work/automations_core. */
#include "app/c3.h"
static BOOL auto_acc_item(HWND h, int i, AccItem *o);   /* (screen readers; below) */

#define MAX_AUTOS 32
static Automation g_autos[MAX_AUTOS];
static int g_nautos;
static const char k_quiet_marker[] = "NOTHING_TO_REPORT";

static void autos_path(wchar_t *out) { _snwprintf(out, MAX_PATH - 1, L"%ls\\automations.md", g_data_dir); out[MAX_PATH - 1] = 0; }

static void autos_load(void)   /* automations.md, written with an example the first time */
{
    automations_free(g_autos, g_nautos);
    g_nautos = 0;
    wchar_t path[MAX_PATH];
    autos_path(path);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) write_text_file(path, automations_defaults);
    char *src = read_file(path, NULL);
    if (!src) return;
    g_nautos = automations_parse(src, g_autos, MAX_AUTOS);
    free(src);
}

static int autos_provider(const char *agent)
{
    for (int p = 0; p < PROV_COUNT; p++) if (agent[0] && !_stricmp(agent, k_prov_names_a[p])) return p;
    for (int p = 0; p < PROV_COUNT; p++) if (agent[0] && !_wcsicmp(WT(agent), k_prov_bin[p])) return p;   /* "qwen", "cursor-agent"... */
    return PROV_CLAUDE;
}

static double autos_last(const char *name) { const cJSON *v = g_auto_runs ? cJSON_GetObjectItemCaseSensitive(g_auto_runs, name) : NULL; return cJSON_IsNumber(v) ? v->valuedouble : 0; }
static void autos_mark(const char *name, time_t when)
{
    if (!g_auto_runs) g_auto_runs = cJSON_CreateObject();
    cJSON_DeleteItemFromObjectCaseSensitive(g_auto_runs, name);
    cJSON_AddNumberToObject(g_auto_runs, name, (double)when);
    save_index();
}

static void autos_record(const char *name, const char *result)   /* its run history: the last 10, with what came of each */
{
    if (!g_auto_hist) g_auto_hist = cJSON_CreateObject();
    cJSON *h = cJSON_GetObjectItemCaseSensitive(g_auto_hist, name);
    if (!cJSON_IsArray(h)) { cJSON_DeleteItemFromObjectCaseSensitive(g_auto_hist, name); h = cJSON_AddArrayToObject(g_auto_hist, name); }
    cJSON *r = cJSON_CreateObject();
    cJSON_AddNumberToObject(r, "at", (double)time(NULL));
    cJSON_AddStringToObject(r, "result", result);
    cJSON_AddItemToArray(h, r);
    while (cJSON_GetArraySize(h) > 10) cJSON_DeleteItemFromArray(h, 0);
}

static void autos_run(const Automation *a)   /* a thread in its folder, with its agent and prompt */
{
    autos_record(a->name, "started");
    wchar_t folder[MAX_PATH];
    utf8_to_wbuf(a->folder, folder, MAX_PATH);
    DWORD at = GetFileAttributesW(folder);
    if (at == INVALID_FILE_ATTRIBUTES || !(at & FILE_ATTRIBUTE_DIRECTORY)) {
        wchar_t w[300], *wn = utf8_to_wide(a->name);
        _snwprintf(w, 299, L"Automation \x201C%ls\x201D: its folder doesn't exist", wn ? wn : L"");
        free(wn);
        wcsncpy(g_flash, w, 119); g_flash[119] = 0; g_flash_tick = GetTickCount();
        return;
    }
    const char *body = a->prompt;
    if (a->recipe[0]) {
        recipes_load();
        for (int i = 0; i < g_nrecipes; i++) if (!_stricmp(g_recipes[i].name, a->recipe)) { body = g_recipes[i].prompt; break; }
    }
    if (!body || !*body) return;
    Thread *t = thread_new(folder, 0, autos_provider(a->agent));
    if (!t) return;
    snprintf(t->auto_name, sizeof t->auto_name, "%s", a->name);
    char *expanded = expand_placeholders(t, body);
    size_t cap = strlen(expanded ? expanded : body) + 300;
    char *msg = malloc(cap);
    snprintf(msg, cap, "%s\n\n(This is the scheduled automation \"%s\". If there is nothing worth my attention, reply with exactly %s and nothing else.)",
             expanded ? expanded : body, a->name, k_quiet_marker);
    free(expanded);
    send_text(t, msg, NULL, NULL);
    free(msg);
    char date[32];
    time_t now = time(NULL);
    strftime(date, sizeof date, "%d %b %H:%M", localtime(&now));
    snprintf(t->title, sizeof t->title, "\xE2\x8F\xB0 %s (%s)", a->name, date);   /* after sending: sending names the thread */
    autos_mark(a->name, now);
    save_index();
    invalidate_chrome();
}

static void autos_tick(void)   /* what's due now */
{
    autos_load();
    time_t now = time(NULL);
    for (int i = 0; i < g_nautos; i++) {
        const Automation *a = &g_autos[i];
        if (!a->enabled || !sched_valid(a->schedule)) continue;
        double last = autos_last(a->name);
        if (!last) { autos_mark(a->name, now); continue; }   /* first seen: its first slot comes later */
        if (sched_due(a->schedule, (time_t)last, now)) autos_run(a);
    }
}

static void CALLBACK autos_timer(HWND h, UINT m, UINT_PTR id, DWORD t) { (void)h; (void)m; (void)t; if (id == 0xA071) KillTimer(NULL, id); autos_tick(); }
void automations_start(void) { SetTimer(g_hwnd, 0xA071, 5000, autos_timer); SetTimer(g_hwnd, 0xA070, 30000, autos_timer); }

/* an automation's turn ended: quiet results archive themselves, the rest want a look */
static void autos_on_turn_done(const Event *e, void *ctx)
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t || !t->auto_name[0]) return;
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    char name[96];
    snprintf(name, sizeof name, "%s", t->auto_name);
    t->auto_name[0] = 0;
    BOOL quiet = FALSE;   /* the reply's last line is the marker (agents may narrate before it) */
    if (reply) {
        size_t L = strlen(reply);
        while (L && (reply[L - 1] == '\n' || reply[L - 1] == '\r' || reply[L - 1] == ' ' || reply[L - 1] == '`' || reply[L - 1] == '.')) L--;
        size_t st = L;
        while (st && reply[st - 1] != '\n') st--;
        while (st < L && (reply[st] == ' ' || reply[st] == '`')) st++;
        quiet = L - st == sizeof k_quiet_marker - 1 && !strncmp(reply + st, k_quiet_marker, L - st);
    }
    autos_record(name, quiet ? "nothing to report" : t->offer == 1 ? "failed" : "reported");
    if (quiet) {
        log_c3(t, "info", "Nothing to report: archived");
        thread_set_flags(t, 0, 1);
    } else if (t->offer != 1) {
        t->unread = TRUE;
        log_c3(t, "info", "Automation finished: worth a look");
        char what[140];
        snprintf(what, sizeof what, "automation finished: %s", name);
        ev_publish(EV_ATTENTION, t->id, what, reply ? reply : "");
    }
    free(reply);
    save_index();
    invalidate_chrome();
}
__attribute__((constructor)) static void autos_listen(void) { ev_subscribe(EV_TURN_DONE, autos_on_turn_done, NULL); }

/* ---- the automations window: each one's schedule, next run, last runs; run one now, edit the file ---- */

static HWND g_autowin, g_auto_list;
enum { AB_RUN = 491, AB_EDIT, AB_REFRESH };

static void when_text(time_t t, wchar_t *out, size_t cap)   /* "today 09:00", "Tue 14:30", "in 3 days" */
{
    if (!t) { wcsncpy(out, L"\x2014", cap); return; }
    struct tm lt = *localtime(&t), nowt;
    time_t now = time(NULL);
    nowt = *localtime(&now);
    static const wchar_t *wd[7] = { L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat" };
    long days = (long)((t - now) / 86400);
    if (lt.tm_yday == nowt.tm_yday && lt.tm_year == nowt.tm_year) _snwprintf(out, cap - 1, L"today %02d:%02d", lt.tm_hour, lt.tm_min);
    else if (days > -7 && days < 7) _snwprintf(out, cap - 1, L"%ls %02d:%02d", wd[lt.tm_wday], lt.tm_hour, lt.tm_min);
    else _snwprintf(out, cap - 1, L"%04d-%02d-%02d", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
    out[cap - 1] = 0;
}

static time_t next_due(const char *spec, time_t now)   /* the next slot after now (minute steps, up to 8 days) */
{
    if (!spec || !*spec || !sched_valid(spec)) return 0;
    time_t base = sched_last_slot(spec, now);
    for (time_t t = now - now % 60 + 60; t < now + 8 * 86400; t += 60) if (sched_last_slot(spec, t) > base) return t;
    return 0;
}

static LRESULT CALLBACK auto_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), x = S(12);
        static const int bw[3] = { 100, 190, 90 };
        HWND btn[3] = { GetDlgItem(h, AB_RUN), GetDlgItem(h, AB_EDIT), GetDlgItem(h, AB_REFRESH) };
        for (int k = 0; k < 3; k++) { MoveWindow(btn[k], x, S(10), S(bw[k]), S(32), TRUE); x += S(bw[k]) + S(8); }
        MoveWindow(g_auto_list, S(12), S(52), W - S(24), H - S(64), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(70); return TRUE;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        if ((int)d->itemID < 0 || (int)d->itemID >= g_nautos) return FALSE;
        const Automation *a = &g_autos[d->itemID];
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        wchar_t line[600], *wn = utf8_to_wide(a->name), *ws = utf8_to_wide(a->schedule), *wf = utf8_to_wide(a->folder), next[40], last[40];
        _snwprintf(line, 599, L"%ls%ls", wn ? wn : L"", a->enabled ? L"" : L"   (off)");
        RECT r1 = d->rcItem; r1.left += S(14); r1.top += S(4); r1.bottom = r1.top + S(22);
        draw_text(d->hDC, line, &r1, g_ui_bold, a->enabled ? C_TEXT : C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        time_t now = time(NULL);
        when_text(a->enabled ? next_due(a->schedule, now) : 0, next, 40);
        _snwprintf(line, 599, L"%ls  \x00B7  %ls  \x00B7  %hs  \x00B7  next: %ls", ws && *ws ? ws : L"no schedule", wf && *wf ? wf : L"(no folder)", a->agent[0] ? a->agent : "claude", next);
        RECT r2 = d->rcItem; r2.left += S(14); r2.top += S(26); r2.bottom = r2.top + S(20);
        draw_text(d->hDC, line, &r2, g_ui_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        const cJSON *hist = g_auto_hist ? cJSON_GetObjectItemCaseSensitive(g_auto_hist, a->name) : NULL, *r, *lastr = NULL;
        int runs = 0, rep = 0, quiet = 0, fail = 0;
        cJSON_ArrayForEach(r, hist) {
            const char *res = jstr(r, "result");
            if (!res || !strcmp(res, "started")) continue;
            runs++; lastr = r;
            rep += !strcmp(res, "reported"); quiet += !strcmp(res, "nothing to report"); fail += !strcmp(res, "failed");
        }
        if (lastr) {
            when_text((time_t)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(lastr, "at")), last, 40);
            _snwprintf(line, 599, L"last: %ls (%hs)  \x00B7  %d run%ls: %d reported, %d with nothing to report, %d failed", last, jstr(lastr, "result"),
                       runs, runs == 1 ? L"" : L"s", rep, quiet, fail);
        } else wcscpy(line, L"not run yet");
        RECT r3 = d->rcItem; r3.left += S(14); r3.top += S(46); r3.bottom = r3.top + S(20);
        draw_text(d->hDC, line, &r3, g_small_font, fail ? C_ATTENTION : C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        free(wn); free(ws); free(wf);
        return TRUE;
    }
    case WM_COMMAND: {
        int i = (int)SendMessageW(g_auto_list, LB_GETCURSEL, 0, 0);
        if (((HWND)lp == g_auto_list && HIWORD(wp) == LBN_DBLCLK) || LOWORD(wp) == AB_RUN) {
            if (i >= 0 && i < g_nautos) { autos_run(&g_autos[i]); save_index(); InvalidateRect(g_auto_list, NULL, FALSE); }
        } else if (LOWORD(wp) == AB_EDIT) { wchar_t p[MAX_PATH]; autos_path(p); ShellExecuteW(g_hwnd, L"open", p, NULL, NULL, SW_SHOWNORMAL); }
        else if (LOWORD(wp) == AB_REFRESH) { autos_load(); SendMessageW(g_auto_list, LB_RESETCONTENT, 0, 0); for (int k = 0; k < g_nautos; k++) SendMessageW(g_auto_list, LB_ADDSTRING, 0, (LPARAM)L""); if (g_nautos) SendMessageW(g_auto_list, LB_SETCURSEL, 0, 0); }
        return 0;
    }
    case WM_ACTIVATE: if (LOWORD(wp) != WA_INACTIVE) SetFocus(g_auto_list); return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_autowin = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static LRESULT CALLBACK auto_list_keys(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)   /* Enter: run it */
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { SendMessageW(g_autowin, WM_COMMAND, AB_RUN, 0); return 0; }
    if (msg == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
    return DefSubclassProc(h, msg, wp, lp);
}

static void cmd_autos_run(Thread *t)
{
    (void)t;
    autos_load();
    if (!g_autowin) {
        WNDCLASSEXW wc = { 0 };
        wc.cbSize = sizeof wc; wc.lpfnWndProc = auto_proc; wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW); wc.lpszClassName = L"C3Automations";
        RegisterClassExW(&wc);
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_autowin = CreateWindowExW(0, L"C3Automations", L"Automations", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(70), pr.top + S(70), S(900), S(420),
                                    g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_autowin);
        static const wchar_t *labels[3] = { L"Run now", L"Edit automations.md", L"Refresh" };
        for (int k = 0; k < 3; k++) {
            HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_autowin, (HMENU)(INT_PTR)(AB_RUN + k), GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(b, button_proc, 95 + k, 0);
        }
        g_auto_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
                                      0, 0, 10, 10, g_autowin, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_auto_list, L"Automations", auto_acc_item);
        dark_control(g_auto_list);
        SetWindowSubclass(g_auto_list, auto_list_keys, 99, 0);
        RECT rc;
        GetClientRect(g_autowin, &rc);
        SendMessageW(g_autowin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
    }
    SendMessageW(g_autowin, WM_COMMAND, AB_REFRESH, 0);
    ShowWindow(g_autowin, SW_SHOWNORMAL);
    SetForegroundWindow(g_autowin);
    SetFocus(g_auto_list);
}
CMD(k_cmd_autos, 54, L"Automations\x2026", L"scheduled recipes and prompts: when they run next, how their last runs went; run one now", NULL, NULL, NULL, NULL, cmd_autos_run)

static BOOL auto_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): an automation, its schedule, its last run */
{
    (void)h;
    if (i < 0 || i >= g_nautos) return FALSE;
    const Automation *a = &g_autos[i];
    wchar_t next[40];
    when_text(a->enabled ? next_due(a->schedule, time(NULL)) : 0, next, 40);
    _snwprintf(o->name, 399, L"%ls%ls", WT(a->name), a->enabled ? L"" : L", off");
    _snwprintf(o->desc, 399, L"%ls; %ls; %hs; next: %ls", a->schedule[0] ? WT(a->schedule) : L"no schedule", a->folder[0] ? WT(a->folder) : L"no folder", a->agent[0] ? a->agent : "claude", next);
    return TRUE;
}
