/* d2dedge.cpp: Direct2D at its edges: dashes far too small to see, and a command list closed while it is drawn to (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static d2dedge.cpp -o d2dedge.exe -ld3d11 -ld2d1 -ldxgi -lole32 -luuid -lwindowscodecs */
#define _WIN32_WINNT 0x0a00
#include <stdio.h>
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <d2d1_1.h>
#include <wincodec.h>
#define N 32
static ID2D1Factory1 *fac; static ID2D1DeviceContext *dc; static ID2D1Bitmap1 *target, *back; static ID2D1SolidColorBrush *red;
static DWORD WINAPI watch(void *) { Sleep(60000); printf("it never came back\n"); ExitProcess(3); return 0; }
static void row(const char *what, HRESULT hr, bool strength = true)
{
    D2D1_MAPPED_RECT m; int on = 0; DWORD most = 0; back->CopyFromBitmap(NULL, target, NULL); back->Map(D2D1_MAP_OPTIONS_READ, &m);
    for (int x = 0; x < N; x++) { DWORD v = ((DWORD *)(m.bits + 16 * m.pitch))[x]; if (v >> 24) on++; if (v >> 24 > most) most = v >> 24; }
    back->Unmap(); printf("%s: %08lx, %s of the line is drawn, %s\n", what, hr, on == N ? "all" : on ? "part" : "none", !strength ? "in a color between" : most > 0xf0 ? "full" : most > 0x90 ? "strong" : most > 0x60 ? "half" : most ? "faint" : "nothing");
}
static void spots(const char *what)
{
    D2D1_MAPPED_RECT m; back->CopyFromBitmap(NULL, target, NULL); back->Map(D2D1_MAP_OPTIONS_READ, &m); printf("%s: ", what); for (int x = 0; x < N; x++) { DWORD v = ((DWORD *)(m.bits + 16 * m.pitch))[x]; printf("%c", v >> 24 > 0xf0 ? ((v & 0xff) > 0x80 ? 'b' : (v >> 16 & 0xff) > 0x80 ? 'r' : 'k') : v >> 24 ? '+' : '.'); } printf("\n"); back->Unmap();
}
static void dash(const char *what, float width, const float *d, int n, D2D1_CAP_STYLE cap)
{
    ID2D1StrokeStyle1 *s = NULL; D2D1_STROKE_STYLE_PROPERTIES1 p = {}; p.startCap = p.endCap = D2D1_CAP_STYLE_FLAT; p.dashCap = cap; p.miterLimit = 10; p.dashStyle = D2D1_DASH_STYLE_CUSTOM; HRESULT hr = fac->CreateStrokeStyle(&p, d, n, &s);
    if (FAILED(hr)) { printf("%s: no style, %08lx\n", what, hr); return; } D2D1_COLOR_F none = {}; D2D1_POINT_2F a = {0, 16.5f}, b = {N, 16.5f}; dc->BeginDraw(); dc->Clear(&none); dc->DrawLine(a, b, red, width, s); hr = dc->EndDraw(); s->Release(); row(what, hr, cap == D2D1_CAP_STYLE_FLAT);
}
int main()
{
    ID3D11Device *dev; IDXGIDevice *dx; ID2D1Device *d2; setvbuf(stdout, NULL, _IONBF, 0); CreateThread(NULL, 0, watch, NULL, 0, NULL);
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, NULL))) { printf("no device\n"); return 1; }
    dev->QueryInterface(IID_IDXGIDevice, (void **)&dx); D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), NULL, (void **)&fac); fac->CreateDevice(dx, &d2); d2->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc);
    D2D1_BITMAP_PROPERTIES1 p = {}; p.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM; p.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED; p.dpiX = p.dpiY = 96; D2D1_SIZE_U z = {N, N}; p.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET; dc->CreateBitmap(z, NULL, 0, &p, &target); p.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW; dc->CreateBitmap(z, NULL, 0, &p, &back);
    D2D1_COLOR_F c = {1, 0, 0, 1}; dc->CreateSolidColorBrush(&c, NULL, &red); dc->SetTarget(target);
    { float d[] = {4, 4}; dash("dashes to see", 1, d, 2, D2D1_CAP_STYLE_FLAT); }
    { float d[] = {.01f, .01f}; dash("a hundredth", 1, d, 2, D2D1_CAP_STYLE_FLAT); }
    { float d[] = {1e-8f, 1e-8f}; dash("next to nothing", 1, d, 2, D2D1_CAP_STYLE_FLAT); dash("next to nothing, round", 1, d, 2, D2D1_CAP_STYLE_ROUND); }
    { float d[] = {4, 4}; dash("a line of next to no width", 1e-7f, d, 2, D2D1_CAP_STYLE_FLAT); }
    { float d[] = {2, 10, 10, 2}; dash("dashes unlike each other", 1, d, 4, D2D1_CAP_STYLE_FLAT); spots("where they are"); }
    { float d[] = {4, 1e-9f}; dash("a gap of next to nothing", 1, d, 2, D2D1_CAP_STYLE_FLAT); }
    ID2D1CommandList *l; ID2D1Image *t = NULL; HRESULT cl, hr; dc->CreateCommandList(&l); D2D1_RECT_F r = {2, 2, 9, 9}; dc->SetTarget(l); dc->BeginDraw(); dc->FillRectangle(&r, red); dc->PushAxisAlignedClip(&r, D2D1_ANTIALIAS_MODE_ALIASED); cl = l->Close(); dc->GetTarget(&t); printf("closed while drawn to: %08lx, target %s\n", cl, !t ? "none" : t == l ? "the list" : "another"); if (t) t->Release();
    dc->FillRectangle(&r, red); dc->PopAxisAlignedClip(); hr = dc->EndDraw(); printf("the end of the drawing: %08lx\n", hr); dc->BeginDraw(); dc->FillRectangle(&r, red); hr = dc->EndDraw(); printf("and the next: %08lx\n", hr); l->Release();
    dc->CreateCommandList(&l); dc->SetTarget(l); dc->BeginDraw(); dc->FillRectangle(&r, red); cl = l->Close(); t = NULL; dc->GetTarget(&t); dc->FillRectangle(&r, red); hr = dc->EndDraw(); printf("closed with nothing pushed: %08lx, target %s, the end %08lx\n", cl, t ? "there" : "none", hr); if (t) t->Release(); l->Release();
    dc->CreateCommandList(&l); dc->SetTarget(l); dc->BeginDraw(); dc->PushAxisAlignedClip(&r, D2D1_ANTIALIAS_MODE_ALIASED); dc->FillRectangle(&r, red); hr = dc->EndDraw(); cl = l->Close(); printf("pushed and never popped: the end %08lx, closed %08lx\n", hr, cl); l->Release();
    dc->SetTarget(NULL); dc->BeginDraw(); hr = dc->EndDraw(); printf("no target, nothing drawn: %08lx\n", hr); dc->BeginDraw(); dc->FillRectangle(&r, red); hr = dc->EndDraw(); printf("no target: %08lx\n", hr);
    ID2D1SolidColorBrush *blue; D2D1_COLOR_F bc = {0, 0, 1, 1}, half = {0, 0, 0, .5f}, zero = {}; dc->CreateSolidColorBrush(&bc, NULL, &blue); D2D1_RECT_F left = {0, 0, 8, N}, most = {4, 0, 24, N}, small = {12, 0, 16, N};
    for (int k = 0; k < 5; k++)
    {
        /* a list that clears: before it is drawn there is blue on the left of the picture */
        static const char *const n[] = {"a list that clears to nothing", "one that clears to half black", "one that clears within a clip", "one that never clears", "one that clears to nothing within a clip"};
        dc->CreateCommandList(&l); dc->SetTarget(l); dc->BeginDraw(); dc->FillRectangle(&most, red); if (k == 0) dc->Clear(&zero); if (k == 1) dc->Clear(&half); if (k == 2 || k == 4) { dc->PushAxisAlignedClip(&small, D2D1_ANTIALIAS_MODE_ALIASED); dc->Clear(k == 4 ? &zero : &bc); dc->PopAxisAlignedClip(); } D2D1_RECT_F late = {26, 0, 28, N}; dc->FillRectangle(&late, red); dc->EndDraw(); l->Close();
        dc->SetTarget(target); dc->BeginDraw(); dc->Clear(&zero); dc->FillRectangle(&left, blue); dc->DrawImage(l, NULL, NULL, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, D2D1_COMPOSITE_MODE_SOURCE_OVER); hr = dc->EndDraw(); printf("%08lx ", hr); spots(n[k]); l->Release();
    }
    { /* an effect whose input is a list that draws the effect */
        static const GUID crop = {0xe23f7110, 0x0e9a, 0x4324, {0xaf, 0x47, 0x6a, 0x2c, 0x0c, 0x46, 0xf3, 0x5b}}; ID2D1Effect *e = NULL; ID2D1Image *o; dc->CreateEffect(crop, &e); e->GetOutput(&o); dc->CreateCommandList(&l); dc->SetTarget(l); dc->BeginDraw(); dc->DrawImage(o, NULL, NULL, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, D2D1_COMPOSITE_MODE_SOURCE_OVER); hr = dc->EndDraw(); cl = l->Close(); e->SetInput(0, l);
        dc->SetTarget(target); dc->BeginDraw(); dc->Clear(&zero); dc->DrawImage(o, NULL, NULL, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, D2D1_COMPOSITE_MODE_SOURCE_OVER); HRESULT h2 = dc->EndDraw(); printf("an effect within itself: %08lx %08lx, drawn %08lx\n", hr, cl, h2); }
    { /* a picture of WIC's as an effect: 8 pixels, the first half blue, the rest red and half seen through */
        static const GUID source = {0x5fb6c24d, 0xc6dd, 0x4231, {0x94, 0x04, 0x50, 0xf4, 0xd5, 0xc3, 0x25, 0x2d}}; CoInitialize(NULL); IWICImagingFactory *w; IWICBitmap *bm; ID2D1Effect *e = NULL; ID2D1Image *o; DWORD px[8 * N]; for (int i = 0; i < 8 * N; i++) px[i] = i % 8 < 4 ? 0xff0000ff : 0x80ff0000;
        CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, (void **)&w); w->CreateBitmapFromMemory(8, N, GUID_WICPixelFormat32bppBGRA, 32, sizeof(px), (BYTE *)px, &bm); hr = dc->CreateEffect(source, &e); IWICBitmapSource *bs = bm; HRESULT h2 = e->SetValue(0, D2D1_PROPERTY_TYPE_IUNKNOWN, (BYTE *)&bs, sizeof(bs)); e->GetOutput(&o); D2D1_RECT_F bounds = {};
        for (int k = 0; k < 2; k++) { D2D1_VECTOR_2F two = {2, 1}; if (k) e->SetValue(1, D2D1_PROPERTY_TYPE_VECTOR2, (BYTE *)&two, 8); dc->GetImageLocalBounds(o, &bounds); dc->SetTarget(target); dc->BeginDraw(); dc->Clear(&zero); dc->DrawImage(o, NULL, NULL, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, D2D1_COMPOSITE_MODE_SOURCE_OVER); HRESULT h3 = dc->EndDraw(); printf("%08lx %08lx %08lx, %g wide, ", hr, h2, h3, bounds.right - bounds.left); if (k) printf("twice as wide\n"); else spots("a picture of WIC's"); }
        IWICBitmapSource *got = NULL; hr = e->GetValue(0, D2D1_PROPERTY_TYPE_IUNKNOWN, (BYTE *)&got, sizeof(got)); printf("asked for it again: %08lx %s\n", hr, got == bs ? "the same" : got ? "another" : "none"); bm->AddRef(); ULONG before = bm->Release(); o->Release(); e->Release(); if (got) got->Release(); bm->AddRef(); ULONG after = bm->Release(); printf("held no longer: %s\n", after == 1 ? "yes" : "no"); }
    { /* a device of an old level */
        D3D_FEATURE_LEVEL v = D3D_FEATURE_LEVEL_10_0; ID3D11Device *old; ID2D1DeviceContext *k = NULL; hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &v, 1, D3D11_SDK_VERSION, &old, NULL, NULL); if (!hr) { old->QueryInterface(IID_IDXGIDevice, (void **)&dx); hr = fac->CreateDevice(dx, &d2); if (!hr) hr = d2->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &k); } printf("a device of level 10.0: %08lx %s\n", hr, k ? "with a context" : "without"); }
    dc->SetTarget(target); D2D1_COLOR_F none = {}; D2D1_POINT_2F a = {0, 16.5f}, b = {N, 16.5f}; dc->BeginDraw(); dc->Clear(&none); dc->DrawLine(a, b, red, 3, NULL); hr = dc->EndDraw(); row("back at the picture", hr); return 0;
}
