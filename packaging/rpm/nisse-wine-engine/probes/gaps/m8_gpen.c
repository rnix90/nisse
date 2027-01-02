/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* Bounds of paths with pens: caps at either end, and units */
#include <stdio.h>
#include <windows.h>
#include <gdiplus.h>
int main(void)
{
    static const int caps[] = { 0, 1, 2, 3, 0x10, 0x11, 0x12, 0x13, 0x14 }, units[] = { 0, 2, 3, 4, 5, 6 }; static const REAL w[] = { 0, 0.5f, 1, 2, 5, 20 }; 
    static const REAL mx[][6] = { {1,0,0,1,0,0}, {2,0,0,2,0,0}, {1,0,0,3,0,0}, {0,1,-1,0,5,5}, {0.5f,0,0,0.5f,0,0}, {1,1,0,1,0,0}, {-1,0,0,1,0,0} };
    GdiplusStartupInput in = { 1 }; ULONG_PTR tok; GpPath *p[4]; int i, j, k, n; GpRectF r; GpPen *pen; GpMatrix *m; GpStatus s;
    setvbuf(stdout, NULL, _IONBF, 0); GdiplusStartup(&tok, &in, NULL); for (i = 0; i < 4; i++) GdipCreatePath(FillModeAlternate, &p[i]);
    GdipAddPathLine(p[0], 10, 10, 40, 30); GdipAddPathLine(p[1], 10, 10, 40, 30); GdipAddPathLine(p[1], 40, 30, 5, 60); GdipAddPathEllipse(p[2], 0, 0, 30, 20); GdipAddPathRectangle(p[3], 3, 4, 20, 10);
#define R(s, ...) do { printf("Bounds: "); printf(__VA_ARGS__); printf(": %d %.1f %.1f %.1f %.1f\n", s, r.X + 0.001, r.Y + 0.001, r.Width, r.Height); } while (0)
    for (n = 0; n < 2; n++) for (k = 0; k < 9; k += k < 4 ? 2 : 1) for (i = 2; i < 6; i += 3) for (j = 0; j < 3; j++) { GdipCreatePen1(0xff000000, w[i], UnitWorld, &pen); if (j) GdipSetPenStartCap(pen, caps[k]); if (j != 1) GdipSetPenEndCap(pen, caps[k]); s = GdipGetPathWorldBounds(p[n], &r, NULL, pen); R(s, "path %d width %.1f %s cap %x", n, w[i], j == 2 ? "both" : j ? "start" : "end", caps[k]); GdipDeletePen(pen); }
    for (n = 0; n < 2; n++) for (k = 0; k < 7; k += 2) for (i = 2; i < 6; i += 3) for (j = 0; j < 2; j++) { GdipCreateMatrix2(mx[k][0], mx[k][1], mx[k][2], mx[k][3], mx[k][4], mx[k][5], &m); GdipCreatePen1(0xff000000, w[i], UnitWorld, &pen); if (j) GdipSetPenStartCap(pen, 0x11); else GdipSetPenEndCap(pen, 0x11); s = GdipGetPathWorldBounds(p[n], &r, m, pen); R(s, "path %d matrix %d width %.1f %s cap", n, k, w[i], j ? "start" : "end"); GdipDeletePen(pen); GdipDeleteMatrix(m); }
    for (n = 0; n < 2; n++) for (k = 0; k < 6; k++) for (i = 2; i < 6; i += 3) for (j = 0; j < 2; j++) { pen = 0; s = GdipCreatePen1(0xff000000, w[i], units[k], &pen); if (!pen) { printf("GdipCreatePen1: unit %d: %d\n", units[k], s); continue; } GdipCreateMatrix2(2, 0, 0, 2, 0, 0, &m); s = GdipGetPathWorldBounds(p[n], &r, j ? m : NULL, pen); R(s, "path %d unit %d width %.1f%s", n, units[k], w[i], j ? " doubled" : ""); GdipDeletePen(pen); GdipDeleteMatrix(m); }
    return 0;
}
