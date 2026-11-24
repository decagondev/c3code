/* c3code: features/terminal.c. A terminal per thread: a persistent cmd.exe in the thread's folder (cd, variables and
 * history persist), a command line with history, output you can hand to the agent. Pipes, not a pseudo-console: line
 * programs work (git, npm, builds, test runners, REPLs); full-screen ones (vim, htop) don't. */
#include "app/c3.h"
#include "ui/uia_text.h"
#include "ui/uia_vt.h"

#define MAX_TERMS 16
typedef struct {
    int tid;
    PlProc *proc;
    int gen;                      /* bumped by every (re)start: output from an earlier shell is ignored */
    char *out; size_t len, cap;   /* everything shown so far (UTF-8, VT codes stripped) */
    size_t shown;                 /* how much of it is in the window */
    char *hist[50]; int nhist, hpos;
    PlPty *pty; Vt *vt;           /* full-screen mode: a pseudo-console, and the screen it draws (text/vt) */
    size_t pty_bytes;             /* what it has sent */
    BOOL no_pty;                  /* its pseudo-console showed nothing: this terminal stays in the simple mode */
} Term;
static Term g_terms[MAX_TERMS];
static HWND g_termwin, g_term_out, g_term_in, g_term_btn[3], g_term_grid;
static int g_cell_w = 8, g_cell_h = 16;   /* the grid's character cell, from the font */
static void term_layout(void);
static int g_term_shown = -1;     /* the terminal in the window */
static WNDPROC g_term_in_proc;
static HFONT g_term_font;
enum { TB_SEND = 501, TB_CLEAR, TB_RESTART };

static Term *term_for(int tid) { for (int i = 0; i < MAX_TERMS; i++) if (g_terms[i].tid == tid) return &g_terms[i]; return NULL; }

static void term_append(Term *T, const char *s, size_t n)   /* keep the last ~512 kB */
{
    if (T->len + n + 1 > (1u << 20)) {
        size_t keep = 512u << 10;
        if (keep > T->len) keep = T->len;
        memmove(T->out, T->out + T->len - keep, keep);
        T->len = keep;
        T->shown = 0;
        if (g_termwin && g_term_shown >= 0 && &g_terms[g_term_shown] == T) SetWindowTextW(g_term_out, L"");
    }
    if (T->len + n + 1 > T->cap) { T->cap = (T->len + n + 1) * 2; T->out = realloc(T->out, T->cap); }
    memcpy(T->out + T->len, s, n);
    T->len += n;
    T->out[T->len] = 0;
}

static void term_strip_vt(char *s)   /* ESC [ ... letter, ESC ] ... BEL, and stray carriage returns */
{
    char *d = s;
    for (char *p = s; *p; ) {
        if (*p == 27 && p[1] == '[') { p += 2; while (*p && !((*p >= '@' && *p <= '~'))) p++; if (*p) p++; continue; }
        if (*p == 27 && p[1] == ']') { p += 2; while (*p && *p != 7 && !(*p == 27 && p[1] == '\\')) p++; if (*p == 7) p++; else if (*p) p += 2; continue; }
        if (*p == '\r') { p++; continue; }
        *d++ = *p++;
    }
    *d = 0;
}

static void term_flush(void)   /* the new output into the window */
{
    if (!g_termwin || g_term_shown < 0) return;
    Term *T = &g_terms[g_term_shown];
    if (T->shown >= T->len) return;
    wchar_t *w = utf8_to_wide(T->out + T->shown);
    T->shown = T->len;
    if (!w) return;
    int L = GetWindowTextLengthW(g_term_out);
    SendMessageW(g_term_out, EM_SETSEL, L, L);
    SendMessageW(g_term_out, EM_REPLACESEL, FALSE, (LPARAM)w);
    SendMessageW(g_term_out, WM_VSCROLL, SB_BOTTOM, 0);
    free(w);
}

typedef struct { int idx, gen; char line[]; } TermLine;
static void term_deliver(void *arg)   /* main thread: a line of output */
{
    TermLine *tl = arg;
    Term *T = &g_terms[tl->idx];
    if (T->gen == tl->gen && T->tid) {
        char *u = console_to_utf8(tl->line);
        if (u) { term_strip_vt(u); term_append(T, u, strlen(u)); term_append(T, "\n", 1); free(u); }
        if (g_term_shown == tl->idx) term_flush();
    }
    free(tl);
}
static void term_on_line(void *ctx, const char *line)   /* the reader thread */
{
    intptr_t v = (intptr_t)ctx;
    size_t n = strlen(line);
    TermLine *tl = malloc(sizeof *tl + n + 1);
    tl->idx = (int)(v & 0xFF); tl->gen = (int)(v >> 8);
    memcpy(tl->line, line, n + 1);
    if (!pl_post_main(term_deliver, tl)) free(tl);
}
typedef struct { int idx, gen; } TermEnd;
static void term_ended(void *arg)
{
    TermEnd *te = arg;
    Term *T = &g_terms[te->idx];
    if (T->gen == te->gen && T->proc) {
        pl_proc_finish(T->proc, 2000);
        T->proc = NULL;
        term_append(T, "[the shell ended; type a command to start a new one]\n", 54);
        if (g_term_shown == te->idx) term_flush();
    }
    free(te);
}
static void term_on_done(void *ctx)
{
    intptr_t v = (intptr_t)ctx;
    TermEnd *te = malloc(sizeof *te);
    te->idx = (int)(v & 0xFF); te->gen = (int)(v >> 8);
    if (!pl_post_main(term_ended, te)) free(te);
}

/* ---- full-screen mode: a pseudo-console (platform), drawn by the screen emulator (text/vt) ---- */

typedef struct { int idx, gen; size_t n; char data[]; } TermBytes;
static void pty_deliver(void *arg)   /* main thread: what the program wrote, onto the screen */
{
    TermBytes *b = arg;
    Term *T = &g_terms[b->idx];
    if (T->gen == b->gen && T->vt) {
        T->pty_bytes += b->n;
        vt_feed(T->vt, b->data, b->n);
        if (g_term_shown == b->idx && g_term_grid) { InvalidateRect(g_term_grid, NULL, FALSE); uia_text_changed(g_term_grid); uia_text_caret_moved(g_term_grid); }   /* (and said to a screen reader) */
    }
    free(b);
}
static void pty_on_data(void *ctx, const char *d, size_t n)   /* the reader thread */
{
    intptr_t v = (intptr_t)ctx;
    TermBytes *b = malloc(sizeof *b + n);
    b->idx = (int)(v & 0xFF); b->gen = (int)(v >> 8); b->n = n;
    memcpy(b->data, d, n);
    if (!pl_post_main(pty_deliver, b)) free(b);
}
static void pty_ended(void *arg)
{
    TermEnd *te = arg;
    Term *T = &g_terms[te->idx];
    if (T->gen == te->gen && T->pty) {
        pl_pty_finish(T->pty, 2000);
        T->pty = NULL;
        if (T->vt) vt_feed(T->vt, "\r\n[the shell ended; Restart for a new one]", 45);
        if (g_term_shown == te->idx && g_term_grid) InvalidateRect(g_term_grid, NULL, FALSE);
    }
    free(te);
}
static void pty_on_done(void *ctx) { intptr_t v = (intptr_t)ctx; TermEnd *te = malloc(sizeof *te); te->idx = (int)(v & 0xFF); te->gen = (int)(v >> 8); if (!pl_post_main(pty_ended, te)) free(te); }

static void grid_size(int *cols, int *rows)   /* how many cells fit in the grid */
{
    RECT rc = { 0, 0, S(880), S(420) };
    if (g_term_grid) GetClientRect(g_term_grid, &rc);
    *cols = rc.right / (g_cell_w ? g_cell_w : 8); *rows = rc.bottom / (g_cell_h ? g_cell_h : 16);
    if (*cols < 20) *cols = 20;
    if (*rows < 5) *rows = 5;
}

static BOOL term_start(Term *T)   /* cmd.exe in the thread's folder; the prompt ends its line, so it's shown */
{
    Thread *t = thread_by_id(T->tid);
    if (!t) return FALSE;
    char err[100];
    T->gen = (T->gen + 1) & 0xFFFFFF;
    intptr_t ctx = (intptr_t)(T - g_terms) | ((intptr_t)T->gen << 8);
    const char *screen = getenv("C3_TEST_TERM_SCREEN");   /* (the tests: the grid, showing what a file holds, as a program wrote it; no shell) */
    if (screen) {
        int cols, rows;
        size_t n = 0;
        char *d = pl_read_file(screen, &n);
        grid_size(&cols, &rows);
        if (!T->vt) T->vt = vt_new(cols, rows, 2000);
        if (d) vt_feed(T->vt, d, n);
        free(d);
        return TRUE;
    }
    if (g_term_pty && !T->no_pty && pl_pty_available()) {   /* full-screen programs work here (experimental: Windows' ConPTY) */
        int cols, rows;
        grid_size(&cols, &rows);
        if (!T->vt) T->vt = vt_new(cols, rows, 2000);
        else vt_resize(T->vt, cols, rows);
        T->pty = pl_pty_start("cmd.exe", t->folder, cols, rows, pty_on_data, pty_on_done, (void *)ctx, err, sizeof err);
        if (T->pty) {   /* cmd.exe prints its prompt at once: if nothing comes, this pseudo-console doesn't work here */
            T->pty_bytes = 0;
            if (g_termwin) SetTimer(g_termwin, 100 + (UINT_PTR)(T - g_terms), 4000, NULL);
            return TRUE;
        }
        char m[200]; snprintf(m, sizeof m, "[the pseudo-console didn't start (%s): using the simple mode]\n", err); term_append(T, m, strlen(m));
        vt_free(T->vt); T->vt = NULL;
    }
    T->proc = pl_proc_start("cmd.exe /d /k prompt $P$G$_", t->folder, NULL, term_on_line, term_on_done, (void *)ctx, err, sizeof err);
    if (!T->proc) { char m[160]; snprintf(m, sizeof m, "[couldn't start cmd.exe: %s]\n", err); term_append(T, m, strlen(m)); return FALSE; }
    return TRUE;
}

static void term_stop(Term *T)
{
    if (T->proc) { pl_proc_kill(T->proc); pl_proc_finish(T->proc, 2000); T->proc = NULL; }
    if (T->pty) { pl_pty_kill(T->pty); pl_pty_finish(T->pty, 2000); T->pty = NULL; }
    T->gen = (T->gen + 1) & 0xFFFFFF;
}

static void term_run(Term *T, const char *cmd)   /* a command line, as if typed */
{
    if (!T->proc && !term_start(T)) { term_flush(); return; }
    term_append(T, "> ", 2);
    term_append(T, cmd, strlen(cmd));
    term_append(T, "\n", 1);
    term_flush();
    /* cmd.exe reads its console code page from a pipe: convert back */
    wchar_t *w = utf8_to_wide(cmd);
    int n = w ? WideCharToMultiByte(GetConsoleOutputCP() ? GetConsoleOutputCP() : CP_OEMCP, 0, w, -1, NULL, 0, NULL, NULL) : 0;
    char *b = n ? malloc((size_t)n + 2) : NULL;
    if (b) {
        WideCharToMultiByte(GetConsoleOutputCP() ? GetConsoleOutputCP() : CP_OEMCP, 0, w, -1, b, n, NULL, NULL);
        strcat(b, "\n");   /* not \r\n: cmd.exe takes either, and a Linux shell (wsl, Git Bash) would read the \r as part of the command */
        pl_proc_write(T->proc, b, strlen(b));
        free(b);
    }
    free(w);
    if (T->nhist == 50) { free(T->hist[0]); memmove(T->hist, T->hist + 1, sizeof T->hist[0] * 49); T->nhist--; }
    if (!T->nhist || strcmp(T->hist[T->nhist - 1], cmd)) T->hist[T->nhist++] = xstrdup(cmd);
    T->hpos = T->nhist;
}

static void term_send_to_agent(void)   /* the selection, or the last 80 lines, as context for the next message */
{
    if (g_term_shown < 0) return;
    Term *T = &g_terms[g_term_shown];
    Thread *t = thread_by_id(T->tid);
    if (!t) return;
    char *text = NULL;
    CHARRANGE cr;
    if (g_termwin) SendMessageW(g_term_out, EM_EXGETSEL, 0, (LPARAM)&cr); else cr.cpMin = cr.cpMax = 0;
    if (cr.cpMax > cr.cpMin) {
        wchar_t *w = malloc(((size_t)(cr.cpMax - cr.cpMin) + 2) * sizeof(wchar_t));
        SendMessageW(g_term_out, EM_GETSELTEXT, 0, (LPARAM)w);
        text = wide_to_utf8(w);
        free(w);
        if (text) { char *d = text; for (char *q = text; *q; q++) if (*q != '\r') *d++ = *q; *d = 0; }
    } else if (T->vt) {   /* full-screen mode: what's on the screen */
        size_t cap = 4096, len = 0;
        text = malloc(cap); text[0] = 0;
        for (int y = 0; y < vt_rows(T->vt); y++) {
            char *r = vt_row_text(T->vt, y);
            size_t k = strlen(r);
            if (len + k + 2 > cap) { cap = (len + k + 2) * 2; text = realloc(text, cap); }
            memcpy(text + len, r, k); len += k; text[len++] = '\n'; text[len] = 0;
            free(r);
        }
    } else text = tu_tail_lines(T->out ? T->out : "", 80);
    if (!text) return;
    size_t cap = strlen(text) + 200;
    free(t->shell_ctx);
    t->shell_ctx = malloc(cap);
    snprintf(t->shell_ctx, cap, "From my terminal in this project:\n```\n%s\n```", text);
    free(t->shell_ctx_cmd);
    t->shell_ctx_cmd = xstrdup("terminal");
    free(text);
    if (t != g_cur) thread_select(t);
    update_attach_ui();
    SetForegroundWindow(g_hwnd);
    SetFocus(g_input);
}

static LRESULT CALLBACK term_input_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)   /* Enter runs; Up / Down: history */
{
    if (g_term_shown >= 0 && msg == WM_KEYDOWN) {
        Term *T = &g_terms[g_term_shown];
        if (wp == VK_ESCAPE) {   /* back to the conversation; the shell keeps running */
            ShowWindow(g_termwin, SW_HIDE);
            SetForegroundWindow(g_hwnd);
            SetFocus(g_input);
            return 0;
        }
        if (wp == VK_RETURN) {
            char *cmd = edit_text_utf8(h);
            SetWindowTextW(h, L"");
            if (cmd) { term_run(T, cmd); free(cmd); }
            return 0;
        }
        if ((wp == VK_UP && T->hpos > 0) || (wp == VK_DOWN && T->hpos < T->nhist)) {
            T->hpos += wp == VK_UP ? -1 : 1;
            wchar_t *w = T->hpos < T->nhist ? utf8_to_wide(T->hist[T->hpos]) : NULL;
            SetWindowTextW(h, w ? w : L"");
            free(w);
            SendMessageW(h, EM_SETSEL, 0x7FFFFFFF, 0x7FFFFFFF);
            return 0;
        }
    }
    if (msg == WM_CHAR && (wp == '\r' || wp == '\n' || wp == 27)) return 0;
    return CallWindowProcW(g_term_in_proc, h, msg, wp, lp);
}

static COLORREF vt_rgb(uint32_t c, COLORREF dflt) { return c == VT_DEFAULT ? dflt : RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }

static void grid_paint(HWND h)   /* the emulator's screen: runs of cells with the same look, then the cursor */
{
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    HDC dc = CreateCompatibleDC(wdc);
    HBITMAP bm = CreateCompatibleBitmap(wdc, rc.right, rc.bottom), old = SelectObject(dc, bm);
    FillRect(dc, &rc, g_br_bg);
    Term *T = g_term_shown >= 0 ? &g_terms[g_term_shown] : NULL;
    if (T && T->vt) {
        HFONT of = SelectObject(dc, g_term_font);
        int cols = vt_cols(T->vt), rows = vt_rows(T->vt);
        wchar_t run[512];
        for (int y = 0; y < rows; y++) {
            const VtCell *r = vt_row(T->vt, y);
            for (int x = 0; x < cols; ) {
                COLORREF fg = vt_rgb(r[x].fg, C_TEXT), bg = vt_rgb(r[x].bg, C_BG);
                if (r[x].attr & VT_INVERSE) { COLORREF k = fg; fg = bg; bg = k; }
                int x0 = x, n = 0;
                while (x < cols && n < 510) {
                    COLORREF f2 = vt_rgb(r[x].fg, C_TEXT), b2 = vt_rgb(r[x].bg, C_BG);
                    if (r[x].attr & VT_INVERSE) { COLORREF k = f2; f2 = b2; b2 = k; }
                    if (f2 != fg || b2 != bg || ((r[x].attr ^ r[x0].attr) & VT_UNDERLINE)) break;
                    uint32_t ch = r[x].ch ? r[x].ch : ' ';
                    run[n++] = ch < 0x10000 ? (wchar_t)ch : L'?';
                    x++;
                }
                RECT cr = { x0 * g_cell_w, y * g_cell_h, x * g_cell_w, (y + 1) * g_cell_h };
                SetTextColor(dc, fg); SetBkColor(dc, bg);
                ExtTextOutW(dc, cr.left, cr.top, ETO_OPAQUE | ETO_CLIPPED, &cr, run, (UINT)n, NULL);
                if (r[x0].attr & VT_UNDERLINE) { RECT ul = { cr.left, cr.bottom - 1, cr.right, cr.bottom }; HBRUSH ub = CreateSolidBrush(fg); FillRect(dc, &ul, ub); DeleteObject(ub); }
            }
        }
        int cx, cy, vis;
        vt_cursor(T->vt, &cx, &cy, &vis);
        if (vis && GetFocus() == h) { RECT cr = { cx * g_cell_w, cy * g_cell_h, (cx + 1) * g_cell_w, (cy + 1) * g_cell_h }; InvertRect(dc, &cr); }
        else if (vis) { RECT cr = { cx * g_cell_w, (cy + 1) * g_cell_h - S(2), (cx + 1) * g_cell_w, (cy + 1) * g_cell_h }; InvertRect(dc, &cr); }
        SelectObject(dc, of);
    }
    BitBlt(wdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bm);
    DeleteDC(dc);
    EndPaint(h, &ps);
}

static void grid_send(const char *s, size_t n) { Term *T = g_term_shown >= 0 ? &g_terms[g_term_shown] : NULL; if (T && T->pty) pl_pty_write(T->pty, s, n); }

/* ---------- screen readers (roadmap 34): the grid as a document, through UI Automation's text pattern (ui/uia_text.c).
 * Its lines: the history above the screen, then the screen down to the caret or its last text. ---------- */
static Vt *grid_vt(HWND h) { (void)h; Term *T = g_term_shown >= 0 ? &g_terms[g_term_shown] : NULL; return T ? T->vt : NULL; }


static LRESULT CALLBACK grid_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)   /* the keys go to the program */
{
    Term *T = g_term_shown >= 0 ? &g_terms[g_term_shown] : NULL;
    switch (msg) {
    case WM_PAINT: grid_paint(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_GETOBJECT: { LRESULT r = uia_text_window(h, wp, lp, uia_vt_source(grid_vt, &g_cell_w, &g_cell_h)); if (r) return r; break; }   /* screen readers (roadmap 34) */
    case WM_DESTROY: uia_text_destroyed(h); break;
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS | DLGC_WANTCHARS | DLGC_WANTARROWS | DLGC_WANTTAB;
    case WM_LBUTTONDOWN: SetFocus(h); return 0;
    case WM_SETFOCUS: case WM_KILLFOCUS: InvalidateRect(h, NULL, FALSE); return 0;
    case WM_SIZE:
        if (T && T->vt) {
            int cols, rows;
            grid_size(&cols, &rows);
            if (cols != vt_cols(T->vt) || rows != vt_rows(T->vt)) { vt_resize(T->vt, cols, rows); if (T->pty) pl_pty_resize(T->pty, cols, rows); }
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        if (wp == VK_OEM_3 && (GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000)) {   /* Ctrl+Shift+`: back to the conversation */
            ShowWindow(g_termwin, SW_HIDE); SetForegroundWindow(g_hwnd); SetFocus(g_input); return 0;
        }
        static const struct { WPARAM vk; int key; } map[] = {
            { VK_UP, VT_KEY_UP }, { VK_DOWN, VT_KEY_DOWN }, { VK_RIGHT, VT_KEY_RIGHT }, { VK_LEFT, VT_KEY_LEFT }, { VK_HOME, VT_KEY_HOME },
            { VK_END, VT_KEY_END }, { VK_PRIOR, VT_KEY_PGUP }, { VK_NEXT, VT_KEY_PGDN }, { VK_INSERT, VT_KEY_INSERT }, { VK_DELETE, VT_KEY_DELETE },
            { VK_F1, VT_KEY_F1 }, { VK_F2, VT_KEY_F2 }, { VK_F3, VT_KEY_F3 }, { VK_F4, VT_KEY_F4 }, { VK_F5, VT_KEY_F5 }, { VK_F6, VT_KEY_F6 },
            { VK_F7, VT_KEY_F7 }, { VK_F8, VT_KEY_F8 }, { VK_F9, VT_KEY_F9 }, { VK_F10, VT_KEY_F10 }, { VK_F11, VT_KEY_F11 }, { VK_F12, VT_KEY_F12 } };
        for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
            if (map[i].vk == wp) { const char *s = vt_key(map[i].key, T && T->vt ? vt_app_cursor(T->vt) : 0); if (s) grid_send(s, strlen(s)); return 0; }
        break;   /* letters, Enter, Backspace, Tab, Esc, Ctrl+letters arrive as WM_CHAR */
    }
    case WM_CHAR: {
        wchar_t c = (wchar_t)wp;
        if (c == 0x08) { grid_send("\x7f", 1); return 0; }   /* Backspace: what terminals send */
        char u[8];
        int n = WideCharToMultiByte(CP_UTF8, 0, &c, 1, u, sizeof u, NULL, NULL);
        if (n > 0) grid_send(u, (size_t)n);
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void term_layout(void)   /* the grid (full-screen mode) or the output and the command line */
{
    if (!g_termwin) return;
    RECT rc;
    GetClientRect(g_termwin, &rc);
    int W = rc.right, H = rc.bottom;
    Term *T = g_term_shown >= 0 ? &g_terms[g_term_shown] : NULL;
    BOOL grid = T && T->vt;
    ShowWindow(g_term_out, grid ? SW_HIDE : SW_SHOW);
    ShowWindow(g_term_in, grid ? SW_HIDE : SW_SHOW);
    ShowWindow(g_term_grid, grid ? SW_SHOW : SW_HIDE);
    MoveWindow(g_term_out, S(12), S(48), W - S(24), H - S(48) - S(52), TRUE);
    MoveWindow(g_term_in, S(12), H - S(44), W - S(24), S(32), TRUE);
    MoveWindow(g_term_grid, S(12), S(48), W - S(24), H - S(48) - S(12), TRUE);
}

static LRESULT CALLBACK term_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), x = S(12);
        static const int bw[3] = { 190, 80, 90 };
        for (int k = 0; k < 3; k++) { MoveWindow(g_term_btn[k], x, S(10), S(bw[k]), S(30), TRUE); x += S(bw[k]) + S(8); }
        (void)W; (void)H;
        term_layout();
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_DRAWITEM: { const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp; if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; } return FALSE; }
    case WM_CTLCOLOREDIT: { HDC dc = (HDC)wp; SetTextColor(dc, C_TEXT); SetBkColor(dc, C_PANEL); return (LRESULT)g_br_panel; }
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) { Term *T = g_term_shown >= 0 ? &g_terms[g_term_shown] : NULL; SetFocus(T && T->vt ? g_term_grid : g_term_in); }
        return 0;
    case WM_COMMAND:
        if (g_term_shown >= 0) {
            Term *T = &g_terms[g_term_shown];
            if (LOWORD(wp) == TB_SEND) term_send_to_agent();
            else if (LOWORD(wp) == TB_CLEAR) {
                T->len = T->shown = 0; if (T->out) T->out[0] = 0; SetWindowTextW(g_term_out, L"");
                if (T->vt) { vt_feed(T->vt, "\x1b[2J\x1b[H", 7); InvalidateRect(g_term_grid, NULL, FALSE); }
            }
            else if (LOWORD(wp) == TB_RESTART) { term_stop(T); term_append(T, "[restarted]\n", 12); if (T->vt) { vt_free(T->vt); T->vt = NULL; } term_start(T); term_layout(); term_flush(); }
            SetFocus(T->vt ? g_term_grid : g_term_in);
        }
        return 0;
    case WM_TIMER:
        if (wp >= 100 && wp < 100 + MAX_TERMS) {   /* the pseudo-console's check: silent means broken; back to the simple mode */
            KillTimer(h, wp);
            Term *T = &g_terms[wp - 100];
            BOOL shown_text = FALSE;   /* any visible character: a working pseudo-console shows cmd.exe's banner and prompt */
            for (int y = 0; T->vt && y < vt_rows(T->vt) && !shown_text; y++) {
                const VtCell *r = vt_row(T->vt, y);
                for (int x = 0; x < vt_cols(T->vt); x++) if (r[x].ch && r[x].ch != ' ') { shown_text = TRUE; break; }
            }
            if (T->pty && T->vt && !shown_text) {   /* (a broken one may send set-up codes, but never text) */
                term_stop(T);
                vt_free(T->vt); T->vt = NULL;
                T->no_pty = TRUE;   /* or the restart below would try the pseudo-console again */
                term_append(T, "[the pseudo-console showed nothing, so this terminal uses the simple mode]\n", 75);
                term_start(T);
                term_layout();
                term_flush();
                if (g_term_shown == (int)(T - g_terms)) SetFocus(g_term_in);
            }
        }
        return 0;
    case WM_CLOSE: ShowWindow(h, SW_HIDE); return 0;   /* the shells keep running; reopen with Ctrl+Shift+` */
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void term_window(void)
{
    if (g_termwin) return;
    WNDCLASSEXW wc = { 0 };
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = term_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = L"C3Terminal";
    RegisterClassExW(&wc);
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    g_termwin = CreateWindowExW(0, L"C3Terminal", L"Terminal", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(120), pr.top + S(120), S(900), S(520),
                                g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_termwin);
    static const wchar_t *labels[3] = { L"Send output to the agent", L"Clear", L"Restart" };
    for (int k = 0; k < 3; k++) {
        g_term_btn[k] = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, g_termwin,
                                        (HMENU)(INT_PTR)(TB_SEND + k), GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(g_term_btn[k], button_proc, 60 + k, 0);
    }
    const char *mono = getenv("C3CODE_MONO_FONT");
    wchar_t mf[64] = L"Consolas";
    if (mono && *mono) utf8_to_wbuf(mono, mf, 64);
    g_term_font = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, mf);
    g_term_out = CreateWindowExW(0, MSFTEDIT_CLASS, NULL, WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | ES_NOHIDESEL,
                                 0, 0, 10, 10, g_termwin, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_term_out, EM_SETBKGNDCOLOR, 0, C_BG);
    SendMessageW(g_term_out, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
    SendMessageW(g_term_out, WM_SETFONT, (WPARAM)g_term_font, TRUE);
    CHARFORMAT2W cf = { 0 };
    cf.cbSize = sizeof cf; cf.dwMask = CFM_COLOR; cf.crTextColor = C_TEXT;
    SendMessageW(g_term_out, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    dark_control(g_term_out);
    g_term_in = CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, g_termwin, NULL, GetModuleHandleW(NULL), NULL);
    acc_label(g_term_out, NULL, L"Terminal output");   /* (the simple mode: standard controls, named) */
    acc_label(g_term_in, NULL, L"Terminal command");
    WNDCLASSEXW gc = { 0 };   /* full-screen mode's grid */
    gc.cbSize = sizeof gc; gc.lpfnWndProc = grid_proc; gc.hInstance = GetModuleHandleW(NULL); gc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_IBEAM); gc.lpszClassName = L"C3TermGrid";
    RegisterClassExW(&gc);
    g_term_grid = CreateWindowExW(0, L"C3TermGrid", NULL, WS_CHILD, 0, 0, 10, 10, g_termwin, NULL, GetModuleHandleW(NULL), NULL);
    {
        HDC dc = GetDC(g_termwin);
        HFONT of = SelectObject(dc, g_term_font);
        TEXTMETRICW tm;
        GetTextMetricsW(dc, &tm);
        g_cell_w = tm.tmAveCharWidth > 0 ? tm.tmAveCharWidth : 8;
        g_cell_h = tm.tmHeight > 0 ? tm.tmHeight : 16;
        SelectObject(dc, of);
        ReleaseDC(g_termwin, dc);
    }
    SendMessageW(g_term_in, WM_SETFONT, (WPARAM)g_term_font, TRUE);
    g_term_in_proc = (WNDPROC)SetWindowLongPtrW(g_term_in, GWLP_WNDPROC, (LONG_PTR)term_input_proc);
    RECT rc;
    GetClientRect(g_termwin, &rc);
    SendMessageW(g_termwin, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
}

void terminal_open(Thread *t)   /* this thread's terminal (started the first time); again: back to the conversation */
{
    if (!t) return;
    if (g_termwin && IsWindowVisible(g_termwin) && GetForegroundWindow() == g_termwin && g_term_shown >= 0 && g_terms[g_term_shown].tid == t->id) {
        ShowWindow(g_termwin, SW_HIDE); SetForegroundWindow(g_hwnd); SetFocus(g_input); return;
    }
    Term *T = term_for(t->id);
    if (!T) {
        for (int i = 0; i < MAX_TERMS && !T; i++) if (!g_terms[i].tid) T = &g_terms[i];
        if (!T) {   /* all in use: reuse the first one whose thread is gone, else the first */
            for (int i = 0; i < MAX_TERMS && !T; i++) if (!thread_by_id(g_terms[i].tid)) T = &g_terms[i];
            if (!T) T = &g_terms[0];
            term_stop(T);
            T->len = T->shown = 0;
        }
        T->tid = t->id;
        T->no_pty = FALSE;   /* a new thread's terminal gets a fresh try */
        term_start(T);
    }
    term_window();
    g_term_shown = (int)(T - g_terms);
    T->shown = 0;
    SetWindowTextW(g_term_out, L"");
    wchar_t title[300];
    _snwprintf(title, 299, L"Terminal: %ls", WT(t->folder));
    title[299] = 0;
    SetWindowTextW(g_termwin, title);
    if (T->pty) SetTimer(g_termwin, 100 + (UINT_PTR)(T - g_terms), 4000, NULL);   /* the check (harmless if it already shows text) */
    term_flush();
    ShowWindow(g_termwin, SW_SHOWNORMAL);
    term_layout();
    SetForegroundWindow(g_termwin);
    SetFocus(T->vt ? g_term_grid : g_term_in);
}

/* the threads' shells go when c3code does */
static void term_on_closing(const Event *e, void *ctx) { (void)ctx; Term *T = term_for(e->thread); if (T) { term_stop(T); T->tid = 0; } }
__attribute__((constructor)) static void term_listen(void) { ev_subscribe(EV_CLOSING, term_on_closing, NULL); }

static BOOL cmd_term_when(Thread *t) { return t != NULL; }
static void cmd_term_run(Thread *t) { terminal_open(t); }
CMD(k_cmd_term, 56, L"Terminal", L"a shell in this thread's folder", L"Ctrl+Shift+`", NULL, NULL, cmd_term_when, cmd_term_run)
static BOOL cmd_term_send_when(Thread *t) { return t && term_for(t->id) && term_for(t->id)->len; }
static void cmd_term_send_run(Thread *t) { Term *T = term_for(t->id); if (T) { g_term_shown = (int)(T - g_terms); term_send_to_agent(); } }
CMD(k_cmd_term_send, 57, L"Send terminal output to the agent", L"the last 80 lines, as context for your next message", NULL, NULL, NULL, cmd_term_send_when, cmd_term_send_run)

static BOOL mi_term_pty_checked(const MenuCtx *c) { (void)c; return g_term_pty; }
static void mi_term_pty_run(const MenuCtx *c)
{
    (void)c;
    g_term_pty = !g_term_pty;
    save_index();
    if (g_term_pty && !pl_pty_available()) MessageBoxW(g_hwnd, L"This Windows has no pseudo-console (it needs Windows 10 version 1809 or later), so terminals keep the simple mode.", APP_TITLE, MB_ICONINFORMATION | MB_OK);
    else { wcscpy(g_flash, L"New terminals use the new mode (Restart a terminal to switch it)"); g_flash_tick = GetTickCount(); }
}
MENU_ITEM(k_mi_term_pty, MENU_SETTINGS, 47, L"Terminal: full-screen programs (pseudo-console)", NULL, NULL, NULL, mi_term_pty_checked, mi_term_pty_run)
