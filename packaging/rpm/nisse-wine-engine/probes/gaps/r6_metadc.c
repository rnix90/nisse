/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* An EMF+ only metafile with drawing of the program's own GDI calls: which records GdipEnumerateMetafile gives */
#include <stdio.h>
#include <windows.h>
typedef struct { UINT32 v; void *cb; BOOL a, b; } SI;
typedef struct { float x, y, w, h; } RF;
typedef struct { float x, y; } PF;
int WINAPI GdiplusStartup(ULONG_PTR *, const SI *, void *);
int WINAPI GdipRecordMetafile(HDC, int, const RF *, int, const WCHAR *, void **);
int WINAPI GdipGetImageGraphicsContext(void *, void **);
int WINAPI GdipDeleteGraphics(void *);
int WINAPI GdipGetDC(void *, HDC *);
int WINAPI GdipReleaseDC(void *, HDC);
int WINAPI GdipGraphicsClear(void *, DWORD);
int WINAPI GdipCreateFromHDC(HDC, void **);
int WINAPI GdipCreateSolidFill(DWORD, void **);
int WINAPI GdipFillRectangleI(void *, void *, int, int, int, int);
typedef BOOL (CALLBACK *ENUMP)(int, UINT, UINT, const BYTE *, void *);
int WINAPI GdipEnumerateMetafileDestPoint(void *, const void *, const PF *, ENUMP, void *, const void *);

static BOOL CALLBACK each(int type, UINT flags, UINT size, const BYTE *data, void *arg) { printf(" %x", type); return TRUE; }

static void gdi(void *g, int how)
{
    HDC hdc; int r = GdipGetDC(g, &hdc);
    if (r) { printf(" GetDC %d", r); return; }
    if (how & 1) { int s = SaveDC(hdc); PatBlt(hdc, 5, 5, 20, 20, BLACKNESS); RestoreDC(hdc, s); }
    if (how & 2) Rectangle(hdc, 10, 10, 30, 30);
    GdipReleaseDC(g, hdc);
}

static void one(int type, int order, int how)
{
    RF frame = { 0, 0, 100, 100 }; PF at = { 0, 0 }; void *mf = NULL, *g = NULL, *brush = NULL; HDC screen = CreateCompatibleDC(0), mem = CreateCompatibleDC(0);
    HBITMAP bmp = CreateBitmap(100, 100, 1, 32, NULL); int r;
    SelectObject(mem, bmp); PatBlt(mem, 0, 0, 100, 100, WHITENESS);
    r = GdipRecordMetafile(screen, type, &frame, 2, L"", &mf);
    if (!r) r = GdipGetImageGraphicsContext(mf, &g);
    GdipCreateSolidFill(0xffff0000, &brush);
    if (order & 1) r |= GdipFillRectangleI(g, brush, 40, 40, 10, 10);
    gdi(g, how);
    if (order & 2) r |= GdipFillRectangleI(g, brush, 60, 60, 10, 10);
    if (order & 4) gdi(g, how);
    GdipDeleteGraphics(g);
    printf("GdipGetDC: type %d, order %d, calls %d: %d: records", type, order, how, r);
    GdipCreateFromHDC(mem, &g);
    r = GdipEnumerateMetafileDestPoint(g, mf, &at, each, NULL, NULL);
    printf(": %d\n", r); GdipDeleteGraphics(g);
}

int main(void)
{
    ULONG_PTR t; SI si = { 1 }; int type, order, how;
    setvbuf(stdout, NULL, _IONBF, 0); GdiplusStartup(&t, &si, NULL);
    for (type = 4; type <= 5; type++) for (order = 0; order < 8; order++) for (how = 1; how < 4; how++) one(type, order, how);
    return 0;
}
