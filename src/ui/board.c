#include "app/c3.h"

/* this file's own functions */
static int board_col_of(const Thread *t);
static BOOL board_in_project(const wchar_t *folder);
static void board_build(void);
static void board_layout(RECT *client);
static int board_col_at(RECT *client, int x);
static void board_card_text(const BCard *bc, wchar_t *title, wchar_t *sub, wchar_t *foot, COLORREF *stripe);
static void board_paint(HWND h, HDC dc);
static void board_open_card(int i);
static void board_move(int i, int col);
static void board_add_card(void);
static void board_card_menu(int i, POINT pt);
static int board_hit(int x, int y);
static LRESULT CALLBACK board_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static void cmd_board_run(Thread *t);

/* c3code: ui/board.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- the board: all the work by stage ---------- */

static const wchar_t *k_bcol[BC_COUNT] = { L"Backlog", L"Queued", L"Working", L"Needs you", L"Review", L"Done" };

   /* ref: thread id / backlog index / batch task index */
static BCard g_bc[400];
static int g_nbc, g_bsel = -1, g_bdrag = -1, g_bdrop = -1, g_bscroll[BC_COUNT];
static POINT g_bdown;
static BOOL g_bdragging;
HWND g_boardwin;
wchar_t g_bproj[MAX_PATH];   /* the project filter ("" = all) */
static RECT g_bproj_rc, g_badd_rc, g_bimp_rc;

static int board_col_of(const Thread *t)   /* work/board_rules decides; this gathers the facts */
{
    Loop *L = t->loop_id ? loop_by_id(t->loop_id) : NULL;
    BoardFacts f = { t->session.approval_id != 0, L && (L->state == LS_PAUSED || L->state == LS_STUCK), t->session.busy, L && loop_active(L), t->board_stage,
                     t->wt_main[0] && t->has_messages };
    return board_column(&f);
}

static BOOL board_in_project(const wchar_t *folder)
{
    if (!g_bproj[0]) return TRUE;
    wchar_t a[MAX_PATH], b[MAX_PATH];
    proj_key(folder, a);
    proj_key(g_bproj, b);
    return !wcscmp(a, b);
}

static void board_build(void)
{
    g_nbc = 0;
    int max = (int)(sizeof g_bc / sizeof g_bc[0]);
    for (int i = 0; i < cJSON_GetArraySize(g_backlog) && g_nbc < max; i++) {
        cJSON *it = cJSON_GetArrayItem(g_backlog, i);
        wchar_t f[MAX_PATH];
        utf8_to_wbuf(jstr(it, "folder") ? jstr(it, "folder") : "", f, MAX_PATH);
        if (!board_in_project(f)) continue;
        g_bc[g_nbc++] = (BCard){ CK_BACKLOG, BC_BACKLOG, i, { 0 } };
    }
    if (g_batch.active || g_batch.n)
        for (int i = 0; i < g_batch.n && g_nbc < max; i++)
            if (g_batch.tasks[i].state == BT_QUEUED && board_in_project(WT(g_batch.folder))) g_bc[g_nbc++] = (BCard){ CK_QUEUED, BC_QUEUED, i, { 0 } };
    static BoardThread list[MAX_THREADS];   /* work/board_core: newest first, the recent Done ones */
    int n = 0;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (t->archived || !t->has_messages || t->scratch_for) continue;
        if (!board_in_project(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder))) continue;
        list[n++] = (BoardThread){ t->id, board_col_of(t), (long long)t->updated };
    }
    n = board_pick_threads(list, n, (long long)time(NULL));
    for (int i = 0; i < n && g_nbc < max; i++) g_bc[g_nbc++] = (BCard){ CK_THREAD, list[i].col, list[i].id, { 0 } };
}

static void board_layout(RECT *client)
{
    int top = S(56), colw = (client->right - S(24) - S(10) * (BC_COUNT - 1)) / BC_COUNT;
    int y[BC_COUNT];
    for (int c = 0; c < BC_COUNT; c++) y[c] = top + S(40) - g_bscroll[c];
    for (int i = 0; i < g_nbc; i++) {
        int c = g_bc[i].col, x = S(12) + c * (colw + S(10));
        SetRect(&g_bc[i].rc, x + S(6), y[c], x + colw - S(6), y[c] + S(78));
        y[c] += S(86);
    }
}

static int board_col_at(RECT *client, int x)
{
    int colw = (client->right - S(24) - S(10) * (BC_COUNT - 1)) / BC_COUNT;
    int c = (x - S(12)) / (colw + S(10));
    return c < 0 ? 0 : c >= BC_COUNT ? BC_COUNT - 1 : c;
}

static void board_card_text(const BCard *bc, wchar_t *title, wchar_t *sub, wchar_t *foot, COLORREF *stripe)
{
    *stripe = 0;
    title[0] = sub[0] = foot[0] = 0;
    if (bc->kind == CK_BACKLOG) {
        cJSON *it = cJSON_GetArrayItem(g_backlog, bc->ref);
        char line[300];
        first_line(jstr(it, "text") ? jstr(it, "text") : "", line, sizeof line, 120);
        utf8_to_wbuf(line, title, 200);
        wchar_t f[MAX_PATH];
        utf8_to_wbuf(jstr(it, "folder") ? jstr(it, "folder") : "", f, MAX_PATH);
        _snwprintf(sub, 199, L"%ls", path_basename(f));
        const cJSON *iss = cJSON_GetObjectItemCaseSensitive(it, "issue");
        if (cJSON_IsNumber(iss)) _snwprintf(foot, 199, L"GitHub #%d  \x00B7  drag to Working to start it", iss->valueint);
        else if (jstr(it, "linear")) _snwprintf(foot, 199, L"Linear %hs  \x00B7  drag to Working to start it", jstr(it, "linear"));
        else wcscpy(foot, L"Drag to Working to start it");
        return;
    }
    if (bc->kind == CK_QUEUED) {
        char line[300];
        first_line(g_batch.tasks[bc->ref].text, line, sizeof line, 120);
        utf8_to_wbuf(line, title, 200);
        _snwprintf(sub, 199, L"%ls  \x00B7  %ls", k_prov_names[g_batch.provider], path_basename(WT(g_batch.folder)));
        wcscpy(foot, L"Task batch: waiting for a slot");
        return;
    }
    Thread *t = thread_by_id(bc->ref);
    if (!t) return;
    _snwprintf(title, 199, L"%ls", WT(t->title));
    title[199] = 0;
    wchar_t *br = t->wt_main[0] ? utf8_to_wide(t->wt_branch) : NULL;
    _snwprintf(sub, 199, L"%ls  \x00B7  %ls%ls%ls", k_prov_names[t->provider], path_basename(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder)),
               br ? L"  \x00B7  \x2387 " : L"", br ? br : L"");
    sub[199] = 0;
    free(br);
    Loop *L = t->loop_id ? loop_by_id(t->loop_id) : NULL;
    if (L) _snwprintf(foot, 199, L"%ls  \x00B7  iteration %d  \x00B7  %ls", k_loop_kinds[L->kind], L->iter, k_loop_states[L->state]);
    else if (t->setup_running) wcscpy(foot, L"Setting up the worktree\x2026");
    else if (t->setup_failed && !t->session.busy) wcscpy(foot, L"Worktree setup failed");
    else if (t->session.approval_id) wcscpy(foot, t->session.q_kind ? L"Has a question for you" : L"Waiting for your approval");
    else if (t->session.busy) _snwprintf(foot, 199, L"Working for %lus", (GetTickCount() - t->session.turn_start) / 1000);
    else if (t->wt_main[0] && board_col_of(t) == BC_REVIEW) wcscpy(foot, L"Ready to merge or open a pull request");
    else if (t->cost_total > 0) _snwprintf(foot, 199, L"$%.2f", t->cost_total);
    foot[199] = 0;
    if (t->label) *stripe = k_label_colors[t->label];
}

static void board_paint(HWND h, HDC dc)
{
    RECT rc;
    GetClientRect(h, &rc);
    fill_rect(dc, &rc, C_BG);
    board_build();
    board_layout(&rc);
    /* header: the project filter and "+ Card" */
    wchar_t pl[MAX_PATH + 20];
    _snwprintf(pl, MAX_PATH + 19, L"%ls  \x25BE", g_bproj[0] ? path_basename(g_bproj) : L"All projects");
    pl[MAX_PATH + 19] = 0;
    SetRect(&g_bproj_rc, S(12), S(12), S(12) + S(220), S(44));
    fill_round(dc, &g_bproj_rc, C_PANEL, C_BORDER, S(8));
    RECT plr = { g_bproj_rc.left + S(12), g_bproj_rc.top, g_bproj_rc.right - S(8), g_bproj_rc.bottom };
    draw_text(dc, pl, &plr, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SetRect(&g_badd_rc, g_bproj_rc.right + S(10), S(12), g_bproj_rc.right + S(10) + S(110), S(44));
    fill_round(dc, &g_badd_rc, C_PANEL, C_BORDER, S(8));
    draw_text(dc, L"+  Card", &g_badd_rc, g_ui_bold, C_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SetRect(&g_bimp_rc, g_badd_rc.right + S(10), S(12), g_badd_rc.right + S(10) + S(170), S(44));
    fill_round(dc, &g_bimp_rc, C_PANEL, C_BORDER, S(8));
    draw_text(dc, L"Import GitHub issues", &g_bimp_rc, g_ui_bold, C_TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    RECT hint = { g_bimp_rc.right + S(16), S(12), rc.right - S(12), S(44) };
    draw_text(dc, L"Drag cards between columns  \x00B7  double-click to open  \x00B7  right-click for actions  \x00B7  Ctrl+\x2190/\x2192 moves the selected card",
              &hint, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    int colw = (rc.right - S(24) - S(10) * (BC_COUNT - 1)) / BC_COUNT, top = S(56);
    for (int c = 0; c < BC_COUNT; c++) {
        int x = S(12) + c * (colw + S(10)), cnt = 0;
        for (int i = 0; i < g_nbc; i++) if (g_bc[i].col == c) cnt++;
        RECT col = { x, top, x + colw, rc.bottom - S(12) };
        BOOL drop = g_bdragging && g_bdrop == c;
        fill_round(dc, &col, drop ? C_HOVER : C_CHROME, drop ? C_ACCENT : C_BORDER, S(10));
        wchar_t head[64];
        _snwprintf(head, 63, L"%ls   %d", k_bcol[c], cnt);
        head[63] = 0;
        RECT hr = { x + S(14), top + S(6), x + colw - S(10), top + S(34) };
        draw_text(dc, head, &hr, g_ui_bold, c == BC_NEEDS && cnt ? C_ATTENTION : C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    for (int c = 0; c < BC_COUNT; c++) {   /* cards, clipped to their column */
        int x = S(12) + c * (colw + S(10));
        HRGN clip = CreateRectRgn(x, top + S(38), x + colw, rc.bottom - S(14));
        SelectClipRgn(dc, clip);
        for (int i = 0; i < g_nbc; i++) {
            if (g_bc[i].col != c) continue;
            RECT r = g_bc[i].rc;
            BOOL sel = i == g_bsel, dragged = g_bdragging && i == g_bdrag;
            fill_round(dc, &r, dragged ? C_HOVER : C_PANEL, sel ? C_ACCENT : C_BORDER, S(8));
            wchar_t title[200], sub[200], foot[200];
            COLORREF stripe;
            board_card_text(&g_bc[i], title, sub, foot, &stripe);
            if (stripe) { RECT sr = { r.left + S(1), r.top + S(10), r.left + S(4), r.bottom - S(10) }; fill_rect(dc, &sr, stripe); }
            if (g_bc[i].kind == CK_THREAD) {
                Thread *t = thread_by_id(g_bc[i].ref);
                if (t) draw_dot(dc, r.left + S(16), r.top + S(17), S(4), thread_dot(t), thread_section(t) == SEC_DONE);
            } else draw_dot(dc, r.left + S(16), r.top + S(17), S(4), g_bc[i].kind == CK_QUEUED ? C_DIM : C_ACCENT, TRUE);
            RECT tr = { r.left + S(28), r.top + S(6), r.right - S(10), r.top + S(28) };
            draw_text(dc, title, &tr, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            RECT s2 = { r.left + S(12), r.top + S(30), r.right - S(10), r.top + S(50) };
            draw_text(dc, sub, &s2, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            RECT s3 = { r.left + S(12), r.top + S(52), r.right - S(10), r.bottom - S(6) };
            draw_text(dc, foot, &s3, g_small_font, c == BC_NEEDS ? C_ATTENTION : c == BC_WORKING ? C_GREEN : C_DIM,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        SelectClipRgn(dc, NULL);
        DeleteObject(clip);
    }
}

static void board_open_card(int i)
{
    if (i < 0 || i >= g_nbc || g_bc[i].kind != CK_THREAD) return;
    Thread *t = thread_by_id(g_bc[i].ref);
    if (!t) return;
    if (t->stashed) thread_set_flags(t, 0, 0);
    tab_open(t);
    thread_select(t);
    SetForegroundWindow(g_hwnd);
}

/* Moving a card is the workflow: backlog -> start it; a thread -> its stage. */
static void board_move(int i, int col)
{
    if (i < 0 || i >= g_nbc) return;
    BCard bc = g_bc[i];
    const char *why;   /* work/board_core: what the move does, or why not */
    int act = board_move_rule(bc.kind == CK_BACKLOG ? BK_BACKLOG : bc.kind == CK_THREAD ? BK_THREAD : BK_QUEUED, bc.col, col, &why);
    if (act == BM_NOTHING) return;
    if (act == BM_REFUSE) { utf8_to_wbuf(why, g_flash, 120); g_flash_tick = GetTickCount(); return; }
    if (bc.kind == CK_BACKLOG) {
        cJSON *it = cJSON_GetArrayItem(g_backlog, bc.ref);
        wchar_t folder[MAX_PATH], name[96];
        utf8_to_wbuf(jstr(it, "folder") ? jstr(it, "folder") : "", folder, MAX_PATH);
        char line[96];
        first_line(jstr(it, "text") ? jstr(it, "text") : "task", line, sizeof line, 60);
        utf8_to_wbuf(line, name, 96);
        int prov = g_cur ? g_cur->provider : PROV_CLAUDE;
        wchar_t top[MAX_PATH];
        Thread *t = git_toplevel_w(folder, top) ? worktree_thread(folder, prov, name, TRUE) : NULL;   /* git: its own worktree */
        if (!t) { t = thread_new(folder, 0, prov); if (t) { folder_defaults_apply(t); t->provider = prov; tab_open(t); thread_select(t); } }
        BacklogCard card;   /* work/board_core: off the backlog, started */
        if (t && backlog_take(g_backlog, bc.ref, &card)) {
            if (card.issue) t->issue = card.issue;   /* linked: Done can close it */
            if (card.linear[0]) { snprintf(t->linear_id, sizeof t->linear_id, "%s", card.linear); linear_started(t); }   /* Linear: In Progress */
            send_text(t, card.text, NULL, NULL);
            free(card.text);
            save_index();
        }
    } else if (bc.kind == CK_THREAD) {
        Thread *t = thread_by_id(bc.ref);
        if (!t) return;
        if (act == BM_REVIEW) t->board_stage = BOARD_STAGE_REVIEW;
        else { t->board_stage = BOARD_STAGE_DONE; issue_close_offer(t); linear_done(t); }
        save_index();
    }
    InvalidateRect(g_boardwin, NULL, FALSE);
    invalidate_chrome();
}

static void board_add_card(void)
{
    wchar_t text[600] = L"";
    g_prompt_ok_label = L"Add";
    BOOL ok = prompt_text(L"Add a card to the backlog", L"The task (it's sent to the agent when you start the card):", text, 600);
    g_prompt_ok_label = NULL;
    if (!ok || !text[0]) return;
    char *u = wide_to_utf8(text), *f = wide_to_utf8(g_bproj[0] ? g_bproj : g_cur ? (g_cur->wt_main[0] ? WT(g_cur->wt_main) : WT(g_cur->folder)) : L"");
    backlog_add(&g_backlog, u ? u : "", f ? f : "");   /* work/board_core */
    free(u);
    free(f);
    save_index();
    InvalidateRect(g_boardwin, NULL, FALSE);
}

static void board_card_menu(int i, POINT pt)
{
    if (i < 0 || i >= g_nbc) return;
    BCard bc = g_bc[i];
    HMENU m = CreatePopupMenu();
    Thread *t = bc.kind == CK_THREAD ? thread_by_id(bc.ref) : NULL;
    if (bc.kind == CK_BACKLOG) {
        AppendMenuW(m, MF_STRING, 1, L"Start it now");
        AppendMenuW(m, MF_STRING, 2, L"Edit\x2026");
        AppendMenuW(m, MF_STRING, 3, L"Remove from the backlog");
    } else if (t) {
        AppendMenuW(m, MF_STRING, 10, L"Open");
        if (t->wt_main[0]) {
            AppendMenuW(m, MF_STRING | (t->session.busy ? MF_GRAYED : 0), 11, L"Merge the worktree");
            AppendMenuW(m, MF_STRING | (t->session.busy ? MF_GRAYED : 0), 12, L"Push and open a pull request\x2026");
        } else if (t->git_repo) AppendMenuW(m, MF_STRING, 15, L"Review changes\x2026");
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING, 13, L"Move to Review");
        AppendMenuW(m, MF_STRING, 14, L"Mark done");
        AppendMenuW(m, MF_STRING, 16, L"Archive");
    } else AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"Waiting in the task batch");
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_boardwin, NULL);
    DestroyMenu(m);
    switch (cmd) {
    case 1: board_move(i, BC_WORKING); break;
    case 2: {
        cJSON *it = cJSON_GetArrayItem(g_backlog, bc.ref);
        wchar_t text[600];
        utf8_to_wbuf(jstr(it, "text") ? jstr(it, "text") : "", text, 600);
        g_prompt_ok_label = L"Save";
        BOOL ok = prompt_text(L"Edit the card", L"The task:", text, 600);
        g_prompt_ok_label = NULL;
        if (ok && text[0]) { char *u = wide_to_utf8(text); backlog_edit(g_backlog, bc.ref, u); free(u); save_index(); }
        break;
    }
    case 3: backlog_remove(g_backlog, bc.ref); save_index(); break;
    case 10: board_open_card(i); break;
    case 11: if (t) worktree_merge(t); break;
    case 12: if (t) worktree_pr(t); break;
    case 13: board_move(i, BC_REVIEW); break;
    case 14: board_move(i, BC_DONE); break;
    case 15: if (t) review_open(t); break;
    case 16: if (t) { thread_set_flags(t, 0, 1); } break;
    }
    if (g_boardwin) InvalidateRect(g_boardwin, NULL, FALSE);
}

static int board_hit(int x, int y)
{
    POINT p = { x, y };
    for (int i = 0; i < g_nbc; i++) if (PtInRect(&g_bc[i].rc, p)) return i;
    return -1;
}

/* ---- for screen readers (ui/accessible.c, roadmap 30b): the project filter, "+ Card" and "Import issues", then the
 * cards (each says its column); the chosen card has the focus; the arrows move it, and a screen reader says each ---- */
#define BOARD_ACC_BUTTONS 3
static int board_acc_count(HWND h) { RECT rc; GetClientRect(h, &rc); board_build(); board_layout(&rc); return BOARD_ACC_BUTTONS + g_nbc; }

static BOOL board_acc_item(HWND h, int i, AccItem *o)
{
    (void)h;
    if (i < BOARD_ACC_BUTTONS) {
        static const wchar_t *const names[] = { L"Project", L"Add a card", L"Import issues" };
        wcscpy(o->name, names[i]);
        if (i == 0) _snwprintf(o->value, 31, L"%ls", g_bproj[0] ? path_basename(g_bproj) : L"All projects");
        o->role = i == 0 ? ROLE_SYSTEM_BUTTONMENU : ROLE_SYSTEM_PUSHBUTTON;
        wcscpy(o->action, L"Press");
        o->rc = i == 0 ? g_bproj_rc : i == 1 ? g_badd_rc : g_bimp_rc;
        return TRUE;
    }
    int c = i - BOARD_ACC_BUTTONS;
    if (c < 0 || c >= g_nbc) return FALSE;
    wchar_t title[200], sub[200], foot[200];
    COLORREF stripe;
    board_card_text(&g_bc[c], title, sub, foot, &stripe);
    int nth = 0, of = 0;
    for (int k = 0; k < g_nbc; k++) if (g_bc[k].col == g_bc[c].col) { of++; if (k <= c) nth++; }
    _snwprintf(o->name, 399, L"%ls", title);
    _snwprintf(o->desc, 399, L"%ls, %d of %d; %ls%ls%ls", k_bcol[g_bc[c].col], nth, of, sub, foot[0] ? L"; " : L"", foot);
    o->role = ROLE_SYSTEM_LISTITEM;
    o->state = STATE_SYSTEM_SELECTABLE | STATE_SYSTEM_FOCUSABLE | (c == g_bsel ? STATE_SYSTEM_SELECTED : 0);
    wcscpy(o->action, g_bc[c].kind == CK_THREAD ? L"Open" : L"");
    wcscpy(o->keys, L"Ctrl+Left, Ctrl+Right move it");
    o->rc = g_bc[c].rc;
    return TRUE;
}

static int board_acc_focus(HWND h) { return GetFocus() == h && g_bsel >= 0 && g_bsel < g_nbc ? BOARD_ACC_BUTTONS + g_bsel : -1; }
static int board_acc_hit(HWND h, POINT p)
{
    (void)h;
    if (PtInRect(&g_bproj_rc, p)) return 0;
    if (PtInRect(&g_badd_rc, p)) return 1;
    if (PtInRect(&g_bimp_rc, p)) return 2;
    int c = board_hit(p.x, p.y);
    return c >= 0 ? BOARD_ACC_BUTTONS + c : -1;
}
static BOOL board_acc_act(HWND h, int i)
{
    if (i < 0 || i >= BOARD_ACC_BUTTONS + g_nbc || (i >= BOARD_ACC_BUTTONS && g_bc[i - BOARD_ACC_BUTTONS].kind != CK_THREAD)) return FALSE;
    PostMessageW(h, WM_APP + 40, (WPARAM)i, 0);   /* (after the screen reader's call returns) */
    return TRUE;
}
static const wchar_t *board_acc_name(HWND h) { (void)h; return L"Board"; }
static const AccSource k_board_acc = { ROLE_SYSTEM_LIST, board_acc_name, board_acc_count, board_acc_item, board_acc_focus, board_acc_hit, board_acc_act, NULL };

static LRESULT CALLBACK board_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_GETOBJECT: { LRESULT r = acc_window(h, wp, lp, &k_board_acc); if (r) return r; break; }
    case WM_APP + 40: {   /* a screen reader's default action */
        int i = (int)wp;
        if (i >= BOARD_ACC_BUTTONS) board_open_card(i - BOARD_ACC_BUTTONS);
        else if (i == 1) board_add_card();
        else if (i == 2) board_import_issues();
        else { POINT p = { g_bproj_rc.left + 2, g_bproj_rc.top + 2 }; SendMessageW(h, WM_LBUTTONDOWN, 0, MAKELPARAM(p.x, p.y)); }
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HDC mem = CreateCompatibleDC(dc);   /* double-buffered: it repaints every second */
        HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bm);
        board_paint(h, mem);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bm);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        SetFocus(h);
        if (PtInRect(&g_badd_rc, p)) { board_add_card(); return 0; }
        if (PtInRect(&g_bimp_rc, p)) { board_import_issues(); return 0; }
        if (PtInRect(&g_bproj_rc, p)) {   /* the project filter */
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING | (!g_bproj[0] ? MF_CHECKED : 0), 1, L"All projects");
            wchar_t seen[32][MAX_PATH];
            int ns = 0;
            for (int i = 0; i < g_nthreads && ns < 32; i++) {
                const wchar_t *f = g_threads[i]->wt_main[0] ? WT(g_threads[i]->wt_main) : WT(g_threads[i]->folder);
                wchar_t k[MAX_PATH];
                proj_key(f, k);
                BOOL dup = FALSE;
                for (int j = 0; j < ns; j++) { wchar_t k2[MAX_PATH]; proj_key(seen[j], k2); if (!wcscmp(k, k2)) dup = TRUE; }
                if (dup || g_threads[i]->archived) continue;
                wcscpy(seen[ns], f);
                AppendMenuW(m, MF_STRING | (board_in_project(f) && g_bproj[0] ? MF_CHECKED : 0), 10 + ns, path_basename(f));
                ns++;
            }
            POINT sp = { g_bproj_rc.left, g_bproj_rc.bottom };
            ClientToScreen(h, &sp);
            int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, sp.x, sp.y, 0, h, NULL);
            DestroyMenu(m);
            if (cmd == 1) g_bproj[0] = 0;
            else if (cmd >= 10 && cmd < 10 + ns) wcscpy(g_bproj, seen[cmd - 10]);
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        g_bsel = board_hit(p.x, p.y);
        g_bdrag = g_bsel;
        g_bdown = p;
        g_bdragging = FALSE;
        if (g_bdrag >= 0) SetCapture(h);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_bdrag >= 0 && (wp & MK_LBUTTON)) {
            int dx = GET_X_LPARAM(lp) - g_bdown.x, dy = GET_Y_LPARAM(lp) - g_bdown.y;
            if (!g_bdragging && dx * dx + dy * dy > S(6) * S(6)) g_bdragging = TRUE;
            if (g_bdragging) {
                RECT rc;
                GetClientRect(h, &rc);
                g_bdrop = board_col_at(&rc, GET_X_LPARAM(lp));
                SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_SIZEALL));
                InvalidateRect(h, NULL, FALSE);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (g_bdrag >= 0) {
            ReleaseCapture();
            if (g_bdragging) { RECT rc; GetClientRect(h, &rc); board_move(g_bdrag, board_col_at(&rc, GET_X_LPARAM(lp))); }
            g_bdrag = -1;
            g_bdragging = FALSE;
            g_bdrop = -1;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONDBLCLK: board_open_card(board_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp))); return 0;
    case WM_RBUTTONUP: {
        int i = board_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (i >= 0) { g_bsel = i; InvalidateRect(h, NULL, FALSE); POINT sp = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }; ClientToScreen(h, &sp); board_card_menu(i, sp); }
        return 0;
    }
    case WM_MOUSEWHEEL: {   /* scroll the column under the mouse */
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(h, &p);
        RECT rc;
        GetClientRect(h, &rc);
        int c = board_col_at(&rc, p.x), cnt = 0;
        for (int i = 0; i < g_nbc; i++) if (g_bc[i].col == c) cnt++;
        int maxs = cnt * S(86) - (rc.bottom - S(110));
        g_bscroll[c] -= GET_WHEEL_DELTA_WPARAM(wp) / 120 * S(60);
        if (g_bscroll[c] > maxs) g_bscroll[c] = maxs;
        if (g_bscroll[c] < 0) g_bscroll[c] = 0;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_KEYDOWN: {
        BOOL ctrl = GetKeyState(VK_CONTROL) & 0x8000;
        if (wp == VK_ESCAPE) { DestroyWindow(h); return 0; }
        if (wp == VK_RETURN) { board_open_card(g_bsel); return 0; }
        if (g_bsel < 0 && g_nbc) { g_bsel = 0; InvalidateRect(h, NULL, FALSE); acc_event(h, EVENT_OBJECT_FOCUS, BOARD_ACC_BUTTONS); return 0; }
        if (g_bsel < 0) return 0;
        int col = g_bc[g_bsel].col;
        if (ctrl && (wp == VK_LEFT || wp == VK_RIGHT)) { board_move(g_bsel, col + (wp == VK_RIGHT ? 1 : -1)); acc_event(h, EVENT_OBJECT_DESCRIPTIONCHANGE, BOARD_ACC_BUTTONS + g_bsel); return 0; }
        if (wp == VK_UP || wp == VK_DOWN) {   /* the card above / below in the same column */
            int best = -1;
            for (int i = 0; i < g_nbc; i++)
                if (g_bc[i].col == col && (wp == VK_DOWN ? g_bc[i].rc.top > g_bc[g_bsel].rc.top : g_bc[i].rc.top < g_bc[g_bsel].rc.top))
                    if (best < 0 || (wp == VK_DOWN ? g_bc[i].rc.top < g_bc[best].rc.top : g_bc[i].rc.top > g_bc[best].rc.top)) best = i;
            if (best >= 0) g_bsel = best;
        } else if (wp == VK_LEFT || wp == VK_RIGHT) {   /* the nearest card in the next column that has any */
            for (int c = col + (wp == VK_RIGHT ? 1 : -1); c >= 0 && c < BC_COUNT; c += wp == VK_RIGHT ? 1 : -1) {
                int best = -1;
                for (int i = 0; i < g_nbc; i++) if (g_bc[i].col == c && (best < 0 || abs(g_bc[i].rc.top - g_bc[g_bsel].rc.top) < abs(g_bc[best].rc.top - g_bc[g_bsel].rc.top))) best = i;
                if (best >= 0) { g_bsel = best; break; }
            }
        }
        InvalidateRect(h, NULL, FALSE);
        acc_event(h, EVENT_OBJECT_FOCUS, BOARD_ACC_BUTTONS + g_bsel);   /* (a screen reader says the card) */
        return 0;
    }
    case WM_TIMER: if (g_bdrag < 0) InvalidateRect(h, NULL, FALSE); return 0;   /* states move on their own */
    case WM_SIZE: InvalidateRect(h, NULL, FALSE); return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); g_boardwin = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void board_open(void)
{
    if (!g_boardwin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.style = CS_DBLCLKS;
            wc.lpfnWndProc = board_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            wc.lpszClassName = L"C3Board";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_boardwin = CreateWindowExW(0, L"C3Board", L"Board \x2014 c3code", WS_OVERLAPPEDWINDOW, pr.left + S(30), pr.top + S(30),
                                     (pr.right - pr.left) - S(60), (pr.bottom - pr.top) - S(60), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_boardwin);
        SetTimer(g_boardwin, 1, 1000, NULL);
    }
    ShowWindow(g_boardwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_boardwin);
    SetFocus(g_boardwin);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static void cmd_board_run(Thread *t) { (void)t; board_open(); }
CMD(k_cmd_board, 44, L"Board", L"all the work by stage: backlog to done", L"Ctrl+Shift+B", NULL, NULL, NULL, cmd_board_run)
