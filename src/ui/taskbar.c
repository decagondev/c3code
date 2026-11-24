#include "app/c3.h"

/* this file's own functions */
static HICON make_badge(int n);

/* c3code: ui/taskbar.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- taskbar: progress while working, yellow when waiting, unread badge ---------- */

static const GUID k_CLSID_TaskbarList = { 0x56fdf344, 0xfd6d, 0x11d0, { 0x95, 0x8a, 0x00, 0x60, 0x97, 0xc9, 0xa0, 0x90 } };
static const GUID k_IID_ITaskbarList3 = { 0xea1afb91, 0x9e28, 0x4b86, { 0x90, 0xe9, 0x9e, 0x9f, 0x8a, 0x5e, 0xef, 0xaf } };
ITaskbarList3 *g_taskbar;
UINT g_msg_taskbar_created, g_msg_tray_created;
static int g_tb_state = -1, g_tb_unread = -1;
static HICON g_tb_badge;

static HICON make_badge(int n)   /* a small accent circle with the count, as an overlay icon */
{
    int sz = GetSystemMetrics(SM_CXSMICON);
    HDC sdc = GetDC(NULL), dc = CreateCompatibleDC(sdc);
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = sz;
    bi.bmiHeader.biHeight = -sz;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    DWORD *px = NULL;
    HBITMAP color = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0);
    HGDIOBJ old = SelectObject(dc, color);
    RECT rc = { 0, 0, sz, sz };
    HBRUSH clear = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(dc, &rc, clear);
    DeleteObject(clear);
    HBRUSH br = CreateSolidBrush(C_ACCENT);
    HPEN pen = CreatePen(PS_SOLID, 1, C_ACCENT);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pen);
    Ellipse(dc, 0, 0, sz, sz);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);
    wchar_t num[8];
    _snwprintf(num, 7, n > 9 ? L"9+" : L"%d", n);
    num[7] = 0;
    HFONT f = CreateFontW(-(sz * 3 / 4), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawTextW(dc, num, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, of);
    DeleteObject(f);
    GdiFlush();
    for (int i = 0; i < sz * sz; i++) if (px[i] & 0x00FFFFFF) px[i] |= 0xFF000000;   /* opaque where drawn */
    SelectObject(dc, old);
    HBITMAP mask = CreateBitmap(sz, sz, 1, 1, NULL);
    ICONINFO ii = { TRUE, 0, 0, mask, color };
    HICON ic = CreateIconIndirect(&ii);
    DeleteObject(mask);
    DeleteObject(color);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    return ic;
}

void taskbar_update(void)
{
    if (!g_taskbar || !g_hwnd) return;
    BOOL busy = FALSE, waiting = FALSE;
    int unread = 0;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (t->session.approval_id) waiting = TRUE;
        else if (t->session.busy) busy = TRUE;
        if (t->unread) unread++;
    }
    int state = waiting ? 2 : busy ? 1 : 0;
    if (state != g_tb_state) {
        g_tb_state = state;
        if (state == 2) {   /* a full yellow bar: something needs you */
            g_taskbar->lpVtbl->SetProgressState(g_taskbar, g_hwnd, TBPF_PAUSED);
            g_taskbar->lpVtbl->SetProgressValue(g_taskbar, g_hwnd, 100, 100);
        } else {
            g_taskbar->lpVtbl->SetProgressState(g_taskbar, g_hwnd, state ? TBPF_INDETERMINATE : TBPF_NOPROGRESS);
        }
    }
    if (unread != g_tb_unread) {
        g_tb_unread = unread;
        if (g_tb_badge) { DestroyIcon(g_tb_badge); g_tb_badge = NULL; }
        if (unread) {
            g_tb_badge = make_badge(unread);
            wchar_t desc[48];
            _snwprintf(desc, 47, L"%d finished thread%ls", unread, unread == 1 ? L"" : L"s");
            desc[47] = 0;
            g_taskbar->lpVtbl->SetOverlayIcon(g_taskbar, g_hwnd, g_tb_badge, desc);
        } else g_taskbar->lpVtbl->SetOverlayIcon(g_taskbar, g_hwnd, NULL, NULL);
    }
}

void taskbar_init(void)   /* once the taskbar button exists */
{
    if (g_taskbar) return;
    if (SUCCEEDED(CoCreateInstance(&k_CLSID_TaskbarList, NULL, CLSCTX_INPROC_SERVER, &k_IID_ITaskbarList3, (void **)&g_taskbar))) {
        if (FAILED(g_taskbar->lpVtbl->HrInit(g_taskbar))) { g_taskbar->lpVtbl->Release(g_taskbar); g_taskbar = NULL; return; }
        g_tb_state = g_tb_unread = -1;
        taskbar_update();
    }
}
