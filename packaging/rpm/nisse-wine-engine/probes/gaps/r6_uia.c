/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <stdio.h>
#include <string.h>
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <ole2.h>
#include <oleauto.h>
#include <uiautomation.h>
#include <uiautomationcoreapi.h>

/* Provider used as the main provider of every node of the second table. */
struct test_prov
{
    IRawElementProviderSimple iface;
    LONG ref;
    enum ProviderOptions opts;
    BOOL hwnd_prop;
    HWND hwnd;
};

static struct test_prov main_prov;
static int root_answer;      /* WM_GETOBJECT for UiaRoot: 0 DefWindowProc, 1 NULL, 2 main provider */
static DWORD row_ex;         /* extended style of the window of the next row */

static HRESULT STDMETHODCALLTYPE prov_QueryInterface(IRawElementProviderSimple *This, REFIID riid, void **ppv)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IRawElementProviderSimple))
    {
        *ppv = This;
        IRawElementProviderSimple_AddRef(This);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE prov_AddRef(IRawElementProviderSimple *This)
{
    struct test_prov *p = CONTAINING_RECORD(This, struct test_prov, iface);
    return InterlockedIncrement(&p->ref);
}

static ULONG STDMETHODCALLTYPE prov_Release(IRawElementProviderSimple *This)
{
    struct test_prov *p = CONTAINING_RECORD(This, struct test_prov, iface);
    return InterlockedDecrement(&p->ref);
}

static HRESULT STDMETHODCALLTYPE prov_get_ProviderOptions(IRawElementProviderSimple *This, enum ProviderOptions *ret)
{
    struct test_prov *p = CONTAINING_RECORD(This, struct test_prov, iface);
    *ret = p->opts;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE prov_GetPatternProvider(IRawElementProviderSimple *This, PATTERNID id, IUnknown **ret)
{
    *ret = NULL;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE prov_GetPropertyValue(IRawElementProviderSimple *This, PROPERTYID id, VARIANT *ret)
{
    struct test_prov *p = CONTAINING_RECORD(This, struct test_prov, iface);

    VariantInit(ret);
    if (id == UIA_NativeWindowHandlePropertyId && p->hwnd_prop)
    {
        V_VT(ret) = VT_I4;
        V_I4(ret) = (LONG)(INT_PTR)p->hwnd;
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE prov_get_HostRawElementProvider(IRawElementProviderSimple *This,
        IRawElementProviderSimple **ret)
{
    *ret = NULL;
    return S_OK;
}

static IRawElementProviderSimpleVtbl prov_vtbl = {
    prov_QueryInterface,
    prov_AddRef,
    prov_Release,
    prov_get_ProviderOptions,
    prov_GetPatternProvider,
    prov_GetPropertyValue,
    prov_get_HostRawElementProvider,
};

static LRESULT CALLBACK row_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_GETOBJECT && (LONG)lp == UiaRootObjectId)
    {
        if (root_answer == 1)
            return UiaReturnRawElementProvider(hwnd, wp, lp, NULL);
        if (root_answer == 2)
            return UiaReturnRawElementProvider(hwnd, wp, lp, &main_prov.iface);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* Short name of a provider in the description: ours, or the Windows proxy's first word. */
static void short_name(const WCHAR *name, char *out, size_t size)
{
    const WCHAR *p, *end;
    size_t n = 0;

    if (wcsstr(name, L"Unidentified"))
    {
        strcpy(out, "ours");
        return;
    }
    p = wcsstr(name, L"Microsoft: ");
    p = p ? p + lstrlenW(L"Microsoft: ") : name;
    end = p;
    while (*end && *end != L' ' && *end != L'(')
        end++;
    for (; p < end && n < size - 1; p++)
        out[n++] = *p < 128 ? (char)*p : '?';
    out[n] = 0;
}

/* Print the provider labels of the description string, in the order they occur. */
static void print_tags(BSTR desc)
{
    static const WCHAR *bases[] = { L"Main", L"Nonclient", L"Hwnd", L"Override", L"Annotation" };
    const WCHAR *found_pos[10];
    char found_label[10][40];
    char found_name[10][24];
    unsigned int i, j, count = 0;
    int parent;

    for (i = 0; i < ARRAYSIZE(bases); i++)
    {
        for (parent = 0; parent < 2; parent++)
        {
            WCHAR pat[64];
            const WCHAR *p, *end;
            WCHAR name[64];
            size_t n = 0;

            if (parent)
                wsprintfW(pat, L"%s(parent link):", bases[i]);
            else
                wsprintfW(pat, L"%s:", bases[i]);
            p = wcsstr(desc, pat);
            if (!p)
                continue;
            found_pos[count] = p;
            sprintf(found_label[count], "%ls%s", bases[i], parent ? "(pl)" : "");
            p += lstrlenW(pat);
            end = wcschr(p, L'(');
            if (!end)
                end = p + lstrlenW(p);
            for (; p < end && n < ARRAYSIZE(name) - 1; p++)
                name[n++] = *p;
            name[n] = 0;
            short_name(name, found_name[count], sizeof(found_name[0]));
            count++;
        }
    }
    if (!count)
        printf(" none");
    /* sort by position in the description */
    for (i = 0; i < count; i++)
        for (j = i + 1; j < count; j++)
            if (found_pos[j] < found_pos[i])
            {
                const WCHAR *tp = found_pos[i];
                char tmp[40];
                found_pos[i] = found_pos[j];
                found_pos[j] = tp;
                strcpy(tmp, found_label[i]); strcpy(found_label[i], found_label[j]); strcpy(found_label[j], tmp);
                strcpy(tmp, found_name[i]); strcpy(found_name[i], found_name[j]); strcpy(found_name[j], tmp);
            }
    for (i = 0; i < count; i++)
        printf(" %s=%s", found_label[i], found_name[i]);
}

static void row_node(DWORD opts, BOOL hwnd_prop, DWORD style, int answer, BOOL shown, BOOL child)
{
    HWND parent = NULL, hwnd;
    HUIANODE node = NULL;
    VARIANT v;
    HRESULT hr, hr2;

    if (child)
        parent = CreateWindowExW(0, L"r6uia_row", L"parent", WS_POPUP, 0, 0, 200, 200,
                NULL, NULL, GetModuleHandleW(NULL), NULL);
    hwnd = CreateWindowExW(row_ex, L"r6uia_row", L"r6", style, 0, 0, 100, 100,
            parent, NULL, GetModuleHandleW(NULL), NULL);

    main_prov.ref = 1;
    main_prov.opts = opts;
    main_prov.hwnd_prop = hwnd_prop;
    main_prov.hwnd = hwnd;
    root_answer = answer;
    if (shown)
    {
        if (parent)
            ShowWindow(parent, SW_SHOWNOACTIVATE);
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    }

    hr = UiaNodeFromProvider(&main_prov.iface, &node);
    printf("UiaNodeFromProvider: opts=%#lx hp=%d st=%#lx ans=%d sh=%d ch=%d: hr=%#lx:",
            (unsigned long)opts, hwnd_prop, (unsigned long)style, answer, shown, child, hr);
    if (SUCCEEDED(hr) && node)
    {
        VariantInit(&v);
        hr2 = UiaGetPropertyValue(node, UIA_ProviderDescriptionPropertyId, &v);
        if (hr2 == S_OK && V_VT(&v) == VT_BSTR)
            print_tags(V_BSTR(&v));
        else
            printf(" desc_hr=%#lx", hr2);
        VariantClear(&v);
        UiaNodeRelease(node);
    }
    printf("\n");

    DestroyWindow(hwnd);
    if (parent)
        DestroyWindow(parent);
}

static void row_cache_put(IUIAutomation *uia, DWORD v)
{
    IUIAutomationCacheRequest *req = NULL;
    enum TreeScope scope = 0;
    enum AutomationElementMode mode = 0;
    HRESULT hr, hr2;

    IUIAutomation_CreateCacheRequest(uia, &req);
    hr = IUIAutomationCacheRequest_put_TreeScope(req, (enum TreeScope)v);
    hr2 = IUIAutomationCacheRequest_get_TreeScope(req, &scope);
    IUIAutomationCacheRequest_get_AutomationElementMode(req, &mode);
    printf("put_TreeScope: %#lx: hr=%#lx: scope=%#x get_hr=%#lx mode=%#x\n",
            (unsigned long)v, hr, (unsigned)scope, hr2, (unsigned)mode);
    IUIAutomationCacheRequest_Release(req);
}

static void row_cache_seq(IUIAutomation *uia, DWORD a, DWORD b)
{
    IUIAutomationCacheRequest *req = NULL;
    enum TreeScope scope = 0;
    HRESULT hr1, hr2;

    IUIAutomation_CreateCacheRequest(uia, &req);
    hr1 = IUIAutomationCacheRequest_put_TreeScope(req, (enum TreeScope)a);
    hr2 = IUIAutomationCacheRequest_put_TreeScope(req, (enum TreeScope)b);
    IUIAutomationCacheRequest_get_TreeScope(req, &scope);
    printf("put_TreeScope seq: %#lx,%#lx: hr=%#lx,%#lx: scope=%#x\n",
            (unsigned long)a, (unsigned long)b, hr1, hr2, (unsigned)scope);
    IUIAutomationCacheRequest_Release(req);
}

static void row_cache_mode(IUIAutomation *uia, DWORD v)
{
    IUIAutomationCacheRequest *req = NULL;
    enum AutomationElementMode mode = 0;
    HRESULT hr, hr2;

    IUIAutomation_CreateCacheRequest(uia, &req);
    hr = IUIAutomationCacheRequest_put_AutomationElementMode(req, (enum AutomationElementMode)v);
    hr2 = IUIAutomationCacheRequest_get_AutomationElementMode(req, &mode);
    printf("put_AutomationElementMode: %#lx: hr=%#lx: mode=%#x get_hr=%#lx\n",
            (unsigned long)v, hr, (unsigned)mode, hr2);
    IUIAutomationCacheRequest_Release(req);
}

static void row_cache_null(IUIAutomation *uia, int which)
{
    IUIAutomationCacheRequest *req = NULL;
    HRESULT hr;

    IUIAutomation_CreateCacheRequest(uia, &req);
    if (which == 0)
    {
        hr = IUIAutomationCacheRequest_get_TreeScope(req, NULL);
        printf("get_TreeScope: NULL: hr=%#lx\n", hr);
    }
    else if (which == 1)
    {
        hr = IUIAutomationCacheRequest_get_AutomationElementMode(req, NULL);
        printf("get_AutomationElementMode: NULL: hr=%#lx\n", hr);
    }
    else
    {
        hr = IUIAutomationCacheRequest_get_TreeFilter(req, NULL);
        printf("get_TreeFilter: NULL: hr=%#lx\n", hr);
    }
    IUIAutomationCacheRequest_Release(req);
}

/* first, second: 0 NULL, 1 true condition, 2 false condition, -1 no second put */
static void row_cache_filter(IUIAutomation *uia, const char *label, int first, int second)
{
    IUIAutomationCacheRequest *req = NULL;
    IUIAutomationCondition *cond_t = NULL, *cond_f = NULL, *got = NULL, *expect = NULL;
    HRESULT hr1 = S_OK, hr2 = S_OK, hr3;
    int last_ok = -1;

    IUIAutomation_CreateTrueCondition(uia, &cond_t);
    IUIAutomation_CreateFalseCondition(uia, &cond_f);
    IUIAutomation_CreateCacheRequest(uia, &req);

    hr1 = IUIAutomationCacheRequest_put_TreeFilter(req, first == 1 ? cond_t : first == 2 ? cond_f : NULL);
    if (hr1 == S_OK)
        last_ok = first;
    if (second >= 0)
    {
        hr2 = IUIAutomationCacheRequest_put_TreeFilter(req, second == 1 ? cond_t : second == 2 ? cond_f : NULL);
        if (hr2 == S_OK)
            last_ok = second;
    }
    expect = last_ok == 1 ? cond_t : last_ok == 2 ? cond_f : NULL;

    hr3 = IUIAutomationCacheRequest_get_TreeFilter(req, &got);
    printf("put_TreeFilter: %s: hr=%#lx,%#lx: get_hr=%#lx filter=%s same_as_last_ok=%d\n",
            label, hr1, hr2, hr3, got ? "set" : "null", got == expect);
    if (got)
        IUIAutomationCondition_Release(got);
    IUIAutomationCacheRequest_Release(req);
    IUIAutomationCondition_Release(cond_t);
    IUIAutomationCondition_Release(cond_f);
}

static void row_cache_addprop(IUIAutomation *uia, PROPERTYID id, int twice)
{
    IUIAutomationCacheRequest *req = NULL;
    HRESULT hr, hr2 = S_OK;

    IUIAutomation_CreateCacheRequest(uia, &req);
    hr = IUIAutomationCacheRequest_AddProperty(req, id);
    if (twice)
        hr2 = IUIAutomationCacheRequest_AddProperty(req, id);
    printf("AddProperty: %d%s: hr=%#lx,%#lx\n", id, twice ? " twice" : "", hr, hr2);
    IUIAutomationCacheRequest_Release(req);
}

static void row_cache_addpat(IUIAutomation *uia, PATTERNID id)
{
    IUIAutomationCacheRequest *req = NULL;
    HRESULT hr;

    IUIAutomation_CreateCacheRequest(uia, &req);
    hr = IUIAutomationCacheRequest_AddPattern(req, id);
    printf("AddPattern: %d: hr=%#lx\n", id, hr);
    IUIAutomationCacheRequest_Release(req);
}

static void row_cache_clone(IUIAutomation *uia)
{
    IUIAutomationCacheRequest *req = NULL, *clone = NULL;
    enum TreeScope scope = 0;
    HRESULT hr1, hr2, hr3, hr4;

    IUIAutomation_CreateCacheRequest(uia, &req);
    hr1 = IUIAutomationCacheRequest_put_TreeScope(req, TreeScope_Element);
    hr2 = IUIAutomationCacheRequest_Clone(req, &clone);
    hr3 = IUIAutomationCacheRequest_put_TreeScope(req, TreeScope_Subtree);
    hr4 = clone ? IUIAutomationCacheRequest_get_TreeScope(clone, &scope) : E_POINTER;
    printf("Clone: put 1, clone, put 7: hr=%#lx,%#lx,%#lx: clone_scope=%#x get_hr=%#lx\n",
            hr1, hr2, hr3, (unsigned)scope, hr4);
    if (clone)
        IUIAutomationCacheRequest_Release(clone);
    IUIAutomationCacheRequest_Release(req);
}

int main(void)
{
    IUIAutomation *uia = NULL;
    WNDCLASSW wc;
    HRESULT hr;
    unsigned int i;

    setvbuf(stdout, NULL, _IONBF, 0);

    hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(hr))
    {
        printf("CoInitializeEx: hr=%#lx\n", hr);
        return 1;
    }
    hr = CoCreateInstance(&CLSID_CUIAutomation, NULL, CLSCTX_INPROC_SERVER,
            &IID_IUIAutomation, (void **)&uia);
    if (FAILED(hr))
    {
        printf("CoCreateInstance: hr=%#lx\n", hr);
        CoUninitialize();
        return 1;
    }

    /* Cause A: cache requests (IUIAutomationCacheRequest). */
    {
        static const DWORD scopes[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 16, 32, 0x10000, 0x40,
                                        0x80000000, 0xffffffff };
        static const DWORD modes[] = { 0, 1, 2, 0xffffffff };
        static const DWORD seqs[][2] = { { 1, 2 }, { 2, 1 }, { 1, 0 }, { 7, 2 } };

        for (i = 0; i < ARRAYSIZE(scopes); i++)
            row_cache_put(uia, scopes[i]);
        for (i = 0; i < ARRAYSIZE(seqs); i++)
            row_cache_seq(uia, seqs[i][0], seqs[i][1]);
        for (i = 0; i < ARRAYSIZE(modes); i++)
            row_cache_mode(uia, modes[i]);
        for (i = 0; i < 3; i++)
            row_cache_null(uia, i);
        row_cache_filter(uia, "fresh NULL", 0, -1);
        row_cache_filter(uia, "fresh true", 1, -1);
        row_cache_filter(uia, "fresh false", 2, -1);
        row_cache_filter(uia, "true then NULL", 1, 0);
        row_cache_filter(uia, "true then false", 1, 2);
        row_cache_addprop(uia, UIA_NamePropertyId, 1);
        row_cache_addprop(uia, 0, 0);
        row_cache_addprop(uia, 1, 0);
        row_cache_addprop(uia, 99999, 0);
        row_cache_addpat(uia, UIA_InvokePatternId);
        row_cache_addpat(uia, 0);
        row_cache_addpat(uia, 99999);
        row_cache_clone(uia);
    }

    /* Cause B: the provider chain of a node built from a provider with an HWND. */
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = row_wnd_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"r6uia_row";
    RegisterClassW(&wc);
    main_prov.iface.lpVtbl = &prov_vtbl;
    {
        static const DWORD opts[] = { 0, 1, 2, 4, 8, 3, 6, 0x10, 0x20, 0x40, 0x80, 0x100 };

        for (i = 0; i < ARRAYSIZE(opts); i++)
            row_node(opts[i], TRUE, WS_OVERLAPPEDWINDOW, 1, FALSE, FALSE);
    }
    row_node(2, FALSE, WS_OVERLAPPEDWINDOW, 1, FALSE, FALSE);
    row_node(2, FALSE, WS_OVERLAPPEDWINDOW, 2, FALSE, FALSE);
    row_node(2, TRUE, WS_OVERLAPPEDWINDOW, 0, FALSE, FALSE);
    row_node(2, TRUE, WS_OVERLAPPEDWINDOW, 2, FALSE, FALSE);
    row_node(0, TRUE, WS_OVERLAPPEDWINDOW, 0, FALSE, FALSE);
    row_node(0, TRUE, WS_OVERLAPPEDWINDOW, 2, FALSE, FALSE);
    row_node(1, TRUE, WS_OVERLAPPEDWINDOW, 2, FALSE, FALSE);
    row_node(2, TRUE, WS_POPUP, 1, FALSE, FALSE);
    row_node(2, TRUE, WS_CAPTION | WS_POPUP, 1, FALSE, FALSE);
    row_node(2, TRUE, WS_POPUP | WS_BORDER, 1, FALSE, FALSE);
    row_node(2, TRUE, WS_CHILD, 1, FALSE, TRUE);
    row_node(2, TRUE, WS_OVERLAPPEDWINDOW, 1, TRUE, FALSE);
    row_node(2, TRUE, WS_CHILD | WS_BORDER, 1, FALSE, TRUE);
    row_node(2, TRUE, WS_POPUP | WS_DLGFRAME, 1, FALSE, FALSE);
    row_node(2, TRUE, WS_POPUP | WS_THICKFRAME, 1, FALSE, FALSE);
    row_node(8, TRUE, WS_OVERLAPPEDWINDOW, 2, FALSE, FALSE);
    row_node(0x40, TRUE, WS_OVERLAPPEDWINDOW, 2, FALSE, FALSE);
    row_node(2, TRUE, WS_POPUP | WS_VSCROLL, 1, FALSE, FALSE);
    row_node(2, TRUE, WS_POPUP | WS_SYSMENU, 1, FALSE, FALSE);
    row_ex = WS_EX_CLIENTEDGE;
    row_node(2, TRUE, WS_POPUP, 1, FALSE, FALSE);
    row_ex = WS_EX_WINDOWEDGE;
    row_node(2, TRUE, WS_POPUP, 1, FALSE, FALSE);
    row_ex = 0;
    row_node(4, TRUE, WS_POPUP, 1, FALSE, FALSE);
    row_node(0x40, TRUE, WS_POPUP | WS_BORDER, 1, FALSE, FALSE);

    /* NULL arguments */
    hr = UiaNodeFromProvider(NULL, &(HUIANODE){ NULL });
    printf("UiaNodeFromProvider: NULL provider: hr=%#lx\n", hr);
    hr = UiaNodeFromProvider(&main_prov.iface, NULL);
    printf("UiaNodeFromProvider: NULL out node: hr=%#lx\n", hr);

    IUIAutomation_Release(uia);
    CoUninitialize();
    return 0;
}
