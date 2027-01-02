/* SPDX-License-Identifier: LGPL-2.1-or-later */

#define COBJMACROS
#define CONST_VTABLE
#define INITGUID

#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <objbase.h>
#include <ocidl.h>
#include <shlobj.h>
#include <shobjidl.h>

static HWND hwnd;
static char keybuf[2048];

/* Hidden parent window, as in the test */
static void setup_window(void)
{
    WNDCLASSW wc;

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"r6ebtest";
    RegisterClassW(&wc);
    hwnd = CreateWindowExW(0, L"r6ebtest", NULL, 0, 0, 0, 500, 500, NULL, NULL, NULL, NULL);
}

/* Process queued messages */
static void pump(void)
{
    MSG msg;

    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

/* Let the control finish navigating, about one second */
static void settle(void)
{
    int i;

    for (i = 0; i < 10; i++)
    {
        Sleep(100);
        pump();
    }
}

static void init_peb(IExplorerBrowser *peb)
{
    RECT rc;
    HRESULT hr;

    SetRect(&rc, 0, 0, 500, 500);
    hr = IExplorerBrowser_Initialize(peb, hwnd, &rc, NULL);
    if (FAILED(hr))
        printf("Initialize: 500x500: 0x%08lX\n", (unsigned long)hr);
}

/* Browse to the desktop folder and wait for the view */
static void browse_desktop(IExplorerBrowser *peb, const char *label)
{
    LPITEMIDLIST pidl = NULL;
    HRESULT hr;

    SHGetSpecialFolderLocation(hwnd, CSIDL_DESKTOP, &pidl);
    hr = IExplorerBrowser_BrowseToIDList(peb, pidl, 0);
    ILFree(pidl);
    printf("BrowseToIDList: %s: 0x%08lX\n", label, (unsigned long)hr);
    settle();
}

static HRESULT create_peb(IExplorerBrowser **peb)
{
    HRESULT hr;

    hr = CoCreateInstance(&CLSID_ExplorerBrowser, NULL, CLSCTX_INPROC_SERVER,
                          &IID_IExplorerBrowser, (void **)peb);
    if (FAILED(hr))
        printf("CoCreateInstance: ExplorerBrowser: 0x%08lX\n", (unsigned long)hr);
    return hr;
}

/* Interface queries on the browser object */
static void qi_row(const char *state, IExplorerBrowser *peb, const char *name, REFIID riid)
{
    IUnknown *p = NULL;
    HRESULT hr;

    hr = IExplorerBrowser_QueryInterface(peb, riid, (void **)&p);
    printf("QueryInterface: %s: %s: 0x%08lX: %s\n", state, name, (unsigned long)hr,
           p ? "pointer" : "null");
    if (p)
        IUnknown_Release(p);
}
#define QI_ROW(state, name) qi_row(state, peb, #name, &IID_##name)

/* GetCurrentView for one IID */
static void gcv_row(const char *state, IExplorerBrowser *peb, const char *name, REFIID riid)
{
    IUnknown *p = NULL;
    HRESULT hr;

    hr = IExplorerBrowser_GetCurrentView(peb, riid, (void **)&p);
    printf("GetCurrentView: %s: %s: 0x%08lX: %s\n", state, name, (unsigned long)hr,
           p ? "pointer" : "null");
    if (p)
        IUnknown_Release(p);
}
#define GCV_ROW(state, name) gcv_row(state, peb, #name, &IID_##name)

static void test_interfaces(void)
{
    IExplorerBrowser *peb = NULL;
    ULONG ref;

    printf("== interfaces ==\n");
    if (FAILED(create_peb(&peb)))
        return;

    QI_ROW("fresh", IUnknown);
    QI_ROW("fresh", IExplorerBrowser);
    QI_ROW("fresh", IShellBrowser);
    QI_ROW("fresh", IOleWindow);
    QI_ROW("fresh", ICommDlgBrowser);
    QI_ROW("fresh", ICommDlgBrowser2);
    QI_ROW("fresh", ICommDlgBrowser3);
    QI_ROW("fresh", IServiceProvider);
    QI_ROW("fresh", IObjectWithSite);
    QI_ROW("fresh", IConnectionPointContainer);
    QI_ROW("fresh", IOleObject);
    QI_ROW("fresh", IViewObject);
    QI_ROW("fresh", IViewObject2);
    QI_ROW("fresh", IViewObjectEx);
    QI_ROW("fresh", IConnectionPoint);
    QI_ROW("fresh", IShellView);
    QI_ROW("fresh", INameSpaceTreeControlEvents);
    QI_ROW("fresh", IInputObject);
    QI_ROW("fresh", IPersistFolder);
    GCV_ROW("fresh", IUnknown);
    GCV_ROW("fresh", IShellView);

    init_peb(peb);
    QI_ROW("initialized", IServiceProvider);
    QI_ROW("initialized", IConnectionPointContainer);
    QI_ROW("initialized", IInputObject);
    QI_ROW("initialized", IObjectWithSite);
    QI_ROW("initialized", IShellView);
    QI_ROW("initialized", IPersistFolder);
    QI_ROW("initialized", ICommDlgBrowser3);

    browse_desktop(peb, "desktop, flags 0");
    GCV_ROW("browsed", IUnknown);
    GCV_ROW("browsed", IShellView);
    GCV_ROW("browsed", IShellView2);
    GCV_ROW("browsed", IFolderView);
    GCV_ROW("browsed", IPersistFolder);
    GCV_ROW("browsed", IPersistFolder2);
    GCV_ROW("browsed", ICommDlgBrowser);
    GCV_ROW("browsed", IServiceProvider);

    IExplorerBrowser_Destroy(peb);
    ref = IExplorerBrowser_Release(peb);
}

/* TranslateAcceleratorIO with one message */
static HRESULT ta(IInputObject *pio, UINT msg, WPARAM wp, LPARAM lp, HWND h)
{
    MSG m;

    memset(&m, 0, sizeof(m));
    m.hwnd = h;
    m.message = msg;
    m.wParam = wp;
    m.lParam = lp;
    return IInputObject_TranslateAcceleratorIO(pio, &m);
}

static void ta_row(const char *state, IInputObject *pio, const char *label,
                   UINT msg, WPARAM wp, LPARAM lp, HWND h)
{
    HRESULT hr = ta(pio, msg, wp, lp, h);

    printf("TranslateAcceleratorIO: %s: %s: 0x%08lX\n", state, label, (unsigned long)hr);
}

static void hf_row(const char *state, IInputObject *pio)
{
    HRESULT hr = IInputObject_HasFocusIO(pio);

    printf("HasFocusIO: %s: 0x%08lX\n", state, (unsigned long)hr);
}

/* UIActivateIO with a WM_KEYDOWN VK_F5 message, no output */
static HRESULT ui_quiet(IInputObject *pio, BOOL act)
{
    MSG m;

    memset(&m, 0, sizeof(m));
    m.hwnd = hwnd;
    m.message = WM_KEYDOWN;
    m.wParam = VK_F5;
    return IInputObject_UIActivateIO(pio, act, &m);
}

static void ui_row(const char *state, IInputObject *pio, BOOL act)
{
    HRESULT hr = ui_quiet(pio, act);

    printf("UIActivateIO: %s: %s: 0x%08lX\n", state, act ? "TRUE" : "FALSE",
           (unsigned long)hr);
}

/* Every key code 0 to 255 with WM_KEYDOWN: lists the codes that answer S_OK.
 * mode 0: no activation; 1: TRUE; 2: FALSE; 3: TRUE then FALSE, each once before the sweep */
static void sweep_row(const char *state, IInputObject *pio, int mode)
{
    WPARAM key;
    int s_false_n = 0, other_n = 0;
    HRESULT first_other = 0;
    char *p = keybuf;

    if (mode == 1 || mode == 3)
        ui_quiet(pio, TRUE);
    if (mode == 2 || mode == 3)
        ui_quiet(pio, FALSE);

    keybuf[0] = '\0';
    for (key = 0; key < 256; key++)
    {
        HRESULT hr;

        pump();
        hr = ta(pio, WM_KEYDOWN, key, 0, hwnd);
        if (hr == S_OK)
            p += sprintf(p, " %02X", (unsigned)key);
        else if (hr == S_FALSE)
            s_false_n++;
        else
        {
            if (!other_n)
                first_other = hr;
            other_n++;
        }
    }
    printf("TranslateAcceleratorIO sweep: %s: WM_KEYDOWN: S_OK keys:%s; S_FALSE count %d; "
           "other count %d first other 0x%08lX\n", state, keybuf, s_false_n, other_n,
           (unsigned long)first_other);
}

/* A fresh browser at the desktop, then one sweep: the sweeps do not share state */
static void test_sweep(int mode, const char *state)
{
    IExplorerBrowser *peb = NULL;
    IInputObject *pio = NULL;
    ULONG ref;

    if (FAILED(create_peb(&peb)))
        return;
    if (FAILED(IExplorerBrowser_QueryInterface(peb, &IID_IInputObject, (void **)&pio)))
    {
        IExplorerBrowser_Release(peb);
        return;
    }
    init_peb(peb);
    browse_desktop(peb, state);
    sweep_row(state, pio, mode);

    IInputObject_Release(pio);
    IExplorerBrowser_Destroy(peb);
    ref = IExplorerBrowser_Release(peb);
}

static void test_input_object(void)
{
    IExplorerBrowser *peb = NULL;
    IInputObject *pio = NULL;
    HRESULT hr;
    ULONG ref;

    printf("== IInputObject ==\n");
    if (FAILED(create_peb(&peb)))
        return;

    hr = IExplorerBrowser_QueryInterface(peb, &IID_IInputObject, (void **)&pio);
    printf("QueryInterface: IInputObject: 0x%08lX\n", (unsigned long)hr);
    if (FAILED(hr))
    {
        IExplorerBrowser_Release(peb);
        return;
    }

    /* Before Initialize */
    hf_row("fresh", pio);
    ta_row("fresh", pio, "WM_KEYDOWN VK_F5", WM_KEYDOWN, VK_F5, 0, hwnd);
    ui_row("fresh", pio, TRUE);
    hf_row("fresh after activate TRUE", pio);
    ta_row("fresh after activate TRUE", pio, "WM_KEYDOWN VK_F5", WM_KEYDOWN, VK_F5, 0, hwnd);
    ui_row("fresh after activate TRUE", pio, FALSE);
    hf_row("fresh after activate TRUE then FALSE", pio);

    /* After Initialize, before browsing */
    init_peb(peb);
    hf_row("initialized", pio);
    ta_row("initialized", pio, "WM_KEYDOWN VK_F5", WM_KEYDOWN, VK_F5, 0, hwnd);
    ui_row("initialized", pio, TRUE);
    hf_row("initialized after activate TRUE", pio);
    ta_row("initialized after activate TRUE", pio, "WM_KEYDOWN VK_F5", WM_KEYDOWN, VK_F5, 0, hwnd);
    ui_row("initialized after activate TRUE", pio, FALSE);
    hf_row("initialized after activate TRUE then FALSE", pio);

    /* After browsing to the desktop */
    browse_desktop(peb, "desktop, flags 0 (IInputObject)");
    hf_row("browsed", pio);
    ui_row("browsed", pio, TRUE);
    hf_row("browsed after activate TRUE", pio);
    ta_row("browsed after activate TRUE", pio, "WM_KEYDOWN VK_F5", WM_KEYDOWN, VK_F5, 0, hwnd);
    ui_row("browsed after activate TRUE", pio, FALSE);
    ui_row("browsed after activate FALSE", pio, TRUE);
    ui_row("browsed after activate TRUE again", pio, TRUE);
    ta_row("browsed after activate TRUE twice", pio, "WM_KEYDOWN VK_F5", WM_KEYDOWN, VK_F5, 0, hwnd);

    /* One input changed at a time, while active */
    ta_row("browsed active", pio, "WM_KEYDOWN VK_RETURN", WM_KEYDOWN, VK_RETURN, 0, hwnd);
    ta_row("browsed active", pio, "WM_SYSKEYDOWN VK_F5", WM_SYSKEYDOWN, VK_F5, 0, hwnd);
    ta_row("browsed active", pio, "WM_KEYUP VK_F5", WM_KEYUP, VK_F5, 0, hwnd);
    ta_row("browsed active", pio, "WM_CHAR 'A'", WM_CHAR, 'A', 0, hwnd);
    ta_row("browsed active", pio, "WM_KEYDOWN VK_F5 repeat bit", WM_KEYDOWN, VK_F5,
           0x40000001, hwnd);
    ta_row("browsed active", pio, "WM_KEYDOWN VK_F5 NULL window", WM_KEYDOWN, VK_F5, 0, NULL);

    /* After IExplorerBrowser::Destroy */
    IExplorerBrowser_Destroy(peb);
    hf_row("destroyed", pio);
    ta_row("destroyed", pio, "WM_KEYDOWN VK_F5", WM_KEYDOWN, VK_F5, 0, hwnd);
    ui_row("destroyed", pio, TRUE);

    IInputObject_Release(pio);
    ref = IExplorerBrowser_Release(peb);
}

/* IShellBrowser::SendControlMsg with an optional result pointer */
static void scm_row(const char *state, IShellBrowser *psb, const char *label,
                    UINT id, UINT msg, WPARAM wp, LPARAM lp, int use_ptr)
{
    LRESULT lres = 0xDEADBEEF;
    HRESULT hr;

    hr = IShellBrowser_SendControlMsg(psb, id, msg, wp, lp, use_ptr ? &lres : NULL);
    if (!use_ptr)
        printf("SendControlMsg: %s: %s: 0x%08lX: lres not requested\n", state, label,
               (unsigned long)hr);
    else if (lres == (LRESULT)0xDEADBEEF)
        printf("SendControlMsg: %s: %s: 0x%08lX: lres unchanged\n", state, label,
               (unsigned long)hr);
    else
        printf("SendControlMsg: %s: %s: 0x%08lX: lres %lld\n", state, label,
               (unsigned long)hr, (long long)lres);
}

static void gcw_row(const char *state, IShellBrowser *psb, const char *label, UINT id)
{
    HWND h = (HWND)0xdeadbeef;
    HRESULT hr;

    hr = IShellBrowser_GetControlWindow(psb, id, &h);
    printf("GetControlWindow: %s: %s: 0x%08lX: %s\n", state, label, (unsigned long)hr,
           h == NULL ? "null" : (h == (HWND)0xdeadbeef ? "unchanged" : "set"));
}

static void getwin_row(const char *state, IShellBrowser *psb)
{
    HWND h = (HWND)0xdeadbeef;
    HRESULT hr;

    hr = IShellBrowser_GetWindow(psb, &h);
    printf("GetWindow: %s: 0x%08lX: %s\n", state, (unsigned long)hr,
           h == NULL ? "null" : (h == (HWND)0xdeadbeef ? "unchanged"
           : (GetParent(h) == hwnd ? "child of parent window" : "other window")));
}

static void qav_row(const char *state, IShellBrowser *psb)
{
    IShellView *view = NULL;
    HRESULT hr;

    hr = IShellBrowser_QueryActiveShellView(psb, &view);
    printf("QueryActiveShellView: %s: 0x%08lX: %s\n", state, (unsigned long)hr,
           view ? "pointer" : "null");
    if (view)
        IShellView_Release(view);
}

/* Shell browser id sweep, ids 0 to 63 with msg 0: SendControlMsg or GetControlWindow */
static void id_sweep(const char *state, IShellBrowser *psb, int use_scm)
{
    UINT id;
    int other_n = 0, set_n = 0;
    HRESULT first_other = 0;
    char *p = keybuf;

    keybuf[0] = '\0';
    for (id = 0; id < 64; id++)
    {
        HRESULT hr;

        if (use_scm)
        {
            LRESULT lres = 0xDEADBEEF;

            hr = IShellBrowser_SendControlMsg(psb, id, 0, 0, 0, &lres);
            if (lres != 0 && lres != (LRESULT)0xDEADBEEF)
                set_n++;
        }
        else
        {
            HWND h = (HWND)0xdeadbeef;

            hr = IShellBrowser_GetControlWindow(psb, id, &h);
            if (h != NULL && h != (HWND)0xdeadbeef)
                set_n++;
        }
        if (hr == S_OK)
            p += sprintf(p, " %u", (unsigned)id);
        else
        {
            if (!other_n)
                first_other = hr;
            other_n++;
        }
    }
    if (other_n == 0)
        strcpy(keybuf, " all 0-63");
    if (use_scm)
        printf("SendControlMsg id sweep: %s: msg 0: S_OK ids:%s; other count %d first other "
               "0x%08lX; lres set count %d\n", state, keybuf, other_n,
               (unsigned long)first_other, set_n);
    else
        printf("GetControlWindow id sweep: %s: S_OK ids:%s; other count %d first other "
               "0x%08lX; hwnd set count %d\n", state, keybuf, other_n,
               (unsigned long)first_other, set_n);
}

/* Shell browser rows before Initialize and after Initialize, no browsing */
static void test_shell_browser(void)
{
    IExplorerBrowser *peb = NULL;
    IShellBrowser *psb = NULL;
    HRESULT hr;
    ULONG ref;

    printf("== IShellBrowser ==\n");
    if (FAILED(create_peb(&peb)))
        return;

    hr = IExplorerBrowser_QueryInterface(peb, &IID_IShellBrowser, (void **)&psb);
    printf("QueryInterface: IShellBrowser: 0x%08lX\n", (unsigned long)hr);
    if (FAILED(hr))
    {
        IExplorerBrowser_Release(peb);
        return;
    }

    /* Before Initialize */
    scm_row("fresh", psb, "FCW_STATUS msg 0 lres", FCW_STATUS, 0, 0, 0, 1);
    scm_row("fresh", psb, "FCW_TOOLBAR TB_CHECKBUTTON wParam 1 TRUE lres", FCW_TOOLBAR,
            WM_USER + 2, 1, TRUE, 1);
    scm_row("fresh", psb, "FCW_STATUS msg 0 NULL", FCW_STATUS, 0, 0, 0, 0);
    scm_row("fresh", psb, "FCW_TREE msg 0 NULL", FCW_TREE, 0, 0, 0, 0);
    scm_row("fresh", psb, "FCW_PROGRESS msg 0 NULL", FCW_PROGRESS, 0, 0, 0, 0);
    scm_row("fresh", psb, "FCW_TOOLBAR msg 0 lres", FCW_TOOLBAR, 0, 0, 0, 1);
    scm_row("fresh", psb, "id 1234 msg 0 lres", 1234, 0, 0, 0, 1);
    scm_row("fresh", psb, "FCW_INTERNETBAR msg 0 lres", FCW_INTERNETBAR, 0, 0, 0, 1);
    scm_row("fresh", psb, "id 0 msg 0 lres", 0, 0, 0, 0, 1);
    scm_row("fresh", psb, "FCW_TOOLBAR msg 0 NULL", FCW_TOOLBAR, 0, 0, 0, 0);
    gcw_row("fresh", psb, "FCW_TOOLBAR", FCW_TOOLBAR);
    gcw_row("fresh", psb, "FCW_STATUS", FCW_STATUS);
    gcw_row("fresh", psb, "FCW_TREE", FCW_TREE);
    gcw_row("fresh", psb, "FCW_PROGRESS", FCW_PROGRESS);
    getwin_row("fresh", psb);
    qav_row("fresh", psb);
    id_sweep("fresh", psb, 1);
    id_sweep("fresh", psb, 0);

    /* After Initialize, before browsing */
    init_peb(peb);
    scm_row("initialized", psb, "FCW_STATUS msg 0 NULL", FCW_STATUS, 0, 0, 0, 0);
    scm_row("initialized", psb, "FCW_TOOLBAR msg 0 lres", FCW_TOOLBAR, 0, 0, 0, 1);
    scm_row("initialized", psb, "FCW_STATUS msg 0 lres", FCW_STATUS, 0, 0, 0, 1);
    scm_row("initialized", psb, "id 1234 msg 0 lres", 1234, 0, 0, 0, 1);
    scm_row("initialized", psb, "FCW_TOOLBAR TB_CHECKBUTTON wParam 1 TRUE lres", FCW_TOOLBAR,
            WM_USER + 2, 1, TRUE, 1);
    hr = IShellBrowser_SetStatusTextSB(psb, NULL);
    printf("SetStatusTextSB: initialized: NULL: 0x%08lX\n", (unsigned long)hr);
    hr = IShellBrowser_ContextSensitiveHelp(psb, FALSE);
    printf("ContextSensitiveHelp: initialized: FALSE: 0x%08lX\n", (unsigned long)hr);
    hr = IShellBrowser_EnableModelessSB(psb, TRUE);
    printf("EnableModelessSB: initialized: TRUE: 0x%08lX\n", (unsigned long)hr);
    hr = IShellBrowser_SetToolbarItems(psb, NULL, 1, 1);
    printf("SetToolbarItems: initialized: NULL 1 1: 0x%08lX\n", (unsigned long)hr);
    gcw_row("initialized", psb, "FCW_TOOLBAR", FCW_TOOLBAR);
    getwin_row("initialized", psb);
    qav_row("initialized", psb);

    IShellBrowser_Release(psb);
    IExplorerBrowser_Destroy(peb);
    ref = IExplorerBrowser_Release(peb);
}

/* Shell browser rows after browsing to the desktop, in a browser of its own */
static void test_shell_browsed(void)
{
    IExplorerBrowser *peb = NULL;
    IShellBrowser *psb = NULL;
    HRESULT hr;
    ULONG ref;

    printf("== IShellBrowser browsed ==\n");
    if (FAILED(create_peb(&peb)))
        return;
    hr = IExplorerBrowser_QueryInterface(peb, &IID_IShellBrowser, (void **)&psb);
    printf("QueryInterface: IShellBrowser: 0x%08lX\n", (unsigned long)hr);
    if (FAILED(hr))
    {
        IExplorerBrowser_Release(peb);
        return;
    }
    init_peb(peb);
    browse_desktop(peb, "desktop, flags 0 (IShellBrowser)");

    scm_row("browsed", psb, "FCW_STATUS msg 0 NULL", FCW_STATUS, 0, 0, 0, 0);
    scm_row("browsed", psb, "FCW_TOOLBAR msg 0 lres", FCW_TOOLBAR, 0, 0, 0, 1);
    scm_row("browsed", psb, "FCW_TREE msg 0 NULL", FCW_TREE, 0, 0, 0, 0);
    scm_row("browsed", psb, "FCW_TOOLBAR TB_CHECKBUTTON wParam 1 TRUE lres", FCW_TOOLBAR,
            WM_USER + 2, 1, TRUE, 1);
    gcw_row("browsed", psb, "FCW_TOOLBAR", FCW_TOOLBAR);
    gcw_row("browsed", psb, "FCW_TREE", FCW_TREE);
    qav_row("browsed", psb);
    id_sweep("browsed", psb, 1);
    id_sweep("browsed", psb, 0);

    IShellBrowser_Release(psb);
    IExplorerBrowser_Destroy(peb);
    ref = IExplorerBrowser_Release(peb);
}

/* Call one method of the shell browser on a new browser, then browse: does the browse still work */
static void after_call_row(int kind, const char *label)
{
    IExplorerBrowser *peb = NULL;
    IShellBrowser *psb = NULL;
    HRESULT hr = S_OK;
    LRESULT lres = 0xDEADBEEF;
    HWND h = (HWND)0xdeadbeef;
    ULONG ref;

    if (FAILED(create_peb(&peb)))
        return;
    if (FAILED(IExplorerBrowser_QueryInterface(peb, &IID_IShellBrowser, (void **)&psb)))
    {
        IExplorerBrowser_Release(peb);
        return;
    }
    init_peb(peb);

    switch (kind)
    {
    case 1: hr = IShellBrowser_SetStatusTextSB(psb, NULL); break;
    case 2: hr = IShellBrowser_ContextSensitiveHelp(psb, FALSE); break;
    case 3: hr = IShellBrowser_EnableModelessSB(psb, TRUE); break;
    case 4: hr = IShellBrowser_EnableModelessSB(psb, FALSE); break;
    case 5: hr = IShellBrowser_SetToolbarItems(psb, NULL, 1, 1); break;
    case 6: hr = IShellBrowser_SendControlMsg(psb, FCW_STATUS, 0, 0, 0, &lres); break;
    case 7: hr = IShellBrowser_SendControlMsg(psb, FCW_TOOLBAR, WM_USER + 2, 1, TRUE, &lres); break;
    case 8: hr = IShellBrowser_GetControlWindow(psb, FCW_TOOLBAR, &h); break;
    default: break;
    }
    if (kind)
        printf("call before browse: %s: 0x%08lX\n", label, (unsigned long)hr);

    browse_desktop(peb, label);

    IShellBrowser_Release(psb);
    IExplorerBrowser_Destroy(peb);
    ref = IExplorerBrowser_Release(peb);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    OleInitialize(NULL);
    setup_window();

    test_interfaces();
    test_input_object();
    test_sweep(0, "browsed no activation");
    test_sweep(1, "browsed active once");
    test_sweep(2, "browsed inactive once");
    test_sweep(3, "browsed active then inactive");
    test_shell_browser();
    test_shell_browsed();
    after_call_row(0, "after nothing");
    after_call_row(1, "after SetStatusTextSB");
    after_call_row(2, "after ContextSensitiveHelp");
    after_call_row(3, "after EnableModelessSB TRUE");
    after_call_row(4, "after EnableModelessSB FALSE");
    after_call_row(5, "after SetToolbarItems");
    after_call_row(6, "after SendControlMsg FCW_STATUS");
    after_call_row(7, "after SendControlMsg TB_CHECKBUTTON");
    after_call_row(8, "after GetControlWindow FCW_TOOLBAR");

    DestroyWindow(hwnd);
    OleUninitialize();
    return 0;
}
