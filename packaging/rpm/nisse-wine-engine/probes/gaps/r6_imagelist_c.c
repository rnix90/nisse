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

#define MANIFEST_NAME "r6_imagelist_c_cc6.manifest"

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

typedef HICON (WINAPI *geticon_fn)(HIMAGELIST, int, UINT);
typedef int (WINAPI *replaceicon_fn)(HIMAGELIST, int, HICON);
typedef HIMAGELIST (WINAPI *dup_fn)(HIMAGELIST);
typedef HIMAGELIST (WINAPI *merge_fn)(HIMAGELIST, int, HIMAGELIST, int, int, int);
typedef BOOL (WINAPI *drawind_fn)(IMAGELISTDRAWPARAMS *);

static HMODULE module(void) { return GetModuleHandleA("comctl32.dll"); }

/* Draw an icon on white and give the two pixels without the alpha byte. */
static void icon_on_white(HICON icon, UINT32 out[2])
{
    HBITMAP dib = make_bitmap(0xffffffff, 0xffffffff);
    HDC hdc = CreateCompatibleDC(NULL);
    HGDIOBJ old = SelectObject(hdc, dib);

    DrawIconEx(hdc, 0, 0, icon, 2, 1, 0, NULL, DI_NORMAL);
    SelectObject(hdc, old);
    read_bitmap(dib, out);
    DeleteDC(hdc);
    DeleteObject(dib);
    out[0] &= 0xffffff;
    out[1] &= 0xffffff;
}

static void show_icon(const struct api *a, const char *what, HICON icon)
{
    UINT32 color[2], white[2];
    int i;
    ICONINFO info;

    if (!icon || !GetIconInfo(icon, &info))
    {
        printf("%s %s: no icon\n", what, a->name);
        return;
    }
    read_bitmap(info.hbmColor, color);
    icon_on_white(icon, white);
    /* drawing an icon rounds by one step more or less, which is not the matter here */
    for (i = 0; i < 2; i++) white[i] = ((white[i] & 0xf8f8f8) >> 3) + ((white[i] & 0x040404) >> 2);
    printf("%s %s: colour %08lX %08lX: on white %06lX %06lX\n", what, a->name, (unsigned long)color[0],
            (unsigned long)color[1], (unsigned long)white[0], (unsigned long)white[1]);
    DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    DestroyIcon(icon);
}

/* Draw image 0 on white. */
static void on_white(const struct api *a, const char *what, HIMAGELIST himl)
{
    HBITMAP dib = make_bitmap(0xffffffff, 0xffffffff);
    HDC hdc = CreateCompatibleDC(NULL);
    HGDIOBJ old = SelectObject(hdc, dib);
    UINT32 out[2], bits[2];
    DWORD flags = 0;
    HRESULT hr;

    if (!himl) { printf("%s %s: no list\n", what, a->name); return; }
    a->draw(himl, 0, hdc, 0, 0, ILD_TRANSPARENT);
    SelectObject(hdc, old);
    read_bitmap(dib, out);
    stored_bits(a, himl, bits);
    if (a->qi) item_flags(a, himl, &hr, &flags);
    printf("%s %s: flags %lx: stored %08lX %08lX: on white %06lX %06lX\n", what, a->name, (unsigned long)flags, (unsigned long)bits[0], (unsigned long)bits[1],
            (unsigned long)(out[0] & 0xffffff), (unsigned long)(out[1] & 0xffffff));
    DeleteDC(hdc);
    DeleteObject(dib);
}

static void run(const struct api *a)
{
    geticon_fn geticon = (geticon_fn)GetProcAddress(module(), "ImageList_GetIcon");
    replaceicon_fn replaceicon = (replaceicon_fn)GetProcAddress(module(), "ImageList_ReplaceIcon");
    dup_fn dup = (dup_fn)GetProcAddress(module(), "ImageList_Duplicate");
    merge_fn merge = (merge_fn)GetProcAddress(module(), "ImageList_Merge");
    static const UINT32 pix[][2] = {{0x80FF8040, 0x00000000}, {0x80FF8040, 0xFFFF0000}, {0x40102030, 0x00ABCDEF}, {0x00FF0000, 0x00ABCDEF}, {0x80FF8040, 0x00ABCDEF}, {0x00FF0000, 0x00ABCDEF}};
    HIMAGELIST himl, other;
    char name[80];
    ICONINFO info;
    HICON icon;
    int i;

    for (i = 0; i < 6; i++)
    {
        himl = make_list(a, pix[i][0], pix[i][1]);
        sprintf(name, "ImageList_Add %d", i);
        on_white(a, name, himl);
        sprintf(name, "ImageList_GetIcon %d normal", i);
        show_icon(a, name, geticon(himl, 0, ILD_NORMAL));
        sprintf(name, "ImageList_GetIcon %d transparent", i);
        show_icon(a, name, geticon(himl, 0, ILD_TRANSPARENT));
        other = dup(himl);
        sprintf(name, "ImageList_Duplicate %d", i);
        on_white(a, name, other);
        if (other) a->destroy(other);

        memset(&info, 0, sizeof(info));
        info.fIcon = TRUE;
        info.hbmColor = make_bitmap(pix[i][0], pix[i][1]);
        { BYTE mask[4] = {i >= 4 ? 0x40 : 0}; info.hbmMask = CreateBitmap(2, 1, 1, 1, mask); }
        icon = CreateIconIndirect(&info);
        other = a->create(2, 1, ILC_COLOR32 | ILC_MASK, 0, 15);
        replaceicon(other, -1, icon);
        sprintf(name, "ImageList_ReplaceIcon %d", i);
        on_white(a, name, other);
        sprintf(name, "ImageList_ReplaceIcon %d and back", i);
        show_icon(a, name, geticon(other, 0, ILD_TRANSPARENT));
        DestroyIcon(icon);
        {
            HIMAGELIST m = merge(himl, 0, other, 0, 0, 0);
            sprintf(name, "ImageList_Merge %d", i);
            on_white(a, name, m);
            if (m) a->destroy(m);
            m = merge(other, 0, himl, 0, 0, 0);
            sprintf(name, "ImageList_Merge %d other way", i);
            on_white(a, name, m);
            if (m) a->destroy(m);
        }
        a->destroy(other);
        a->destroy(himl);
    }
}

static void run_v5(const struct api *a) { run(a); }
static void run_v6(const struct api *a) { run(a); }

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
