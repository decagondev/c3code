/* c3code: ui/file_editor.c. A file editor: open a file from a link, the review panel or Ctrl+K; syntax colours from the
 * lexer (text/lexer); save keeps the file's line endings and BOM; an agent's changes on disk reload by themselves; and
 * "Ask the agent to revise this" sends a selection with an instruction to the thread. */
#define COBJMACROS   /* the TOM interface macros (ITextDocument_Undo...) */
#include "app/c3.h"
#include <richole.h>
#include <tom.h>
#include "text/lexer.h"

#define MAX_EDITORS 16
#define ED_MAX_BYTES (2u << 20)
enum { EB_SAVE = 501, EB_RELOAD, EB_REVISE, EB_EXTERNAL };
typedef struct {
    HWND win, edit, note, btn[4];
    wchar_t path[MAX_PATH];
    int tid;                      /* the thread it was opened from: revisions go there */
    BOOL crlf, bom, dirty, quiet; /* quiet: we're changing the text ourselves */
    BOOL disk_changed;
    FILETIME mtime;
    ITextDocument *doc;           /* TOM: to keep colouring out of the undo history */
} Editor;
static Editor g_ed[MAX_EDITORS];
static const GUID k_iid_text_document = { 0x8CC497C0, 0xA1DF, 0x11CE, { 0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D } };

static Editor *ed_of(HWND h) { for (int i = 0; i < MAX_EDITORS; i++) if (g_ed[i].win && (g_ed[i].win == h || g_ed[i].edit == h)) return &g_ed[i]; return NULL; }

static BOOL file_mtime(const wchar_t *path, FILETIME *ft)
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &a)) return FALSE;
    *ft = a.ftLastWriteTime;
    return TRUE;
}

static void ed_title(Editor *e)
{
    wchar_t t[MAX_PATH + 40];
    const wchar_t *base = wcsrchr(e->path, L'\\');
    _snwprintf(t, MAX_PATH + 39, L"%ls%ls \x2014 %ls", e->dirty ? L"\x25CF " : L"", base ? base + 1 : e->path, e->path);
    t[MAX_PATH + 39] = 0;
    SetWindowTextW(e->win, t);
}

static void ed_note(Editor *e, const wchar_t *text) { SetWindowTextW(e->note, text ? text : L""); }

static COLORREF tok_color(int tok, BOOL *italic)
{
    *italic = FALSE;
    if (g_colors.high_contrast) return C_TEXT;   /* high contrast: the system's text colour, not syntax hues */
    switch (tok) {
    case T_KW: return RGB(198, 120, 221);
    case T_TYPE: return RGB(86, 182, 194);
    case T_STR: return RGB(152, 195, 121);
    case T_NUM: return RGB(209, 154, 102);
    case T_COMMENT: *italic = TRUE; return RGB(108, 114, 126);
    case T_FUNC: return RGB(97, 175, 239);
    case T_PRE: case T_KEY: case T_TAG: return RGB(224, 108, 117);
    case T_VAR: return RGB(229, 192, 123);
    case T_ATTR: return RGB(209, 154, 102);
    case T_ADD: return RGB(160, 220, 160);
    case T_DEL: return RGB(240, 160, 165);
    case T_HUNK: return RGB(86, 182, 194);
    default: return RGB(204, 208, 214);
    }
}

typedef struct { Editor *e; long pos; } HlCtx;
static void ed_on_token(const char *s, size_t n, int tok, void *ctx)   /* colour one token (positions in UTF-16 units) */
{
    HlCtx *h = ctx;
    if (tok >= HL_ROW_PLAIN) return;
    long len = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c & 0xC0) != 0x80) len += c >= 0xF0 ? 2 : 1;
    }
    if (tok != T_PLAIN && len) {
        BOOL it;
        CHARFORMAT2W cf = { 0 };
        cf.cbSize = sizeof cf;
        cf.dwMask = CFM_COLOR | CFM_ITALIC;
        cf.crTextColor = tok_color(tok, &it);
        cf.dwEffects = it ? CFE_ITALIC : 0;
        CHARRANGE cr = { h->pos, h->pos + len };
        SendMessageW(h->e->edit, EM_EXSETSEL, 0, (LPARAM)&cr);
        SendMessageW(h->e->edit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    }
    h->pos += len;
}

static void ed_highlight(Editor *e)   /* the whole file, through the lexer; not in the undo history, no flicker */
{
    GETTEXTLENGTHEX gl = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    long n = (long)SendMessageW(e->edit, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    if (n <= 0 || n > 300000) return;   /* very large files stay plain */
    wchar_t *w = malloc(((size_t)n + 1) * sizeof(wchar_t));
    GETTEXTEX gt = { (DWORD)((n + 1) * sizeof(wchar_t)), GT_DEFAULT, 1200, NULL, NULL };   /* \r line ends: positions match */
    SendMessageW(e->edit, EM_GETTEXTEX, (WPARAM)&gt, (LPARAM)w);
    for (long i = 0; i < n; i++) if (w[i] == L'\r') w[i] = L'\n';
    char *u = wide_to_utf8(w);
    free(w);
    if (!u) return;
    const wchar_t *ext = wcsrchr(e->path, L'.');
    char lang[16] = "";
    if (ext) { char *le = wide_to_utf8(ext + 1); if (le) { snprintf(lang, sizeof lang, "%s", le); free(le); } }
    e->quiet = TRUE;
    if (e->doc) ITextDocument_Undo(e->doc, tomSuspend, NULL);
    SendMessageW(e->edit, WM_SETREDRAW, FALSE, 0);
    CHARRANGE keep;
    POINT scroll;
    SendMessageW(e->edit, EM_EXGETSEL, 0, (LPARAM)&keep);
    SendMessageW(e->edit, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    CHARFORMAT2W cf = { 0 };
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_COLOR | CFM_ITALIC;
    cf.crTextColor = RGB(204, 208, 214);
    SendMessageW(e->edit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    HlCtx h = { e, 0 };
    hl_lex(lang, strlen(lang), u, strlen(u), ed_on_token, &h);
    SendMessageW(e->edit, EM_EXSETSEL, 0, (LPARAM)&keep);
    SendMessageW(e->edit, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
    SendMessageW(e->edit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(e->edit, NULL, FALSE);
    if (e->doc) ITextDocument_Undo(e->doc, tomResume, NULL);
    e->quiet = FALSE;
    free(u);
}

static BOOL ed_load(Editor *e, BOOL keep_place)   /* read the file: encoding (BOM), line endings */
{
    size_t len = 0;
    char *raw = read_file(e->path, &len);
    if (!raw) { ed_note(e, L"Couldn't read the file."); return FALSE; }
    if (len > ED_MAX_BYTES) { free(raw); ed_note(e, L"The file is larger than 2 MB: open it in another editor."); return FALSE; }
    const char *body = raw;
    e->bom = len >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF;
    if (e->bom) body += 3;
    e->crlf = strstr(body, "\r\n") != NULL;
    wchar_t *w = utf8_to_wide(body);
    free(raw);
    if (!w) { ed_note(e, L"The file isn't UTF-8 text."); return FALSE; }
    POINT scroll = { 0, 0 };
    CHARRANGE sel = { 0, 0 };
    if (keep_place) { SendMessageW(e->edit, EM_GETSCROLLPOS, 0, (LPARAM)&scroll); SendMessageW(e->edit, EM_EXGETSEL, 0, (LPARAM)&sel); }
    e->quiet = TRUE;
    SETTEXTEX st = { ST_DEFAULT, 1200 };
    SendMessageW(e->edit, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)w);
    free(w);
    SendMessageW(e->edit, EM_EMPTYUNDOBUFFER, 0, 0);
    e->quiet = FALSE;
    ed_highlight(e);
    if (keep_place) { SendMessageW(e->edit, EM_EXSETSEL, 0, (LPARAM)&sel); SendMessageW(e->edit, EM_SETSCROLLPOS, 0, (LPARAM)&scroll); }
    file_mtime(e->path, &e->mtime);
    e->dirty = e->disk_changed = FALSE;
    ed_title(e);
    ed_note(e, L"");
    return TRUE;
}

static BOOL ed_save(Editor *e)   /* back to disk with its BOM and line endings */
{
    GETTEXTLENGTHEX gl = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    long n = (long)SendMessageW(e->edit, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    wchar_t *w = malloc(((size_t)n + 1) * sizeof(wchar_t));
    GETTEXTEX gt = { (DWORD)((n + 1) * sizeof(wchar_t)), GT_DEFAULT, 1200, NULL, NULL };
    SendMessageW(e->edit, EM_GETTEXTEX, (WPARAM)&gt, (LPARAM)w);
    char *u = wide_to_utf8(w);
    free(w);
    if (!u) return FALSE;
    size_t L = strlen(u), lines = 0;
    for (size_t i = 0; i < L; i++) lines += u[i] == '\r';
    char *out = malloc(L + lines + 4), *o = out;
    if (e->bom) { *o++ = (char)0xEF; *o++ = (char)0xBB; *o++ = (char)0xBF; }
    for (size_t i = 0; i < L; i++) {
        if (u[i] == '\r') { if (e->crlf) *o++ = '\r'; *o++ = '\n'; }
        else *o++ = u[i];
    }
    free(u);
    char *p8 = wide_to_utf8(e->path);
    BOOL ok = p8 && pl_write_file(p8, out, (size_t)(o - out));
    free(p8);
    free(out);
    if (!ok) { ed_note(e, L"Couldn't save the file."); return FALSE; }
    file_mtime(e->path, &e->mtime);
    e->dirty = e->disk_changed = FALSE;
    ed_title(e);
    ed_note(e, L"Saved.");
    ed_highlight(e);
    return TRUE;
}

static void ed_revise(Editor *e)   /* the selection, an instruction, to the thread */
{
    CHARRANGE cr;
    SendMessageW(e->edit, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMax <= cr.cpMin) { ed_note(e, L"Select the part to revise first."); return; }
    Thread *t = thread_by_id(e->tid);
    if (!t) t = g_cur;
    if (!t) return;
    wchar_t how[1500] = L"";
    g_prompt_ok_label = L"Ask the agent";
    BOOL ok = prompt_text(L"Revise the selection", L"What should change? The agent edits the file; it reloads here.", how, 1500);
    g_prompt_ok_label = NULL;
    if (!ok || !how[0]) return;
    if (e->dirty && !ed_save(e)) return;   /* the agent must see what you see */
    long l1 = (long)SendMessageW(e->edit, EM_EXLINEFROMCHAR, 0, cr.cpMin) + 1, l2 = (long)SendMessageW(e->edit, EM_EXLINEFROMCHAR, 0, cr.cpMax - 1) + 1;
    wchar_t *sel = malloc(((size_t)(cr.cpMax - cr.cpMin) + 2) * sizeof(wchar_t));
    SendMessageW(e->edit, EM_GETSELTEXT, 0, (LPARAM)sel);
    for (wchar_t *c = sel; *c; c++) if (*c == L'\r') *c = L'\n';
    char *s8 = wide_to_utf8(sel), *h8 = wide_to_utf8(how), *p8 = wide_to_utf8(e->path);
    free(sel);
    for (size_t k = s8 ? strlen(s8) : 0; k && s8[k - 1] == '\n'; ) s8[--k] = 0;   /* a whole-line selection ends in a line break */
    const char *rel = p8;
    size_t fl = strlen(t->folder);
    if (p8 && !_strnicmp(p8, t->folder, fl) && (p8[fl] == '\\' || p8[fl] == '/')) rel = p8 + fl + 1;
    size_t cap = strlen(s8 ? s8 : "") + strlen(h8 ? h8 : "") + strlen(rel ? rel : "") + 300;
    char *m = malloc(cap);
    snprintf(m, cap, "In %s, lines %ld-%ld:\n```\n%s\n```\n%s\n\nChange the file directly, and keep the rest of it as it is.", rel ? rel : "", l1, l2, s8 ? s8 : "", h8 ? h8 : "");
    if (t->session.busy) { composer_set(m); ed_note(e, L"The request is in the message box: send it when the turn ends."); }
    else { send_text(t, m, NULL, NULL); ed_note(e, L"Sent to the agent. The file reloads here when it changes."); }
    free(m); free(s8); free(h8); free(p8);
}

static LRESULT CALLBACK ed_edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_KEYDOWN && (GetKeyState(VK_CONTROL) & 0x8000)) {
        Editor *e = ed_of(h);
        if (e && wp == 'S') { ed_save(e); return 0; }
        if (e && wp == 'R' && (GetKeyState(VK_SHIFT) & 0x8000)) { ed_revise(e); return 0; }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static LRESULT CALLBACK ed_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    Editor *e = ed_of(h);
    switch (msg) {
    case WM_SIZE: {
        if (!e) return 0;
        int W = LOWORD(lp), H = HIWORD(lp), x = S(12);
        static const int bw[4] = { 90, 90, 230, 150 };
        for (int k = 0; k < 4; k++) { MoveWindow(e->btn[k], x, S(10), S(bw[k]), S(32), TRUE); x += S(bw[k]) + S(8); }
        MoveWindow(e->note, x + S(8), S(16), W - x - S(20), S(24), TRUE);
        MoveWindow(e->edit, S(12), S(52), W - S(24), H - S(64), TRUE);
        return 0;
    }
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)wp, &rc, g_br_bg); return 1; }
    case WM_CTLCOLORSTATIC: SetTextColor((HDC)wp, C_DIM); SetBkColor((HDC)wp, C_BG); return (LRESULT)g_br_bg;
    case WM_DRAWITEM: { const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp; if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; } break; }
    case WM_TIMER:
        if (!e) return 0;
        if (wp == 1) {   /* the file on disk: an agent may have changed it */
            FILETIME ft;
            if (file_mtime(e->path, &ft) && CompareFileTime(&ft, &e->mtime)) {
                if (!e->dirty) { ed_load(e, TRUE); ed_note(e, L"Reloaded: the file changed on disk."); }
                else if (!e->disk_changed) { e->disk_changed = TRUE; ed_note(e, L"Changed on disk. Reload to see it, or Save to keep yours."); }
            }
        } else if (wp == 2) { KillTimer(h, 2); ed_highlight(e); }
        return 0;
    case WM_COMMAND:
        if (!e) return 0;
        if ((HWND)lp == e->edit && HIWORD(wp) == EN_CHANGE && !e->quiet) {
            if (!e->dirty) { e->dirty = TRUE; ed_title(e); }
            SetTimer(h, 2, 600, NULL);   /* colours again once typing pauses */
            return 0;
        }
        switch (LOWORD(wp)) {
        case EB_SAVE: ed_save(e); break;
        case EB_RELOAD:
            if (e->dirty && MessageBoxW(h, L"Reload from disk and lose your unsaved changes?", APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) != IDOK) break;
            ed_load(e, TRUE);
            break;
        case EB_REVISE: ed_revise(e); break;
        case EB_EXTERNAL: { Thread *t = thread_by_id(e->tid); open_path_external(t ? t : g_cur, e->path, 0); break; }
        }
        return 0;
    case WM_CLOSE:
        if (e && e->dirty) {
            int r = MessageBoxW(h, L"Save your changes before closing?", APP_TITLE, MB_ICONQUESTION | MB_YESNOCANCEL);
            if (r == IDCANCEL || (r == IDYES && !ed_save(e))) return 0;
        }
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        if (e) { if (e->doc) ITextDocument_Release(e->doc); memset(e, 0, sizeof *e); }
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void editor_open(Thread *t, const wchar_t *path, int line)   /* a window per file; an open one comes to the front */
{
    wchar_t full[MAX_PATH];
    if (!GetFullPathNameW(path, MAX_PATH, full, NULL)) return;
    Editor *e = NULL;
    for (int i = 0; i < MAX_EDITORS; i++) if (g_ed[i].win && !_wcsicmp(g_ed[i].path, full)) e = &g_ed[i];
    if (!e) {
        for (int i = 0; i < MAX_EDITORS && !e; i++) if (!g_ed[i].win) e = &g_ed[i];
        if (!e) { MessageBoxW(g_hwnd, L"Too many files open: close one first.", APP_TITLE, MB_ICONINFORMATION | MB_OK); return; }
        static BOOL reg;
        if (!reg) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = ed_proc;
            wc.hInstance = GetModuleHandleW(NULL);
            wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            wc.lpszClassName = L"C3Editor";
            RegisterClassExW(&wc);
            reg = TRUE;
        }
        LoadLibraryW(L"msftedit.dll");
        memset(e, 0, sizeof *e);
        wcscpy(e->path, full);
        e->tid = t ? t->id : 0;
        RECT pr;
        GetWindowRect(g_hwnd, &pr);
        e->win = CreateWindowExW(0, L"C3Editor", L"", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, pr.left + S(100), pr.top + S(50), S(1000), S(760),
                                 NULL, NULL, GetModuleHandleW(NULL), NULL);
        dark_titlebar(e->win);
        static const wchar_t *labels[4] = { L"Save", L"Reload", L"Ask the agent to revise\x2026", L"Open elsewhere" };
        for (int k = 0; k < 4; k++) {
            e->btn[k] = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, e->win,
                                        (HMENU)(INT_PTR)(EB_SAVE + k), GetModuleHandleW(NULL), NULL);
            SetWindowSubclass(e->btn[k], button_proc, 60 + k, 0);
        }
        e->note = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS, 0, 0, 10, 10, e->win, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(e->note, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        e->edit = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL |
                                  ES_AUTOHSCROLL | ES_NOHIDESEL | ES_WANTRETURN, 0, 0, 10, 10, e->win, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(e->edit, EM_EXLIMITTEXT, 0, ED_MAX_BYTES * 2);
        SendMessageW(e->edit, EM_SETBKGNDCOLOR, 0, RGB(24, 26, 30));
        SendMessageW(e->edit, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);
        CHARFORMAT2W cf = { 0 };
        cf.cbSize = sizeof cf;
        cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR;
        wcsncpy(cf.szFaceName, g_mono_face, LF_FACESIZE - 1);
        cf.yHeight = 200;   /* 10 pt */
        cf.crTextColor = RGB(204, 208, 214);
        SendMessageW(e->edit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
        SendMessageW(e->edit, EM_SETEVENTMASK, 0, ENM_CHANGE);
        SendMessageW(e->edit, EM_SETTARGETDEVICE, 0, 1);   /* no wrapping: code */
        IRichEditOle *ole = NULL;
        if (SendMessageW(e->edit, EM_GETOLEINTERFACE, 0, (LPARAM)&ole) && ole) {
            ole->lpVtbl->QueryInterface(ole, &k_iid_text_document, (void **)&e->doc);
            ole->lpVtbl->Release(ole);
        }
        SetWindowSubclass(e->edit, ed_edit_proc, 3, 0);
        RECT rc;
        GetClientRect(e->win, &rc);
        SendMessageW(e->win, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
        if (!ed_load(e, FALSE)) { /* the window stays, saying why */ }
        SetTimer(e->win, 1, 1500, NULL);
        ShowWindow(e->win, SW_SHOWNORMAL);
    }
    if (IsIconic(e->win)) ShowWindow(e->win, SW_RESTORE);
    SetForegroundWindow(e->win);
    SetFocus(e->edit);
    if (line > 0) {   /* the line, near the top */
        long cp = (long)SendMessageW(e->edit, EM_LINEINDEX, (WPARAM)(line - 1), 0);
        if (cp >= 0) {
            CHARRANGE cr = { cp, cp };
            SendMessageW(e->edit, EM_EXSETSEL, 0, (LPARAM)&cr);
            long first = (long)SendMessageW(e->edit, EM_GETFIRSTVISIBLELINE, 0, 0);
            SendMessageW(e->edit, EM_LINESCROLL, 0, (line - 1) - first - 5);
        }
    }
}

BOOL editor_owns(HWND h)   /* is this window part of an editor? (the main loop leaves its keys alone) */
{
    HWND root = h ? GetAncestor(h, GA_ROOT) : NULL;
    for (int i = 0; root && i < MAX_EDITORS; i++) if (g_ed[i].win == root) return TRUE;
    return FALSE;
}

int editor_count_open(void) { int n = 0; for (int i = 0; i < MAX_EDITORS; i++) n += g_ed[i].win != NULL; return n; }

/* ---- its command ---- */

static void cmd_edit_run(Thread *t)
{
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW of = { 0 };
    of.lStructSize = sizeof of;
    of.hwndOwner = g_hwnd;
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.lpstrInitialDir = t ? WT(t->folder) : NULL;
    of.lpstrTitle = L"Open a file in c3code's editor";
    of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&of)) editor_open(t, file, 0);
}
CMD(k_cmd_edit, 54, L"Open a file in the editor\x2026", L"edit with syntax colours; ask the agent to revise a selection", L"Ctrl+O", NULL, NULL, NULL, cmd_edit_run)

static BOOL mi_links_checked(const MenuCtx *c) { (void)c; return g_links_external; }
static void mi_links_run(const MenuCtx *c) { (void)c; g_links_external = !g_links_external; save_index(); }
MENU_ITEM(k_mi_links, MENU_SETTINGS, 47, L"Open file links in VS Code (Shift+click either way)", NULL, NULL, NULL, mi_links_checked, mi_links_run)
