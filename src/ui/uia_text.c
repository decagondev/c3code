/* c3code: ui/uia_text.c. Screen readers, the terminal (roadmap 34): see uia_text.h.
 * The document is the source's lines joined by "\n"; a range is two offsets in it, read again from the source on every
 * call (the terminal changes under it). Units: character, word, line (format: word; paragraph: line; page: document). */
#define COBJMACROS
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <uiautomationcore.h>
#include <wchar.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include "ui/uia_text.h"

static const GUID k_iid_simple = { 0xd6dd68d1, 0x86fd, 0x4332, { 0x86, 0x66, 0x9a, 0xbe, 0xde, 0xa2, 0xd2, 0x4c } };
static const GUID k_iid_text = { 0x3589c92c, 0x63f3, 0x4367, { 0x99, 0xbb, 0xad, 0xa6, 0x53, 0xb7, 0x7c, 0xf2 } };
static const GUID k_iid_range = { 0x5347ad7b, 0xc355, 0x46f8, { 0xaf, 0xf5, 0x90, 0x90, 0x33, 0x58, 0x2f, 0x63 } };
static const GUID k_iid_unknown = { 0x00000000, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

enum {   /* UIAutomationClient.h's, as numbers (mingw doesn't define them all) */
    K_ROOT_OBJECT_ID = -25, K_TEXT_PATTERN = 10014,
    K_CONTROL_TYPE = 30003, K_LOCALIZED_TYPE = 30004, K_NAME = 30005, K_HAS_FOCUS = 30008, K_FOCUSABLE = 30009, K_AUTOMATION_ID = 30011,
    K_IS_CONTROL = 30016, K_IS_CONTENT = 30017, K_TEXT_AVAILABLE = 30040, K_DOCUMENT = 50030,
    K_TEXT_SELECTION_CHANGED = 20014, K_TEXT_CHANGED = 20015
};
#define K_E_NOT_AVAILABLE ((HRESULT)0x80040201L)   /* UIA_E_ELEMENTNOTAVAILABLE */

/* uiautomationcore.dll, when first needed */
static LRESULT (WINAPI *p_return)(HWND, WPARAM, LPARAM, IRawElementProviderSimple *);
static HRESULT (WINAPI *p_host)(HWND, IRawElementProviderSimple **);
static HRESULT (WINAPI *p_raise)(IRawElementProviderSimple *, int);
static HRESULT (WINAPI *p_not_supported)(IUnknown **);
static BOOL (WINAPI *p_listening)(void);
static BOOL uia_load(void)
{
    static int tried;
    if (!tried) {
        tried = 1;
        HMODULE m = LoadLibraryW(L"uiautomationcore.dll");
        if (m) {
            p_return = (void *)GetProcAddress(m, "UiaReturnRawElementProvider");
            p_host = (void *)GetProcAddress(m, "UiaHostProviderFromHwnd");
            p_raise = (void *)GetProcAddress(m, "UiaRaiseAutomationEvent");
            p_not_supported = (void *)GetProcAddress(m, "UiaGetReservedNotSupportedValue");
            p_listening = (void *)GetProcAddress(m, "UiaClientsAreListening");
        }
    }
    return p_return && p_host;
}

/* ---------- the provider: the window's element, and its text pattern ---------- */
typedef struct Prov {
    IRawElementProviderSimple simple;
    ITextProvider text;
    LONG refs;
    HWND h;   /* NULL once the window is gone */
    const UiaTextSource *src;
} Prov;

#define MAX_PROVS 8
static Prov *g_provs[MAX_PROVS];
static Prov *prov_of(HWND h) { for (int i = 0; i < MAX_PROVS; i++) if (g_provs[i] && g_provs[i]->h == h) return g_provs[i]; return NULL; }

static Prov *from_simple(IRawElementProviderSimple *s) { return (Prov *)((char *)s - offsetof(Prov, simple)); }
static Prov *from_text(ITextProvider *t) { return (Prov *)((char *)t - offsetof(Prov, text)); }
static ULONG prov_addref(Prov *p) { return (ULONG)InterlockedIncrement(&p->refs); }
static ULONG prov_release(Prov *p) { LONG n = InterlockedDecrement(&p->refs); if (!n) free(p); return (ULONG)n; }
static BOOL alive(const Prov *p) { return p->h && IsWindow(p->h); }

/* the document now: the lines joined by "\n" (a new string), its length, and where each line starts */
typedef struct { wchar_t *s; int len, nlines, *start; } Doc;
static void doc_free(Doc *d) { free(d->s); free(d->start); memset(d, 0, sizeof *d); }
static BOOL doc_read(const Prov *p, Doc *d)
{
    memset(d, 0, sizeof *d);
    if (!alive(p)) return FALSE;
    int n = p->src->lines(p->h);
    if (n < 0) n = 0;
    int cap = 1024, len = 0;
    wchar_t *s = malloc((size_t)cap * sizeof *s), line[2048];
    int *st = malloc((size_t)(n + 1) * sizeof *st);
    if (!s || !st) { free(s); free(st); return FALSE; }
    for (int i = 0; i < n; i++) {
        int k = p->src->line(p->h, i, line, 2048);
        if (k < 0) k = 0;
        if (k > 2047) k = 2047;
        if (len + k + 2 > cap) {
            while (len + k + 2 > cap) cap *= 2;
            wchar_t *r = realloc(s, (size_t)cap * sizeof *s);
            if (!r) { free(s); free(st); return FALSE; }
            s = r;
        }
        st[i] = len;
        memcpy(s + len, line, (size_t)k * sizeof *s);
        len += k;
        if (i + 1 < n) s[len++] = L'\n';
    }
    st[n] = len;
    s[len] = 0;
    d->s = s; d->len = len; d->nlines = n; d->start = st;
    return TRUE;
}
static int doc_line_of(const Doc *d, int off)   /* the line an offset is in */
{
    int lo = 0, hi = d->nlines - 1;
    if (hi < 0) return 0;
    while (lo < hi) { int m = (lo + hi + 1) / 2; if (d->start[m] <= off) lo = m; else hi = m - 1; }
    return lo;
}
static int line_end(const Doc *d, int i) { return i + 1 < d->nlines ? d->start[i + 1] - 1 : d->len; }   /* before its "\n" */

/* ---------- ranges ---------- */
typedef struct { ITextRangeProvider iface; LONG refs; Prov *p; int a, b; } Range;
static const ITextRangeProviderVtbl k_range_vtbl;
static ITextRangeProvider *range_new(Prov *p, int a, int b)
{
    Range *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->iface.lpVtbl = (ITextRangeProviderVtbl *)&k_range_vtbl;
    r->refs = 1;
    r->p = p;
    prov_addref(p);
    r->a = a < b ? a : b;
    r->b = a < b ? b : a;
    return &r->iface;
}
static Range *R(ITextRangeProvider *i) { return (Range *)i; }
static void clamp(Range *r, int len) { if (r->a > len) r->a = len; if (r->b > len) r->b = len; if (r->a < 0) r->a = 0; if (r->b < r->a) r->b = r->a; }

static int is_blank(wchar_t c) { return c == L' ' || c == L'\t'; }
static int is_word(wchar_t c) { return c && !is_blank(c) && c != L'\n'; }
/* the start of the unit that holds off, and the start of the next one (the end of this one) */
static void unit_at(const Doc *d, int unit, int off, int *s, int *e)
{
    if (off > d->len) off = d->len;
    if (unit == TextUnit_Character) { *s = off; *e = off < d->len ? off + 1 : off; return; }
    if (unit == TextUnit_Word || unit == TextUnit_Format) {   /* a word and the blanks after it; a line break on its own */
        if (off >= d->len) { *s = *e = d->len; return; }
        int a = off, b;
        if (d->s[a] == L'\n') { *s = a; *e = a + 1; return; }
        if (is_word(d->s[a])) while (a > 0 && is_word(d->s[a - 1])) a--;
        else {
            while (a > 0 && is_blank(d->s[a - 1])) a--;
            if (a > 0 && is_word(d->s[a - 1])) { a--; while (a > 0 && is_word(d->s[a - 1])) a--; }   /* blanks belong to the word before */
        }
        b = a;
        while (b < d->len && is_word(d->s[b])) b++;
        while (b < d->len && is_blank(d->s[b])) b++;
        if (b == a) b = a + 1;
        *s = a; *e = b;
        return;
    }
    if (unit == TextUnit_Line || unit == TextUnit_Paragraph) {
        int i = doc_line_of(d, off);
        *s = d->nlines ? d->start[i] : 0;
        *e = i + 1 < d->nlines ? d->start[i + 1] : d->len;
        return;
    }
    *s = 0; *e = d->len;   /* page, document */
}
/* move an offset by count units (to the units' starts); how many it moved */
static int move_by(const Doc *d, int unit, int *off, int count, int to_end)   /* to_end: it may stop at the document's end (an endpoint may; a range moves to units' starts) */
{
    int moved = 0, o = *off, s, e;
    if (unit == TextUnit_Page || unit == TextUnit_Document) {
        if (count > 0 && o < d->len && to_end) { o = d->len; moved = 1; }
        else if (count < 0 && o > 0) { o = 0; moved = -1; }
        *off = o;
        return moved;
    }
    while (count > 0 && o < d->len) { unit_at(d, unit, o, &s, &e); if (e >= d->len && !to_end) break; o = e; moved++; count--; }
    while (count < 0 && o > 0) {
        unit_at(d, unit, o, &s, &e);
        if (s < o) o = s;
        else { unit_at(d, unit, o - 1, &s, &e); o = s; }
        moved--; count++;
    }
    *off = o;
    return moved;
}

static HRESULT STDMETHODCALLTYPE rg_qi(ITextRangeProvider *i, REFIID id, void **out)
{
    if (IsEqualGUID(id, &k_iid_range) || IsEqualGUID(id, &k_iid_unknown)) { *out = i; InterlockedIncrement(&R(i)->refs); return S_OK; }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE rg_addref(ITextRangeProvider *i) { return (ULONG)InterlockedIncrement(&R(i)->refs); }
static ULONG STDMETHODCALLTYPE rg_release(ITextRangeProvider *i)
{
    LONG n = InterlockedDecrement(&R(i)->refs);
    if (!n) { prov_release(R(i)->p); free(R(i)); }
    return (ULONG)n;
}
static HRESULT STDMETHODCALLTYPE rg_clone(ITextRangeProvider *i, ITextRangeProvider **o) { *o = range_new(R(i)->p, R(i)->a, R(i)->b); return *o ? S_OK : E_OUTOFMEMORY; }
static Range *ours(ITextRangeProvider *o) { return o && o->lpVtbl == &k_range_vtbl ? R(o) : NULL; }
static HRESULT STDMETHODCALLTYPE rg_compare(ITextRangeProvider *i, ITextRangeProvider *o, BOOL *ret)
{
    Range *x = ours(o);
    if (!x) return E_INVALIDARG;
    *ret = x->p == R(i)->p && x->a == R(i)->a && x->b == R(i)->b;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE rg_compare_ends(ITextRangeProvider *i, enum TextPatternRangeEndpoint e, ITextRangeProvider *o, enum TextPatternRangeEndpoint oe, int *ret)
{
    Range *x = ours(o);
    if (!x) return E_INVALIDARG;
    *ret = (e == TextPatternRangeEndpoint_Start ? R(i)->a : R(i)->b) - (oe == TextPatternRangeEndpoint_Start ? x->a : x->b);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE rg_expand(ITextRangeProvider *i, enum TextUnit unit)
{
    Doc d;
    if (!doc_read(R(i)->p, &d)) return K_E_NOT_AVAILABLE;
    clamp(R(i), d.len);
    int s, e;
    unit_at(&d, unit, R(i)->a, &s, &e);
    if (unit == TextUnit_Character && s == e && s > 0 && s == d.len) s--;   /* (at the very end: the last character) */
    R(i)->a = s;
    R(i)->b = e;
    doc_free(&d);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE rg_find_attr(ITextRangeProvider *i, TEXTATTRIBUTEID a, VARIANT v, BOOL back, ITextRangeProvider **o) { (void)i; (void)a; (void)v; (void)back; *o = NULL; return S_OK; }
static HRESULT STDMETHODCALLTYPE rg_find_text(ITextRangeProvider *i, BSTR text, BOOL back, BOOL nocase, ITextRangeProvider **o)
{
    *o = NULL;
    Doc d;
    if (!doc_read(R(i)->p, &d)) return K_E_NOT_AVAILABLE;
    clamp(R(i), d.len);
    int n = text ? (int)wcslen(text) : 0, hit = -1;
    for (int k = back ? R(i)->b - n : R(i)->a; n && (back ? k >= R(i)->a : k + n <= R(i)->b); k += back ? -1 : 1)
        if (!(nocase ? _wcsnicmp(d.s + k, text, (size_t)n) : wcsncmp(d.s + k, text, (size_t)n))) { hit = k; break; }
    if (hit >= 0) *o = range_new(R(i)->p, hit, hit + n);
    doc_free(&d);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE rg_attr(ITextRangeProvider *i, TEXTATTRIBUTEID a, VARIANT *v)
{
    (void)i; (void)a;
    VariantInit(v);
    IUnknown *ns = NULL;
    if (p_not_supported && p_not_supported(&ns) == S_OK && ns) { v->vt = VT_UNKNOWN; v->punkVal = ns; }   /* not one we give */
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE rg_rects(ITextRangeProvider *i, SAFEARRAY **out)
{
    Doc d;
    *out = NULL;
    if (!doc_read(R(i)->p, &d)) return K_E_NOT_AVAILABLE;
    clamp(R(i), d.len);
    int l0 = doc_line_of(&d, R(i)->a), l1 = doc_line_of(&d, R(i)->b > R(i)->a ? R(i)->b - 1 : R(i)->b), n = 0;
    double *v = malloc(sizeof(double) * 4 * (size_t)(l1 - l0 + 1));
    for (int l = l0; v && l <= l1 && R(i)->p->src->line_rect; l++) {
        int c0 = l == l0 ? R(i)->a - d.start[l] : 0, c1 = l == l1 ? (R(i)->b > R(i)->a ? R(i)->b - d.start[l] : c0) : line_end(&d, l) - d.start[l];
        RECT rc;
        if (!R(i)->p->src->line_rect(R(i)->p->h, l, c0, c1 > c0 ? c1 : c0 + 1, &rc)) continue;
        POINT tl = { rc.left, rc.top };
        ClientToScreen(R(i)->p->h, &tl);
        v[n * 4] = tl.x; v[n * 4 + 1] = tl.y; v[n * 4 + 2] = rc.right - rc.left; v[n * 4 + 3] = rc.bottom - rc.top;
        n++;
    }
    *out = SafeArrayCreateVector(VT_R8, 0, (ULONG)(n * 4));
    if (*out && n) { double *dst; if (SafeArrayAccessData(*out, (void **)&dst) == S_OK) { memcpy(dst, v, sizeof(double) * 4 * (size_t)n); SafeArrayUnaccessData(*out); } }
    free(v);
    doc_free(&d);
    return *out ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE rg_enclosing(ITextRangeProvider *i, IRawElementProviderSimple **o) { *o = &R(i)->p->simple; prov_addref(R(i)->p); return S_OK; }
static HRESULT STDMETHODCALLTYPE rg_text(ITextRangeProvider *i, int max, BSTR *o)
{
    Doc d;
    *o = NULL;
    if (!doc_read(R(i)->p, &d)) return K_E_NOT_AVAILABLE;
    clamp(R(i), d.len);
    int n = R(i)->b - R(i)->a;
    if (max >= 0 && n > max) n = max;
    *o = SysAllocStringLen(d.s + R(i)->a, (UINT)n);
    doc_free(&d);
    return *o ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE rg_move(ITextRangeProvider *i, enum TextUnit unit, int count, int *ret)
{
    Doc d;
    *ret = 0;
    if (!doc_read(R(i)->p, &d)) return K_E_NOT_AVAILABLE;
    clamp(R(i), d.len);
    int degenerate = R(i)->a == R(i)->b, s, e, o = R(i)->a;
    unit_at(&d, unit, o, &s, &e);
    o = s;   /* from the start of the unit it's in */
    if (count) *ret = move_by(&d, unit, &o, count, 0);
    if (count > 0 && *ret == 0) o = R(i)->a;
    R(i)->a = o;
    if (degenerate) R(i)->b = o;
    else { unit_at(&d, unit, o, &s, &e); R(i)->b = e; }
    doc_free(&d);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE rg_move_end(ITextRangeProvider *i, enum TextPatternRangeEndpoint ep, enum TextUnit unit, int count, int *ret)
{
    Doc d;
    *ret = 0;
    if (!doc_read(R(i)->p, &d)) return K_E_NOT_AVAILABLE;
    clamp(R(i), d.len);
    int o = ep == TextPatternRangeEndpoint_Start ? R(i)->a : R(i)->b;
    *ret = move_by(&d, unit, &o, count, 1);
    if (ep == TextPatternRangeEndpoint_Start) { R(i)->a = o; if (R(i)->b < o) R(i)->b = o; }
    else { R(i)->b = o; if (R(i)->a > o) R(i)->a = o; }
    doc_free(&d);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE rg_move_end_range(ITextRangeProvider *i, enum TextPatternRangeEndpoint ep, ITextRangeProvider *o, enum TextPatternRangeEndpoint oe)
{
    Range *x = ours(o);
    if (!x) return E_INVALIDARG;
    int v = oe == TextPatternRangeEndpoint_Start ? x->a : x->b;
    if (ep == TextPatternRangeEndpoint_Start) { R(i)->a = v; if (R(i)->b < v) R(i)->b = v; }
    else { R(i)->b = v; if (R(i)->a > v) R(i)->a = v; }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE rg_noop(ITextRangeProvider *i) { (void)i; return S_OK; }   /* select: a terminal's own selection isn't ours to move */
static HRESULT STDMETHODCALLTYPE rg_scroll(ITextRangeProvider *i, BOOL top) { (void)i; (void)top; return S_OK; }
static HRESULT STDMETHODCALLTYPE rg_children(ITextRangeProvider *i, SAFEARRAY **o) { (void)i; *o = SafeArrayCreateVector(VT_UNKNOWN, 0, 0); return *o ? S_OK : E_OUTOFMEMORY; }
static const ITextRangeProviderVtbl k_range_vtbl = {
    rg_qi, rg_addref, rg_release, rg_clone, rg_compare, rg_compare_ends, rg_expand, rg_find_attr, rg_find_text, rg_attr, rg_rects,
    rg_enclosing, rg_text, rg_move, rg_move_end, rg_move_end_range, rg_noop, rg_noop, rg_noop, rg_scroll, rg_children
};

/* ---------- the element ---------- */
static HRESULT STDMETHODCALLTYPE el_qi(IRawElementProviderSimple *s, REFIID id, void **out)
{
    Prov *p = from_simple(s);
    if (IsEqualGUID(id, &k_iid_simple) || IsEqualGUID(id, &k_iid_unknown)) *out = &p->simple;
    else if (IsEqualGUID(id, &k_iid_text)) *out = &p->text;
    else { *out = NULL; return E_NOINTERFACE; }
    prov_addref(p);
    return S_OK;
}
static ULONG STDMETHODCALLTYPE el_addref(IRawElementProviderSimple *s) { return prov_addref(from_simple(s)); }
static ULONG STDMETHODCALLTYPE el_release(IRawElementProviderSimple *s) { return prov_release(from_simple(s)); }
static HRESULT STDMETHODCALLTYPE el_options(IRawElementProviderSimple *s, enum ProviderOptions *o) { (void)s; *o = ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading; return S_OK; }
static HRESULT STDMETHODCALLTYPE el_pattern(IRawElementProviderSimple *s, PATTERNID id, IUnknown **o)
{
    Prov *p = from_simple(s);
    *o = NULL;
    if (id == K_TEXT_PATTERN && alive(p)) { *o = (IUnknown *)&p->text; prov_addref(p); }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE el_prop(IRawElementProviderSimple *s, PROPERTYID id, VARIANT *v)
{
    Prov *p = from_simple(s);
    VariantInit(v);
    if (!alive(p)) return K_E_NOT_AVAILABLE;
    switch (id) {
    case K_NAME: { const wchar_t *n = p->src->name ? p->src->name(p->h) : NULL; if (n) { v->vt = VT_BSTR; v->bstrVal = SysAllocString(n); } break; }
    case K_CONTROL_TYPE: v->vt = VT_I4; v->lVal = K_DOCUMENT; break;
    case K_LOCALIZED_TYPE: v->vt = VT_BSTR; v->bstrVal = SysAllocString(L"terminal"); break;
    case K_AUTOMATION_ID: v->vt = VT_BSTR; v->bstrVal = SysAllocString(L"Terminal"); break;
    case K_HAS_FOCUS: v->vt = VT_BOOL; v->boolVal = GetFocus() == p->h ? VARIANT_TRUE : VARIANT_FALSE; break;
    case K_FOCUSABLE: case K_IS_CONTROL: case K_IS_CONTENT: case K_TEXT_AVAILABLE: v->vt = VT_BOOL; v->boolVal = VARIANT_TRUE; break;
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE el_host(IRawElementProviderSimple *s, IRawElementProviderSimple **o)
{
    Prov *p = from_simple(s);
    *o = NULL;
    return alive(p) && p_host ? p_host(p->h, o) : S_OK;
}
static const IRawElementProviderSimpleVtbl k_simple_vtbl = { el_qi, el_addref, el_release, el_options, el_pattern, el_prop, el_host };

/* ---------- its text ---------- */
static HRESULT STDMETHODCALLTYPE tx_qi(ITextProvider *t, REFIID id, void **out) { return el_qi(&from_text(t)->simple, id, out); }
static ULONG STDMETHODCALLTYPE tx_addref(ITextProvider *t) { return prov_addref(from_text(t)); }
static ULONG STDMETHODCALLTYPE tx_release(ITextProvider *t) { return prov_release(from_text(t)); }
static SAFEARRAY *one_range(ITextRangeProvider *r)
{
    SAFEARRAY *a = SafeArrayCreateVector(VT_UNKNOWN, 0, r ? 1 : 0);
    if (a && r) { LONG k = 0; SafeArrayPutElement(a, &k, r); }   /* (it AddRefs) */
    if (r) ITextRangeProvider_Release(r);
    return a;
}
static int caret_offset(const Prov *p, const Doc *d)
{
    int l = -1, c = -1;
    if (p->src->caret) p->src->caret(p->h, &l, &c);
    if (l < 0 || l >= d->nlines) return -1;
    int o = d->start[l] + (c > 0 ? c : 0);
    return o > line_end(d, l) ? line_end(d, l) : o;   /* (past the line's end: at it) */
}
static HRESULT STDMETHODCALLTYPE tx_selection(ITextProvider *t, SAFEARRAY **o)
{
    Prov *p = from_text(t);
    Doc d;
    if (!doc_read(p, &d)) return K_E_NOT_AVAILABLE;
    int c = caret_offset(p, &d);
    doc_free(&d);
    *o = one_range(c >= 0 ? range_new(p, c, c) : NULL);   /* the caret, as an empty selection */
    return *o ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE tx_visible(ITextProvider *t, SAFEARRAY **o)
{
    Prov *p = from_text(t);
    Doc d;
    if (!doc_read(p, &d)) return K_E_NOT_AVAILABLE;
    int f = p->src->first_visible ? p->src->first_visible(p->h) : 0;
    if (f < 0 || f >= d.nlines) f = 0;
    *o = one_range(range_new(p, d.nlines ? d.start[f] : 0, d.len));
    doc_free(&d);
    return *o ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE tx_from_child(ITextProvider *t, IRawElementProviderSimple *c, ITextRangeProvider **o) { (void)t; (void)c; *o = NULL; return E_INVALIDARG; }   /* (it has none) */
static HRESULT STDMETHODCALLTYPE tx_from_point(ITextProvider *t, struct UiaPoint pt, ITextRangeProvider **o)
{
    Prov *p = from_text(t);
    Doc d;
    *o = NULL;
    if (!doc_read(p, &d)) return K_E_NOT_AVAILABLE;
    POINT c = { (LONG)pt.x, (LONG)pt.y };
    ScreenToClient(p->h, &c);
    int hit = d.nlines ? d.nlines - 1 : 0;
    for (int l = 0; l < d.nlines && p->src->line_rect; l++) {   /* the line under the point (the screen's lines are few) */
        RECT rc;
        if (p->src->line_rect(p->h, l, 0, 1, &rc) && c.y >= rc.top && c.y < rc.bottom) {
            int col = rc.right > rc.left ? (c.x - rc.left) / (rc.right - rc.left) : 0;
            hit = -1;
            int o2 = d.start[l] + (col > 0 ? col : 0);
            *o = range_new(p, o2 > line_end(&d, l) ? line_end(&d, l) : o2, o2 > line_end(&d, l) ? line_end(&d, l) : o2);
            break;
        }
    }
    if (hit >= 0) *o = range_new(p, d.len, d.len);
    doc_free(&d);
    return *o ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE tx_document(ITextProvider *t, ITextRangeProvider **o)
{
    Prov *p = from_text(t);
    Doc d;
    if (!doc_read(p, &d)) return K_E_NOT_AVAILABLE;
    *o = range_new(p, 0, d.len);
    doc_free(&d);
    return *o ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE tx_supported(ITextProvider *t, enum SupportedTextSelection *o) { (void)t; *o = SupportedTextSelection_Single; return S_OK; }
static const ITextProviderVtbl k_text_vtbl = { tx_qi, tx_addref, tx_release, tx_selection, tx_visible, tx_from_child, tx_from_point, tx_document, tx_supported };

/* ---------- the window's side ---------- */
static Prov *prov_get(HWND h, const UiaTextSource *src)   /* the window's provider (made the first time) */
{
    Prov *p = prov_of(h);
    if (p) return p;
    int slot = -1;
    for (int i = 0; i < MAX_PROVS && slot < 0; i++) if (!g_provs[i]) slot = i;
    if (slot < 0 || !(p = calloc(1, sizeof *p))) return NULL;
    p->simple.lpVtbl = (IRawElementProviderSimpleVtbl *)&k_simple_vtbl;
    p->text.lpVtbl = (ITextProviderVtbl *)&k_text_vtbl;
    p->refs = 1;   /* the table's */
    p->h = h;
    p->src = src;
    g_provs[slot] = p;
    return p;
}

LRESULT uia_text_window(HWND h, WPARAM wp, LPARAM lp, const UiaTextSource *src)
{
    if ((LONG)lp != K_ROOT_OBJECT_ID || !uia_load()) return 0;
    Prov *p = prov_get(h, src);
    return p ? p_return(h, wp, lp, &p->simple) : 0;
}

IRawElementProviderSimple *uia_text_provider(HWND h, const UiaTextSource *src)
{
    uia_load();   /* (for "not supported" attribute values) */
    Prov *p = prov_get(h, src);
    if (p) prov_addref(p);
    return p ? &p->simple : NULL;
}

static void uia_raise(HWND h, int ev)
{
    Prov *p = prov_of(h);
    if (p && p_raise && (!p_listening || p_listening())) p_raise(&p->simple, ev);
}
void uia_text_changed(HWND h) { uia_raise(h, K_TEXT_CHANGED); }
void uia_text_caret_moved(HWND h) { uia_raise(h, K_TEXT_SELECTION_CHANGED); }

void uia_text_destroyed(HWND h)
{
    for (int i = 0; i < MAX_PROVS; i++)
        if (g_provs[i] && g_provs[i]->h == h) {
            Prov *p = g_provs[i];
            g_provs[i] = NULL;
            if (p_return) p_return(h, 0, 0, NULL);   /* clients let go of it */
            p->h = NULL;                             /* what they still hold answers "not available" */
            prov_release(p);
        }
}
