/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Tests CreateDirect3D11DeviceFromDXGIDevice and CreateDirect3D11SurfaceFromDXGISurface
 * (d3d11.dll) and the Windows.Graphics.DirectX.Direct3D11 objects they return.
 */
#define COBJMACROS
#define INITGUID
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <objbase.h>
#include <winstring.h>
#include <inspectable.h>
#include <d3d11.h>
#include <dxgi.h>
#include <windows.foundation.h>
#include <windows.graphics.directx.direct3d11.h>

#define FN_DEVICE "CreateDirect3D11DeviceFromDXGIDevice"
#define FN_SURFACE "CreateDirect3D11SurfaceFromDXGISurface"

typedef __x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DDevice WinDevice;
typedef __x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DSurface WinSurface;
typedef __x_ABI_CWindows_CFoundation_CIClosable WinClosable;

/* The WinRT IIDs under names that do not depend on the C++ macros */
#define IID_WinDevice IID___x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DDevice
#define IID_WinSurface IID___x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DSurface
#define IID_WinClosable IID___x_ABI_CWindows_CFoundation_CIClosable
typedef __x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CDirect3DSurfaceDescription WinSurfaceDesc;

typedef HRESULT (WINAPI *pfn_from_device_t)(IDXGIDevice *, IInspectable **);
typedef HRESULT (WINAPI *pfn_from_surface_t)(IDXGISurface *, IInspectable **);
typedef HRESULT (WINAPI *pfn_create_device_t)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT,
    const D3D_FEATURE_LEVEL *, UINT, UINT, ID3D11Device **, D3D_FEATURE_LEVEL *, ID3D11DeviceContext **);
typedef HRESULT (WINAPI *pfn_coinit_t)(void *, DWORD);
typedef void (WINAPI *pfn_cotaskfree_t)(void *);
typedef PCWSTR (WINAPI *pfn_rawbuf_t)(HSTRING, UINT32 *);
typedef HRESULT (WINAPI *pfn_delstr_t)(HSTRING);

/* IDirect3DDxgiInterfaceAccess, which the header of the interop group declares */
typedef struct DxgiAccess DxgiAccess;
typedef struct DxgiAccessVtbl {
    HRESULT (WINAPI *QueryInterface)(DxgiAccess *, REFIID, void **);
    ULONG (WINAPI *AddRef)(DxgiAccess *);
    ULONG (WINAPI *Release)(DxgiAccess *);
    HRESULT (WINAPI *GetInterface)(DxgiAccess *, REFIID, void **);
} DxgiAccessVtbl;
struct DxgiAccess {
    const DxgiAccessVtbl *lpVtbl;
};

static const GUID IID_DxgiAccess = {0xa9b3d012, 0x3df2, 0x4ee3, {0xb8, 0xd1, 0x86, 0x95, 0xf4, 0x57, 0xd3, 0xc1}};

static HMODULE g_d3d, g_combase, g_ole;
static pfn_create_device_t g_create;
static pfn_cotaskfree_t g_taskfree;
static pfn_rawbuf_t g_rawbuf;
static pfn_delstr_t g_delstr;
static const char *P;  /* function that the lines being printed are about */
static int sentinel_storage;
#define SENTINEL ((void *)&sentinel_storage)

static int skip(const char *name) {
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

/* Name of a common HRESULT, or its hex value */
static const char *hrs(HRESULT hr, char *buf) {
    if (hr == S_OK) return "S_OK";
    if (hr == E_NOINTERFACE) return "E_NOINTERFACE";
    if (hr == E_INVALIDARG) return "E_INVALIDARG";
    if (hr == E_POINTER) return "E_POINTER";
    if (hr == E_FAIL) return "E_FAIL";
    if (hr == E_NOTIMPL) return "E_NOTIMPL";
    if (hr == E_ACCESSDENIED) return "E_ACCESSDENIED";
    if (hr == E_OUTOFMEMORY) return "E_OUTOFMEMORY";
    sprintf(buf, "0x%08lx", (unsigned long)hr);
    return buf;
}
#define HS(h) hrs((h), (char[32]){0})

/* What an output pointer holds after a call, given the value it had before */
static const char *outstate(void *before, void *now) {
    if (now == before) return "unchanged";
    if (now == NULL) return "null";
    return "set";
}

static void rel(void *p) {
    if (p && p != SENTINEL) {
        IUnknown *u = (IUnknown *)p;
        u->lpVtbl->Release(u);
    }
}

static ULONG refs_of(void *p) {
    IUnknown *u = (IUnknown *)p;
    ULONG n = u->lpVtbl->AddRef(u);
    u->lpVtbl->Release(u);
    return n - 1;
}

static void qi_line(const char *label, void *p, REFIID iid) {
    IUnknown *u = (IUnknown *)p, *q = NULL;
    HRESULT hr = u->lpVtbl->QueryInterface(u, iid, (void **)&q);
    printf("%s: QueryInterface %s: %s\n", P, label, HS(hr));
    if (SUCCEEDED(hr) && q) q->lpVtbl->Release(q);
}

static void get_iface_line(DxgiAccess *da, const char *label, REFIID iid, void *same_as) {
    void *p = SENTINEL;
    HRESULT hr = da->lpVtbl->GetInterface(da, iid, &p);
    const char *state = outstate(SENTINEL, p);
    const char *same = "n/a";
    if (SUCCEEDED(hr) && p && same_as) same = (p == same_as) ? "yes" : "no";
    printf("%s: GetInterface %s: %s, output %s, same object as source: %s\n", P, label, HS(hr), state, same);
    if (SUCCEEDED(hr) && p && p != SENTINEL) rel(p);
}

static void inspect_line(IInspectable *o) {
    HSTRING name = NULL;
    TrustLevel tl = BaseTrust;
    ULONG count = 0;
    IID *iids = NULL;
    HRESULT hr = o->lpVtbl->GetRuntimeClassName(o, &name);
    printf("%s: GetRuntimeClassName: %s\n", P, HS(hr));
    if (SUCCEEDED(hr) && name && g_rawbuf) {
        UINT32 len = 0;
        PCWSTR raw = g_rawbuf(name, &len);
        printf("%s: class name: %ls\n", P, raw);
    }
    if (name && g_delstr) g_delstr(name);
    hr = o->lpVtbl->GetTrustLevel(o, &tl);
    printf("%s: GetTrustLevel: %s, level %d\n", P, HS(hr), (int)tl);
    hr = o->lpVtbl->GetIids(o, &count, &iids);
    printf("%s: GetIids: %s, count %lu\n", P, HS(hr), count);
    if (SUCCEEDED(hr) && iids) {
        ULONG i;
        int dev = 0, surf = 0, clo = 0, insp = 0;
        for (i = 0; i < count; i++) {
            if (IsEqualGUID(&iids[i], &IID_WinDevice)) dev = 1;
            if (IsEqualGUID(&iids[i], &IID_WinSurface)) surf = 1;
            if (IsEqualGUID(&iids[i], &IID_WinClosable)) clo = 1;
            if (IsEqualGUID(&iids[i], &IID_IInspectable)) insp = 1;
        }
        printf("%s: GetIids lists IDirect3DDevice: %s, IDirect3DSurface: %s, IClosable: %s, IInspectable: %s\n",
               P, dev ? "yes" : "no", surf ? "yes" : "no", clo ? "yes" : "no", insp ? "yes" : "no");
    }
    if (iids && g_taskfree) g_taskfree(iids);
}

static ID3D11Device *make_device(UINT flags) {
    ID3D11Device *dev = NULL;
    HRESULT hr = E_FAIL;
    if (!g_create) return NULL;
    hr = g_create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, flags, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, NULL);
    if (FAILED(hr)) {
        dev = NULL;
        hr = g_create(NULL, D3D_DRIVER_TYPE_WARP, NULL, flags, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, NULL);
    }
    return SUCCEEDED(hr) ? dev : NULL;
}

static IDXGIDevice *dxgi_of(ID3D11Device *dev) {
    IDXGIDevice *d = NULL;
    if (FAILED(dev->lpVtbl->QueryInterface(dev, &IID_IDXGIDevice, (void **)&d))) return NULL;
    return d;
}

static IDXGISurface *make_surface(ID3D11Device *dev, DXGI_FORMAT fmt, UINT w, UINT h, UINT samples, UINT bind) {
    D3D11_TEXTURE2D_DESC td;
    ID3D11Texture2D *tex = NULL;
    IDXGISurface *s = NULL;
    HRESULT hr;
    memset(&td, 0, sizeof(td));
    td.Width = w;
    td.Height = h;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = fmt;
    td.SampleDesc.Count = samples;
    td.SampleDesc.Quality = 0;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = bind;
    hr = dev->lpVtbl->CreateTexture2D(dev, &td, NULL, &tex);
    if (FAILED(hr)) return NULL;
    hr = tex->lpVtbl->QueryInterface(tex, &IID_IDXGISurface, (void **)&s);
    tex->lpVtbl->Release(tex);
    return SUCCEEDED(hr) ? s : NULL;
}

static void desc_line(const char *label, IInspectable *o) {
    WinSurface *ws = NULL;
    WinSurfaceDesc d;
    HRESULT hr = o->lpVtbl->QueryInterface(o, &IID_WinSurface, (void **)&ws);
    if (FAILED(hr)) {
        printf("%s: %s: QueryInterface IDirect3DSurface: %s\n", P, label, HS(hr));
        return;
    }
    memset(&d, 0, sizeof(d));
    hr = ws->lpVtbl->get_Description(ws, &d);
    printf("%s: %s: get_Description %s, width %d, height %d, format %d, multisample count %d, quality %d\n",
           P, label, HS(hr), d.Width, d.Height, (int)d.Format, d.MultisampleDescription.Count,
           d.MultisampleDescription.Quality);
    ws->lpVtbl->Release(ws);
}

static void test_device(void) {
    pfn_from_device_t fn;
    IDXGIDevice *dxgi = NULL, *dxgi2 = NULL;
    ID3D11Device *dev = NULL, *dev2 = NULL;
    IInspectable *o = NULL, *o2 = NULL, *o3 = NULL, *o4 = NULL, *cw = NULL;
    HRESULT hr;
    DWORD err;
    ULONG before, after;
    DxgiAccess *da = NULL;
    WinDevice *wd = NULL;
    WinClosable *cl = NULL;

    P = FN_DEVICE;
    fn = (pfn_from_device_t)GetProcAddress(g_d3d, FN_DEVICE);
    if (!fn) {
        printf("%s: missing\n", FN_DEVICE);
        return;
    }
    if (skip(FN_DEVICE)) return;

    dev = make_device(D3D11_CREATE_DEVICE_BGRA_SUPPORT);
    dxgi = dev ? dxgi_of(dev) : NULL;
    if (!dxgi) {
        printf("%s: setup: no DXGI device\n", P);
        return;
    }

    /* Normal call on a device with BGRA support */
    o = (IInspectable *)SENTINEL;
    hr = fn(dxgi, &o);
    printf("%s: BGRA device: %s, output %s\n", P, HS(hr), outstate(SENTINEL, o));

    /* Same call on a device without BGRA support */
    dev2 = make_device(0);
    dxgi2 = dev2 ? dxgi_of(dev2) : NULL;
    if (dxgi2) {
        o2 = (IInspectable *)SENTINEL;
        hr = fn(dxgi2, &o2);
        printf("%s: device without BGRA support: %s, output %s\n", P, HS(hr), outstate(SENTINEL, o2));
    } else {
        printf("%s: setup: no device without BGRA support\n", P);
    }

    /* NULL input: output pointer and last error after the failure */
    o3 = (IInspectable *)SENTINEL;
    SetLastError(0xdeadbeef);
    hr = fn(NULL, &o3);
    err = GetLastError();
    printf("%s: NULL device: %s, output %s, last error 0x%lx\n", P, HS(hr), outstate(SENTINEL, o3), (unsigned long)err);

    if (!o || o == SENTINEL) {
        printf("%s: no object from the BGRA device, checks skipped\n", P);
    } else {
        /* Interfaces of the new object */
        qi_line("IInspectable", o, &IID_IInspectable);
        qi_line("IUnknown", o, &IID_IUnknown);
        qi_line("IDirect3DDevice", o, &IID_WinDevice);
        qi_line("IDirect3DDxgiInterfaceAccess", o, &IID_DxgiAccess);
        qi_line("IClosable", o, &IID_WinClosable);
        qi_line("IDXGIDevice", o, &IID_IDXGIDevice);
        qi_line("IDirect3DSurface", o, &IID_WinSurface);
        qi_line("ID3D11Device", o, &IID_ID3D11Device);
        inspect_line(o);

        /* Reference counts */
        printf("%s: refcount of new object: %lu\n", P, refs_of(o));
        {
            IUnknown *u = (IUnknown *)o;
            ULONG a = u->lpVtbl->AddRef(u);
            ULONG r = u->lpVtbl->Release(u);
            printf("%s: AddRef returns %lu, Release returns %lu\n", P, a, r);
        }

        /* A second call from the same DXGI device */
        before = refs_of(dxgi);
        o4 = (IInspectable *)SENTINEL;
        hr = fn(dxgi, &o4);
        after = refs_of(dxgi);
        printf("%s: second call: %s, same object as first: %s, IDXGIDevice refcount before %lu after %lu\n",
               P, HS(hr), (o4 == o) ? "yes" : "no", before, after);
        if (SUCCEEDED(hr) && o4 && o4 != SENTINEL) {
            printf("%s: refcount of second object: %lu\n", P, refs_of(o4));
        }

        /* IDirect3DDxgiInterfaceAccess::GetInterface */
        hr = o->lpVtbl->QueryInterface(o, &IID_DxgiAccess, (void **)&da);
        if (FAILED(hr)) {
            printf("%s: GetInterface: QueryInterface IDirect3DDxgiInterfaceAccess: %s\n", P, HS(hr));
        } else {
            get_iface_line(da, "IDXGIDevice", &IID_IDXGIDevice, dxgi);
            get_iface_line(da, "ID3D11Device", &IID_ID3D11Device, NULL);
            get_iface_line(da, "IDXGIAdapter", &IID_IDXGIAdapter, NULL);
            get_iface_line(da, "IUnknown", &IID_IUnknown, NULL);
            get_iface_line(da, "IDirect3DDevice", &IID_WinDevice, NULL);
            get_iface_line(da, "IDXGISurface", &IID_IDXGISurface, NULL);
            da->lpVtbl->Release(da);
        }

        /* Trim */
        hr = o->lpVtbl->QueryInterface(o, &IID_WinDevice, (void **)&wd);
        if (SUCCEEDED(hr)) {
            hr = wd->lpVtbl->Trim(wd);
            printf("%s: Trim: %s\n", P, HS(hr));
            wd->lpVtbl->Release(wd);
        }
    }

    /* Close on a fresh object, then Trim and GetInterface */
    cw = (IInspectable *)SENTINEL;
    hr = fn(dxgi, &cw);
    if (FAILED(hr) || !cw || cw == SENTINEL) {
        printf("%s: close test: no object: %s\n", P, HS(hr));
    } else {
        hr = cw->lpVtbl->QueryInterface(cw, &IID_WinClosable, (void **)&cl);
        printf("%s: close test: QueryInterface IClosable: %s\n", P, HS(hr));
        if (SUCCEEDED(hr)) {
            hr = cl->lpVtbl->Close(cl);
            printf("%s: close test: Close: %s\n", P, HS(hr));
            cl->lpVtbl->Release(cl);
        }
        wd = NULL;
        hr = cw->lpVtbl->QueryInterface(cw, &IID_WinDevice, (void **)&wd);
        if (SUCCEEDED(hr)) {
            hr = wd->lpVtbl->Trim(wd);
            printf("%s: close test: Trim after Close: %s\n", P, HS(hr));
            wd->lpVtbl->Release(wd);
        }
        da = NULL;
        hr = cw->lpVtbl->QueryInterface(cw, &IID_DxgiAccess, (void **)&da);
        if (SUCCEEDED(hr)) {
            get_iface_line(da, "IDXGIDevice after Close", &IID_IDXGIDevice, dxgi);
            da->lpVtbl->Release(da);
        }
    }

    rel(cw);
    rel(o4);
    rel(o3);
    rel(o2);
    rel(o);
    rel(dxgi2);
    rel(dev2);
    rel(dxgi);
    rel(dev);
}

static void test_surface(void) {
    pfn_from_surface_t fn;
    ID3D11Device *dev = NULL;
    IDXGISurface *s = NULL;
    IInspectable *o = NULL, *o2 = NULL, *o3 = NULL, *cw = NULL;
    WinClosable *cl = NULL;
    DxgiAccess *da = NULL;
    HRESULT hr;
    DWORD err;
    ULONG before, after;
    UINT i, f, bind, samples, formats = 0, echo = 0;
    static const UINT sizes[][2] = {{1, 1}, {1, 2}, {2, 1}, {3, 5}, {64, 1}, {1, 64}, {255, 257}, {2048, 1024}};
    static const UINT sample_counts[] = {1, 2, 4, 8};
    static const UINT binds[] = {0, D3D11_BIND_RENDER_TARGET, D3D11_BIND_DEPTH_STENCIL,
                                 D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE};

    P = FN_SURFACE;
    fn = (pfn_from_surface_t)GetProcAddress(g_d3d, FN_SURFACE);
    if (!fn) {
        printf("%s: missing\n", FN_SURFACE);
        return;
    }
    if (skip(FN_SURFACE)) return;

    dev = make_device(D3D11_CREATE_DEVICE_BGRA_SUPPORT);
    s = dev ? make_surface(dev, DXGI_FORMAT_R8G8B8A8_UNORM, 64, 32, 1, 0) : NULL;
    if (!s) {
        printf("%s: setup: no DXGI surface\n", P);
        return;
    }

    /* Normal call */
    o = (IInspectable *)SENTINEL;
    hr = fn(s, &o);
    printf("%s: 64x32 R8G8B8A8_UNORM: %s, output %s\n", P, HS(hr), outstate(SENTINEL, o));
    if (SUCCEEDED(hr) && o && o != SENTINEL) desc_line("64x32 R8G8B8A8_UNORM", o);

    /* NULL input: output pointer and last error after the failure */
    o2 = (IInspectable *)SENTINEL;
    SetLastError(0xdeadbeef);
    hr = fn(NULL, &o2);
    err = GetLastError();
    printf("%s: NULL surface: %s, output %s, last error 0x%lx\n", P, HS(hr), outstate(SENTINEL, o2), (unsigned long)err);

    if (!o || o == SENTINEL) {
        printf("%s: no object from the surface, checks skipped\n", P);
    } else {
        qi_line("IInspectable", o, &IID_IInspectable);
        qi_line("IUnknown", o, &IID_IUnknown);
        qi_line("IDirect3DSurface", o, &IID_WinSurface);
        qi_line("IDirect3DDxgiInterfaceAccess", o, &IID_DxgiAccess);
        qi_line("IClosable", o, &IID_WinClosable);
        qi_line("IDXGISurface", o, &IID_IDXGISurface);
        qi_line("IDirect3DDevice", o, &IID_WinDevice);
        qi_line("ID3D11Texture2D", o, &IID_ID3D11Texture2D);
        inspect_line(o);

        printf("%s: refcount of new object: %lu\n", P, refs_of(o));
        before = refs_of(s);
        o3 = (IInspectable *)SENTINEL;
        hr = fn(s, &o3);
        after = refs_of(s);
        printf("%s: second call: %s, same object as first: %s, IDXGISurface refcount before %lu after %lu\n",
               P, HS(hr), (o3 == o) ? "yes" : "no", before, after);
        rel(o3);
        o3 = NULL;

        hr = o->lpVtbl->QueryInterface(o, &IID_DxgiAccess, (void **)&da);
        if (FAILED(hr)) {
            printf("%s: GetInterface: QueryInterface IDirect3DDxgiInterfaceAccess: %s\n", P, HS(hr));
        } else {
            get_iface_line(da, "IDXGISurface", &IID_IDXGISurface, s);
            get_iface_line(da, "ID3D11Texture2D", &IID_ID3D11Texture2D, NULL);
            get_iface_line(da, "IDXGIDevice", &IID_IDXGIDevice, NULL);
            get_iface_line(da, "IUnknown", &IID_IUnknown, NULL);
            get_iface_line(da, "IDirect3DSurface", &IID_WinSurface, NULL);
            da->lpVtbl->Release(da);
        }

        /* Close on a fresh object, then the description */
        cw = (IInspectable *)SENTINEL;
        hr = fn(s, &cw);
        if (FAILED(hr) || !cw || cw == SENTINEL) {
            printf("%s: close test: no object: %s\n", P, HS(hr));
        } else {
            hr = cw->lpVtbl->QueryInterface(cw, &IID_WinClosable, (void **)&cl);
            printf("%s: close test: QueryInterface IClosable: %s\n", P, HS(hr));
            if (SUCCEEDED(hr)) {
                hr = cl->lpVtbl->Close(cl);
                printf("%s: close test: Close: %s\n", P, HS(hr));
                cl->lpVtbl->Release(cl);
            }
            desc_line("close test after Close", cw);
        }
        rel(cw);
    }

    /* Sizes: one input changed at a time, then together */
    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        UINT w = sizes[i][0], h = sizes[i][1];
        IDXGISurface *t = dev ? make_surface(dev, DXGI_FORMAT_R8G8B8A8_UNORM, w, h, 1, 0) : NULL;
        IInspectable *r = (IInspectable *)SENTINEL;
        if (!t) {
            printf("%s: size %ux%u: texture not created\n", P, w, h);
            continue;
        }
        hr = fn(t, &r);
        printf("%s: size %ux%u: %s, output %s\n", P, w, h, HS(hr), outstate(SENTINEL, r));
        if (SUCCEEDED(hr) && r && r != SENTINEL) desc_line("size check", r);
        rel(r);
        rel(t);
    }

    /* Multisample counts */
    for (i = 0; i < sizeof(sample_counts) / sizeof(sample_counts[0]); i++) {
        samples = sample_counts[i];
        if (samples == 2) continue; /* not every software renderer has it */
        {
            IDXGISurface *t = dev ? make_surface(dev, DXGI_FORMAT_R8G8B8A8_UNORM, 64, 32, samples,
                                                 D3D11_BIND_RENDER_TARGET) : NULL;
            IInspectable *r = (IInspectable *)SENTINEL;
            if (!t) {
                printf("%s: samples %u: texture not created\n", P, samples);
                continue;
            }
            hr = fn(t, &r);
            printf("%s: samples %u: %s, output %s\n", P, samples, HS(hr), outstate(SENTINEL, r));
            if (SUCCEEDED(hr) && r && r != SENTINEL) desc_line("samples check", r);
            rel(r);
            rel(t);
        }
    }

    /* Every DXGI format: print only the answers that are not the same format value */
    for (f = 0; f <= 127; f++) {
        IDXGISurface *t = NULL;
        IInspectable *r = (IInspectable *)SENTINEL;
        WinSurface *ws = NULL;
        WinSurfaceDesc d;
        for (i = 0; i < sizeof(binds) / sizeof(binds[0]) && !t; i++) {
            bind = binds[i];
            t = dev ? make_surface(dev, (DXGI_FORMAT)f, 4, 4, 1, bind) : NULL;
        }
        if (!t) continue;
        formats++;
        hr = fn(t, &r);
        if (FAILED(hr) || !r || r == SENTINEL) {
            printf("%s: format %u: %s, output %s\n", P, f, HS(hr), outstate(SENTINEL, r));
        } else {
            memset(&d, 0, sizeof(d));
            if (SUCCEEDED(r->lpVtbl->QueryInterface(r, &IID_WinSurface, (void **)&ws))) {
                hr = ws->lpVtbl->get_Description(ws, &d);
                if (SUCCEEDED(hr) && d.Width == 4 && d.Height == 4 && (int)d.Format == (int)f &&
                    d.MultisampleDescription.Count == 1 && d.MultisampleDescription.Quality == 0) {
                    echo++;
                } else {
                    printf("%s: format %u: get_Description %s, width %d, height %d, format %d, multisample count %d, quality %d\n",
                           P, f, HS(hr), d.Width, d.Height, (int)d.Format, d.MultisampleDescription.Count,
                           d.MultisampleDescription.Quality);
                }
                ws->lpVtbl->Release(ws);
            } else {
                printf("%s: format %u: QueryInterface IDirect3DSurface failed\n", P, f);
            }
        }
        rel(r);
        rel(t);
    }
    printf("%s: format loop: formats with a surface %d, all give the same format value and size 4x4 with one sample %d\n",
           P, formats > 50, formats == echo);

    rel(o2);
    rel(o);
    rel(s);
    rel(dev);
}

int main(void) {
    HMODULE ole;
    setvbuf(stdout, NULL, _IONBF, 0);
    g_d3d = LoadLibraryA("d3d11.dll");
    g_combase = LoadLibraryA("combase.dll");
    g_ole = ole = LoadLibraryA("ole32.dll");
    g_create = (pfn_create_device_t)GetProcAddress(g_d3d, "D3D11CreateDevice");
    g_taskfree = (pfn_cotaskfree_t)GetProcAddress(ole, "CoTaskMemFree");
    g_rawbuf = (pfn_rawbuf_t)GetProcAddress(g_combase, "WindowsGetStringRawBuffer");
    g_delstr = (pfn_delstr_t)GetProcAddress(g_combase, "WindowsDeleteString");
    {
        pfn_coinit_t coinit = (pfn_coinit_t)GetProcAddress(ole, "CoInitializeEx");
        if (coinit) coinit(NULL, 0); /* multithreaded apartment */
    }
    test_device();
    test_surface();
    return 0;
}
