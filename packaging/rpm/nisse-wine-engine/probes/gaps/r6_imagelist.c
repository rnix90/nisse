/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Rules of ImageList_AddMasked, ImageList_Add with a mask and ImageList_Add
 * into a 24-bit list, for 32-bit pixels with alpha, in comctl32 v5 and v6. */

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

#define MANIFEST_NAME "r6_imagelist_cc6.manifest"

static const char manifest[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\n"
    "  <assemblyIdentity\n"
    "      type=\"win32\"\n"
    "      name=\"R6.ImageList.Rules\"\n"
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
typedef BOOL (WINAPI *getinfo_fn)(HIMAGELIST, int, IMAGEINFO *);
typedef BOOL (WINAPI *draw_fn)(HIMAGELIST, int, HDC, int, int, UINT);
typedef HRESULT (WINAPI *qi_fn)(HIMAGELIST, REFIID, void **);

struct api
{
    const char *name;
    create_fn create;
    destroy_fn destroy;
    addmasked_fn addmasked;
    add_fn add;
    getinfo_fn getinfo;
    draw_fn draw;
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
    a->getinfo = (getinfo_fn)GetProcAddress(mod, "ImageList_GetImageInfo");
    a->draw = (draw_fn)GetProcAddress(mod, "ImageList_Draw");
    return a->create && a->destroy && a->addmasked && a->add && a->getinfo && a->draw;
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

/* Draw image 0 transparently onto a zeroed 32-bit DIB and read it back. */
static void drawn_bits(const struct api *a, HIMAGELIST himl, UINT32 out[2])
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
    a->draw(himl, 0, hdc, 0, 0, ILD_TRANSPARENT);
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


/* Text for one 32-bit output pixel given its source pixel. Premultiplied
 * values differ by one step between Windows builds, so a colour within one
 * step of the raw or the premultiplied value is printed as "same" or
 * "premul"; anything else is printed exactly. */
static void pix_text(char *buf, size_t n, UINT32 got, UINT32 src)
{
    UINT32 ga = got >> 24, sa = src >> 24;
    int k, same = 1, premul = 1;

    if (got == 0)
    {
        snprintf(buf, n, "00000000");
        return;
    }
    if (ga != sa)
        same = premul = 0;
    for (k = 0; k < 3 && ga == sa; k++)
    {
        int gc = (got >> (8 * k)) & 0xFF, sc = (src >> (8 * k)) & 0xFF;
        int exp = (sc * (int)sa + 127) / 255;

        if (abs(gc - sc) > 1)
            same = 0;
        if (abs(gc - exp) > 1)
            premul = 0;
    }
    if (same)
        snprintf(buf, n, "same");
    else if (premul)
        snprintf(buf, n, "premul");
    else
        snprintf(buf, n, "%08lX", (unsigned long)got);
}

static void print_tail(const struct api *a, HIMAGELIST himl, UINT32 bits[2], UINT32 draw[2],
        const UINT32 src[2], int rounded)
{
    HRESULT hr;
    DWORD flags;
    char t[4][16];

    if (rounded && a->qi)
    {
        pix_text(t[0], sizeof(t[0]), bits[0], src[0]);
        pix_text(t[1], sizeof(t[1]), bits[1], src[1]);
        pix_text(t[2], sizeof(t[2]), draw[0], src[0]);
        pix_text(t[3], sizeof(t[3]), draw[1], src[1]);
    }
    else
    {
        snprintf(t[0], sizeof(t[0]), "%08lX", (unsigned long)bits[0]);
        snprintf(t[1], sizeof(t[1]), "%08lX", (unsigned long)bits[1]);
        snprintf(t[2], sizeof(t[2]), "%08lX", (unsigned long)draw[0]);
        snprintf(t[3], sizeof(t[3]), "%08lX", (unsigned long)draw[1]);
    }
    printf(": bits %s %s: draw %s %s", t[0], t[1], t[2], t[3]);
    if (a->qi)
    {
        item_flags(a, himl, &hr, &flags);
        printf(": flags %lX", (unsigned long)flags);
        if (hr != S_OK)
            printf(" hr %08lX", (unsigned long)hr);
    }
    printf("\n");
}

static void row_addmasked(const struct api *a, UINT32 p0, UINT32 p1, COLORREF key)
{
    const UINT32 src[2] = {p0, p1};
    UINT32 bits[2], draw[2];
    HBITMAP hbm;
    HIMAGELIST himl;
    int ret;

    himl = a->create(2, 1, ILC_COLOR32 | ILC_MASK, 0, 15);
    hbm = make_bitmap(p0, p1);
    ret = a->addmasked(himl, hbm, key);
    DeleteObject(hbm);
    stored_bits(a, himl, bits);
    drawn_bits(a, himl, draw);

    printf("AddMasked %s: %08lX %08lX key %06lX: ret %d",
            a->name, (unsigned long)p0, (unsigned long)p1, (unsigned long)key, ret);
    print_tail(a, himl, bits, draw, src, 1);
    a->destroy(himl);
}

static void row_add_mask(const struct api *a, UINT32 p0, UINT32 p1, int m0, int m1)
{
    const UINT32 src[2] = {p0, p1};
    UINT32 bits[2], draw[2];
    BYTE mask[4] = {0, 0, 0, 0};
    HBITMAP hbm, hbm_mask;
    HIMAGELIST himl;
    int ret;

    mask[0] = (BYTE)((m0 ? 0x80 : 0) | (m1 ? 0x40 : 0));
    himl = a->create(2, 1, ILC_COLOR32 | ILC_MASK, 0, 15);
    hbm = make_bitmap(p0, p1);
    hbm_mask = CreateBitmap(2, 1, 1, 1, mask);
    ret = a->add(himl, hbm, hbm_mask);
    DeleteObject(hbm);
    DeleteObject(hbm_mask);
    stored_bits(a, himl, bits);
    drawn_bits(a, himl, draw);

    printf("Add mask %s: %08lX %08lX mask %d%d: ret %d",
            a->name, (unsigned long)p0, (unsigned long)p1, m0, m1, ret);
    print_tail(a, himl, bits, draw, src, 1);
    a->destroy(himl);
}

static void row_add_24(const struct api *a, UINT32 p0, UINT32 p1)
{
    const UINT32 src[2] = {p0, p1};
    UINT32 bits[2], draw[2];
    HBITMAP hbm;
    HIMAGELIST himl;
    int ret;

    himl = a->create(2, 1, ILC_COLOR24 | ILC_MASK, 0, 15);
    hbm = make_bitmap(p0, p1);
    ret = a->add(himl, hbm, NULL);
    DeleteObject(hbm);
    stored_bits(a, himl, bits);
    drawn_bits(a, himl, draw);

    printf("Add 24 bit %s: %08lX %08lX: ret %d",
            a->name, (unsigned long)p0, (unsigned long)p1, ret);
    print_tail(a, himl, bits, draw, src, 0);
    a->destroy(himl);
}

/* Table 1: ImageList_AddMasked on a 32-bit list, one input moved at a time. */
static void run_cause1(const struct api *a)
{
    const COLORREF key = RGB(0x65, 0x43, 0x21);

    row_addmasked(a, 0x00654321, 0x00ABCDEF, key);
    row_addmasked(a, 0x00654321, 0x00654321, key);
    row_addmasked(a, 0x00ABCDEF, 0x00654321, key);
    row_addmasked(a, 0x01654321, 0x00ABCDEF, key);
    row_addmasked(a, 0x7F654321, 0x00ABCDEF, key);
    row_addmasked(a, 0x80654321, 0x00ABCDEF, key);
    row_addmasked(a, 0xFE654321, 0x00ABCDEF, key);
    row_addmasked(a, 0xFF654321, 0x00ABCDEF, key);
    row_addmasked(a, 0x00654320, 0x00ABCDEF, key);
    row_addmasked(a, 0x00654321, 0x01ABCDEF, key);
    row_addmasked(a, 0x00654321, 0xFFABCDEF, key);
    row_addmasked(a, 0x00654321, 0x89ABCDEF, key);
    row_addmasked(a, 0x87654321, 0x89ABCDEF, key);
    row_addmasked(a, 0x00000000, 0x00000000, key);
    row_addmasked(a, 0x00654321, 0x00ABCDEF, 0x00000000);
}

/* Table 2: ImageList_Add with a 1-bit mask on a 32-bit list. */
static void run_cause2(const struct api *a)
{
    row_add_mask(a, 0x00654321, 0x00ABCDEF, 1, 0);
    row_add_mask(a, 0x00654321, 0x00ABCDEF, 0, 1);
    row_add_mask(a, 0x00654321, 0x00ABCDEF, 0, 0);
    row_add_mask(a, 0x00654321, 0x00ABCDEF, 1, 1);
    row_add_mask(a, 0x00ABCDEF, 0x00ABCDEF, 1, 0);
    row_add_mask(a, 0x01ABCDEF, 0x00ABCDEF, 0, 0);
    row_add_mask(a, 0x7FABCDEF, 0x00ABCDEF, 1, 0);
    row_add_mask(a, 0x87654321, 0x89ABCDEF, 0, 0);
    row_add_mask(a, 0x87654321, 0x89ABCDEF, 1, 0);
    row_add_mask(a, 0x87654321, 0x89ABCDEF, 0, 1);
    row_add_mask(a, 0xFF654321, 0x00ABCDEF, 1, 0);
    row_add_mask(a, 0x00654321, 0x01ABCDEF, 1, 0);
    row_add_mask(a, 0x00654321, 0x01ABCDEF, 0, 1);
    row_add_mask(a, 0x01654321, 0x00ABCDEF, 0, 0);
    row_add_mask(a, 0xFFABCDEF, 0x00ABCDEF, 1, 0);
}

/* Table 3: ImageList_Add of 32-bit pixels into a 24-bit list, no mask. */
static void run_cause3(const struct api *a)
{
    row_add_24(a, 0x00654321, 0x00ABCDEF);
    row_add_24(a, 0x01ABCDEF, 0x00ABCDEF);
    row_add_24(a, 0x00ABCDEF, 0x01ABCDEF);
    row_add_24(a, 0x80ABCDEF, 0x00ABCDEF);
    row_add_24(a, 0x7FABCDEF, 0x00ABCDEF);
    row_add_24(a, 0xFEABCDEF, 0x00ABCDEF);
    row_add_24(a, 0xFFABCDEF, 0x00ABCDEF);
    row_add_24(a, 0x00654321, 0xFFABCDEF);
    row_add_24(a, 0x00654321, 0x89ABCDEF);
    row_add_24(a, 0x87654321, 0x00ABCDEF);
    row_add_24(a, 0xFF654321, 0xFF654321);
    row_add_24(a, 0x00000000, 0x00000000);
    row_add_24(a, 0x00FFFFFF, 0x00000000);
    row_add_24(a, 0x80654321, 0x80ABCDEF);
    row_add_24(a, 0x00ABCDEF, 0x00ABCDEF);
}

int main(void)
{
    struct api a5, a6;
    HMODULE mod;

    setvbuf(stdout, NULL, _IONBF, 0);
    memset(&a5, 0, sizeof(a5));
    memset(&a6, 0, sizeof(a6));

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
    run_cause1(&a5);
    run_cause2(&a5);
    run_cause3(&a5);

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

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    run_cause1(&a6);
    run_cause2(&a6);
    run_cause3(&a6);
    CoUninitialize();

    deactivate_v6();
    return 0;
}
