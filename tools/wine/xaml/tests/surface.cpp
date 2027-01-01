// SPDX-License-Identifier: MIT
// surface.exe [SECONDS]: the toolkit's device out of public parts (compat/content/device.cpp) draws and shows pictures in a child window (N-927t, step 4). The same lines on Windows and in nisse's Wine.
// Build: clang++ -municode -static -include compat/nisse_first2.h -I compat -I winc surface.cpp compat/content/device.cpp, see CMakeLists.txt.
#include <nisse_compositor.h>
#include <windows.ui.composition.interop.h>
#include <d3d11_1.h>
#include <d2d1_1.h>
#include <dxgi1_2.h>
#include <roapi.h>
#include <stdio.h>
#include <stdlib.h>
namespace wuc = ABI::Windows::UI::Composition;
using Microsoft::WRL::ComPtr;
static ComPtr<wuc::ICompositor> compositor; static ComPtr<wuc::IVisualCollection> shown;
static void pump(DWORD ms) { for (ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end; Sleep(5)) for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m); }
static void paint(IDCompositionSurface *s, const char *what, D2D1_COLOR_F color, const RECT *part = nullptr)
{
    ComPtr<ID2D1DeviceContext> d; POINT at = {}; HRESULT hr = s->BeginDraw(part, __uuidof(ID2D1DeviceContext), reinterpret_cast<void **>(d.GetAddressOf()), &at), end = E_FAIL;
    if (SUCCEEDED(hr)) { ComPtr<ID2D1SolidColorBrush> b; d->SetTransform(D2D1::Matrix3x2F::Translation(at.x, at.y)); d->Clear(color); d->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &b); d->FillRectangle(D2D1::RectF(10, 10, 20, 20), b.Get()); b.Reset(); d.Reset(); end = s->EndDraw(); }
    printf("%s: begin %08lx end %08lx\n", what, hr, end);
}
static void show(wuc::ICompositionSurface *s, float x, float w, float h)
{
    ComPtr<wuc::ICompositionSurfaceBrush> b; ComPtr<wuc::ICompositionBrush> p; ComPtr<wuc::ISpriteVisual> v; ComPtr<wuc::IVisual> i; compositor->CreateSurfaceBrushWithSurface(s, &b); b.As(&p); compositor->CreateSpriteVisual(&v); v->put_Brush(p.Get()); v.As(&i); i->put_Size({w, h}); i->put_Offset({x, 10, 0}); shown->InsertAtTop(i.Get());
}
int wmain(int count, wchar_t **words)
{
    setvbuf(stdout, nullptr, _IONBF, 0); RoInitialize(RO_INIT_SINGLETHREADED); SetProcessDPIAware();
    WNDCLASSW c = {}; c.lpfnWndProc = DefWindowProcW; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"nisse surface"; c.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)); RegisterClassW(&c);
    HWND top = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOPMOST, c.lpszClassName, L"nisse surface", WS_POPUP, 60, 60, 520, 80, nullptr, nullptr, c.hInstance, nullptr), child = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, c.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 0, 0, 520, 80, top, nullptr, c.hInstance, nullptr); ShowWindow(top, SW_SHOWNOACTIVATE);
    ComPtr<IDCompositionDevice2> device; HRESULT hr = nisse::MakeDevice(&device); printf("device %08lx\n", hr); if (FAILED(hr)) return 1;
    printf("compositor %08lx", device.As(&compositor)); ComPtr<wuc::ICompositor5> five; printf(" 5: %08lx", device.As(&five)); ComPtr<IDCompositionDevice> old; printf(" old device: %08lx\n", device.As(&old));
    DCOMPOSITION_FRAME_STATISTICS stats; hr = old->GetFrameStatistics(&stats); printf("statistics %08lx, a rate %d\n", hr, stats.currentCompositionRate.Numerator > 0 && stats.currentCompositionRate.Denominator > 0);
    ComPtr<ID3D11Device> d3d; ComPtr<ID2D1Factory1> f; ComPtr<ID2D1Device> d2d; ComPtr<IDXGIDevice> dxgi; hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &d3d, nullptr, nullptr); printf("d3d %08lx", hr);
    D2D1_FACTORY_OPTIONS o = {}; D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory1), &o, reinterpret_cast<void **>(f.GetAddressOf())); d3d.As(&dxgi); hr = f->CreateDevice(dxgi.Get(), &d2d); printf(" d2d %08lx\n", hr);
    ComPtr<IDCompositionSurfaceFactory> by, plain; hr = device->CreateSurfaceFactory(d2d.Get(), &by); printf("factory of d2d %08lx", hr); hr = device->CreateSurfaceFactory(d3d.Get(), &plain); printf(", of d3d %08lx\n", hr);
    ComPtr<wuc::Desktop::IDesktopWindowTarget> target; ComPtr<wuc::ICompositorDesktopInterop> desk; ComPtr<wuc::ICompositionTarget> ct; ComPtr<wuc::IContainerVisual> root; ComPtr<wuc::IVisual> rv;
    compositor.As(&desk); hr = desk->CreateDesktopWindowTarget(child, FALSE, &target); printf("target %08lx\n", hr); target.As(&ct); compositor->CreateContainerVisual(&root); root.As(&rv); ct->put_Root(rv.Get()); root->get_Children(&shown);
    ComPtr<IDCompositionSurface> one, mask, raw, later; ComPtr<IDCompositionVirtualSurface> wide; ComPtr<wuc::ICompositionSurface> w;
    hr = by->CreateSurface(60, 60, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &one); printf("surface %08lx\n", hr); paint(one.Get(), "red", D2D1::ColorF(1, 0, 0)); hr = nisse::WrapSurface(device.Get(), one.Get(), &w); printf("wrapped %08lx\n", hr); show(w.Get(), 10, 60, 60);
    hr = by->CreateSurface(60, 60, DXGI_FORMAT_A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &mask); printf("mask %08lx\n", hr);
    hr = by->CreateVirtualSurface(60, 60, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &wide); printf("virtual %08lx resized %08lx\n", hr, wide->Resize(100, 60)); RECT part = {0, 0, 100, 60}; paint(wide.Get(), "green", D2D1::ColorF(0, 1, 0), &part); w.Reset(); nisse::WrapSurface(device.Get(), wide.Get(), &w); show(w.Get(), 80, 100, 60);
    RECT keep = {0, 0, 100, 60}; printf("trimmed %08lx\n", wide->Trim(&keep, 1));
    hr = plain->CreateSurface(60, 60, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, &raw); printf("of d3d %08lx", hr); // drawn as the toolkit does it: bytes copied into the texture
    ComPtr<IDXGISurface> dx; POINT at = {}; hr = raw->BeginDraw(nullptr, __uuidof(IDXGISurface), reinterpret_cast<void **>(dx.GetAddressOf()), &at); printf(" begin %08lx", hr);
    if (SUCCEEDED(hr)) { ComPtr<ID3D11Texture2D> t; ComPtr<ID3D11DeviceContext> dc; dx.As(&t); d3d->GetImmediateContext(&dc); static DWORD blue[60 * 60]; for (DWORD &p : blue) p = 0xff0000ff; D3D11_BOX box = {static_cast<UINT>(at.x), static_cast<UINT>(at.y), 0, static_cast<UINT>(at.x) + 60, static_cast<UINT>(at.y) + 60, 1}; dc->UpdateSubresource(t.Get(), 0, &box, blue, 240, 0); t.Reset(); dx.Reset(); printf(" end %08lx", raw->EndDraw()); }
    printf("\n"); w.Reset(); nisse::WrapSurface(device.Get(), raw.Get(), &w); show(w.Get(), 190, 60, 60);
    w.Reset(); hr = nisse::WrapSurface(device.Get(), nullptr, &w); printf("without a picture %08lx\n", hr);
    if (w) { show(w.Get(), 260, 60, 60); by->CreateSurface(60, 60, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &later); paint(later.Get(), "yellow", D2D1::ColorF(1, 1, 0)); printf("given one %08lx\n", nisse::SetWrappedSurface(w.Get(), later.Get())); }
    pump(700); HDC screen = GetDC(nullptr); const struct { const char *what; int x, y; } places[] = {{"beside", 65, 65}, {"red", 110, 110}, {"its dot", 85, 85}, {"green", 230, 110}, {"its dot", 155, 85}, {"blue from bytes", 280, 110}, {"later", 350, 110}, {"its dot", 335, 85}};
    for (auto &p : places) printf("%s %06lx\n", p.what, GetPixel(screen, p.x, p.y)); if (count > 1) pump(1000 * _wtoi(words[1])); printf("done\n"); ExitProcess(0);
}
