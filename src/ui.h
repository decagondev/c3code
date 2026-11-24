/* Shared declarations for the transcript renderer (main.c, markdown.c, highlight.c). */
#ifndef C3CODE_UI_H
#define C3CODE_UI_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <stddef.h>

/* ---------- palette ---------- */
/* The colours: a palette that can change while c3code runs (dark, or Windows' high contrast: ui/contrast.c). */
typedef struct { COLORREF bg, panel, border, hover, text, dim, accent, accent_hot, accent_down, user, tool, error, code_bg, code_fg, heading, sep, green, rule, chrome, row_hot, stashed, archived, attention; int high_contrast; } Palette;
extern Palette g_colors;
#define C_BG           (g_colors.bg)
#define C_PANEL        (g_colors.panel)
#define C_BORDER       (g_colors.border)
#define C_HOVER        (g_colors.hover)
#define C_TEXT         (g_colors.text)
#define C_DIM          (g_colors.dim)
#define C_ACCENT       (g_colors.accent)
#define C_ACCENT_HOT   (g_colors.accent_hot)
#define C_ACCENT_DOWN  (g_colors.accent_down)
#define C_USER         (g_colors.user)
#define C_TOOL         (g_colors.tool)
#define C_ERROR        (g_colors.error)
#define C_CODE_BG      (g_colors.code_bg)
#define C_CODE_FG      (g_colors.code_fg)
#define C_HEADING      (g_colors.heading)
#define C_SEP          (g_colors.sep)
#define C_GREEN        (g_colors.green)
#define C_RULE         (g_colors.rule)

typedef struct {
    COLORREF fg, bg;    /* bg == CLR_NONE: transparent */
    int size;           /* tenths of a point */
    BOOL bold, italic, mono, underline, strike, link;
} Style;

#define TW(pt10) ((pt10) * 2)   /* tenths of a point -> twips */

extern HWND g_output;
extern int  g_dpi;
extern wchar_t g_mono_face[LF_FACESIZE];

extern Style ST_BODY, ST_CODE, ST_CODEBLK, ST_INFO, ST_DIM_MONO;   /* their colours come from the palette (ui/contrast.c) */

int  S(int px);
void out_begin(void);
void out_end(void);
void out_para(int indent, int before, int after);
void out_para_ex(int indent, int offset, int before, int after, int ntabs, const int *tabs);
void out_n(const char *utf8, size_t len, const Style *s);
void out(const char *utf8, const Style *s);
int  out_width_twips(void);                       /* usable transcript width */
int  measure_twips(const char *utf8, size_t len, const Style *s);
int  out_probe_twips(const char *utf8, size_t len, const Style *s);   /* -1 if unavailable */
long out_pos(void);                                              /* current end of the transcript */
void out_mark_code(const char *code, size_t len, long start, long end);   /* code block span, for "Copy code" */
int  path_linkable(const char *s, size_t n);                     /* names an existing file in the project? */

/* markdown.c */
void render_markdown(const char *text, int base_indent);
int  render_markdown_chunk(const char *text, int base_indent, int pending_in);

/* highlight.c: renders a padded, syntax-highlighted code block */
void render_code_block(const char *lang, size_t lang_len, const char *code, size_t len, int indent);

#endif
