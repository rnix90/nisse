/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Probes toolbar state after TBSTYLE_EX_VERTICAL, the visible bit, draw text flags after
 * TB_SETSTYLE, tooltips, and image indexes set by TB_SETBUTTONINFO. */

#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <commctrl.h>

#ifdef _WIN64
#define ARCH "amd64"
#else
#define ARCH "x86"
#endif

typedef BOOL (WINAPI *init_ccx_proc)(const INITCOMMONCONTROLSEX *);
typedef HIMAGELIST (WINAPI *ilc_create_proc)(int, int, UINT, int, int);
typedef int (WINAPI *ilc_add_proc)(HIMAGELIST, HBITMAP, HBITMAP);
typedef BOOL (WINAPI *ilc_destroy_proc)(HIMAGELIST);

static char manifest_name[64];
static const char manifest[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\n"
    "  <assemblyIdentity\n"
    "      type=\"win32\"\n"
    "      name=\"Wine.ComCtl32.Tests.B\"\n"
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

static ULONG_PTR ctx_cookie;
static HANDLE ctx;
static HWND parent;

/* Make the version 6 activation context of this test, on this thread. */
static BOOL load_ctx(void)
{
    ACTCTXA actctx;
    DWORD written;
    HANDLE file;
    BOOL ok;

    sprintf(manifest_name, "r8_toolbar_b_%lu.manifest", (unsigned long)GetCurrentProcessId());
    file = CreateFileA(manifest_name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    ok = WriteFile(file, manifest, sizeof(manifest) - 1, &written, NULL) && written == sizeof(manifest) - 1;
    CloseHandle(file);
    if (!ok)
    {
        DeleteFileA(manifest_name);
        return FALSE;
    }

    memset(&actctx, 0, sizeof(actctx));
    actctx.cbSize = sizeof(actctx);
    actctx.lpSource = manifest_name;
    ctx = CreateActCtxA(&actctx);
    if (ctx == INVALID_HANDLE_VALUE)
    {
        DeleteFileA(manifest_name);
        return FALSE;
    }
    if (!ActivateActCtx(ctx, &ctx_cookie))
    {
        ReleaseActCtx(ctx);
        DeleteFileA(manifest_name);
        return FALSE;
    }
    return TRUE;
}

static void unload_ctx(void)
{
    DeactivateActCtx(0, ctx_cookie);
    ReleaseActCtx(ctx);
    DeleteFileA(manifest_name);
}

/* A toolbar with the given style, shown or hidden at creation, as the test does it. */
static HWND make_tb(DWORD style, BOOL visible)
{
    HWND tb = CreateWindowExA(0, TOOLBARCLASSNAMEA, NULL,
        WS_CHILD | (visible ? WS_VISIBLE : 0) | style,
        0, 0, 0, 0, parent, (HMENU)5, GetModuleHandleA(NULL), NULL);
    if (!tb) return NULL;
    SendMessageA(tb, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SendMessageA(tb, WM_SETFONT, (WPARAM)GetStockObject(SYSTEM_FONT), 0);
    return tb;
}

/* Adds one button with the command id, style, image index and an optional text. */
static void add_btn(HWND tb, int id, BYTE fs_style, int ibitmap, const char *text)
{
    TBBUTTON btn;

    memset(&btn, 0, sizeof(btn));
    btn.idCommand = id;
    btn.fsStyle = fs_style;
    btn.fsState = TBSTATE_ENABLED;
    btn.iBitmap = ibitmap;
    btn.iString = text ? (INT_PTR)text : -1;
    SendMessageA(tb, TB_ADDBUTTONSA, 1, (LPARAM)&btn);
}

/* Prints the style of the toolbar and of its window, with a label. */
static void print_vis(HWND tb, const char *when)
{
    DWORD ts = (DWORD)SendMessageA(tb, TB_GETSTYLE, 0, 0);
    DWORD gwl = (DWORD)GetWindowLongA(tb, GWL_STYLE);

    printf(" %s TB_GETSTYLE %#lx GWL %#lx;", when, (unsigned long)ts, (unsigned long)gwl);
}

/* Creates a toolbar, then shows and hides it, and prints its style each time. */
static void vis_case(const char *label, BOOL visible)
{
    HWND tb = make_tb(0, visible);

    printf("TB_GETSTYLE: %s", label);
    print_vis(tb, "created");
    ShowWindow(tb, SW_SHOW);
    print_vis(tb, "shown");
    ShowWindow(tb, SW_HIDE);
    print_vis(tb, "hidden");
    printf("\n");
    DestroyWindow(tb);
}

/* Prints the item rectangles and the button size of a toolbar with two text buttons. */
static void rect_case(const char *label, DWORD style, BOOL vert_before, BOOL vert_after)
{
    HWND tb = make_tb(style, TRUE);
    DWORD sz;
    RECT rc;
    int i;

    printf("TB_GETITEMRECT: %s", label);
    if (vert_before)
        SendMessageA(tb, TB_SETEXTENDEDSTYLE, TBSTYLE_EX_VERTICAL, TBSTYLE_EX_VERTICAL);
    add_btn(tb, 5, BTNS_BUTTON, 0, "Item one");
    add_btn(tb, 6, BTNS_BUTTON, 0, "Item two");
    if (vert_after)
        SendMessageA(tb, TB_SETEXTENDEDSTYLE, TBSTYLE_EX_VERTICAL, TBSTYLE_EX_VERTICAL);
    sz = (DWORD)SendMessageA(tb, TB_GETBUTTONSIZE, 0, 0);
    printf(", size %u x %u", (unsigned)LOWORD(sz), (unsigned)HIWORD(sz));
    for (i = 0; i < 2; i++)
    {
        memset(&rc, 0, sizeof(rc));
        SendMessageA(tb, TB_GETITEMRECT, i, (LPARAM)&rc);
        printf(", item %d %ld %ld %ld %ld", i, rc.left, rc.top, rc.right, rc.bottom);
    }
    printf("\n");
    DestroyWindow(tb);
}

/* Prints whether a toolbar has a tooltip window, after a style and a vertical change. */
static void tip_case(const char *label, BOOL set_tips_after_create, BOOL vert)
{
    HWND tb = make_tb(0, TRUE);
    HWND tip;

    printf("TB_GETTOOLTIPS: %s", label);
    if (set_tips_after_create)
        SendMessageA(tb, TB_SETSTYLE, 0, TBSTYLE_TOOLTIPS);
    if (vert)
        SendMessageA(tb, TB_SETEXTENDEDSTYLE, TBSTYLE_EX_VERTICAL, TBSTYLE_EX_VERTICAL);
    tip = (HWND)SendMessageA(tb, TB_GETTOOLTIPS, 0, 0);
    printf(", tooltip window %s\n", tip ? "yes" : "no");
    DestroyWindow(tb);
}

/* Sets the draw text flags, then the style, then reads the flags back. */
static void dt_style_case(const char *label, DWORD create, BOOL set_dt, DWORD new_style)
{
    HWND tb = make_tb(create, TRUE);
    LRESULT r;

    printf("TB_SETDRAWTEXTFLAGS: %s", label);
    if (set_dt)
        SendMessageA(tb, TB_SETDRAWTEXTFLAGS, DT_BOTTOM, DT_BOTTOM);
    SendMessageA(tb, TB_SETSTYLE, 0, new_style);
    r = SendMessageA(tb, TB_SETDRAWTEXTFLAGS, 0, 0);
    printf(", after TB_SETSTYLE %#lx read %#lx\n", (unsigned long)new_style, (unsigned long)r);
    DestroyWindow(tb);
}

/* Sets the image index of a button through TB_SETBUTTONINFO, printing the return value. */
static void set_image(HWND tb, int id, int value)
{
    TBBUTTONINFOA info;
    LRESULT r;

    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(info);
    info.dwMask = TBIF_IMAGE;
    info.iImage = value;
    r = SendMessageA(tb, TB_SETBUTTONINFOA, id, (LPARAM)&info);
    printf(", set %d -> %ld", value, (long)r);
}

/* Prints the image index of a button, from TB_GETBUTTONINFO. */
static void print_image(HWND tb, int id)
{
    TBBUTTONINFOA info;

    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(info);
    info.dwMask = TBIF_IMAGE;
    SendMessageA(tb, TB_GETBUTTONINFOA, id, (LPARAM)&info);
    printf(", TB_GETBUTTONINFO iImage %d", info.iImage);
}

/* Prints the image index of the first button, from TB_GETBUTTON. */
static void print_bitmap(HWND tb)
{
    TBBUTTON btn;

    memset(&btn, 0, sizeof(btn));
    SendMessageA(tb, TB_GETBUTTON, 0, (LPARAM)&btn);
    printf(", TB_GETBUTTON iBitmap %d", btn.iBitmap);
}

/* A list with four 16 by 16 images, or NULL. */
static HIMAGELIST make_list(ilc_create_proc ilc_create, ilc_add_proc ilc_add)
{
    HIMAGELIST himl;
    HBITMAP bmp;
    HDC dc;
    int i;

    himl = ilc_create(16, 16, ILC_COLOR, 4, 4);
    if (!himl) return NULL;
    dc = GetDC(NULL);
    bmp = CreateCompatibleBitmap(dc, 16, 16);
    ReleaseDC(NULL, dc);
    for (i = 0; i < 4; i++)
        ilc_add(himl, bmp, NULL);
    DeleteObject(bmp);
    return himl;
}

int main(void)
{
    HMODULE comctl;
    init_ccx_proc init_ccx;
    INITCOMMONCONTROLSEX icc;
    ilc_create_proc ilc_create = NULL;
    ilc_add_proc ilc_add = NULL;
    ilc_destroy_proc ilc_destroy = NULL;
    HIMAGELIST himl;
    HWND tb;

    setvbuf(stdout, NULL, _IONBF, 0);

    if (!load_ctx())
    {
        printf("activation context: failed\n");
        return 0;
    }
    comctl = LoadLibraryA("comctl32.dll");
    init_ccx = comctl ? (init_ccx_proc)GetProcAddress(comctl, "InitCommonControlsEx") : NULL;
    if (init_ccx)
    {
        icc.dwSize = sizeof(icc);
        icc.dwICC = ICC_BAR_CLASSES;
        init_ccx(&icc);
    }
    if (comctl)
    {
        ilc_create = (ilc_create_proc)GetProcAddress(comctl, "ImageList_Create");
        ilc_add = (ilc_add_proc)GetProcAddress(comctl, "ImageList_Add");
        ilc_destroy = (ilc_destroy_proc)GetProcAddress(comctl, "ImageList_Destroy");
    }
    parent = CreateWindowExA(0, "STATIC", NULL, WS_POPUP, 0, 0, 10, 10, NULL, NULL,
        GetModuleHandleA(NULL), NULL);
    himl = (ilc_create && ilc_add) ? make_list(ilc_create, ilc_add) : NULL;

    /* visibility bit of the toolbar style */
    vis_case("hidden create", FALSE);
    vis_case("visible create", TRUE);

    /* item rectangles: flat margin and list layout, with the vertical style set before or after */
    rect_case("plain, no vertical", 0, FALSE, FALSE);
    rect_case("plain, vertical after", 0, FALSE, TRUE);
    rect_case("flat, no vertical", TBSTYLE_FLAT, FALSE, FALSE);
    rect_case("flat, vertical before", TBSTYLE_FLAT, TRUE, FALSE);
    rect_case("flat, vertical after", TBSTYLE_FLAT, FALSE, TRUE);
    rect_case("list, no vertical", TBSTYLE_LIST, FALSE, FALSE);
    rect_case("list, vertical after", TBSTYLE_LIST, FALSE, TRUE);

    /* tooltip window after the vertical style */
    tip_case("plain, tooltips by TB_SETSTYLE, no vertical", TRUE, FALSE);
    tip_case("plain, tooltips by TB_SETSTYLE, vertical", TRUE, TRUE);
    tip_case("plain, vertical only", FALSE, TRUE);

    /* draw text flags after TB_SETSTYLE */
    dt_style_case("plain, DT_BOTTOM set, then list", 0, TRUE, TBSTYLE_LIST);
    dt_style_case("plain, DT_BOTTOM set, then plain", 0, TRUE, 0);
    dt_style_case("plain, nothing set, then list", 0, FALSE, TBSTYLE_LIST);
    dt_style_case("list, DT_BOTTOM set, then plain", TBSTYLE_LIST, TRUE, 0);

    /* image indexes through TB_SETBUTTONINFO and TB_ADDBUTTONS, with and without image lists */
    tb = make_tb(0, TRUE);
    add_btn(tb, 5, BTNS_BUTTON, 0, NULL);
    printf("TB_SETBUTTONINFO: no list");
    set_image(tb, 5, 3);
    print_image(tb, 5);
    printf("\n");
    DestroyWindow(tb);

    if (himl)
    {
        tb = make_tb(0, TRUE);
        add_btn(tb, 5, BTNS_BUTTON, 0, NULL);
        printf("TB_SETBUTTONINFO: normal list");
        SendMessageA(tb, TB_SETIMAGELIST, 0, (LPARAM)himl);
        set_image(tb, 5, 3);
        print_image(tb, 5);
        SendMessageA(tb, TB_SETIMAGELIST, 0, 0);
        set_image(tb, 5, 2);
        print_image(tb, 5);
        printf("\n");
        DestroyWindow(tb);

        tb = make_tb(0, TRUE);
        add_btn(tb, 5, BTNS_BUTTON, 0, NULL);
        printf("TB_SETBUTTONINFO: hot list only");
        SendMessageA(tb, TB_SETHOTIMAGELIST, 0, (LPARAM)himl);
        set_image(tb, 5, 3);
        print_image(tb, 5);
        printf("\n");
        DestroyWindow(tb);

        tb = make_tb(0, TRUE);
        add_btn(tb, 5, BTNS_SEP, 2, NULL);
        printf("TB_SETBUTTONINFO: normal list, separator");
        SendMessageA(tb, TB_SETIMAGELIST, 0, (LPARAM)himl);
        set_image(tb, 5, 0);
        print_bitmap(tb);
        print_image(tb, 5);
        printf("\n");
        DestroyWindow(tb);
    }

    tb = make_tb(0, TRUE);
    add_btn(tb, 5, BTNS_BUTTON, 5, NULL);
    printf("TB_ADDBUTTONS: no list, iBitmap 5");
    print_bitmap(tb);
    printf("\n");
    DestroyWindow(tb);

    if (himl && ilc_destroy) ilc_destroy(himl);
    DestroyWindow(parent);
    unload_ctx();
    return 0;
}
