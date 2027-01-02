/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Measures toolbar rules: draw text flags, separator iBitmap, style bits. */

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

/* One TB_SETEXTENDEDSTYLE call of a style row: set = 0 means no call. */
typedef struct { int set; DWORD mask; DWORD style; } EXOP;

static char manifest_name[64];
static const char manifest[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\n"
    "  <assemblyIdentity\n"
    "      type=\"win32\"\n"
    "      name=\"Wine.ComCtl32.Tests\"\n"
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

/* Make the version 6 activation context of the test, on this thread. */
static BOOL load_ctx(void)
{
    ACTCTXA actctx;
    DWORD written;
    HANDLE file;
    BOOL ok;

    sprintf(manifest_name, "r8_toolbar_%lu.manifest", (unsigned long)GetCurrentProcessId());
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

/* A toolbar set up as the test does it: hidden parent, struct size, system font. */
static HWND make_tb(DWORD style)
{
    HWND tb = CreateWindowExA(0, TOOLBARCLASSNAMEA, NULL, WS_CHILD | WS_VISIBLE | style,
        0, 0, 0, 0, parent, (HMENU)5, GetModuleHandleA(NULL), NULL);
    if (!tb) return NULL;
    SendMessageA(tb, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SendMessageA(tb, WM_SETFONT, (WPARAM)GetStockObject(SYSTEM_FONT), 0);
    return tb;
}

/* One row: two TB_SETDRAWTEXTFLAGS calls, then a read (a call with mask 0). */
static void dt_row(const char *label, DWORD create, DWORD m1, DWORD f1, DWORD m2, DWORD f2)
{
    HWND tb = make_tb(create);
    LRESULT r;

    printf("TB_SETDRAWTEXTFLAGS: %s", label);
    r = SendMessageA(tb, TB_SETDRAWTEXTFLAGS, m1, f1);
    printf(", set %#lx %#lx -> %#lx", (unsigned long)m1, (unsigned long)f1, (unsigned long)r);
    r = SendMessageA(tb, TB_SETDRAWTEXTFLAGS, m2, f2);
    printf(", set %#lx %#lx -> %#lx", (unsigned long)m2, (unsigned long)f2, (unsigned long)r);
    r = SendMessageA(tb, TB_SETDRAWTEXTFLAGS, 0, 0);
    printf(", read -> %#lx\n", (unsigned long)r);
    DestroyWindow(tb);
}

/* One row: a button of the given style and iBitmap, optional TB_AUTOSIZE and TB_SETBUTTONINFO. */
static void sep_row(const char *label, DWORD create, BYTE fs_style, int ibitmap,
    int autosize, int setinfo, int setval)
{
    HWND tb = make_tb(create);
    TBBUTTON btn, got;
    TBBUTTONINFOA info;
    LRESULT r;

    memset(&btn, 0, sizeof(btn));
    btn.idCommand = 5;
    btn.fsStyle = fs_style;
    btn.fsState = TBSTATE_ENABLED;
    btn.iString = -1;
    btn.iBitmap = ibitmap;

    printf("TB_GETBUTTON: %s, fsStyle %#x, iBitmap %d", label, fs_style, ibitmap);
    r = SendMessageA(tb, TB_ADDBUTTONSA, 1, (LPARAM)&btn);
    printf(", add %ld", (long)r);
    if (autosize)
    {
        SendMessageA(tb, TB_AUTOSIZE, 0, 0);
        printf(", autosize");
    }
    if (setinfo)
    {
        memset(&info, 0, sizeof(info));
        info.cbSize = sizeof(info);
        info.dwMask = TBIF_IMAGE;
        info.iImage = setval;
        r = SendMessageA(tb, TB_SETBUTTONINFOA, 5, (LPARAM)&info);
        printf(", setinfo %d -> %ld", setval, (long)r);
    }
    memset(&got, 0, sizeof(got));
    r = SendMessageA(tb, TB_GETBUTTON, 0, (LPARAM)&got);
    printf(", TB_GETBUTTON %ld iBitmap %d", (long)r, got.iBitmap);

    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(info);
    info.dwMask = TBIF_IMAGE;
    r = SendMessageA(tb, TB_GETBUTTONINFOA, 5, (LPARAM)&info);
    printf(", TB_GETBUTTONINFO %ld iImage %d\n", (long)r, info.iImage);
    DestroyWindow(tb);
}

static void print_style_state(HWND tb)
{
    DWORD ts = (DWORD)SendMessageA(tb, TB_GETSTYLE, 0, 0);
    DWORD gwl = (DWORD)GetWindowLongA(tb, GWL_STYLE);
    DWORD ext = (DWORD)SendMessageA(tb, TB_GETEXTENDEDSTYLE, 0, 0);
    printf(", TB_GETSTYLE %#lx GWL %#lx EXT %#lx", (unsigned long)ts, (unsigned long)gwl,
        (unsigned long)ext);
}

/* One row: up to two TB_SETEXTENDEDSTYLE calls, then state, then an optional second setter
 * (1 TB_SETSTYLE, 2 SetWindowLong) and the state again. */
static void ext_op(HWND tb, EXOP op)
{
    LRESULT r;

    if (!op.set) return;
    r = SendMessageA(tb, TB_SETEXTENDEDSTYLE, op.mask, op.style);
    printf(", ext mask %#lx style %#lx -> %#lx", (unsigned long)op.mask,
        (unsigned long)op.style, (unsigned long)r);
}

static void style_row(const char *label, DWORD create, EXOP e1, EXOP e2, int second, DWORD value, EXOP e3)
{
    HWND tb = make_tb(create);
    LRESULT r;
    LONG old;

    printf("TB_GETSTYLE: %s, create %#lx", label, (unsigned long)create);
    ext_op(tb, e1);
    ext_op(tb, e2);
    print_style_state(tb);
    if (second == 1)
    {
        r = SendMessageA(tb, TB_SETSTYLE, 0, value);
        printf(", TB_SETSTYLE %#lx -> %ld", (unsigned long)value, (long)r);
        print_style_state(tb);
    }
    else if (second == 2)
    {
        old = SetWindowLongA(tb, GWL_STYLE, (LONG)value);
        printf(", SetWindowLong %#lx -> old %#lx", (unsigned long)value, (unsigned long)old);
        print_style_state(tb);
    }
    ext_op(tb, e3);
    if (e3.set) print_style_state(tb);
    printf("\n");
    DestroyWindow(tb);
}

int main(void)
{
    HMODULE comctl;
    init_ccx_proc init_ccx;
    INITCOMMONCONTROLSEX icc;
    EXOP none = { 0, 0, 0 };
    EXOP vert0 = { 1, 0, TBSTYLE_EX_VERTICAL };
    EXOP vert = { 1, TBSTYLE_EX_VERTICAL, TBSTYLE_EX_VERTICAL };
    EXOP novert = { 1, TBSTYLE_EX_VERTICAL, 0 };
    EXOP maskout = { 1, 0x8, TBSTYLE_EX_VERTICAL };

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
    parent = CreateWindowExA(0, "STATIC", NULL, WS_POPUP, 0, 0, 10, 10, NULL, NULL,
        GetModuleHandleA(NULL), NULL);

    /* draw text flags: the state becomes flags & mask; the returned value is the old state */
    dt_row("plain 0/0", 0, 0, 0, 0, 0);
    dt_row("list 0/0", TBSTYLE_LIST, 0, 0, 0, 0);
    dt_row("plain 8/8 then 0/1", 0, DT_BOTTOM, DT_BOTTOM, 0, DT_CENTER);
    dt_row("plain 8/8 then 0/ffffffff", 0, DT_BOTTOM, DT_BOTTOM, 0, 0xffffffff);
    dt_row("plain 8/8 then 1/1", 0, DT_BOTTOM, DT_BOTTOM, DT_CENTER, DT_CENTER);
    dt_row("plain 8/8 then 1/0", 0, DT_BOTTOM, DT_BOTTOM, DT_CENTER, 0);
    dt_row("plain ffffffff/ffffffff", 0, 0xffffffff, 0xffffffff, 0, 0);
    dt_row("plain ffffffff/c", 0, 0xffffffff, DT_BOTTOM | DT_VCENTER, 0, 0);
    dt_row("plain 0/0 then 2/2", 0, 0, 0, DT_RIGHT, DT_RIGHT);
    dt_row("plain 1/1 then 1/0", 0, DT_CENTER, DT_CENTER, DT_CENTER, 0);
    dt_row("list 8/8 then 0/1", TBSTYLE_LIST, DT_BOTTOM, DT_BOTTOM, 0, DT_CENTER);
    dt_row("plain 0/8 then 0/0", 0, 0, DT_BOTTOM, 0, 0);

    /* separator iBitmap on add; TB_SETBUTTONINFO with TBIF_IMAGE; buttons keep their value */
    sep_row("plain sep", 0, BTNS_SEP, 0, 0, 0, 0);
    sep_row("plain sep", 0, BTNS_SEP, -1, 0, 0, 0);
    sep_row("plain sep", 0, BTNS_SEP, 1, 0, 0, 0);
    sep_row("plain sep", 0, BTNS_SEP, 100, 0, 0, 0);
    sep_row("plain sep", 0, BTNS_SEP, 2, 0, 1, -1);
    sep_row("plain sep", 0, BTNS_SEP, 2, 0, 1, 1);
    sep_row("plain sep", 0, BTNS_SEP, 2, 0, 1, 0);
    sep_row("plain sep", 0, BTNS_SEP, 2, 0, 1, -100);
    sep_row("plain sep", 0, BTNS_SEP, -3, 0, 1, -2);
    sep_row("plain sep", 0, BTNS_SEP, 7, 1, 1, -3);
    sep_row("list sep", TBSTYLE_LIST, BTNS_SEP, 2, 1, 1, -2);
    sep_row("plain btn", 0, BTNS_BUTTON, 5, 0, 1, -3);
    sep_row("plain btn", 0, BTNS_BUTTON, -3, 0, 1, 0);
    sep_row("plain btn", 0, BTNS_BUTTON, 0, 0, 1, 32);
    sep_row("plain btn", 0, BTNS_BUTTON, -2, 0, 0, 0);
    sep_row("plain btn", 0, BTNS_BUTTON, -1, 0, 0, 0);

    /* TB_GETSTYLE after TBSTYLE_EX_VERTICAL: when it is set, when set again, and cleared */
    style_row("plain", 0, none, none, 0, 0, none);
    style_row("list ext vert", TBSTYLE_LIST, vert0, none, 0, 0, none);
    style_row("CCS_BOTTOM ext vert", CCS_BOTTOM, vert0, none, 0, 0, none);
    style_row("ext vert then clear", 0, vert0, novert, 0, 0, none);
    style_row("ext vert then ext mixed", 0, vert0, vert, 0, 0, none);
    style_row("ext vert then SETSTYLE CCS_TOP", 0, vert0, none, 1, CCS_TOP, none);
    style_row("ext vert then SETSTYLE WS_CHILD|WS_VISIBLE", 0, vert0, none, 1, WS_CHILD | WS_VISIBLE, none);
    style_row("plain ext vert twice", 0, vert0, vert0, 0, 0, none);
    style_row("plain ext vert, SETSTYLE CCS_TOP, ext vert again", 0, vert0, none, 1, CCS_TOP, vert0);
    style_row("plain clear vert only", 0, novert, none, 0, 0, none);
    style_row("plain ext mask 0 style 0", 0, none, none, 0, 0, novert);
    style_row("plain ext mask 8 style vert", 0, maskout, none, 0, 0, none);
    style_row("plain SETWL CCS_VERT", 0, none, none, 2, WS_CHILD | WS_VISIBLE | CCS_VERT, none);
    style_row("list ext vert then SETWL list", TBSTYLE_LIST, vert0, none, 2,
        WS_CHILD | WS_VISIBLE | TBSTYLE_LIST, none);

    DestroyWindow(parent);
    unload_ctx();
    return 0;
}
