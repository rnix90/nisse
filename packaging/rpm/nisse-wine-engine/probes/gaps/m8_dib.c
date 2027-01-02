/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* A graphics made on a DC with a picture selected: what it draws on when the program selects another, moves the DC's originor clips it */
#include <stdio.h>
#include <windows.h>
#include <gdiplus.h>
static HBITMAP dib(HDC dc, int bpp, DWORD **bits) { BITMAPINFO bi = {{ sizeof(BITMAPINFOHEADER), 8, -8, 1, bpp, BI_RGB }}; HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)bits, 0, 0); memset(*bits, 0, 8 * 8 * bpp / 8); return b; }
static void show(const char *n, DWORD *b) { int y, x; printf(" %s", n); for (y = 0; y < 8; y += 3) { printf(" "); for (x = 0; x < 8; x += 3) printf("%c", b[y * 8 + x] == 0xff112233 ? '#' : b[y * 8 + x] == 0x112233 ? '+' : b[y * 8 + x] ? '?' : '.'); } }
int main(void)
{
    GdiplusStartupInput in = { 1 }; ULONG_PTR tok; int kind, t; static const char *kinds[] = { "other DIB", "stock bitmap", "window origin", "viewport origin", "clip", "world transform", "nothing" };
    setvbuf(stdout, NULL, _IONBF, 0); GdiplusStartup(&tok, &in, NULL);
    for (kind = 0; kind < 7; kind++) for (t = 0; t < 2; t++)
    {
        HDC dc = CreateCompatibleDC(0), got = 0; DWORD *a, *b; HBITMAP A = dib(dc, 32, &a), B = dib(dc, 32, &b), old = SelectObject(dc, A); GpGraphics *g = 0; GpSolidFill *br; GpStatus s, s2, s3; GpRect rc = { 0 };
        if (kind >= 2 && kind <= 5 && t) { /* set before the graphics is made */
            if (kind == 2) SetWindowOrgEx(dc, -3, -3, 0); if (kind == 3) SetViewportOrgEx(dc, 3, 3, 0); if (kind == 4) IntersectClipRect(dc, 3, 3, 6, 6); if (kind == 5) { XFORM x = { 1, 0, 0, 1, 3, 3 }; SetGraphicsMode(dc, GM_ADVANCED); SetWorldTransform(dc, &x); } }
        s = GdipCreateFromHDC(dc, &g); GdipCreateSolidFill(0xff112233, &br);
        if (kind >= 2 && kind <= 5) { if (!t) { if (kind == 2) SetWindowOrgEx(dc, -3, -3, 0); if (kind == 3) SetViewportOrgEx(dc, 3, 3, 0); if (kind == 4) IntersectClipRect(dc, 3, 3, 6, 6); if (kind == 5) { XFORM x = { 1, 0, 0, 1, 3, 3 }; SetGraphicsMode(dc, GM_ADVANCED); SetWorldTransform(dc, &x); } } SelectObject(dc, B); }
        if (kind == 0 || kind == 7) SelectObject(dc, B); if (kind == 1) SelectObject(dc, old);
        if (kind == 7) DeleteObject(A);
        printf("GdipCreateFromHDC: %s, %s: made %d,", kinds[kind], t ? "before" : "after", s);
        if (kind != 7) { s = GdipFillRectangleI(g, (GpBrush *)br, 0, 0, 4, 4); s2 = GdipGetVisibleClipBoundsI(g, &rc); s3 = GdipGetDC(g, &got); printf(" fill %d clip %d %d,%d,%d,%d DC %d same %d holds %s", s, s2, rc.X, rc.Y, rc.Width, rc.Height, s3, got == dc, GetCurrentObject(got, OBJ_BITMAP) == A ? "first" : GetCurrentObject(got, OBJ_BITMAP) == B ? "second" : "other"); if (got) GdipReleaseDC(g, got); show("first", a); }
        else { s = GdipFillRectangleI(g, (GpBrush *)br, 0, 0, 4, 4); printf(" fill %d", s); }
        show("second", b); printf("\n"); GdipDeleteGraphics(g); DeleteDC(dc);
    }
    return 0;
}
