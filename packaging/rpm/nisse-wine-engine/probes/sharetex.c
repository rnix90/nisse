/* SPDX-License-Identifier: GPL-2.0-or-later
 * One picture shared between two Direct3D devices (N-927l): Office draws its text and icons on one and shows them with another.
 * Runs on Windows and on Wine, without a window; the answers of Windows 11 are what has to come out. */
#define COBJMACROS
#include <initguid.h>
#include <stdio.h>
#include <windows.h>
#include <d3d11_1.h>
#include <dxgi1_2.h>
static ID3D11Device *da, *db; static ID3D11DeviceContext *ca, *cb;
static HRESULT device(ID3D11Device **d, ID3D11DeviceContext **c)
{
    static const D3D_FEATURE_LEVEL l[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1 };
    return D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, l, 2, D3D11_SDK_VERSION, d, NULL, c);
}
static void clear(ID3D11Device *d, ID3D11DeviceContext *c, ID3D11Texture2D *t, float r, float g, float b)
{
    ID3D11RenderTargetView *v = NULL; float f[4] = { r, g, b, 1 };
    if (ID3D11Device_CreateRenderTargetView(d, (ID3D11Resource *)t, NULL, &v) == S_OK) { ID3D11DeviceContext_ClearRenderTargetView(c, v, f); ID3D11RenderTargetView_Release(v); } else printf(" no target");
}
static DWORD pixel(ID3D11Device *d, ID3D11DeviceContext *c, ID3D11Texture2D *t)
{
    D3D11_TEXTURE2D_DESC e; ID3D11Texture2D *s; D3D11_MAPPED_SUBRESOURCE m; DWORD p = 0xbadbad;
    ID3D11Texture2D_GetDesc(t, &e); e.Usage = D3D11_USAGE_STAGING; e.BindFlags = 0; e.MiscFlags = 0; e.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (ID3D11Device_CreateTexture2D(d, &e, NULL, &s) != S_OK) return 0xbad1;
    ID3D11DeviceContext_CopyResource(c, (ID3D11Resource *)s, (ID3D11Resource *)t);
    if (ID3D11DeviceContext_Map(c, (ID3D11Resource *)s, 0, D3D11_MAP_READ, 0, &m) == S_OK) { p = *(DWORD *)((char *)m.pData + 5 * m.RowPitch + 20); ID3D11DeviceContext_Unmap(c, (ID3D11Resource *)s, 0); }
    ID3D11Texture2D_Release(s); return p;
}
static void share(const char *name, UINT misc)
{
    D3D11_TEXTURE2D_DESC e = { 64, 48, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, misc };
    ID3D11Texture2D *a = NULL, *b = NULL; IDXGIResource *r; IDXGIResource1 *r1; IDXGIKeyedMutex *ka = NULL, *kb = NULL; HANDLE h = NULL; HRESULT hr; ID3D11Device1 *d1; int i;
    hr = ID3D11Device_CreateTexture2D(da, &e, NULL, &a); printf("%-12s create %08lx", name, hr); if (hr) { puts(""); return; }
    if (misc & D3D11_RESOURCE_MISC_SHARED_NTHANDLE) { ID3D11Texture2D_QueryInterface(a, &IID_IDXGIResource1, (void **)&r1); hr = IDXGIResource1_CreateSharedHandle(r1, NULL, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, NULL, &h); }
    else { ID3D11Texture2D_QueryInterface(a, &IID_IDXGIResource, (void **)&r); hr = IDXGIResource_GetSharedHandle(r, &h); }
    printf(" handle %08lx %s", hr, h ? "yes" : "no"); if (hr) { puts(""); return; }
    if (misc & D3D11_RESOURCE_MISC_SHARED_NTHANDLE) { ID3D11Device_QueryInterface(db, &IID_ID3D11Device1, (void **)&d1); hr = ID3D11Device1_OpenSharedResource1(d1, h, &IID_ID3D11Texture2D, (void **)&b); }
    else hr = ID3D11Device_OpenSharedResource(db, h, &IID_ID3D11Texture2D, (void **)&b);
    printf(" open %08lx", hr); if (hr) { puts(""); return; }
    ID3D11Texture2D_QueryInterface(a, &IID_IDXGIKeyedMutex, (void **)&ka); ID3D11Texture2D_QueryInterface(b, &IID_IDXGIKeyedMutex, (void **)&kb); printf(" locks %d %d", !!ka, !!kb);
    for (i = 0; i < 2; i++) /* red and then green, so that it is not the first picture only */
    {
        if (ka) printf(" take %08lx", IDXGIKeyedMutex_AcquireSync(ka, 0, 2000));
        clear(da, ca, a, !i, i, 0); ID3D11DeviceContext_Flush(ca);
        if (ka) IDXGIKeyedMutex_ReleaseSync(ka, 1); else pixel(da, ca, a);
        if (kb) { printf(" while it is free %08lx", IDXGIKeyedMutex_AcquireSync(kb, 1, 2000)); printf(" the wrong key %08lx", IDXGIKeyedMutex_AcquireSync(ka, 7, 20)); }
        printf(" picture %08lx", pixel(db, cb, b));
        if (kb) IDXGIKeyedMutex_ReleaseSync(kb, 0);
    }
    puts("");
}
int main(int argc, char **argv)
{
    HRESULT a; setvbuf(stdout, NULL, _IONBF, 0); a = device(&da, &ca); HRESULT b = device(&db, &cb); IDXGIDevice *x; IDXGIAdapter *ad; DXGI_ADAPTER_DESC s;
    printf("devices %08lx %08lx\n", a, b); if (a || b) return 1;
    if (argc > 1) { ID3D11Device_QueryInterface(da, &IID_IDXGIDevice, (void **)&x); IDXGIDevice_GetAdapter(x, &ad); IDXGIAdapter_GetDesc(ad, &s); printf("card %ls\n", s.Description); }
    share("not shared", 0); share("shared", D3D11_RESOURCE_MISC_SHARED); share("with a lock", D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX); share("NT handle", D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX | D3D11_RESOURCE_MISC_SHARED_NTHANDLE);
    return 0;
}
