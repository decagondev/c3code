#include "app/c3.h"

/* this file's own functions */
static void out_to_end(void);
static HFONT style_font(const Style *s);
int resolve_path(const Thread *t, const wchar_t *s, wchar_t *out);

/* c3code: ui/transcript.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- transcript (RichEdit) ---------- */
/* ---------- transcript (RichEdit) ---------- */

Style ST_BODY = { 0, CLR_NONE,  105, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE };
Style ST_USER_HDR = { 0, CLR_NONE, 95, TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE };
Style ST_AI_HDR = { 0, CLR_NONE, 95, TRUE, FALSE, FALSE, FALSE, FALSE, FALSE };
Style ST_TOOL_DOT = { 0, CLR_NONE, 95, FALSE, FALSE, TRUE,  FALSE, FALSE, FALSE };
Style ST_TOOL = { 0, CLR_NONE, 95, TRUE,  FALSE, TRUE,  FALSE, FALSE, FALSE };
Style ST_TOOL_ARG = { 0, CLR_NONE, 95, FALSE, FALSE, TRUE,  FALSE, FALSE, FALSE };
Style ST_RESULT = { 0, CLR_NONE, 90, FALSE, FALSE, TRUE,  FALSE, FALSE, FALSE };
Style ST_ERR = { 0, CLR_NONE, 90, FALSE, FALSE, TRUE,  FALSE, FALSE, FALSE };
Style ST_INFO = { 0, CLR_NONE,   90, FALSE, TRUE,  FALSE, FALSE, FALSE, FALSE };
Style ST_FOOTER = { 0, CLR_NONE, 85, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE };
Style ST_CODE = { 0, 0,  95, FALSE, FALSE, TRUE, FALSE, FALSE, FALSE };
Style ST_CODEBLK = { 0, 0,  95, FALSE, FALSE, TRUE, FALSE, FALSE, FALSE };
Style ST_DIM_MONO = { 0, CLR_NONE,   95, FALSE, FALSE, TRUE, FALSE, FALSE, FALSE };
Style ST_TITLE = { 0, CLR_NONE, 160, TRUE, FALSE, FALSE, FALSE, FALSE, FALSE };

void styles_refresh(void)   /* their colours, from the palette (dark, or high contrast: ui/contrast.c) */
{
    ST_BODY.fg = C_TEXT;
    ST_USER_HDR.fg = C_USER;
    ST_AI_HDR.fg = C_ACCENT;
    ST_TOOL_DOT.fg = C_TOOL;
    ST_TOOL.fg = C_TEXT;
    ST_TOOL_ARG.fg = C_DIM;
    ST_RESULT.fg = C_DIM;
    ST_ERR.fg = C_ERROR;
    ST_INFO.fg = C_DIM;
    ST_FOOTER.fg = C_DIM;
    ST_CODE.fg = C_CODE_FG;
    ST_CODE.bg = C_CODE_BG;
    ST_CODEBLK.fg = C_TEXT;
    ST_CODEBLK.bg = C_CODE_BG;
    ST_DIM_MONO.fg = C_DIM;
    ST_TITLE.fg = C_ACCENT;
}

static int g_out_depth;
BOOL g_out_at_bottom, g_out_visible;
static POINT g_out_scroll;   /* where you were reading, restored if you weren't at the bottom */
BOOL g_force_bottom;  /* the next update follows the end (output you just asked for) */
CHARRANGE g_out_sel;

void out_begin(void)
{
    if (g_out_depth++) return;
    SCROLLINFO si = { sizeof si, SIF_ALL, 0, 0, 0, 0, 0 };
    if (!GetScrollInfo(g_output, SB_VERT, &si) || si.nMax == 0)
        g_out_at_bottom = TRUE;
    else
        g_out_at_bottom = si.nPos + (int)si.nPage >= si.nMax - S(40);
    if (g_force_bottom) { g_out_at_bottom = TRUE; g_force_bottom = FALSE; }
    SendMessageW(g_output, EM_EXGETSEL, 0, (LPARAM)&g_out_sel);
    SendMessageW(g_output, EM_GETSCROLLPOS, 0, (LPARAM)&g_out_scroll);
    /* WM_SETREDRAW(TRUE) sets WS_VISIBLE as a side effect, so never send it to a
     * hidden (background) transcript or it pops up over the current thread. */
    g_out_visible = IsWindowVisible(g_output);
    if (g_out_visible) SendMessageW(g_output, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_output, EM_SETREADONLY, FALSE, 0);
}

BOOL g_rendering_all;
void out_end(void)
{
    if (--g_out_depth) return;
    if (!g_out_at_bottom && g_out_visible && !g_rendering_all && g_cur && g_output == g_cur->view.edit && !g_cur->view.new_below) {
        g_cur->view.new_below = TRUE;   /* output arrived below where you're reading */
        PostMessageW(g_hwnd, WM_APP + 6, 0, 0);
    }
    SendMessageW(g_output, EM_SETREADONLY, TRUE, 0);
    SendMessageW(g_output, EM_EXSETSEL, 0, (LPARAM)&g_out_sel);
    /* restoring the selection scrolls it into view: put the view back where you were reading */
    if (!g_out_at_bottom) SendMessageW(g_output, EM_SETSCROLLPOS, 0, (LPARAM)&g_out_scroll);
    /* Scroll while drawing is still off, then repaint once without erasing first: scrolling after
     * re-enabling drawing showed the old position for a frame, and erasing flashed the background. */
    if (g_out_at_bottom) SendMessageW(g_output, WM_VSCROLL, SB_BOTTOM, 0);
    if (g_out_visible) {
        SendMessageW(g_output, WM_SETREDRAW, TRUE, 0);
        RedrawWindow(g_output, NULL, NULL, RDW_INVALIDATE | RDW_NOERASE | RDW_FRAME | RDW_UPDATENOW);
    }
}

static void out_to_end(void)
{
    CHARRANGE end = { -1, -1 };
    SendMessageW(g_output, EM_EXSETSEL, 0, (LPARAM)&end);
}

/* Paragraph format for the paragraph about to be written. Values in twips. */
void out_para_ex(int indent, int offset, int before, int after, int ntabs, const int *tabs)
{
    PARAFORMAT2 pf;
    ZeroMemory(&pf, sizeof pf);
    pf.cbSize = sizeof pf;
    pf.dwMask = PFM_STARTINDENT | PFM_OFFSET | PFM_SPACEBEFORE | PFM_SPACEAFTER | PFM_TABSTOPS;
    pf.dxStartIndent = indent;
    pf.dxOffset = offset;
    pf.dySpaceBefore = before;
    pf.dySpaceAfter = after;
    if (ntabs > MAX_TAB_STOPS) ntabs = MAX_TAB_STOPS;
    pf.cTabCount = (SHORT)(ntabs > 0 ? ntabs : 0);
    for (int i = 0; i < pf.cTabCount; i++) pf.rgxTabs[i] = tabs[i];
    out_to_end();
    SendMessageW(g_output, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
}

void out_para(int indent, int before, int after) { out_para_ex(indent, 0, before, after, 0, NULL); }

static HFONT style_font(const Style *s)
{
    return CreateFontW(-MulDiv(s->size, g_dpi, 720), 0, 0, 0, s->bold ? FW_BOLD : FW_NORMAL, s->italic,
                       0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, s->mono ? g_mono_face : g_ui_face);
}

/* Width of UTF-8 text in twips when rendered in style s. */
int measure_twips(const char *utf8, size_t len, const Style *s)
{
    wchar_t *w = utf8_to_wide_n(utf8, (int)len);
    if (!w) return 0;
    HDC dc = GetDC(g_output);
    HFONT f = style_font(s);
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, w, (int)wcslen(w), &sz);
    SelectObject(dc, old);
    DeleteObject(f);
    ReleaseDC(g_output, dc);
    free(w);
    return MulDiv(sz.cx, 1440, g_dpi);
}

/* Width of text as RichEdit itself lays it out, in twips: insert a probe line, read the
 * character positions back, delete it. GDI measurement can disagree with RichEdit's own
 * font-size rounding by a pixel per character, which adds up across a code block.
 * Returns -1 if the probe wrapped or couldn't be placed (callers fall back to GDI). */
int out_probe_twips(const char *utf8, size_t len, const Style *s)
{
    GETTEXTLENGTHEX gl = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG start = (LONG)SendMessageW(g_output, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    out_para(0, 0, 0);
    out_n(utf8, len, s);
    LONG end = (LONG)SendMessageW(g_output, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    POINTL a = { 0, 0 }, b = { 0, 0 };
    SendMessageW(g_output, EM_POSFROMCHAR, (WPARAM)&a, start);
    SendMessageW(g_output, EM_POSFROMCHAR, (WPARAM)&b, end - 1);
    CHARRANGE cr = { start, end };
    SendMessageW(g_output, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(g_output, EM_REPLACESEL, FALSE, (LPARAM)L"");
    if (end - start < 2 || a.y != b.y || b.x <= a.x) return -1;
    int screen = MulDiv(b.x - a.x, 1440, g_dpi) * (int)len / (int)(end - start - 1);   /* per len chars */
    return MulDiv(screen, 100, g_zoom);   /* back to document units */
}

/* Resolve s (maybe with :line[:col]) against the thread's folder. Returns line (0 if none), fills out. */
int resolve_path(const Thread *t, const wchar_t *s, wchar_t *out)
{
    wchar_t buf[MAX_PATH];
    wcsncpy(buf, s, MAX_PATH - 1);
    buf[MAX_PATH - 1] = 0;
    int line = 0;
    for (int pass = 0; pass < 2; pass++) {   /* strip :col then :line */
        wchar_t *c = wcsrchr(buf, L':');
        if (c && c != buf + 1 && c[1] >= L'0' && c[1] <= L'9') {
            BOOL digits = TRUE;
            for (wchar_t *q = c + 1; *q; q++) if (*q < L'0' || *q > L'9') digits = FALSE;
            if (digits) { line = _wtoi(c + 1); *c = 0; }
        }
    }
    for (wchar_t *q = buf; *q; q++) if (*q == L'/') *q = L'\\';
    BOOL absolute = (buf[0] && buf[1] == L':') || (buf[0] == L'\\' && buf[1] == L'\\');
    if (absolute || !t) wcscpy(out, buf);
    else _snwprintf(out, MAX_PATH - 1, L"%ls\\%ls", WT(t->folder), buf[0] == L'.' && buf[1] == L'\\' ? buf + 2 : buf);
    out[MAX_PATH - 1] = 0;
    return line;
}

int path_linkable(const char *s, size_t n)
{
    if (!g_span_thread || n < 3 || n > 240) return 0;
    BOOL sep = FALSE, dot = FALSE;
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\n' || s[i] == '"' || s[i] == '<' || s[i] == '>' || s[i] == '|' || s[i] == '*' || s[i] == '?') return 0;
        if (s[i] == '/' || s[i] == '\\') sep = TRUE;
        if (s[i] == '.') dot = TRUE;
    }
    if (!sep && !dot) return 0;   /* plain words are never paths */
    char tmp[256];
    memcpy(tmp, s, n);
    tmp[n] = 0;
    wchar_t w[MAX_PATH], full[MAX_PATH];
    utf8_to_wbuf(tmp, w, MAX_PATH);
    resolve_path(g_span_thread, w, full);
    return GetFileAttributesW(full) != INVALID_FILE_ATTRIBUTES;
}

/* Open a file (at a line, in VS Code if available) or a folder. */
BOOL g_links_external;   /* a setting: file links open in VS Code / the default app instead of c3code's editor */
static void links_save(cJSON *st) { cJSON_AddBoolToObject(st, "links_external", g_links_external); }
static void links_load(const cJSON *st) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(st, "links_external"); if (cJSON_IsBool(v)) g_links_external = cJSON_IsTrue(v); }
SETTINGS_HOOK(k_sh_links, links_save, links_load)

void open_path(const Thread *t, const wchar_t *text)
{
    wchar_t full[MAX_PATH];
    int line = resolve_path(t, text, full);
    DWORD attr = GetFileAttributesW(full);
    if (attr == INVALID_FILE_ATTRIBUTES) return;
    if (attr & FILE_ATTRIBUTE_DIRECTORY) { ShellExecuteW(g_hwnd, L"open", full, NULL, NULL, SW_SHOWNORMAL); return; }
    const wchar_t *ext = wcsrchr(full, L'.');
    BOOL image = ext && (!_wcsicmp(ext, L".png") || !_wcsicmp(ext, L".jpg") || !_wcsicmp(ext, L".jpeg") || !_wcsicmp(ext, L".gif") || !_wcsicmp(ext, L".bmp") || !_wcsicmp(ext, L".webp"));
    if (image) { ShellExecuteW(g_hwnd, L"open", full, NULL, NULL, SW_SHOWNORMAL); return; }   /* a picture: the image viewer */
    if (!g_links_external && !(GetKeyState(VK_SHIFT) & 0x8000)) { editor_open((Thread *)t, full, line); return; }   /* Shift: elsewhere */
    open_path_external(t, full, line);
}

void open_path_external(const Thread *t, const wchar_t *full, int line)   /* VS Code at the line, else the file's app */
{
    (void)t;
    wchar_t code[MAX_PATH], args[MAX_PATH + 40];
    if (SearchPathW(NULL, L"code", L".cmd", MAX_PATH, code, NULL)) {   /* VS Code: jump to the line */
        if (line > 0) _snwprintf(args, MAX_PATH + 39, L"-g \"%ls:%d\"", full, line);
        else _snwprintf(args, MAX_PATH + 39, L"\"%ls\"", full);
        args[MAX_PATH + 39] = 0;
        ShellExecuteW(g_hwnd, L"open", code, args, NULL, SW_HIDE);
        return;
    }
    if ((INT_PTR)ShellExecuteW(g_hwnd, L"open", full, NULL, NULL, SW_SHOWNORMAL) <= 32) {   /* no association */
        _snwprintf(args, MAX_PATH + 39, L"\"%ls\"", full);
        args[MAX_PATH + 39] = 0;
        ShellExecuteW(g_hwnd, L"open", L"notepad.exe", args, NULL, SW_SHOWNORMAL);
    }
}

/* Text that runs an action when clicked (code like "c3:changes"), drawn as a link. */
void out_link_action(const char *text, const char *action, const Style *st)
{
    long start = out_pos();
    Style s2 = *st;
    s2.link = FALSE;   /* out_n would record the text itself as a path link */
    s2.underline = TRUE;
    out(text, &s2);
    if (g_span_thread) span_add(g_span_thread, start, out_pos(), g_span_thread->nevents - 1, SPAN_LINK, action, strlen(action));
}

long out_pos(void)
{
    GETTEXTLENGTHEX gl = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    return (long)SendMessageW(g_output, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
}

/* Usable text width of the transcript in twips (client width minus margins). */
int out_width_twips(void)
{
    RECT rc;
    GetClientRect(g_output, &rc);
    int px = rc.right - S(4) - S(24);
    return px > 0 ? MulDiv(MulDiv(px, 1440, g_dpi), 100, g_zoom) : 0;   /* in document units */
}

/* Insert len bytes of UTF-8 in the given style. \n becomes a RichEdit paragraph break. */
void out_n(const char *utf8, size_t len, const Style *s)
{
    if (!len) return;
    wchar_t *w = utf8_to_wide_n(utf8, (int)len);
    if (!w) return;
    size_t wl = wcslen(w), k = 0, para = 0;
    wchar_t *o = malloc((wl + wl / 3000 + 2) * sizeof *o);   /* room for the extra paragraph breaks */
    if (!o) { free(w); return; }
    for (size_t i = 0; w[i]; i++) {
        if (w[i] == L'\r' && w[i + 1] == L'\n') continue;   /* \v (soft break) passes through */
        wchar_t c = w[i] == L'\n' ? L'\r' : w[i];
        /* One enormous paragraph (a big paste, a long log line) makes the text control's layout crawl, freezing the window:
           past 3000 characters, a new paragraph at the next space (or at 3200, whatever is there). The log keeps it whole. */
        if (para >= 3000 && c == L' ') c = L'\r';
        else if (para >= 3200 && c != L'\r' && !(c >= 0xDC00 && c <= 0xDFFF)) { o[k++] = L'\r'; para = 0; }   /* never between the halves of a character */
        o[k++] = c;
        para = c == L'\r' ? 0 : para + 1;
    }
    o[k] = 0;
    free(w);
    w = o;

    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof cf);
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_COLOR | CFM_BACKCOLOR | CFM_BOLD | CFM_ITALIC | CFM_FACE | CFM_SIZE | CFM_CHARSET |
                CFM_UNDERLINE | CFM_STRIKEOUT | CFM_LINK;   /* CFE_LINK off: clears auto-detected state */
    cf.crTextColor = s->fg;
    if (s->bg == CLR_NONE) cf.dwEffects |= CFE_AUTOBACKCOLOR; else cf.crBackColor = s->bg;
    if (s->bold) cf.dwEffects |= CFE_BOLD;
    if (s->italic) cf.dwEffects |= CFE_ITALIC;
    if (s->underline) cf.dwEffects |= CFE_UNDERLINE;
    if (s->strike) cf.dwEffects |= CFE_STRIKEOUT;
    if (s->link) cf.dwEffects |= CFE_UNDERLINE;   /* path links: c3code handles the click itself */
    cf.yHeight = TW(s->size);
    cf.bCharSet = DEFAULT_CHARSET;
    wcsncpy(cf.szFaceName, s->mono ? g_mono_face : g_ui_face, LF_FACESIZE - 1);

    out_to_end();
    long link_start = s->link ? out_pos() : 0;
    SendMessageW(g_output, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    SendMessageW(g_output, EM_REPLACESEL, FALSE, (LPARAM)w);
    free(w);
    if (s->link && g_span_thread) span_add(g_span_thread, link_start, out_pos(), g_span_thread->nevents - 1, SPAN_LINK, utf8, len);
}
void out(const char *utf8, const Style *s) { out_n(utf8, strlen(utf8), s); }
