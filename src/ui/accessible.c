/* c3code: ui/accessible.c. Screen readers (roadmap 30a, see accessible.h). One IAccessible, in plain C: for a window
 * c3code draws, it answers from the window's AccSource (its items are simple elements, child ids 1..n); for a standard
 * control given a name, it passes everything to the control's own object but the name. */
#define COBJMACROS
#include "app/c3.h"


/* (defined here: mingw's import of IID_IAccessible from oleacc resolves to a thunk, not the GUID) */
static const GUID k_iid_iaccessible = { 0x618736e0, 0x3c3d, 0x11cf, { 0x81, 0x0c, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
static const GUID k_iid_idispatch = { 0x00020400, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const GUID k_iid_iunknown = { 0x00000000, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const GUID k_clsid_accprop = { 0xb5f8350b, 0x0548, 0x48b1, { 0xa6, 0xee, 0x88, 0xbd, 0x00, 0xb4, 0xa5, 0xe7 } };
static const GUID k_iid_accprop = { 0x6e26e776, 0x04f0, 0x495d, { 0x80, 0xe4, 0x33, 0x30, 0x35, 0x2e, 0x31, 0x69 } };
static const GUID k_uia_name = { 0xc3a6921b, 0x4a99, 0x44f1, { 0xbc, 0xa6, 0x61, 0x18, 0x70, 0x52, 0xc4, 0x31 } };   /* UI Automation's Name property */
static const GUID k_live_setting = { 0xc12bcd8e, 0x2a8e, 0x4950, { 0x8a, 0xe7, 0x36, 0x25, 0x11, 0x1d, 0x58, 0xeb } };
#ifndef EVENT_OBJECT_LIVEREGIONCHANGED
#define EVENT_OBJECT_LIVEREGIONCHANGED 0x8019
#endif

typedef struct {
    IAccessibleVtbl *lpVtbl;
    LONG ref;
    HWND h;
    const AccSource *src;   /* a window c3code draws; or NULL: */
    IAccessible *std;       /* a standard control's own object, all but the name */
    wchar_t prefix[64], fixed[120];
    BOOL (*names)(HWND h, int i, AccItem *o);   /* an owner-drawn list box: what its items show (acc_list; answered by k_lb_acc) */
    int rich, rich_named;   /* a rich edit: named for UI Automation too (and again when it's first asked) */
} AccObj;

#define ME ((AccObj *)self)
#define KID(v) ((v).vt == VT_I4 ? (v).lVal : -1)   /* 0: the window itself; 1..n: item n-1 */

static HRESULT STDMETHODCALLTYPE a_qi(IAccessible *self, REFIID r, void **o)
{
    if (IsEqualGUID(r, &k_iid_iunknown) || IsEqualGUID(r, &k_iid_idispatch) || IsEqualGUID(r, &k_iid_iaccessible)) { *o = self; InterlockedIncrement(&ME->ref); return S_OK; }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE a_addref(IAccessible *self) { return (ULONG)InterlockedIncrement(&ME->ref); }
static ULONG STDMETHODCALLTYPE a_release(IAccessible *self) { return (ULONG)InterlockedDecrement(&ME->ref); }   /* (kept for the window's life) */
static HRESULT STDMETHODCALLTYPE a_tic(IAccessible *self, UINT *n) { (void)self; *n = 0; return S_OK; }
static HRESULT STDMETHODCALLTYPE a_ti(IAccessible *self, UINT a, LCID b, ITypeInfo **c) { (void)self; (void)a; (void)b; *c = NULL; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE a_ids(IAccessible *self, REFIID a, LPOLESTR *b, UINT c, LCID d, DISPID *e) { (void)self; (void)a; (void)b; (void)c; (void)d; (void)e; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE a_inv(IAccessible *self, DISPID a, REFIID b, LCID c, WORD d, DISPPARAMS *e, VARIANT *f, EXCEPINFO *g, UINT *i)
{ (void)self; (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)i; return E_NOTIMPL; }

static BOOL get_item(AccObj *o, long kid, AccItem *it)
{
    memset(it, 0, sizeof *it);
    int n = o->src->count ? o->src->count(o->h) : 0;
    if (kid < 1 || kid > n || !o->src->item) return FALSE;
    return o->src->item(o->h, (int)kid - 1, it);
}

static HRESULT bstr(BSTR *out, const wchar_t *s) { *out = s && *s ? SysAllocString(s) : NULL; return *out ? S_OK : S_FALSE; }

static HRESULT STDMETHODCALLTYPE a_parent(IAccessible *self, IDispatch **p)
{
    if (ME->std) return IAccessible_get_accParent(ME->std, p);
    IAccessible *w = NULL;
    *p = NULL;
    if (AccessibleObjectFromWindow(ME->h, (DWORD)OBJID_WINDOW, &k_iid_iaccessible, (void **)&w) != S_OK || !w) return S_FALSE;
    *p = (IDispatch *)w;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE a_count(IAccessible *self, long *n)
{
    if (ME->std) return IAccessible_get_accChildCount(ME->std, n);
    *n = ME->src->count ? ME->src->count(ME->h) : 0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE a_child(IAccessible *self, VARIANT v, IDispatch **p)
{
    if (ME->std) return IAccessible_get_accChild(ME->std, v, p);
    *p = NULL;
    return KID(v) >= 0 ? S_FALSE : E_INVALIDARG;   /* (simple elements) */
}
static HRESULT STDMETHODCALLTYPE a_name(IAccessible *self, VARIANT v, BSTR *b)
{
    if (ME->std && KID(v) != CHILDID_SELF) return IAccessible_get_accName(ME->std, v, b);
    if (ME->std) {   /* a standard control, named */
        if (ME->fixed[0]) return bstr(b, ME->fixed);
        wchar_t t[300], s[400];
        GetWindowTextW(ME->h, t, 300);
        _snwprintf(s, 399, L"%ls%ls", ME->prefix, t);
        s[399] = 0;
        return bstr(b, s);
    }
    if (KID(v) == 0) {
        if (ME->src->name) return bstr(b, ME->src->name(ME->h));
        wchar_t t[300];
        GetWindowTextW(ME->h, t, 300);
        return bstr(b, t);
    }
    AccItem it;
    if (!get_item(ME, KID(v), &it)) return E_INVALIDARG;
    return bstr(b, it.name);
}
static HRESULT STDMETHODCALLTYPE a_value(IAccessible *self, VARIANT v, BSTR *b)
{
    if (ME->std) return IAccessible_get_accValue(ME->std, v, b);
    AccItem it;
    if (KID(v) == 0) { *b = NULL; return S_FALSE; }
    if (!get_item(ME, KID(v), &it)) return E_INVALIDARG;
    return bstr(b, it.value);
}
static HRESULT STDMETHODCALLTYPE a_desc(IAccessible *self, VARIANT v, BSTR *b)
{
    if (ME->std) return IAccessible_get_accDescription(ME->std, v, b);
    AccItem it;
    if (KID(v) == 0) { if (ME->src->desc) return bstr(b, ME->src->desc(ME->h)); *b = NULL; return S_FALSE; }
    if (!get_item(ME, KID(v), &it)) return E_INVALIDARG;
    return bstr(b, it.desc);
}
static HRESULT STDMETHODCALLTYPE a_role(IAccessible *self, VARIANT v, VARIANT *r)
{
    if (ME->std) return IAccessible_get_accRole(ME->std, v, r);
    AccItem it;
    VariantInit(r);
    r->vt = VT_I4;
    if (KID(v) == 0) { r->lVal = ME->src->role; return S_OK; }
    if (!get_item(ME, KID(v), &it)) { r->vt = VT_EMPTY; return E_INVALIDARG; }
    r->lVal = it.role;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE a_state(IAccessible *self, VARIANT v, VARIANT *r)
{
    if (ME->std) return IAccessible_get_accState(ME->std, v, r);
    VariantInit(r);
    r->vt = VT_I4;
    if (KID(v) == 0) {
        r->lVal = STATE_SYSTEM_FOCUSABLE | (GetFocus() == ME->h ? STATE_SYSTEM_FOCUSED : 0) | (IsWindowVisible(ME->h) ? 0 : STATE_SYSTEM_INVISIBLE);
        return S_OK;
    }
    AccItem it;
    if (!get_item(ME, KID(v), &it)) { r->vt = VT_EMPTY; return E_INVALIDARG; }
    RECT cr;
    GetClientRect(ME->h, &cr);
    if (it.rc.bottom <= cr.top || it.rc.top >= cr.bottom || it.rc.right <= cr.left || it.rc.left >= cr.right) it.state |= STATE_SYSTEM_OFFSCREEN;
    if (ME->src->focus && ME->src->focus(ME->h) == KID(v) - 1) it.state |= STATE_SYSTEM_FOCUSED;
    r->lVal = it.state;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE a_help(IAccessible *self, VARIANT v, BSTR *b) { if (ME->std) return IAccessible_get_accHelp(ME->std, v, b); *b = NULL; return S_FALSE; }
static HRESULT STDMETHODCALLTYPE a_helptopic(IAccessible *self, BSTR *f, VARIANT v, long *t) { if (ME->std) return IAccessible_get_accHelpTopic(ME->std, f, v, t); *f = NULL; return S_FALSE; }
static HRESULT STDMETHODCALLTYPE a_keys(IAccessible *self, VARIANT v, BSTR *b)
{
    if (ME->std) return IAccessible_get_accKeyboardShortcut(ME->std, v, b);
    AccItem it;
    if (KID(v) == 0) { *b = NULL; return S_FALSE; }
    if (!get_item(ME, KID(v), &it)) return E_INVALIDARG;
    return bstr(b, it.keys);
}
static HRESULT STDMETHODCALLTYPE a_focus(IAccessible *self, VARIANT *r)
{
    if (ME->std) return IAccessible_get_accFocus(ME->std, r);
    VariantInit(r);
    int f = ME->src->focus ? ME->src->focus(ME->h) : -1;
    if (f >= 0) { r->vt = VT_I4; r->lVal = f + 1; return S_OK; }
    if (GetFocus() == ME->h) { r->vt = VT_I4; r->lVal = CHILDID_SELF; return S_OK; }
    return S_FALSE;
}
static HRESULT STDMETHODCALLTYPE a_selection(IAccessible *self, VARIANT *r)
{
    if (ME->std) return IAccessible_get_accSelection(ME->std, r);
    VariantInit(r);
    int n = ME->src->count ? ME->src->count(ME->h) : 0;
    for (int i = 1; i <= n; i++) {
        AccItem it;
        if (get_item(ME, i, &it) && (it.state & STATE_SYSTEM_SELECTED)) { r->vt = VT_I4; r->lVal = i; return S_OK; }
    }
    return S_FALSE;
}
static HRESULT STDMETHODCALLTYPE a_defaction(IAccessible *self, VARIANT v, BSTR *b)
{
    if (ME->std) return IAccessible_get_accDefaultAction(ME->std, v, b);
    AccItem it;
    if (KID(v) == 0) { *b = NULL; return S_FALSE; }
    if (!get_item(ME, KID(v), &it)) return E_INVALIDARG;
    return bstr(b, it.action);
}
static HRESULT STDMETHODCALLTYPE a_select(IAccessible *self, long flags, VARIANT v)
{
    if (ME->std) return IAccessible_accSelect(ME->std, flags, v);
    if (flags & SELFLAG_TAKEFOCUS) SetFocus(ME->h);
    if ((flags & SELFLAG_TAKESELECTION) && KID(v) > 0 && ME->src->act) return ME->src->act(ME->h, (int)KID(v) - 1) ? S_OK : S_FALSE;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE a_location(IAccessible *self, long *x, long *y, long *w, long *ht, VARIANT v)
{
    if (ME->std) return IAccessible_accLocation(ME->std, x, y, w, ht, v);
    RECT r;
    if (KID(v) == 0) GetWindowRect(ME->h, &r);
    else {
        AccItem it;
        if (!get_item(ME, KID(v), &it)) return E_INVALIDARG;
        r = it.rc;
        MapWindowPoints(ME->h, NULL, (POINT *)&r, 2);
    }
    *x = r.left; *y = r.top; *w = r.right - r.left; *ht = r.bottom - r.top;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE a_navigate(IAccessible *self, long dir, VARIANT from, VARIANT *r)
{
    if (ME->std) return IAccessible_accNavigate(ME->std, dir, from, r);
    VariantInit(r);
    long k = KID(from), n = ME->src->count ? ME->src->count(ME->h) : 0, to = -1;
    if (k == 0 && dir == NAVDIR_FIRSTCHILD && n) to = 1;
    else if (k == 0 && dir == NAVDIR_LASTCHILD && n) to = n;
    else if (k > 0 && (dir == NAVDIR_NEXT || dir == NAVDIR_DOWN) && k < n) to = k + 1;
    else if (k > 0 && (dir == NAVDIR_PREVIOUS || dir == NAVDIR_UP) && k > 1) to = k - 1;
    if (to < 1) return S_FALSE;
    r->vt = VT_I4;
    r->lVal = to;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE a_hittest(IAccessible *self, long x, long y, VARIANT *r)
{
    if (ME->std) return IAccessible_accHitTest(ME->std, x, y, r);
    VariantInit(r);
    POINT p = { x, y };
    ScreenToClient(ME->h, &p);
    RECT cr;
    GetClientRect(ME->h, &cr);
    if (!PtInRect(&cr, p)) return S_FALSE;
    int i = ME->src->hit ? ME->src->hit(ME->h, p) : -1;
    r->vt = VT_I4;
    r->lVal = i >= 0 ? i + 1 : CHILDID_SELF;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE a_dodefault(IAccessible *self, VARIANT v)
{
    if (ME->std) return IAccessible_accDoDefaultAction(ME->std, v);
    if (KID(v) <= 0 || !ME->src->act) return DISP_E_MEMBERNOTFOUND;
    AccItem it;
    if (!get_item(ME, KID(v), &it)) return E_INVALIDARG;
    return ME->src->act(ME->h, (int)KID(v) - 1) ? S_OK : DISP_E_MEMBERNOTFOUND;
}
static HRESULT STDMETHODCALLTYPE a_putname(IAccessible *self, VARIANT v, BSTR b) { (void)self; (void)v; (void)b; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE a_putvalue(IAccessible *self, VARIANT v, BSTR b) { (void)self; (void)v; (void)b; return E_NOTIMPL; }

static IAccessibleVtbl k_acc_vtbl = {
    a_qi, a_addref, a_release, a_tic, a_ti, a_ids, a_inv,
    a_parent, a_count, a_child, a_name, a_value, a_desc, a_role, a_state, a_help, a_helptopic, a_keys, a_focus, a_selection, a_defaction,
    a_select, a_location, a_navigate, a_hittest, a_dodefault, a_putname, a_putvalue,
};

/* one object per window, for the window's life */
#define ACC_MAX 64
static AccObj *g_acc[ACC_MAX];
static int g_nacc;

static AccObj *acc_for(HWND h)
{
    for (int i = 0; i < g_nacc; i++) if (g_acc[i]->h == h) return g_acc[i];
    for (int i = 0; i < g_nacc; i++) if (!IsWindow(g_acc[i]->h) && g_acc[i]->ref <= 1) {   /* a window that's gone: its slot */
        if (g_acc[i]->std) IAccessible_Release(g_acc[i]->std);
        memset(g_acc[i], 0, sizeof *g_acc[i]);
        g_acc[i]->lpVtbl = &k_acc_vtbl;
        g_acc[i]->ref = 1;
        g_acc[i]->h = h;
        return g_acc[i];
    }
    if (g_nacc == ACC_MAX) return NULL;
    AccObj *o = calloc(1, sizeof *o);
    if (!o) return NULL;
    o->lpVtbl = &k_acc_vtbl;
    o->ref = 1;
    o->h = h;
    g_acc[g_nacc++] = o;
    return o;
}

LRESULT acc_window(HWND h, WPARAM wp, LPARAM lp, const AccSource *src)
{
    if ((LONG)lp != (LONG)OBJID_CLIENT) return 0;
    AccObj *o = acc_for(h);
    if (!o) return 0;
    o->src = src;
    return LresultFromObject(&k_iid_iaccessible, wp, (IUnknown *)o);
}

void acc_event(HWND h, DWORD event, int item) { if (h) NotifyWinEvent(event, h, OBJID_CLIENT, item < 0 ? CHILDID_SELF : item + 1); }

/* an owner-drawn list box (acc_list): answered from the list box itself (its items, rectangles, selection and caret),
 * with the names its window gives; not from the system's own list box object, which can't know what's drawn */
static AccObj *lb_obj(HWND h) { for (int i = 0; i < g_nacc; i++) if (g_acc[i]->h == h) return g_acc[i]; return NULL; }
static const wchar_t *lb_name(HWND h) { AccObj *o = lb_obj(h); return o ? o->fixed : L""; }
static int lb_count(HWND h) { LRESULT n = SendMessageW(h, LB_GETCOUNT, 0, 0); return n > 0 ? (int)n : 0; }
static BOOL lb_item(HWND h, int i, AccItem *it)
{
    AccObj *o = lb_obj(h);
    if (i < 0 || i >= lb_count(h)) return FALSE;
    if (o && o->names) o->names(h, i, it);
    it->role = ROLE_SYSTEM_LISTITEM;
    BOOL multi = (GetWindowLongW(h, GWL_STYLE) & (LBS_MULTIPLESEL | LBS_EXTENDEDSEL)) != 0;
    BOOL sel = multi ? SendMessageW(h, LB_GETSEL, (WPARAM)i, 0) > 0 : SendMessageW(h, LB_GETCURSEL, 0, 0) == i;
    it->state |= STATE_SYSTEM_SELECTABLE | STATE_SYSTEM_FOCUSABLE | (sel ? STATE_SYSTEM_SELECTED : 0) | (multi ? STATE_SYSTEM_MULTISELECTABLE : 0);
    SendMessageW(h, LB_GETITEMRECT, (WPARAM)i, (LPARAM)&it->rc);
    if (!it->action[0]) wcscpy(it->action, L"Open");
    return TRUE;
}
static int lb_focus(HWND h) { if (GetFocus() != h || !lb_count(h)) return -1; LRESULT c = SendMessageW(h, LB_GETCARETINDEX, 0, 0); return c >= 0 ? (int)c : -1; }
static int lb_hit(HWND h, POINT p) { LRESULT r = SendMessageW(h, LB_ITEMFROMPOINT, 0, MAKELPARAM(p.x, p.y)); return HIWORD(r) ? -1 : (int)LOWORD(r); }
static BOOL lb_act(HWND h, int i)   /* as a double-click: chosen, then the window's own handling */
{
    if (i < 0 || i >= lb_count(h)) return FALSE;
    SendMessageW(h, LB_SETCURSEL, (WPARAM)i, 0);
    PostMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), LBN_DBLCLK), (LPARAM)h);
    return TRUE;
}
static const AccSource k_lb_acc = { ROLE_SYSTEM_LIST, lb_name, lb_count, lb_item, lb_focus, lb_hit, lb_act, NULL };

static LRESULT CALLBACK label_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id;
    AccObj *o = (AccObj *)ref;
    if (msg == WM_GETOBJECT && (LONG)lp == (LONG)OBJID_CLIENT && o && o->names) {   /* a list c3code draws */
        o->std = NULL;
        return acc_window(h, wp, lp, &k_lb_acc);
    }
    if (msg == WM_GETOBJECT && (LONG)lp == (LONG)OBJID_CLIENT && o) {
        if (!o->std) CreateStdAccessibleObject(h, OBJID_CLIENT, &k_iid_iaccessible, (void **)&o->std);
        if (o->std) return LresultFromObject(&k_iid_iaccessible, wp, (IUnknown *)o);
    }
    if (msg == WM_GETOBJECT && (LONG)lp == -25 /* UiaRootObjectId */ && o && o->rich && !o->rich_named) {   /* (its provider may come only now: the name again) */
        o->rich_named = 1;
        SendMessageW(h, 0x0540 /* EM_SETUIANAME */, 0, (LPARAM)o->fixed);
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, label_proc, 0xACC1);
    return DefSubclassProc(h, msg, wp, lp);
}

void acc_list(HWND h, const wchar_t *name, BOOL (*names)(HWND h, int i, AccItem *o))
{
    acc_label(h, NULL, name);
    AccObj *o = h ? acc_for(h) : NULL;
    if (o) o->names = names;
}

void acc_label(HWND h, const wchar_t *prefix, const wchar_t *fixed)
{
    if (!h) return;
    AccObj *o = acc_for(h);
    if (!o) return;
    o->src = NULL;
    o->names = NULL;
    _snwprintf(o->prefix, 63, L"%ls", prefix ? prefix : L"");
    o->prefix[63] = 0;
    _snwprintf(o->fixed, 119, L"%ls", fixed ? fixed : L"");
    o->fixed[119] = 0;
    SetWindowSubclass(h, label_proc, 0xACC1, (DWORD_PTR)o);
    wchar_t cls[32];
    GetClassNameW(h, cls, 32);
    if (fixed && *fixed && !_wcsicmp(cls, L"RICHEDIT50W")) {   /* a rich edit answers UI Automation itself (roadmap 35: Windows read "RichEdit Control"): its name there too */
        SendMessageW(h, 0x0540 /* EM_SETUIANAME */, 0, (LPARAM)fixed);
        o->rich = 1;
        IAccPropServices *ps = NULL;   /* and as an annotation, which UI Automation puts over a control's own provider */
        if (CoCreateInstance(&k_clsid_accprop, NULL, CLSCTX_INPROC_SERVER, &k_iid_accprop, (void **)&ps) == S_OK && ps) {
            IAccPropServices_SetHwndPropStr(ps, h, (DWORD)OBJID_CLIENT, CHILDID_SELF, k_uia_name, fixed);
            IAccPropServices_Release(ps);
        }
    }
}

/* ---- the announcer: a live region a screen reader reads where it is ---- */

static HWND g_ann;
static wchar_t g_ann_text[400], g_ann_recent[1200];   /* what it said last; and before (its description: the last few, newest first) */
static DWORD g_ann_tick, g_ann_flash_seen;

static const wchar_t *ann_name(HWND h) { (void)h; return g_ann_text; }
static const wchar_t *ann_desc(HWND h) { (void)h; return g_ann_recent; }
static const AccSource k_ann_acc = { ROLE_SYSTEM_ALERT, ann_name, NULL, NULL, NULL, NULL, NULL, ann_desc };

const wchar_t *acc_last_announcement(void) { return g_ann_text; }

void acc_announce(const wchar_t *text)
{
    if (!g_ann || !text || !*text) return;
    if (!wcscmp(text, g_ann_text) && GetTickCount() - g_ann_tick < 1500) return;   /* (said just now) */
    if (g_ann_text[0]) {   /* (the one before goes to the front of the recent ones) */
        wchar_t was[1200];
        _snwprintf(was, 1199, L"%ls%ls%ls", g_ann_text, g_ann_recent[0] ? L" | " : L"", g_ann_recent);
        was[1199] = 0;
        wcscpy(g_ann_recent, was);
    }
    _snwprintf(g_ann_text, 399, L"%ls", text);
    g_ann_text[399] = 0;
    g_ann_tick = GetTickCount();
    SetWindowTextW(g_ann, g_ann_text);
    NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, g_ann, OBJID_CLIENT, CHILDID_SELF);
    NotifyWinEvent(EVENT_OBJECT_LIVEREGIONCHANGED, g_ann, OBJID_CLIENT, CHILDID_SELF);
    NotifyWinEvent(EVENT_SYSTEM_ALERT, g_ann, OBJID_CLIENT, CHILDID_SELF);
}

void acc_announce_a(const char *utf8) { wchar_t *w = utf8_to_wide(utf8); acc_announce(w); free(w); }

static LRESULT CALLBACK ann_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_GETOBJECT: { LRESULT r = acc_window(h, wp, lp, &k_ann_acc); if (r) return r; break; }
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:   /* what the status bar says, said too */
        if (g_flash_tick != g_ann_flash_seen) { g_ann_flash_seen = g_flash_tick; if (g_flash[0]) acc_announce(g_flash); }
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void ann_attention(const Event *e, void *ctx)   /* a thread needs you */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t || t->scratch_for) return;
    char m[600];
    snprintf(m, sizeof m, "%.200s: %s %s%s%.250s", t->title, k_prov_names_a[t->provider], e->text ? e->text : "needs you", e->data ? ": " : "", e->data ? (const char *)e->data : "");
    acc_announce_a(m);
}

static void ann_turn_done(const Event *e, void *ctx)   /* a turn ended */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t || t->scratch_for) return;
    char m[400];
    snprintf(m, sizeof m, t->offer == 1 ? "%.200s: %s's turn failed." : "%.200s: %s finished its turn.", t->title, k_prov_names_a[t->provider]);
    acc_announce_a(m);
}

/* ---- the status line, as a status bar (roadmap 66a): drawn on the main window, so it has an object of its own, named
 * with what it says; a screen reader's "read the status bar" finds it ---- */

static HWND g_status;
static const wchar_t *status_name(HWND h) { (void)h; static wchar_t b[600]; main_status_text(b, 600); return b; }
static const AccSource k_status_acc = { ROLE_SYSTEM_STATUSBAR, status_name, NULL, NULL, NULL, NULL, NULL, NULL };
static LRESULT CALLBACK status_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_GETOBJECT: { LRESULT r = acc_window(h, wp, lp, &k_status_acc); if (r) return r; break; }
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void acc_init(void)
{
    if (g_ann) return;
    {
        WNDCLASSEXW sc = { 0 };
        sc.cbSize = sizeof sc;
        sc.lpfnWndProc = status_proc;
        sc.hInstance = GetModuleHandleW(NULL);
        sc.lpszClassName = L"C3Status";
        RegisterClassExW(&sc);
        g_status = CreateWindowExW(WS_EX_TRANSPARENT, L"C3Status", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 1, 1, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        SetWindowPos(g_status, HWND_BOTTOM, 0, 0, 1, 1, SWP_NOACTIVATE);
    }
    WNDCLASSEXW wc = { 0 };
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = ann_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"C3Announce";
    RegisterClassExW(&wc);
    g_ann = CreateWindowExW(WS_EX_TRANSPARENT, L"C3Announce", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 1, 1, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    SetWindowPos(g_ann, HWND_BOTTOM, 0, 0, 1, 1, SWP_NOACTIVATE);
    IAccPropServices *ps = NULL;   /* a polite live region, for UI Automation (Windows 8 and later) */
    if (CoCreateInstance(&k_clsid_accprop, NULL, CLSCTX_INPROC_SERVER, &k_iid_accprop, (void **)&ps) == S_OK && ps) {
        VARIANT v;
        VariantInit(&v);
        v.vt = VT_I4;
        v.lVal = 1;   /* Polite */
        IAccPropServices_SetHwndProp(ps, g_ann, (DWORD)OBJID_CLIENT, CHILDID_SELF, k_live_setting, v);
        IAccPropServices_Release(ps);
    }
    SetTimer(g_ann, 1, 300, NULL);
    ev_subscribe(EV_ATTENTION, ann_attention, NULL);
    ev_subscribe(EV_TURN_DONE, ann_turn_done, NULL);
}
