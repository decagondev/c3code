#include "app/c3.h"

/* this file's own functions */
static BOOL wic_write_png(const wchar_t *path, int w, int h, int stride, BYTE *bits);
static BOOL save_bitmap_png(HBITMAP hbm, const wchar_t *path, int *ow, int *oh);

/* c3code: ui/attachments.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- image attachments ---------- */

static const GUID k_CLSID_WICImagingFactory = { 0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a } };
static const GUID k_IID_IWICImagingFactory = { 0xec5ec8a9, 0xc395, 0x4314, { 0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70 } };
static const GUID k_ContainerPng = { 0x1b7cfaf4, 0x713f, 0x473c, { 0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf } };
static const GUID k_Fmt24bppBGR = { 0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0c } };

/* Encode 24bpp top-down BGR pixels as a PNG file with the Windows Imaging Component. */
static BOOL wic_write_png(const wchar_t *path, int w, int h, int stride, BYTE *bits)
{
    IWICImagingFactory *f = NULL;
    IWICStream *st = NULL;
    IWICBitmapEncoder *enc = NULL;
    IWICBitmapFrameEncode *fr = NULL;
    IPropertyBag2 *props = NULL;
    BOOL ok = FALSE;
    if (FAILED(CoCreateInstance(&k_CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &k_IID_IWICImagingFactory, (void **)&f)))
        return FALSE;
    WICPixelFormatGUID fmt = k_Fmt24bppBGR;
    if (SUCCEEDED(f->lpVtbl->CreateStream(f, &st)) &&
        SUCCEEDED(st->lpVtbl->InitializeFromFilename(st, path, GENERIC_WRITE)) &&
        SUCCEEDED(f->lpVtbl->CreateEncoder(f, &k_ContainerPng, NULL, &enc)) &&
        SUCCEEDED(enc->lpVtbl->Initialize(enc, (IStream *)st, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(enc->lpVtbl->CreateNewFrame(enc, &fr, &props)) &&
        SUCCEEDED(fr->lpVtbl->Initialize(fr, props)) &&
        SUCCEEDED(fr->lpVtbl->SetSize(fr, w, h)) &&
        SUCCEEDED(fr->lpVtbl->SetPixelFormat(fr, &fmt)) &&
        SUCCEEDED(fr->lpVtbl->WritePixels(fr, h, stride, stride * h, bits)) &&
        SUCCEEDED(fr->lpVtbl->Commit(fr)) &&
        SUCCEEDED(enc->lpVtbl->Commit(enc)))
        ok = TRUE;
    if (props) props->lpVtbl->Release(props);
    if (fr) fr->lpVtbl->Release(fr);
    if (enc) enc->lpVtbl->Release(enc);
    if (st) st->lpVtbl->Release(st);
    f->lpVtbl->Release(f);
    if (!ok) DeleteFileW(path);
    return ok;
}

/* Save a bitmap as PNG, scaled so the long side is at most 2000 px (agents downscale anyway). */
static BOOL save_bitmap_png(HBITMAP hbm, const wchar_t *path, int *ow, int *oh)
{
    BITMAP bm;
    if (!GetObjectW(hbm, sizeof bm, &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) return FALSE;
    int w = bm.bmWidth, h = bm.bmHeight, tw = w, th = h;
    if (w > 2000 || h > 2000) {
        if (w >= h) { tw = 2000; th = MulDiv(h, 2000, w); }
        else { th = 2000; tw = MulDiv(w, 2000, h); }
        if (tw < 1) tw = 1;
        if (th < 1) th = 1;
    }
    HDC sdc = GetDC(NULL), src = CreateCompatibleDC(sdc), dst = CreateCompatibleDC(sdc);
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = tw;
    bi.bmiHeader.biHeight = -th;   /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    BOOL ok = FALSE;
    if (dib && bits) {
        HGDIOBJ os = SelectObject(src, hbm), od = SelectObject(dst, dib);
        SetStretchBltMode(dst, HALFTONE);
        SetBrushOrgEx(dst, 0, 0, NULL);
        StretchBlt(dst, 0, 0, tw, th, src, 0, 0, w, h, SRCCOPY);
        GdiFlush();
        ok = wic_write_png(path, tw, th, (tw * 3 + 3) & ~3, bits);
        SelectObject(src, os);
        SelectObject(dst, od);
    }
    if (dib) DeleteObject(dib);
    DeleteDC(src);
    DeleteDC(dst);
    ReleaseDC(NULL, sdc);
    *ow = tw;
    *oh = th;
    return ok;
}

BOOL is_image_path(const wchar_t *p)
{
    const wchar_t *dot = wcsrchr(p, L'.');
    if (!dot) return FALSE;
    return !_wcsicmp(dot, L".png") || !_wcsicmp(dot, L".jpg") || !_wcsicmp(dot, L".jpeg") ||
           !_wcsicmp(dot, L".gif") || !_wcsicmp(dot, L".webp");
}

void update_attach_ui(void) { layout(); InvalidateRect(g_hwnd, NULL, FALSE); InvalidateRect(g_input, NULL, TRUE); }

void attach_add(Thread *t, const wchar_t *path, int w, int h)
{
    if (!t) return;
    if (t->nattach >= 6) {
        wcscpy(g_flash, L"Up to 6 images per message");
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
        return;
    }
    char *u = wide_to_utf8(path);
    if (!u) return;
    t->attach[t->nattach] = u;
    t->att_w[t->nattach] = w;
    t->att_h[t->nattach] = h;
    t->nattach++;
    update_attach_ui();
}

void attach_remove(Thread *t, int i)
{
    if (!t || i < 0 || i >= t->nattach) return;
    free(t->attach[i]);
    memmove(&t->attach[i], &t->attach[i + 1], (t->nattach - i - 1) * sizeof(char *));
    memmove(&t->att_w[i], &t->att_w[i + 1], (t->nattach - i - 1) * sizeof(int));
    memmove(&t->att_h[i], &t->att_h[i + 1], (t->nattach - i - 1) * sizeof(int));
    t->nattach--;
    update_attach_ui();
}

/* Paste a clipboard bitmap as a PNG attachment. Returns TRUE if there was one. */
BOOL paste_image(Thread *t)
{
    if (!t || IsClipboardFormatAvailable(CF_UNICODETEXT)) return FALSE;   /* text wins: normal paste */
    if (!IsClipboardFormatAvailable(CF_BITMAP) && !IsClipboardFormatAvailable(CF_DIB)) return FALSE;
    if (!OpenClipboard(g_hwnd)) return FALSE;
    HBITMAP hbm = (HBITMAP)GetClipboardData(CF_BITMAP);
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    _snwprintf(dir, MAX_PATH - 1, L"%ls\\attachments", g_data_dir);
    dir[MAX_PATH - 1] = 0;
    CreateDirectoryW(dir, NULL);
    SYSTEMTIME tm;
    GetLocalTime(&tm);
    _snwprintf(path, MAX_PATH - 1, L"%ls\\paste-%04d%02d%02d-%02d%02d%02d-%03d.png", dir, tm.wYear, tm.wMonth, tm.wDay,
               tm.wHour, tm.wMinute, tm.wSecond, tm.wMilliseconds);
    path[MAX_PATH - 1] = 0;
    int w = 0, h = 0;
    BOOL ok = hbm && save_bitmap_png(hbm, path, &w, &h);
    CloseClipboard();
    if (ok) attach_add(t, path, w, h);
    else {
        wcscpy(g_flash, L"Couldn't read the image on the clipboard");
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    }
    return TRUE;
}

/* "path\npath" from the current attachments (NULL if none); clears them. */
char *take_attachments(Thread *t)
{
    if (!t->nattach) return NULL;
    char *b = NULL;
    size_t l = 0, c = 0;
    for (int i = 0; i < t->nattach; i++) {
        if (l) buf_add(&b, &l, &c, "\n", 1);
        buf_add(&b, &l, &c, t->attach[i], strlen(t->attach[i]));
        free(t->attach[i]);
    }
    t->nattach = 0;
    update_attach_ui();
    return b;
}
