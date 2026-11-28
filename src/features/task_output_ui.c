/* c3code: features/task_output_ui.c. A background task's output (roadmap 60a): in the command palette, for the first of
 * Claude Code's background tasks running in this thread, "Show the output of X" opens a window with the end of what it
 * wrote (Claude Code's get_task_output: the last 8 KiB), asked again every few seconds while it runs, and once more when
 * it ends. engine/turn does the asking; this shows the answers. */
#include "app/c3.h"
#include "ui/commands.h"
#include "ui/accessible.h"

static HWND g_tow, g_tow_edit;
static HFONT g_tow_font;
static int g_tow_thread, g_tow_final;   /* the thread's id; the last ask (it ended) */
static char g_tow_task[64], g_tow_desc[200];

static const AtTask *find_task(const Thread *t, const char *id)
{
    for (int k = 0; t && k < t->tn.tasks.n; k++) if (!strcmp(t->tn.tasks.t[k].id, id)) return &t->tn.tasks.t[k];
    return NULL;
}

static const AtTask *first_running(const Thread *t)
{
    for (int k = 0; t && k < t->tn.tasks.n; k++) if (t->tn.tasks.t[k].background && t->tn.tasks.t[k].state == AT_RUNNING) return &t->tn.tasks.t[k];
    return NULL;
}

static void set_title(BOOL ended)
{
    wchar_t *d = utf8_to_wide(g_tow_desc), title[300];
    _snwprintf(title, 299, L"Output of %ls%ls \x2014 c3code", d ? d : L"a background task", ended ? L" (ended)" : L"");
    title[299] = 0;
    SetWindowTextW(g_tow, title);
    free(d);
}

static void show_output(void *thread, const char *task, int ok, const char *text, long long total, int truncated)
{
    Thread *t = thread;
    if (!g_tow || !t || t->id != g_tow_thread || strcmp(task, g_tow_task)) return;
    size_t n = strlen(text), cap = n * 2 + 400;
    char *b = malloc(cap);
    if (!b) return;
    size_t k = 0;
    if (!ok) k += (size_t)snprintf(b, cap, "Claude Code couldn't show it: %s", text);
    else {
        if (truncated) k += (size_t)snprintf(b, cap, "(The end of it: the last %u KB of %lld KB.)\r\n\r\n", 8u, (total + 1023) / 1024);
        else if (!n) k += (size_t)snprintf(b, cap, "(Nothing yet.)");
        for (size_t i = 0; i < n && k + 3 < cap; i++) { if (text[i] == '\n' && (i == 0 || text[i - 1] != '\r')) b[k++] = '\r'; b[k++] = text[i]; }
    }
    b[k] = 0;
    wchar_t *w = utf8_to_wide(b);
    free(b);
    if (!w) return;
    SetWindowTextW(g_tow_edit, w);
    SendMessageW(g_tow_edit, EM_SETSEL, (WPARAM)wcslen(w), (LPARAM)wcslen(w));
    SendMessageW(g_tow_edit, EM_SCROLLCARET, 0, 0);
    free(w);
    if (g_tow_final) { KillTimer(g_tow, 1); set_title(TRUE); }
}

static void ask(void)
{
    Thread *t = thread_by_id(g_tow_thread);
    if (!t || !t->session.agent.running) { KillTimer(g_tow, 1); set_title(TRUE); return; }
    const AtTask *a = find_task(t, g_tow_task);
    if (!a || a->state != AT_RUNNING) g_tow_final = 1;   /* it ended: once more, for its last words */
    turn_task_output(&t->tn, g_tow_task);
}

static LRESULT CALLBACK tow_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER: if (wp == 1) ask(); return 0;
    case WM_SIZE: { RECT rc; GetClientRect(h, &rc); MoveWindow(g_tow_edit, S(8), S(8), rc.right - S(16), rc.bottom - S(16), TRUE); return 0; }
    case WM_KEYDOWN: if (wp == VK_ESCAPE) { DestroyWindow(h); return 0; } break;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); g_tow = g_tow_edit = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static LRESULT CALLBACK edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { DestroyWindow(GetParent(h)); return 0; }
    return DefSubclassProc(h, msg, wp, lp);
}

static void open_for(Thread *t, const AtTask *a)
{
    if (!g_tow) {
        WNDCLASSEXW wc = { 0 };
        if (!GetClassInfoExW(GetModuleHandleW(NULL), L"C3TaskOutput", &wc)) {
            memset(&wc, 0, sizeof wc);
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = tow_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hbrBackground = CreateSolidBrush(C_BG);
            wc.lpszClassName = L"C3TaskOutput";
            RegisterClassExW(&wc);
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_tow = CreateWindowExW(0, L"C3TaskOutput", L"", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(120), pr.top + S(90), S(760), S(480), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_tow);
        g_tow_edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, 0, 10, 10, g_tow, NULL, GetModuleHandleW(NULL), NULL);
        if (!g_tow_font) g_tow_font = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, g_mono_face[0] ? g_mono_face : L"Consolas");
        SendMessageW(g_tow_edit, WM_SETFONT, (WPARAM)g_tow_font, TRUE);
        SetWindowSubclass(g_tow_edit, edit_proc, 1, 0);
        acc_label(g_tow_edit, L"Its output", NULL);
        RECT rc;
        GetClientRect(g_tow, &rc);
        MoveWindow(g_tow_edit, S(8), S(8), rc.right - S(16), rc.bottom - S(16), FALSE);
    }
    g_tow_thread = t->id;
    g_tow_final = 0;
    snprintf(g_tow_task, sizeof g_tow_task, "%s", a->id);
    snprintf(g_tow_desc, sizeof g_tow_desc, "%s", a->desc[0] ? a->desc : a->id);
    set_title(FALSE);
    SetWindowTextW(g_tow_edit, L"Asking Claude Code\x2026");
    turn_task_output(&t->tn, g_tow_task);
    SetTimer(g_tow, 1, 3000, NULL);   /* again while it runs */
    ShowWindow(g_tow, SW_SHOWNORMAL);
    SetForegroundWindow(g_tow);
    SetFocus(g_tow_edit);
}

static BOOL when_out(Thread *t) { return t && t->provider == PROV_CLAUDE && t->session.agent.running && first_running(t) != NULL; }
static const wchar_t *label_out(Thread *t)
{
    static wchar_t b[260];
    const AtTask *a = first_running(t);
    wchar_t *w = utf8_to_wide(a ? a->desc : "");
    _snwprintf(b, 259, L"Show the output of %ls", w ? w : L"");
    b[259] = 0;
    free(w);
    return b;
}
static void run_out(Thread *t) { const AtTask *a = first_running(t); if (a) open_for(t, a); }

CMD(k_cmd_task_output, 67, L"Show a background task's output", L"the end of what it wrote, as it runs", NULL, label_out, NULL, when_out, run_out)

__attribute__((constructor)) static void task_output_register(void) { g_task_output_show = show_output; }
