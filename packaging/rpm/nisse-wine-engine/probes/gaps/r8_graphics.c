/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Bitmap pixel formats that give a graphics context, the bitmap a graphics
 * from a DC draws into, and the state ids of GdipSaveGraphics. */
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <gdiplus.h>

typedef struct {
    const char *name;
    PixelFormat fmt;
} FormatRow;

static const FormatRow formats[] = {
    { "1bppIndexed", PixelFormat1bppIndexed },
    { "4bppIndexed", PixelFormat4bppIndexed },
    { "8bppIndexed", PixelFormat8bppIndexed },
    { "16bppGrayScale", PixelFormat16bppGrayScale },
    { "16bppRGB555", PixelFormat16bppRGB555 },
    { "16bppRGB565", PixelFormat16bppRGB565 },
    { "16bppARGB1555", PixelFormat16bppARGB1555 },
    { "24bppRGB", PixelFormat24bppRGB },
    { "32bppRGB", PixelFormat32bppRGB },
    { "32bppARGB", PixelFormat32bppARGB },
    { "32bppPARGB", PixelFormat32bppPARGB },
    { "48bppRGB", PixelFormat48bppRGB },
    { "64bppARGB", PixelFormat64bppARGB },
    { "64bppPARGB", PixelFormat64bppPARGB },
};

static void format_row(const FormatRow *row)
{
    GpBitmap *bitmap = NULL;
    GpGraphics *graphics = NULL;
    ARGB color = 0xff123456;
    PixelFormat read_fmt = 0;
    INT bpp = (row->fmt >> 8) & 0xff;
    INT stride = ((10 * bpp + 31) / 32) * 4;
    GpStatus st, st_g, st_c = Ok, st_f;

    st = GdipCreateBitmapFromScan0(10, 10, stride, row->fmt, NULL, &bitmap);
    if (st != Ok) {
        printf("GdipCreateBitmapFromScan0: %s: st=%d\n", row->name, st);
        return;
    }
    st_g = GdipGetImageGraphicsContext((GpImage *)bitmap, &graphics);
    if (st_g == Ok) {
        st_c = GdipGetNearestColor(graphics, &color);
        GdipDeleteGraphics(graphics);
    }
    st_f = GdipGetImagePixelFormat((GpImage *)bitmap, &read_fmt);
    printf("GdipGetImageGraphicsContext: %s: st=%d nearest_st=%d nearest=%08lx format_st=%d same=%d\n",
        row->name, st_g, st_c, (unsigned long)color, st_f, read_fmt == row->fmt);
    GdipDisposeImage((GpImage *)bitmap);
}

static HBITMAP make_dib(HDC hdc, DWORD **bits)
{
    BITMAPINFO bmi;

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 5;
    bmi.bmiHeader.biHeight = -5;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    return CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void **)bits, NULL, 0);
}

/* Graphics made while a DIB is selected; clears are made with the DIB selected or not. */
static void dib_clear_row(const char *label, int clear_first, int clear_second, int back_to_a)
{
    HDC hdc = CreateCompatibleDC(0);
    DWORD *bits_a = NULL, *bits_b = NULL;
    HBITMAP a, b, old;
    GpGraphics *graphics = NULL;
    GpStatus st = Ok;

    a = make_dib(hdc, &bits_a);
    b = make_dib(hdc, &bits_b);
    bits_a[0] = 0xdeadbeef;
    bits_b[0] = 0xdeadbeef;
    old = SelectObject(hdc, a);
    GdipCreateFromHDC(hdc, &graphics);
    if (clear_first) GdipGraphicsClear(graphics, 0xffaaaaaa);
    SelectObject(hdc, b);
    if (clear_second) st = GdipGraphicsClear(graphics, 0xffbbbbbb);
    if (back_to_a) {
        SelectObject(hdc, a);
        st = GdipGraphicsClear(graphics, 0xffcccccc);
    }
    printf("GdipGraphicsClear: %s: st=%d dibA=%08lx dibB=%08lx\n", label, st,
        (unsigned long)bits_a[0], (unsigned long)bits_b[0]);

    GdipDeleteGraphics(graphics);
    SelectObject(hdc, old);
    DeleteObject(a);
    DeleteObject(b);
    DeleteDC(hdc);
}

/* Graphics made while the DC holds its default bitmap, then DIBs are selected. */
static void default_clear_row(const char *label, int clear_default, int clear_a, int clear_b)
{
    HDC hdc = CreateCompatibleDC(0);
    DWORD *bits_a = NULL, *bits_b = NULL;
    HBITMAP a, b;
    GpGraphics *graphics = NULL;
    GpStatus st = Ok;

    a = make_dib(hdc, &bits_a);
    b = make_dib(hdc, &bits_b);
    bits_a[0] = 0xdeadbeef;
    bits_b[0] = 0xdeadbeef;
    GdipCreateFromHDC(hdc, &graphics);
    if (clear_default) GdipGraphicsClear(graphics, 0xffaaaaaa);
    SelectObject(hdc, a);
    if (clear_a) st = GdipGraphicsClear(graphics, 0xffbbbbbb);
    SelectObject(hdc, b);
    if (clear_b) st = GdipGraphicsClear(graphics, 0xffcccccc);
    printf("GdipGraphicsClear: %s: st=%d dibA=%08lx dibB=%08lx\n", label, st,
        (unsigned long)bits_a[0], (unsigned long)bits_b[0]);

    GdipDeleteGraphics(graphics);
    DeleteObject(a);
    DeleteObject(b);
    DeleteDC(hdc);
}

/* Graphics made and cleared on a DIB, the DIB is then deselected and cleared again. */
static void deselect_row(const char *label, ARGB first, ARGB second, int reselect)
{
    HDC hdc = CreateCompatibleDC(0);
    DWORD *bits = NULL;
    HBITMAP hbm = make_dib(hdc, &bits);
    HBITMAP old;
    GpGraphics *graphics = NULL;
    GpStatus st;

    bits[0] = 0xdeadbeef;
    old = SelectObject(hdc, hbm);
    GdipCreateFromHDC(hdc, &graphics);
    if (first) GdipGraphicsClear(graphics, first);
    SelectObject(hdc, old);
    bits[0] = 0xdeadbeef;
    st = GdipGraphicsClear(graphics, second);
    printf("GdipGraphicsClear: %s: st=%d bits0=%08lx\n", label, st, (unsigned long)bits[0]);
    if (reselect) {
        SelectObject(hdc, hbm);
        st = GdipGraphicsClear(graphics, second);
        printf("GdipGraphicsClear: %s reselected: st=%d bits0=%08lx\n", label, st, (unsigned long)bits[0]);
    }

    GdipDeleteGraphics(graphics);
    DeleteObject(hbm);
    DeleteDC(hdc);
}

/* Graphics made on a bitmap of 32 bits per pixel from CreateBitmap, read with GetPixel. */
static void ddb_row(const char *label, int clear_first)
{
    HDC hdc = CreateCompatibleDC(0);
    HBITMAP ddb = CreateBitmap(5, 5, 1, 32, NULL);
    HBITMAP old;
    GpGraphics *graphics = NULL;
    GpStatus st;
    COLORREF px;

    old = SelectObject(hdc, ddb);
    GdipCreateFromHDC(hdc, &graphics);
    if (clear_first) GdipGraphicsClear(graphics, 0xffaaaaaa);
    st = GdipGraphicsClear(graphics, 0xffbbbbbb);
    px = GetPixel(hdc, 0, 0);
    printf("GdipGraphicsClear: %s: st=%d pixel=%06lx\n", label, st, (unsigned long)px);

    GdipDeleteGraphics(graphics);
    SelectObject(hdc, old);
    DeleteObject(ddb);
    DeleteDC(hdc);
}

/* GdipSaveGraphics ids: equal or not across two graphics, and the restore status. */
static void save_row(const char *label)
{
    HDC hdc = CreateCompatibleDC(0);
    GpGraphics *g1 = NULL, *g2 = NULL;
    GraphicsState s1 = 0xdeadbeef, s2 = 0xdeadbeef;
    GpStatus st1, st2, st3;

    GdipCreateFromHDC(hdc, &g1);
    st1 = GdipSaveGraphics(g1, &s1);
    GdipDeleteGraphics(g1);
    GdipCreateFromHDC(hdc, &g2);
    st2 = GdipSaveGraphics(g2, &s2);
    printf("GdipSaveGraphics: %s: first st=%d second st=%d ids_equal=%d\n", label,
        st1, st2, s1 == s2);
    st3 = GdipRestoreGraphics(g2, s2);
    printf("GdipRestoreGraphics: %s: st=%d\n", label, st3);
    GdipDeleteGraphics(g2);
    DeleteDC(hdc);
}

/* Nested saves on one graphics: restore the outer id first, then the inner id. */
static void save_nested_row(void)
{
    HDC hdc = CreateCompatibleDC(0);
    GpGraphics *g = NULL;
    GraphicsState s1 = 0, s2 = 0, s3 = 0;
    GpStatus st;

    GdipCreateFromHDC(hdc, &g);
    GdipSaveGraphics(g, &s1);
    GdipSaveGraphics(g, &s2);
    printf("GdipSaveGraphics: nested ids_equal=%d\n", s1 == s2);
    st = GdipRestoreGraphics(g, s1);
    printf("GdipRestoreGraphics: nested outer st=%d\n", st);
    st = GdipRestoreGraphics(g, s2);
    printf("GdipRestoreGraphics: nested inner after outer st=%d\n", st);
    GdipSaveGraphics(g, &s3);
    printf("GdipSaveGraphics: after restores ids_equal_first=%d\n", s3 == s1);
    GdipDeleteGraphics(g);
    DeleteDC(hdc);
}

/* Restores and saves with an id of another graphics, a dead id, NULL. */
static void save_misc_row(void)
{
    HDC hdc = CreateCompatibleDC(0);
    GpGraphics *g1 = NULL, *g2 = NULL;
    GraphicsState s1 = 0, s2 = 0;
    GpStatus st;

    GdipCreateFromHDC(hdc, &g1);
    GdipCreateFromHDC(hdc, &g2);
    GdipSaveGraphics(g1, &s1);
    st = GdipRestoreGraphics(g2, s1);
    printf("GdipRestoreGraphics: id of other graphics st=%d\n", st);
    st = GdipRestoreGraphics(g1, s1);
    printf("GdipRestoreGraphics: same id twice, first st=%d\n", st);
    st = GdipRestoreGraphics(g1, s1);
    printf("GdipRestoreGraphics: same id twice, second st=%d\n", st);
    st = GdipRestoreGraphics(g1, 0xdeadbeef);
    printf("GdipRestoreGraphics: unknown id st=%d\n", st);
    st = GdipSaveGraphics(g1, NULL);
    printf("GdipSaveGraphics: NULL id st=%d\n", st);
    st = GdipSaveGraphics(NULL, &s2);
    printf("GdipSaveGraphics: NULL graphics st=%d\n", st);
    GdipDeleteGraphics(g1);
    GdipDeleteGraphics(g2);
    DeleteDC(hdc);
}

int main(void)
{
    GdiplusStartupInput input;
    ULONG_PTR token;
    GpStatus st;
    size_t i;

    setvbuf(stdout, NULL, _IONBF, 0);

    memset(&input, 0, sizeof(input));
    input.GdiplusVersion = 1;
    st = GdiplusStartup(&token, &input, NULL);
    printf("GdiplusStartup: st=%d\n", st);
    if (st != Ok) return 1;

    /* cause 1: bitmap pixel formats */
    for (i = 0; i < sizeof(formats) / sizeof(formats[0]); i++)
        format_row(&formats[i]);

    /* cause 2: which bitmap a graphics from a DC draws into */
    dib_clear_row("created on A, clear B only", 0, 1, 0);
    dib_clear_row("created on A, clear A then B", 1, 1, 0);
    dib_clear_row("created on A, clear B then A", 0, 1, 1);
    dib_clear_row("created on A, clear A only", 1, 0, 0);
    dib_clear_row("created on A, clear A, B, A", 1, 1, 1);
    default_clear_row("created on default, clear default only", 1, 0, 0);
    default_clear_row("created on default, clear A only", 0, 1, 0);
    default_clear_row("created on default, clear A then B", 0, 1, 1);
    default_clear_row("created on default, clear default then B", 1, 0, 1);
    deselect_row("deselect, aa then bb", 0xffaaaaaa, 0xffbbbbbb, 0);
    deselect_row("deselect, bb only", 0, 0xffbbbbbb, 0);
    deselect_row("deselect, bb then reselect cc", 0xffaaaaaa, 0xffcccccc, 1);
    ddb_row("CreateBitmap 32bpp, clear bb", 0);
    ddb_row("CreateBitmap 32bpp, clear aa then bb", 1);

    /* cause 3: save ids */
    save_row("new graphics");
    save_nested_row();
    save_misc_row();

    GdiplusShutdown(token);
    return 0;
}
