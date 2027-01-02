/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

/* Operation codes for the table rows */
enum
{
    OP_CLEAR = 1, OP_FILL_RECT, OP_FILL_RECT_HATCH, OP_FILL_RECTS, OP_DRAW_RECT,
    OP_FILL_ELLIPSE, OP_DRAW_ELLIPSE, OP_DRAW_LINE, OP_FILL_POLYGON, OP_DRAW_POLYGON,
    OP_DRAW_PATH, OP_FILL_PATH, OP_DRAW_IMAGE_BMP, OP_DRAW_IMAGE_META, OP_FILL_REGION,
    OP_DRAW_ARC, OP_SCALE_FILL, OP_PAIR, OP_NONE
};

/* Argument tables: each row moves one index */
static const int rect_args[4][4] = {
    {10, 10, 20, 20}, {10, 10, 0, 20}, {10, 10, -20, 20}, {-50, -50, 20, 20}
};
static const ARGB clear_args[3] = { 0xffffff00, 0x00000000, 0x80ff0000 };
static const REAL pen_args[4] = { 0.0f, 1.0f, 10.0f, -1.0f };
static const REAL scale_args[2] = { 2.0f, 0.0f };
static const REAL arc_args[2] = { 90.0f, 0.0f };
static const int poly_counts[2] = { 3, 2 };
static const GpPoint tri_pts[3] = { {10, 10}, {60, 10}, {10, 60} };
static const GpRect fill_rects[2] = { {10, 10, 20, 20}, {40, 40, 10, 10} };

/* Pairs of operations run one after the other on the same graphics */
static const struct { int a; int aarg; int b; int barg; } pair_args[7] = {
    { OP_FILL_RECT, 0, OP_FILL_RECT, 0 },
    { OP_DRAW_RECT, 1, OP_DRAW_RECT, 1 },
    { OP_CLEAR, 0, OP_FILL_RECT, 0 },
    { OP_FILL_RECT, 0, OP_CLEAR, 0 },
    { OP_DRAW_RECT, 1, OP_FILL_RECT, 0 },
    { OP_FILL_RECT, 1, OP_FILL_RECT, 0 },
    { OP_FILL_RECT, 0, OP_FILL_RECT, 1 }
};

static GpStatus draw_op(int op, int arg, GpGraphics *g);

static GpStatus op_fill_rect(GpGraphics *g, int arg)
{
    GpSolidFill *sf = NULL;
    GpStatus st;
    const int *r = rect_args[arg];

    st = GdipCreateSolidFill(0xff0000ff, &sf);
    if (st != Ok)
        return st;
    st = GdipFillRectangleI(g, (GpBrush *)sf, r[0], r[1], r[2], r[3]);
    GdipDeleteBrush((GpBrush *)sf);
    return st;
}

static GpStatus op_fill_rect_hatch(GpGraphics *g)
{
    GpHatch *hb = NULL;
    GpStatus st;
    const int *r = rect_args[0];

    st = GdipCreateHatchBrush(HatchStyleForwardDiagonal, 0xff0000ff, 0xff00ff00, &hb);
    if (st != Ok)
        return st;
    st = GdipFillRectangleI(g, (GpBrush *)hb, r[0], r[1], r[2], r[3]);
    GdipDeleteBrush((GpBrush *)hb);
    return st;
}

static GpStatus op_fill_rects(GpGraphics *g, int arg)
{
    GpSolidFill *sf = NULL;
    GpStatus st;

    st = GdipCreateSolidFill(0xff0000ff, &sf);
    if (st != Ok)
        return st;
    st = GdipFillRectanglesI(g, (GpBrush *)sf, fill_rects, arg == 0 ? 1 : 2);
    GdipDeleteBrush((GpBrush *)sf);
    return st;
}

static GpStatus op_draw_rect(GpGraphics *g, int arg)
{
    GpPen *pen = NULL;
    GpStatus st;
    const int *r = rect_args[0];

    st = GdipCreatePen1(0xffff00ff, pen_args[arg], UnitPixel, &pen);
    if (st != Ok)
        return st;
    st = GdipDrawRectangleI(g, pen, r[0], r[1], r[2], r[3]);
    GdipDeletePen(pen);
    return st;
}

static GpStatus op_fill_ellipse(GpGraphics *g, int arg)
{
    GpSolidFill *sf = NULL;
    GpStatus st;
    const int *r = rect_args[arg];

    st = GdipCreateSolidFill(0xff0000ff, &sf);
    if (st != Ok)
        return st;
    st = GdipFillEllipseI(g, (GpBrush *)sf, r[0], r[1], r[2], r[3]);
    GdipDeleteBrush((GpBrush *)sf);
    return st;
}

static GpStatus op_draw_ellipse(GpGraphics *g, int arg)
{
    GpPen *pen = NULL;
    GpStatus st;
    const int *r = rect_args[0];

    st = GdipCreatePen1(0xffff00ff, pen_args[arg], UnitPixel, &pen);
    if (st != Ok)
        return st;
    st = GdipDrawEllipseI(g, pen, r[0], r[1], r[2], r[3]);
    GdipDeletePen(pen);
    return st;
}

static GpStatus op_draw_line(GpGraphics *g, int arg)
{
    GpPen *pen = NULL;
    GpStatus st;

    st = GdipCreatePen1(0xffff00ff, pen_args[arg], UnitPixel, &pen);
    if (st != Ok)
        return st;
    st = GdipDrawLineI(g, pen, 10, 10, 60, 60);
    GdipDeletePen(pen);
    return st;
}

static GpStatus op_fill_polygon(GpGraphics *g, int arg)
{
    GpSolidFill *sf = NULL;
    GpStatus st;

    st = GdipCreateSolidFill(0xff0000ff, &sf);
    if (st != Ok)
        return st;
    st = GdipFillPolygonI(g, (GpBrush *)sf, tri_pts, poly_counts[arg], FillModeAlternate);
    GdipDeleteBrush((GpBrush *)sf);
    return st;
}

static GpStatus op_draw_polygon(GpGraphics *g, int arg)
{
    GpPen *pen = NULL;
    GpStatus st;

    st = GdipCreatePen1(0xffff00ff, 1.0f, UnitPixel, &pen);
    if (st != Ok)
        return st;
    st = GdipDrawPolygonI(g, pen, tri_pts, poly_counts[arg]);
    GdipDeletePen(pen);
    return st;
}

/* Path 0 is a triangle, path 1 is empty */
static GpStatus make_path(int kind, GpPath **out)
{
    GpStatus st;

    st = GdipCreatePath(FillModeAlternate, out);
    if (st != Ok || kind == 1)
        return st;
    st = GdipAddPathLine(*out, 10.0f, 10.0f, 60.0f, 10.0f);
    if (st == Ok)
        st = GdipAddPathLine(*out, 60.0f, 10.0f, 10.0f, 60.0f);
    if (st == Ok)
        st = GdipAddPathLine(*out, 10.0f, 60.0f, 10.0f, 10.0f);
    return st;
}

static GpStatus op_draw_path(GpGraphics *g, int arg)
{
    GpPath *path = NULL;
    GpPen *pen = NULL;
    GpStatus st;

    st = make_path(arg, &path);
    if (st != Ok)
        return st;
    st = GdipCreatePen1(0xffff00ff, 1.0f, UnitPixel, &pen);
    if (st == Ok)
    {
        st = GdipDrawPath(g, pen, path);
        GdipDeletePen(pen);
    }
    GdipDeletePath(path);
    return st;
}

static GpStatus op_fill_path(GpGraphics *g, int arg)
{
    GpPath *path = NULL;
    GpSolidFill *sf = NULL;
    GpStatus st;

    st = make_path(arg, &path);
    if (st != Ok)
        return st;
    st = GdipCreateSolidFill(0xff0000ff, &sf);
    if (st == Ok)
    {
        st = GdipFillPath(g, (GpBrush *)sf, path);
        GdipDeleteBrush((GpBrush *)sf);
    }
    GdipDeletePath(path);
    return st;
}

static GpStatus op_draw_image_bmp(GpGraphics *g)
{
    GpBitmap *bmp = NULL;
    GpStatus st;
    const int *r = rect_args[0];

    st = GdipCreateBitmapFromScan0(30, 30, 0, PixelFormat32bppRGB, NULL, &bmp);
    if (st != Ok)
        return st;
    st = GdipDrawImageRectI(g, (GpImage *)bmp, r[0], r[1], r[2], r[3]);
    GdipDisposeImage((GpImage *)bmp);
    return st;
}

/* Draws a small EMF+ only metafile filled with one rectangle */
static GpStatus op_draw_image_meta(GpGraphics *g)
{
    HDC dc;
    GpRectF frame = { 0.0f, 0.0f, 50.0f, 50.0f };
    GpMetafile *inner = NULL;
    GpGraphics *ig = NULL;
    GpSolidFill *sf = NULL;
    GpStatus st;
    const int *r = rect_args[0];

    dc = CreateCompatibleDC(0);
    st = GdipRecordMetafile(dc, EmfTypeEmfPlusOnly, &frame, MetafileFrameUnitPixel, L"winetest", &inner);
    if (st == Ok)
        st = GdipGetImageGraphicsContext((GpImage *)inner, &ig);
    if (st == Ok)
    {
        st = GdipCreateSolidFill(0xff00ff00, &sf);
        if (st == Ok)
        {
            st = GdipFillRectangleI(ig, (GpBrush *)sf, 0, 0, 50, 50);
            GdipDeleteBrush((GpBrush *)sf);
        }
    }
    if (ig)
        GdipDeleteGraphics(ig);
    if (st == Ok)
        st = GdipDrawImageRectI(g, (GpImage *)inner, r[0], r[1], r[2], r[3]);
    if (inner)
        GdipDisposeImage((GpImage *)inner);
    DeleteDC(dc);
    return st;
}

static GpStatus op_fill_region(GpGraphics *g)
{
    GpRegion *region = NULL;
    GpSolidFill *sf = NULL;
    GpRectF rf = { 10.0f, 10.0f, 20.0f, 20.0f };
    GpStatus st;

    st = GdipCreateRegionRect(&rf, &region);
    if (st != Ok)
        return st;
    st = GdipCreateSolidFill(0xff0000ff, &sf);
    if (st == Ok)
    {
        st = GdipFillRegion(g, (GpBrush *)sf, region);
        GdipDeleteBrush((GpBrush *)sf);
    }
    GdipDeleteRegion(region);
    return st;
}

static GpStatus op_draw_arc(GpGraphics *g, int arg)
{
    GpPen *pen = NULL;
    GpStatus st;
    const int *r = rect_args[0];

    st = GdipCreatePen1(0xffff00ff, 1.0f, UnitPixel, &pen);
    if (st != Ok)
        return st;
    st = GdipDrawArcI(g, pen, r[0], r[1], r[2], r[3], 0.0f, arc_args[arg]);
    GdipDeletePen(pen);
    return st;
}

static GpStatus op_scale_fill(GpGraphics *g, int arg)
{
    GpSolidFill *sf = NULL;
    GpStatus st;
    const int *r = rect_args[0];

    st = GdipScaleWorldTransform(g, scale_args[arg], scale_args[arg], MatrixOrderPrepend);
    if (st != Ok)
        return st;
    st = GdipCreateSolidFill(0xff0000ff, &sf);
    if (st == Ok)
    {
        st = GdipFillRectangleI(g, (GpBrush *)sf, r[0], r[1], r[2], r[3]);
        GdipDeleteBrush((GpBrush *)sf);
    }
    GdipResetWorldTransform(g);
    return st;
}

static GpStatus draw_op(int op, int arg, GpGraphics *g)
{
    switch (op)
    {
    case OP_CLEAR:           return GdipGraphicsClear(g, clear_args[arg]);
    case OP_FILL_RECT:       return op_fill_rect(g, arg);
    case OP_FILL_RECT_HATCH: return op_fill_rect_hatch(g);
    case OP_FILL_RECTS:      return op_fill_rects(g, arg);
    case OP_DRAW_RECT:       return op_draw_rect(g, arg);
    case OP_FILL_ELLIPSE:    return op_fill_ellipse(g, arg);
    case OP_DRAW_ELLIPSE:    return op_draw_ellipse(g, arg);
    case OP_DRAW_LINE:       return op_draw_line(g, arg);
    case OP_FILL_POLYGON:    return op_fill_polygon(g, arg);
    case OP_DRAW_POLYGON:    return op_draw_polygon(g, arg);
    case OP_DRAW_PATH:       return op_draw_path(g, arg);
    case OP_FILL_PATH:       return op_fill_path(g, arg);
    case OP_DRAW_IMAGE_BMP:  return op_draw_image_bmp(g);
    case OP_DRAW_IMAGE_META: return op_draw_image_meta(g);
    case OP_FILL_REGION:     return op_fill_region(g);
    case OP_DRAW_ARC:        return op_draw_arc(g, arg);
    case OP_SCALE_FILL:      return op_scale_fill(g, arg);
    case OP_NONE:            return Ok;
    case OP_PAIR:
    {
        GpStatus st = draw_op(pair_args[arg].a, pair_args[arg].aarg, g);
        if (st == Ok)
            st = draw_op(pair_args[arg].b, pair_args[arg].barg, g);
        return st;
    }
    default:
        return InvalidParameter;
    }
}

/* Appends text to the output buffer if it fits */
static void append(char *out, const char *s)
{
    if (strlen(out) + strlen(s) + 1 < 1024)
        strcat(out, s);
}

/* Lists the record types of the EMF: GDI records as Gnn, EMF+ records as Ennnn */
static int CALLBACK enum_proc(HDC hdc, HANDLETABLE *table, const ENHMETARECORD *rec, int objs, LPARAM data)
{
    char *out = (char *)data;
    char tmp[32];
    const BYTE *d;
    DWORD off, total;

    (void)hdc;
    (void)table;
    (void)objs;

    if (rec->iType == EMR_HEADER)
        return 1;

    d = (const BYTE *)&rec->dParm[1];
    if (rec->iType == EMR_GDICOMMENT && rec->dParm[0] >= 4 && memcmp(d, "EMF+", 4) == 0)
    {
        const BYTE *p = d + 4;
        total = rec->dParm[0] - 4;
        off = 0;
        while (off + 12 <= total)
        {
            WORD type;
            DWORD size;

            memcpy(&type, p + off, 2);
            memcpy(&size, p + off + 4, 4);
            if (size < 12 || size > total - off)
                break;
            sprintf(tmp, " E%04lx", (unsigned long)type);
            append(out, tmp);
            off += size;
        }
    }
    else
    {
        sprintf(tmp, " G%02lx", (unsigned long)rec->iType);
        append(out, tmp);
    }
    return 1;
}

/* Records one metafile with one operation and prints its answers */
static void row(const char *name, const char *input, EmfType type, int op, int arg)
{
    HDC dc;
    GpMetafile *mf = NULL;
    GpGraphics *g = NULL;
    GpStatus st, st_get, st_hemf;
    GpRectF frame = { 0.0f, 0.0f, 100.0f, 100.0f };
    HENHMETAFILE hemf = NULL;
    char seq[1024];

    seq[0] = 0;
    dc = CreateCompatibleDC(0);
    st = GdipRecordMetafile(dc, type, &frame, MetafileFrameUnitPixel, L"winetest", &mf);
    if (st != Ok)
    {
        printf("%s: %s: record %d\n", name, input, st);
        DeleteDC(dc);
        return;
    }
    st_get = GdipGetImageGraphicsContext((GpImage *)mf, &g);
    if (st_get != Ok)
    {
        printf("%s: %s: graphics %d\n", name, input, st_get);
        GdipDisposeImage((GpImage *)mf);
        DeleteDC(dc);
        return;
    }
    st = draw_op(op, arg, g);
    GdipDeleteGraphics(g);

    st_hemf = GdipGetHemfFromMetafile(mf, &hemf);
    if (st_hemf == Ok)
        EnumEnhMetaFile(NULL, hemf, enum_proc, seq, NULL);

    printf("%s: %s: draw %d: hemf %d:%s\n", name, input, st, st_hemf, seq);

    if (hemf)
        DeleteEnhMetaFile(hemf);
    GdipDisposeImage((GpImage *)mf);
    DeleteDC(dc);
}

/* Cause A: EMF+ only metafiles, GDI+ draw calls, and the GDI records written after them */
static void cause_a(void)
{
    const EmfType t = EmfTypeEmfPlusOnly;

    row("GdipGraphicsClear", "color=ffffff00", t, OP_CLEAR, 0);
    row("GdipGraphicsClear", "color=00000000", t, OP_CLEAR, 1);
    row("GdipGraphicsClear", "color=80ff0000", t, OP_CLEAR, 2);
    row("GdipFillRectangleI", "solid rect=10,10,20,20", t, OP_FILL_RECT, 0);
    row("GdipFillRectangleI", "solid rect=10,10,0,20", t, OP_FILL_RECT, 1);
    row("GdipFillRectangleI", "solid rect=10,10,-20,20", t, OP_FILL_RECT, 2);
    row("GdipFillRectangleI", "solid rect=-50,-50,20,20", t, OP_FILL_RECT, 3);
    row("GdipFillRectangleI", "hatch rect=10,10,20,20", t, OP_FILL_RECT_HATCH, 0);
    row("GdipFillRectanglesI", "solid count=1", t, OP_FILL_RECTS, 0);
    row("GdipDrawRectangleI", "pen width=0.0 rect=10,10,20,20", t, OP_DRAW_RECT, 0);
    row("GdipDrawRectangleI", "pen width=1.0 rect=10,10,20,20", t, OP_DRAW_RECT, 1);
    row("GdipDrawRectangleI", "pen width=10.0 rect=10,10,20,20", t, OP_DRAW_RECT, 2);
    row("GdipFillEllipseI", "solid rect=10,10,20,20", t, OP_FILL_ELLIPSE, 0);
    row("GdipFillEllipseI", "solid rect=10,10,0,20", t, OP_FILL_ELLIPSE, 1);
    row("GdipDrawEllipseI", "pen width=1.0 rect=10,10,20,20", t, OP_DRAW_ELLIPSE, 1);
    row("GdipDrawLineI", "pen width=1.0 from=10,10 to=60,60", t, OP_DRAW_LINE, 1);
    row("GdipDrawLineI", "pen width=10.0 from=10,10 to=60,60", t, OP_DRAW_LINE, 2);
    row("GdipFillPolygonI", "solid points=3", t, OP_FILL_POLYGON, 0);
    row("GdipFillPolygonI", "solid points=2", t, OP_FILL_POLYGON, 1);
    row("GdipDrawPolygonI", "pen width=1.0 points=3", t, OP_DRAW_POLYGON, 0);
    row("GdipDrawPolygonI", "pen width=1.0 points=2", t, OP_DRAW_POLYGON, 1);
    row("GdipDrawPath", "pen width=1.0 path=triangle", t, OP_DRAW_PATH, 0);
    row("GdipDrawPath", "pen width=1.0 path=empty", t, OP_DRAW_PATH, 1);
    row("GdipFillPath", "solid path=triangle", t, OP_FILL_PATH, 0);
    row("GdipFillPath", "solid path=empty", t, OP_FILL_PATH, 1);
    row("GdipDrawImageRectI", "bitmap 30x30 rect=10,10,20,20", t, OP_DRAW_IMAGE_BMP, 0);
    row("GdipDrawImageRectI", "metafile 50x50 rect=10,10,20,20", t, OP_DRAW_IMAGE_META, 0);
    row("GdipFillRegion", "solid region=10,10,20,20", t, OP_FILL_REGION, 0);
    row("GdipDrawArcI", "pen width=1.0 rect=10,10,20,20 sweep=90", t, OP_DRAW_ARC, 0);
    row("GdipDrawArcI", "pen width=1.0 rect=10,10,20,20 sweep=0", t, OP_DRAW_ARC, 1);
    row("GdipScaleWorldTransform", "scale=2.0 then solid rect=10,10,20,20", t, OP_SCALE_FILL, 0);
    row("GdipScaleWorldTransform", "scale=0.0 then solid rect=10,10,20,20", t, OP_SCALE_FILL, 1);
    row("pair GdipFillRectangleI", "first solid rect=10,10,20,20; second the same", t, OP_PAIR, 0);
    row("pair GdipDrawRectangleI", "first pen width=1.0; second the same", t, OP_PAIR, 1);
    row("pair GdipGraphicsClear", "first color=ffffff00; second GdipFillRectangleI", t, OP_PAIR, 2);
    row("pair GdipFillRectangleI", "first GdipFillRectangleI; second GdipGraphicsClear", t, OP_PAIR, 3);
    row("pair GdipDrawRectangleI", "first pen width=1.0; second GdipFillRectangleI", t, OP_PAIR, 4);
    row("pair GdipFillRectangleI", "first solid rect=10,10,0,20; second solid rect=10,10,20,20", t, OP_PAIR, 5);
    row("pair GdipFillRectangleI", "first solid rect=10,10,20,20; second solid rect=10,10,0,20", t, OP_PAIR, 6);
    row("no call", "record only, no drawing", t, OP_NONE, 0);
}

/* Cause B: EMF only metafiles, the same GDI+ draw calls, status and records */
static void cause_b(void)
{
    const EmfType t = EmfTypeEmfOnly;

    row("GdipGraphicsClear", "color=ffffff00", t, OP_CLEAR, 0);
    row("GdipFillRectangleI", "solid rect=10,10,20,20", t, OP_FILL_RECT, 0);
    row("GdipFillRectangleI", "solid rect=10,10,0,20", t, OP_FILL_RECT, 1);
    row("GdipDrawRectangleI", "pen width=1.0 rect=10,10,20,20", t, OP_DRAW_RECT, 1);
    row("GdipFillEllipseI", "solid rect=10,10,20,20", t, OP_FILL_ELLIPSE, 0);
    row("GdipDrawLineI", "pen width=1.0 from=10,10 to=60,60", t, OP_DRAW_LINE, 1);
    row("GdipFillPolygonI", "solid points=3", t, OP_FILL_POLYGON, 0);
    row("GdipDrawPath", "pen width=1.0 path=triangle", t, OP_DRAW_PATH, 0);
    row("GdipFillPath", "solid path=triangle", t, OP_FILL_PATH, 0);
    row("GdipDrawImageRectI", "bitmap 30x30 rect=10,10,20,20", t, OP_DRAW_IMAGE_BMP, 0);
    row("GdipDrawImageRectI", "metafile 50x50 rect=10,10,20,20", t, OP_DRAW_IMAGE_META, 0);
    row("GdipFillRegion", "solid region=10,10,20,20", t, OP_FILL_REGION, 0);
    row("GdipDrawArcI", "pen width=1.0 rect=10,10,20,20 sweep=90", t, OP_DRAW_ARC, 0);
    row("GdipScaleWorldTransform", "scale=2.0 then solid rect=10,10,20,20", t, OP_SCALE_FILL, 0);
    row("pair GdipFillRectangleI", "first solid rect=10,10,20,20; second the same", t, OP_PAIR, 0);
    row("pair GdipGraphicsClear", "first color=ffffff00; second GdipFillRectangleI", t, OP_PAIR, 2);
}

int main(void)
{
    GdiplusStartupInput in;
    ULONG_PTR token = 0;
    GpStatus st;

    setvbuf(stdout, NULL, _IONBF, 0);

    memset(&in, 0, sizeof(in));
    in.GdiplusVersion = 1;
    st = GdiplusStartup(&token, &in, NULL);
    if (st != Ok)
    {
        printf("GdiplusStartup: %d\n", st);
        return 1;
    }

    printf("cause A: EMF+ only metafile, GDI+ draw calls, status and records\n");
    cause_a();
    printf("cause B: EMF only metafile, GDI+ draw calls, status and records\n");
    cause_b();

    GdiplusShutdown(token);
    return 0;
}
