/* SPDX-License-Identifier: LGPL-2.1-or-later */

#define COBJMACROS
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <ks.h>
#include <ksmedia.h>
#include <amvideo.h>
#include <dvdmedia.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>

static const GUID null_guid = {0};

static void print_guid(const GUID *g)
{
    if (IsEqualGUID(g, &null_guid))
        printf("GUID_NULL");
    else if (IsEqualGUID(g, &MFMediaType_Video))
        printf("MFMediaType_Video");
    else if (IsEqualGUID(g, &MFVideoFormat_RGB32))
        printf("MFVideoFormat_RGB32");
    else if (IsEqualGUID(g, &MFVideoFormat_NV12))
        printf("MFVideoFormat_NV12");
    else
        printf("{%08lx-%04x-%04x-%02x%02x%02x%02x%02x%02x%02x%02x}", (unsigned long)g->Data1,
                g->Data2, g->Data3, g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3],
                g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
}

/* An attribute that is not set prints nothing; any other error prints its code. */
static void put_missing(const char *name, HRESULT hr)
{
    if (hr != MF_E_ATTRIBUTENOTFOUND)
        printf(" %s=err%#lx", name, (unsigned long)hr);
}

static void put_guid(IMFAttributes *a, const char *name, const GUID *key)
{
    GUID g;
    HRESULT hr = IMFAttributes_GetGUID(a, key, &g);

    if (hr == S_OK)
    {
        printf(" %s=", name);
        print_guid(&g);
    }
    else
        put_missing(name, hr);
}

static void put_u32(IMFAttributes *a, const char *name, const GUID *key, int is_signed)
{
    UINT32 v = 0;
    HRESULT hr = IMFAttributes_GetUINT32(a, key, &v);

    if (hr == S_OK)
    {
        if (is_signed)
            printf(" %s=%d", name, (int)v);
        else
            printf(" %s=%u", name, (unsigned int)v);
    }
    else
        put_missing(name, hr);
}

static void put_u64(IMFAttributes *a, const char *name, const GUID *key)
{
    UINT64 v = 0;
    HRESULT hr = IMFAttributes_GetUINT64(a, key, &v);

    if (hr == S_OK)
        printf(" %s=%lu:%lu", name, (unsigned long)(UINT32)(v >> 32), (unsigned long)(UINT32)v);
    else
        put_missing(name, hr);
}

static void put_blob(IMFAttributes *a, const char *name, const GUID *key)
{
    unsigned char buf[64];
    UINT32 size = 0, i;
    HRESULT hr = IMFAttributes_GetBlob(a, key, buf, sizeof(buf), &size);

    if (hr == S_OK)
    {
        printf(" %s=%u:", name, (unsigned int)size);
        for (i = 0; i < size; ++i)
            printf("%02x", buf[i]);
    }
    else
        put_missing(name, hr);
}

/* Prints a fixed, ordered set of attributes of a media type. */
static void dump_attrs(IMFAttributes *a)
{
    UINT32 count = 0;

    IMFAttributes_GetCount(a, &count);
    printf(" count=%u", (unsigned int)count);
    put_guid(a, "major", &MF_MT_MAJOR_TYPE);
    put_guid(a, "sub", &MF_MT_SUBTYPE);
    put_u64(a, "frame", &MF_MT_FRAME_SIZE);
    put_u64(a, "par", &MF_MT_PIXEL_ASPECT_RATIO);
    put_u32(a, "interlace", &MF_MT_INTERLACE_MODE, 0);
    put_u32(a, "drm", &MF_MT_DRM_FLAGS, 0);
    put_u32(a, "samplesize", &MF_MT_SAMPLE_SIZE, 0);
    put_u32(a, "stride", &MF_MT_DEFAULT_STRIDE, 1);
    put_u32(a, "fixed", &MF_MT_FIXED_SIZE_SAMPLES, 0);
    put_u32(a, "indep", &MF_MT_ALL_SAMPLES_INDEPENDENT, 0);
    put_u32(a, "bitrate", &MF_MT_AVG_BITRATE, 0);
    put_u32(a, "biterr", &MF_MT_AVG_BIT_ERROR_RATE, 0);
    put_u64(a, "rate", &MF_MT_FRAME_RATE);
    put_u32(a, "panscan", &MF_MT_PAN_SCAN_ENABLED, 0);
    put_u32(a, "yuv", &MF_MT_YUV_MATRIX, 0);
    put_u32(a, "pad", &MF_MT_PAD_CONTROL_FLAGS, 0);
    put_u32(a, "range", &MF_MT_VIDEO_NOMINAL_RANGE, 0);
    put_u32(a, "transfer", &MF_MT_TRANSFER_FUNCTION, 0);
    put_u32(a, "primaries", &MF_MT_VIDEO_PRIMARIES, 0);
    put_u32(a, "lighting", &MF_MT_VIDEO_LIGHTING, 0);
    put_u32(a, "siting", &MF_MT_VIDEO_CHROMA_SITING, 0);
    put_blob(a, "mindisp", &MF_MT_MINIMUM_DISPLAY_APERTURE);
    put_blob(a, "geo", &MF_MT_GEOMETRIC_APERTURE);
    put_blob(a, "pan", &MF_MT_PAN_SCAN_APERTURE);
    put_blob(a, "palette", &MF_MT_PALETTE);
    put_blob(a, "userdata", &MF_MT_USER_DATA);
}

/* Inputs of MFInitMediaTypeFromVideoInfoHeader and ...Header2. */
struct vin
{
    int v2;
    DWORD bi_size;
    DWORD cb;
    const GUID *sub;
    LONG w;
    LONG h;
    DWORD bits;
    DWORD comp;
    DWORD size_image;
    DWORD bitrate;
    DWORD bit_error;
    LONGLONG avg;
    RECT src;
    RECT tgt;
    DWORD interlace;
    DWORD control;
    DWORD copy;
    DWORD pax;
    DWORD pay;
};

static void vin_base(struct vin *in, int v2)
{
    memset(in, 0, sizeof(*in));
    in->v2 = v2;
    in->bi_size = sizeof(BITMAPINFOHEADER);
    in->cb = v2 ? sizeof(VIDEOINFOHEADER2) : sizeof(VIDEOINFOHEADER);
    in->sub = &null_guid;
    in->w = 16;
    in->h = 32;
    in->bits = 32;
    in->comp = BI_RGB;
}

static HRESULT vin_call(IMFMediaType *mt, const struct vin *in)
{
    union
    {
        VIDEOINFOHEADER v1;
        VIDEOINFOHEADER2 v2;
        unsigned char raw[256];
    } u;

    memset(&u, 0, sizeof(u));
    if (in->v2)
    {
        u.v2.bmiHeader.biSize = in->bi_size;
        u.v2.bmiHeader.biWidth = in->w;
        u.v2.bmiHeader.biHeight = in->h;
        u.v2.bmiHeader.biPlanes = 1;
        u.v2.bmiHeader.biBitCount = (WORD)in->bits;
        u.v2.bmiHeader.biCompression = in->comp;
        u.v2.bmiHeader.biSizeImage = in->size_image;
        u.v2.rcSource = in->src;
        u.v2.rcTarget = in->tgt;
        u.v2.dwBitRate = in->bitrate;
        u.v2.dwBitErrorRate = in->bit_error;
        u.v2.AvgTimePerFrame = in->avg;
        u.v2.dwInterlaceFlags = in->interlace;
        u.v2.dwCopyProtectFlags = in->copy;
        u.v2.dwPictAspectRatioX = in->pax;
        u.v2.dwPictAspectRatioY = in->pay;
        u.v2.dwControlFlags = in->control;
        return MFInitMediaTypeFromVideoInfoHeader2(mt, &u.v2, in->cb, in->sub);
    }

    u.v1.bmiHeader.biSize = in->bi_size;
    u.v1.bmiHeader.biWidth = in->w;
    u.v1.bmiHeader.biHeight = in->h;
    u.v1.bmiHeader.biPlanes = 1;
    u.v1.bmiHeader.biBitCount = (WORD)in->bits;
    u.v1.bmiHeader.biCompression = in->comp;
    u.v1.bmiHeader.biSizeImage = in->size_image;
    u.v1.rcSource = in->src;
    u.v1.rcTarget = in->tgt;
    u.v1.dwBitRate = in->bitrate;
    u.v1.dwBitErrorRate = in->bit_error;
    u.v1.AvgTimePerFrame = in->avg;
    return MFInitMediaTypeFromVideoInfoHeader(mt, &u.v1, in->cb, in->sub);
}

static void vin_row(const char *label, const struct vin *in)
{
    IMFMediaType *mt = NULL;
    HRESULT hr = MFCreateMediaType(&mt);

    if (FAILED(hr))
    {
        printf("MFCreateMediaType: %s: hr %#lx\n", label, (unsigned long)hr);
        return;
    }
    hr = vin_call(mt, in);
    printf("%s: %s: hr %#lx", in->v2 ? "MFInitMediaTypeFromVideoInfoHeader2"
            : "MFInitMediaTypeFromVideoInfoHeader", label, (unsigned long)hr);
    dump_attrs((IMFAttributes *)mt);
    printf("\n");
    IMFMediaType_Release(mt);
}

/* Two calls on one media type; the second one's inputs are in "second". */
static void vin_seq(const char *label, const struct vin *first, const struct vin *second)
{
    IMFMediaType *mt = NULL;
    HRESULT hr1, hr2;

    if (FAILED(MFCreateMediaType(&mt)))
    {
        printf("MFCreateMediaType: %s\n", label);
        return;
    }
    hr1 = vin_call(mt, first);
    hr2 = vin_call(mt, second);
    printf("%s: %s: hr %#lx then %#lx", second->v2 ? "MFInitMediaTypeFromVideoInfoHeader2"
            : "MFInitMediaTypeFromVideoInfoHeader", label, (unsigned long)hr1, (unsigned long)hr2);
    dump_attrs((IMFAttributes *)mt);
    printf("\n");
    IMFMediaType_Release(mt);
}

/* Cause 1: size parameter against bmiHeader.biSize and the subtype argument. */
static void cause1(int v2)
{
    struct vin in, good, bad;
    unsigned sz = v2 ? sizeof(VIDEOINFOHEADER2) : sizeof(VIDEOINFOHEADER);
    unsigned cbs[5], bis[6], i;
    char lb[96];

    cbs[0] = 0;
    cbs[1] = sz - 1;
    cbs[2] = sz;
    cbs[3] = sz + 1;
    cbs[4] = sz + 8;
    bis[0] = 0;
    bis[1] = 1;
    bis[2] = 39;
    bis[3] = 40;
    bis[4] = 41;
    bis[5] = 48;

    for (i = 0; i < 5; ++i)
    {
        vin_base(&in, v2);
        in.cb = cbs[i];
        sprintf(lb, "cbBufSize=%u biSize=40 subtype=GUID_NULL", cbs[i]);
        vin_row(lb, &in);
    }

    for (i = 0; i < 6; ++i)
    {
        vin_base(&in, v2);
        in.bi_size = bis[i];
        sprintf(lb, "cbBufSize=%u biSize=%u subtype=GUID_NULL", (unsigned)in.cb, bis[i]);
        vin_row(lb, &in);
    }

    for (i = 0; i < 4; ++i)
    {
        vin_base(&in, v2);
        in.cb = (i < 2) ? sz - 1 : sz;
        in.bi_size = (i % 2) ? 41 : 39;
        sprintf(lb, "cbBufSize=%u biSize=%u subtype=GUID_NULL", (unsigned)in.cb, (unsigned)in.bi_size);
        vin_row(lb, &in);
    }

    vin_base(&in, v2);
    in.sub = NULL;
    sprintf(lb, "cbBufSize=%u biSize=40 subtype=NULL", sz);
    vin_row(lb, &in);

    vin_base(&in, v2);
    in.sub = &MFVideoFormat_RGB32;
    sprintf(lb, "cbBufSize=%u biSize=40 subtype=RGB32", sz);
    vin_row(lb, &in);

    vin_base(&good, v2);
    vin_base(&bad, v2);
    bad.cb = sz - 1;
    sprintf(lb, "valid then cbBufSize=%u", sz - 1);
    vin_seq(lb, &good, &bad);
    sprintf(lb, "cbBufSize=%u then valid", sz - 1);
    vin_seq(lb, &bad, &good);
}

#define VROW(lbl, set) do { vin_base(&in, v2); set; vin_row(lbl, &in); } while (0)

/* Cause 2: which attributes come from which fields. */
static void cause2(int v2)
{
    struct vin in;
    RECT src = {1, 2, 4, 7}, tgt = {3, 2, 12, 9};

    if (!v2)
    {
        VROW("base", (void)0);
        VROW("biWidth=0", (in.w = 0));
        VROW("biWidth=-16", (in.w = -16));
        VROW("biHeight=0", (in.h = 0));
        VROW("biHeight=-32", (in.h = -32));
        VROW("biWidth=0 biHeight=0", (in.w = 0, in.h = 0));
        VROW("biBitCount=0", (in.bits = 0));
        VROW("biBitCount=24", (in.bits = 24));
        VROW("biCompression=BI_BITFIELDS", (in.comp = BI_BITFIELDS));
        VROW("biCompression=YUY2", (in.comp = 0x32595559));
        VROW("biSizeImage=12345", (in.size_image = 12345));
        VROW("dwBitRate=678910", (in.bitrate = 678910));
        VROW("dwBitErrorRate=11121314", (in.bit_error = 11121314));
        VROW("AvgTimePerFrame=1151617", (in.avg = 1151617));
        VROW("AvgTimePerFrame=333333", (in.avg = 333333));
        VROW("rcSource=1,2,4,7", (in.src = src));
        VROW("rcTarget=3,2,12,9", (in.tgt = tgt));
        VROW("rcSource and rcTarget", (in.src = src, in.tgt = tgt));
        VROW("all fields set", (in.bitrate = 678910, in.bit_error = 11121314,
                in.avg = 1151617, in.size_image = 12345, in.src = src, in.tgt = tgt));
        VROW("biWidth=0 biHeight=0 biBitCount=0", (in.w = 0, in.h = 0, in.bits = 0));
        return;
    }

    VROW("base", (void)0);
    VROW("biWidth=0", (in.w = 0));
    VROW("biHeight=-32", (in.h = -32));
    VROW("biWidth=0 biHeight=0", (in.w = 0, in.h = 0));
    VROW("rcSource=1,2,4,7", (in.src = src));
    VROW("rcTarget=3,2,12,9", (in.tgt = tgt));
    VROW("dwBitRate=678910", (in.bitrate = 678910));
    VROW("dwInterlaceFlags=1", (in.interlace = 1));
    VROW("dwInterlaceFlags=2", (in.interlace = 2));
    VROW("dwInterlaceFlags=4", (in.interlace = 4));
    VROW("dwInterlaceFlags=0x20", (in.interlace = 0x20));
    VROW("dwInterlaceFlags=0x40", (in.interlace = 0x40));
    VROW("dwPictAspectRatioX=123", (in.pax = 123));
    VROW("dwPictAspectRatioX=3 dwPictAspectRatioY=2", (in.pax = 3, in.pay = 2));
    VROW("dwPictAspectRatioY=456", (in.pay = 456));
    VROW("dwControlFlags=1", (in.control = 1));
    VROW("dwControlFlags=0x8000", (in.control = 0x8000));
    VROW("dwCopyProtectFlags=1", (in.copy = 1));
    VROW("all v2 fields set", (in.bitrate = 678910, in.avg = 1151617, in.interlace = 2,
            in.pax = 3, in.pay = 2, in.control = 1, in.copy = 1));
}

/* Cause 3: subtype NULL gives an implicit RGB format from biBitCount. */
static void cause3(void)
{
    struct vin in;
    char lb[96];
    unsigned i;

    for (i = 0; i <= 33; ++i)
    {
        vin_base(&in, 0);
        in.sub = NULL;
        in.bits = i;
        sprintf(lb, "biBitCount=%u subtype=NULL", i);
        vin_row(lb, &in);
    }

    vin_base(&in, 0);
    in.sub = &null_guid;
    in.bits = 32;
    vin_row("biBitCount=32 subtype=GUID_NULL", &in);

    vin_base(&in, 1);
    in.sub = NULL;
    in.bits = 8;
    vin_row("biBitCount=8 subtype=NULL", &in);

    vin_base(&in, 1);
    in.sub = NULL;
    in.bits = 32;
    vin_row("biBitCount=32 subtype=NULL", &in);
}

/* Inputs of MFCreateVideoMediaTypeFromVideoInfoHeader. */
struct cs4
{
    DWORD bi_size;
    DWORD cb;
    LONG w;
    LONG h;
    DWORD bits;
    DWORD size_image;
    DWORD pax;
    DWORD pay;
    DWORD interlace;
    ULONGLONG flags;
    const GUID *sub;
};

static void cs4_base(struct cs4 *in)
{
    memset(in, 0, sizeof(*in));
    in->bi_size = sizeof(BITMAPINFOHEADER);
    in->cb = sizeof(KS_VIDEOINFOHEADER);
    in->w = 16;
    in->h = 32;
    in->bits = 32;
    in->pax = 3;
    in->pay = 2;
    in->interlace = MFVideoInterlace_Progressive;
    in->flags = MFVideoFlag_AnalogProtected;
    in->sub = NULL;
}

static void cs4_row(const char *label, const struct cs4 *in)
{
    union
    {
        KS_VIDEOINFOHEADER kv;
        unsigned char raw[256];
    } u;
    IMFVideoMediaType *vm = NULL;
    HRESULT hr;

    memset(&u, 0, sizeof(u));
    u.kv.bmiHeader.biSize = in->bi_size;
    u.kv.bmiHeader.biWidth = in->w;
    u.kv.bmiHeader.biHeight = in->h;
    u.kv.bmiHeader.biPlanes = 1;
    u.kv.bmiHeader.biBitCount = (WORD)in->bits;
    u.kv.bmiHeader.biSizeImage = in->size_image;
    hr = MFCreateVideoMediaTypeFromVideoInfoHeader(&u.kv, in->cb, in->pax, in->pay,
            (MFVideoInterlaceMode)in->interlace, in->flags, in->sub, &vm);
    printf("MFCreateVideoMediaTypeFromVideoInfoHeader: %s: hr %#lx out=%s", label,
            (unsigned long)hr, vm ? "set" : "null");
    if (vm)
    {
        dump_attrs((IMFAttributes *)vm);
        IMFVideoMediaType_Release(vm);
    }
    printf("\n");
}

/* Cause 4: MFCreateVideoMediaTypeFromVideoInfoHeader, argument checks and attributes. */
static void cause4(void)
{
    struct cs4 in;
    unsigned sz = sizeof(KS_VIDEOINFOHEADER);
    unsigned cbs[4], bis[5], ils[5], i;
    DWORD flag_list[3];
    DWORD pars[4][2];
    char lb[96];

    cbs[0] = 0;
    cbs[1] = sz - 1;
    cbs[2] = sz;
    cbs[3] = sz + 1;
    bis[0] = 0;
    bis[1] = 1;
    bis[2] = 39;
    bis[3] = 40;
    bis[4] = 41;
    ils[0] = 0;
    ils[1] = 2;
    ils[2] = 3;
    ils[3] = 7;
    ils[4] = 8;
    flag_list[0] = 0;
    flag_list[1] = (DWORD)MFVideoFlag_AnalogProtected;
    flag_list[2] = 2;
    pars[0][0] = 3;
    pars[0][1] = 2;
    pars[1][0] = 0;
    pars[1][1] = 0;
    pars[2][0] = 1;
    pars[2][1] = 0;
    pars[3][0] = 1;
    pars[3][1] = 1;

    for (i = 0; i < 4; ++i)
    {
        cs4_base(&in);
        in.cb = cbs[i];
        sprintf(lb, "cbHeader=%u biSize=40 subtype=NULL", (unsigned)cbs[i]);
        cs4_row(lb, &in);
    }

    for (i = 0; i < 5; ++i)
    {
        cs4_base(&in);
        in.bi_size = bis[i];
        sprintf(lb, "cbHeader=%u biSize=%u subtype=NULL", sz, (unsigned)bis[i]);
        cs4_row(lb, &in);
    }

    for (i = 0; i < 5; ++i)
    {
        cs4_base(&in);
        in.interlace = ils[i];
        sprintf(lb, "interlace=%u", (unsigned)ils[i]);
        cs4_row(lb, &in);
    }

    for (i = 0; i < 3; ++i)
    {
        cs4_base(&in);
        in.flags = flag_list[i];
        sprintf(lb, "flags=%u", (unsigned)flag_list[i]);
        cs4_row(lb, &in);
    }

    for (i = 0; i < 4; ++i)
    {
        cs4_base(&in);
        in.pax = pars[i][0];
        in.pay = pars[i][1];
        sprintf(lb, "pixelAspectRatio=%u:%u", (unsigned)pars[i][0], (unsigned)pars[i][1]);
        cs4_row(lb, &in);
    }

    cs4_base(&in);
    in.sub = &null_guid;
    cs4_row("subtype=GUID_NULL", &in);

    cs4_base(&in);
    in.sub = &MFVideoFormat_RGB32;
    cs4_row("subtype=RGB32", &in);

    cs4_base(&in);
    in.h = -32;
    cs4_row("biHeight=-32", &in);

    cs4_base(&in);
    in.w = 0;
    cs4_row("biWidth=0", &in);

    cs4_base(&in);
    in.bits = 24;
    cs4_row("biBitCount=24", &in);

    cs4_base(&in);
    in.bits = 0;
    cs4_row("biBitCount=0", &in);

    cs4_base(&in);
    in.size_image = 12345;
    cs4_row("biSizeImage=12345", &in);

    cs4_base(&in);
    in.cb = sz - 1;
    in.bi_size = 39;
    cs4_row("cbHeader=87 biSize=39", &in);

    cs4_base(&in);
    in.pax = 0;
    in.pay = 0;
    in.flags = 0;
    cs4_row("pixelAspectRatio=0:0 flags=0", &in);
}

/* Probes: AvgTimePerFrame values, rcSource shapes and biSize values beyond 40. */
static void probes(void)
{
    struct vin in;
    char lb[96];
    LONGLONG avgs[] = {1, 100000, 166667, 333333, 400000, 416667, 417083, 500000, 1000000,
            2000000, 3333333, 10000000, 20000000, -1000000};
    RECT srcs[5];
    DWORD bis[4];
    unsigned i;

    srcs[0].left = 1; srcs[0].top = 2; srcs[0].right = 1; srcs[0].bottom = 2;
    srcs[1].left = 1; srcs[1].top = 2; srcs[1].right = 4; srcs[1].bottom = 2;
    srcs[2].left = 1; srcs[2].top = 2; srcs[2].right = 1; srcs[2].bottom = 7;
    srcs[3].left = 0; srcs[3].top = 0; srcs[3].right = 4; srcs[3].bottom = 7;
    srcs[4].left = -2; srcs[4].top = -3; srcs[4].right = 4; srcs[4].bottom = 7;
    bis[0] = 42;
    bis[1] = 64;
    bis[2] = 0x80000028;
    bis[3] = 0xffffffff;

    for (i = 0; i < sizeof(avgs) / sizeof(avgs[0]); ++i)
    {
        vin_base(&in, 0);
        in.avg = avgs[i];
        sprintf(lb, "AvgTimePerFrame=%ld", (long)avgs[i]);
        vin_row(lb, &in);
    }
    for (i = 0; i < 5; ++i)
    {
        vin_base(&in, 0);
        in.src = srcs[i];
        sprintf(lb, "rcSource=%ld,%ld,%ld,%ld", (long)srcs[i].left, (long)srcs[i].top,
                (long)srcs[i].right, (long)srcs[i].bottom);
        vin_row(lb, &in);
    }
    for (i = 0; i < 4; ++i)
    {
        vin_base(&in, 0);
        in.bi_size = bis[i];
        sprintf(lb, "biSize=%u", (unsigned)bis[i]);
        vin_row(lb, &in);
    }
}

/* Probes: interlace bits, picture aspect ratio, color matrix bits, standard frame rates. */
static void probes2(void)
{
    struct vin in;
    char lb[96];
    DWORD ils[16] = {0, 1, 2, 3, 4, 5, 8, 0x10, 0x40, 0x41, 0x80, 0x81, 0xc0, 0xc1, 0x42, 0x43};
    DWORD ctl[8];
    LONGLONG rates[6];
    unsigned i;

    ctl[0] = 0x40;
    ctl[1] = 0x41;
    ctl[2] = 0x40 | (1 << 15);
    ctl[3] = 0x40 | (2 << 15);
    ctl[4] = 0x40 | (3 << 15);
    ctl[5] = 0x40 | (4 << 15);
    ctl[6] = 0x40 | (5 << 15);
    ctl[7] = 0x40 | (6 << 15);
    rates[0] = 333667;
    rates[1] = 200200;
    rates[2] = 166833;
    rates[3] = 208333;
    rates[4] = 33333;
    rates[5] = 416833;

    for (i = 0; i < 16; ++i)
    {
        vin_base(&in, 1);
        in.interlace = ils[i];
        sprintf(lb, "dwInterlaceFlags=%#x", (unsigned)ils[i]);
        vin_row(lb, &in);
    }

    vin_base(&in, 1);
    in.pax = 123;
    in.pay = 456;
    vin_row("dwPictAspectRatioX=123 dwPictAspectRatioY=456", &in);

    vin_base(&in, 1);
    in.pax = 4;
    in.pay = 3;
    vin_row("dwPictAspectRatioX=4 dwPictAspectRatioY=3", &in);

    vin_base(&in, 1);
    in.pax = 16;
    in.pay = 9;
    vin_row("dwPictAspectRatioX=16 dwPictAspectRatioY=9", &in);

    vin_base(&in, 1);
    in.pax = 3;
    in.pay = 2;
    in.w = 32;
    in.h = 16;
    vin_row("biWidth=32 biHeight=16 dwPictAspectRatioX=3 dwPictAspectRatioY=2", &in);

    vin_base(&in, 1);
    in.pax = 1;
    in.pay = 1;
    vin_row("dwPictAspectRatioX=1 dwPictAspectRatioY=1", &in);

    for (i = 0; i < 8; ++i)
    {
        vin_base(&in, 1);
        in.control = ctl[i];
        sprintf(lb, "dwControlFlags=%#x", (unsigned)ctl[i]);
        vin_row(lb, &in);
    }

    for (i = 0; i < 6; ++i)
    {
        vin_base(&in, 0);
        in.avg = rates[i];
        sprintf(lb, "AvgTimePerFrame=%ld", (long)rates[i]);
        vin_row(lb, &in);
    }

    vin_base(&in, 0);
    in.sub = NULL;
    in.h = -32;
    vin_row("biHeight=-32 subtype=NULL", &in);

    vin_base(&in, 0);
    in.src.left = 4;
    in.src.top = 2;
    in.src.right = 1;
    in.src.bottom = 7;
    vin_row("rcSource=4,2,1,7", &in);
}

/* Probes: interlace bit combinations and the color information bit of dwControlFlags. */
static void probes3(void)
{
    struct vin in;
    char lb[96];
    DWORD ils[8] = {0x07, 0x85, 0x45, 0xc5, 0x83, 0x0b, 0x21, 0x25};
    DWORD ctl[10] = {0x80, 0x80 | (1 << 15), 0x80 | (2 << 15), 0x80 | (3 << 15),
            0x80 | (4 << 15), 0x80 | (2 << 15) | (2 << 12), 0x80 | (2 << 15) | (1 << 12),
            0x40 | (2 << 15), 0x8000, 0x80 | (2 << 15) | (3 << 12)};
    unsigned i;

    for (i = 0; i < 8; ++i)
    {
        vin_base(&in, 1);
        in.interlace = ils[i];
        sprintf(lb, "dwInterlaceFlags=%#x", (unsigned)ils[i]);
        vin_row(lb, &in);
    }
    for (i = 0; i < 10; ++i)
    {
        vin_base(&in, 1);
        in.control = ctl[i];
        sprintf(lb, "dwControlFlags=%#x", (unsigned)ctl[i]);
        vin_row(lb, &in);
    }
}

int main(void)
{
    HRESULT hr;

    setvbuf(stdout, NULL, _IONBF, 0);
    hr = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    printf("MFStartup: hr %#lx\n", (unsigned long)hr);

    /* Cause 1: sizes. */
    cause1(0);
    cause1(1);
    /* Cause 2: frame, rate, sample size, bit rate and aperture attributes. */
    cause2(0);
    probes();
    probes2();
    /* Cause 3: VIDEOINFOHEADER2 interlace, aspect ratio and color bits. */
    cause2(1);
    probes3();
    /* Cause 4: implicit RGB subtype from biBitCount. */
    cause3();
    /* Cause 5: MFCreateVideoMediaTypeFromVideoInfoHeader. */
    cause4();

    MFShutdown();
    return 0;
}
