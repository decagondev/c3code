#include "app/c3.h"

BOOL thread_needs_you(const Thread *t) { return t && (t->session.approval_id || t->tn.ask.id); }   /* an approval, or a question (an MCP server's or Claude's: roadmap 39a) */

/* this file's own functions */
static BOOL proj_collapsed(const wchar_t *key);
static BOOL thread_matches(const Thread *t);
static int cmp_pinned(const void *a, const void *b);
static int cmp_proj_recent(const void *a, const void *b);
static int cmp_in_project(const void *a, const void *b);
static void sb_build(int width);
static void sb_paint(HDC dc, RECT *rc);
static void show_settings_menu(POINT pt);
static int sb_hit(int x, int y);
static void sb_clamp_scroll(void);
static void end_rename(BOOL commit);
static LRESULT CALLBACK rename_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
static LRESULT CALLBACK filter_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
static BOOL sb_on_edge(HWND h, int x);
static BOOL mi_projects_checked(const MenuCtx *c);
static void mi_projects_run(const MenuCtx *c);

/* c3code: ui/sidebar.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- sidebar ---------- */


static RECT g_qf_rc[3], g_lf_rc[6];
static int g_labels_used;


static SbItem g_sb[MAX_THREADS + 16];
static int g_sb_n, g_sb_scroll, g_sb_content, g_sb_hot = -1;

static int sb_bg_rows(Thread *t, int y, int width, int max_items)   /* its background tasks still running (features/subagents.c, roadmap 44a) */
{
    for (int k = 0; k < t->bg.n && g_sb_n < max_items; k++) {
        if (t->bg.t[k].state != AT_RUNNING || !t->bg.t[k].background) continue;
        SbItem *u = &g_sb[g_sb_n++];
        u->kind = SB_BG;
        u->sec = k;
        u->t = t;
        SetRect(&u->rc, S(8), y - S(2), width - S(8), y + S(22));
        y += S(24);
    }
    return y;
}

static BOOL g_sb_collapsed[SEC_COUNT] = { FALSE, FALSE, FALSE, FALSE, TRUE, TRUE };
/* group by project: one section per folder (pinned first; stashed / archived stay at the bottom) */

SbProject g_proj[64];
int g_nproj;
void proj_key(const wchar_t *folder, wchar_t *key)
{
    wcsncpy(key, folder, MAX_PATH - 1);
    key[MAX_PATH - 1] = 0;
    size_t n = wcslen(key);
    while (n > 3 && (key[n - 1] == L'\\' || key[n - 1] == L'/')) key[--n] = 0;
    for (wchar_t *c = key; *c; c++) if (*c == L'/') *c = L'\\';
    CharLowerW(key);
}

static BOOL proj_collapsed(const wchar_t *key)
{
    for (int i = 0; i < g_nproj_collapsed; i++) if (!wcscmp(g_proj_collapsed[i], key)) return TRUE;
    return FALSE;
}

void proj_set_collapsed(const wchar_t *key, BOOL on)
{
    for (int i = 0; i < g_nproj_collapsed; i++)
        if (!wcscmp(g_proj_collapsed[i], key)) {
            if (!on) { memmove(g_proj_collapsed[i], g_proj_collapsed[i + 1], (size_t)(g_nproj_collapsed - i - 1) * sizeof g_proj_collapsed[0]); g_nproj_collapsed--; }
            return;
        }
    if (on && g_nproj_collapsed < 64) wcscpy(g_proj_collapsed[g_nproj_collapsed++], key);
}
#define SB_LIST_TOP S(146)
HWND g_sb_filter;
wchar_t g_filter[128];


static BOOL thread_matches(const Thread *t)
{
    if (t->scratch_for) return FALSE;   /* helpers stay out of sight */
    if (g_qf == 1 && !thread_needs_you(t)) return FALSE;   /* quick filters */
    if (g_qf == 2 && !t->session.busy) return FALSE;
    if (g_qf == 3 && !t->unread) return FALSE;
    if (g_lf && t->label != g_lf) return FALSE;
    if (!g_filter[0]) return TRUE;
    if (content_match(t)) return TRUE;
    wchar_t hay[MAX_PATH + 160], needle[128];
    _snwprintf(hay, MAX_PATH + 159, L"%ls %ls %ls", WT(t->title), WT(t->folder), k_prov_names[t->provider]);
    hay[MAX_PATH + 159] = 0;
    wcsncpy(needle, g_filter, 127);
    needle[127] = 0;
    CharLowerW(hay);
    CharLowerW(needle);
    return wcsstr(hay, needle) != NULL;
}

int cmp_updated(const void *a, const void *b)
{
    /* order by creation, not activity: background output must not reshuffle rows under the mouse */
    const Thread *x = *(Thread *const *)a, *y = *(Thread *const *)b;
    if (y->created != x->created) return (y->created > x->created) - (y->created < x->created);
    return (y->id > x->id) - (y->id < x->id);
}

static int cmp_pinned(const void *a, const void *b)   /* in the order they were pinned */
{
    const Thread *x = *(Thread *const *)a, *y = *(Thread *const *)b;
    return (x->pinned_at > y->pinned_at) - (x->pinned_at < y->pinned_at);
}

static int cmp_proj_recent(const void *a, const void *b)
{
    const SbProject *x = a, *y = b;
    return (y->updated > x->updated) - (y->updated < x->updated);
}

static int cmp_in_project(const void *a, const void *b)   /* needs-you and working first, then most recent */
{
    const Thread *x = *(Thread *const *)a, *y = *(Thread *const *)b;
    int px = thread_needs_you(x) ? 2 : x->session.busy ? 1 : 0, py = thread_needs_you(y) ? 2 : y->session.busy ? 1 : 0;
    if (px != py) return py - px;
    return (y->updated > x->updated) - (y->updated < x->updated);
}

static void sb_build(int width)
{
    g_sb_n = 0;
    SbItem *nb = &g_sb[g_sb_n++];
    nb->kind = SB_NEW;
    SetRect(&nb->rc, S(12), S(54), width - S(12), S(54) + S(34));

    int y = SB_LIST_TOP - g_sb_scroll, top = y;
    Thread *list[MAX_THREADS];
    int max_items = (int)(sizeof g_sb / sizeof g_sb[0]);
    {   /* quick filters (Needs you · Working · Unread), when there's something to filter by */
        int needs = 0, working = 0, unread = 0, labels = 0;
        for (int i = 0; i < g_nthreads; i++) {
            if (thread_needs_you(g_threads[i])) needs++;
            if (g_threads[i]->session.busy) working++;
            if (g_threads[i]->unread) unread++;
            if (g_threads[i]->label && !g_threads[i]->archived) labels |= 1 << g_threads[i]->label;
        }
        g_labels_used = labels;
        if (needs || working || unread || g_qf || labels || g_lf) {
            SbItem *c = &g_sb[g_sb_n++];
            c->kind = SB_CHIPS;
            c->sec = (needs << 16) | (working << 8) | unread;
            SetRect(&c->rc, S(10), y, width - S(10), y + S(28));
            y += S(34);
        }
    }
    g_nproj = 0;
    if (g_sb_projects) {   /* the projects, between Pinned and Stashed */
        for (int i = 0; i < g_nthreads; i++) {
            Thread *t = g_threads[i];
            Section sc = sidebar_section(t);
            if (sc == SEC_PINNED || sc == SEC_STASHED || sc == SEC_ARCHIVED || !thread_matches(t)) continue;
            wchar_t key[MAX_PATH];
            proj_key(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), key);
            int p = -1;
            for (int k = 0; k < g_nproj; k++) if (!wcscmp(g_proj[k].key, key)) p = k;
            if (p < 0 && g_nproj < 64) {
                p = g_nproj++;
                memset(&g_proj[p], 0, sizeof g_proj[p]);
                wcscpy(g_proj[p].key, key);
                wcsncpy(g_proj[p].folder, t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), MAX_PATH - 1);
            }
            if (p < 0) continue;
            g_proj[p].n++;
            if (t->session.busy) g_proj[p].busy++;
            if (thread_needs_you(t)) g_proj[p].waiting++;
            if (t->updated > g_proj[p].updated || !g_proj[p].latest) { g_proj[p].updated = t->updated; g_proj[p].latest = t; }
        }
        qsort(g_proj, (size_t)g_nproj, sizeof g_proj[0], cmp_proj_recent);
    }
    for (int sec = 0; sec < SEC_COUNT; sec++) {
        if (g_sb_projects && sec == SEC_ACTIVE) {   /* projects take the place of Active / Idle / Completed */
            for (int p = 0; p < g_nproj && g_sb_n < max_items; p++) {
                SbItem *h = &g_sb[g_sb_n++];
                h->kind = SB_PROJECT;
                h->sec = p;
                h->t = g_proj[p].latest;
                SetRect(&h->rc, 0, y, width, y + S(34));
                y += S(34);
                if (proj_collapsed(g_proj[p].key) && !g_filter[0]) continue;
                int n = 0;
                for (int i = 0; i < g_nthreads; i++) {
                    Thread *t = g_threads[i];
                    Section sc = sidebar_section(t);
                    if (sc == SEC_PINNED || sc == SEC_STASHED || sc == SEC_ARCHIVED || !thread_matches(t)) continue;
                    wchar_t key[MAX_PATH];
                    proj_key(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), key);
                    if (!wcscmp(key, g_proj[p].key)) list[n++] = t;
                }
                qsort(list, (size_t)n, sizeof list[0], cmp_in_project);
                for (int i = 0; i < n && g_sb_n < max_items; i++) {
                    SbItem *r = &g_sb[g_sb_n++];
                    r->kind = SB_ROW;
                    r->sec = sidebar_section(list[i]);
                    r->t = list[i];
                    SetRect(&r->rc, S(8), y, width - S(8), y + S(50));
                    y += S(52);
                    for (int k = 0; k < list[i]->nsubs && g_sb_n < max_items; k++) {   /* its subagents (features/subagents.c) */
                        SbItem *u = &g_sb[g_sb_n++];
                        u->kind = SB_SUB;
                        u->sec = k;
                        u->t = list[i];
                        SetRect(&u->rc, S(8), y - S(2), width - S(8), y + S(22));
                        y += S(24);
                    }
                    y = sb_bg_rows(list[i], y, width, max_items);
                }
                y += S(4);
            }
            continue;
        }
        if (g_sb_projects && (sec == SEC_IDLE || sec == SEC_DONE)) continue;
        int n = 0;
        for (int i = 0; i < g_nthreads; i++)
            if (sidebar_section(g_threads[i]) == (Section)sec && thread_matches(g_threads[i])) list[n++] = g_threads[i];
        if (!n) continue;
        qsort(list, n, sizeof list[0], sec == SEC_PINNED ? cmp_pinned : cmp_updated);
        SbItem *h = &g_sb[g_sb_n++];
        h->kind = SB_HEADER;
        h->sec = sec;
        h->t = (Thread *)(INT_PTR)n;   /* count, for painting */
        SetRect(&h->rc, 0, y, width, y + S(30));
        y += S(30);
        if (g_sb_collapsed[sec] && !g_filter[0]) continue;   /* filtering shows everything that matches */
        for (int i = 0; i < n && g_sb_n < (int)(sizeof g_sb / sizeof g_sb[0]); i++) {
            SbItem *r = &g_sb[g_sb_n++];
            r->kind = SB_ROW;
            r->sec = sec;
            r->t = list[i];
            SetRect(&r->rc, S(8), y, width - S(8), y + S(50));
            y += S(52);
            for (int k = 0; k < list[i]->nsubs && g_sb_n < (int)(sizeof g_sb / sizeof g_sb[0]); k++) {   /* its subagents (features/subagents.c) */
                SbItem *u = &g_sb[g_sb_n++];
                u->kind = SB_SUB;
                u->sec = k;
                u->t = list[i];
                SetRect(&u->rc, S(8), y - S(2), width - S(8), y + S(22));
                y += S(24);
            }
            y = sb_bg_rows(list[i], y, width, (int)(sizeof g_sb / sizeof g_sb[0]));
        }
        y += S(6);
    }
    g_sb_content = y - top;
}

static void sb_paint(HDC dc, RECT *rc)
{
    fill_rect(dc, rc, C_CHROME);
    RECT edge = { rc->right - 1, 0, rc->right, rc->bottom };
    fill_rect(dc, &edge, C_SEP);
    sb_build(rc->right - 1);

    /* brand */
    int isz = S(24);
    if (g_brand_icon) DrawIconEx(dc, S(16), S(28) - isz / 2, g_brand_icon, isz, isz, 0, NULL, DI_NORMAL);
    RECT br = { S(16) + isz + S(10), S(14), rc->right - S(12), S(42) };
    draw_text(dc, L"c3code", &br, g_brand_font, C_TEXT, DT_LEFT | DT_VCENTER);
    {   /* a small chevron says "this opens a menu" */
        HGDIOBJ of = SelectObject(dc, g_brand_font);
        SIZE bs;
        GetTextExtentPoint32W(dc, L"c3code", 6, &bs);
        SelectObject(dc, of);
        draw_chevron(dc, br.left + bs.cx + S(10), (br.top + br.bottom) / 2 + S(1), S(3), 0, C_DIM);
    }
    wchar_t runs[48];
    int nr = count_running();
    if (nr) {
        _snwprintf(runs, 47, L"%d running", nr);
        runs[47] = 0;
        draw_text(dc, runs, &br, g_small_font, C_DIM, DT_RIGHT | DT_VCENTER);
    }

    /* list (clipped below the header area) */
    HRGN clip = CreateRectRgn(0, SB_LIST_TOP - S(4), rc->right - 1, rc->bottom);
    for (int i = 0; i < g_sb_n; i++) {
        SbItem *it = &g_sb[i];
        BOOL hot = (i == g_sb_hot);
        if (it->kind == SB_NEW) {
            SelectClipRgn(dc, NULL);
            fill_round(dc, &it->rc, hot ? C_HOVER : C_PANEL, C_BORDER, S(10));
            RECT tr = it->rc;
            draw_text(dc, L"+   New thread", &tr, g_ui_font, C_TEXT, DT_CENTER | DT_VCENTER);
            /* the shortcut hint, only if it fits beside the centred label (big text or a narrow sidebar) */
            SIZE lsz, hsz;
            HGDIOBJ of = SelectObject(dc, g_ui_font);
            GetTextExtentPoint32W(dc, L"+   New thread", 14, &lsz);
            SelectObject(dc, g_small_font);
            GetTextExtentPoint32W(dc, L"Ctrl+N", 6, &hsz);
            SelectObject(dc, of);
            int label_right = (it->rc.left + it->rc.right + lsz.cx) / 2;
            if (label_right + S(14) < it->rc.right - S(12) - hsz.cx) {
                RECT hint = it->rc;
                hint.right -= S(12);
                draw_text(dc, L"Ctrl+N", &hint, g_small_font, C_DIM, DT_RIGHT | DT_VCENTER);
            }
            SelectClipRgn(dc, clip);
            continue;
        }
        if (it->rc.bottom < SB_LIST_TOP - S(4) || it->rc.top > rc->bottom) continue;
        if (it->kind == SB_CHIPS) {
            int counts[3] = { (it->sec >> 16) & 0xFF, (it->sec >> 8) & 0xFF, it->sec & 0xFF };
            static const wchar_t *names[3] = { L"Needs you", L"Working", L"Unread" };
            COLORREF cols[3] = { C_ATTENTION, C_GREEN, C_ACCENT };
            int x = it->rc.left;
            for (int k = 0; k < 3; k++) {
                SetRectEmpty(&g_qf_rc[k]);
                if (!counts[k] && g_qf != k + 1) continue;   /* nothing to filter by: leave room for the label dots */
                wchar_t lab[40];
                _snwprintf(lab, 39, L"%ls %d", names[k], counts[k]);
                lab[39] = 0;
                HGDIOBJ of = SelectObject(dc, g_small_font);
                SIZE sz;
                GetTextExtentPoint32W(dc, lab, (int)wcslen(lab), &sz);
                SelectObject(dc, of);
                SetRect(&g_qf_rc[k], x, it->rc.top, x + sz.cx + S(18), it->rc.bottom);
                BOOL on = g_qf == k + 1;
                fill_round(dc, &g_qf_rc[k], on ? C_HOVER : C_CHROME, on ? cols[k] : C_BORDER, it->rc.bottom - it->rc.top);
                draw_text(dc, lab, &g_qf_rc[k], g_small_font, counts[k] || on ? (on ? C_TEXT : cols[k]) : C_DIM, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                x = g_qf_rc[k].right + S(6);
            }
            for (int k = 1; k < 6; k++) {   /* a dot per label in use: click to show only that label */
                SetRectEmpty(&g_lf_rc[k]);
                if (!(g_labels_used & (1 << k)) && g_lf != k) continue;
                SetRect(&g_lf_rc[k], x, it->rc.top, x + S(22), it->rc.bottom);
                if (g_lf == k) fill_round(dc, &g_lf_rc[k], C_HOVER, k_label_colors[k], it->rc.bottom - it->rc.top);
                draw_dot(dc, (g_lf_rc[k].left + g_lf_rc[k].right) / 2, (it->rc.top + it->rc.bottom) / 2, S(5), k_label_colors[k], FALSE);
                x += S(24);
            }
            continue;
        }
        if (it->kind == SB_BG) {   /* "  ↳ Run the full test suite · in the background, 3 steps" (roadmap 44a) */
            const Thread *st = it->t;
            if (it->sec >= st->bg.n) continue;
            const AtTask *bt = &st->bg.t[it->sec];
            wchar_t line[260], stat[60], *wd = utf8_to_wide(bt->desc), *wk = utf8_to_wide(bt->kind);
            _snwprintf(line, 259, L"\x21B3  %ls%ls%ls", wd ? wd : L"", wk && *wk ? L"  \x00B7  " : L"", wk ? wk : L"");
            line[259] = 0;
            if (bt->stopping) wcscpy(stat, L"stopping\x2026");   /* (roadmap 56) */
            else if (i == g_sb_hot) wcscpy(stat, L"Stop");   /* a click stops it */
            else if (bt->tool_uses) _snwprintf(stat, 59, L"in the background, %d step%ls", bt->tool_uses, bt->tool_uses == 1 ? L"" : L"s");
            else wcscpy(stat, L"in the background");
            free(wd); free(wk);
            RECT sr = it->rc, tr = it->rc;
            sr.right -= S(10);
            SIZE sz = { 0, 0 };
            HGDIOBJ of = SelectObject(dc, g_ui_font);
            GetTextExtentPoint32W(dc, stat, (int)wcslen(stat), &sz);
            SelectObject(dc, of);
            tr.left += S(24); tr.right = sr.right - sz.cx - S(10);
            draw_dot(dc, it->rc.left + S(14), (it->rc.top + it->rc.bottom) / 2, S(3), C_ACCENT, FALSE);
            draw_text(dc, line, &tr, g_ui_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            draw_text(dc, stat, &sr, g_ui_font, C_ACCENT, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            continue;
        }
        if (it->kind == SB_SUB) {   /* "  ↳ Find the auth code · Explore · 4 steps" */
            const Thread *st = it->t;
            if (it->sec >= st->nsubs) continue;
            int state = st->subs[it->sec].state;
            wchar_t line[200], stat[40], *wd = utf8_to_wide(st->subs[it->sec].desc), *wt = utf8_to_wide(st->subs[it->sec].type);
            int steps = st->subs[it->sec].steps;
            _snwprintf(line, 199, L"\x21B3  %ls%ls%ls", wd ? wd : L"", wt && *wt ? L"  \x00B7  " : L"", wt ? wt : L"");
            if (state == 2) wcscpy(stat, L"failed");
            else _snwprintf(stat, 39, L"%ls%d step%ls", state == 1 ? L"done, " : L"", steps, steps == 1 ? L"" : L"s");
            free(wd); free(wt);
            RECT sr = it->rc, tr = it->rc;
            sr.right -= S(10);
            SIZE sz = { 0, 0 };
            HGDIOBJ of = SelectObject(dc, g_ui_font);
            GetTextExtentPoint32W(dc, stat, (int)wcslen(stat), &sz);
            SelectObject(dc, of);
            tr.left += S(24); tr.right = sr.right - sz.cx - S(10);   /* the description gets what's left */
            if (state == 0) draw_dot(dc, it->rc.left + S(14), (it->rc.top + it->rc.bottom) / 2, S(3), C_ACCENT, FALSE);
            draw_text(dc, line, &tr, g_ui_font, state == 2 ? C_ERROR : state == 1 ? C_DIM : C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            draw_text(dc, stat, &sr, g_ui_font, state == 2 ? C_ERROR : state == 0 ? C_ACCENT : C_DIM, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            continue;
        }
        if (it->kind == SB_PROJECT) {   /* "SMALL_OS   main          3   +" */
            const SbProject *pj = &g_proj[it->sec];
            int hy = (it->rc.top + it->rc.bottom) / 2;
            if (hot) { RECT hr = { S(6), it->rc.top + S(2), it->rc.right - S(6), it->rc.bottom - S(2) }; fill_round(dc, &hr, C_ROW_HOT, C_ROW_HOT, S(8)); }
            draw_chevron(dc, S(21), hy, S(4), proj_collapsed(pj->key) ? 1 : 0, hot ? C_TEXT : C_DIM);
            int right = it->rc.right - S(14);
            if (hot) {   /* + : a new thread in this project */
                RECT pr2 = { right - S(18), hy - S(9), right, hy + S(9) };
                draw_text(dc, L"+", &pr2, g_ui_bold, C_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                right -= S(24);
            }
            wchar_t cnt[16];
            _snwprintf(cnt, 15, L"%d", pj->n);
            cnt[15] = 0;
            RECT cr2 = { right - S(30), it->rc.top, right, it->rc.bottom };
            draw_text(dc, cnt, &cr2, g_small_font, C_DIM, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            right -= S(34);
            if (pj->waiting || pj->busy) { draw_dot(dc, right - S(4), hy, S(3), pj->waiting ? C_ATTENTION : C_GREEN, FALSE); right -= S(14); }
            wchar_t name[MAX_PATH + 100];
            const Thread *lt = pj->latest;
            wchar_t *pbr = lt && lt->git_repo && lt->git_branch[0] ? utf8_to_wide(lt->git_branch) : NULL;
            _snwprintf(name, MAX_PATH + 99, L"%ls", path_basename(pj->folder));
            name[MAX_PATH + 99] = 0;
            RECT pnr = { S(32), it->rc.top, right, it->rc.bottom };
            HGDIOBJ of = SelectObject(dc, g_ui_bold);
            SIZE nsz;
            GetTextExtentPoint32W(dc, name, (int)wcslen(name), &nsz);
            SelectObject(dc, of);
            draw_text(dc, name, &pnr, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            if (pbr && pnr.left + nsz.cx + S(10) < right - S(20)) {
                RECT brr = { pnr.left + nsz.cx + S(10), it->rc.top, right, it->rc.bottom };
                draw_text(dc, pbr, &brr, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            free(pbr);
            continue;
        }
        if (it->kind == SB_HEADER) {
            int hy = (it->rc.top + it->rc.bottom) / 2;
            draw_chevron(dc, S(21), hy, S(4), g_sb_collapsed[it->sec] ? 1 : 0, hot ? C_TEXT : C_DIM);
            RECT tr = { S(32), it->rc.top, it->rc.right - S(16), it->rc.bottom };
            draw_text(dc, k_sec_names[it->sec], &tr, g_small_bold, hot ? C_TEXT : C_DIM, DT_LEFT | DT_VCENTER);
            tr.left = S(16);
            wchar_t cnt[16];
            _snwprintf(cnt, 15, L"%d", (int)(INT_PTR)it->t);
            cnt[15] = 0;
            draw_text(dc, cnt, &tr, g_small_font, C_DIM, DT_RIGHT | DT_VCENTER);
            continue;
        }
        Thread *t = it->t;
        BOOL sel = (t == g_cur);
        if (t->selected) {   /* part of a multi-selection */
            fill_round(dc, &it->rc, RGB(52, 40, 36), C_ACCENT, S(10));
        } else if (sel) {
            fill_round(dc, &it->rc, C_HOVER, C_HOVER, S(10));
            RECT bar = { it->rc.left, it->rc.top + S(10), it->rc.left + S(3), it->rc.bottom - S(10) };
            fill_rect(dc, &bar, C_ACCENT);
        } else if (hot) {
            fill_round(dc, &it->rc, C_ROW_HOT, C_ROW_HOT, S(10));
        }
        int x = it->rc.left + S(14);
        int line1 = it->rc.top + S(16), line2 = it->rc.top + S(35);
        if (t->label) {   /* the label: a coloured stripe on the right edge */
            RECT lbr = { it->rc.right - S(4), it->rc.top + S(8), it->rc.right - S(1), it->rc.bottom - S(8) };
            fill_rect(dc, &lbr, k_label_colors[t->label]);
        }
        draw_dot(dc, x + S(4), line1, S(4), thread_dot(t), thread_section(t) == SEC_DONE);

        /* right side: elapsed for active threads, else relative time */
        wchar_t when[24];
        if (content_match(t)) {
            _snwprintf(when, 23, t->search_hits == 1 ? L"1 hit" : L"%d hits", t->search_hits > 999 ? 999 : t->search_hits);
            when[23] = 0;
        } else if (t->session.approval_id) {
            wcscpy(when, L"approve");
        } else if (t->tn.ask.id) {   /* a question waiting (roadmap 39a) */
            wcscpy(when, L"answer");
        } else if (t->session.busy) {
            _snwprintf(when, 23, L"%lus", (unsigned long)((GetTickCount() - t->session.turn_start) / 1000));
            when[23] = 0;
        } else rel_time(t->updated, when, 24);
        RECT wr = { it->rc.right - S(70), it->rc.top + S(6), it->rc.right - S(12), it->rc.top + S(26) };
        draw_text(dc, when, &wr, thread_needs_you(t) ? g_small_bold : g_small_font,
                  thread_needs_you(t) ? C_ATTENTION : t->session.busy ? C_ACCENT : C_DIM, DT_RIGHT | DT_VCENTER);

        RECT tr = { x + S(16), it->rc.top + S(6), it->rc.right - S(56), it->rc.top + S(26) };
        draw_text(dc, WT(t->title), &tr, t->unread ? g_ui_bold : g_ui_font, sel || t->unread ? C_TEXT : RGB(196, 199, 205),
                  DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

        wchar_t sub[MAX_PATH + 100];
        wchar_t *model = utf8_to_wide(t->model);
        wchar_t us[48];
        usage_text(t, us, 48, TRUE);
        if (content_match(t)) {
            _snwprintf(sub, MAX_PATH + 99, L"%ls", t->search_snip);
        } else {
        wchar_t where[MAX_PATH + 8];
        if (t->wt_main[0]) { wchar_t *wb = utf8_to_wide(t->wt_branch); _snwprintf(where, MAX_PATH + 7, L"\x2387 %ls", wb ? wb : L""); where[MAX_PATH + 7] = 0; free(wb); }
        else wcscpy(where, path_basename(WT(t->folder)));
        _snwprintf(sub, MAX_PATH + 99, L"%ls  \x00B7  %ls%ls%ls%ls%ls", k_prov_names[t->provider], where,
                   model && *model ? L"  \x00B7  " : L"", model ? model : L"", us[0] ? L"  \x00B7  " : L"", us);
        if (t->after_uid[0]) {   /* queued behind another thread (features/pipeline.c) */
            Thread *wa = thread_by_uid(t->after_uid);
            _snwprintf(sub, MAX_PATH + 99, L"waits for: %.60ls", wa ? WT(wa->title) : L"a thread");
        }
        }
        sub[MAX_PATH + 99] = 0;
        free(model);
        RECT sr = { x + S(16), line2 - S(9), it->rc.right - S(26), line2 + S(9) };
        draw_text(dc, sub, &sr, g_small_font, content_match(t) ? C_ATTENTION : C_DIM, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        if (t->unread) draw_dot(dc, it->rc.right - S(18), line2, S(3), C_ACCENT, FALSE);
    }
    SelectClipRgn(dc, NULL);
    DeleteObject(clip);

    if (g_sb_n <= 1) {
        RECT er = { S(16), SB_LIST_TOP, rc->right - S(16), SB_LIST_TOP + S(30) };
        draw_text(dc, g_filter[0] ? L"No matching threads" : L"No threads yet", &er, g_small_font, C_DIM, DT_LEFT | DT_VCENTER);
    }
    /* filter box */
    RECT fr = { S(12), S(98), rc->right - 1 - S(12), S(98) + S(34) };
    fill_round(dc, &fr, C_BG, GetFocus() == g_sb_filter ? C_ACCENT : C_BORDER, S(10));
}

static void show_settings_menu(POINT pt)
{
    HMENU m = CreatePopupMenu();
    wchar_t z[64];
    AppendMenuW(m, MF_STRING | (g_show_reasoning ? MF_CHECKED : 0), IDM_SET_REASONING, L"Show reasoning\tCtrl+Shift+R");
    AppendMenuW(m, MF_STRING | (g_notifications ? MF_CHECKED : 0), IDM_SET_NOTIFY, L"Desktop notifications");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    _snwprintf(z, 63, L"Zoom: %d%%", g_zoom);
    z[63] = 0;
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, z);
    AppendMenuW(m, MF_STRING, IDM_ZOOM_IN, L"Zoom in\tCtrl+=");
    AppendMenuW(m, MF_STRING, IDM_ZOOM_OUT, L"Zoom out\tCtrl+-");
    AppendMenuW(m, MF_STRING, IDM_ZOOM_RESET, L"Reset zoom\tCtrl+0");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    HMENU fm = fonts_menu();
    AppendMenuW(m, MF_POPUP, (UINT_PTR)fm, L"Fonts");
    HMENU hk = CreatePopupMenu();
    for (int i = 0; i < N_HOTKEYS; i++)
        AppendMenuW(hk, MF_STRING | (g_hotkey == i ? MF_CHECKED : 0), 7700 + i, k_hotkeys[i].name);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)hk, g_hotkey_failed ? L"Global hotkey (in use by another app)" : L"Global hotkey");
    MenuCtx mc = { g_cur, NULL, -1, NULL, NULL, pt };
    menu_append(m, MENU_SETTINGS, &mc, MENU_BASE_SETTINGS, 0, 99);   /* the features' toggles (ui/menus.h) */
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_SET_USAGE, L"Usage\x2026");
    menu_append(m, MENU_SETTINGS, &mc, MENU_BASE_SETTINGS, 100, 199);
    AppendMenuW(m, MF_STRING, IDM_TIDY_30, L"Archive completed threads older than 30 days");
    AppendMenuW(m, MF_STRING, IDM_SET_DATADIR, L"Open data folder");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 7720, L"Quit c3code");
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (fonts_command(cmd)) return;
    if (cmd >= 7700 && cmd < 7700 + N_HOTKEYS) {   /* the global hotkey preset */
        g_hotkey = cmd - 7700;
        hotkey_register();
        if (!g_hotkey_failed && g_hotkey > 0) {
            _snwprintf(g_flash, 119, L"Press %ls anywhere to bring up c3code", k_hotkeys[g_hotkey].name);
            g_flash[119] = 0;
            g_flash_tick = GetTickCount();
            InvalidateRect(g_hwnd, &g_rc_status, FALSE);
        }
        save_index();
        return;
    }
    if (menu_run(MENU_SETTINGS, (UINT)cmd, MENU_BASE_SETTINGS, &mc)) return;
    switch (cmd) {
    case IDM_SET_REASONING: toggle_reasoning(); break;
    case IDM_SET_NOTIFY:    g_notifications = !g_notifications; save_index(); break;
    case IDM_ZOOM_IN:       set_zoom(g_zoom + 10); break;
    case IDM_ZOOM_OUT:      set_zoom(g_zoom - 10); break;
    case IDM_ZOOM_RESET:    set_zoom(100); break;
    case IDM_SET_USAGE:     usage_open(); break;
    case 7720: quit_app(); break;
    case IDM_TIDY_30:       tidy_completed(30); break;
    case IDM_SET_DATADIR:   ShellExecuteW(g_hwnd, L"open", g_data_dir, NULL, NULL, SW_SHOWNORMAL); break;
    }
}

static int sb_hit(int x, int y)
{
    RECT rc;
    GetClientRect(g_sidebar, &rc);
    sb_build(rc.right - 1);
    for (int i = 0; i < g_sb_n; i++) {
        if (g_sb[i].kind != SB_NEW && y < SB_LIST_TOP - S(4)) continue;
        POINT p = { x, y };
        if (PtInRect(&g_sb[i].rc, p)) return i;
    }
    return -1;
}

static void sb_clamp_scroll(void)
{
    RECT rc;
    GetClientRect(g_sidebar, &rc);
    int view = rc.bottom - SB_LIST_TOP;
    int maxs = g_sb_content - view + S(20);
    if (g_sb_scroll > maxs) g_sb_scroll = maxs;
    if (g_sb_scroll < 0) g_sb_scroll = 0;
}

/* inline rename */
HWND g_rename;
static Thread *g_rename_t;

static void end_rename(BOOL commit)
{
    if (!g_rename) return;
    HWND e = g_rename;
    g_rename = NULL;
    if (commit && g_rename_t) {
        wchar_t buf[128];
        GetWindowTextW(e, buf, 128);
        if (buf[0]) { wset(g_rename_t->title, sizeof g_rename_t->title, buf); save_index(); set_window_title(); }
    }
    g_rename_t = NULL;
    DestroyWindow(e);
    invalidate_chrome();
    SetFocus(g_input);
}

static LRESULT CALLBACK rename_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { end_rename(TRUE); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { end_rename(FALSE); return 0; }
    if (msg == WM_CHAR && (wp == '\r' || wp == 27)) return 0;
    if (msg == WM_KILLFOCUS) { LRESULT r = DefSubclassProc(h, msg, wp, lp); PostMessageW(g_sidebar, WM_APP + 10, 0, 0); return r; }
    return DefSubclassProc(h, msg, wp, lp);
}

void begin_rename(Thread *t)
{
    end_rename(FALSE);
    RECT rc;
    GetClientRect(g_sidebar, &rc);
    sb_build(rc.right - 1);
    for (int i = 0; i < g_sb_n; i++) {
        if (g_sb[i].kind != SB_ROW || g_sb[i].t != t) continue;
        RECT r = g_sb[i].rc;
        int shift = r.top < SB_LIST_TOP ? r.top - SB_LIST_TOP - S(8) : r.bottom > rc.bottom ? r.bottom - rc.bottom + S(8) : 0;
        if (shift) {
            int before = g_sb_scroll;
            g_sb_scroll += shift;
            sb_clamp_scroll();
            InvalidateRect(g_sidebar, NULL, FALSE);
            if (g_sb_scroll != before) { begin_rename(t); return; }
        }
        g_rename_t = t;
        g_rename = CreateWindowExW(0, L"EDIT", WT(t->title), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                   r.left + S(28), r.top + S(6), r.right - r.left - S(40), S(22),
                                   g_sidebar, (HMENU)(INT_PTR)ID_RENAME, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_rename, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        SendMessageW(g_rename, EM_SETSEL, 0, -1);
        SendMessageW(g_rename, EM_LIMITTEXT, 120, 0);
        SetWindowSubclass(g_rename, rename_proc, 1, 0);
        SetFocus(g_rename);
        return;
    }
}

static LRESULT CALLBACK filter_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { SetWindowTextW(h, L""); SetFocus(g_input); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {   /* open the first match */
        RECT rc;
        GetClientRect(g_sidebar, &rc);
        sb_build(rc.right - 1);
        for (int i = 0; i < g_sb_n; i++) if (g_sb[i].kind == SB_ROW) { thread_select(g_sb[i].t); break; }
        return 0;
    }
    if (msg == WM_CHAR && (wp == '\r' || wp == 27)) return 0;
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) InvalidateRect(g_sidebar, NULL, FALSE);
    return DefSubclassProc(h, msg, wp, lp);
}

static BOOL g_sb_dragging;

static BOOL sb_on_edge(HWND h, int x)
{
    RECT rc;
    GetClientRect(h, &rc);
    return x >= rc.right - S(5);
}

/* ---- for screen readers (ui/accessible.c, roadmap 30a): the list as an outline: sections and projects, the threads in
 * them, a running thread's subagents; the current thread selected; a click's action as the default action ---- */
static int sb_acc_count(HWND h) { RECT rc; GetClientRect(h, &rc); sb_build(rc.right - 1); return g_sb_n; }

static const wchar_t *sb_acc_status(const Thread *t)
{
    return thread_needs_you(t) ? L"needs you" : t->session.busy ? L"working" : t->unread ? L"unread" : thread_section(t) == SEC_DONE ? L"done" : L"idle";
}

static BOOL sb_acc_item(HWND h, int i, AccItem *o)
{
    (void)h;
    if (i < 0 || i >= g_sb_n) return FALSE;
    const SbItem *it = &g_sb[i];
    o->rc = it->rc;
    switch (it->kind) {
    case SB_NEW:
        wcscpy(o->name, L"New thread");
        o->role = ROLE_SYSTEM_PUSHBUTTON;
        wcscpy(o->action, L"Press");
        wcscpy(o->keys, L"Ctrl+N");
        break;
    case SB_CHIPS: {
        int needs = (it->sec >> 16) & 0xFF, working = (it->sec >> 8) & 0xFF, unread = it->sec & 0xFF;
        wcscpy(o->name, L"Quick filters");
        _snwprintf(o->desc, 399, L"%d need%ls you, %d working, %d unread%ls", needs, needs == 1 ? L"s" : L"", working, unread,
                   g_qf == 1 ? L"; showing: needs you" : g_qf == 2 ? L"; showing: working" : g_qf == 3 ? L"; showing: unread" : L"");
        o->role = ROLE_SYSTEM_STATICTEXT;
        o->state = STATE_SYSTEM_READONLY;
        break;
    }
    case SB_HEADER: {
        BOOL shut = g_sb_collapsed[it->sec] && !g_filter[0];
        _snwprintf(o->name, 399, L"%ls, %d", k_sec_names[it->sec], (int)(INT_PTR)it->t);
        o->role = ROLE_SYSTEM_OUTLINEITEM;
        o->state = shut ? STATE_SYSTEM_COLLAPSED : STATE_SYSTEM_EXPANDED;
        wcscpy(o->value, L"1");
        wcscpy(o->action, shut ? L"Expand" : L"Collapse");
        break;
    }
    case SB_PROJECT: {
        const SbProject *pj = &g_proj[it->sec];
        BOOL shut = proj_collapsed(pj->key) && !g_filter[0];
        _snwprintf(o->name, 399, L"%ls, %d thread%ls", path_basename(pj->folder), pj->n, pj->n == 1 ? L"" : L"s");
        _snwprintf(o->desc, 399, L"%ls%ls%ls", pj->folder, pj->waiting ? L"; needs you" : L"", pj->busy ? L"; working" : L"");
        o->role = ROLE_SYSTEM_OUTLINEITEM;
        o->state = shut ? STATE_SYSTEM_COLLAPSED : STATE_SYSTEM_EXPANDED;
        wcscpy(o->value, L"1");
        wcscpy(o->action, shut ? L"Expand" : L"Collapse");
        break;
    }
    case SB_BG: {   /* roadmap 44a */
        const Thread *st = it->t;
        if (it->sec >= st->bg.n) return FALSE;
        const AtTask *bt = &st->bg.t[it->sec];
        wchar_t *wd = utf8_to_wide(bt->desc), *wk = utf8_to_wide(bt->kind);
        _snwprintf(o->name, 399, L"Background task: %ls%ls%ls", wd ? wd : L"", wk && *wk ? L", " : L"", wk ? wk : L"");
        if (bt->stopping) wcscpy(o->desc, L"stopping");
        else _snwprintf(o->desc, 399, L"running, %d step%ls", bt->tool_uses, bt->tool_uses == 1 ? L"" : L"s");
        free(wd); free(wk);
        o->role = ROLE_SYSTEM_OUTLINEITEM;
        wcscpy(o->value, L"3");
        if (!bt->stopping) wcscpy(o->action, L"Stop");   /* (roadmap 56) */
        break;
    }
    case SB_SUB: {
        const Thread *st = it->t;
        if (it->sec >= st->nsubs) return FALSE;
        wchar_t *wd = utf8_to_wide(st->subs[it->sec].desc), *wt = utf8_to_wide(st->subs[it->sec].type);
        int state = st->subs[it->sec].state, steps = st->subs[it->sec].steps;
        _snwprintf(o->name, 399, L"Subagent: %ls%ls%ls", wd ? wd : L"", wt && *wt ? L", " : L"", wt ? wt : L"");
        if (state == 2) wcscpy(o->desc, L"failed");
        else _snwprintf(o->desc, 399, L"%ls%d step%ls", state == 1 ? L"done, " : L"working, ", steps, steps == 1 ? L"" : L"s");
        free(wd); free(wt);
        o->role = ROLE_SYSTEM_OUTLINEITEM;
        wcscpy(o->value, L"3");
        wcscpy(o->action, L"Show its steps");
        break;
    }
    default: {   /* SB_ROW: a thread */
        const Thread *t = it->t;
        wchar_t *model = utf8_to_wide(t->model);
        wchar_t where[MAX_PATH + 8];
        if (t->wt_main[0]) { wchar_t *wb = utf8_to_wide(t->wt_branch); _snwprintf(where, MAX_PATH + 7, L"worktree %ls", wb ? wb : L""); where[MAX_PATH + 7] = 0; free(wb); }
        else wcscpy(where, path_basename(WT(t->folder)));
        _snwprintf(o->name, 399, L"%ls", WT(t->title));
        wchar_t said[300] = L"";
        if (content_match(t)) _snwprintf(said, 299, L"; matches your filter: said %d time%ls, first: %ls", t->search_hits, t->search_hits == 1 ? L"" : L"s", t->search_snip);   /* (as the list shows it, roadmap 124) */
        _snwprintf(o->desc, 399, L"%ls; %ls; %ls%ls%ls%ls", sb_acc_status(t), k_prov_names[t->provider], where, model && *model ? L"; " : L"", model ? model : L"", said);
        free(model);
        o->role = ROLE_SYSTEM_OUTLINEITEM;
        o->state = STATE_SYSTEM_SELECTABLE | (t == g_cur ? STATE_SYSTEM_SELECTED : 0) | (t->selected ? STATE_SYSTEM_MARQUEED : 0);
        wcscpy(o->value, L"2");   /* (under its section or project) */
        wcscpy(o->action, L"Open");
        break;
    }
    }
    return TRUE;
}

static int sb_acc_hit(HWND h, POINT p) { (void)h; return sb_hit(p.x, p.y); }

static void sb_activate(int hit)   /* what a click does on an item (a screen reader's default action too) */
{
    if (hit < 0 || hit >= g_sb_n) return;
    SbItem *it = &g_sb[hit];
    if (it->kind == SB_NEW) thread_new_and_select();
    else if (it->kind == SB_HEADER) { g_sb_collapsed[it->sec] = !g_sb_collapsed[it->sec]; sb_clamp_scroll(); InvalidateRect(g_sidebar, NULL, FALSE); acc_event(g_sidebar, EVENT_OBJECT_STATECHANGE, hit); acc_event(g_sidebar, EVENT_OBJECT_REORDER, -1); }
    else if (it->kind == SB_SUB) replay_open_sub(it->t, it->sec);
    else if (it->kind == SB_BG) {   /* stop this background task (roadmap 56): it says when it has */
        Thread *bt = it->t;
        if (it->sec < bt->bg.n && !bt->bg.t[it->sec].stopping) {
            char id[64];
            snprintf(id, sizeof id, "%s", bt->bg.t[it->sec].id);
            if (turn_stop_task(&bt->tn, id)) {
                at_stopping(&bt->bg, id);
                char *d = bt->bg.t[it->sec].desc, m[300];
                snprintf(m, sizeof m, "Stopping the background task: %s", d);
                acc_announce_a(m);
                InvalidateRect(g_sidebar, NULL, FALSE);
            }
        }
    }
    else if (it->kind == SB_PROJECT) {
        proj_set_collapsed(g_proj[it->sec].key, !proj_collapsed(g_proj[it->sec].key));
        save_index();
        sb_clamp_scroll();
        InvalidateRect(g_sidebar, NULL, FALSE);
        acc_event(g_sidebar, EVENT_OBJECT_STATECHANGE, hit);
        acc_event(g_sidebar, EVENT_OBJECT_REORDER, -1);
    } else if (it->kind == SB_ROW) { if (content_match(it->t)) open_search_hit(it->t); else thread_select(it->t); }
}

static BOOL sb_acc_act(HWND h, int i)
{
    if (i < 0 || i >= g_sb_n || g_sb[i].kind == SB_CHIPS) return FALSE;
    PostMessageW(h, WM_APP + 40, (WPARAM)i, 0);   /* (after the screen reader's call returns) */
    return TRUE;
}

static const wchar_t *sb_acc_name(HWND h) { (void)h; return L"Threads"; }
static const AccSource k_sb_acc = { ROLE_SYSTEM_OUTLINE, sb_acc_name, sb_acc_count, sb_acc_item, NULL, sb_acc_hit, sb_acc_act, NULL };

void acc_thread_selected(void)   /* the current thread's row and tab, selected (a screen reader follows) */
{
    if (!g_cur) return;
    if (g_sidebar) {
        sb_acc_count(g_sidebar);
        for (int i = 0; i < g_sb_n; i++) if (g_sb[i].kind == SB_ROW && g_sb[i].t == g_cur) { acc_event(g_sidebar, EVENT_OBJECT_SELECTION, i); break; }
    }
    for (int i = 0; g_tabs && i < g_ntabs; i++) if (g_tabs_list[i] == g_cur) { acc_event(g_tabs, EVENT_OBJECT_SELECTION, i); break; }
}

LRESULT CALLBACK sidebar_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_GETOBJECT: { LRESULT r = acc_window(h, wp, lp, &k_sb_acc); if (r) return r; break; }
    case WM_APP + 40: sb_activate((int)wp); return 0;
    case WM_SETCURSOR: {
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(h, &pt);
        if (LOWORD(lp) == HTCLIENT && (g_sb_dragging || sb_on_edge(h, pt.x))) {
            SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_SIZEWE));
            return TRUE;
        }
        break;
    }
    case WM_CREATE: {
        int fh = font_height(g_ui_font);
        g_sb_filter = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, S(26), S(98) + (S(34) - fh) / 2,
                                      S(200), fh, h, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_sb_filter, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        SendMessageW(g_sb_filter, EM_SETCUEBANNER, TRUE, (LPARAM)L"Filter threads   (Ctrl+P)");
        SetWindowSubclass(g_sb_filter, filter_proc, 1, 0);
        acc_label(g_sb_filter, NULL, L"Filter threads");
        return 0;
    }
    case WM_COMMAND:
        if ((HWND)lp == g_sb_filter && HIWORD(wp) == EN_CHANGE) {
            GetWindowTextW(g_sb_filter, g_filter, 128);
            g_search_gen++;   /* old results no longer apply */
            SetTimer(h, 42, 300, NULL);   /* search conversations once typing pauses */
            g_sb_scroll = 0;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_PAINT: buffered_paint(h, sb_paint); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        if (g_sb_dragging) {   /* resize: the sidebar follows the mouse */
            int px = GET_X_LPARAM(lp);
            int pref = MulDiv(px, 96, g_dpi);
            if (pref < 200) pref = 200;
            if (pref > 480) pref = 480;
            if (pref != g_sidebar_pref) { g_sidebar_pref = pref; layout(); }
            return 0;
        }
        int hit = sb_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (hit >= 0 && g_sb[hit].kind == SB_ROW) {   /* the full title, agent and folder */
            Thread *t = g_sb[hit].t;
            wchar_t tip[600];
            _snwprintf(tip, 599, L"%ls\n%ls  \x00B7  %ls", WT(t->title), k_prov_names[t->provider], WT(t->folder));
            tip[599] = 0;
            tip_hover(h, tip);
        } else if (hit >= 0 && g_sb[hit].kind == SB_PROJECT) {
            wchar_t tip[MAX_PATH + 80];
            _snwprintf(tip, MAX_PATH + 79, L"%ls\nClick to collapse \x00B7 + for a new thread \x00B7 right-click for more", g_proj[g_sb[hit].sec].folder);
            tip[MAX_PATH + 79] = 0;
            tip_hover(h, tip);
        } else tip_hover(h, NULL);
        if (hit != g_sb_hot) { g_sb_hot = hit; InvalidateRect(h, NULL, FALSE); track_leave(h); }
        return 0;
    }
    case WM_MOUSELEAVE: g_sb_hot = -1; tip_hover(NULL, NULL); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_LBUTTONUP:
        if (g_sb_dragging) {
            g_sb_dragging = FALSE;
            ReleaseCapture();
            save_index();
            SetTimer(g_hwnd, TIMER_REFLOW, 250, NULL);   /* transcripts re-flow to the new width */
        }
        return 0;
    case WM_LBUTTONDOWN: {
        if (sb_on_edge(h, GET_X_LPARAM(lp))) {
            g_sb_dragging = TRUE;
            SetCapture(h);
            return 0;
        }
        if (GET_Y_LPARAM(lp) < S(46)) {   /* the brand row opens settings */
            POINT pt = { S(16), S(46) };
            ClientToScreen(h, &pt);
            show_settings_menu(pt);
            return 0;
        }
        int hit = sb_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (hit < 0) { clear_selection(); return 0; }
        SbItem *it = &g_sb[hit];
        static int anchor = -1;   /* Shift+click selects from here */
        BOOL ctrl = (wp & MK_CONTROL) != 0, shift = (wp & MK_SHIFT) != 0;
        if (it->kind == SB_ROW && (ctrl || shift)) {
            if (shift && anchor >= 0 && anchor < g_sb_n) {
                int a = anchor < hit ? anchor : hit, b2 = anchor < hit ? hit : anchor;
                if (!ctrl) for (int i = 0; i < g_nthreads; i++) g_threads[i]->selected = FALSE;
                for (int i = a; i <= b2; i++) if (g_sb[i].kind == SB_ROW) g_sb[i].t->selected = TRUE;
            } else {
                it->t->selected = !it->t->selected;
                anchor = hit;
            }
            Thread *sel[MAX_THREADS];
            int n = selected_threads(sel);
            _snwprintf(g_flash, 119, n ? L"%d selected \x2014 right-click for actions, click a thread to clear" : L"", n);
            g_flash[119] = 0;
            g_flash_tick = GetTickCount();
            InvalidateRect(g_hwnd, &g_rc_status, FALSE);
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        anchor = hit;
        { Thread *sel[MAX_THREADS]; if (selected_threads(sel)) clear_selection(); }
        if (it->kind == SB_NEW || it->kind == SB_HEADER || it->kind == SB_SUB || it->kind == SB_ROW) sb_activate(hit);
        else if (it->kind == SB_CHIPS) {
            POINT cp = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            for (int k = 0; k < 3; k++) if (PtInRect(&g_qf_rc[k], cp)) { g_qf = g_qf == k + 1 ? 0 : k + 1; sb_clamp_scroll(); InvalidateRect(h, NULL, FALSE); }
            for (int k = 1; k < 6; k++) if (PtInRect(&g_lf_rc[k], cp)) { g_lf = g_lf == k ? 0 : k; sb_clamp_scroll(); InvalidateRect(h, NULL, FALSE); }
        }
        else if (it->kind == SB_PROJECT) {
            const SbProject *pj = &g_proj[it->sec];
            if (GET_X_LPARAM(lp) >= it->rc.right - S(38)) {   /* + : new thread in this folder */
                wchar_t folder[MAX_PATH];
                wcscpy(folder, pj->folder);
                thread_new_and_select();
                if (g_cur) set_thread_folder(g_cur, folder);
            } else sb_activate(hit);
        }
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        if (sb_on_edge(h, GET_X_LPARAM(lp))) {   /* double-click the edge: default width */
            g_sidebar_pref = 268;
            layout();
            save_index();
            SetTimer(g_hwnd, TIMER_REFLOW, 250, NULL);
            return 0;
        }
        int hit = sb_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (hit >= 0 && g_sb[hit].kind == SB_ROW) begin_rename(g_sb[hit].t);
        return 0;
    }
    case WM_RBUTTONUP: {
        int hit = sb_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ClientToScreen(h, &p);
        if (hit >= 0 && g_sb[hit].kind == SB_ROW) {
            if (g_sb[hit].t->selected) bulk_menu(p);   /* on a selection: act on all of it */
            else thread_context_menu(g_sb[hit].t, p, FALSE);
        } else if (hit >= 0 && g_sb[hit].kind == SB_HEADER) {
            section_menu(g_sb[hit].sec, p);
        } else if (hit >= 0 && g_sb[hit].kind == SB_PROJECT) {
            project_menu(g_sb[hit].sec, p);
        }
        return 0;
    }
    case WM_MOUSEWHEEL:
        g_sb_scroll -= GET_WHEEL_DELTA_WPARAM(wp) * S(52) / WHEEL_DELTA;
        sb_clamp_scroll();
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_SIZE: {
        int fh = font_height(g_ui_font);
        if (g_sb_filter) MoveWindow(g_sb_filter, S(26), S(98) + (S(34) - fh) / 2, LOWORD(lp) - 1 - S(52), fh, TRUE);
        sb_clamp_scroll();
        return 0;
    }
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        if ((HWND)lp == g_sb_filter) { SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg; }
        SetBkColor((HDC)wp, C_PANEL);
        return (LRESULT)g_br_panel;
    case WM_APP + 10: end_rename(TRUE); return 0;
    case WM_TIMER:
        if (wp == 42) { KillTimer(h, 42); search_start(); }
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* ---- its menu items (ui/menus.h) ---- */

static BOOL mi_projects_checked(const MenuCtx *c) { (void)c; return g_sb_projects; }
static void mi_projects_run(const MenuCtx *c) { (void)c; g_sb_projects = !g_sb_projects; save_index(); invalidate_chrome(); }
MENU_ITEM(k_mi_projects, MENU_SETTINGS, 20, L"Group threads by project", NULL, NULL, NULL, mi_projects_checked, mi_projects_run)
