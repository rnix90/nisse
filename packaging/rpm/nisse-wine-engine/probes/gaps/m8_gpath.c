/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* Bounds of paths with pens: widths, miter limits, caps, units and matrices, and the whole-number form */
#include <stdio.h>
#include <windows.h>
#include <gdiplus.h>
int main(void)
{
    static const REAL w[] = { 0, 0.5f, 1, 2, 5, 20 }, mi[] = { 1, 2, 10 }; 
    static const REAL mx[][6] = { {1,0,0,1,0,0}, {2,0,0,2,0,0}, {1,0,0,3,0,0}, {0,1,-1,0,5,5}, {0.5f,0,0,0.5f,0,0}, {1,1,0,1,0,0}, {-1,0,0,1,0,0} };
    static const REAL fr[] = { 0, 0.4f, 0.5f, 0.6f, -0.4f, -0.5f, -0.6f, 10, 10.49f };
    GdiplusStartupInput in = { 1 }; ULONG_PTR tok; GpPath *p[4]; int i, j, k, n; GpRectF r; GpRect ri; GpPen *pen; GpMatrix *m; GpStatus s;
    setvbuf(stdout, NULL, _IONBF, 0); GdiplusStartup(&tok, &in, NULL); for (i = 0; i < 4; i++) GdipCreatePath(FillModeAlternate, &p[i]);
    GdipAddPathLine(p[0], 10, 10, 40, 30); GdipAddPathLine(p[1], 10, 10, 40, 30); GdipAddPathLine(p[1], 40, 30, 5, 60); GdipAddPathEllipse(p[2], 0, 0, 30, 20); GdipAddPathRectangle(p[3], 3, 4, 20, 10);
#define R(s, ...) do { printf("Bounds: "); printf(__VA_ARGS__); printf(": %d %.1f %.1f %.1f %.1f\n", s, r.X + 0.001, r.Y + 0.001, r.Width, r.Height); } while (0)
    for (n = 0; n < 3; n++) for (i = 1; i < 6; i += 2) for (j = 0; j < 3; j++) { GdipCreatePen1(0xff000000, w[i], UnitWorld, &pen); GdipSetPenMiterLimit(pen, mi[j]); s = GdipGetPathWorldBounds(p[n], &r, NULL, pen); R(s, "path %d width %.1f miter %.0f", n, w[i], mi[j]); GdipDeletePen(pen); }
    for (n = 0; n < 3; n++) for (k = 0; k < 7; k++) for (i = 1; i < 6; i += 2) { GdipCreateMatrix2(mx[k][0], mx[k][1], mx[k][2], mx[k][3], mx[k][4], mx[k][5], &m); GdipCreatePen1(0xff000000, w[i], UnitWorld, &pen); s = GdipGetPathWorldBounds(p[n], &r, m, pen); R(s, "path %d matrix %d width %.1f", n, k, w[i]); GdipDeletePen(pen); GdipDeleteMatrix(m); }
    for (i = 0; i < 9; i++) for (j = i % 3; j < 9; j += 3) { GpPath *q; GdipCreatePath(FillModeAlternate, &q); GdipAddPathLine(q, fr[i], fr[j], fr[i] + 20.3f, fr[j] + 7); s = GdipGetPathWorldBoundsI(q, &ri, NULL, NULL); printf("GdipGetPathWorldBoundsI: from %.2f,%.2f: %d %d %d %d %d\n", fr[i], fr[j], s, ri.X, ri.Y, ri.Width, ri.Height); GdipDeletePath(q); }
    { GpPath *q; GdipCreatePath(FillModeAlternate, &q); s = GdipGetPathWorldBoundsI(q, &ri, NULL, NULL); printf("GdipGetPathWorldBoundsI: empty: %d %d %d %d %d\n", s, ri.X, ri.Y, ri.Width, ri.Height); GdipAddPathLineI(q, 3, 4, 3, 4); s = GdipGetPathWorldBoundsI(q, &ri, NULL, NULL); printf("GdipGetPathWorldBoundsI: point: %d %d %d %d %d\n", s, ri.X, ri.Y, ri.Width, ri.Height); GdipAddPathLineI(q, 3, 4, 13, 14); s = GdipGetPathWorldBoundsI(q, &ri, NULL, NULL); printf("GdipGetPathWorldBoundsI: whole: %d %d %d %d %d\n", s, ri.X, ri.Y, ri.Width, ri.Height); }
    { static const REAL sw[] = { 359.9f, 360, 400, -360, -400, 720, 90, 0 }; for (i = 0; i < 8; i++) { GpPath *q; INT c; BYTE t[64]; GdipCreatePath(FillModeAlternate, &q); GdipAddPathArc(q, 0, 0, 20, 10, 30, sw[i]); GdipAddPathLine(q, 50, 50, 60, 60); GdipGetPointCount(q, &c); GdipGetPathTypes(q, t, c); printf("GdipAddPathArc: sweep %.1f:", sw[i]); for (j = 0; j < c; j++) printf(" %x", t[j]); printf("\n"); } }
    return 0;
}
