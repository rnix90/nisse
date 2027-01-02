/* SPDX-License-Identifier: LGPL-2.1-or-later */

#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <objbase.h>
#include <stdio.h>
#include <hlink.h>

/* sentinel: a pointer the call must overwrite; "unchanged" when it does not */
#define SENT ((WCHAR *)(ULONG_PTR)1)

static const LONG refs[] = { -1, 0, 1, 2, 3 };

static void dump(const char *what, WCHAR *s)
{
    printf(" %s=", what);
    if (s == SENT)
    {
        printf("unchanged");
        return;
    }
    if (!s)
    {
        printf("NULL");
        return;
    }
    for (; *s; s++)
        putchar(*s < 128 ? (int)*s : '?');
}

static void release_str(WCHAR *s)
{
    if (s && s != SENT)
        CoTaskMemFree(s);
}

/* GetStringReference with each pointer shape: target only, location only, both */
static void get_str(IHlink *link, const char *state, LONG ref)
{
    int shape;

    for (shape = 0; shape < 3; shape++)
    {
        WCHAR *t = SENT, *l = SENT;
        WCHAR **pt = shape != 1 ? &t : NULL;
        WCHAR **pl = shape != 0 ? &l : NULL;
        HRESULT hr = IHlink_GetStringReference(link, (DWORD)ref, pt, pl);

        printf("IHlink_GetStringReference: %s ref=%ld shape=%d hr=%08lx",
               state, ref, shape, hr);
        if (pt)
            dump("target", t);
        if (pl)
            dump("location", l);
        printf("\n");
        release_str(t);
        release_str(l);
    }
}

static void get_mon(IHlink *link, const char *state, LONG ref)
{
    IMoniker *m = NULL;
    WCHAR *l = SENT;
    HRESULT hr = IHlink_GetMonikerReference(link, (DWORD)ref, &m, &l);

    printf("IHlink_GetMonikerReference: %s ref=%ld hr=%08lx", state, ref, hr);
    if (m)
    {
        IBindCtx *bc = NULL;
        WCHAR *name = NULL;

        CreateBindCtx(0, &bc);
        IMoniker_GetDisplayName(m, bc, NULL, &name);
        IBindCtx_Release(bc);
        dump("display", name);
        release_str(name);
        IMoniker_Release(m);
    }
    else
        printf(" moniker=NULL");
    dump("location", l);
    printf("\n");
    release_str(l);
}

static void run_strings(const char *state, IHlink *link)
{
    unsigned int i;

    for (i = 0; i < sizeof(refs) / sizeof(refs[0]); i++)
        get_str(link, state, refs[i]);
}

static void run_mons(const char *state, IHlink *link)
{
    unsigned int i;

    for (i = 0; i < sizeof(refs) / sizeof(refs[0]); i++)
        get_mon(link, state, refs[i]);
}

/* class id of the standard hyperlink object */
DEFINE_GUID(R5_CLSID_StdHlink, 0x79eac9d0, 0xbaf9, 0x11ce, 0x8c, 0x82,
            0x00, 0xaa, 0x00, 0x4b, 0xa9, 0x0b);

/* a new empty link, as HlinkCreateFromString does inside */
static IHlink *new_link(void)
{
    IHlink *link = NULL;
    HRESULT hr = CoCreateInstance(&R5_CLSID_StdHlink, NULL, CLSCTX_INPROC_SERVER,
                                  &IID_IHlink, (void **)&link);

    return SUCCEEDED(hr) ? link : NULL;
}

static IHlink *make_link(const char *state, const WCHAR *target, const WCHAR *loc)
{
    IHlink *link = new_link();
    DWORD flags = 0;
    HRESULT hr = S_OK;

    if (link)
    {
        if (target)
            flags |= HLINKSETF_TARGET;
        if (loc)
            flags |= HLINKSETF_LOCATION;
        if (flags)
            hr = IHlink_SetStringReference(link, flags, target, loc);
    }
    else
        hr = E_FAIL;
    printf("IHlink_GetStringReference: %s create hr=%08lx\n", state, hr);
    if (FAILED(hr) && link)
    {
        IHlink_Release(link);
        link = NULL;
    }
    return link;
}

/* a link whose target is a UNC file moniker, built without any network access */
static IHlink *make_unc(void)
{
    IMoniker *m = NULL;
    IHlink *link = new_link();
    HRESULT hr = CreateFileMoniker(L"\\\\r5server\\r5share\\r5.txt", &m);

    if (SUCCEEDED(hr) && link)
        hr = IHlink_SetMonikerReference(link, HLINKSETF_TARGET, m, NULL);
    else if (!link)
        hr = E_FAIL;
    if (m)
        IMoniker_Release(m);
    printf("IHlink_GetStringReference: unc create hr=%08lx\n", hr);
    if (FAILED(hr) && link)
    {
        IHlink_Release(link);
        link = NULL;
    }
    return link;
}

/* a C: target saved with IPersistStream and loaded into a new link */
static IHlink *make_saved(void)
{
    IHlink *src = make_link("saved source", L"C:\\r5dir\\r5.txt", NULL);
    IHlink *dst = NULL;
    IPersistStream *ps = NULL;
    IStream *stm = NULL;
    LARGE_INTEGER zero;
    HRESULT hr;

    if (!src)
        return NULL;
    zero.QuadPart = 0;
    hr = IHlink_QueryInterface(src, &IID_IPersistStream, (void **)&ps);
    if (SUCCEEDED(hr))
        hr = CreateStreamOnHGlobal(NULL, TRUE, &stm);
    if (SUCCEEDED(hr))
        hr = IPersistStream_Save(ps, stm, FALSE);
    if (SUCCEEDED(hr))
        hr = IStream_Seek(stm, zero, STREAM_SEEK_SET, NULL);
    if (ps)
        IPersistStream_Release(ps);
    ps = NULL;
    if (SUCCEEDED(hr))
    {
        dst = new_link();
        hr = dst ? S_OK : E_FAIL;
    }
    if (SUCCEEDED(hr))
        hr = IHlink_QueryInterface(dst, &IID_IPersistStream, (void **)&ps);
    if (SUCCEEDED(hr))
        hr = IPersistStream_Load(ps, stm);
    printf("IHlink_GetStringReference: saved round trip hr=%08lx\n", hr);
    if (ps)
        IPersistStream_Release(ps);
    if (stm)
        IStream_Release(stm);
    IHlink_Release(src);
    return SUCCEEDED(hr) ? dst : NULL;
}

/* a minimal IHlinkSite: GetMoniker gives a fixed file moniker, the rest refuse */
static HRESULT STDMETHODCALLTYPE site_qi(IHlinkSite *This, REFIID riid, void **ppv)
{
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE site_ref(IHlinkSite *This)
{
    return 1;
}

static HRESULT STDMETHODCALLTYPE site_query_service(IHlinkSite *This, DWORD data,
        REFGUID guid, REFIID riid, IUnknown **ppv)
{
    *ppv = NULL;
    return E_NOINTERFACE;
}

static HRESULT STDMETHODCALLTYPE site_get_moniker(IHlinkSite *This, DWORD data,
        DWORD assign, DWORD which, IMoniker **ppm)
{
    return CreateFileMoniker(L"C:\\r5site\\r5.txt", ppm);
}

static HRESULT STDMETHODCALLTYPE site_ready(IHlinkSite *This, DWORD data, DWORD res)
{
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE site_done(IHlinkSite *This, DWORD data, DWORD res,
        HRESULT err, LPCWSTR msg)
{
    return S_OK;
}

static IHlinkSiteVtbl site_vtbl = {
    site_qi, site_ref, site_ref, site_query_service, site_get_moniker,
    site_ready, site_done
};
static IHlinkSite site_obj = { &site_vtbl };

static void run_state(const char *state, IHlink *link, int monikers)
{
    if (!link)
        return;
    run_strings(state, link);
    if (monikers)
        run_mons(state, link);
    IHlink_Release(link);
}

int main(void)
{
    IHlink *link;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);

    run_state("no-target", make_link("no-target", NULL, L"loc"), 0);
    run_state("relative", make_link("relative", L"3", NULL), 1);
    run_state("url", make_link("url", L"http://example.com/", NULL), 1);
    run_state("file-c", make_link("file-c", L"C:\\r5dir\\r5.txt", NULL), 0);
    run_state("unc", make_unc(), 0);
    run_state("saved", make_saved(), 0);

    link = make_link("site", L"3", NULL);
    if (link)
    {
        HRESULT hr = IHlink_SetHlinkSite(link, &site_obj, 0);

        printf("IHlink_GetStringReference: site set hr=%08lx\n", hr);
    }
    run_state("site", link, 0);

    CoUninitialize();
    return 0;
}
