/* c3code tests: what a screen reader reads of the terminal (roadmap 34), through UI Automation, from another process,
 * as Narrator does. It finds c3code's terminal grid and writes, as JSON: its name and control type, and through the
 * text pattern the whole document, what's on screen, and from the caret its line, the line before, its word.
 *   uia_probe OUT.json          the terminal (c3code's open terminal window)
 *   uia_probe OUT.json tree     the main window, as UI Automation's control view has it: each element's name, control
 *                               type, class and (for a list's items) whether selected, to depth 6
 * C3_PROBE_PID: that c3code's windows only (on a computer with its own c3code running too). */
#define COBJMACROS
#include <windows.h>
#include <ole2.h>
#include <uiautomationclient.h>
#include <stdio.h>
#include <wchar.h>

static const GUID kCLSID_CUIAutomation = { 0xff48dba4, 0x60ef, 0x4201, { 0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e } };
static const GUID kIID_IUIAutomation = { 0x30cbe57d, 0xd9d0, 0x452a, { 0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee } };
static const GUID kIID_TextPattern = { 0x32eba289, 0x3583, 0x42c9, { 0x9c, 0x59, 0x3b, 0x6d, 0x9a, 0x1e, 0x9b, 0x6a } };
static FILE *g_out;

static void js(const wchar_t *s)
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
static void key(const char *k, int first) { fprintf(g_out, "%s\n  \"%s\": ", first ? "" : ",", k); }
static void range_text(const char *k, IUIAutomationTextRange *r)
{
    BSTR b = NULL;
    key(k, 0);
    if (r && IUIAutomationTextRange_GetText(r, -1, &b) == S_OK) js(b); else fputs("null", g_out);
    SysFreeString(b);
}

static HWND g_grid, g_main;
static DWORD g_only;
static BOOL CALLBACK each_top(HWND h, LPARAM lp)
{
    (void)lp;
    wchar_t c[64];
    DWORD pid = 0;
    GetClassNameW(h, c, 64);
    GetWindowThreadProcessId(h, &pid);
    if (g_only && pid != g_only) return TRUE;
    if (!wcscmp(c, L"C3Terminal") && IsWindowVisible(h)) g_grid = FindWindowExW(h, NULL, L"C3TermGrid", NULL);
    if (!wcscmp(c, L"C3CodeMain")) g_main = h;
    return TRUE;
}

static int g_nodes;
static void tree(IUIAutomation *ua, IUIAutomationTreeWalker *w, IUIAutomationElement *e, int depth)   /* (an element, then its children) */
{
    BSTR n = NULL, cls = NULL;
    CONTROLTYPEID ct = 0;
    IUIAutomationElement_get_CurrentName(e, &n);
    IUIAutomationElement_get_CurrentClassName(e, &cls);
    IUIAutomationElement_get_CurrentControlType(e, &ct);
    VARIANT sel;
    VariantInit(&sel);
    IUIAutomationElement_GetCurrentPropertyValue(e, 30079, &sel);   /* SelectionItem's IsSelected (when it has one) */
    fprintf(g_out, "%s\n    {\"depth\": %d, \"type\": %d, \"name\": ", g_nodes ? "," : "", depth, (int)ct);
    js(n);
    fprintf(g_out, ", \"class\": ");
    js(cls);
    if (sel.vt == VT_BOOL) fprintf(g_out, ", \"selected\": %s", sel.boolVal ? "true" : "false");
    fputs("}", g_out);
    SysFreeString(n);
    SysFreeString(cls);
    VariantClear(&sel);
    g_nodes++;
    if (depth >= 6 || g_nodes > 400) return;
    IUIAutomationElement *c = NULL;
    IUIAutomationTreeWalker_GetFirstChildElement(w, e, &c);
    while (c && g_nodes <= 400) {
        tree(ua, w, c, depth + 1);
        IUIAutomationElement *next = NULL;
        IUIAutomationTreeWalker_GetNextSiblingElement(w, c, &next);
        IUIAutomationElement_Release(c);
        c = next;
    }
    if (c) IUIAutomationElement_Release(c);
}

int wmain(int argc, wchar_t **argv)
{
    if (argc < 2) return 2;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    wchar_t pe[24];
    if (GetEnvironmentVariableW(L"C3_PROBE_PID", pe, 24)) g_only = (DWORD)_wtoi(pe);
    int want_tree = argc >= 3 && !wcscmp(argv[2], L"tree");
    for (int i = 0; i < 40 && !(want_tree ? g_main : g_grid); i++) { EnumWindows(each_top, 0); if (!(want_tree ? g_main : g_grid)) Sleep(250); }
    g_out = _wfopen(argv[1], L"wb");
    if (!g_out) return 4;
    if (want_tree) {   /* the main window, as a screen reader is given it */
        IUIAutomation *ua = NULL;
        IUIAutomationElement *root = NULL;
        IUIAutomationTreeWalker *w = NULL;
        HRESULT hr = CoCreateInstance(&kCLSID_CUIAutomation, NULL, CLSCTX_INPROC_SERVER, &kIID_IUIAutomation, (void **)&ua);
        fprintf(g_out, "{\"found\": %s, \"client\": \"%08lx\", \"tree\": [", g_main ? "true" : "false", (unsigned long)hr);
        if (ua && g_main && IUIAutomation_ElementFromHandle(ua, g_main, &root) == S_OK && IUIAutomation_get_ControlViewWalker(ua, &w) == S_OK) tree(ua, w, root, 0);
        fputs("\n]}\n", g_out);
        if (w) IUIAutomationTreeWalker_Release(w);
        if (root) IUIAutomationElement_Release(root);
        if (ua) IUIAutomation_Release(ua);
        fclose(g_out);
        return 0;
    }
    fputs("{", g_out);
    key("found", 1);
    fputs(g_grid ? "true" : "false", g_out);
    IUIAutomation *ua = NULL;
    HRESULT hr = CoCreateInstance(&kCLSID_CUIAutomation, NULL, CLSCTX_INPROC_SERVER, &kIID_IUIAutomation, (void **)&ua);
    key("client", 0);
    fprintf(g_out, "\"%08lx\"", (unsigned long)hr);
    IUIAutomationElement *el = NULL;
    if (ua && g_grid) hr = IUIAutomation_ElementFromHandle(ua, g_grid, &el);
    key("element", 0);
    fprintf(g_out, "\"%08lx\"", (unsigned long)hr);
    if (el) {
        BSTR n = NULL;
        CONTROLTYPEID ct = 0;
        IUIAutomationElement_get_CurrentName(el, &n);
        IUIAutomationElement_get_CurrentControlType(el, &ct);
        key("name", 0); js(n);
        SysFreeString(n);
        key("control_type", 0); fprintf(g_out, "%d", (int)ct);
        IUIAutomationTextPattern *tp = NULL;
        hr = IUIAutomationElement_GetCurrentPatternAs(el, 10014, &kIID_TextPattern, (void **)&tp);
        key("text_pattern", 0);
        fprintf(g_out, "\"%08lx\"", (unsigned long)hr);
        if (tp) {
            IUIAutomationTextRange *doc = NULL, *line = NULL, *prev = NULL, *word = NULL;
            IUIAutomationTextRangeArray *sel = NULL, *vis = NULL;
            IUIAutomationTextPattern_get_DocumentRange(tp, &doc);
            range_text("document", doc);
            IUIAutomationTextPattern_GetVisibleRanges(tp, &vis);
            IUIAutomationTextRange *v0 = NULL;
            if (vis) IUIAutomationTextRangeArray_GetElement(vis, 0, &v0);
            range_text("visible", v0);
            IUIAutomationTextPattern_GetSelection(tp, &sel);
            IUIAutomationTextRange *caret = NULL;
            if (sel) IUIAutomationTextRangeArray_GetElement(sel, 0, &caret);
            range_text("caret", caret);
            if (caret) {
                IUIAutomationTextRange_Clone(caret, &line);
                IUIAutomationTextRange_ExpandToEnclosingUnit(line, TextUnit_Line);
                range_text("caret_line", line);
                IUIAutomationTextRange_Clone(line, &prev);
                int moved = 0;
                IUIAutomationTextRange_Move(prev, TextUnit_Line, -1, &moved);
                range_text("line_before", prev);
                key("moved", 0); fprintf(g_out, "%d", moved);
                IUIAutomationTextRange_Clone(prev, &word);
                IUIAutomationTextRange_ExpandToEnclosingUnit(word, TextUnit_Word);
                range_text("its_first_word", word);
                IUIAutomationTextRange *w2 = NULL;
                IUIAutomationTextRange_Clone(word, &w2);
                IUIAutomationTextRange_Move(w2, TextUnit_Word, 1, &moved);
                range_text("its_second_word", w2);
                if (w2) IUIAutomationTextRange_Release(w2);
            }
            SAFEARRAY *rects = NULL;
            key("line_rects", 0);
            if (line && IUIAutomationTextRange_GetBoundingRectangles(line, &rects) == S_OK && rects) {
                LONG lo = 0, hi = -1;
                SafeArrayGetLBound(rects, 1, &lo);
                SafeArrayGetUBound(rects, 1, &hi);
                fprintf(g_out, "%ld", hi - lo + 1);
                SafeArrayDestroy(rects);
            } else fputs("-1", g_out);
            if (doc) IUIAutomationTextRange_Release(doc);
            if (line) IUIAutomationTextRange_Release(line);
            if (prev) IUIAutomationTextRange_Release(prev);
            if (word) IUIAutomationTextRange_Release(word);
            if (caret) IUIAutomationTextRange_Release(caret);
            if (v0) IUIAutomationTextRange_Release(v0);
            if (sel) IUIAutomationTextRangeArray_Release(sel);
            if (vis) IUIAutomationTextRangeArray_Release(vis);
            IUIAutomationTextPattern_Release(tp);
        }
        IUIAutomationElement_Release(el);
    }
    if (ua) IUIAutomation_Release(ua);
    fputs("\n}\n", g_out);
    fclose(g_out);
    return 0;
}
