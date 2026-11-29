/* c3code: features/ext_import_ui.c. Codex takes on Claude Code's setup (roadmap 69a): "Set Codex up like Claude
 * Code..." in the command palette asks a Codex session what it finds of Claude Code's (this project's folder and your
 * home: externalAgentConfig/detect) and lists it, each with what it is and where, all chosen but past conversations;
 * Space chooses or leaves one, Enter (or "Bring them over") brings the chosen ones over (externalAgentConfig/import), and
 * how it went, kind by kind, is said in the thread (work/ext_import). Nothing is brought over unasked. */
#include "app/c3.h"
#include "ui/commands.h"
#include "work/ext_import.h"

static HWND g_eiw, g_eil;
static int g_ei_thread;
static char *g_ei_found;   /* detect's result, as Codex said it: the items chosen go back as they are */
static EiItem g_ei[EI_MAX];
static int g_nei;

static void ei_close(void) { if (g_eiw) DestroyWindow(g_eiw); }

static BOOL ei_names(HWND h, int i, AccItem *o)   /* each item, for a screen reader: what it is, and whether it's chosen */
{
    LRESULT L = SendMessageW(h, LB_GETTEXTLEN, (WPARAM)i, 0);
    if (L < 0 || L >= 400) { o->name[0] = 0; return FALSE; }
    SendMessageW(h, LB_GETTEXT, (WPARAM)i, (LPARAM)o->name);
    wcscpy(o->action, L"Choose or leave");
    return TRUE;
}

static void ei_bring(void)
{
    Thread *t = thread_by_id(g_ei_thread);
    for (int i = 0; i < g_nei; i++) g_ei[i].chosen = SendMessageW(g_eil, LB_GETSEL, (WPARAM)i, 0) > 0;
    char *p = ei_import_params(g_ei_found, g_ei, g_nei);
    if (!t || !p) { if (t) log_c3(t, "info", "Nothing was chosen, so nothing was brought over."); free(p); ei_close(); return; }
    if (turn_ext_import(&t->tn, p)) log_c3(t, "info", "Codex is bringing Claude Code's setup over\xE2\x80\xA6");
    else log_c3(t, "info", "Codex's session isn't running: send a message first, then set it up.");
    free(p);
    ei_close();
}

static LRESULT CALLBACK eil_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { ei_bring(); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { ei_close(); return 0; }
    if (msg == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
    return DefSubclassProc(h, msg, wp, lp);
}

static LRESULT CALLBACK eiw_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) { ei_bring(); return 0; }
        if (LOWORD(wp) == IDCANCEL) { ei_close(); return 0; }
        break;
    case WM_CTLCOLORSTATIC: SetTextColor((HDC)wp, C_TEXT); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;   /* (the label, in the window's own colours) */
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_eiw = g_eil = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void ei_open(Thread *t)
{
    WNDCLASSEXW wc = { 0 };
    if (!GetClassInfoExW(GetModuleHandleW(NULL), L"C3ExtImport", &wc)) {
        memset(&wc, 0, sizeof wc);
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = eiw_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(C_BG);
        wc.lpszClassName = L"C3ExtImport";
        RegisterClassExW(&wc);
    }
    ei_close();
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int lh = S(24) * (g_nei < 4 ? 4 : g_nei > 12 ? 12 : g_nei) + S(8);
    g_eiw = CreateWindowExW(0, L"C3ExtImport", L"Set Codex up like Claude Code", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
                            pr.left + S(120), pr.top + S(90), S(760), lh + S(130), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_eiw);
    HWND lab = CreateWindowExW(0, L"STATIC", L"What Codex found of Claude Code's setup. Space chooses or leaves one; Enter brings the chosen ones over.",
                               WS_CHILD | WS_VISIBLE, S(12), S(10), S(730), S(36), g_eiw, NULL, GetModuleHandleW(NULL), NULL);
    g_eil = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_MULTIPLESEL | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY,
                            S(12), S(50), S(730), lh, g_eiw, NULL, GetModuleHandleW(NULL), NULL);
    HWND ok = CreateWindowExW(0, L"BUTTON", L"Bring them over", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, S(470), lh + S(62), S(160), S(32), g_eiw, (HMENU)IDOK, GetModuleHandleW(NULL), NULL);
    HWND no = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, S(642), lh + S(62), S(100), S(32), g_eiw, (HMENU)IDCANCEL, GetModuleHandleW(NULL), NULL);
    HWND all[] = { lab, g_eil, ok, no };
    for (int i = 0; i < 4; i++) SendMessageW(all[i], WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    for (int i = 0; i < g_nei; i++) {
        wchar_t *w = utf8_to_wide(g_ei[i].label);
        SendMessageW(g_eil, LB_ADDSTRING, 0, (LPARAM)(w ? w : L""));
        free(w);
        SendMessageW(g_eil, LB_SETSEL, g_ei[i].chosen, i);
    }
    acc_list(g_eil, L"What to bring over to Codex", ei_names);
    SetWindowSubclass(g_eil, eil_proc, 1, 0);
    g_ei_thread = t->id;
    ShowWindow(g_eiw, SW_SHOWNORMAL);
    SetForegroundWindow(g_eiw);
    SetFocus(g_eil);
}

static void ei_show(void *thread, int what, int ok, const char *json)
{
    Thread *t = thread;
    char m[2000];
    if (what == EXT_FOUND) {
        if (!ok) { snprintf(m, sizeof m, "Codex couldn't say what it finds of Claude Code's setup (%.400s).", json ? json : "no answer"); log_c3(t, "error", m); return; }
        g_nei = ei_parse(json, g_ei, EI_MAX);
        if (!g_nei) { log_c3(t, "info", "Codex found nothing of Claude Code's setup to bring over, here or in your home."); return; }
        free(g_ei_found);
        g_ei_found = xstrdup(json);
        ei_open(t);
    } else if (what == EXT_STARTED) {
        if (!ok) { snprintf(m, sizeof m, "Codex couldn't start bringing Claude Code's setup over (%.400s).", json ? json : "no answer"); log_c3(t, "error", m); }
    } else if (what == EXT_DONE) {
        ei_result_words(json, 1, m, sizeof m);
        log_c3(t, "info", m);
        acc_announce_a(m);
    }
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

static BOOL when_codex(Thread *t) { return t && t->provider == PROV_CODEX; }
static void run_detect(Thread *t)
{
    if (!t->session.agent.running || !turn_ext_detect(&t->tn)) log_c3(t, "info", "Codex's session isn't running: send a message first, then set it up.");
    else log_c3(t, "info", "Asking Codex what it finds of Claude Code's setup\xE2\x80\xA6");
}
CMD(k_cmd_ext_import, 105, L"Set Codex up like Claude Code\x2026", L"Codex brings over what you choose of Claude Code's: CLAUDE.md, skills, MCP servers, hooks, commands...", NULL, NULL, NULL, when_codex, run_detect)

__attribute__((constructor)) static void ext_import_register(void) { g_ext_import_show = ei_show; }
