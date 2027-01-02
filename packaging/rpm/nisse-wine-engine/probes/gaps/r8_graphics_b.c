/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Graphics from a DC whose 32bpp DIB is no longer selected: clip, DC state,
 * a DIB in a second DC, and a 32bpp CMYK bitmap. */
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <gdiplus.h>

/* 5x5 32bpp DIB section with all bits zero. */
static HBITMAP make_dib(HDC hdc, DWORD **bits)
{
    BITMAPINFO bmi;
    HBITMAP hbm;

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 5;
    bmi.bmiHeader.biHeight = -5;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    hbm = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void **)bits, NULL, 0);
    if (hbm)
        memset(*bits, 0, 5 * 5 * 4);
    return hbm;
}

/* A clip set on the graphics applies to the DIB that is no longer selected. */
static void clip_case(void)
{
    HDC hdc = CreateCompatibleDC(0);
    DWORD *bits_a = NULL, *bits_b = NULL;
    HBITMAP a = make_dib(hdc, &bits_a);
    HBITMAP b = make_dib(hdc, &bits_b);
    GpGraphics *graphics = NULL;
    GpSolidFill *brush = NULL;
    GpStatus st;
    RECT r;
    int ret;

    SelectObject(hdc, a);
    GdipCreateFromHDC(hdc, &graphics);
    SelectObject(hdc, b);
    GdipCreateSolidFill(0xffff0000, &brush);
    GdipSetClipRectI(graphics, 0, 0, 2, 2, CombineModeReplace);
    st = GdipFillRectangleI(graphics, (GpBrush *)brush, 0, 0, 5, 5);
    printf("GdipFillRectangleI: clip, DIB deselected: st=%d a00=%08lx a44=%08lx\n",
        st, (unsigned long)bits_a[0], (unsigned long)bits_a[24]);
    ret = GetClipBox(hdc, &r);
    printf("GetClipBox: DC after clipped fill to deselected DIB: ret=%d box=%ld,%ld,%ld,%ld\n",
        ret, r.left, r.top, r.right, r.bottom);

    GdipDeleteBrush((GpBrush *)brush);
    GdipDeleteGraphics(graphics);
    DeleteDC(hdc);
    DeleteObject(a);
    DeleteObject(b);
}

/* The app's saved DC state stays as it was after a draw to the deselected DIB. */
static void state_case(void)
{
    HDC hdc = CreateCompatibleDC(0);
    DWORD *bits_a = NULL, *bits_b = NULL;
    HBITMAP a = make_dib(hdc, &bits_a);
    HBITMAP b = make_dib(hdc, &bits_b);
    GpGraphics *graphics = NULL;
    GpSolidFill *brush = NULL;
    GpStatus st;
    POINT pt;

    SelectObject(hdc, a);
    GdipCreateFromHDC(hdc, &graphics);
    SelectObject(hdc, b);
    SetViewportOrgEx(hdc, 1, 1, NULL);
    SaveDC(hdc);
    SetViewportOrgEx(hdc, 4, 4, NULL);
    GdipCreateSolidFill(0xffff0000, &brush);
    st = GdipFillRectangleI(graphics, (GpBrush *)brush, 0, 0, 1, 1);
    GetViewportOrgEx(hdc, &pt);
    printf("GdipFillRectangleI: DC state after draw to deselected DIB: st=%d org=%ld,%ld\n",
        st, pt.x, pt.y);

    GdipDeleteBrush((GpBrush *)brush);
    GdipDeleteGraphics(graphics);
    DeleteDC(hdc);
    DeleteObject(a);
    DeleteObject(b);
}

/* The deselected DIB is selected in a second DC when the graphics draws. */
static void other_dc_case(void)
{
    HDC hdc = CreateCompatibleDC(0);
    HDC other = CreateCompatibleDC(0);
    DWORD *bits_a = NULL, *bits_b = NULL;
    HBITMAP a = make_dib(hdc, &bits_a);
    HBITMAP b = make_dib(hdc, &bits_b);
    GpGraphics *graphics = NULL;
    GpSolidFill *brush = NULL;
    HBITMAP old_other;
    GpStatus st;

    SelectObject(hdc, a);
    GdipCreateFromHDC(hdc, &graphics);
    SelectObject(hdc, b);
    old_other = SelectObject(other, a);
    printf("SelectObject: DIB into a second DC: ok=%d\n", old_other != NULL);
    GdipCreateSolidFill(0xffff0000, &brush);
    st = GdipFillRectangleI(graphics, (GpBrush *)brush, 0, 0, 5, 5);
    printf("GdipFillRectangleI: DIB selected in a second DC: st=%d a00=%08lx\n",
        st, (unsigned long)bits_a[0]);

    if (old_other)
        SelectObject(other, old_other);
    GdipDeleteBrush((GpBrush *)brush);
    GdipDeleteGraphics(graphics);
    DeleteDC(other);
    DeleteDC(hdc);
    DeleteObject(a);
    DeleteObject(b);
}

/* A 32bpp CMYK bitmap, a format that is not in the known-fault table. */
static void cmyk_row(void)
{
    GpBitmap *bitmap = NULL;
    GpGraphics *graphics = NULL;
    GpStatus st;

    st = GdipCreateBitmapFromScan0(10, 10, 40, 0x200f, NULL, &bitmap);
    if (st != Ok) {
        printf("GdipCreateBitmapFromScan0: 32bppCMYK: st=%d\n", st);
        return;
    }
    st = GdipGetImageGraphicsContext((GpImage *)bitmap, &graphics);
    printf("GdipGetImageGraphicsContext: 32bppCMYK: st=%d\n", st);
    if (st == Ok)
        GdipDeleteGraphics(graphics);
    GdipDisposeImage((GpImage *)bitmap);
}

int main(void)
{
    GdiplusStartupInput input;
    ULONG_PTR token;
    GpStatus st;

    setvbuf(stdout, NULL, _IONBF, 0);

    memset(&input, 0, sizeof(input));
    input.GdiplusVersion = 1;
    st = GdiplusStartup(&token, &input, NULL);
    printf("GdiplusStartup: st=%d\n", st);
    if (st != Ok) return 1;

    clip_case();
    state_case();
    other_dc_case();
    cmyk_row();

    GdiplusShutdown(token);
    return 0;
}
