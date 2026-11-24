/* c3code: ui/uia_vt.h. The terminal's screen (text/vt) as a text source for screen readers (ui/uia_text.h; roadmap 34). */
#ifndef C3_UIA_VT_H
#define C3_UIA_VT_H
#include "ui/uia_text.h"
#include "text/vt.h"

/* the source: vt gives the screen a window shows (or NULL), cell_w and cell_h its character cell, in pixels (kept) */
const UiaTextSource *uia_vt_source(Vt *(*vt)(HWND h), int *cell_w, int *cell_h);

#endif
