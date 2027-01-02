/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Rules of GDI+ for GdipGetPathWorldBounds and GdipAddPathArc. */
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <gdiplus.h>

#define MAXPTS 1024

static GpPointF pa[2] = {{0.0f, 0.0f}, {30.0f, 10.0f}};
static GpPointF pb[3] = {{0.0f, 0.0f}, {30.0f, 10.0f}, {5.0f, 40.0f}};
static GpPointF pe[2] = {{200.0f, 200.0f}, {250.0f, 200.0f}};
static GpPointF pc[1] = {{7.0f, 8.0f}};

static GpMatrix *make_matrix(REAL a, REAL b, REAL c, REAL d, REAL e, REAL f)
{
    GpMatrix *m = NULL;
    GdipCreateMatrix2(a, b, c, d, e, f, &m);
    return m;
}

/* Pen in the given unit, with a miter limit and an end cap. */
static GpPen *make_pen(REAL width, REAL miter, INT cap, GpUnit unit)
{
    GpPen *p = NULL;
    GdipCreatePen1(0xdeadbeef, width, unit, &p);
    if (p) {
        GdipSetPenMiterLimit(p, miter);
        GdipSetPenEndCap(p, (GpLineCap)cap);
    }
    return p;
}

static GpPath *make_path(GpPointF *pts, INT n)
{
    GpPath *p = NULL;
    GdipCreatePath(FillModeAlternate, &p);
    if (n > 0)
        GdipAddPathLine2(p, pts, n);
    return p;
}

static void row_bounds(const char *name, GpPointF *pts, INT n, GpMatrix *m, GpPen *pen)
{
    GpPath *path = make_path(pts, n);
    GpRectF r;
    GpStatus s;

    r.X = r.Y = r.Width = r.Height = -1000.0f;
    s = GdipGetPathWorldBounds(path, &r, m, pen);
    printf("GdipGetPathWorldBounds: %s: status %d X %.1f Y %.1f W %.1f H %.1f\n",
        name, (int)s, r.X, r.Y, r.Width, r.Height);
    GdipDeletePath(path);
}

static void dump_path(const char *name, GpStatus s, GpPath *p)
{
    static BYTE types[MAXPTS];
    static GpPointF pts[MAXPTS];
    INT count = 0, closes, i;

    printf("GdipAddPathArc: %s: status %d", name, (int)s);
    if (p) {
        GdipGetPointCount(p, &count);
        if (count > MAXPTS)
            count = MAXPTS;
        if (count > 0) {
            GdipGetPathTypes(p, types, count);
            GdipGetPathPoints(p, pts, count);
            /* Count of points closing a subpath, and the two ends. */
            closes = 0;
            for (i = 0; i < count; i++)
                if (types[i] & PathPointTypeCloseSubpath)
                    closes++;
            printf(" closes %d first (%.1f,%.1f) last (%.1f,%.1f)", closes,
                pts[0].X, pts[0].Y, pts[count - 1].X, pts[count - 1].Y);
        } else {
            printf(" closes 0 empty");
        }
    }
    printf("\n");
}

static void row_arc(const char *name, REAL x, REAL y, REAL w, REAL h, REAL start, REAL sweep)
{
    GpPath *p = NULL;
    GpStatus s;

    GdipCreatePath(FillModeAlternate, &p);
    s = GdipAddPathArc(p, x, y, w, h, start, sweep);
    dump_path(name, s, p);
    GdipDeletePath(p);
}

int main(void)
{
    GdiplusStartupInput in;
    ULONG_PTR token;
    GpStatus s;
    GpMatrix *m;
    GpPen *pen;
    GpPath *path;
    GpRect ri;
    GpPath *p;

    setvbuf(stdout, NULL, _IONBF, 0);

    memset(&in, 0, sizeof(in));
    in.GdiplusVersion = 1;
    s = GdiplusStartup(&token, &in, NULL);
    if (s != Ok) {
        printf("GdiplusStartup: status %d\n", (int)s);
        return 1;
    }

    /* Path bounds: two points pa, one input changed at a time. */
    row_bounds("b01 pa, no matrix, no pen", pa, 2, NULL, NULL);
    m = make_matrix(1, 0, 0, 1, 0, 0);
    row_bounds("b02 pa, identity matrix", pa, 2, m, NULL);
    GdipDeleteMatrix(m);
    m = make_matrix(2, 0, 0, 1, 0, 0);
    row_bounds("b03 pa, matrix 2 0 0 1 0 0", pa, 2, m, NULL);
    GdipDeleteMatrix(m);
    m = make_matrix(1, 0, 0, 1, 10, 5);
    row_bounds("b04 pa, matrix 1 0 0 1 10 5", pa, 2, m, NULL);
    GdipDeleteMatrix(m);
    m = make_matrix(0, 1, -1, 0, 0, 0);
    row_bounds("b05 pa, matrix 0 1 -1 0 0 0", pa, 2, m, NULL);
    GdipDeleteMatrix(m);
    m = make_matrix(-1, 0, 0, 1, 0, 0);
    row_bounds("b06 pa, matrix -1 0 0 1 0 0", pa, 2, m, NULL);
    GdipDeleteMatrix(m);
    m = make_matrix(1.5f, 0, 1, 1.2f, 10.4f, 10.2f);
    row_bounds("b07 pa, matrix 1.5 0 1 1.2 10.4 10.2", pa, 2, m, NULL);
    GdipDeleteMatrix(m);
    m = make_matrix(0.9f, -0.5f, -0.5f, -1.2f, 10.4f, 10.2f);
    row_bounds("b08 pa, matrix 0.9 -0.5 -0.5 -1.2 10.4 10.2", pa, 2, m, NULL);
    GdipDeleteMatrix(m);

    /* Pen, one property at a time, no matrix. */
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b09 pa, pen w20 miter10 flat", pa, 2, NULL, pen);
    GdipDeletePen(pen);
    pen = make_pen(2, 10, LineCapFlat, UnitWorld);
    row_bounds("b10 pa, pen w2 miter10 flat", pa, 2, NULL, pen);
    GdipDeletePen(pen);
    pen = make_pen(20, 1, LineCapFlat, UnitWorld);
    row_bounds("b11 pa, pen w20 miter1 flat", pa, 2, NULL, pen);
    GdipDeletePen(pen);
    pen = make_pen(20, 10, LineCapSquare, UnitWorld);
    row_bounds("b12 pa, pen w20 miter10 square", pa, 2, NULL, pen);
    GdipDeletePen(pen);
    pen = make_pen(20, 10, LineCapNoAnchor, UnitWorld);
    row_bounds("b13 pa, pen w20 miter10 noanchor", pa, 2, NULL, pen);
    GdipDeletePen(pen);
    pen = make_pen(20, 10, LineCapSquareAnchor, UnitWorld);
    row_bounds("b14 pa, pen w20 miter10 squareanchor", pa, 2, NULL, pen);
    GdipDeletePen(pen);
    pen = make_pen(0, 10, LineCapFlat, UnitWorld);
    row_bounds("b15 pa, pen w0 miter10 flat", pa, 2, NULL, pen);
    GdipDeletePen(pen);

    /* Pen together with a matrix. */
    m = make_matrix(1.5f, 0, 1, 1.2f, 10.4f, 10.2f);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b16 pa, pen w20 miter10 flat, matrix 1.5 0 1 1.2", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);

    /* Three points, and one point. */
    row_bounds("b17 pb, no matrix, no pen", pb, 3, NULL, NULL);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b18 pb, pen w20 miter10 flat", pb, 3, NULL, pen);
    GdipDeletePen(pen);
    pen = make_pen(20, 1, LineCapFlat, UnitWorld);
    row_bounds("b19 pb, pen w20 miter1 flat", pb, 3, NULL, pen);
    GdipDeletePen(pen);
    pen = make_pen(20, 10, LineCapNoAnchor, UnitWorld);
    row_bounds("b20 pb, pen w20 miter10 noanchor", pb, 3, NULL, pen);
    GdipDeletePen(pen);
    row_bounds("b21 pc (one point), no matrix, no pen", pc, 1, NULL, NULL);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b22 pc (one point), pen w20 miter10 flat", pc, 1, NULL, pen);
    GdipDeletePen(pen);

    /* Empty path and the test's own points. */
    m = make_matrix(1, 0, 0, 1, 0, 0);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b23 empty path, identity, pen w20 flat", NULL, 0, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    m = make_matrix(1.5f, 0, 1, 1.2f, 10.4f, 10.2f);
    pen = make_pen(20, 10, LineCapSquareAnchor, UnitWorld);
    row_bounds("b24 pe (200,200),(250,200), matrix 1.5 0 1 1.2, pen w20 squareanchor", pe, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);

    /* NULL path, and the integer version of the call. */
    {
        GpRectF r;
        r.X = r.Y = r.Width = r.Height = -1000.0f;
        s = GdipGetPathWorldBounds(NULL, &r, NULL, NULL);
        printf("GdipGetPathWorldBounds: b25 NULL path: status %d X %.1f Y %.1f W %.1f H %.1f\n",
            (int)s, r.X, r.Y, r.Width, r.Height);
    }
    path = make_path(pa, 2);
    m = make_matrix(1, 0, 0, 1, 0, 0);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    ri.X = ri.Y = ri.Width = ri.Height = -1000;
    s = GdipGetPathWorldBoundsI(path, &ri, m, pen);
    printf("GdipGetPathWorldBoundsI: b26 pa, identity, pen w20 miter10 flat: status %d X %d Y %d W %d H %d\n",
        (int)s, (int)ri.X, (int)ri.Y, (int)ri.Width, (int)ri.Height);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    GdipDeletePath(path);

    /* Pen with matrices, one matrix at a time (pa, pen w20 miter10 flat). */
    m = make_matrix(1, 0, 0, 1, 0, 0);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b27 pa, identity matrix, pen w20 miter10 flat", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    m = make_matrix(2, 0, 0, 1, 0, 0);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b28 pa, matrix 2 0 0 1 0 0, pen w20 miter10 flat", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    m = make_matrix(1, 0, 0, 3, 0, 0);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b29 pa, matrix 1 0 0 3 0 0, pen w20 miter10 flat", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    m = make_matrix(0, 1, -1, 0, 0, 0);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b30 pa, matrix 0 1 -1 0 0 0, pen w20 miter10 flat", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    m = make_matrix(1, 0, 0, 1, 10, 5);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b31 pa, matrix 1 0 0 1 10 5, pen w20 miter10 flat", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    m = make_matrix(1, 0, 1, 1, 0, 0);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b32 pa, matrix 1 0 1 1 0 0, pen w20 miter10 flat", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    m = make_matrix(2, 0, 0, 1, 0, 0);
    pen = make_pen(20, 10, LineCapNoAnchor, UnitWorld);
    row_bounds("b33 pa, matrix 2 0 0 1 0 0, pen w20 miter10 noanchor", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    m = make_matrix(2, 0, 0, 1, 0, 0);
    pen = make_pen(20, 10, LineCapFlat, UnitWorld);
    row_bounds("b34 pb, matrix 2 0 0 1 0 0, pen w20 miter10 flat", pb, 3, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    pen = make_pen(2, 10, LineCapNoAnchor, UnitWorld);
    row_bounds("b35 pa, pen w2 miter10 noanchor", pa, 2, NULL, pen);
    GdipDeletePen(pen);
    m = make_matrix(3, 0, 0, 1, 0, 0);
    pen = make_pen(20, 10, LineCapNoAnchor, UnitWorld);
    row_bounds("b36 pa, matrix 3 0 0 1 0 0, pen w20 miter10 noanchor", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    m = make_matrix(2, 0, 0, 1, 0, 0);
    pen = make_pen(2, 10, LineCapNoAnchor, UnitWorld);
    row_bounds("b37 pa, matrix 2 0 0 1 0 0, pen w2 miter10 noanchor", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    m = make_matrix(2, 0, 0, 1, 0, 0);
    pen = make_pen(0, 10, LineCapFlat, UnitWorld);
    row_bounds("b38 pa, matrix 2 0 0 1 0 0, pen w0 miter10 flat", pa, 2, m, pen);
    GdipDeletePen(pen);
    GdipDeleteMatrix(m);
    pen = make_pen(0.5f, 10, LineCapFlat, UnitWorld);
    row_bounds("b39 pa, pen w0.5 miter10 flat", pa, 2, NULL, pen);
    GdipDeletePen(pen);

    /* Arcs: one input at a time, rect (100,100,500,700) unless stated. */
    row_arc("a01 empty path, start 0 sweep 90", 100, 100, 500, 700, 0, 90);
    row_arc("a02 start 0 sweep 0", 100, 100, 500, 700, 0, 0);
    row_arc("a03 start 0 sweep 45", 100, 100, 500, 700, 0, 45);
    row_arc("a04 start 0 sweep 90 (again)", 100, 100, 500, 700, 0, 90);
    row_arc("a05 start 0 sweep 100", 100, 100, 500, 700, 0, 100);
    row_arc("a06 start 0 sweep 180", 100, 100, 500, 700, 0, 180);
    row_arc("a07 start 0 sweep 270", 100, 100, 500, 700, 0, 270);
    row_arc("a08 start 0 sweep 360", 100, 100, 500, 700, 0, 360);
    row_arc("a09 start 0 sweep 400", 100, 100, 500, 700, 0, 400);
    row_arc("a10 start 0 sweep -90", 100, 100, 500, 700, 0, -90);
    row_arc("a11 start 0 sweep -100", 100, 100, 500, 700, 0, -100);
    row_arc("a12 start 0 sweep -400", 100, 100, 500, 700, 0, -400);
    row_arc("a13 start -80 sweep 100", 100, 100, 500, 700, -80, 100);
    row_arc("a14 start 50 sweep -400", 100, 100, 500, 700, 50, -400);
    row_arc("a15 start 50 sweep 0", 100, 100, 500, 700, 50, 0);
    row_arc("a16 start 90 sweep 0", 100, 100, 500, 700, 90, 0);
    row_arc("a17 start 90 sweep 90", 100, 100, 500, 700, 90, 90);
    row_arc("a18 width -500 height 700 start 0 sweep 90", 100, 100, -500, 700, 0, 90);
    row_arc("a19 width 0 height 700 start 0 sweep 90", 100, 100, 0, 700, 0, 90);
    row_arc("a20 width 0 height 0 start 0 sweep 90", 100, 100, 0, 0, 0, 90);
    row_arc("a21 rect 0 0 1 1 start 0 sweep 90", 0, 0, 1, 1, 0, 90);
    row_arc("a28 start 0 sweep 359.9", 100, 100, 500, 700, 0, 359.9f);
    row_arc("a29 start 0 sweep -360", 100, 100, 500, 700, 0, -360);
    row_arc("a30 start 0 sweep 720", 100, 100, 500, 700, 0, 720);
    row_arc("a31 start 30 sweep 360", 100, 100, 500, 700, 30, 360);

    /* Arcs after earlier calls on the same path. */
    p = NULL;
    GdipCreatePath(FillModeAlternate, &p);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 0, 90);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 0, 100);
    s = GdipAddPathArc(p, 100, 100, 500, 700, -80, 100);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 80, -100);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 50, -400);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 50, 0);
    dump_path("a22 test sequence of six arcs, last status", s, p);
    GdipDeletePath(p);

    p = NULL;
    GdipCreatePath(FillModeAlternate, &p);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 0, 90);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 90, 90);
    dump_path("a23 arc 0 90 then arc 90 90, last status", s, p);
    GdipDeletePath(p);

    p = NULL;
    GdipCreatePath(FillModeAlternate, &p);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 0, 90);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 0, 0);
    dump_path("a24 arc 0 90 then arc 0 0, last status", s, p);
    GdipDeletePath(p);

    p = NULL;
    GdipCreatePath(FillModeAlternate, &p);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 0, 0);
    s = GdipAddPathArc(p, 100, 100, 500, 700, 0, 90);
    dump_path("a25 arc 0 0 then arc 0 90, last status", s, p);
    GdipDeletePath(p);

    /* A line, then the arc from the last point of arc_path2. */
    p = NULL;
    GdipCreatePath(FillModeAlternate, &p);
    GdipAddPathLine(p, 1.0f, 0.0f, 1.0f, 0.5f);
    s = GdipAddPathArc(p, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 90.0f);
    dump_path("a26 line (1,0)-(1,0.5), then arc 0 0 1 1 0 90, last status", s, p);
    GdipDeletePath(p);

    /* NULL path. */
    s = GdipAddPathArc(NULL, 100, 100, 500, 700, 0, 90);
    printf("GdipAddPathArc: a27 NULL path: status %d\n", (int)s);

    GdiplusShutdown(token);
    return 0;
}
