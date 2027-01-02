/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* ImageList_Write and ImageList_Read of 32-bit alpha images, ImageList_Replace
 * of an alpha image by a non-alpha one, and ImageList_AddMasked with
 * CLR_DEFAULT on a 32-bit image with alpha, in comctl32 v5 and v6. */

#define COBJMACROS
#define CONST_VTABLE
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <objbase.h>
#include <commctrl.h>
#include <initguid.h>
#include <commoncontrols.h>

#if defined(__i386__)
#define ARCH "x86"
#elif defined(__aarch64__) || defined(__arm64ec__)
#define ARCH "arm64"
#elif defined(__x86_64__)
#define ARCH "amd64"
#elif defined(__arm__)
#define ARCH "arm"
#else
#define ARCH "none"
#endif

#define MANIFEST_NAME "r6_imagelist_b_cc6.manifest"

static const char manifest[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\n"
    "  <assemblyIdentity\n"
    "      type=\"win32\"\n"
    "      name=\"R6B.ImageList.Rules\"\n"
    "      version=\"1.0.0.0\"\n"
    "      processorArchitecture=\"" ARCH "\"\n"
    "  />\n"
    "<dependency>\n"
    "  <dependentAssembly>\n"
    "    <assemblyIdentity\n"
    "        type=\"win32\"\n"
    "        name=\"microsoft.windows.common-controls\"\n"
    "        version=\"6.0.0.0\"\n"
    "        processorArchitecture=\"" ARCH "\"\n"
    "        publicKeyToken=\"6595b64144ccf1df\"\n"
    "        language=\"*\"\n"
    "    />\n"
    "</dependentAssembly>\n"
    "</dependency>\n"
    "</assembly>\n";

typedef HIMAGELIST (WINAPI *create_fn)(int, int, UINT, int, int);
typedef BOOL (WINAPI *destroy_fn)(HIMAGELIST);
typedef int (WINAPI *addmasked_fn)(HIMAGELIST, HBITMAP, COLORREF);
typedef int (WINAPI *add_fn)(HIMAGELIST, HBITMAP, HBITMAP);
typedef BOOL (WINAPI *replace_fn)(HIMAGELIST, int, HBITMAP, HBITMAP);
typedef BOOL (WINAPI *getinfo_fn)(HIMAGELIST, int, IMAGEINFO *);
typedef BOOL (WINAPI *draw_fn)(HIMAGELIST, int, HDC, int, int, UINT);
typedef BOOL (WINAPI *write_fn)(HIMAGELIST, IStream *);
typedef HIMAGELIST (WINAPI *read_fn)(IStream *);
typedef HRESULT (WINAPI *qi_fn)(HIMAGELIST, REFIID, void **);

struct api
{
    const char *name;
    create_fn create;
    destroy_fn destroy;
    addmasked_fn addmasked;
    add_fn add;
    replace_fn replace;
    getinfo_fn getinfo;
    draw_fn draw;
    write_fn write;
    read_fn read;
    qi_fn qi;           /* v6 only: IImageList2 flags */
};

static ULONG_PTR cookie;
static HANDLE ctx_handle = INVALID_HANDLE_VALUE;

static BOOL load_api(struct api *a, HMODULE mod)
{
    a->create = (create_fn)GetProcAddress(mod, "ImageList_Create");
    a->destroy = (destroy_fn)GetProcAddress(mod, "ImageList_Destroy");
    a->addmasked = (addmasked_fn)GetProcAddress(mod, "ImageList_AddMasked");
    a->add = (add_fn)GetProcAddress(mod, "ImageList_Add");
    a->replace = (replace_fn)GetProcAddress(mod, "ImageList_Replace");
    a->getinfo = (getinfo_fn)GetProcAddress(mod, "ImageList_GetImageInfo");
    a->draw = (draw_fn)GetProcAddress(mod, "ImageList_Draw");
    a->write = (write_fn)GetProcAddress(mod, "ImageList_Write");
    a->read = (read_fn)GetProcAddress(mod, "ImageList_Read");
    return a->create && a->destroy && a->addmasked && a->add && a->replace &&
           a->getinfo && a->draw && a->write && a->read;
}

/* Write the v6 manifest, activate it and keep it active until deactivate. */
static BOOL activate_v6(void)
{
    ACTCTXA ctx;
    DWORD written;
    HANDLE file;

    file = CreateFileA(MANIFEST_NAME, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    WriteFile(file, manifest, sizeof(manifest) - 1, &written, NULL);
    CloseHandle(file);

    memset(&ctx, 0, sizeof(ctx));
    ctx.cbSize = sizeof(ctx);
    ctx.lpSource = MANIFEST_NAME;
    ctx_handle = CreateActCtxA(&ctx);
    DeleteFileA(MANIFEST_NAME);
    if (ctx_handle == INVALID_HANDLE_VALUE)
        return FALSE;
    return ActivateActCtx(ctx_handle, &cookie);
}

static void deactivate_v6(void)
{
    if (ctx_handle != INVALID_HANDLE_VALUE)
    {
        DeactivateActCtx(0, cookie);
        ReleaseActCtx(ctx_handle);
        ctx_handle = INVALID_HANDLE_VALUE;
    }
}

/* A 2x1 32-bit top-down bitmap with the two given pixels. */
static HBITMAP make_bitmap(UINT32 p0, UINT32 p1)
{
    BITMAPINFO bi;
    UINT32 *buffer = NULL;
    HBITMAP hbm;

    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = 2;
    bi.bmiHeader.biHeight = -1;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    hbm = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)&buffer, NULL, 0);
    if (hbm && buffer)
    {
        buffer[0] = p0;
        buffer[1] = p1;
    }
    return hbm;
}

/* Read the two pixels of a bitmap as 32-bit top-down values. */
static void read_bitmap(HBITMAP hbm, UINT32 out[2])
{
    BITMAPINFO bi;
    HDC hdc;

    out[0] = out[1] = 0xFFFFFFFF;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = 2;
    bi.bmiHeader.biHeight = -1;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    hdc = CreateCompatibleDC(NULL);
    if (hbm && GetDIBits(hdc, hbm, 0, 1, out, &bi, DIB_RGB_COLORS) != 1)
        out[0] = out[1] = 0xFFFFFFFF;
    DeleteDC(hdc);
}

/* The stored strip of image 0 (hbmImage). */
static void stored_bits(const struct api *a, HIMAGELIST himl, UINT32 out[2])
{
    IMAGEINFO info;

    memset(&info, 0, sizeof(info));
    if (!a->getinfo(himl, 0, &info))
    {
        out[0] = out[1] = 0xFFFFFFFF;
        return;
    }
    read_bitmap(info.hbmImage, out);
}

/* Draw image 0 in the given style onto a zeroed 32-bit DIB and read it back. */
static void drawn_bits(const struct api *a, HIMAGELIST himl, UINT style, UINT32 out[2])
{
    BITMAPINFO bi;
    HBITMAP dib;
    HGDIOBJ old;
    void *bits = NULL;
    HDC hdc;

    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = 2;
    bi.bmiHeader.biHeight = -1;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    hdc = CreateCompatibleDC(NULL);
    dib = CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!dib || !bits)
    {
        out[0] = out[1] = 0xFFFFFFFF;
        DeleteDC(hdc);
        return;
    }
    memset(bits, 0, 8);
    old = SelectObject(hdc, dib);
    a->draw(himl, 0, hdc, 0, 0, style);
    memcpy(out, bits, 8);
    SelectObject(hdc, old);
    DeleteObject(dib);
    DeleteDC(hdc);
}

/* IImageList2::GetItemFlags of image 0 (v6 only). */
static void item_flags(const struct api *a, HIMAGELIST himl, HRESULT *hr, DWORD *flags)
{
    IImageList2 *iface = NULL;

    *flags = 0;
    *hr = a->qi(himl, &IID_IImageList2, (void **)&iface);
    if (SUCCEEDED(*hr))
    {
        *hr = IImageList2_GetItemFlags(iface, 0, flags);
        IImageList2_Release(iface);
    }
}

/* Make a 32-bit image list of one 2x1 image with the given pixels and a clear mask. */
static HIMAGELIST make_list(const struct api *a, UINT32 p0, UINT32 p1)
{
    BYTE mask[4] = {0, 0, 0, 0};
    HBITMAP hbm, hbm_mask;
    HIMAGELIST himl;

    himl = a->create(2, 1, ILC_COLOR32 | ILC_MASK, 0, 15);
    hbm = make_bitmap(p0, p1);
    hbm_mask = CreateBitmap(2, 1, 1, 1, mask);
    a->add(himl, hbm, hbm_mask);
    DeleteObject(hbm);
    DeleteObject(hbm_mask);
    return himl;
}

static const char *same_text(const UINT32 x[2], const UINT32 y[2])
{
    return (x[0] == y[0] && x[1] == y[1]) ? "same" : "changed";
}

/* Save a list to a memory stream and load it again; the stored strip must survive. */
static void row_round_trip(const struct api *a, UINT32 p0, UINT32 p1)
{
    UINT32 before[2], after[2];
    HIMAGELIST himl, copy;
    IStream *stream = NULL;
    LARGE_INTEGER zero;
    BOOL wrote;
    HRESULT hr, hr_flags = S_OK;
    DWORD flags = 0;

    himl = make_list(a, p0, p1);
    stored_bits(a, himl, before);

    if (FAILED(CreateStreamOnHGlobal(NULL, TRUE, &stream)))
    {
        printf("ImageList_Read %s: no stream\n", a->name);
        a->destroy(himl);
        return;
    }
    wrote = a->write(himl, stream);
    zero.QuadPart = 0;
    IStream_Seek(stream, zero, STREAM_SEEK_SET, NULL);
    copy = a->read(stream);
    IStream_Release(stream);

    stored_bits(a, copy, after);
    printf("ImageList_Read %s: %08lX %08lX: write %d: stored %s",
            a->name, (unsigned long)p0, (unsigned long)p1, wrote, same_text(before, after));
    if (a->qi && copy)
    {
        item_flags(a, copy, &hr_flags, &flags);
        printf(": flags %lX", (unsigned long)flags);
    }
    printf("\n");

    if (copy) a->destroy(copy);
    a->destroy(himl);
    (void)hr;
}

/* Replace an alpha image by a non-alpha image with alpha byte 0 in the same slot. */
static void row_replace(const struct api *a)
{
    UINT32 out[2];
    BYTE mask[4] = {0, 0, 0, 0};
    HBITMAP hbm, hbm_mask;
    HIMAGELIST himl;
    BOOL ret;
    HRESULT hr = S_OK;
    DWORD flags = 0;

    himl = make_list(a, 0x80FF0000, 0x80FF0000);
    hbm = make_bitmap(0x0000FF00, 0x0000FF00);
    hbm_mask = CreateBitmap(2, 1, 1, 1, mask);
    ret = a->replace(himl, 0, hbm, hbm_mask);
    DeleteObject(hbm);
    DeleteObject(hbm_mask);

    drawn_bits(a, himl, ILD_TRANSPARENT, out);
    printf("ImageList_Replace %s: alpha to 00 alpha: ret %d: draw %08lX %08lX",
            a->name, ret, (unsigned long)out[0], (unsigned long)out[1]);
    if (a->qi)
    {
        item_flags(a, himl, &hr, &flags);
        printf(": flags %lX", (unsigned long)flags);
        if (hr != S_OK)
            printf(" hr %08lX", (unsigned long)hr);
    }
    printf("\n");
    a->destroy(himl);
}

/* Draw a 32-bit alpha image with no blend onto a zeroed DIB (v5 only is printed exactly). */
static void row_draw_normal(const struct api *a, UINT32 p0, UINT32 p1)
{
    UINT32 out[2];
    HIMAGELIST himl;

    himl = make_list(a, p0, p1);
    drawn_bits(a, himl, ILD_NORMAL, out);
    printf("ImageList_Draw %s: %08lX %08lX: normal %08lX %08lX\n",
            a->name, (unsigned long)p0, (unsigned long)p1,
            (unsigned long)out[0], (unsigned long)out[1]);
    a->destroy(himl);
}

/* ImageList_AddMasked with CLR_DEFAULT: the key is the top-left pixel colour. */
static void row_default_key(const struct api *a, UINT32 p0, UINT32 p1)
{
    HBITMAP hbm;
    HIMAGELIST himl;
    UINT32 out[2];
    int ret;

    himl = a->create(2, 1, ILC_COLOR32 | ILC_MASK, 0, 15);
    hbm = make_bitmap(p0, p1);
    ret = a->addmasked(himl, hbm, CLR_DEFAULT);
    DeleteObject(hbm);
    drawn_bits(a, himl, ILD_TRANSPARENT, out);
    printf("ImageList_AddMasked CLR_DEFAULT %s: %08lX %08lX: ret %d: shown %s %s\n",
            a->name, (unsigned long)p0, (unsigned long)p1, ret,
            out[0] ? "yes" : "no", out[1] ? "yes" : "no");
    a->destroy(himl);
}

static void run_v5(const struct api *a)
{
    row_round_trip(a, 0x80FF8040, 0x00ABCDEF);
    row_round_trip(a, 0xFF654321, 0x00ABCDEF);
    row_replace(a);
    row_draw_normal(a, 0x80FF0000, 0x00ABCDEF);
    row_default_key(a, 0x80654321, 0x00654321);
}

static void run_v6(const struct api *a)
{
    row_round_trip(a, 0x80FF8040, 0x00ABCDEF);
    row_round_trip(a, 0xFF654321, 0x00ABCDEF);
    row_replace(a);
    row_default_key(a, 0x80654321, 0x00654321);
}

int main(void)
{
    struct api a5, a6;
    HMODULE mod;

    setvbuf(stdout, NULL, _IONBF, 0);
    memset(&a5, 0, sizeof(a5));
    memset(&a6, 0, sizeof(a6));
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    /* v5: no manifest active when the module is loaded. */
    mod = LoadLibraryA("comctl32.dll");
    if (!mod)
    {
        printf("load v5 failed\n");
        return 1;
    }
    a5.name = "v5";
    if (!load_api(&a5, mod))
    {
        printf("get v5 functions failed\n");
        return 1;
    }
    run_v5(&a5);

    /* v6: the same name under the activated manifest loads version 6. */
    if (!activate_v6())
    {
        printf("activate v6 failed\n");
        return 1;
    }
    mod = LoadLibraryA("comctl32.dll");
    if (!mod)
    {
        printf("load v6 failed\n");
        deactivate_v6();
        return 1;
    }
    a6.name = "v6";
    a6.qi = (qi_fn)GetProcAddress(mod, "HIMAGELIST_QueryInterface");
    if (!load_api(&a6, mod) || !a6.qi)
    {
        printf("get v6 functions failed\n");
        deactivate_v6();
        return 1;
    }
    run_v6(&a6);

    CoUninitialize();
    deactivate_v6();
    return 0;
}
