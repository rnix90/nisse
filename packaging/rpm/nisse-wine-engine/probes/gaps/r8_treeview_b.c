/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>
#include <commctrl.h>

#if defined(__i386__) || defined(_M_IX86)
#define ARCH "x86"
#elif defined(__aarch64__) || defined(_M_ARM64)
#define ARCH "arm64"
#else
#define ARCH "amd64"
#endif

/* Documented value of I_CHILDRENAUTO (version 6), not defined in commctrl.h */
#ifndef I_CHILDRENAUTO
#define I_CHILDRENAUTO (-2)
#endif

#define TREE_STYLE (TVS_LINESATROOT | TVS_HASLINES | TVS_HASBUTTONS)

static const char *pass = "v5";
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

static void hit_at(HWND t, const char *what, HTREEITEM root, int x);

static HWND make_tree(HWND parent)
{
    return CreateWindowExA(WS_EX_CLIENTEDGE, "SysTreeView32", NULL,
                           WS_CHILD | WS_VISIBLE | TREE_STYLE,
                           0, 0, 120, 100, parent, (HMENU)100,
                           GetModuleHandleA(NULL), NULL);
}

/* Inserts an item; kids is used only when mask contains TVIF_CHILDREN */
static HTREEITEM insert_a(HWND t, HTREEITEM parent, const char *text, UINT mask, int kids)
{
    TVINSERTSTRUCTA ins;

    memset(&ins, 0, sizeof(ins));
    ins.hParent = parent;
    ins.hInsertAfter = TVI_LAST;
    ins.item.mask = TVIF_TEXT | mask;
    ins.item.pszText = (char *)text;
    ins.item.cChildren = kids;
    return (HTREEITEM)SendMessageA(t, TVM_INSERTITEMA, 0, (LPARAM)&ins);
}

static HTREEITEM insert_w(HWND t, HTREEITEM parent, const wchar_t *text, UINT mask, int kids)
{
    TVINSERTSTRUCTW ins;

    memset(&ins, 0, sizeof(ins));
    ins.hParent = parent;
    ins.hInsertAfter = TVI_LAST;
    ins.item.mask = TVIF_TEXT | mask;
    ins.item.pszText = (wchar_t *)text;
    ins.item.cChildren = kids;
    return (HTREEITEM)SendMessageW(t, TVM_INSERTITEMW, 0, (LPARAM)&ins);
}

static void set_a(HWND t, HTREEITEM h, int kids)
{
    TVITEMA it;

    memset(&it, 0, sizeof(it));
    it.mask = TVIF_CHILDREN;
    it.hItem = h;
    it.cChildren = kids;
    SendMessageA(t, TVM_SETITEMA, 0, (LPARAM)&it);
}

static void set_w(HWND t, HTREEITEM h, int kids)
{
    TVITEMW it;

    memset(&it, 0, sizeof(it));
    it.mask = TVIF_CHILDREN;
    it.hItem = h;
    it.cChildren = kids;
    SendMessageW(t, TVM_SETITEMW, 0, (LPARAM)&it);
}

static int get_a(HWND t, HTREEITEM h)
{
    TVITEMA it;

    memset(&it, 0, sizeof(it));
    it.mask = TVIF_CHILDREN;
    it.hItem = h;
    SendMessageA(t, TVM_GETITEMA, 0, (LPARAM)&it);
    return it.cChildren;
}

static int get_w(HWND t, HTREEITEM h)
{
    TVITEMW it;

    memset(&it, 0, sizeof(it));
    it.mask = TVIF_CHILDREN;
    it.hItem = h;
    SendMessageW(t, TVM_GETITEMW, 0, (LPARAM)&it);
    return it.cChildren;
}

/* Insert structure carries cChildren: the count is set at insertion */
static void case_insert(HWND parent)
{
    HWND t;
    HTREEITEM root, kid;
    int a, b;

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", TVIF_CHILDREN, 0);
    insert_a(t, root, "child", 0, 0);
    a = get_a(t, root);
    printf("TVM_INSERTITEM: %s insert cChildren 0, then one child: cChildren=%d\n", pass, a);
    DestroyWindow(t);

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", TVIF_CHILDREN, 0);
    insert_w(t, root, L"child", 0, 0);
    a = get_w(t, root);
    printf("TVM_INSERTITEMW: %s insert cChildren 0, then one child: cChildren=%d\n", pass, a);
    DestroyWindow(t);

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", TVIF_CHILDREN, 1);
    kid = insert_a(t, root, "child", 0, 0);
    SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)kid);
    a = get_a(t, root);
    printf("TVM_INSERTITEM: %s insert cChildren 1, child added and deleted: cChildren=%d\n", pass, a);
    DestroyWindow(t);

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", TVIF_CHILDREN, 1);
    kid = insert_a(t, root, "child", 0, 0);
    SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)kid);
    a = get_a(t, root);
    insert_a(t, root, "child2", 0, 0);
    b = get_a(t, root);
    printf("TVM_INSERTITEM: %s insert cChildren 1, child deleted then another added: cChildren=%d then %d\n", pass, a, b);
    DestroyWindow(t);
}

/* I_CHILDRENAUTO: the count goes back to following the children */
static void case_auto(HWND parent)
{
    HWND t;
    HTREEITEM root, kid;
    int a, b, c;

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", 0, 0);
    kid = insert_a(t, root, "child", 0, 0);
    set_a(t, root, 2);
    set_a(t, root, I_CHILDRENAUTO);
    a = get_a(t, root);
    SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)kid);
    b = get_a(t, root);
    printf("TVM_SETITEM: %s explicit 2 with a child, then I_CHILDRENAUTO: cChildren=%d, after delete=%d\n", pass, a, b);
    DestroyWindow(t);

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", 0, 0);
    kid = insert_a(t, root, "child", 0, 0);
    set_a(t, root, 1);
    SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)kid);
    set_a(t, root, I_CHILDRENAUTO);
    a = get_a(t, root);
    printf("TVM_SETITEM: %s explicit 1, child deleted, then I_CHILDRENAUTO: cChildren=%d\n", pass, a);
    DestroyWindow(t);

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", 0, 0);
    kid = insert_a(t, root, "child", 0, 0);
    set_a(t, root, I_CHILDRENAUTO);
    a = get_a(t, root);
    SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)kid);
    b = get_a(t, root);
    printf("TVM_SETITEM: %s I_CHILDRENAUTO on a root with a child, then delete: cChildren=%d, after delete=%d\n", pass, a, b);
    DestroyWindow(t);

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", 0, 0);
    insert_a(t, root, "child", 0, 0);
    set_a(t, root, 1);
    set_a(t, root, I_CHILDRENAUTO);
    a = get_a(t, root);
    printf("TVM_SETITEM: %s explicit 1 with a child, then I_CHILDRENAUTO: cChildren=%d\n", pass, a);
    DestroyWindow(t);

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", 0, 0);
    set_a(t, root, I_CHILDRENAUTO);
    a = get_a(t, root);
    kid = insert_a(t, root, "child", 0, 0);
    b = get_a(t, root);
    SendMessageA(t, TVM_DELETEITEM, 0, (LPARAM)kid);
    c = get_a(t, root);
    printf("TVM_SETITEM: %s I_CHILDRENAUTO on a childless root: cChildren=%d, after a child=%d, after delete=%d\n", pass, a, b, c);
    DestroyWindow(t);

    t = make_tree(parent);
    root = insert_w(t, TVI_ROOT, L"root", 0, 0);
    set_w(t, root, I_CHILDRENAUTO);
    a = get_w(t, root);
    insert_w(t, root, L"child", 0, 0);
    b = get_w(t, root);
    printf("TVM_SETITEMW: %s I_CHILDRENAUTO on a childless root: cChildren=%d, after a child=%d\n", pass, a, b);
    DestroyWindow(t);
}

/* Answer of the parent to TVN_GETDISPINFO for cChildren, set by the case */
static int cb_kids;

static LRESULT CALLBACK cb_parent_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_NOTIFY && ((NMHDR *)lp)->code == TVN_GETDISPINFOA)
    {
        NMTVDISPINFOA *di = (NMTVDISPINFOA *)lp;

        di->item.mask |= TVIF_CHILDREN;
        di->item.cChildren = cb_kids;
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

/* I_CHILDRENCALLBACK without a parent handler: the count is not answered */
static void case_callback_sort(HWND parent)
{
    HWND t;
    HTREEITEM root;
    LRESULT sorted;

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", TVIF_CHILDREN, I_CHILDRENCALLBACK);
    sorted = SendMessageA(t, TVM_SORTCHILDREN, 0, (LPARAM)root);
    printf("TVM_SORTCHILDREN: %s I_CHILDRENCALLBACK root without children: ret=%d\n", pass, (int)sorted);
    DestroyWindow(t);
}

/* I_CHILDRENCALLBACK answered by the parent: hit test on the button area */
static void case_callback_hit(void)
{
    HWND parent, t;
    HTREEITEM root;
    char label[64];
    int x;

    parent = CreateWindowExA(0, "R8CbParent", "", WS_POPUP, 0, 0, 200, 200,
                             NULL, NULL, GetModuleHandleA(NULL), NULL);
    for (cb_kids = 0; cb_kids <= 1; cb_kids++)
    {
        t = make_tree(parent);
        root = insert_a(t, TVI_ROOT, "root", TVIF_CHILDREN, I_CHILDRENCALLBACK);
        sprintf(label, "callback root answers %d", cb_kids);
        for (x = 0; x <= 4; x++)
            hit_at(t, label, root, x);
        printf("TVM_GETITEM: %s callback root answers %d: cChildren=%d\n", pass, cb_kids, get_a(t, root));
        DestroyWindow(t);
    }
    DestroyWindow(parent);
}

/* TVM_HITTEST on the row of root, at client x pixels from the left edge */
static void hit_at(HWND t, const char *what, HTREEITEM root, int x)
{
    RECT rc;
    TVHITTESTINFO ht;
    HTREEITEM hit;

    memset(&rc, 0, sizeof(rc));
    *(HTREEITEM *)&rc = root;
    if (!SendMessageA(t, TVM_GETITEMRECT, TRUE, (LPARAM)&rc))
    {
        printf("TVM_HITTEST: %s %s: no rect\n", pass, what);
        return;
    }
    memset(&ht, 0, sizeof(ht));
    ht.pt.x = x;
    ht.pt.y = (rc.top + rc.bottom) / 2;
    hit = (HTREEITEM)SendMessageA(t, TVM_HITTEST, 0, (LPARAM)&ht);
    printf("TVM_HITTEST: %s %s x=%d: hit=%s flags=0x%x\n", pass, what, x,
           hit ? "root" : "none", (unsigned)ht.flags);
}

static void case_hit(HWND parent)
{
    HWND t;
    HTREEITEM root;
    int x;

    t = make_tree(parent);
    root = insert_a(t, TVI_ROOT, "root", 0, 0);
    insert_a(t, root, "child", 0, 0);
    for (x = 0; x <= 4; x++)
        hit_at(t, "root with child", root, x);
    DestroyWindow(t);
}

static void run_pass(void)
{
    HWND parent;

    parent = CreateWindowExA(0, "STATIC", "", WS_POPUP, 0, 0, 200, 200,
                             NULL, NULL, GetModuleHandleA(NULL), NULL);
    case_insert(parent);
    case_auto(parent);
    case_callback_sort(parent);
    case_hit(parent);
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

    sprintf(manifest_name, "r8_ccb_%lu.manifest", (unsigned long)GetCurrentProcessId());
    file = CreateFileA(manifest_name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return;
    ok = WriteFile(file, manifest_text, (DWORD)strlen(manifest_text), &written, NULL);
    CloseHandle(file);
    if (!ok || written != strlen(manifest_text))
    {
        DeleteFileA(manifest_name);
        return;
    }

    memset(&ctx, 0, sizeof(ctx));
    ctx.cbSize = sizeof(ctx);
    ctx.lpSource = manifest_name;
    hctx = CreateActCtxA(&ctx);
    ok = (hctx != INVALID_HANDLE_VALUE) && ActivateActCtx(hctx, &cookie);

    hmod = GetModuleHandleA("comctl32.dll");
    if (hmod)
        FreeLibrary(hmod);
    init_common();

    memset(&data, 0, sizeof(data));
    data.cbSize = sizeof(data);
    flag = ok && FindActCtxSectionStringA(0, NULL, ACTIVATION_CONTEXT_SECTION_DLL_REDIRECTION,
                                          "comctl32.dll", &data);
    pass = flag ? "v6" : "v6-not-active";
    run_pass();
    if (flag)
        case_callback_hit();

    if (ok)
        DeactivateActCtx(0, cookie);
    if (hctx != INVALID_HANDLE_VALUE)
        ReleaseActCtx(hctx);
    DeleteFileA(manifest_name);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    WNDCLASSA wc;

    init_common();
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = cb_parent_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "R8CbParent";
    RegisterClassA(&wc);
    pass = "v5";
    run_pass();
    run_v6();
    return 0;
}
