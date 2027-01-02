/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <commctrl.h>

#if defined(__i386__) || defined(_M_IX86)
#define ARCH "x86"
#elif defined(__aarch64__) || defined(_M_ARM64)
#define ARCH "arm64"
#else
#define ARCH "amd64"
#endif

#define DEFAULT_STYLE (TVS_LINESATROOT | TVS_HASLINES | TVS_HASBUTTONS | TVS_EDITLABELS)

static char manifest_name[64];

static const char *manifest_text =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\n"
    "  <assemblyIdentity type=\"win32\" name=\"Wine.ComCtl32.Tests\" version=\"1.0.0.0\"\n"
    "      processorArchitecture=\"" ARCH "\"/>\n"
    "<dependency><dependentAssembly>\n"
    "  <assemblyIdentity type=\"win32\" name=\"microsoft.windows.common-controls\"\n"
    "      version=\"6.0.0.0\" processorArchitecture=\"" ARCH "\"\n"
    "      publicKeyToken=\"6595b64144ccf1df\" language=\"*\"/>\n"
    "</dependentAssembly></dependency>\n"
    "</assembly>\n";

/* Names of the items of the current row, for printing */
static HTREEITEM known[8];
static const char *known_name[8];
static int known_count;

static void reset_names(void)
{
    known_count = 0;
}

static void add_name(HTREEITEM h, const char *name)
{
    if (h && known_count < 8)
    {
        known[known_count] = h;
        known_name[known_count] = name;
        known_count++;
    }
}

static const char *name_of(HTREEITEM h)
{
    int i;

    if (!h)
        return "NULL";
    if (h == TVI_ROOT)
        return "TVI_ROOT";
    for (i = 0; i < known_count; i++)
        if (known[i] == h)
            return known_name[i];
    return "other";
}

static HWND make_tree(HWND parent, DWORD style)
{
    return CreateWindowExA(WS_EX_CLIENTEDGE, "SysTreeView32", NULL,
                           WS_CHILD | WS_VISIBLE | style,
                           0, 0, 120, 100, parent, (HMENU)100,
                           GetModuleHandleA(NULL), NULL);
}

static HTREEITEM add_item(HWND t, HTREEITEM parent, HTREEITEM after, const char *text)
{
    TVINSERTSTRUCTA ins;

    memset(&ins, 0, sizeof(ins));
    ins.hParent = parent;
    ins.hInsertAfter = after;
    ins.item.mask = TVIF_TEXT;
    ins.item.pszText = (char *)text;
    return (HTREEITEM)SendMessageA(t, TVM_INSERTITEMA, 0, (LPARAM)&ins);
}

/* Appends the names of item and its subtree in tree order, separated by "/" */
static void walk(HWND t, HTREEITEM item, char *buf)
{
    char text[64];
    TVITEMA it;
    HTREEITEM c;

    memset(&it, 0, sizeof(it));
    text[0] = 0;
    it.mask = TVIF_TEXT;
    it.hItem = item;
    it.pszText = text;
    it.cchTextMax = sizeof(text);
    SendMessageA(t, TVM_GETITEMA, 0, (LPARAM)&it);
    strcat(buf, text);

    for (c = (HTREEITEM)SendMessageA(t, TVM_GETNEXTITEM, TVGN_CHILD, (LPARAM)item);
         c; c = (HTREEITEM)SendMessageA(t, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)c))
    {
        strcat(buf, "/");
        walk(t, c, buf);
    }
}

static const char *order_of(HWND t, char *buf)
{
    HTREEITEM root = (HTREEITEM)SendMessageA(t, TVM_GETNEXTITEM, TVGN_ROOT, 0);

    buf[0] = 0;
    if (!root)
        strcpy(buf, "empty");
    else
        walk(t, root, buf);
    return buf;
}

static LRESULT set_kids(HWND t, HTREEITEM h, int n)
{
    TVITEMA it;

    memset(&it, 0, sizeof(it));
    it.mask = TVIF_CHILDREN;
    it.hItem = h;
    it.cChildren = n;
    return SendMessageA(t, TVM_SETITEMA, 0, (LPARAM)&it);
}

static LRESULT get_kids(HWND t, HTREEITEM h, int *out)
{
    TVITEMA it;
    LRESULT ret;

    memset(&it, 0, sizeof(it));
    it.mask = TVIF_CHILDREN;
    it.hItem = h;
    ret = SendMessageA(t, TVM_GETITEMA, 0, (LPARAM)&it);
    *out = it.cChildren;
    return ret;
}

/* TVM_SORTCHILDREN: tree kind, target item, recursion flag */
static void sort_row(HWND parent, int kind, int which, int recurse)
{
    static const char *kind_names[] = { "full", "empty", "root-only", "root-child", "deep",
                                        "root-explicit1", "root-child-explicit0" };
    static const char *which_names[] = { "NULL", "TVI_ROOT", "root", "Wasp", "Vacuum", "Caribou" };
    HTREEITEM root = NULL, wasp = NULL, vac = NULL, car = NULL, target;
    char order[512];
    HWND t;
    LRESULT ret;

    t = make_tree(parent, DEFAULT_STYLE);
    reset_names();

    if (kind == 0)
    {
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        wasp = add_item(t, root, TVI_LAST, "Wasp");
        car = add_item(t, root, TVI_LAST, "Caribou");
        vac = add_item(t, wasp, TVI_LAST, "Vacuum");
        add_item(t, wasp, TVI_LAST, "Ocelot");
        add_item(t, car, TVI_LAST, "Newspaper");
        add_item(t, car, TVI_LAST, "Litter bin");
    }
    else if (kind == 2)
    {
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
    }
    else if (kind == 3)
    {
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        wasp = add_item(t, root, TVI_LAST, "Wasp");
    }
    else if (kind == 4)
    {
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        wasp = add_item(t, root, TVI_LAST, "Wasp");
        vac = add_item(t, wasp, TVI_LAST, "Vacuum");
        add_item(t, vac, TVI_LAST, "Zulu");
        add_item(t, vac, TVI_LAST, "Alpha");
    }
    else if (kind == 5)
    {
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        set_kids(t, root, 1);
    }
    else if (kind == 6)
    {
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        wasp = add_item(t, root, TVI_LAST, "Wasp");
        set_kids(t, root, 0);
    }

    add_name(root, "root");
    add_name(wasp, "Wasp");
    add_name(vac, "Vacuum");
    add_name(car, "Caribou");

    switch (which)
    {
    case 0: target = NULL; break;
    case 1: target = TVI_ROOT; break;
    case 2: target = root; break;
    case 3: target = wasp; break;
    case 4: target = vac; break;
    default: target = car; break;
    }

    ret = SendMessageA(t, TVM_SORTCHILDREN, recurse, (LPARAM)target);
    printf("TVM_SORTCHILDREN: tree=%s target=%s recurse=%d: ret=%d: order=%s\n",
           kind_names[kind], which_names[which], recurse, (int)ret, order_of(t, order));
    DestroyWindow(t);
}

/* TVM_HITTEST on the column left of the text: style, item, x offset from the text */
static void hit_row(HWND parent, int style_kind, int item_kind, int offset)
{
    static const char *style_names[] = { "default", "no-buttons", "buttons-only", "plain" };
    static const char *item_names[] = { "root-expanded", "root-collapsed", "child-leaf", "root-alone",
                                        "root-alone-explicit1", "grandchild-leaf" };
    static const DWORD styles[] = {
        TVS_LINESATROOT | TVS_HASLINES | TVS_HASBUTTONS,
        TVS_LINESATROOT | TVS_HASLINES,
        TVS_HASBUTTONS,
        0
    };
    HTREEITEM root, child = NULL, grand = NULL, item;
    TVHITTESTINFO ht;
    RECT rc;
    HWND t;
    BOOL got;
    LRESULT ret;

    t = make_tree(parent, styles[style_kind]);
    reset_names();

    root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
    if (item_kind != 3 && item_kind != 4)
        child = add_item(t, root, TVI_LAST, "child");
    if (item_kind == 4)
        set_kids(t, root, 1);
    if (item_kind == 5)
        grand = add_item(t, child, TVI_LAST, "grand");
    if (item_kind == 0 || item_kind == 2 || item_kind == 5)
        SendMessageA(t, TVM_EXPAND, TVE_EXPAND, (LPARAM)root);
    if (item_kind == 5)
        SendMessageA(t, TVM_EXPAND, TVE_EXPAND, (LPARAM)child);
    add_name(root, "root");
    add_name(child, "child");
    add_name(grand, "grand");

    item = (item_kind == 2) ? child : (item_kind == 5) ? grand : root;
    memset(&rc, 0, sizeof(rc));
    *(HTREEITEM *)&rc = item;
    got = (BOOL)SendMessageA(t, TVM_GETITEMRECT, TRUE, (LPARAM)&rc);
    if (!got)
    {
        printf("TVM_HITTEST: style=%s item=%s offset=%d: rect=0: no hit test\n",
               style_names[style_kind], item_names[item_kind], offset);
        DestroyWindow(t);
        return;
    }

    memset(&ht, 0, sizeof(ht));
    ht.pt.x = rc.left + offset;
    ht.pt.y = (rc.top + rc.bottom) / 2;
    ret = SendMessageA(t, TVM_HITTEST, 0, (LPARAM)&ht);
    printf("TVM_HITTEST: style=%s item=%s offset=%d: rect=1: ret=%s flags=0x%x hItem=%s\n",
           style_names[style_kind], item_names[item_kind], offset,
           name_of((HTREEITEM)ret), (unsigned)ht.flags, name_of(ht.hItem));
    DestroyWindow(t);
}

/* TVM_GETITEM cChildren after a sequence of steps, numbered as in the report */
static void cc_row(HWND parent, int id)
{
    HTREEITEM root = NULL, c1 = NULL, c2 = NULL;
    const char *label = "";
    int kids = -1;
    LRESULT ret;
    HWND t;

    t = make_tree(parent, DEFAULT_STYLE);
    reset_names();

    switch (id)
    {
    case 1:
        label = "auto root-child delete-child";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c1);
        break;
    case 2:
        label = "auto root-child no-step";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        break;
    case 3:
        label = "auto root-alone insert-child";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        break;
    case 4:
        label = "auto root-child insert-second";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        c2 = add_item(t, root, TVI_LAST, "child2");
        break;
    case 5:
        label = "explicit1 root-child delete-child";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        set_kids(t, root, 1);
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c1);
        break;
    case 6:
        label = "explicit1 root-alone";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        set_kids(t, root, 1);
        break;
    case 7:
        label = "explicit0 root-child";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        set_kids(t, root, 0);
        break;
    case 8:
        label = "explicit2 root-child delete-child";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        set_kids(t, root, 2);
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c1);
        break;
    case 9:
        label = "explicit1 root-child delete-child set0";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        set_kids(t, root, 1);
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c1);
        set_kids(t, root, 0);
        break;
    case 10:
        label = "explicit1 root-child delete-child insert-second";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        set_kids(t, root, 1);
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c1);
        c2 = add_item(t, root, TVI_LAST, "child2");
        break;
    case 11:
        label = "explicit1 root-child expand delete-child";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        set_kids(t, root, 1);
        SendMessageA(t, TVM_EXPAND, TVE_EXPAND, (LPARAM)root);
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c1);
        break;
    case 12:
        label = "auto two-children delete-one";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        c2 = add_item(t, root, TVI_LAST, "child2");
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c1);
        break;
    case 13:
        label = "auto two-children delete-both";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        c2 = add_item(t, root, TVI_LAST, "child2");
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c1);
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c2);
        break;
    case 15:
        label = "explicit2 root-child no-step";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        set_kids(t, root, 2);
        break;
    case 16:
        label = "explicit0 root-alone insert-child";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        set_kids(t, root, 0);
        c1 = add_item(t, root, TVI_LAST, "child");
        break;
    default:
        label = "explicit1 two-children delete-both";
        root = add_item(t, TVI_ROOT, TVI_ROOT, "root");
        c1 = add_item(t, root, TVI_LAST, "child");
        c2 = add_item(t, root, TVI_LAST, "child2");
        set_kids(t, root, 1);
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c1);
        SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)c2);
        break;
    }

    ret = get_kids(t, root, &kids);
    printf("TVM_GETITEMA cChildren: %s: ret=%d: cChildren=%d\n", label, (int)ret, kids);
    DestroyWindow(t);
}

static void run_pass(const char *pass)
{
    HWND parent;

    printf("pass %s\n", pass);
    parent = CreateWindowExA(0, "STATIC", "", WS_POPUP, 0, 0, 200, 200,
                             NULL, NULL, GetModuleHandleA(NULL), NULL);

    sort_row(parent, 0, 0, 0);
    sort_row(parent, 0, 0, 1);
    sort_row(parent, 0, 1, 0);
    sort_row(parent, 0, 2, 0);
    sort_row(parent, 0, 2, 1);
    sort_row(parent, 0, 4, 0);
    sort_row(parent, 1, 0, 0);
    sort_row(parent, 1, 1, 0);
    sort_row(parent, 2, 2, 0);
    sort_row(parent, 2, 2, 1);
    sort_row(parent, 3, 0, 0);
    sort_row(parent, 3, 2, 0);
    sort_row(parent, 3, 2, 1);
    sort_row(parent, 0, 3, 1);
    sort_row(parent, 0, 5, 1);
    sort_row(parent, 2, 0, 0);
    sort_row(parent, 4, 4, 0);
    sort_row(parent, 4, 2, 1);
    sort_row(parent, 5, 2, 0);
    sort_row(parent, 6, 2, 0);

    hit_row(parent, 0, 4, -1);
    hit_row(parent, 0, 5, -1);
    hit_row(parent, 0, 0, -5);
    hit_row(parent, 2, 0, -5);
    hit_row(parent, 0, 0, -1);
    hit_row(parent, 0, 1, -1);
    hit_row(parent, 0, 2, -1);
    hit_row(parent, 0, 3, -1);
    hit_row(parent, 0, 0, 0);
    hit_row(parent, 0, 2, 0);
    hit_row(parent, 1, 0, -1);
    hit_row(parent, 2, 0, -1);
    hit_row(parent, 3, 0, -1);

    cc_row(parent, 1);
    cc_row(parent, 3);
    cc_row(parent, 4);
    cc_row(parent, 5);
    cc_row(parent, 6);
    cc_row(parent, 7);
    cc_row(parent, 8);
    cc_row(parent, 9);
    cc_row(parent, 11);
    cc_row(parent, 12);
    cc_row(parent, 13);
    cc_row(parent, 14);
    cc_row(parent, 15);
    cc_row(parent, 16);

    DestroyWindow(parent);
}

static void init_common(void)
{
    INITCOMMONCONTROLSEX icc;
    HMODULE comctl = LoadLibraryA("comctl32.dll");
    FARPROC p_init = GetProcAddress(comctl, "InitCommonControlsEx");

    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_TREEVIEW_CLASSES;
    ((BOOL (WINAPI *)(const INITCOMMONCONTROLSEX *))p_init)(&icc);
}

/* Version 6 of comctl32 only loads under an activation context with a manifest */
static void run_v6(void)
{
    ACTCTX_SECTION_KEYED_DATA data;
    ACTCTXA ctx;
    ULONG_PTR cookie = 0;
    HANDLE hctx = INVALID_HANDLE_VALUE;
    HMODULE hmod;
    DWORD written = 0;
    HANDLE file;
    BOOL ok;
    int flag;
    char label[64];

    sprintf(manifest_name, "r8_cc6_%lu.manifest", (unsigned long)GetCurrentProcessId());
    file = CreateFileA(manifest_name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        printf("pass v6: manifest not created\n");
        return;
    }
    ok = WriteFile(file, manifest_text, (DWORD)strlen(manifest_text), &written, NULL);
    CloseHandle(file);
    if (!ok || written != strlen(manifest_text))
    {
        DeleteFileA(manifest_name);
        printf("pass v6: manifest not written\n");
        return;
    }

    memset(&ctx, 0, sizeof(ctx));
    ctx.cbSize = sizeof(ctx);
    ctx.lpSource = manifest_name;
    hctx = CreateActCtxA(&ctx);
    ok = (hctx != INVALID_HANDLE_VALUE) && ActivateActCtx(hctx, &cookie);

    /* Drop the version 5 copy, then load the one the context names */
    hmod = GetModuleHandleA("comctl32.dll");
    if (hmod)
        FreeLibrary(hmod);
    init_common();

    memset(&data, 0, sizeof(data));
    data.cbSize = sizeof(data);
    flag = ok && FindActCtxSectionStringA(0, NULL, ACTIVATION_CONTEXT_SECTION_DLL_REDIRECTION,
                                          "comctl32.dll", &data);
    sprintf(label, "v6 context=%d", flag ? 1 : 0);
    run_pass(label);

    if (ok)
        DeactivateActCtx(0, cookie);
    if (hctx != INVALID_HANDLE_VALUE)
        ReleaseActCtx(hctx);
    DeleteFileA(manifest_name);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    init_common();
    run_pass("v5");
    run_v6();
    return 0;
}
