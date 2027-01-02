/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Arc closing, custom caps, odd pens and integer bounds of GDI+ paths. */
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <gdiplus.h>

static GpPath *make_pa(void)
{
    GpPath *p = NULL;
    GpPointF pts[2] = {{0.0f, 0.0f}, {30.0f, 10.0f}};
    GdipCreatePath(FillModeAlternate, &p);
    GdipAddPathLine2(p, pts, 2);
    return p;
}

static void print_types(const char *name, GpPath *p)
{
    static BYTE types[64];
    INT count = 0, i;

    GdipGetPointCount(p, &count);
    if (count > 64)
        count = 64;
    GdipGetPathTypes(p, types, count);
    printf("%s: %s count %d types", "GdipAddPathArc", name, (int)count);
    for (i = 0; i < count; i++)
        printf(" %d", (int)types[i]);
    printf("\n");
}

static void print_bounds(const char *name, GpPath *path, GpMatrix *m, GpPen *pen)
{
    GpRectF r;
    GpStatus s;

    r.X = r.Y = r.Width = r.Height = -1000.0f;
    s = GdipGetPathWorldBounds(path, &r, m, pen);
    printf("GdipGetPathWorldBounds: %s: status %d X %.2f Y %.2f W %.2f H %.2f\n",
        name, (int)s, r.X, r.Y, r.Width, r.Height);
}

static void print_boundsi(const char *name, GpPath *path, GpMatrix *m, GpPen *pen)
{
    GpRect r;
    GpStatus s;

    r.X = r.Y = r.Width = r.Height = -1000;
    s = GdipGetPathWorldBoundsI(path, &r, m, pen);
    printf("GdipGetPathWorldBoundsI: %s: status %d X %d Y %d W %d H %d\n",
        name, (int)s, (int)r.X, (int)r.Y, (int)r.Width, (int)r.Height);
}

int main(void)
{
    GdiplusStartupInput in;
    ULONG_PTR token;
    GpStatus s;
    GpPath *p, *fp, *line;
    GpPen *pen;
    GpCustomLineCap *cap = NULL;
    GpMatrix *m;
    GpPointF pts[2];

    setvbuf(stdout, NULL, _IONBF, 0);

    memset(&in, 0, sizeof(in));
    in.GdiplusVersion = 1;
    s = GdiplusStartup(&token, &in, NULL);
    if (s != Ok) {
        printf("GdiplusStartup: status %d\n", (int)s);
        return 1;
    }

    /* c01: a full arc, then a line from its end point. */
    p = NULL;
    GdipCreatePath(FillModeAlternate, &p);
    GdipAddPathArc(p, 100.0f, 100.0f, 500.0f, 700.0f, 0.0f, 360.0f);
    GdipAddPathLine(p, 900.0f, 900.0f, 950.0f, 950.0f);
    print_types("c01 arc 0 360 then line, types", p);
    GdipDeletePath(p);

    /* c03: a pen with a custom end cap, on the two points pa. */
    fp = NULL;
    GdipCreatePath(FillModeAlternate, &fp);
    GdipAddPathRectangle(fp, -2.0f, -2.0f, 4.0f, 4.0f);
    s = GdipCreateCustomLineCap(fp, NULL, LineCapFlat, 0.0f, &cap);
    printf("GdipCreateCustomLineCap: c03 status %d\n", (int)s);
    pen = NULL;
    GdipCreatePen1(0xdeadbeef, 20.0f, UnitWorld, &pen);
    GdipSetPenMiterLimit(pen, 10.0f);
    s = GdipSetPenCustomEndCap(pen, cap);
    printf("GdipSetPenCustomEndCap: c03 status %d\n", (int)s);
    p = make_pa();
    print_bounds("c03 pa, pen w20 miter10 custom end cap", p, NULL, pen);
    GdipDeletePath(p);
    GdipDeletePen(pen);
    GdipDeleteCustomLineCap(cap);
    GdipDeletePath(fp);

    /* c04: a pen with a negative width. */
    pen = NULL;
    s = GdipCreatePen1(0xdeadbeef, -20.0f, UnitWorld, &pen);
    printf("GdipCreatePen1: c04 width -20 status %d\n", (int)s);
    if (pen) {
        GdipSetPenMiterLimit(pen, 10.0f);
        p = make_pa();
        print_bounds("c04 pa, pen w-20 miter10 flat", p, NULL, pen);
        GdipDeletePath(p);
        GdipDeletePen(pen);
    }

    /* c05: integer bounds of a path with fractional corners. */
    p = NULL;
    GdipCreatePath(FillModeAlternate, &p);
    pts[0].X = 0.4f; pts[0].Y = 0.4f;
    pts[1].X = 10.6f; pts[1].Y = 10.6f;
    GdipAddPathLine2(p, pts, 2);
    print_boundsi("c05 points (0.4,0.4) (10.6,10.6), no matrix, no pen", p, NULL, NULL);
    GdipDeletePath(p);

    /* c06: integer bounds of a vertical line with no width. */
    line = NULL;
    GdipCreatePath(FillModeAlternate, &line);
    pts[0].X = 5.0f; pts[0].Y = 0.0f;
    pts[1].X = 5.0f; pts[1].Y = 30.0f;
    GdipAddPathLine2(line, pts, 2);
    print_boundsi("c06 points (5,0) (5,30), no matrix, no pen", line, NULL, NULL);
    GdipDeletePath(line);

    /* c07: a pen in points (1/72 inch) instead of world units. */
    pen = NULL;
    GdipCreatePen1(0xdeadbeef, 20.0f, UnitPoint, &pen);
    GdipSetPenMiterLimit(pen, 10.0f);
    p = make_pa();
    print_bounds("c07 pa, pen w20 UnitPoint miter10 flat", p, NULL, pen);
    GdipDeletePath(p);
    GdipDeletePen(pen);

    /* c08: a singular matrix with a pen. */
    m = NULL;
    GdipCreateMatrix2(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &m);
    pen = NULL;
    GdipCreatePen1(0xdeadbeef, 20.0f, UnitWorld, &pen);
    GdipSetPenMiterLimit(pen, 10.0f);
    p = make_pa();
    print_bounds("c08 pa, zero matrix, pen w20 miter10 flat", p, m, pen);
    GdipDeletePath(p);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);

    GdiplusShutdown(token);
    return 0;
}
