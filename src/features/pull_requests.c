/* c3code: features/pull_requests.c. Other people's pull requests: the list, a PR's description, review comments and
 * diff; check one out in a worktree thread, have an agent review it, or have an agent address its review comments. */
#include "app/c3.h"
static BOOL pr_acc_item(HWND h, int i, AccItem *o);   /* (screen readers; below) */

#define MAX_PRS 50
typedef struct { int number; char title[200], author[60], branch[120], decision[32], url[200]; BOOL draft; } PrRow;
static PrRow g_prs[MAX_PRS];
static int g_nprs, g_pr_tid;   /* the thread the window was opened from (its folder, its agent) */
static HWND g_prwin, g_pr_list, g_pr_view, g_pr_btn[5];
static char *g_pr_comments;    /* the selected PR's review comments, as tasks */
static int g_pr_sel_number;
enum { PB_CHECKOUT = 601, PB_REVIEW, PB_ADDRESS, PB_OPEN, PB_REFRESH };

static const char *pr_folder8(void) { Thread *t = thread_by_id(g_pr_tid); return t ? (t->wt_main[0] ? t->wt_main : t->folder) : ""; }

typedef struct { char folder[MAX_PATH * 3]; int number; char *list, *view, *diff, *lines; } PrJob;
static void pr_list_deliver(void *arg);
static void pr_list_worker(void *arg)
{
    PrJob *j = arg;
    int code;
    j->list = pl_run("gh pr list --json number,title,author,headRefName,isDraft,reviewDecision,url --limit 50", j->folder, NULL, 1u << 20, 60000, &code);
    pl_post_main(pr_list_deliver, j);
}

static void pr_show(void);
static void pr_list_deliver(void *arg)
{
    PrJob *j = arg;
    if (g_prwin) {
        g_nprs = 0;
        cJSON *a = j->list ? cJSON_Parse(j->list) : NULL;
        const cJSON *c;
        cJSON_ArrayForEach(c, a) {
            if (g_nprs == MAX_PRS) break;
            PrRow *r = &g_prs[g_nprs++];
            memset(r, 0, sizeof *r);
            const cJSON *n = cJSON_GetObjectItemCaseSensitive(c, "number");
            r->number = cJSON_IsNumber(n) ? n->valueint : 0;
            u8_set(r->title, sizeof r->title, jstr(c, "title") ? jstr(c, "title") : "");
            u8_set(r->author, sizeof r->author, jpath(c, "author.login") && cJSON_IsString(jpath(c, "author.login")) ? jpath(c, "author.login")->valuestring : "");
            u8_set(r->branch, sizeof r->branch, jstr(c, "headRefName") ? jstr(c, "headRefName") : "");
            u8_set(r->decision, sizeof r->decision, jstr(c, "reviewDecision") ? jstr(c, "reviewDecision") : "");
            u8_set(r->url, sizeof r->url, jstr(c, "url") ? jstr(c, "url") : "");
            r->draft = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(c, "isDraft"));
        }
        if (!cJSON_IsArray(a)) {
            g_output = g_pr_view;
            out_begin();
            SetWindowTextW(g_pr_view, L"");
            out_para(0, 0, TW(6));
            out("Couldn't list pull requests: ", &ST_BODY);
            out(j->list && *j->list ? j->list : "is the GitHub CLI (gh) installed and signed in?", &ST_INFO);
            out("\n", &ST_BODY);
            out_end();
        }
        cJSON_Delete(a);
        SendMessageW(g_pr_list, LB_RESETCONTENT, 0, 0);
        for (int i = 0; i < g_nprs; i++) SendMessageW(g_pr_list, LB_ADDSTRING, 0, (LPARAM)L"");
        if (g_nprs) { SendMessageW(g_pr_list, LB_SETCURSEL, 0, 0); pr_show(); }
    }
    free(j->list);
    free(j);
}

static void pr_detail_deliver(void *arg);
static void pr_detail_worker(void *arg)
{
    PrJob *j = arg;
    int code;
    char cmd[200];
    snprintf(cmd, sizeof cmd, "gh pr view %d --json number,title,body,url,comments,reviews", j->number);
    j->view = pl_run(cmd, j->folder, NULL, 1u << 20, 60000, &code);
    snprintf(cmd, sizeof cmd, "gh pr diff %d", j->number);
    j->diff = pl_run(cmd, j->folder, NULL, 8u << 20, 60000, &code);
    snprintf(cmd, sizeof cmd, "gh api repos/{owner}/{repo}/pulls/%d/comments", j->number);   /* comments on lines */
    j->lines = pl_run(cmd, j->folder, NULL, 1u << 20, 60000, &code);
    pl_post_main(pr_detail_deliver, j);
}

static void pr_detail_deliver(void *arg)   /* description, review comments, the diff */
{
    PrJob *j = arg;
    if (g_prwin && j->number == g_pr_sel_number) {
        cJSON *v = j->view ? cJSON_Parse(j->view) : NULL, *ln = j->lines ? cJSON_Parse(j->lines) : NULL;
        size_t cap = 4096, len = 0;
        char *tasks = malloc(cap);
        tasks[0] = 0;
        #define TASK(...) do { char b_[1200]; int k_ = snprintf(b_, sizeof b_, __VA_ARGS__); if (k_ < 0) break; if ((size_t)k_ >= sizeof b_) k_ = sizeof b_ - 1; \
            if (len + (size_t)k_ + 1 > cap) { cap = (len + (size_t)k_ + 1) * 2; tasks = realloc(tasks, cap); } memcpy(tasks + len, b_, (size_t)k_ + 1); len += (size_t)k_; } while (0)
        g_output = g_pr_view;
        out_begin();
        SetWindowTextW(g_pr_view, L"");
        SendMessageW(g_pr_view, EM_SETZOOM, g_zoom, 100);
        Style hs = ST_BODY; hs.bold = TRUE;
        char head[300];
        snprintf(head, sizeof head, "#%d  %s\n", j->number, v && jstr(v, "title") ? jstr(v, "title") : "");
        out_para(0, 0, TW(6)); out(head, &hs);
        if (v && jstr(v, "body") && *jstr(v, "body")) { out_para(0, 0, TW(10)); out(jstr(v, "body"), &ST_BODY); out("\n", &ST_BODY); }
        int n = 0;
        const cJSON *c;
        out_para(0, TW(10), TW(6)); out("Review comments\n", &hs);
        cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(v, "reviews")) {
            const char *b = jstr(c, "body"), *st = jstr(c, "state");
            const cJSON *who = jpath(c, "author.login");
            if (!b || !*b) continue;
            char line[1100];
            snprintf(line, sizeof line, "%s (%s): ", cJSON_IsString(who) ? who->valuestring : "?", st ? st : "review");
            out_para(TW(10), 0, TW(4)); out(line, &ST_INFO); out(b, &ST_BODY); out("\n", &ST_BODY);
            TASK("%d. %s (review): %s\n", ++n, cJSON_IsString(who) ? who->valuestring : "a reviewer", b);
        }
        cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(v, "comments")) {
            const char *b = jstr(c, "body");
            const cJSON *who = jpath(c, "author.login");
            if (!b || !*b) continue;
            char line[200];
            snprintf(line, sizeof line, "%s: ", cJSON_IsString(who) ? who->valuestring : "?");
            out_para(TW(10), 0, TW(4)); out(line, &ST_INFO); out(b, &ST_BODY); out("\n", &ST_BODY);
            TASK("%d. %s: %s\n", ++n, cJSON_IsString(who) ? who->valuestring : "a reviewer", b);
        }
        if (cJSON_IsArray(ln)) cJSON_ArrayForEach(c, ln) {   /* comments on lines */
            const char *b = jstr(c, "body"), *path = jstr(c, "path");
            const cJSON *who = jpath(c, "user.login"), *l = cJSON_GetObjectItemCaseSensitive(c, "line");
            if (!b || !path) continue;
            char line[400];
            snprintf(line, sizeof line, "%s on %s:%d: ", cJSON_IsString(who) ? who->valuestring : "?", path, cJSON_IsNumber(l) ? l->valueint : 0);
            out_para(TW(10), 0, TW(4)); out(line, &ST_INFO); out(b, &ST_BODY); out("\n", &ST_BODY);
            TASK("%d. %s, line %d (%s): %s\n", ++n, path, cJSON_IsNumber(l) ? l->valueint : 0, cJSON_IsString(who) ? who->valuestring : "a reviewer", b);
        }
        #undef TASK
        if (!n) { out_para(TW(10), 0, TW(4)); out("None yet.\n", &ST_INFO); }
        if (j->diff && *j->diff) { out_para(0, TW(10), TW(4)); out("Changes\n", &hs); render_code_block("diff", 4, j->diff, strlen(j->diff), 0); }
        g_out_at_bottom = FALSE;
        g_out_sel.cpMin = g_out_sel.cpMax = 0;
        out_end();
        SendMessageW(g_pr_view, WM_VSCROLL, SB_TOP, 0);
        free(g_pr_comments);
        g_pr_comments = n ? tasks : (free(tasks), NULL);
        EnableWindow(g_pr_btn[2], g_pr_comments != NULL);
        cJSON_Delete(v);
        cJSON_Delete(ln);
    }
    free(j->view); free(j->diff); free(j->lines);
    free(j);
}

static int pr_sel(void) { int i = (int)SendMessageW(g_pr_list, LB_GETCURSEL, 0, 0); return i >= 0 && i < g_nprs ? i : -1; }

static void pr_show(void)
{
    int i = pr_sel();
    if (i < 0) return;
    g_pr_sel_number = g_prs[i].number;
    EnableWindow(g_pr_btn[2], FALSE);
    PrJob *j = calloc(1, sizeof *j);
    u8_set(j->folder, sizeof j->folder, pr_folder8());
    j->number = g_prs[i].number;
    pl_thread_start(pr_detail_worker, j);
}

/* A thread on the pull request's branch: a worktree, then gh pr checkout there; then (maybe) a message. */
typedef struct { int tid, number; char folder[MAX_PATH * 3]; char *msg; char *out; int code; } PrCheckout;
static void pr_checkout_deliver(void *arg)
{
    PrCheckout *c = arg;
    Thread *t = thread_by_id(c->tid);
    if (t) {
        char m[300];
        if (c->code == 0) {
            snprintf(m, sizeof m, "On pull request #%d's branch.", c->number);
            log_c3(t, "info", m);
            if (c->msg) send_text(t, c->msg, NULL, NULL);
        } else {
            snprintf(m, sizeof m, "Couldn't check out pull request #%d: %.200s", c->number, c->out ? c->out : "gh failed");
            log_c3(t, "error", m);
        }
    }
    free(c->msg); free(c->out);
    free(c);
}
static void pr_checkout_worker(void *arg)
{
    PrCheckout *c = arg;
    char cmd[80];
    snprintf(cmd, sizeof cmd, "gh pr checkout %d --force", c->number);
    c->out = pl_run(cmd, c->folder, NULL, 1u << 16, 120000, &c->code);
    pl_post_main(pr_checkout_deliver, c);
}

static void pr_thread(int kind)   /* 0: just check out; 1: review it; 2: address its review comments */
{
    int i = pr_sel();
    Thread *base = thread_by_id(g_pr_tid);
    if (i < 0 || !base) return;
    PrRow *r = &g_prs[i];
    wchar_t name[60], root[MAX_PATH];
    _snwprintf(name, 59, L"pr %d%ls", r->number, kind == 1 ? L" review" : kind == 2 ? L" fixes" : L"");
    wcsncpy(root, base->wt_main[0] ? WT(base->wt_main) : WT(base->folder), MAX_PATH - 1);
    root[MAX_PATH - 1] = 0;
    Thread *t = worktree_thread(root, base->provider, name, FALSE);
    if (!t) return;
    snprintf(t->title, sizeof t->title, "PR #%d%s: %.150s", r->number, kind == 1 ? " review" : kind == 2 ? " fixes" : "", r->title);
    t->named = TRUE;
    if (kind == 1) t->mode = 2;   /* a review reads; it doesn't change files */
    PrCheckout *c = calloc(1, sizeof *c);
    c->tid = t->id;
    c->number = r->number;
    u8_set(c->folder, sizeof c->folder, t->folder);
    if (kind == 1) {
        size_t cap = 1200;
        c->msg = malloc(cap);
        snprintf(c->msg, cap, "Review pull request #%d, \"%s\" by %s; you're on its branch. Look at what it changes against the branch it targets "
                 "(`gh pr diff %d` shows the diff): bugs, missing tests, risky or unclear changes, and anything that doesn't do what the title says. "
                 "List your findings with file and line, most important first, and say what you'd change. Don't change any files.",
                 r->number, r->title, r->author, r->number);
    } else if (kind == 2 && g_pr_comments) {
        size_t cap = strlen(g_pr_comments) + 600;
        c->msg = malloc(cap);
        snprintf(c->msg, cap, "Address the review comments on pull request #%d, \"%s\"; you're on its branch. Work through each one, then commit "
                 "and summarise what you changed for each:\n\n%s", r->number, r->title, g_pr_comments);
    }
    pl_thread_start(pr_checkout_worker, c);
    save_index();
    thread_select(t);
    SetForegroundWindow(g_hwnd);
}

static LRESULT CALLBACK pr_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), x = S(12);
        static const int bw[5] = { 170, 170, 200, 130, 90 };
        for (int k = 0; k < 5; k++) { MoveWindow(g_pr_btn[k], x, S(10), S(bw[k]), S(32), TRUE); x += S(bw[k]) + S(8); }
        MoveWindow(g_pr_list, S(12), S(52), S(360), H - S(64), TRUE);
        MoveWindow(g_pr_view, S(384), S(52), W - S(396), H - S(64), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(48); return TRUE;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        if ((int)d->itemID < 0 || (int)d->itemID >= g_nprs) return FALSE;
        const PrRow *r = &g_prs[d->itemID];
        HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
        FillRect(d->hDC, &d->rcItem, bg);
        DeleteObject(bg);
        RECT a = d->rcItem, b = d->rcItem;
        a.left += S(12); a.right -= S(8); a.bottom = a.top + S(26);
        b.left += S(12); b.right -= S(8); b.top += S(24);
        wchar_t t1[260], t2[240], *wt = utf8_to_wide(r->title), *wa = utf8_to_wide(r->author), *wb = utf8_to_wide(r->branch);
        _snwprintf(t1, 259, L"#%d  %ls", r->number, wt ? wt : L"");
        const wchar_t *dec = !strcmp(r->decision, "APPROVED") ? L"approved" : !strcmp(r->decision, "CHANGES_REQUESTED") ? L"changes requested" :
                             !strcmp(r->decision, "REVIEW_REQUIRED") ? L"review required" : L"";
        _snwprintf(t2, 239, L"%ls \x00B7 %ls%ls%ls%ls", wa ? wa : L"", wb ? wb : L"", r->draft ? L" \x00B7 draft" : L"", *dec ? L" \x00B7 " : L"", dec);
        free(wt); free(wa); free(wb);
        draw_text(d->hDC, t1, &a, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        draw_text(d->hDC, t2, &b, g_ui_font, !strcmp(r->decision, "CHANGES_REQUESTED") ? C_ATTENTION : C_DIM, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
        return TRUE;
    }
    case WM_COMMAND:
        if ((HWND)lp == g_pr_list && HIWORD(wp) == LBN_SELCHANGE) { pr_show(); return 0; }
        switch (LOWORD(wp)) {
        case PB_CHECKOUT: pr_thread(0); break;
        case PB_REVIEW: pr_thread(1); break;
        case PB_ADDRESS: pr_thread(2); break;
        case PB_OPEN: { int i = pr_sel(); if (i >= 0 && g_prs[i].url[0]) pl_open(g_prs[i].url); break; }
        case PB_REFRESH: { PrJob *j = calloc(1, sizeof *j); u8_set(j->folder, sizeof j->folder, pr_folder8()); pl_thread_start(pr_list_worker, j); break; }
        }
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_prwin = NULL; free(g_pr_comments); g_pr_comments = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void pull_requests_open(Thread *t)
{
    if (!t || !t->git_repo) return;
    g_pr_tid = t->id;
    if (!g_prwin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = pr_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.lpszClassName = L"C3PullRequests";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_prwin = CreateWindowExW(0, L"C3PullRequests", L"Pull requests", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(60), pr.top + S(40),
                                  S(1180), S(760), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_prwin);
        static const wchar_t *labels[5] = { L"Check out in a worktree", L"Ask an agent to review", L"Address the review comments", L"Open on GitHub", L"Refresh" };
        for (int k = 0; k < 5; k++) {
            g_pr_btn[k] = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_prwin,
                                          (HMENU)(INT_PTR)(PB_CHECKOUT + k), GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(g_pr_btn[k], button_proc, 70 + k, 0);
        }
        g_pr_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
                                    0, 0, 10, 10, g_prwin, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_pr_list, L"Pull requests", pr_acc_item);
        dark_control(g_pr_list);
        g_pr_view = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                    0, 0, 10, 10, g_prwin, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_pr_view, EM_SETBKGNDCOLOR, 0, C_BG);
        RECT rc;
        GetClientRect(g_prwin, &rc);
        SendMessageW(g_prwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
    }
    ShowWindow(g_prwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_prwin);
    SendMessageW(g_prwin, WM_COMMAND, PB_REFRESH, 0);
}

/* ---- its command and menu item ---- */

static BOOL cmd_prs_when(Thread *t) { return t && t->git_repo; }
static void cmd_prs_run(Thread *t) { pull_requests_open(t); }
CMD(k_cmd_prs, 51, L"Review pull requests\x2026", L"open PRs: description, review comments, diff; check out, review or fix with an agent", NULL, NULL, NULL, cmd_prs_when, cmd_prs_run)

static BOOL mi_prs_git(const MenuCtx *c) { return c->t && c->t->git_repo; }
static void mi_prs_run(const MenuCtx *c) { pull_requests_open(c->t); }
MENU_ITEM(k_mi_prs, MENU_PROJECT, 126, L"Review pull requests\x2026", NULL, NULL, mi_prs_git, NULL, mi_prs_run)

static BOOL pr_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): a pull request */
{
    (void)h;
    if (i < 0 || i >= g_nprs) return FALSE;
    const PrRow *r = &g_prs[i];
    const wchar_t *dec = !strcmp(r->decision, "APPROVED") ? L"approved" : !strcmp(r->decision, "CHANGES_REQUESTED") ? L"changes requested" : !strcmp(r->decision, "REVIEW_REQUIRED") ? L"review required" : L"";
    _snwprintf(o->name, 399, L"#%d %ls", r->number, WT(r->title));
    _snwprintf(o->desc, 399, L"by %ls; branch %ls%ls%ls%ls", WT(r->author), WT(r->branch), r->draft ? L"; draft" : L"", *dec ? L"; " : L"", dec);
    return TRUE;
}
