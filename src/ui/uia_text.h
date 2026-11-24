/* c3code: ui/uia_text.h. Screen readers, the terminal (roadmap 34): a window c3code draws as text (the terminal's grid)
 * read as a document through UI Automation's text pattern, which Active Accessibility can't describe. One provider in
 * plain C (IRawElementProviderSimple, ITextProvider, ITextRangeProvider), answered on WM_GETOBJECT's UiaRootObjectId;
 * Narrator, NVDA and JAWS read it line by line, by word and by character, from the caret. uiautomationcore.dll is
 * loaded when first asked for, so nothing changes where it isn't there. */
#ifndef C3_UIA_TEXT_H
#define C3_UIA_TEXT_H
#include <windows.h>

typedef struct {
    const wchar_t *(*name)(HWND h);                              /* the window's name ("Terminal: ...") */
    int (*lines)(HWND h);                                        /* the document's lines, now (history, then the screen) */
    int (*line)(HWND h, int i, wchar_t *out, int cap);           /* line i's text (no line break), trailing blanks trimmed; its length */
    void (*caret)(HWND h, int *line, int *col);                  /* where the caret is (-1, -1: nowhere) */
    BOOL (*line_rect)(HWND h, int i, int col0, int col1, RECT *client);   /* columns col0..col1 of line i, if on screen */
    int (*first_visible)(HWND h);                                /* the first line on screen */
} UiaTextSource;

LRESULT uia_text_window(HWND h, WPARAM wp, LPARAM lp, const UiaTextSource *src);   /* on WM_GETOBJECT: the provider, or 0 (not ours: pass it on) */
void uia_text_changed(HWND h);      /* the text changed (output arrived): said to whoever listens */
void uia_text_caret_moved(HWND h);  /* the caret moved */
void uia_text_destroyed(HWND h);    /* on WM_DESTROY: let go of it */
/* the provider itself, in this process (an IRawElementProviderSimple *, AddRef'd; the tests read it as a client would) */
struct IRawElementProviderSimple *uia_text_provider(HWND h, const UiaTextSource *src);

#endif
