/* c3code tests: what a screen reader would read (roadmap 30). From another process, as Narrator and NVDA do, it asks
 * c3code's windows for their accessible objects (Active Accessibility) and writes them as JSON.
 *   acc_probe OUT.json                      everything: the windows c3code draws, the named controls, the announcer
 *   acc_probe OUT.json do CLASS NAME        and first, the default action of CLASS's item named NAME (a prefix)  */
#define COBJMACROS
#include <windows.h>
#include <oleacc.h>
#include <stdio.h>
#include <wchar.h>

static const GUID kIA = { 0x618736e0, 0x3c3d, 0x11cf, { 0x81, 0x0c, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
static FILE *g_out;
static int g_first_win = 1;

static void js(const wchar_t *s)   /* a JSON string, UTF-8 */
{
    fputc('"', g_out);
    for (; s && *s; s++) {
        unsigned c = *s;
        if (c == '"' || c == '\\') fprintf(g_out, "\\%c", (char)c);
        else if (c < 0x20) fprintf(g_out, "\\u%04x", c);
        else if (c < 0x80) fputc((int)c, g_out);
        else { char u[8]; int n = WideCharToMultiByte(CP_UTF8, 0, s, 1, u, sizeof u, NULL, NULL); fwrite(u, 1, (size_t)n, g_out); }
    }
    fputc('"', g_out);
}

static void prop(IAccessible *a, long kid, int which, wchar_t *o, size_t cap)
{
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_I4;
    v.lVal = kid;
    BSTR b = NULL;
    HRESULT hr = which == 0 ? IAccessible_get_accName(a, v, &b) : which == 1 ? IAccessible_get_accDescription(a, v, &b) : which == 2 ? IAccessible_get_accValue(a, v, &b)
               : which == 3 ? IAccessible_get_accDefaultAction(a, v, &b) : IAccessible_get_accKeyboardShortcut(a, v, &b);
    o[0] = 0;
    if (hr == S_OK && b) { wcsncpy(o, b, cap - 1); o[cap - 1] = 0; }
    SysFreeString(b);
}

static long num(IAccessible *a, long kid, int state)
{
    VARIANT v, r;
    VariantInit(&v);
    VariantInit(&r);
    v.vt = VT_I4;
    v.lVal = kid;
    HRESULT hr = state ? IAccessible_get_accState(a, v, &r) : IAccessible_get_accRole(a, v, &r);
    return hr == S_OK && r.vt == VT_I4 ? r.lVal : -1;
}

static void dump_one(const wchar_t *what, HWND h)
{
    IAccessible *a = NULL;
    if (!h || AccessibleObjectFromWindow(h, (DWORD)OBJID_CLIENT, &kIA, (void **)&a) != S_OK || !a) return;
    wchar_t s[600], cls[80];
    GetClassNameW(h, cls, 80);
    fprintf(g_out, "%s\n  ", g_first_win ? "" : ",");
    g_first_win = 0;
    js(what);
    fprintf(g_out, ": {\"class\": ");
    js(cls);
    prop(a, CHILDID_SELF, 0, s, 600);
    fprintf(g_out, ", \"name\": ");
    js(s);
    fprintf(g_out, ", \"role\": %ld, \"state\": %ld, \"visible\": %d", num(a, CHILDID_SELF, 0), num(a, CHILDID_SELF, 1), IsWindowVisible(h) ? 1 : 0);
    prop(a, CHILDID_SELF, 1, s, 600);
    fprintf(g_out, ", \"desc\": ");
    js(s);
    VARIANT f;
    VariantInit(&f);
    fprintf(g_out, ", \"focus\": %ld", IAccessible_get_accFocus(a, &f) == S_OK && f.vt == VT_I4 ? f.lVal : -1);
    VariantInit(&f);
    fprintf(g_out, ", \"selection\": %ld", IAccessible_get_accSelection(a, &f) == S_OK && f.vt == VT_I4 ? f.lVal : -1);
    long n = 0;
    IAccessible_get_accChildCount(a, &n);
    fprintf(g_out, ", \"items\": [");
    int first = 1;
    for (long k = 1; k <= n && n < 400; k++) {
        VARIANT v;
        VariantInit(&v);
        v.vt = VT_I4;
        v.lVal = k;
        IDispatch *d = NULL;
        if (IAccessible_get_accChild(a, v, &d) == S_OK && d) { IDispatch_Release(d); continue; }   /* (a child window: listed on its own) */
        fprintf(g_out, "%s{\"name\": ", first ? "" : ", ");
        first = 0;
        prop(a, k, 0, s, 600); js(s);
        fprintf(g_out, ", \"desc\": "); prop(a, k, 1, s, 600); js(s);
        fprintf(g_out, ", \"value\": "); prop(a, k, 2, s, 600); js(s);
        fprintf(g_out, ", \"action\": "); prop(a, k, 3, s, 600); js(s);
        fprintf(g_out, ", \"keys\": "); prop(a, k, 4, s, 600); js(s);
        fprintf(g_out, ", \"role\": %ld, \"state\": %ld}", num(a, k, 0), num(a, k, 1));
    }
    fprintf(g_out, "]}");
    IAccessible_Release(a);
}

static HWND g_main;
static BOOL CALLBACK each_child(HWND h, LPARAM lp)
{
    (void)lp;
    wchar_t cls[80], key[120];
    GetClassNameW(h, cls, 80);
    if (!IsWindowVisible(h) && wcscmp(cls, L"C3Announce")) return TRUE;
    static int n;
    if (!wcscmp(cls, L"C3Sidebar")) dump_one(L"sidebar", h);
    else if (!wcscmp(cls, L"C3Tabs")) dump_one(L"tabs", h);
    else if (!wcscmp(cls, L"C3Announce")) dump_one(L"announcer", h);
    else if (!wcscmp(cls, L"C3Status")) dump_one(L"status", h);   /* the status line (roadmap 66a) */
    else if (!_wcsicmp(cls, L"RICHEDIT50W")) {   /* the conversation, and its text as drawn (roadmap 106: what a result says) */
        dump_one(L"conversation", h);
        static wchar_t tx[16384];
        tx[0] = 0;
        SendMessageW(h, WM_GETTEXT, 16384, (LPARAM)tx);
        fprintf(g_out, ",\n  ");
        js(L"conversation/value");
        fprintf(g_out, ": ");
        js(tx);
    }
    else if (!wcscmp(cls, L"Button") || !wcscmp(cls, L"Edit") || !wcscmp(cls, L"BUTTON") || !wcscmp(cls, L"EDIT")) { _snwprintf(key, 119, L"control %d", ++n); dump_one(key, h); }
    return TRUE;
}

static DWORD g_pid;
static wchar_t g_top_cls[80];
static BOOL CALLBACK each_list(HWND h, LPARAM lp)   /* a window's list boxes, by its class: "C3Inbox/list" */
{
    (void)lp;
    wchar_t cls[80], key[200];
    GetClassNameW(h, cls, 80);
    if (IsWindowVisible(h) && !_wcsicmp(cls, L"ListBox")) { _snwprintf(key, 199, L"%ls/list", g_top_cls); dump_one(key, h); }
    if (IsWindowVisible(h) && (!_wcsicmp(cls, L"Edit") || !_wcsicmp(cls, L"RICHEDIT50W"))) {   /* a window's text box, and its text: "C3TaskOutput/text" (roadmap 60a); a report's (58a) */
        _snwprintf(key, 199, L"%ls/text", g_top_cls);
        dump_one(key, h);
        static wchar_t tx[8192];
        tx[0] = 0;
        SendMessageW(h, WM_GETTEXT, 8192, (LPARAM)tx);   /* (across processes: GetWindowTextW gives only its caption) */
        fprintf(g_out, ",\n  ");
        _snwprintf(key, 199, L"%ls/text/value", g_top_cls);
        js(key);
        fprintf(g_out, ": ");
        js(tx);
    }
    return TRUE;
}
static BOOL CALLBACK each_top(HWND h, LPARAM lp)   /* c3code's other windows: the board, the inbox, the trace viewer... */
{
    (void)lp;
    DWORD pid = 0;
    wchar_t cls[80];
    GetWindowThreadProcessId(h, &pid);
    GetClassNameW(h, cls, 80);
    if (pid != g_pid || !IsWindowVisible(h) || wcsncmp(cls, L"C3", 2) || !wcscmp(cls, L"C3CodeMain") || !wcscmp(cls, L"C3Palette")) return TRUE;
    dump_one(cls, h);
    wcscpy(g_top_cls, cls);
    EnumChildWindows(h, each_list, 0);
    return TRUE;
}

static int do_action(const wchar_t *cls, const wchar_t *name)
{
    HWND h = !wcscmp(cls, L"C3Palette") ? FindWindowW(L"C3Palette", NULL) : FindWindowExW(g_main, NULL, cls, NULL);   /* (the palette: the one on screen) */
    IAccessible *a = NULL;
    if (!h || AccessibleObjectFromWindow(h, (DWORD)OBJID_CLIENT, &kIA, (void **)&a) != S_OK || !a) return 0;
    long n = 0;
    IAccessible_get_accChildCount(a, &n);
    for (long k = 1; k <= n; k++) {
        wchar_t s[600];
        prop(a, k, 0, s, 600);
        if (!wcsncmp(s, name, wcslen(name))) {
            VARIANT v;
            VariantInit(&v);
            v.vt = VT_I4;
            v.lVal = k;
            HRESULT hr = IAccessible_accDoDefaultAction(a, v);
            IAccessible_Release(a);
            return hr == S_OK;
        }
    }
    IAccessible_Release(a);
    return 0;
}

static DWORD g_only;   /* C3_PROBE_PID: that c3code's windows only (on a computer with its own c3code running too) */
static BOOL CALLBACK find_main(HWND h, LPARAM lp)
{
    wchar_t c[40];
    DWORD pid = 0;
    GetClassNameW(h, c, 40);
    GetWindowThreadProcessId(h, &pid);
    if (!wcscmp(c, L"C3CodeMain") && (!g_only || pid == g_only)) { *(HWND *)lp = h; return FALSE; }
    return TRUE;
}
static HWND main_window(void) { HWND h = NULL; EnumWindows(find_main, (LPARAM)&h); return h; }

int wmain(int argc, wchar_t **argv)
{
    wchar_t pe[24];
    if (GetEnvironmentVariableW(L"C3_PROBE_PID", pe, 24)) g_only = (DWORD)_wtoi(pe);
    if (argc < 2) return 2;
    CoInitialize(NULL);
    for (int i = 0; i < 40 && !g_main; i++) { g_main = main_window(); if (!g_main) Sleep(250); }
    if (!g_main) return 3;
    int did = -1;
    if (argc >= 5 && !wcscmp(argv[2], L"do")) { did = do_action(argv[3], argv[4]); Sleep(1200); }
    g_out = _wfopen(argv[1], L"wb");
    if (!g_out) return 4;
    fprintf(g_out, "{\"did\": %d,", did);
    g_first_win = 1;
    HWND pal = FindWindowW(L"C3Palette", NULL);
    if (pal && IsWindowVisible(pal)) dump_one(L"palette", pal);
    EnumChildWindows(g_main, each_child, 0);
    if (pal && IsWindowVisible(pal)) EnumChildWindows(pal, each_child, 0);
    GetWindowThreadProcessId(g_main, &g_pid);
    EnumWindows(each_top, 0);
    fprintf(g_out, "\n}\n");
    fclose(g_out);
    return 0;
}
