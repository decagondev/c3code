#include "app/c3.h"

/* c3code: ui/draw.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- drawing helpers ---------- */

void fill_round(HDC dc, const RECT *r, COLORREF fill, COLORREF border, int radius)
{
    HBRUSH b = CreateSolidBrush(fill);
    HPEN p = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, r->left, r->top, r->right, r->bottom, radius, radius);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(p);
}

void fill_rect(HDC dc, const RECT *r, COLORREF c)
{
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, r, b);
    DeleteObject(b);
}

void draw_dot(HDC dc, int cx, int cy, int r, COLORREF c, BOOL hollow)
{
    HBRUSH b = hollow ? (HBRUSH)GetStockObject(NULL_BRUSH) : CreateSolidBrush(c);
    HPEN p = CreatePen(PS_SOLID, hollow ? S(1) + 1 : 1, c);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    Ellipse(dc, cx - r, cy - r, cx + r + 1, cy + r + 1);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    if (!hollow) DeleteObject(b);
    DeleteObject(p);
}

/* Small filled triangle: down (dir 0) or right (dir 1). Drawn, not a font glyph, so it never shows as tofu. */
void draw_chevron(HDC dc, int cx, int cy, int r, int dir, COLORREF c)
{
    POINT p[3];
    if (dir == 0) { p[0].x = cx - r; p[0].y = cy - r / 2; p[1].x = cx + r; p[1].y = cy - r / 2; p[2].x = cx; p[2].y = cy + r / 2 + 1; }
    else if (dir == 2) { p[0].x = cx - r; p[0].y = cy + r / 2; p[1].x = cx + r; p[1].y = cy + r / 2; p[2].x = cx; p[2].y = cy - r / 2 - 1; }
    else          { p[0].x = cx - r / 2; p[0].y = cy - r; p[1].x = cx - r / 2; p[1].y = cy + r; p[2].x = cx + r / 2 + 1; p[2].y = cy; }
    HBRUSH b = CreateSolidBrush(c);
    HPEN pen = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pen);
    Polygon(dc, p, 3);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(pen);
}

void draw_cross(HDC dc, int cx, int cy, int r, COLORREF c)
{
    HPEN pen = CreatePen(PS_SOLID, S(1) + (g_dpi >= 144), c);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, cx - r, cy - r, NULL); LineTo(dc, cx + r + 1, cy + r + 1);
    MoveToEx(dc, cx + r, cy - r, NULL); LineTo(dc, cx - r - 1, cy + r + 1);
    SelectObject(dc, op);
    DeleteObject(pen);
}

void draw_text(HDC dc, const wchar_t *s, RECT *r, HFONT f, COLORREF c, UINT flags)
{
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    DrawTextW(dc, s, -1, r, flags | DT_NOPREFIX | DT_SINGLELINE);
    SelectObject(dc, of);
}

/* Double-buffered paint: calls fn(hdc, client rect). */
void buffered_paint(HWND h, void (*fn)(HDC, RECT *))
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right > 0 ? rc.right : 1, rc.bottom > 0 ? rc.bottom : 1);
    HGDIOBJ ob = SelectObject(mem, bmp);
    fn(mem, &rc);
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(h, &ps);
}

void track_leave(HWND h)
{
    TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
    TrackMouseEvent(&t);
}
