#include "app/c3.h"

/* this file's own functions */
static void cmd_prev_run(Thread *t);
static const wchar_t *cmd_focus_label(Thread *t);
static void cmd_focus_run(Thread *t);
static void cmd_cheat_run(Thread *t);

/* c3code: ui/quick_wins.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- quick wins: cheat sheet, previous thread, focus mode, tooltips, renaming tabs ---------- */

static char *help_right_now(void)   /* every command that applies to the current thread, with what it does and its key */
{
    size_t cap = 16384, len = 0;
    char *m = malloc(cap);
    len += (size_t)snprintf(m, cap, "## Right now you can\n\n");
    for (int i = 0; i < cmd_count(); i++) {
        const Command *c = cmd_at(i);
        if (!c || (c->when && !c->when(g_cur)) || (c->when_ctx && !c->when_ctx(g_cur, c->ctx))) continue;
        const wchar_t *lab = c->label_fn ? c->label_fn(g_cur) : c->label, *sub = c->sub_fn ? c->sub_fn(g_cur) : c->sub;
        if (!lab || !*lab) continue;
        const char *bound = keymap_desktop_key_for(c);   /* your keys.json's, if it gave it one */
        char *l8 = wide_to_utf8(lab), *s8 = sub ? wide_to_utf8(sub) : NULL, *k8 = bound ? xstrdup(bound) : c->key ? wide_to_utf8(c->key) : NULL;
        if (len + 600 < cap) len += (size_t)snprintf(m + len, cap - len, "- **%s**%s%s%s%s%s\n", l8 ? l8 : "", s8 && *s8 ? ": " : "", s8 ? s8 : "", k8 ? " (" : "", k8 ? k8 : "", k8 ? ")" : "");
        free(l8); free(s8); free(k8);
    }
    len += (size_t)snprintf(m + len, cap - len, "\nCtrl+K finds any of these by name.\n\n---\n\n");
    return m;
}

static const char *k_cheatsheet =
    "# Keyboard shortcuts\n\n"
    "| Threads and tabs | |\n|---|---|\n"
    "| New thread | Ctrl+N |\n| New thread like this one | Ctrl+Shift+N |\n| Close tab | Ctrl+W |\n| Reopen closed tab | Ctrl+Shift+T |\n"
    "| Next / previous tab | Ctrl+Tab / Ctrl+Shift+Tab |\n| Go to tab 1-8, last tab | Ctrl+1 ... Ctrl+8, Ctrl+9 |\n"
    "| Back to the previous thread | Ctrl+` |\n| Next thread that needs you | Ctrl+J |\n| Filter / search threads | Ctrl+P |\n"
    "| Split view | Ctrl+\\\\ |\n| Focus mode (hide sidebar and tabs) | F11 |\n\n"
    "| Commands and search | |\n|---|---|\n"
    "| Command palette | Ctrl+K |\n| Search your past messages | Ctrl+R |\n| Find in the transcript | Ctrl+F, then F3 / Shift+F3 |\n"
    "| Bookmarks in this thread | Ctrl+B |\n| The board (backlog to done) | Ctrl+Shift+B |\n| Approval inbox | Ctrl+Shift+A |\n| Sharpen the prompt in the message box | Ctrl+Shift+S |\n| Jump between your messages | Alt+Up / Alt+Down |\n\n"
    "| The message box | |\n|---|---|\n"
    "| Send | Enter |\n| New line | Shift+Enter |\n| Stop the turn (and pause the queue) | Esc |\n| Previous messages | Up / Down (empty box) |\n"
    "| Saved prompts | / |\n| Mention a file | @ |\n| Run a command | !command |\n| Start a background process | &command |\n"
    "| Paste an image | Ctrl+V |\n\n"
    "| Agent, model, approvals | |\n|---|---|\n"
    "| Model menu / mode menu | Ctrl+M / Ctrl+Shift+M |\n| Approve / always / deny | Alt+A / Alt+Y / Alt+D |\n| Skip a question | Alt+S |\n"
    "| Show or hide reasoning | Ctrl+Shift+R |\n\n"
    "| View | |\n|---|---|\n"
    "| Zoom in / out / reset | Ctrl+= / Ctrl+- / Ctrl+0 (or Ctrl+wheel) |\n| This list | F1 or Ctrl+/ |\n";

static HWND g_cheatwin, g_cheatedit;
void cheatsheet_open(void)
{
    if (!g_cheatwin) {
        WNDCLASSEXW wc = { 0 };
        if (!GetClassInfoExW(GetModuleHandleW(NULL), L"C3Report", &wc)) {
            memset(&wc, 0, sizeof wc);
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = report_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            wc.lpszClassName = L"C3Report";
            RegisterClassExW(&wc);
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_cheatwin = CreateWindowExW(0, L"C3Report", L"Keyboard shortcuts \x2014 c3code", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                     pr.left + S(120), pr.top + S(50), S(640), S(780), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_cheatwin);
        g_cheatedit = CreateWindowExW(0, MSFTEDIT_CLASS, NULL, WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL |
                                      ES_NOOLEDRAGDROP, 0, 0, 10, 10, g_cheatwin, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_cheatedit, EM_SETBKGNDCOLOR, 0, C_BG);
        SendMessageW(g_cheatedit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(10), S(20)));
        dark_control(g_cheatedit);
        SetWindowSubclass(g_cheatedit, diffedit_proc, 1, 0);   /* Esc closes */
        RECT rc;
        GetClientRect(g_cheatwin, &rc);
        MoveWindow(g_cheatedit, S(12), S(8), rc.right - S(16), rc.bottom - S(12), FALSE);
        HWND keep = g_output;
        g_output = g_cheatedit;
        out_begin();
        SendMessageW(g_cheatedit, EM_SETZOOM, g_zoom, 100);
        char *now = help_right_now();   /* what can be done here, now: from the command registry, so it's never out of date */
        render_markdown(now, 0);
        free(now);
        render_markdown(k_cheatsheet, 0);
        g_out_at_bottom = FALSE;
        g_out_sel.cpMin = g_out_sel.cpMax = 0;
        out_end();
        SendMessageW(g_cheatedit, WM_VSCROLL, SB_TOP, 0);
        g_output = keep;
    }
    ShowWindow(g_cheatwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_cheatwin);
    SetFocus(g_cheatedit);
}

void focus_toggle(void)
{
    g_focus_mode = !g_focus_mode;
    layout();
    SetTimer(g_hwnd, TIMER_REFLOW, 250, NULL);   /* transcripts re-flow to the new width */
    if (g_focus_mode) {
        wcscpy(g_flash, L"Focus mode \x2014 F11 to bring back the sidebar and tabs");
        g_flash_tick = GetTickCount();
    }
    InvalidateRect(g_hwnd, NULL, TRUE);
}

void prev_thread(void)   /* Ctrl+` : back and forth between the last two threads */
{
    Thread *p = thread_by_id(g_prev_tid);
    if (!p || p == g_cur) { wcscpy(g_flash, L"No previous thread yet"); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); return; }
    if (p->archived || p->stashed) thread_set_flags(p, 0, 0);
    thread_select(p);
}

/* Hover tooltips: one tracking tooltip, shown after a short delay for whatever's under the mouse. */
void tip_hover(HWND src, const wchar_t *text)
{
    if (!text || !*text) {
        if (g_tip_text[0]) { g_tip_text[0] = 0; KillTimer(g_hwnd, TIMER_TIP); if (g_tip) SendMessageW(g_tip, TTM_TRACKACTIVATE, FALSE, 0); }
        return;
    }
    if (!wcscmp(text, g_tip_text) && g_tip_src == src) return;   /* same thing: nothing to do */
    wcsncpy(g_tip_text, text, 599);
    g_tip_text[599] = 0;
    g_tip_src = src;
    if (g_tip) SendMessageW(g_tip, TTM_TRACKACTIVATE, FALSE, 0);
    SetTimer(g_hwnd, TIMER_TIP, 550, NULL);
}

void tip_show_now(void)
{
    KillTimer(g_hwnd, TIMER_TIP);
    if (!g_tip_text[0]) return;
    if (!g_tip) {
        g_tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0, 0, g_hwnd, NULL,
                                GetModuleHandleW(NULL), NULL);
        TOOLINFOW ti = { 0 };
        ti.cbSize = sizeof ti;
        ti.uFlags = TTF_TRACK | TTF_ABSOLUTE;
        ti.hwnd = g_hwnd;
        ti.uId = 1;
        ti.lpszText = g_tip_text;
        SendMessageW(g_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
        SendMessageW(g_tip, TTM_SETMAXTIPWIDTH, 0, S(520));
    }
    TOOLINFOW ti = { 0 };
    ti.cbSize = sizeof ti;
    ti.hwnd = g_hwnd;
    ti.uId = 1;
    ti.lpszText = g_tip_text;
    SendMessageW(g_tip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
    POINT pt;
    GetCursorPos(&pt);
    SendMessageW(g_tip, TTM_TRACKPOSITION, 0, MAKELPARAM(pt.x + S(14), pt.y + S(20)));
    SendMessageW(g_tip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static void cmd_prev_run(Thread *t) { (void)t; prev_thread(); }
CMD(k_cmd_prev, 4, L"Back to the previous thread", NULL, L"Ctrl+`", NULL, NULL, NULL, cmd_prev_run)

static const wchar_t *cmd_focus_label(Thread *t) { (void)t; return g_focus_mode ? L"Leave focus mode" : L"Focus mode"; }
static void cmd_focus_run(Thread *t) { (void)t; focus_toggle(); }
CMD(k_cmd_focus, 5, NULL, L"hide the sidebar and tabs", L"F11", cmd_focus_label, NULL, NULL, cmd_focus_run)

static void cmd_cheat_run(Thread *t) { (void)t; cheatsheet_open(); }
CMD(k_cmd_cheat, 6, L"Keyboard shortcuts", NULL, L"F1", NULL, NULL, NULL, cmd_cheat_run)
