/* compswap.c: a swap chain without a window, made for DirectComposition (IDXGIFactory2::CreateSwapChainForComposition, N-927q). WebView2 cannot do without.
 * nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc compswap.c -o compswap.exe -ld3d11 -ldxgi -luuid
 * What the buffers hold is read back as colors: r, g, b, w and k(black), one letter for each quarter of the picture. */
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <d3d11_1.h>
#include <dxgi1_3.h>
#include <stdio.h>

static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static IDXGIFactory2 *fac;
static const float red[4] = {1,0,0,1}, green[4] = {0,1,0,1}, blue[4] = {0,0,1,1}, white[4] = {1,1,1,1};

static const char *look(ID3D11Texture2D *t)
{
    static char out[8]; D3D11_TEXTURE2D_DESC d; ID3D11Texture2D *s; D3D11_MAPPED_SUBRESOURCE m; HRESULT hr; int i;
    ID3D11Texture2D_GetDesc(t, &d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.MiscFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(hr = ID3D11Device_CreateTexture2D(dev, &d, NULL, &s))) return "no copy";
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)s, (ID3D11Resource *)t);
    if (FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)s, 0, D3D11_MAP_READ, 0, &m))) return "no map";
    for (i = 0; i < 4; i++) { BYTE *p = (BYTE *)m.pData + (d.Height / 4 + (i / 2) * d.Height / 2) * m.RowPitch + (d.Width / 4 + (i % 2) * d.Width / 2) * 4; out[i] = p[2] > 128 && p[1] > 128 && p[0] > 128 ? 'w' : p[2] > 128 ? 'r' : p[1] > 128 ? 'g' : p[0] > 128 ? 'b' : 'k'; }
    out[4] = 0; ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)s, 0); ID3D11Texture2D_Release(s); return out;
}
static void fill(IDXGISwapChain1 *c, const float *color)
{
    ID3D11Texture2D *t; ID3D11RenderTargetView *v; if (FAILED(IDXGISwapChain1_GetBuffer(c, 0, &IID_ID3D11Texture2D, (void **)&t))) return;
    if (SUCCEEDED(ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)t, NULL, &v))) { ID3D11DeviceContext_ClearRenderTargetView(ctx, v, color); ID3D11RenderTargetView_Release(v); } ID3D11Texture2D_Release(t);
}
static const char *buffer(IDXGISwapChain1 *c, UINT n) { ID3D11Texture2D *t; const char *s; if (FAILED(IDXGISwapChain1_GetBuffer(c, n, &IID_ID3D11Texture2D, (void **)&t))) return "none"; s = look(t); ID3D11Texture2D_Release(t); return s; }

static DXGI_SWAP_CHAIN_DESC1 plain(void) { DXGI_SWAP_CHAIN_DESC1 d = {0}; d.Width = 64; d.Height = 32; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.Scaling = DXGI_SCALING_STRETCH; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED; return d; }
static void make(const char *what, DXGI_SWAP_CHAIN_DESC1 d) { IDXGISwapChain1 *c = (void *)0x55; HRESULT hr = IDXGIFactory2_CreateSwapChainForComposition(fac, (IUnknown *)dev, &d, NULL, &c); printf("  %-34s %08lx %s\n", what, hr, c == (void *)0x55 ? "untouched" : c ? "object" : "none"); if (SUCCEEDED(hr)) IDXGISwapChain1_Release(c); }
#define WITH(what, change) { DXGI_SWAP_CHAIN_DESC1 d = plain(); change; make(what, d); }

static void presents(DXGI_SWAP_EFFECT effect, UINT count, const char *name)
{
    DXGI_SWAP_CHAIN_DESC1 d = plain(); IDXGISwapChain1 *c; HRESULT hr; int i; const float *colors[] = { red, green, blue, white, red }; UINT n = 99; const char *b0; char first[8];
    d.SwapEffect = effect; d.BufferCount = count; printf("%s, %u buffers:\n", name, count); if (FAILED(hr = IDXGIFactory2_CreateSwapChainForComposition(fac, (IUnknown *)dev, &d, NULL, &c))) { printf("  %08lx\n", hr); return; }
    for (i = 0; i < 5; i++)
    {
        fill(c, colors[i]); hr = IDXGISwapChain1_Present(c, 0, 0); if (effect == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL) { b0 = buffer(c, 0); strcpy(first, b0); printf("  present %08lx buffer 0 %s, buffer 1 %s\n", hr, first, buffer(c, 1)); } else printf("  present %08lx\n", hr);
    }
    if (effect == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL)
    {
        RECT r = { 32, 0, 64, 16 }; DXGI_PRESENT_PARAMETERS p = { 1, &r }; fill(c, green); hr = IDXGISwapChain1_Present1(c, 0, 0, &p); printf("  a quarter in green over red %08lx", hr); strcpy(first, buffer(c, count - 1)); printf(" last buffer %s, buffer 0 %s\n", first, buffer(c, 0));
        r.left = 0; r.right = 32; fill(c, blue); hr = IDXGISwapChain1_Present1(c, 0, 0, &p); printf("  another one in blue %08lx", hr); strcpy(first, buffer(c, count - 1)); printf(" last buffer %s\n", first);
    }
    hr = IDXGISwapChain1_GetLastPresentCount(c, &n); printf("  presents %08lx %u\n", hr, n); IDXGISwapChain1_Release(c);
}

int main(void)
{
    IDXGIDevice *dx; IDXGIAdapter *ad; HRESULT hr; IDXGISwapChain1 *c; IDXGISwapChain2 *c2; DXGI_SWAP_CHAIN_DESC1 d, g; HWND w = (HWND)1; BOOL full = 7; IDXGIOutput *out = NULL; ID3D11Texture2D *t; UINT x = 9, y = 9; DXGI_MATRIX_3X2_F m = { 2, 0, 0, 2, 5, 6 }, k; HANDLE wait; ID3D11Device *same; DXGI_SWAP_CHAIN_DESC old; void *p;
    setvbuf(stdout, NULL, _IONBF, 0);
    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, &ctx); if (FAILED(hr)) { printf("no device %08lx\n", hr); return 1; }
    ID3D11Device_QueryInterface(dev, &IID_IDXGIDevice, (void **)&dx); IDXGIDevice_GetAdapter(dx, &ad); IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory2, (void **)&fac);
    printf("what is made:\n");
    WITH("plain", ); WITH("no width", d.Width = 0); WITH("no height", d.Height = 0); WITH("one buffer", d.BufferCount = 1); WITH("no buffer", d.BufferCount = 0); WITH("16 buffers", d.BufferCount = 16); WITH("17 buffers", d.BufferCount = 17);
    WITH("flip discard", d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD); WITH("discard", d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD); WITH("sequential", d.SwapEffect = DXGI_SWAP_EFFECT_SEQUENTIAL); WITH("no scaling", d.Scaling = DXGI_SCALING_NONE); WITH("scaling with aspect ratio", d.Scaling = DXGI_SCALING_ASPECT_RATIO_STRETCH);
    WITH("alpha not told", d.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED); WITH("alpha straight", d.AlphaMode = DXGI_ALPHA_MODE_STRAIGHT); WITH("alpha ignored", d.AlphaMode = DXGI_ALPHA_MODE_IGNORE); WITH("RGBA", d.Format = DXGI_FORMAT_R8G8B8A8_UNORM); WITH("10 bits", d.Format = DXGI_FORMAT_R10G10B10A2_UNORM); WITH("16-bit float", d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT); WITH("sRGB format", d.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB); WITH("a format without alpha", d.Format = DXGI_FORMAT_B8G8R8X8_UNORM);
    WITH("4 samples", d.SampleDesc.Count = 4); WITH("stereo", d.Stereo = TRUE); WITH("waitable", d.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT); WITH("tearing", d.Flags = 2048); WITH("mode switch", d.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH);
    d = plain(); hr = IDXGIFactory2_CreateSwapChainForComposition(fac, NULL, &d, NULL, &c); printf("  no device %08lx\n", hr); hr = IDXGIFactory2_CreateSwapChainForComposition(fac, (IUnknown *)dev, NULL, NULL, &c); printf("  no description %08lx\n", hr); hr = IDXGIFactory2_CreateSwapChainForComposition(fac, (IUnknown *)dev, &d, NULL, NULL); printf("  no place %08lx\n", hr);

    presents(DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2, "flip sequential"); presents(DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 3, "flip sequential"); presents(DXGI_SWAP_EFFECT_FLIP_DISCARD, 2, "flip discard");

    printf("what it tells of itself:\n");
    d.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT; IDXGIFactory2_CreateSwapChainForComposition(fac, (IUnknown *)dev, &d, NULL, &c); IDXGISwapChain1_QueryInterface(c, &IID_IDXGISwapChain2, (void **)&c2);
    hr = IDXGISwapChain1_GetHwnd(c, &w); printf("  window %08lx %s\n", hr, w ? "one" : "none"); hr = IDXGISwapChain1_GetFullscreenState(c, &full, &out); printf("  full screen %08lx %d %s\n", hr, full, out ? "output" : "none"); hr = IDXGISwapChain1_SetFullscreenState(c, TRUE, NULL); printf("  to full screen %08lx\n", hr); hr = IDXGISwapChain1_SetFullscreenState(c, FALSE, NULL); printf("  to no full screen %08lx\n", hr);
    hr = IDXGISwapChain1_GetContainingOutput(c, &out); printf("  output %08lx\n", hr); hr = IDXGISwapChain1_GetDesc1(c, &g); printf("  description %08lx %ux%u format %u buffers %u alpha %u flags %x\n", hr, g.Width, g.Height, g.Format, g.BufferCount, g.AlphaMode, g.Flags); hr = IDXGISwapChain1_GetDesc(c, &old); printf("  old description %08lx %ux%u window %s windowed %d\n", hr, old.BufferDesc.Width, old.BufferDesc.Height, old.OutputWindow ? "one" : "none", old.Windowed);
    hr = IDXGISwapChain1_GetDevice(c, &IID_ID3D11Device, (void **)&same); printf("  device %08lx %d\n", hr, same == dev); hr = IDXGISwapChain1_GetCoreWindow(c, &IID_IUnknown, &p); printf("  core window %08lx\n", hr);
    hr = IDXGISwapChain2_GetMatrixTransform(c2, &k); printf("  matrix %08lx %g %g %g %g %g %g\n", hr, k._11, k._12, k._21, k._22, k._31, k._32); hr = IDXGISwapChain2_SetMatrixTransform(c2, &m); printf("  set %08lx\n", hr); m._12 = 1; hr = IDXGISwapChain2_SetMatrixTransform(c2, &m); printf("  set one that turns %08lx\n", hr); hr = IDXGISwapChain2_GetMatrixTransform(c2, &k); printf("  matrix %08lx %g %g %g %g %g %g\n", hr, k._11, k._12, k._21, k._22, k._31, k._32);
    hr = IDXGISwapChain2_GetSourceSize(c2, &x, &y); printf("  source size %08lx %u %u\n", hr, x, y); hr = IDXGISwapChain2_SetSourceSize(c2, 40, 20); printf("  set %08lx\n", hr); hr = IDXGISwapChain2_SetSourceSize(c2, 65, 20); printf("  set one too large %08lx\n", hr);
    hr = IDXGISwapChain2_GetMaximumFrameLatency(c2, &x); printf("  latency %08lx %u\n", hr, x); wait = IDXGISwapChain2_GetFrameLatencyWaitableObject(c2); printf("  waitable %s", wait ? "yes" : "no"); for (x = 0; x < 4; x++) printf(" %lx", WaitForSingleObject(wait, 100)); printf("\n"); fill(c, red); IDXGISwapChain1_Present(c, 0, 0); printf("  after a present %lx %lx\n", WaitForSingleObject(wait, 1000), WaitForSingleObject(wait, 60));
    printf("resizing:\n");
    IDXGISwapChain1_GetBuffer(c, 0, &IID_ID3D11Texture2D, (void **)&t); hr = IDXGISwapChain1_ResizeBuffers(c, 0, 128, 64, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT); printf("  with a buffer in use %08lx\n", hr); ID3D11Texture2D_Release(t); ID3D11DeviceContext_ClearState(ctx); ID3D11DeviceContext_Flush(ctx);
    hr = IDXGISwapChain1_ResizeBuffers(c, 0, 128, 64, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT); IDXGISwapChain1_GetDesc1(c, &g); printf("  larger %08lx %ux%u buffer 0 %s\n", hr, g.Width, g.Height, buffer(c, 0)); hr = IDXGISwapChain1_ResizeBuffers(c, 0, 0, 0, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT); IDXGISwapChain1_GetDesc1(c, &g); printf("  to nothing %08lx %ux%u\n", hr, g.Width, g.Height);
    hr = IDXGISwapChain1_ResizeBuffers(c, 3, 32, 32, DXGI_FORMAT_R8G8B8A8_UNORM, 0); printf("  another flag %08lx\n", hr); fill(c, blue); hr = IDXGISwapChain1_Present(c, 1, 0); printf("  present %08lx\n", hr); hr = IDXGISwapChain1_Present(c, 5, 0); printf("  sync interval 5 %08lx\n", hr); hr = IDXGISwapChain1_Present(c, 0, DXGI_PRESENT_TEST); printf("  test %08lx\n", hr);
    IDXGISwapChain2_Release(c2); printf("  left %lu\n", IDXGISwapChain1_Release(c)); return 0;
}
