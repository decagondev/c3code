#include "app/c3.h"

/* this file's own functions */
static void tabs_build(int width, int height);
static void tabs_paint(HDC dc, RECT *rc);
static void tabs_hit(int x, int y, int *tab, int *close, BOOL *plus);

/* c3code: ui/tabs.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- tab strip ---------- */


static TabGeom g_tab_geom[MAX_THREADS];
static RECT g_tab_plus;
static int g_tab_hot = -1, g_tab_hot_close = -1;
static BOOL g_tab_plus_hot;

static void tabs_build(int width, int height)
{
    int x = S(8), avail = width - S(8) - S(44);
    int w = g_ntabs ? avail / g_ntabs : S(200);
    if (w > S(230)) w = S(230);
    if (w < S(96)) w = S(96);
    for (int i = 0; i < g_ntabs; i++) {
        SetRect(&g_tab_geom[i].rc, x, S(6), x + w - S(4), height);
        SetRect(&g_tab_geom[i].close, x + w - S(4) - S(28), S(6) + (height - S(6) - S(20)) / 2,
                x + w - S(4) - S(8), S(6) + (height - S(6) - S(20)) / 2 + S(20));
        x += w;
    }
    SetRect(&g_tab_plus, x + S(2), S(10), x + S(2) + S(28), height - S(4));
}

static void tabs_paint(HDC dc, RECT *rc)
{
    fill_rect(dc, rc, C_CHROME);
    tabs_build(rc->right, rc->bottom);
    for (int i = 0; i < g_ntabs; i++) {
        Thread *t = g_tabs_list[i];
        RECT r = g_tab_geom[i].rc;
        if (r.left > rc->right) break;
        BOOL active = (t == g_cur), hot = (i == g_tab_hot);
        if (active || hot) {
            RECT body = r;
            body.bottom += S(12);   /* hide the bottom corners: tab merges into the content */
            fill_round(dc, &body, active ? C_BG : C_ROW_HOT, active ? C_BG : C_ROW_HOT, S(12));
        }
        if (active) {
            RECT line = { r.left + S(12), r.top, r.right - S(12), r.top + S(2) };
            fill_rect(dc, &line, C_ACCENT);
        }
        int cy = (r.top + r.bottom) / 2;
        draw_dot(dc, r.left + S(16), cy, S(4), thread_dot(t), thread_section(t) == SEC_DONE);
        BOOL show_close = active || hot;
        RECT tr = { r.left + S(28), r.top, (show_close ? g_tab_geom[i].close.left : r.right) - S(6), r.bottom };
        draw_text(dc, WT(t->title), &tr, t->unread ? g_ui_bold : g_ui_font, active ? C_TEXT : C_DIM, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        if (show_close) {
            RECT c = g_tab_geom[i].close;
            if (i == g_tab_hot_close) fill_round(dc, &c, C_BORDER, C_BORDER, S(6));
            draw_cross(dc, (c.left + c.right) / 2, (c.top + c.bottom) / 2, S(3), i == g_tab_hot_close ? C_TEXT : C_DIM);
        } else if (t->unread) {
            draw_dot(dc, r.right - S(16), cy, S(3), C_ACCENT, FALSE);
        }
        if (!active && !hot && i + 1 < g_ntabs && g_tabs_list[i + 1] != g_cur && i + 1 != g_tab_hot) {
            RECT sep = { r.right + S(1), r.top + S(10), r.right + S(2), r.bottom - S(8) };
            fill_rect(dc, &sep, C_SEP);
        }
    }
    if (g_tab_plus_hot) fill_round(dc, &g_tab_plus, C_ROW_HOT, C_ROW_HOT, S(8));
    draw_text(dc, L"+", &g_tab_plus, g_brand_font, g_tab_plus_hot ? C_TEXT : C_DIM, DT_CENTER | DT_VCENTER);
}

static void tabs_hit(int x, int y, int *tab, int *close, BOOL *plus)
{
    RECT rc;
    GetClientRect(g_tabs, &rc);
    tabs_build(rc.right, rc.bottom);
    POINT p = { x, y };
    *tab = -1; *close = -1; *plus = PtInRect(&g_tab_plus, p);
    for (int i = 0; i < g_ntabs; i++) {
        if (PtInRect(&g_tab_geom[i].rc, p)) {
            *tab = i;
            if (PtInRect(&g_tab_geom[i].close, p)) *close = i;
            return;
        }
    }
}

static int g_tab_drag = -1, g_tab_drag_x;
static BOOL g_tab_dragging;

/* ---- for screen readers (ui/accessible.c, roadmap 30a): a page tab list, the current thread's tab selected; then "New thread" ---- */
static int tabs_acc_count(HWND h) { RECT rc; GetClientRect(h, &rc); tabs_build(rc.right, rc.bottom); return g_ntabs + 1; }

static BOOL tabs_acc_item(HWND h, int i, AccItem *o)
{
    (void)h;
    if (i == g_ntabs) { wcscpy(o->name, L"New thread"); o->role = ROLE_SYSTEM_PUSHBUTTON; wcscpy(o->action, L"Press"); wcscpy(o->keys, L"Ctrl+N"); o->rc = g_tab_plus; return TRUE; }
    if (i < 0 || i > g_ntabs) return FALSE;
    const Thread *t = g_tabs_list[i];
    _snwprintf(o->name, 399, L"%ls", WT(t->title));
    _snwprintf(o->desc, 399, L"%ls; %ls", t->session.approval_id ? L"needs you" : t->session.busy ? L"working" : t->unread ? L"unread" : L"idle", k_prov_names[t->provider]);
    o->role = ROLE_SYSTEM_PAGETAB;
    o->state = STATE_SYSTEM_SELECTABLE | (t == g_cur ? STATE_SYSTEM_SELECTED : 0);
    wcscpy(o->action, L"Switch");
    o->rc = g_tab_geom[i].rc;
    return TRUE;
}

static int tabs_acc_hit(HWND h, POINT p) { (void)h; int t, c; BOOL plus; tabs_hit(p.x, p.y, &t, &c, &plus); return plus ? g_ntabs : t; }
static BOOL tabs_acc_act(HWND h, int i) { if (i < 0 || i > g_ntabs) return FALSE; PostMessageW(h, WM_APP + 40, (WPARAM)i, 0); return TRUE; }
static const wchar_t *tabs_acc_name(HWND h) { (void)h; return L"Open threads"; }
static const AccSource k_tabs_acc = { ROLE_SYSTEM_PAGETABLIST, tabs_acc_name, tabs_acc_count, tabs_acc_item, NULL, tabs_acc_hit, tabs_acc_act, NULL };

LRESULT CALLBACK tabs_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    int tab, close;
    BOOL plus;
    switch (msg) {
    case WM_GETOBJECT: { LRESULT r = acc_window(h, wp, lp, &k_tabs_acc); if (r) return r; break; }
    case WM_APP + 40: if ((int)wp == g_ntabs) thread_new_and_select(); else if ((int)wp < g_ntabs) thread_select(g_tabs_list[wp]); return 0;
    case WM_PAINT: buffered_paint(h, tabs_paint); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE:
        {   /* the full title, for tabs that are cut short */
            int tt, tc;
            BOOL tp;
            tabs_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), &tt, &tc, &tp);
            if (tt >= 0 && tc < 0) {
                Thread *t = g_tabs_list[tt];
                wchar_t tip[400];
                _snwprintf(tip, 399, L"%ls\n%ls  \x00B7  %ls", WT(t->title), k_prov_names[t->provider], WT(t->folder));
                tip[399] = 0;
                tip_hover(h, tip);
            } else tip_hover(h, tp ? L"New thread (Ctrl+N)" : tc >= 0 ? L"Close tab (Ctrl+W)" : NULL);
        }
        if (g_tab_drag >= 0 && (wp & MK_LBUTTON)) {   /* dragging a tab: move it to the slot under the mouse */
            int mx = GET_X_LPARAM(lp);
            if (!g_tab_dragging && abs(mx - g_tab_drag_x) > S(6)) g_tab_dragging = TRUE;
            if (g_tab_dragging) {
                int over = -1;
                RECT trc;
                GetClientRect(h, &trc);
                tabs_build(trc.right, trc.bottom);
                for (int i = 0; i < g_ntabs; i++) if (mx >= g_tab_geom[i].rc.left && mx < g_tab_geom[i].rc.right) over = i;
                if (g_ntabs && mx < g_tab_geom[0].rc.left) over = 0;
                if (g_ntabs && mx >= g_tab_geom[g_ntabs - 1].rc.right) over = g_ntabs - 1;
                if (over >= 0 && over != g_tab_drag) {
                    Thread *mv = g_tabs_list[g_tab_drag];
                    if (over > g_tab_drag) memmove(&g_tabs_list[g_tab_drag], &g_tabs_list[g_tab_drag + 1], (size_t)(over - g_tab_drag) * sizeof(Thread *));
                    else memmove(&g_tabs_list[over + 1], &g_tabs_list[over], (size_t)(g_tab_drag - over) * sizeof(Thread *));
                    g_tabs_list[over] = mv;
                    g_tab_drag = over;
                    InvalidateRect(h, NULL, FALSE);
                }
                return 0;
            }
        }
        tabs_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), &tab, &close, &plus);
        if (tab != g_tab_hot || close != g_tab_hot_close || plus != g_tab_plus_hot) {
            g_tab_hot = tab; g_tab_hot_close = close; g_tab_plus_hot = plus;
            InvalidateRect(h, NULL, FALSE);
            track_leave(h);
        }
        return 0;
    case WM_MOUSELEAVE:
        tip_hover(NULL, NULL);
        g_tab_hot = g_tab_hot_close = -1; g_tab_plus_hot = FALSE;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        tabs_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), &tab, &close, &plus);
        if (plus) thread_new_and_select();
        else if (close >= 0) tab_close(g_tabs_list[close]);
        else if (tab >= 0) {
            thread_select(g_tabs_list[tab]);
            g_tab_drag = tab;   /* may become a drag to reorder */
            g_tab_drag_x = GET_X_LPARAM(lp);
            g_tab_dragging = FALSE;
            SetCapture(h);
        }
        return 0;
    case WM_LBUTTONUP:
        if (g_tab_drag >= 0) {
            g_tab_drag = -1;
            ReleaseCapture();
            if (g_tab_dragging) { g_tab_dragging = FALSE; save_index(); InvalidateRect(h, NULL, FALSE); }
        }
        return 0;
    case WM_MBUTTONUP:
        tabs_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), &tab, &close, &plus);
        if (tab >= 0) tab_close(g_tabs_list[tab]);
        return 0;
    case WM_LBUTTONDBLCLK:
        tabs_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), &tab, &close, &plus);
        if (tab < 0 && !plus) thread_new_and_select();   /* double-click empty strip */
        else if (tab >= 0 && close < 0) {   /* double-click a tab: rename it */
            Thread *t = g_tabs_list[tab];
            wchar_t name[128];
            wcscpy(name, WT(t->title));
            g_prompt_ok_label = L"Rename";
            BOOL ok = prompt_text(L"Rename thread", L"A name for this thread:", name, 128);
            g_prompt_ok_label = NULL;
            if (ok && name[0]) { wset(t->title, sizeof t->title, name); save_index(); invalidate_chrome(); set_window_title(); }
        }
        return 0;
    case WM_RBUTTONUP:
        tabs_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), &tab, &close, &plus);
        if (tab >= 0) {
            POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            ClientToScreen(h, &p);
            thread_context_menu(g_tabs_list[tab], p, TRUE);
        }
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
