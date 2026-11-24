/* c3code tests: the terminal's text for screen readers (roadmap 34), read in-process: c3code's own provider
 * (ui/uia_text.c) over the terminal's own source (ui/uia_vt.c) and screen (text/vt.c), fed what a file holds, driven
 * through ITextProvider and ITextRangeProvider as UI Automation drives them for a client. (Wine's UI Automation client
 * doesn't give the text pattern across processes; tests/uia_probe.c reads the rest from c3code itself.)
 *   uia_text_test SCREEN_FILE OUT.json */
#define COBJMACROS
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <uiautomationcore.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "ui/uia_text.h"
#include "ui/uia_vt.h"

static const GUID kIID_ITextProvider = { 0x3589c92c, 0x63f3, 0x4367, { 0x99, 0xbb, 0xad, 0xa6, 0x53, 0xb7, 0x7c, 0xf2 } };
static FILE *g_out;
static Vt *g_screen;
static Vt *get_vt(HWND h) { (void)h; return g_screen; }
static int g_cw = 8, g_ch = 16;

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
static int g_first = 1;
static void key(const char *k) { fprintf(g_out, "%s\n  \"%s\": ", g_first ? "" : ",", k); g_first = 0; }
static void text(const char *k, ITextRangeProvider *r)
{
    BSTR b = NULL;
    key(k);
    if (r && ITextRangeProvider_GetText(r, -1, &b) == S_OK) js(b); else fputs("null", g_out);
    SysFreeString(b);
}
static ITextRangeProvider *first_of(SAFEARRAY *a)
{
    ITextRangeProvider *r = NULL;
    LONG k = 0;
    if (a) { SafeArrayGetElement(a, &k, &r); SafeArrayDestroy(a); }   /* (GetElement AddRefs; Destroy releases the array's) */
    return r;
}

int wmain(int argc, wchar_t **argv)
{
    if (argc < 3) return 2;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    HWND h = CreateWindowExW(0, L"STATIC", L"grid", WS_POPUP, 100, 100, 640, 384, NULL, NULL, GetModuleHandleW(NULL), NULL);
    FILE *f = _wfopen(argv[1], L"rb");
    char buf[65536];
    size_t n = f ? fread(buf, 1, sizeof buf, f) : 0;
    if (f) fclose(f);
    g_screen = vt_new(80, 24, 2000);
    vt_feed(g_screen, buf, n);
    g_out = _wfopen(argv[2], L"wb");
    if (!g_out) return 4;
    fputs("{", g_out);
    key("window"); fputs(h ? "true" : "false", g_out);
    IRawElementProviderSimple *el = uia_text_provider(h, uia_vt_source(get_vt, &g_cw, &g_ch));
    VARIANT v;
    VariantInit(&v);
    IRawElementProviderSimple_GetPropertyValue(el, 30005, &v);
    key("name"); js(v.vt == VT_BSTR ? v.bstrVal : L"");
    VariantClear(&v);
    IRawElementProviderSimple_GetPropertyValue(el, 30003, &v);
    key("control_type"); fprintf(g_out, "%ld", v.vt == VT_I4 ? v.lVal : -1L);
    IUnknown *pat = NULL;
    ITextProvider *tp = NULL;
    IRawElementProviderSimple_GetPatternProvider(el, 10014, &pat);
    if (pat) { IUnknown_QueryInterface(pat, &kIID_ITextProvider, (void **)&tp); IUnknown_Release(pat); }
    key("text_pattern"); fputs(tp ? "true" : "false", g_out);
    if (tp) {
        ITextRangeProvider *doc = NULL, *vis = NULL, *caret = NULL, *line = NULL, *prev = NULL, *word = NULL, *w2 = NULL, *ch = NULL, *found = NULL;
        SAFEARRAY *a = NULL;
        ITextProvider_get_DocumentRange(tp, &doc);
        text("document", doc);
        ITextProvider_GetVisibleRanges(tp, &a);
        vis = first_of(a);
        text("visible", vis);
        a = NULL;
        ITextProvider_GetSelection(tp, &a);
        caret = first_of(a);
        text("caret", caret);
        int moved = 0;
        if (caret) {
            ITextRangeProvider_Clone(caret, &line);
            ITextRangeProvider_ExpandToEnclosingUnit(line, TextUnit_Line);
            text("caret_line", line);
            ITextRangeProvider_Clone(line, &prev);
            ITextRangeProvider_Move(prev, TextUnit_Line, -1, &moved);
            text("line_before", prev);
            key("moved"); fprintf(g_out, "%d", moved);
            ITextRangeProvider_Clone(prev, &word);
            ITextRangeProvider_ExpandToEnclosingUnit(word, TextUnit_Word);
            text("its_first_word", word);
            ITextRangeProvider_Clone(word, &w2);
            ITextRangeProvider_Move(w2, TextUnit_Word, 1, &moved);
            text("its_second_word", w2);
            ITextRangeProvider_Clone(caret, &ch);   /* back one character from the caret: the prompt's ">" */
            ITextRangeProvider_MoveEndpointByUnit(ch, TextPatternRangeEndpoint_Start, TextUnit_Character, -1, &moved);
            text("char_before_caret", ch);
            int cmp = 0;
            ITextRangeProvider_CompareEndpoints(ch, TextPatternRangeEndpoint_End, caret, TextPatternRangeEndpoint_Start, &cmp);
            key("ends_at_caret"); fputs(cmp == 0 ? "true" : "false", g_out);
            SAFEARRAY *rects = NULL;
            key("line_rects");
            if (ITextRangeProvider_GetBoundingRectangles(line, &rects) == S_OK && rects) {
                LONG lo = 0, hi = -1;
                double *d = NULL;
                SafeArrayGetLBound(rects, 1, &lo);
                SafeArrayGetUBound(rects, 1, &hi);
                SafeArrayAccessData(rects, (void **)&d);
                fprintf(g_out, "[");
                for (LONG k = 0; d && k <= hi - lo; k++) fprintf(g_out, "%s%g", k ? ", " : "", d[k]);
                fprintf(g_out, "]");
                SafeArrayUnaccessData(rects);
                SafeArrayDestroy(rects);
            } else fputs("null", g_out);
        }
        BSTR q = SysAllocString(L"WORKING TREE");
        if (doc) ITextRangeProvider_FindText(doc, q, FALSE, TRUE, &found);
        SysFreeString(q);
        text("found", found);
        int lines = 0;
        ITextRangeProvider *walk = NULL;
        if (doc) {   /* every line, from the top, as a screen reader's "next line" goes */
            ITextRangeProvider_Clone(doc, &walk);
            int m = 0;
            ITextRangeProvider_MoveEndpointByRange(walk, TextPatternRangeEndpoint_End, walk, TextPatternRangeEndpoint_Start);
            do { lines++; ITextRangeProvider_Move(walk, TextUnit_Line, 1, &m); } while (m == 1 && lines < 100);
        }
        key("lines_walked"); fprintf(g_out, "%d", lines);
        ITextRangeProvider *rs[] = { doc, vis, caret, line, prev, word, w2, ch, found, walk };
        for (size_t k = 0; k < sizeof rs / sizeof rs[0]; k++) if (rs[k]) ITextRangeProvider_Release(rs[k]);
        ITextProvider_Release(tp);
    }
    uia_text_destroyed(h);
    IRawElementProviderSimple_GetPropertyValue(el, 30005, &v);   /* the window's gone: "not available" */
    HRESULT gone = IRawElementProviderSimple_GetPropertyValue(el, 30005, &v);
    key("after_destroy"); fprintf(g_out, "\"%08lx\"", (unsigned long)gone);
    IRawElementProviderSimple_Release(el);
    fputs("\n}\n", g_out);
    fclose(g_out);
    return 0;
}
