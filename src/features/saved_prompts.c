#include "app/c3.h"

/* this file's own functions */
static const AcCmd *slash_agent_cmd(int r, BOOL *skill);
static void slash_place(void);
static BOOL at_token(char *q, size_t cap);
static void files_match(const char *q);
static void slash_apply(void);
static void slash_paint(HDC dc, RECT *rc);
static LRESULT CALLBACK slash_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

/* c3code: features/saved_prompts.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- saved prompts: type "/" in the composer ---------- */


static Prompt g_prompts[64];
static int g_nprompts;
static int g_slash_match[64], g_slash_n, g_slash_sel;   /* row g_slash_n = "Edit saved prompts" */
HWND g_slash;
static BOOL g_pop_files;              /* the popup lists files (for "@") instead of saved prompts */
static int g_fmatch[8], g_fmatch_n;
static DWORD g_at_start, g_at_end;    /* the "@query" being completed, in the composer */

static const char *k_default_prompts =
    "# c3code saved prompts\n"
    "# Each prompt starts with a line \"## name\"; everything until the next \"## \" is the prompt.\n"
    "# Type / in the message box to pick one. Lines starting with \"# \" up here are comments.\n"
    "\n"
    "## review\n"
    "Review the uncommitted changes in this project. Point out bugs, risky edits and anything that looks "
    "unfinished. Be specific: reference files and lines.\n"
    "\n"
    "## tests\n"
    "Write tests for the code we just changed. Follow the project's existing test style, then run them and fix "
    "any failures.\n"
    "\n"
    "## explain\n"
    "Explain how this project is structured: the main entry points, how the pieces fit together, and where I "
    "should look first to make changes.\n"
    "\n"
    "## commit\n"
    "Write a concise commit message for the current uncommitted changes: a short summary line, then a few "
    "bullet points.\n"
    "\n"
    "## plan\n"
    "Before changing anything, write a step-by-step plan for this task and wait for me to approve it:\n";

void prompts_path(wchar_t *out)
{
    _snwprintf(out, MAX_PATH - 1, L"%ls\\prompts.md", g_data_dir);
    out[MAX_PATH - 1] = 0;
}

void prompts_load(void)
{
    for (int i = 0; i < g_nprompts; i++) free(g_prompts[i].body);
    g_nprompts = 0;
    wchar_t path[MAX_PATH];
    prompts_path(path);
    char *all = read_file(path, NULL);
    if (!all) {   /* first use: write the starter set */
        FILE *f = _wfopen(path, L"wb");
        if (f) { fputs(k_default_prompts, f); fclose(f); }
        all = xstrdup(k_default_prompts);
    }
    Prompt *cur = NULL;
    char *body = NULL;
    size_t bl = 0, bc = 0;
    for (char *p = all; ; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        size_t L = strlen(p);
        if (L && p[L - 1] == '\r') p[--L] = 0;
        if (!strncmp(p, "## ", 3) || !nl) {
            if (!nl && cur && strncmp(p, "## ", 3)) { if (bl) buf_add(&body, &bl, &bc, "\n", 1); buf_add(&body, &bl, &bc, p, L); }
            if (cur) {   /* finish the previous prompt: trim blank lines */
                while (bl && (body[bl - 1] == '\n' || body[bl - 1] == ' ')) body[--bl] = 0;
                cur->body = body ? body : xstrdup("");
                body = NULL;
                bl = bc = 0;
            }
            cur = NULL;
            if (!strncmp(p, "## ", 3) && g_nprompts < 64) {
                cur = &g_prompts[g_nprompts++];
                memset(cur, 0, sizeof *cur);
                strncpy(cur->name, p + 3, sizeof cur->name - 1);
            }
        } else if (cur) {
            if (bl || L) {   /* skip leading blank lines */
                if (bl) buf_add(&body, &bl, &bc, "\n", 1);
                buf_add(&body, &bl, &bc, p, L);
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (cur) { cur->body = body ? body : xstrdup(""); }
    free(all);
}

void slash_hide(void) { if (g_slash && IsWindowVisible(g_slash)) ShowWindow(g_slash, SW_HIDE); }

static void slash_place(void)
{
    int rows = g_pop_files ? (g_fmatch_n ? g_fmatch_n : 1) : g_slash_n + 1, rh = S(44), w = S(560), h = rows * rh + S(10);
    POINT p = { g_rc_composer.left, g_rc_composer.top };
    ClientToScreen(g_hwnd, &p);
    SetWindowPos(g_slash, HWND_TOP, p.x, p.y - h - S(6), w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_slash, NULL, FALSE);
    acc_event(g_slash, EVENT_OBJECT_REORDER, -1);   /* (a screen reader: what's offered, and the one Enter picks) */
    acc_event(g_slash, EVENT_OBJECT_SELECTION, g_slash_sel);
}

/* "@query" just before the caret? Fills g_at_start/g_at_end and the query (UTF-8, lower case). */
static BOOL at_token(char *q, size_t cap)
{
    DWORD s0 = 0, s1 = 0;
    SendMessageW(g_input, EM_GETSEL, (WPARAM)&s0, (LPARAM)&s1);
    if (s0 != s1) return FALSE;
    int n = GetWindowTextLengthW(g_input);
    if (n <= 0 || (int)s1 > n) return FALSE;
    wchar_t *w = malloc(((size_t)n + 1) * sizeof(wchar_t));
    GetWindowTextW(g_input, w, n + 1);
    int i = (int)s1 - 1, steps = 0;
    while (i >= 0 && w[i] != L'@' && w[i] != L' ' && w[i] != L'\n' && w[i] != L'\n' && w[i] != L'\t' && steps < 100) { i--; steps++; }
    BOOL ok = i >= 0 && w[i] == L'@' && (i == 0 || w[i - 1] == L' ' || w[i - 1] == L'\n' || w[i - 1] == L'\t' || w[i - 1] == L'(');
    if (ok) {
        g_at_start = (DWORD)i;
        g_at_end = s1;
        w[s1] = 0;
        WideCharToMultiByte(CP_UTF8, 0, w + i + 1, -1, q, (int)cap, NULL, NULL);
        for (char *c = q; *c; c++) *c = (char)tolower((unsigned char)*c);
    }
    free(w);
    return ok;
}

/* Best file matches: file name starting with the query, then containing it, then anywhere in the path. */
static void files_match(const char *q)
{
    g_fmatch_n = 0;
    size_t ql = strlen(q);
    for (int pass = 0; pass < 3 && g_fmatch_n < 8; pass++)
        for (int i = 0; i < g_nfiles && g_fmatch_n < 8; i++) {
            const char *p = g_files[i], *base = strrchr(p, '/');
            base = base ? base + 1 : p;
            BOOL hit = pass == 0 ? !_strnicmp(base, q, ql) : pass == 1 ? (stristr_a(base, q) && _strnicmp(base, q, ql)) :
                       (stristr_a(p, q) && !stristr_a(base, q));
            if (!ql && pass > 0) hit = FALSE;
            if (hit) g_fmatch[g_fmatch_n++] = i;
        }
}

/* Composer text changed: show the list while it's "/word" (saved prompts) or "...@query" (files). */
void slash_update(void)
{
    if (!g_slash || !g_input) return;
    char aq[220];
    if (g_cur && at_token(aq, sizeof aq)) {
        g_pop_files = TRUE;
        files_index(WT(g_cur->folder));
        if (!_wcsicmp(g_files_folder, WT(g_cur->folder))) files_match(aq); else g_fmatch_n = 0;
        g_slash_sel = 0;
        slash_place();
        return;
    }
    g_pop_files = FALSE;
    wchar_t w[48];
    int n = GetWindowTextLengthW(g_input);
    if (n < 1 || n > 40) { slash_hide(); return; }
    GetWindowTextW(g_input, w, 48);
    if (w[0] != L'/') { slash_hide(); return; }
    for (int i = 1; w[i]; i++) if (w[i] == L' ' || w[i] == L'\r' || w[i] == L'\n') { slash_hide(); return; }
    if (!IsWindowVisible(g_slash)) prompts_load();   /* re-read each time it opens: edits apply immediately */
    char q[48];
    WideCharToMultiByte(CP_UTF8, 0, w + 1, -1, q, sizeof q, NULL, NULL);
    for (char *c = q; *c; c++) *c = (char)tolower((unsigned char)*c);
    g_slash_n = 0;
    for (int pass = 0; pass < 2; pass++)   /* names starting with the query first, then names containing it */
        for (int i = 0; i < g_nprompts && g_slash_n < 7; i++) {
            char nm[64];
            strcpy(nm, g_prompts[i].name);
            for (char *c = nm; *c; c++) *c = (char)tolower((unsigned char)*c);
            BOOL pre = !strncmp(nm, q, strlen(q)), sub = strstr(nm, q) != NULL;
            if ((pass == 0 && pre) || (pass == 1 && sub && !pre)) g_slash_match[g_slash_n++] = i;
        }
    if (g_cur) {   /* then the agent's own commands (Claude) or skills (Codex), as it says them (roadmap 48a) */
        int idx[16], k = ac_match(&g_cur->tn.cmds, q, idx, 16);
        for (int i = 0; i < k && g_slash_n < 10; i++) g_slash_match[g_slash_n++] = -1 - idx[i];
    }
    g_slash_sel = 0;
    slash_place();
}

static const AcCmd *slash_agent_cmd(int r, BOOL *skill)   /* row r, if it's one of the agent's: the command or skill (roadmap 48a) */
{
    if (r < 0 || r >= g_slash_n || g_slash_match[r] >= 0 || !g_cur) return NULL;
    int k = -1 - g_slash_match[r];
    if (k >= g_cur->tn.cmds.n) return NULL;
    if (skill) *skill = g_cur->tn.cmds.skills;
    return &g_cur->tn.cmds.c[k];
}

static void slash_apply(void)
{
    if (g_pop_files) {   /* replace "@query" with the file's path */
        if (g_slash_sel >= g_fmatch_n) { slash_hide(); return; }
        const char *rel = g_files[g_fmatch[g_slash_sel]];
        wchar_t w[MAX_PATH + 4], ins[MAX_PATH + 8];
        utf8_to_wbuf(rel, w, MAX_PATH);
        for (wchar_t *c = w; *c; c++) if (*c == L'/') *c = L'\\';
        _snwprintf(ins, MAX_PATH + 7, wcschr(w, L' ') ? L"\"%ls\" " : L"%ls ", w);
        ins[MAX_PATH + 7] = 0;
        slash_hide();
        SendMessageW(g_input, EM_SETSEL, g_at_start, g_at_end);
        SendMessageW(g_input, EM_REPLACESEL, TRUE, (LPARAM)ins);
        SetFocus(g_input);
        return;
    }
    if (g_slash_sel >= g_slash_n) {   /* the "Edit saved prompts" row */
        slash_hide();
        wchar_t path[MAX_PATH];
        prompts_path(path);
        prompts_load();   /* makes sure the file exists */
        open_path(NULL, path);
        return;
    }
    BOOL skill = FALSE;
    const AcCmd *ac = slash_agent_cmd(g_slash_sel, &skill);
    if (ac) {   /* the agent's own: put it in the message box, for you to add to and send (Claude: "/name "; Codex: "$name ", sent as the skill) */
        char ins[80];
        snprintf(ins, sizeof ins, "%s%s ", skill ? "$" : "/", ac->name);
        slash_hide();
        composer_set(ins);
        SetFocus(g_input);
        int L = GetWindowTextLengthW(g_input);
        SendMessageW(g_input, EM_SETSEL, L, L);
        return;
    }
    const char *body = g_prompts[g_slash_match[g_slash_sel]].body;
    slash_hide();
    char *filled = g_cur ? expand_placeholders(g_cur, body ? body : "") : xstrdup(body ? body : "");   /* {{branch}}, {{changes}}... */
    composer_set(filled);
    free(filled);
    SetFocus(g_input);
}

BOOL slash_key(WPARAM vk)   /* keys go to the list while it's open */
{
    if (!g_slash || !IsWindowVisible(g_slash)) return FALSE;
    int rows = g_pop_files ? (g_fmatch_n ? g_fmatch_n : 1) : g_slash_n + 1;
    switch (vk) {
    case VK_UP:     g_slash_sel = (g_slash_sel + rows - 1) % rows; InvalidateRect(g_slash, NULL, FALSE); acc_event(g_slash, EVENT_OBJECT_FOCUS, g_slash_sel); acc_event(g_slash, EVENT_OBJECT_SELECTION, g_slash_sel); return TRUE;
    case VK_DOWN:   g_slash_sel = (g_slash_sel + 1) % rows; InvalidateRect(g_slash, NULL, FALSE); acc_event(g_slash, EVENT_OBJECT_FOCUS, g_slash_sel); acc_event(g_slash, EVENT_OBJECT_SELECTION, g_slash_sel); return TRUE;
    case VK_RETURN:
        if (!g_pop_files && !g_slash_n) { slash_hide(); return FALSE; }   /* nothing matches (a command the agent knows, typed out: /clear): Enter sends it (roadmap 49a) */
        /* fall through */
    case VK_TAB:    g_slash_suppress_tab = (vk == VK_TAB); slash_apply(); return TRUE;
    case VK_ESCAPE: slash_hide(); return TRUE;
    }
    return FALSE;
}

static void slash_paint(HDC dc, RECT *rc)
{
    fill_rect(dc, rc, C_BG);
    fill_round(dc, rc, C_PANEL, C_BORDER, S(12));
    int rh = S(44), y = S(5);
    if (g_pop_files) {   /* files: name in bold, folder below */
        if (!g_fmatch_n) {
            RECT t1 = { S(18), y, rc->right - S(14), y + rh };
            draw_text(dc, g_files_loading ? L"Indexing the project's files\x2026" : L"No files match", &t1, g_small_font, C_DIM,
                      DT_LEFT | DT_VCENTER);
            return;
        }
        for (int r = 0; r < g_fmatch_n; r++, y += rh) {
            RECT row = { S(5), y, rc->right - S(5), y + rh };
            if (r == g_slash_sel) fill_round(dc, &row, C_HOVER, C_HOVER, S(8));
            const char *p = g_files[g_fmatch[r]], *base = strrchr(p, '/');
            wchar_t wb[MAX_PATH], wd[MAX_PATH];
            utf8_to_wbuf(base ? base + 1 : p, wb, MAX_PATH);
            if (base) { char dir[MAX_PATH * 3]; snprintf(dir, sizeof dir, "%.*s", (int)(base - p), p); utf8_to_wbuf(dir, wd, MAX_PATH); }
            else wcscpy(wd, L"(project root)");
            RECT t1 = { S(18), y + S(5), rc->right - S(14), y + S(23) };
            draw_text(dc, wb, &t1, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            RECT t2 = { S(18), y + S(22), rc->right - S(14), y + S(40) };
            draw_text(dc, wd, &t2, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_PATH_ELLIPSIS);
        }
        return;
    }
    for (int r = 0; r <= g_slash_n; r++, y += rh) {
        RECT row = { S(5), y, rc->right - S(5), y + rh };
        if (r == g_slash_sel) fill_round(dc, &row, C_HOVER, C_HOVER, S(8));
        if (r == g_slash_n) {
            RECT t1 = { S(18), y, rc->right - S(14), y + rh };
            draw_text(dc, g_slash_n ? L"Edit saved prompts\x2026" : L"No saved prompt matches \x2014 edit saved prompts\x2026",
                      &t1, g_small_font, C_DIM, DT_LEFT | DT_VCENTER);
            continue;
        }
        BOOL skill = FALSE;
        const AcCmd *ac = slash_agent_cmd(r, &skill);
        if (ac) {   /* "/review-pr <number>"  ·  Claude Code   and its description below */
            wchar_t nm[160], ds[220], who[40];
            char a[160];
            snprintf(a, sizeof a, "%s%s%s%s", skill ? "$" : "/", ac->name, ac->hint[0] ? " " : "", ac->hint);
            utf8_to_wbuf(a, nm, 160);
            utf8_to_wbuf(ac->desc[0] ? ac->desc : (skill ? "One of Codex's skills" : "One of Claude Code's commands"), ds, 220);
            wcscpy(who, skill ? L"Codex skill" : L"Claude Code");
            RECT tw = { S(18), y + S(5), rc->right - S(14), y + S(23) };
            draw_text(dc, who, &tw, g_small_font, C_ACCENT, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            RECT t1 = { S(18), y + S(5), rc->right - S(110), y + S(23) };
            draw_text(dc, nm, &t1, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            RECT t2 = { S(18), y + S(22), rc->right - S(14), y + S(40) };
            draw_text(dc, ds, &t2, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            continue;
        }
        const Prompt *pr = &g_prompts[g_slash_match[r]];
        wchar_t nm[80], first[200];
        char fl[240];
        _snwprintf(nm, 79, L"/");
        utf8_to_wbuf(pr->name, nm + 1, 78);
        first_line(pr->body ? pr->body : "", fl, sizeof fl, 150);
        utf8_to_wbuf(fl, first, 200);
        RECT t1 = { S(18), y + S(5), rc->right - S(14), y + S(23) };
        draw_text(dc, nm, &t1, g_ui_bold, C_TEXT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        RECT t2 = { S(18), y + S(22), rc->right - S(14), y + S(40) };
        draw_text(dc, first, &t2, g_small_font, C_DIM, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }
}

/* ---- for screen readers (ui/accessible.c, roadmap 30b): saved prompts (then "Edit saved prompts"), or files after an
 * "@"; the one Enter picks has the focus while you type, and Up and Down move it ---- */
static int slash_acc_count(HWND h) { (void)h; return g_pop_files ? g_fmatch_n : g_slash_n + 1; }
static BOOL slash_acc_item(HWND h, int i, AccItem *o)
{
    RECT cr;
    GetClientRect(h, &cr);
    if (g_pop_files) {
        if (i < 0 || i >= g_fmatch_n) return FALSE;
        const char *p = g_files[g_fmatch[i]], *base = strrchr(p, '/');
        _snwprintf(o->name, 399, L"%ls", WT(base ? base + 1 : p));
        _snwprintf(o->desc, 399, L"%ls", WT(p));
    } else if (i == g_slash_n) {
        wcscpy(o->name, L"Edit saved prompts");
    } else if (i >= 0 && i < g_slash_n && g_slash_match[i] < 0) {   /* the agent's own (roadmap 48a) */
        BOOL skill = FALSE;
        const AcCmd *ac = slash_agent_cmd(i, &skill);
        if (!ac) return FALSE;
        _snwprintf(o->name, 399, L"%ls%ls%ls%ls", skill ? L"$" : L"/", WT(ac->name), ac->hint[0] ? L" " : L"", WT(ac->hint));
        _snwprintf(o->desc, 399, L"%ls: %ls", skill ? L"Codex skill" : L"Claude Code's command", WT(ac->desc[0] ? ac->desc : "no description"));
    } else if (i >= 0 && i < g_slash_n) {
        const Prompt *pr = &g_prompts[g_slash_match[i]];
        char line[300];
        first_line(pr->body ? pr->body : "", line, sizeof line, 250);
        _snwprintf(o->name, 399, L"/%ls", WT(pr->name));
        _snwprintf(o->desc, 399, L"%ls", WT(line));
    } else return FALSE;
    o->role = ROLE_SYSTEM_LISTITEM;
    o->state = STATE_SYSTEM_SELECTABLE | STATE_SYSTEM_FOCUSABLE | (i == g_slash_sel ? STATE_SYSTEM_SELECTED : 0);
    wcscpy(o->action, L"Pick");
    SetRect(&o->rc, 0, S(5) + i * S(44), cr.right, S(5) + (i + 1) * S(44));
    return TRUE;
}
static int slash_acc_focus(HWND h) { return IsWindowVisible(h) && GetFocus() == g_input ? g_slash_sel : -1; }
static int slash_acc_hit(HWND h, POINT p) { int r = (p.y - S(5)) / S(44); return p.y >= S(5) && r < slash_acc_count(h) ? r : -1; }
static BOOL slash_acc_act(HWND h, int i) { if (i < 0 || i >= slash_acc_count(h)) return FALSE; PostMessageW(h, WM_APP + 40, (WPARAM)i, 0); return TRUE; }
static const wchar_t *slash_acc_name(HWND h) { (void)h; return g_pop_files ? L"Files" : L"Saved prompts"; }
static const AccSource k_slash_acc = { ROLE_SYSTEM_LIST, slash_acc_name, slash_acc_count, slash_acc_item, slash_acc_focus, slash_acc_hit, slash_acc_act, NULL };

static LRESULT CALLBACK slash_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_GETOBJECT: { LRESULT r = acc_window(h, wp, lp, &k_slash_acc); if (r) return r; break; }
    case WM_APP + 40: if ((int)wp < slash_acc_count(h)) { g_slash_sel = (int)wp; slash_apply(); } return 0;
    case WM_PAINT: buffered_paint(h, slash_paint); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;   /* keep typing in the composer */
    case WM_MOUSEMOVE: {
        int r = (GET_Y_LPARAM(lp) - S(5)) / S(44), last = g_pop_files ? g_fmatch_n - 1 : g_slash_n;
        if (r >= 0 && r <= last && r != g_slash_sel) { g_slash_sel = r; InvalidateRect(h, NULL, FALSE); }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int r = (GET_Y_LPARAM(lp) - S(5)) / S(44), last = g_pop_files ? g_fmatch_n - 1 : g_slash_n;
        if (r >= 0 && r <= last) { g_slash_sel = r; slash_apply(); }
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void slash_create(void)
{
    WNDCLASSEXW wc = { 0 };
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = slash_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = L"C3Slash";
    RegisterClassExW(&wc);
    g_slash = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"C3Slash", NULL, WS_POPUP, 0, 0, 10, 10, g_hwnd, NULL,
                              GetModuleHandleW(NULL), NULL);
}
