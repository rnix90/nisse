/* SPDX-License-Identifier: LGPL-2.1-or-later */

#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <stdio.h>
#include <string.h>

struct fmt_name
{
    const GUID *guid;
    const char *name;
};

static const struct fmt_name fmt_names[] =
{
    { &GUID_WICPixelFormat1bppIndexed,    "1bppIndexed" },
    { &GUID_WICPixelFormat2bppIndexed,    "2bppIndexed" },
    { &GUID_WICPixelFormat4bppIndexed,    "4bppIndexed" },
    { &GUID_WICPixelFormat8bppIndexed,    "8bppIndexed" },
    { &GUID_WICPixelFormatBlackWhite,     "BlackWhite" },
    { &GUID_WICPixelFormat2bppGray,       "2bppGray" },
    { &GUID_WICPixelFormat4bppGray,       "4bppGray" },
    { &GUID_WICPixelFormat8bppGray,       "8bppGray" },
    { &GUID_WICPixelFormat16bppGray,      "16bppGray" },
    { &GUID_WICPixelFormat8bppAlpha,      "8bppAlpha" },
    { &GUID_WICPixelFormat16bppBGR555,    "16bppBGR555" },
    { &GUID_WICPixelFormat16bppBGR565,    "16bppBGR565" },
    { &GUID_WICPixelFormat24bppBGR,       "24bppBGR" },
    { &GUID_WICPixelFormat24bppRGB,       "24bppRGB" },
    { &GUID_WICPixelFormat32bppBGR,       "32bppBGR" },
    { &GUID_WICPixelFormat32bppBGRA,      "32bppBGRA" },
    { &GUID_WICPixelFormat32bppGrayFloat, "32bppGrayFloat" },
    { &GUID_WICPixelFormat128bppRGBAFloat, "128bppRGBAFloat" },
};

static const char *fmt_str(REFGUID g)
{
    size_t i;

    for (i = 0; i < sizeof(fmt_names) / sizeof(fmt_names[0]); i++)
        if (IsEqualGUID(fmt_names[i].guid, g))
            return fmt_names[i].name;
    return "unlisted format";
}

static void row(const char *fn, const char *input, HRESULT hr, const char *outs)
{
    printf("%s: %s: 0x%08lX: %s\n", fn, input, (unsigned long)hr, outs);
}

/* Fill out with the format name and the first stride*2 bytes of the source. */
static void dump_px(IWICBitmapSource *s, UINT stride, char *out, size_t size)
{
    BYTE buf[64];
    WICRect rc = { 0, 0, 2, 2 };
    WICPixelFormatGUID g;
    HRESULT hr;
    UINT i;
    char tmp[4];

    memset(buf, 0, sizeof(buf));
    IWICBitmapSource_GetPixelFormat(s, &g);
    hr = IWICBitmapSource_CopyPixels(s, &rc, stride, sizeof(buf), buf);
    if (FAILED(hr))
    {
        sprintf(out, "format=%s copy=0x%08lX", fmt_str(&g), (unsigned long)hr);
        return;
    }
    sprintf(out, "format=%s bytes=", fmt_str(&g));
    for (i = 0; i < stride * 2; i++)
    {
        sprintf(tmp, "%02X", buf[i]);
        strcat(out, tmp);
    }
    (void)size;
}

static IWICFormatConverter *new_conv(HRESULT *hr)
{
    IWICFormatConverter *c = NULL;

    *hr = CoCreateInstance(&CLSID_WICDefaultFormatConverter, NULL, CLSCTX_INPROC_SERVER,
                           &IID_IWICFormatConverter, (void **)&c);
    return SUCCEEDED(*hr) ? c : NULL;
}

/* One CanConvert call on a new converter. */
static void can_row(REFWICPixelFormatGUID s, REFWICPixelFormatGUID d)
{
    IWICFormatConverter *c;
    HRESULT hr, hc;
    BOOL can = -1;
    char in[160], outs[80];

    sprintf(in, "%s -> %s", fmt_str(s), fmt_str(d));
    c = new_conv(&hc);
    if (!c)
    {
        row("CoCreateInstance(CLSID_WICDefaultFormatConverter)", in, hc, "none");
        return;
    }
    hr = IWICFormatConverter_CanConvert(c, s, d, &can);
    sprintf(outs, "can_convert=%d", (int)can);
    row("IWICFormatConverter::CanConvert", in, hr, outs);
    IWICFormatConverter_Release(c);
}

/* One WICConvertBitmapSource call; the result is read back. */
static void wic_row(REFWICPixelFormatGUID d, IWICBitmapSource *src, const char *in)
{
    IWICBitmapSource *out = NULL;
    HRESULT hr;
    char outs[200];
    UINT stride = 1;

    if (d == &GUID_WICPixelFormat8bppIndexed || d == &GUID_WICPixelFormat8bppGray)
        stride = 2;
    hr = WICConvertBitmapSource(d, src, &out);
    if (SUCCEEDED(hr) && out)
        dump_px(out, stride, outs, sizeof(outs));
    else
        strcpy(outs, "none");
    row("WICConvertBitmapSource", in, hr, outs);
    if (out)
        IWICBitmapSource_Release(out);
}

static IWICBitmapSource *make_src(IWICImagingFactory *f, REFWICPixelFormatGUID fmt, UINT stride,
                                  const BYTE *bits, UINT size)
{
    IWICBitmap *bmp = NULL;
    IWICBitmapSource *src = NULL;
    HRESULT hr;

    hr = IWICImagingFactory_CreateBitmapFromMemory(f, 2, 2, fmt, stride, size, (BYTE *)bits, &bmp);
    if (FAILED(hr))
        return NULL;
    IWICBitmap_QueryInterface(bmp, &IID_IWICBitmapSource, (void **)&src);
    IWICBitmap_Release(bmp);
    return src;
}

/* Cause A: converters to indexed and low-depth gray formats. */
struct pal_case
{
    const char *name;
    const GUID *dst;
    WICBitmapPaletteType type;
    int empty;
    UINT stride;
};

static void cause_a(IWICImagingFactory *f)
{
    static const BYTE px32[16] = { 0, 0, 255, 255,  0, 255, 0, 255,  255, 0, 0, 255,  255, 255, 255, 255 };
    static const BYTE px24[16] = { 0, 0, 255,  0, 255, 0,  0, 0,  255, 0, 0,  255, 255, 255,  0, 0 };
    static const GUID *a1_src[] =
    {
        &GUID_WICPixelFormat24bppRGB, &GUID_WICPixelFormat32bppBGRA, &GUID_WICPixelFormat8bppIndexed,
        &GUID_WICPixelFormat2bppIndexed, &GUID_WICPixelFormatBlackWhite, &GUID_WICPixelFormat128bppRGBAFloat,
        &GUID_WICPixelFormat1bppIndexed, &GUID_VendorMicrosoft,
    };
    static const GUID *a2_dst[] =
    {
        &GUID_WICPixelFormat2bppIndexed, &GUID_WICPixelFormat4bppIndexed, &GUID_WICPixelFormat8bppIndexed,
        &GUID_WICPixelFormatBlackWhite, &GUID_WICPixelFormat2bppGray, &GUID_WICPixelFormat16bppGray,
        &GUID_VendorMicrosoft,
    };
    static const struct pal_case pal_rows[] =
    {
        { "Custom, no palette", &GUID_WICPixelFormat1bppIndexed, WICBitmapPaletteTypeCustom, 0, 1 },
        { "Custom, empty palette", &GUID_WICPixelFormat1bppIndexed, WICBitmapPaletteTypeCustom, 1, 1 },
        { "MedianCut", &GUID_WICPixelFormat1bppIndexed, WICBitmapPaletteTypeMedianCut, 0, 1 },
        { "FixedBW", &GUID_WICPixelFormat1bppIndexed, WICBitmapPaletteTypeFixedBW, 0, 1 },
        { "FixedHalftone8", &GUID_WICPixelFormat1bppIndexed, WICBitmapPaletteTypeFixedHalftone8, 0, 1 },
        { "FixedGray4", &GUID_WICPixelFormat1bppIndexed, WICBitmapPaletteTypeFixedGray4, 0, 1 },
        { "FixedBW", &GUID_WICPixelFormat2bppIndexed, WICBitmapPaletteTypeFixedBW, 0, 1 },
        { "FixedGray4", &GUID_WICPixelFormat2bppIndexed, WICBitmapPaletteTypeFixedGray4, 0, 1 },
        { "FixedHalftone8", &GUID_WICPixelFormat2bppIndexed, WICBitmapPaletteTypeFixedHalftone8, 0, 1 },
        { "MedianCut", &GUID_WICPixelFormat2bppIndexed, WICBitmapPaletteTypeMedianCut, 0, 1 },
        { "FixedGray4", &GUID_WICPixelFormat4bppIndexed, WICBitmapPaletteTypeFixedGray4, 0, 1 },
        { "FixedGray16", &GUID_WICPixelFormat4bppIndexed, WICBitmapPaletteTypeFixedGray16, 0, 1 },
        { "FixedHalftone8", &GUID_WICPixelFormat4bppIndexed, WICBitmapPaletteTypeFixedHalftone8, 0, 1 },
        { "FixedHalftone27", &GUID_WICPixelFormat4bppIndexed, WICBitmapPaletteTypeFixedHalftone27, 0, 1 },
        { "FixedHalftone27", &GUID_WICPixelFormat8bppIndexed, WICBitmapPaletteTypeFixedHalftone27, 0, 2 },
        { "FixedHalftone256", &GUID_WICPixelFormat8bppIndexed, WICBitmapPaletteTypeFixedHalftone256, 0, 2 },
        { "FixedGray256", &GUID_WICPixelFormat8bppIndexed, WICBitmapPaletteTypeFixedGray256, 0, 2 },
    };
    IWICBitmapSource *src32, *src24;
    size_t i;

    src32 = make_src(f, &GUID_WICPixelFormat32bppBGRA, 8, px32, sizeof(px32));
    src24 = make_src(f, &GUID_WICPixelFormat24bppRGB, 8, px24, sizeof(px24));
    if (!src32 || !src24)
    {
        printf("source bitmap: failed\n");
        return;
    }

    /* A1: source format moves, destination 1bppIndexed. */
    for (i = 0; i < sizeof(a1_src) / sizeof(a1_src[0]); i++)
        can_row(a1_src[i], &GUID_WICPixelFormat1bppIndexed);

    /* A2: destination format moves, source 24bppRGB. */
    for (i = 0; i < sizeof(a2_dst) / sizeof(a2_dst[0]); i++)
        can_row(&GUID_WICPixelFormat24bppRGB, a2_dst[i]);

    /* A3: WICConvertBitmapSource with indexed destinations. */
    wic_row(&GUID_WICPixelFormat1bppIndexed, src24, "24bppRGB -> 1bppIndexed");
    wic_row(&GUID_WICPixelFormat2bppIndexed, src24, "24bppRGB -> 2bppIndexed");
    wic_row(&GUID_WICPixelFormat4bppIndexed, src24, "24bppRGB -> 4bppIndexed");
    wic_row(&GUID_WICPixelFormat8bppIndexed, src24, "24bppRGB -> 8bppIndexed");

    /* A4: IWICFormatConverter::Initialize to indexed formats, palette type moves. */
    for (i = 0; i < sizeof(pal_rows) / sizeof(pal_rows[0]); i++)
    {
        IWICFormatConverter *c;
        IWICPalette *p = NULL;
        HRESULT hr, hc;
        char in[160], outs[240];

        sprintf(in, "32bppBGRA -> %s, %s", fmt_str(pal_rows[i].dst), pal_rows[i].name);
        c = new_conv(&hc);
        if (!c)
        {
            row("CoCreateInstance(CLSID_WICDefaultFormatConverter)", in, hc, "none");
            continue;
        }
        if (pal_rows[i].empty)
            IWICImagingFactory_CreatePalette(f, &p);
        hr = IWICFormatConverter_Initialize(c, src32, pal_rows[i].dst, WICBitmapDitherTypeNone, p,
                                            0.0, pal_rows[i].type);
        if (SUCCEEDED(hr))
            dump_px((IWICBitmapSource *)c, pal_rows[i].stride, outs, sizeof(outs));
        else
            strcpy(outs, "none");
        row("IWICFormatConverter::Initialize", in, hr, outs);
        if (p)
            IWICPalette_Release(p);
        IWICFormatConverter_Release(c);
    }

    IWICBitmapSource_Release(src32);
    IWICBitmapSource_Release(src24);
}

static const char *state_names[] =
{
    "fresh", "initialized", "size 2x2", "format 8bppIndexed"
};

static const char *pal_names[] =
{
    "no palette", "empty palette", "FixedBW", "FixedHalftone8"
};

/* Cause B: frame encoder SetPalette, with the state left by earlier calls, then the saved data. */
static void enc_row(IWICImagingFactory *f, REFCLSID clsid, const char *enc, const char *ext,
                    int state, int pal, IWICBitmapSource *src)
{
    char in[200], outs[400], pre[160], cp[32], step[40];
    IStream *ms = NULL;
    IWICBitmapEncoder *enc_obj = NULL;
    IWICBitmapFrameEncode *frame = NULL;
    IWICPalette *pp = NULL, *dp = NULL;
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *df = NULL;
    WICPixelFormatGUID fmt, gf;
    LARGE_INTEGER zero;
    HRESULT hr, hs, hw = E_FAIL, hc = E_FAIL, hd = E_FAIL, hf = E_FAIL, hcp = E_FAIL;
    UINT colors = 0;

    sprintf(in, "%s %s, state %s, palette %s", enc, ext, state_names[state], pal_names[pal]);
    strcpy(step, "CreateStreamOnHGlobal");
    hr = CreateStreamOnHGlobal(NULL, TRUE, &ms);
    if (SUCCEEDED(hr))
    {
        strcpy(step, "CoCreateInstance(encoder)");
        hr = CoCreateInstance(clsid, NULL, CLSCTX_INPROC_SERVER, &IID_IWICBitmapEncoder,
                              (void **)&enc_obj);
    }
    if (SUCCEEDED(hr))
    {
        strcpy(step, "IWICBitmapEncoder::Initialize");
        hr = IWICBitmapEncoder_Initialize(enc_obj, ms, WICBitmapEncoderNoCache);
    }
    if (SUCCEEDED(hr))
    {
        strcpy(step, "IWICBitmapEncoder::CreateNewFrame");
        hr = IWICBitmapEncoder_CreateNewFrame(enc_obj, &frame, NULL);
    }
    if (FAILED(hr))
    {
        sprintf(outs, "setup=%s 0x%08lX", step, (unsigned long)hr);
        row("IWICBitmapEncoder::CreateNewFrame", in, hr, outs);
        goto cleanup;
    }

    strcpy(pre, "");
    if (state >= 1)
    {
        hr = IWICBitmapFrameEncode_Initialize(frame, NULL);
        sprintf(pre + strlen(pre), "init=0x%08lX ", (unsigned long)hr);
    }
    if (state >= 2)
    {
        hr = IWICBitmapFrameEncode_SetSize(frame, 2, 2);
        sprintf(pre + strlen(pre), "size=0x%08lX ", (unsigned long)hr);
    }
    if (state >= 3)
    {
        fmt = GUID_WICPixelFormat8bppIndexed;
        hr = IWICBitmapFrameEncode_SetPixelFormat(frame, &fmt);
        sprintf(pre + strlen(pre), "format=0x%08lX ", (unsigned long)hr);
    }

    IWICImagingFactory_CreatePalette(f, &pp);
    if (pal == 2)
        IWICPalette_InitializePredefined(pp, WICBitmapPaletteTypeFixedBW, FALSE);
    else if (pal == 3)
        IWICPalette_InitializePredefined(pp, WICBitmapPaletteTypeFixedHalftone8, FALSE);
    hs = IWICBitmapFrameEncode_SetPalette(frame, pal == 0 ? NULL : pp);

    hw = IWICBitmapFrameEncode_WriteSource(frame, src, NULL);
    if (SUCCEEDED(hw))
    {
        hc = IWICBitmapFrameEncode_Commit(frame);
        if (SUCCEEDED(hc))
            hc = IWICBitmapEncoder_Commit(enc_obj);
    }

    IWICBitmapFrameEncode_Release(frame);
    frame = NULL;
    IWICBitmapEncoder_Release(enc_obj);
    enc_obj = NULL;

    /* Load the saved data again from the start of the same stream. */
    zero.QuadPart = 0;
    IStream_Seek(ms, zero, STREAM_SEEK_SET, NULL);
    hd = IWICImagingFactory_CreateDecoderFromStream(f, ms, NULL, WICDecodeMetadataCacheOnLoad, &dec);
    if (SUCCEEDED(hd))
        hf = IWICBitmapDecoder_GetFrame(dec, 0, &df);
    if (SUCCEEDED(hf))
    {
        IWICImagingFactory_CreatePalette(f, &dp);
        hcp = IWICBitmapFrameDecode_CopyPalette(df, dp);
        if (SUCCEEDED(hcp))
            IWICPalette_GetColorCount(dp, &colors);
        IWICBitmapFrameDecode_GetPixelFormat(df, &gf);
    }

    if (SUCCEEDED(hw))
        sprintf(cp, "0x%08lX", (unsigned long)hc);
    else
        strcpy(cp, "skipped");
    sprintf(outs, "%swrite=0x%08lX commit=%s decode=0x%08lX", pre, (unsigned long)hw, cp,
            (unsigned long)hd);
    if (SUCCEEDED(hf))
        sprintf(outs + strlen(outs), " frame=0x%08lX", (unsigned long)hf);
    if (SUCCEEDED(hf) && SUCCEEDED(hcp))
        sprintf(outs + strlen(outs), " colors=%u format=%s", colors, fmt_str(&gf));
    else if (SUCCEEDED(hf))
        sprintf(outs + strlen(outs), " copy_palette=0x%08lX format=%s", (unsigned long)hcp,
                fmt_str(&gf));
    row("IWICBitmapFrameEncode::SetPalette", in, hs, outs);

cleanup:
    if (df)
        IWICBitmapFrameDecode_Release(df);
    if (dp)
        IWICPalette_Release(dp);
    if (dec)
        IWICBitmapDecoder_Release(dec);
    if (frame)
        IWICBitmapFrameEncode_Release(frame);
    if (enc_obj)
        IWICBitmapEncoder_Release(enc_obj);
    if (pp)
        IWICPalette_Release(pp);
    if (ms)
        IStream_Release(ms);
}

static void cause_b(IWICImagingFactory *f)
{
    static const BYTE px32[16] = { 0, 0, 255, 255,  0, 255, 0, 255,  255, 0, 0, 255,  255, 255, 255, 255 };
    IWICBitmapSource *src;
    int s, p;

    src = make_src(f, &GUID_WICPixelFormat32bppBGRA, 8, px32, sizeof(px32));
    if (!src)
    {
        printf("source bitmap: failed\n");
        return;
    }

    for (s = 0; s < 4; s++)
        for (p = 0; p < 4; p++)
            enc_row(f, &CLSID_WICBmpEncoder, "BMP", "bmp", s, p, src);
    for (p = 0; p < 4; p++)
        enc_row(f, &CLSID_WICPngEncoder, "PNG", "png", 3, p, src);
    enc_row(f, &CLSID_WICPngEncoder, "PNG", "png", 1, 1, src);
    enc_row(f, &CLSID_WICPngEncoder, "PNG", "png", 1, 2, src);

    IWICBitmapSource_Release(src);
}

int main(void)
{
    IWICImagingFactory *f = NULL;
    HRESULT hr;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);
    hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                          &IID_IWICImagingFactory, (void **)&f);
    if (FAILED(hr))
    {
        row("CoCreateInstance(CLSID_WICImagingFactory)", "factory", hr, "none");
        CoUninitialize();
        return 0;
    }

    cause_a(f);
    cause_b(f);

    IWICImagingFactory_Release(f);
    CoUninitialize();
    return 0;
}
