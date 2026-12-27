#include "app/c3.h"
#include "work/review_findings.h"

/* this file's own functions */
static void review_show_file(void);
static void review_command(int id);
static LRESULT CALLBACK review_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static BOOL cmd_changes_when(Thread *t);
static void cmd_changes_run(Thread *t);
static BOOL mi_review_git(const MenuCtx *c);
static void mi_review_run(const MenuCtx *c);

/* c3code: ui/review_panel.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- the review panel ---------- */


static HWND g_rv_list, g_rv_edit, g_rv_btn[7];
/* the thread's findings (roadmap 166b): a list under the files, filtered by severity */
static HWND g_rv_finds, g_rv_filter;
static RfReview g_rv_rf;
static int g_rv_shown[RF_MAX], g_rv_nshown, g_rv_sev = RF_TRIVIAL, g_rv_sel = -1;   /* g_rv_sel: the finding picked */

/* comments on diff lines: double-click a line, write a note; "Send comments" hands them all to the agent at once */
static int rv_comment_count(int tid) { Thread *t = thread_by_id(tid); return t ? rn_count(t, "open") : 0; }   /* not sent yet */
static void rv_comments_button(void)
{
    if (!g_rv_btn[5]) return;
    int n = rv_comment_count(g_review_tid);
    wchar_t lab[48];
    if (n) _snwprintf(lab, 47, L"Send %d comment%ls", n, n == 1 ? L"" : L"s"); else wcscpy(lab, L"Send comments");
    SetWindowTextW(g_rv_btn[5], lab);
    EnableWindow(g_rv_btn[5], n > 0);
}
static int g_rv_n;
static RvFile *g_rv;
static wchar_t g_rv_top[MAX_PATH];


static void rv_layout(void)
{
    if (!g_reviewwin || !g_rv_finds) return;
    RECT rc;
    GetClientRect(g_reviewwin, &rc);
    SendMessageW(g_reviewwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
}

static const RfFinding *rv_picked(void) { return g_rv_sel >= 0 && g_rv_sel < g_rv_rf.n ? &g_rv_rf.f[g_rv_sel] : NULL; }

static void rv_findings_load(Thread *t)
{
    static const wchar_t *names[RF_EVERY + 1] = { L"Findings: critical only", L"Findings: critical and major",
                                                  L"Findings: without trivial", L"Findings: all open", L"Findings: settled too" };
    int top = (int)SendMessageW(g_rv_finds, LB_GETTOPINDEX, 0, 0);
    rf_free(&g_rv_rf);
    rf_from_json(t->findings, &g_rv_rf);
    g_rv_nshown = 0;
    SendMessageW(g_rv_finds, LB_RESETCONTENT, 0, 0);
    int at = -1;
    for (int i = 0; i < g_rv_rf.n && i < RF_MAX; i++) {
        if (!rf_shows(&g_rv_rf.f[i], g_rv_sev)) continue;
        if (i == g_rv_sel) at = g_rv_nshown;
        g_rv_shown[g_rv_nshown++] = i;
        SendMessageW(g_rv_finds, LB_ADDSTRING, 0, (LPARAM)L"");
    }
    if (at < 0) g_rv_sel = -1;
    else SendMessageW(g_rv_finds, LB_SETCURSEL, at, 0);
    SendMessageW(g_rv_finds, LB_SETTOPINDEX, top, 0);
    SetWindowTextW(g_rv_filter, names[g_rv_sev]);
    ShowWindow(g_rv_finds, g_rv_rf.n ? SW_SHOW : SW_HIDE);
    ShowWindow(g_rv_filter, g_rv_rf.n ? SW_SHOW : SW_HIDE);
    rv_layout();
}

/* the picked finding, said above the diff */
static void rv_show_finding(const RfFinding *f)
{
    Style head = ST_BODY;
    head.bold = TRUE;
    char where[700];
    if (f->line) snprintf(where, sizeof where, "%s:%d  \xC2\xB7  %s, %s  \xC2\xB7  %s\n", f->file, f->line, rf_severity_name(f->severity),
                          rf_category_name(f->category), rf_state_name(f->state));
    else snprintf(where, sizeof where, "%s  \xC2\xB7  %s, %s  \xC2\xB7  %s\n", f->file, rf_severity_name(f->severity),
                  rf_category_name(f->category), rf_state_name(f->state));
    out_para(0, TW(40), TW(8));
    out(f->title, &head);
    out("\n", &head);
    out_para(0, 0, TW(8));
    out(where, &ST_INFO);
    if (*f->explanation) { out_para(0, 0, TW(10)); out(f->explanation, &ST_BODY); out("\n", &ST_BODY); }
    if (f->replacement) {
        out_para(0, 0, TW(6));
        out(*f->replacement ? "Suggested replacement:\n" : "Suggested: delete these lines.\n", &ST_INFO);
        if (*f->replacement) render_code_block("", 0, f->replacement, strlen(f->replacement), 0);
    }
}

/* Highlight and show the finding's line. The diff's block starts at `at` with its label line; after it a paragraph is
 * a row of the diff, except the continuations of a wrapped row, which start with three no-break spaces. */
static void rv_show_row(long at, int row)
{
    long end = (long)SendMessageW(g_rv_edit, WM_GETTEXTLENGTH, 0, 0);
    if (at <= 0 || row < 0 || end <= at) return;
    wchar_t *text = malloc(((size_t)(end - at) + 1) * sizeof *text);
    if (!text) return;
    TEXTRANGEW tr = { { at, end }, text };
    long n = (long)SendMessageW(g_rv_edit, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
    int rows = -2;   /* the label line comes first */
    for (long i = 0, start = 0; i <= n; i++) {
        if (i < n && text[i] != L'\r') continue;
        BOOL more = i - start >= 3 && text[start] == 0x00A0 && text[start + 1] == 0x00A0 && text[start + 2] == 0x00A0;
        if (!more && ++rows == row) {
            CHARRANGE cr = { at + start, at + i }, none = { at + start, at + start };
            CHARFORMAT2W cf = { 0 };
            cf.cbSize = sizeof cf;
            cf.dwMask = CFM_BACKCOLOR;
            cf.crBackColor = RGB(38, 72, 116);
            SendMessageW(g_rv_edit, EM_EXSETSEL, 0, (LPARAM)&cr);
            SendMessageW(g_rv_edit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
            SendMessageW(g_rv_edit, EM_EXSETSEL, 0, (LPARAM)&none);
            long line = (long)SendMessageW(g_rv_edit, EM_EXLINEFROMCHAR, 0, cr.cpMin);
            long first = (long)SendMessageW(g_rv_edit, EM_GETFIRSTVISIBLELINE, 0, 0);
            if (line - first > 18) SendMessageW(g_rv_edit, EM_LINESCROLL, 0, line - first - 6);
            break;
        }
        start = i + 1;
    }
    free(text);
}

static BOOL rv_find_acc(HWND h, int i, AccItem *o)   /* for screen readers: a finding, how serious, where */
{
    (void)h;
    if (i < 0 || i >= g_rv_nshown) return FALSE;
    const RfFinding *f = &g_rv_rf.f[g_rv_shown[i]];
    _snwprintf(o->name, 399, L"%ls", WT(f->title));
    wchar_t line[24] = L"";
    if (f->line) _snwprintf(line, 23, L", line %d", f->line);
    _snwprintf(o->desc, 399, L"%hs, %hs; %ls%ls; %hs", rf_severity_name(f->severity), rf_category_name(f->category), WT(f->file), line,
               rf_state_name(f->state));
    return TRUE;
}

/* A file's diff, with the picked finding said under its line (at the top instead when the line isn't shown: then *said
 * stays FALSE). *at, *row: where the block starts and which of its rows to highlight. */
static void rv_diff(const char *diff, const RfFinding *pick, long *at, int *row, BOOL *said)
{
    int r = pick ? rf_diff_row(diff, pick->line) : -1;
    if (r < 0) {
        if (pick) { rv_show_finding(pick); *said = TRUE; }
        render_code_block("diff", 4, diff, strlen(diff), 0);
        return;
    }
    int last = rf_diff_row(diff, pick->end_line);
    if (last < r) last = r;
    const char *p = diff;
    for (int k = 0; k <= last && p; k++) { p = strchr(p, '\n'); if (p) p++; }
    *at = out_pos();
    *row = r;
    *said = TRUE;
    render_code_block("diff", 4, diff, p ? (size_t)(p - diff) : strlen(diff), 0);
    rv_show_finding(pick);
    if (p && *p) render_code_block("diff", 4, p, strlen(p), 0);
}

static void review_show_file(void)
{
    long code_at = 0;
    BOOL said = FALSE;
    int row = -1;
    const RfFinding *pick = rv_picked();
    int i = (int)SendMessageW(g_rv_list, LB_GETCURSEL, 0, 0);
    HWND keep = g_output;
    g_output = g_rv_edit;
    out_begin();
    SetWindowTextW(g_rv_edit, L"");
    SendMessageW(g_rv_edit, EM_SETZOOM, g_zoom, 100);
    const RfFinding *here = pick && i >= 0 && i < g_rv_n && !strcmp(pick->file, g_rv[i].path) ? pick : NULL;
    if (pick && (i < 0 || i >= g_rv_n)) {
        rv_show_finding(pick);
        out_para(0, TW(30), 0);
        out("This file has no uncommitted changes.\n", &ST_INFO);
    } else if (i < 0 || i >= g_rv_n) {
        out_para(0, TW(60), 0);
        out(g_rv_n ? "Choose a file on the left.\n" : "No changes: the working tree matches the last commit.\n", &ST_INFO);
    } else {
        RvFile *f = &g_rv[i];
        Style head = ST_BODY;
        head.bold = TRUE;
        out_para(0, TW(40), TW(20));
        out(f->path, &head);
        out("\n", &head);
        if (f->risk) {   /* why it's worth a second look (git/risk_rules) */
            Style warn = ST_BODY;
            warn.bold = TRUE;
            out_para(0, 0, TW(10));
            out("\xE2\x9A\xA0 Worth a second look: ", &warn);
            out(f->risk_why, &ST_BODY);
            out("\n", &ST_BODY);
        }
        wchar_t wp[600];
        utf8_to_wbuf(f->path, wp, 600);
        DWORD code;
        if (f->x == '?') {   /* untracked: the whole file is new */
            wchar_t rel[600], full[MAX_PATH];
            wcscpy(rel, wp);
            for (wchar_t *c = rel; *c; c++) if (*c == L'/') *c = L'\\';
            _snwprintf(full, MAX_PATH - 1, L"%ls\\%ls", g_rv_top, rel);
            full[MAX_PATH - 1] = 0;
            size_t n = 0;
            char *d = read_file(full, &n), *b = NULL;
            size_t l = 0, c = 0;
            if (d) add_lines(&b, &l, &c, d, '+', 2000);
            out_para(0, 0, TW(10));
            out("New file (not yet tracked by git)\n", &ST_INFO);
            if (b) rv_diff(b, here, &code_at, &row, &said);
            free(d);
            free(b);
        } else {
            char *o = gitf(g_rv_top, &code, NULL, L"diff HEAD --no-color -- \"%ls\"", wp);
            if (!o || code != 0 || !*o) { free(o); o = gitf(g_rv_top, &code, NULL, L"diff --cached --no-color -- \"%ls\"", wp); }
            const char *hunk = o ? strstr(o, "\n@@") : NULL;
            if (hunk) rv_diff(hunk + 1, here, &code_at, &row, &said);
            else { out_para(0, 0, 0); out(f->x == 'D' || f->y == 'D' ? "Deleted.\n" : "No text changes: a binary file, or only line endings or the file mode differ.\n", &ST_INFO); }
            free(o);
        }
    }
    if (here && !said) rv_show_finding(here);   /* (no text diff: said all the same) */
    if (i >= 0 && i < g_rv_n) {   /* your comments on this file */
        BOOL any = FALSE;
        Thread *rt = thread_by_id(g_review_tid);
        const cJSON *c, *comments = rt ? rt->review : NULL;
        cJSON_ArrayForEach(c, comments) {
            const char *st = jstr(c, "state") ? jstr(c, "state") : "open";
            if (strcmp(jstr(c, "path") ? jstr(c, "path") : "", g_rv[i].path) || !strcmp(st, "resolved")) continue;
            if (!any) { Style hs = ST_BODY; hs.bold = TRUE; out_para(0, TW(30), TW(8)); out("Your comments on this file\n", &hs); any = TRUE; }
            out_para(TW(10), 0, TW(6));
            out("\xE2\x80\xA2 ", &ST_INFO);
            out(jstr(c, "line"), &ST_CODE);
            out(!strcmp(st, "open") ? "   not sent yet\n" : !strcmp(st, "sent") ? "   sent: the agent has it\n" : "   addressed: the line changed (resolve or reopen: Ctrl+K > Review comments)\n", &ST_INFO);
            out_para(TW(20), 0, TW(6));
            out(jstr(c, "text"), &ST_BODY);
            out("\n", &ST_BODY);
        }
        if (!any) { out_para(0, TW(30), 0); out("Double-click a line to comment on it.\n", &ST_INFO); }
    }
    g_out_at_bottom = FALSE;
    g_out_sel.cpMin = g_out_sel.cpMax = 0;
    out_end();
    SendMessageW(g_rv_edit, WM_VSCROLL, SB_TOP, 0);
    {   /* the commented lines, highlighted in the diff */
        Thread *ht = thread_by_id(g_review_tid);
        const cJSON *c, *comments = ht && i >= 0 && i < g_rv_n ? ht->review : NULL;
        cJSON_ArrayForEach(c, comments) {
            const char *st = jstr(c, "state") ? jstr(c, "state") : "open";
            if (!strcmp(st, "resolved") || strcmp(jstr(c, "path") ? jstr(c, "path") : "", g_rv[i].path)) continue;
            wchar_t *w = utf8_to_wide(jstr(c, "line"));
            if (!w || !*w) { free(w); continue; }
            FINDTEXTEXW ft = { { 0, -1 }, w, { 0, 0 } };
            if (SendMessageW(g_rv_edit, EM_FINDTEXTEXW, FR_DOWN | FR_MATCHCASE, (LPARAM)&ft) >= 0) {
                CHARFORMAT2W cf = { 0 };
                cf.cbSize = sizeof cf;
                cf.dwMask = CFM_BACKCOLOR;
                cf.crBackColor = !strcmp(st, "addressed") ? RGB(36, 74, 48) : RGB(92, 72, 24);   /* green: addressed; amber: open or sent */
                SendMessageW(g_rv_edit, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
                SendMessageW(g_rv_edit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
            }
            free(w);
        }
        CHARRANGE none = { 0, 0 };
        SendMessageW(g_rv_edit, EM_EXSETSEL, 0, (LPARAM)&none);
    }
    rv_show_row(code_at, row);
    rv_comments_button();
    g_output = keep;
    if (g_rv_btn[1]) {   /* Stage or Unstage, depending on the file */
        BOOL staged = i >= 0 && i < g_rv_n && g_rv[i].x != ' ' && g_rv[i].x != '?';
        SetWindowTextW(g_rv_btn[1], staged ? L"Unstage" : L"Stage");
        EnableWindow(g_rv_btn[0], i >= 0 && i < g_rv_n);
        EnableWindow(g_rv_btn[1], i >= 0 && i < g_rv_n);
    }
}

void review_reload(void)
{
    Thread *t = thread_by_id(g_review_tid);
    if (!t || !g_reviewwin) return;
    int keep_sel = (int)SendMessageW(g_rv_list, LB_GETCURSEL, 0, 0);
    if (!git_toplevel_w(WT(t->folder), g_rv_top)) wcscpy(g_rv_top, WT(t->folder));
    free(g_rv);
    g_rv = NULL;
    g_rv_n = 0;
    DWORD code;
    char *st = gitf(g_rv_top, &code, NULL, L"status --porcelain=v1 --untracked-files=all");
    char **lines;
    int n;
    list_lines(st, &lines, &n);
    g_rv = calloc((size_t)(n ? n : 1), sizeof *g_rv);
    for (int i = 0; i < n; i++) {
        const char *l = lines[i];
        if (strlen(l) < 4) continue;
        RvFile *f = &g_rv[g_rv_n++];
        f->x = l[0];
        f->y = l[1];
        const char *path = l + 3, *arrow = strstr(path, " -> ");   /* renames: the new name */
        if (arrow) path = arrow + 4;
        snprintf(f->path, sizeof f->path, "%s", path);
        size_t L = strlen(f->path);
        if (L >= 2 && f->path[0] == '"' && f->path[L - 1] == '"') { memmove(f->path, f->path + 1, L - 2); f->path[L - 2] = 0; }
    }
    free(lines);
    free(st);
    char *ns = gitf(g_rv_top, &code, NULL, L"diff HEAD --numstat");   /* +/- per file */
    list_lines(ns, &lines, &n);
    for (int i = 0; i < n; i++) {
        char *t1 = strchr(lines[i], '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
        if (!t2) continue;
        for (int k = 0; k < g_rv_n; k++)
            if (!strcmp(g_rv[k].path, t2 + 1)) { g_rv[k].add = atoi(lines[i]); g_rv[k].del = atoi(t1 + 1); }
    }
    free(lines);
    free(ns);
    for (int k = 0; k < g_rv_n; k++) if (g_rv[k].x == '?') g_rv[k].add = count_lines_file(g_rv_top, g_rv[k].path);
    for (int k = 0; k < g_rv_n; k++) {   /* risk flags: worth a second look (git/risk_rules) */
        char c2 = g_rv[k].x == '?' ? '?' : g_rv[k].y != ' ' ? g_rv[k].y : g_rv[k].x;
        g_rv[k].risk = risk_for_file(g_rv_top, g_rv[k].path, c2 == 'D', c2 == '?', g_rv[k].risk_why, sizeof g_rv[k].risk_why);
    }
    SendMessageW(g_rv_list, LB_RESETCONTENT, 0, 0);
    for (int k = 0; k < g_rv_n; k++) SendMessageW(g_rv_list, LB_ADDSTRING, 0, (LPARAM)L"");
    if (g_rv_n) SendMessageW(g_rv_list, LB_SETCURSEL, keep_sel >= 0 && keep_sel < g_rv_n ? keep_sel : 0, 0);
    wchar_t title[MAX_PATH + 80];
    _snwprintf(title, MAX_PATH + 79, L"Review changes \x2014 %ls  (%d file%ls)", path_basename(WT(t->folder)), g_rv_n, g_rv_n == 1 ? L"" : L"s");
    title[MAX_PATH + 79] = 0;
    SetWindowTextW(g_reviewwin, title);
    rv_findings_load(t);
    review_show_file();
    git_refresh(t, TRUE);
}



static void review_command(int id)
{
    Thread *t = thread_by_id(g_review_tid);
    if (!t) return;
    int i = (int)SendMessageW(g_rv_list, LB_GETCURSEL, 0, 0);
    DWORD code;
    if ((id == RV_REVERT || id == RV_STAGE) && (i < 0 || i >= g_rv_n)) return;
    wchar_t wp[600];
    if (i >= 0 && i < g_rv_n) utf8_to_wbuf(g_rv[i].path, wp, 600);
    switch (id) {
    case RV_REVERT: {
        wchar_t q[700];
        _snwprintf(q, 699, g_rv[i].x == '?' ? L"Delete the new file %ls?" : L"Revert %ls to the last commit? Its changes are lost.", wp);
        q[699] = 0;
        if (MessageBoxW(g_reviewwin, q, APP_TITLE, MB_ICONWARNING | MB_OKCANCEL) != IDOK) return;
        if (g_rv[i].x == '?' || g_rv[i].x == 'A') {   /* new files: unstage, then remove */
            if (g_rv[i].x == 'A') free(gitf(g_rv_top, &code, NULL, L"rm -q --cached -- \"%ls\"", wp));
            wchar_t rel[600], full[MAX_PATH];
            wcscpy(rel, wp);
            for (wchar_t *c = rel; *c; c++) if (*c == L'/') *c = L'\\';
            _snwprintf(full, MAX_PATH - 1, L"%ls\\%ls", g_rv_top, rel);
            full[MAX_PATH - 1] = 0;
            DeleteFileW(full);
        } else {
            free(gitf(g_rv_top, &code, NULL, L"restore --source=HEAD --staged --worktree -- \"%ls\"", wp));
        }
        review_reload();
        break;
    }
    case RV_STAGE: {
        BOOL staged = g_rv[i].x != ' ' && g_rv[i].x != '?';
        free(staged ? gitf(g_rv_top, &code, NULL, L"restore --staged -- \"%ls\"", wp) : gitf(g_rv_top, &code, NULL, L"add -- \"%ls\"", wp));
        review_reload();
        break;
    }
    case RV_REVERT_ALL: {
        if (!g_rv_n) return;
        if (MessageBoxW(g_reviewwin, L"Revert all uncommitted changes, including new files? c3code takes a checkpoint first, "
                        L"so this can be undone from the thread.", APP_TITLE, MB_ICONWARNING | MB_OKCANCEL) != IDOK) return;
        char ck[48] = "";
        ckpt_create(WT(t->folder), ck);
        free(gitf(g_rv_top, &code, NULL, L"restore --source=HEAD --staged --worktree -- ."));
        free(gitf(g_rv_top, &code, NULL, L"clean -fdq"));   /* untracked, non-ignored files */
        cJSON *o = c3_event("undo", "Reverted all uncommitted changes from the review panel.");
        if (ck[0]) cJSON_AddStringToObject(o, "redo", ck);   /* "Redo" brings them back */
        emit_c3(t, o);
        review_reload();
        break;
    }
    case RV_REFRESH: review_reload(); break;
    case RV_COMMIT: commit_open(t); break;
    }
}

static void rv_send_comments(void)   /* the open comments, as one round of review (git/review_notes.c) */
{
    Thread *t = thread_by_id(g_review_tid);
    int n = 0;
    char *m = t ? rn_compose(t, &n) : NULL;
    if (!m) return;
    if (t->session.busy) { composer_set(m); wcscpy(g_flash, L"Review comments are in the message box: send them when the turn ends"); }
    else { send_text(t, m, NULL, NULL); _snwprintf(g_flash, 119, L"Sent %d review comment%ls to the agent", n, n == 1 ? L"" : L"s"); }
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    free(m);
    review_show_file();
}

static wchar_t g_rv_pending_line[400];
static int g_rv_pending_file = -1;

static void rv_ask_comment(void)   /* the comment box for the line that was double-clicked */
{
    int fi = g_rv_pending_file;
    g_rv_pending_file = -1;
    if (fi < 0 || fi >= g_rv_n) return;
    wchar_t hint[160], note[1000] = L"";
    _snwprintf(hint, 159, L"On: %.120ls", g_rv_pending_line);
    g_prompt_ok_label = L"Add comment";
    BOOL ok = prompt_text(L"Comment on this line", hint, note, 1000);
    g_prompt_ok_label = NULL;
    if (!ok || !note[0]) return;
    Thread *t = thread_by_id(g_review_tid);
    if (!t) return;
    char *u = wide_to_utf8(g_rv_pending_line), *note8 = wide_to_utf8(note);
    rn_add(t, g_rv[fi].path, u ? u : "", note8 ? note8 : "");
    free(u); free(note8);
    review_show_file();
}

static LRESULT CALLBACK rv_edit_comment_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_LBUTTONDBLCLK) {
        int fi = (int)SendMessageW(g_rv_list, LB_GETCURSEL, 0, 0);
        if (fi < 0 || fi >= g_rv_n) return 0;
        POINTL pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        long ch = (long)SendMessageW(h, EM_CHARFROMPOS, 0, (LPARAM)&pt);
        long ln = (long)SendMessageW(h, EM_EXLINEFROMCHAR, 0, ch);
        wchar_t wl[400];
        *(WORD *)wl = 399;
        int got = (int)SendMessageW(h, EM_GETLINE, (WPARAM)ln, (LPARAM)wl);
        wl[got < 399 ? got : 399] = 0;
        /* the transcript pads code lines with (non-breaking) spaces: trim all of it */
        #define RV_WS(c) ((c) == L'\r' || (c) == L'\n' || (c) == L' ' || (c) == L'\t' || (c) == 0x0B || (c) == 0x00A0 || (c) == 0x2007 || (c) == 0x202F)
        for (int k = (int)wcslen(wl) - 1; k >= 0 && RV_WS(wl[k]); k--) wl[k] = 0;
        const wchar_t *s = wl;
        while (*s && RV_WS(*s)) s++;
        #undef RV_WS
        if (!*s || wcsncmp(s, L"@@", 2) == 0) return 0;   /* blank lines and hunk headers */
        wcsncpy(g_rv_pending_line, s, 399);   /* asked for once the double-click is over (WM_APP + 40) */
        g_rv_pending_line[399] = 0;
        g_rv_pending_file = fi;
        ReleaseCapture();
        PostMessageW(g_reviewwin, WM_APP + 40, 0, 0);
        return 0;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static BOOL rv_acc_item(HWND h, int i, AccItem *o)   /* for screen readers (ui/accessible.c): a changed file, how, and its flags */
{
    (void)h;
    if (i < 0 || i >= g_rv_n) return FALSE;
    const RvFile *f = &g_rv[i];
    char c = f->x == '?' ? '?' : f->y != ' ' ? f->y : f->x;
    BOOL staged = f->x != ' ' && f->x != '?';
    _snwprintf(o->name, 399, L"%ls", WT(f->path));
    wchar_t risk[80] = L"";
    if (f->risk) _snwprintf(risk, 79, L"; warning: %hs", risk_label(f->risk & -f->risk));
    _snwprintf(o->desc, 399, L"%ls%ls; %d added, %d removed%ls", c == '?' ? L"new" : c == 'D' ? L"deleted" : c == 'A' ? L"added" : c == 'R' ? L"renamed" : L"modified",
               staged ? L", staged" : L"", f->add, f->del, risk);
    return TRUE;
}

static LRESULT CALLBACK review_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), bar = S(52), lw = S(300);
        int x = S(12);
        for (int k = 0; k < 4; k++) {   /* left group; Commit sits on the right */
            int bw = k == 2 ? S(110) : S(92);
            MoveWindow(g_rv_btn[k], x, S(10), bw, S(32), TRUE);
            x += bw + S(8);
        }
        MoveWindow(g_rv_btn[6], x, S(10), S(92), S(32), TRUE);   /* Edit file: after the left group */
        MoveWindow(g_rv_btn[4], W - S(12) - S(120), S(10), S(120), S(32), TRUE);
        MoveWindow(g_rv_btn[5], W - S(12) - S(120) - S(8) - S(160), S(10), S(160), S(32), TRUE);
        if (g_rv_finds && g_rv_rf.n) {
            int files = (H - bar - S(12)) * 45 / 100;
            MoveWindow(g_rv_list, S(12), bar, lw, files, TRUE);
            MoveWindow(g_rv_filter, S(12), bar + files + S(8), lw, S(32), TRUE);
            MoveWindow(g_rv_finds, S(12), bar + files + S(48), lw, H - bar - files - S(60), TRUE);
        } else MoveWindow(g_rv_list, S(12), bar, lw, H - bar - S(12), TRUE);
        MoveWindow(g_rv_edit, S(12) + lw + S(10), bar, W - lw - S(34), H - bar - S(12), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(h, &rc);
        FillRect((HDC)wp, &rc, g_br_bg);
        return 1;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; }
        if (d->CtlType == ODT_LISTBOX && d->hwndItem == g_rv_finds) {   /* "major  Leak     a.c:3" */
            if ((int)d->itemID < 0 || (int)d->itemID >= g_rv_nshown) return TRUE;
            const RfFinding *f = &g_rv_rf.f[g_rv_shown[d->itemID]];
            HBRUSH bg = CreateSolidBrush((d->itemState & ODS_SELECTED) ? C_HOVER : C_BG);
            FillRect(d->hDC, &d->rcItem, bg);
            DeleteObject(bg);
            COLORREF sc = f->severity == RF_CRITICAL ? C_ERROR : f->severity == RF_MAJOR ? C_ATTENTION : C_DIM;
            RECT sr = { d->rcItem.left + S(8), d->rcItem.top, d->rcItem.left + S(62), d->rcItem.bottom };
            draw_text(d->hDC, WT(rf_severity_name(f->severity)), &sr, g_small_font, sc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            RECT tr = { d->rcItem.left + S(66), d->rcItem.top, d->rcItem.right - S(8), d->rcItem.bottom };
            draw_text(d->hDC, WT(f->title), &tr, g_ui_font, f->state == RF_OPEN ? C_TEXT : C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            return TRUE;
        }
        if (d->CtlType == ODT_LISTBOX && (int)d->itemID >= 0 && (int)d->itemID < g_rv_n) {   /* "M  src/app.js   +2 -1" */
            const RvFile *f = &g_rv[d->itemID];
            BOOL sel = (d->itemState & ODS_SELECTED) != 0;
            HBRUSH bg = CreateSolidBrush(sel ? C_HOVER : C_BG);
            FillRect(d->hDC, &d->rcItem, bg);
            DeleteObject(bg);
            char code2 = f->x == '?' ? '?' : f->y != ' ' ? f->y : f->x;
            wchar_t badge[4] = { (wchar_t)(code2 == '?' ? L'+' : code2), 0 };
            COLORREF bc = code2 == 'D' ? C_ERROR : code2 == '?' || code2 == 'A' ? C_GREEN : C_ATTENTION;
            RECT br = { d->rcItem.left + S(8), d->rcItem.top, d->rcItem.left + S(24), d->rcItem.bottom };
            draw_text(d->hDC, badge, &br, g_ui_bold, bc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            wchar_t num[48] = L"";
            if (f->add || f->del) _snwprintf(num, 47, L"+%d \x2212%d", f->add, f->del);
            RECT nr = { d->rcItem.right - S(80), d->rcItem.top, d->rcItem.right - S(8), d->rcItem.bottom };
            draw_text(d->hDC, num, &nr, g_small_font, C_DIM, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            int rk = 0;
            if (f->risk) {   /* the most serious flag, as a small warning */
                wchar_t rl[40];
                _snwprintf(rl, 39, L"\x26A0 %hs", risk_label(f->risk & -f->risk));
                RECT rr = { d->rcItem.right - S(84) - S(96), d->rcItem.top, d->rcItem.right - S(84), d->rcItem.bottom };
                draw_text(d->hDC, rl, &rr, g_small_font, (f->risk & RISK_SECRET) ? C_ERROR : C_ATTENTION, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                rk = S(96);
            }
            wchar_t wp2[600];
            utf8_to_wbuf(f->path, wp2, 600);
            RECT pr = { d->rcItem.left + S(28), d->rcItem.top, d->rcItem.right - S(84) - rk, d->rcItem.bottom };
            BOOL staged = f->x != ' ' && f->x != '?';
            draw_text(d->hDC, wp2, &pr, staged ? g_ui_bold : g_ui_font, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
            return TRUE;
        }
        return FALSE;
    }
    case WM_APP + 40: rv_ask_comment(); return 0;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(30); return TRUE;
    case WM_CTLCOLORLISTBOX: return (LRESULT)g_br_bg;
    case WM_COMMAND:
        if ((HWND)lp == g_rv_list && HIWORD(wp) == LBN_SELCHANGE) {
            g_rv_sel = -1;
            SendMessageW(g_rv_finds, LB_SETCURSEL, (WPARAM)-1, 0);
            review_show_file();
            return 0;
        }
        if ((HWND)lp == g_rv_finds && HIWORD(wp) == LBN_SELCHANGE) {   /* its file, its line */
            int k = (int)SendMessageW(g_rv_finds, LB_GETCURSEL, 0, 0);
            if (k < 0 || k >= g_rv_nshown) return 0;
            g_rv_sel = g_rv_shown[k];
            int file = -1;
            for (int f = 0; f < g_rv_n; f++) if (!strcmp(g_rv[f].path, g_rv_rf.f[g_rv_sel].file)) file = f;
            SendMessageW(g_rv_list, LB_SETCURSEL, (WPARAM)file, 0);
            review_show_file();
            return 0;
        }
        if (LOWORD(wp) == RV_FILTER) {
            g_rv_sev = g_rv_sev == RF_CRITICAL ? RF_EVERY : g_rv_sev - 1;
            Thread *t = thread_by_id(g_review_tid);
            if (t) { rv_findings_load(t); review_show_file(); }
            return 0;
        }
        if (LOWORD(wp) == RV_COMMENTS) { rv_send_comments(); return 0; }
        if (LOWORD(wp) == RV_EDIT) {   /* the selected file in c3code's editor */
            int fi = (int)SendMessageW(g_rv_list, LB_GETCURSEL, 0, 0);
            Thread *t = thread_by_id(g_review_tid);
            if (t && fi >= 0 && fi < g_rv_n) {
                wchar_t full[MAX_PATH], rel[MAX_PATH];
                utf8_to_wbuf(g_rv[fi].path, rel, MAX_PATH);
                for (wchar_t *c = rel; *c; c++) if (*c == L'/') *c = L'\\';
                _snwprintf(full, MAX_PATH - 1, L"%ls\\%ls", g_rv_top[0] ? g_rv_top : WT(t->folder), rel);
                full[MAX_PATH - 1] = 0;
                editor_open(t, full, 0);
            }
            return 0;
        }
        if (LOWORD(wp) >= RV_REVERT && LOWORD(wp) <= RV_COMMIT) { review_command(LOWORD(wp)); return 0; }
        return 0;
    case WM_CONTEXTMENU: {
        if ((HWND)wp != g_rv_finds || !rv_picked()) break;
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        if (lp == (LPARAM)-1) { RECT r; GetWindowRect(g_rv_finds, &r); pt.x = r.left + S(20); pt.y = r.top + S(20); }
        HMENU m = CreatePopupMenu();
        AppendMenuW(m, MF_STRING, 1 + RF_RESOLVED, L"Resolve");
        AppendMenuW(m, MF_STRING, 1 + RF_DISMISSED, L"Dismiss");
        AppendMenuW(m, MF_STRING, 1 + RF_OPEN, L"Reopen");
        int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, h, NULL);
        DestroyMenu(m);
        Thread *t = thread_by_id(g_review_tid);
        if (cmd && t) { findings_state(t, g_rv_sel, cmd - 1); rv_findings_load(t); review_show_file(); }
        return 0;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_reviewwin = NULL; g_rv_finds = g_rv_filter = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* Open (or refresh) the review panel for a thread's project. */
void review_open(Thread *t)
{
    if (!g_reviewwin) {
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = review_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            wc.lpszClassName = L"C3Review";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        g_reviewwin = CreateWindowExW(0, L"C3Review", L"Review changes", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(50),
                                      pr.top + S(40), S(1180), S(760), g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(g_reviewwin);
        static const wchar_t *labels[7] = { L"Revert file", L"Stage", L"Revert all\x2026", L"Refresh", L"Commit\x2026", L"Send comments", L"Edit file" };
        for (int k = 0; k < 7; k++)
            g_rv_btn[k] = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_reviewwin,
                                          (HMENU)(INT_PTR)(RV_REVERT + k), GetModuleHandleW(NULL), NULL);
        for (int k = 0; k < 7; k++) SetWindowSubclass(g_rv_btn[k], button_proc, 20 + k, 0);
        g_rv_list = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED |
                                    LBS_NOINTEGRALHEIGHT, 0, 0, 10, 10, g_reviewwin, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_rv_list, L"Changed files", rv_acc_item);
        dark_control(g_rv_list);
        g_rv_filter = CreateWindowExW(0, L"BUTTON", L"Findings", WS_CHILD | BS_OWNERDRAW, 0, 0, 10, 10, g_reviewwin,
                                      (HMENU)(INT_PTR)RV_FILTER, GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(g_rv_filter, button_proc, 27, 0);
        g_rv_finds = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED |
                                     LBS_NOINTEGRALHEIGHT, 0, 0, 10, 10, g_reviewwin, NULL, GetModuleHandleW(NULL), NULL);
        acc_list(g_rv_finds, L"Review findings", rv_find_acc);
        dark_control(g_rv_finds);
        g_rv_sel = -1;
        g_rv_edit = CreateWindowExW(0, MSFTEDIT_CLASS, NULL, WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL |
                                    WS_VSCROLL | ES_NOOLEDRAGDROP | ES_NOHIDESEL, 0, 0, 10, 10, g_reviewwin, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_rv_edit, EM_SETBKGNDCOLOR, 0, C_BG);
        SendMessageW(g_rv_edit, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
        SendMessageW(g_rv_edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(4), S(20)));
        dark_control(g_rv_edit);
        SetWindowSubclass(g_rv_edit, diffedit_proc, 1, 0);
        SetWindowSubclass(g_rv_edit, rv_edit_comment_proc, 2, 0);   /* double-click a line to comment */
        RECT rc;
        GetClientRect(g_reviewwin, &rc);
        SendMessageW(g_reviewwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
    }
    if (g_review_tid != t->id) g_rv_sel = -1;
    g_review_tid = t->id;
    review_reload();
    ShowWindow(g_reviewwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_reviewwin);
    SetFocus(g_rv_list);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static BOOL cmd_changes_when(Thread *t) { return !!(t->git_repo); }
static void cmd_changes_run(Thread *t) { (void)t; if (t) git_show_diff(t); }
CMD(k_cmd_changes, 17, L"Review changes", L"diff per file; revert, stage, commit", NULL, NULL, NULL, cmd_changes_when, cmd_changes_run)

/* ---- its menu items (ui/menus.h) ---- */

static BOOL mi_review_git(const MenuCtx *c) { return c->t && c->t->git_repo; }
static void mi_review_run(const MenuCtx *c) { if (c->t) review_open(c->t); }
MENU_ITEM(k_mi_review, MENU_PROJECT, 110, L"Review changes\x2026", NULL, NULL, mi_review_git, NULL, mi_review_run)

/* ---- managing a thread's review comments: resolve, reopen, delete ---- */

static BOOL cmd_rn_when(Thread *t) { return t && cJSON_GetArraySize(t->review) > 0; }
static const wchar_t *cmd_rn_label(Thread *t)
{
    static wchar_t lab[80];
    int n = t ? rn_count(t, NULL) : 0;
    if (n) _snwprintf(lab, 79, L"Review comments\x2026 (%d unresolved)", n); else wcscpy(lab, L"Review comments\x2026 (all resolved)");
    return lab;
}
static void cmd_rn_run(Thread *t)
{
    if (!t) return;
    HMENU m = CreatePopupMenu();
    int i = 0, addressed = 0, resolved = 0;
    const cJSON *c;
    cJSON_ArrayForEach(c, t->review) {
        const char *st = jstr(c, "state") ? jstr(c, "state") : "open";
        addressed += !strcmp(st, "addressed");
        resolved += !strcmp(st, "resolved");
        wchar_t lab[300], *wp = utf8_to_wide(jstr(c, "path")), *wt = utf8_to_wide(jstr(c, "text"));
        _snwprintf(lab, 299, L"%ls  \x2014  %.40ls: %.80ls", !strcmp(st, "resolved") ? L"resolved" : !strcmp(st, "addressed") ? L"addressed" : !strcmp(st, "sent") ? L"sent" : L"not sent",
                   wp ? wp : L"", wt ? wt : L"");
        lab[299] = 0;
        free(wp); free(wt);
        AppendMenuW(m, MF_STRING | (!strcmp(st, "resolved") ? MF_CHECKED : 0), 1 + i, lab);
        i++;
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (addressed ? 0 : MF_GRAYED), 900, L"Resolve every addressed comment");
    AppendMenuW(m, MF_STRING | (resolved ? 0 : MF_GRAYED), 901, L"Delete the resolved ones");
    POINT pt;   /* from the palette: by the message box, with the main window in front (or the menu can't show) */
    RECT ir;
    GetWindowRect(g_input, &ir);
    pt.x = ir.left + S(20); pt.y = ir.top - S(8);
    SetForegroundWindow(g_hwnd);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd >= 1 && cmd <= i) {   /* a comment: resolve it, or reopen a resolved one */
        const cJSON *it = cJSON_GetArrayItem(t->review, cmd - 1);
        rn_set_state(t, cmd - 1, !strcmp(jstr(it, "state") ? jstr(it, "state") : "", "resolved") ? "open" : "resolved");
    } else if (cmd == 900) {
        for (int k = 0; k < cJSON_GetArraySize(t->review); k++) { const cJSON *it = cJSON_GetArrayItem(t->review, k); if (!strcmp(jstr(it, "state") ? jstr(it, "state") : "", "addressed")) rn_set_state(t, k, "resolved"); }
    } else if (cmd == 901) {
        for (int k = cJSON_GetArraySize(t->review) - 1; k >= 0; k--) { const cJSON *it = cJSON_GetArrayItem(t->review, k); if (!strcmp(jstr(it, "state") ? jstr(it, "state") : "", "resolved")) rn_delete(t, k); }
    }
    if (g_reviewwin && t->id == g_review_tid) review_show_file();
}
CMD(k_cmd_review_notes, 51, NULL, L"resolve, reopen or delete this thread's review comments", NULL, cmd_rn_label, NULL, cmd_rn_when, cmd_rn_run)
