/* dchandle.cpp: a picture that one process draws and another one shows, by the handle of a composition surface (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static dchandle.cpp -o dchandle.exe -ldcomp -ld3d11 -ld2d1 -ldxgi -lgdi32 -luuid
 * The window and the letters are those of dctree.cpp. The program starts itself again as the one that draws. */
#define _WIN32_WINNT 0x0a00
#define NTDDI_VERSION 0x0a00000c
#include <stdio.h>
#include <initializer_list>
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_4.h>
#include <dcomp.h>
/* mingw-w64 has this one without its number */
__CRT_UUID_DECL(IDCompositionSurface, 0xbb8a4953, 0x2c99, 0x4f5a, 0x96, 0xf5, 0x48, 0x19, 0x02, 0x7f, 0xa3, 0xac)

static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static HWND win; static IDCompositionDesktopDevice *dc; static IDCompositionTarget *target; static IDXGIFactory2 *fac; static IDXGIFactoryMedia *med;
static const float R[4]={1,0,0,1}, G[4]={0,1,0,1}, B[4]={0,0,1,1}, W[4]={1,1,1,1}, Y[4]={1,1,0,1}, C[4]={0,1,1,1};
typedef HRESULT (WINAPI *create_t)(DWORD, SECURITY_ATTRIBUTES *, HANDLE *); static create_t make;

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PAINT) { PAINTSTRUCT p; HDC d = BeginPaint(h, &p); RECT r = {0,0,64,64}; HBRUSH b = CreateSolidBrush(RGB(255,0,255)); FillRect(d, &r, b); DeleteObject(b); EndPaint(h, &p); return 0; }
    return DefWindowProcA(h, m, w, l);
}
static void wait(int ms) { DWORD end = GetTickCount() + ms; MSG m; while ((int)(end - GetTickCount()) > 0) { while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(5); } }

static char letter(COLORREF c)
{
    int r = GetRValue(c), g = GetGValue(c), b = GetBValue(c); auto on = [](int v) { return v > 240; }; auto off = [](int v) { return v < 15; };
    if (on(r) && off(g) && off(b)) return 'r'; if (off(r) && on(g) && off(b)) return 'g'; if (off(r) && off(g) && on(b)) return 'b'; if (on(r) && on(g) && on(b)) return 'w'; if (off(r) && off(g) && off(b)) return 'k';
    if (on(r) && on(g) && off(b)) return 'y'; if (off(r) && on(g) && on(b)) return 'c'; if (on(r) && off(g) && on(b)) return 'm'; return '0' + (r + 32) / 64;
}
static void show(const char *what)
{
    HDC s = GetDC(NULL), m = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, 64, 64); RECT w; SelectObject(m, b); wait(200); GetWindowRect(win, &w); BitBlt(m, 0, 0, 64, 64, s, w.left, w.top, SRCCOPY); printf("%s\n", what);
    for (int y = 0; y < 8; y++) { printf("  |"); for (int x = 0; x < 8; x++) { char a = letter(GetPixel(m, x * 8 + 2, y * 8 + 2)), z = letter(GetPixel(m, x * 8 + 5, y * 8 + 5)); putchar(a == z ? a : '?'); } printf("|\n"); }
    DeleteDC(m); DeleteObject(b); ReleaseDC(NULL, s);
}
static IDCompositionVisual2 *visual(IUnknown *content, float x = 0, float y = 0) { IDCompositionVisual2 *v; dc->CreateVisual(&v); if (content) v->SetContent(content); v->SetOffsetX(x); v->SetOffsetY(y); return v; }
static IDCompositionVisual2 *fresh(void) { IDCompositionVisual2 *r = visual(NULL); target->SetRoot(r); return r; }
static D2D_MATRIX_3X2_F M(float a, float b, float c, float d, float e, float f) { D2D_MATRIX_3X2_F m; float v[6] = {a,b,c,d,e,f}; memcpy(&m, v, sizeof(m)); return m; }
static D2D_RECT_F F(float l, float t, float r, float b) { D2D_RECT_F x = {l, t, r, b}; return x; }
static D2D1_COLOR_F K(float r, float g, float b) { D2D1_COLOR_F x = {r, g, b, 1}; return x; }
static RECT rc(int l, int t, int r, int b) { RECT x = {l, t, r, b}; return x; }


static void paint(IDXGISwapChain1 *c, const float *color)
{
    ID3D11Texture2D *t; ID3D11RenderTargetView *v; c->GetBuffer(0, IID_ID3D11Texture2D, (void **)&t); dev->CreateRenderTargetView(t, NULL, &v); ctx->ClearRenderTargetView(v, color); v->Release(); t->Release(); HRESULT hr = c->Present(0, 0); if (hr) printf("  presented %08lx\n", hr);
}
static DXGI_SWAP_CHAIN_DESC1 desc(UINT w, UINT h) { DXGI_SWAP_CHAIN_DESC1 d = {}; d.Width = w; d.Height = h; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.Scaling = DXGI_SCALING_STRETCH; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED; return d; }
static HRESULT chain(HANDLE h, const DXGI_SWAP_CHAIN_DESC1 &d, IDXGISwapChain1 **c) { *c = NULL; return med->CreateSwapChainForCompositionSurfaceHandle(dev, h, &d, NULL, c); }

/* the one that draws: a letter on its input, a line when it is done */
static int child(HANDLE h)
{
    IDXGISwapChain1 *c = NULL; HRESULT hr; char l; DWORD n;
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE), o = GetStdHandle(STD_OUTPUT_HANDLE); auto say = [&](HRESULT r) { char b[16]; sprintf(b, "%08lx\n", r); WriteFile(o, b, 9, &n, NULL); };
    while (ReadFile(in, &l, 1, &n, NULL) && n)
        switch (l)
        {
        case 'c': say(chain(h, desc(32, 32), &c)); break;
        case 'r': paint(c, R); ctx->Flush(); say(0); break;
        case 'g': paint(c, G); ctx->Flush(); say(0); break;
        case 'l': hr = c->ResizeBuffers(0, 48, 48, DXGI_FORMAT_UNKNOWN, 0); paint(c, B); ctx->Flush(); say(hr); break;
        case 'm': for (int i = 0; i < 200; i++) { paint(c, i & 1 ? R : Y); if (i % 20 == 0) Sleep(5); } paint(c, C); ctx->Flush(); say(0); break;
        case 'x': c->Release(); c = NULL; ctx->ClearState(); ctx->Flush(); say(0); break;
        case 'q': say(0); ExitProcess(0);
        }
    return 0;
}
static HANDLE to_child, from_child;
static void tell(char l, const char *what) { char b[16] = {}; DWORD n; WriteFile(to_child, &l, 1, &n, NULL); if (!ReadFile(from_child, b, 9, &n, NULL)) n = 0; b[8] = 0; printf("  the other one %s %s\n", what, n ? b : "is gone"); }

int main(int argc, char **argv)
{
    IDXGIDevice *dx; IDXGIAdapter *ad; HRESULT hr, h2; WNDCLASSA wc = {}; IDCompositionVisual2 *r, *a; IUnknown *u; HANDLE h, g, e = CreateEventA(NULL, TRUE, FALSE, NULL); IDXGISwapChain1 *c, *c2;
    setvbuf(stdout, NULL, _IONBF, 0); make = (create_t)GetProcAddress(LoadLibraryA("dcomp"), "DCompositionCreateSurfaceHandle");
    if (FARPROC f = GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext")) ((BOOL (WINAPI *)(HANDLE))f)((HANDLE)-4);
    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, &ctx); if (FAILED(hr)) { printf("no device\n"); return 1; }
    dev->QueryInterface(IID_IDXGIDevice, (void **)&dx); dx->GetAdapter(&ad); ad->GetParent(IID_IDXGIFactory2, (void **)&fac); hr = fac->QueryInterface(IID_IDXGIFactoryMedia, (void **)&med); if (FAILED(hr)) { printf("no media factory %08lx\n", hr); return 1; }
    if (argc > 1) return child((HANDLE)(ULONG_PTR)strtoul(argv[1], NULL, 16));
    hr = DCompositionCreateDevice3(dx, __uuidof(IDCompositionDesktopDevice), (void **)&dc); if (FAILED(hr)) { printf("no desktop device %08lx\n", hr); return 1; }
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse dchandle"; RegisterClassA(&wc);
    win = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, "", WS_POPUP, 40, 40, 64, 64, NULL, NULL, wc.hInstance, NULL); ShowWindow(win, SW_SHOWNOACTIVATE); UpdateWindow(win); wait(300); dc->CreateTargetForHwnd(win, TRUE, &target);

    printf("handles:\n");
    for (DWORD access : {0u, 1u, 2u, 3u, 4u, 0x1f0003u, 0x2000000u, 0x10000000u, 0x80000000u}) { h = NULL; hr = make(access, NULL, &h); c = NULL; u = NULL; HRESULT h3 = 0; if (!hr) { h2 = chain(h, desc(16, 16), &c); h3 = dc->CreateSurfaceFromHandle(h, &u); printf("  access %#lx: %08lx swap chain %08lx surface %08lx\n", access, hr, h2, h3); if (c) c->Release(); if (u) u->Release(); CloseHandle(h); } else printf("  access %#lx: %08lx\n", access, hr); }
    hr = make(3, NULL, NULL); printf("  nowhere to put it %08lx\n", hr);
    { SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE}; DWORD f = 0; make(3, &sa, &h); GetHandleInformation(h, &f); printf("  inherited: %s\n", f & HANDLE_FLAG_INHERIT ? "yes" : "no"); CloseHandle(h); }
    hr = dc->CreateSurfaceFromHandle(NULL, &u); h2 = dc->CreateSurfaceFromHandle(e, &u); printf("  a surface of nothing %08lx, of an event %08lx\n", hr, h2); hr = chain(NULL, desc(16, 16), &c); h2 = chain(e, desc(16, 16), &c2); printf("  a swap chain of nothing %08lx, of an event %08lx\n", hr, h2);
    make(3, NULL, &h); u = NULL; hr = dc->CreateSurfaceFromHandle(h, &u); if (u) { static const struct { const char *n; GUID g; } I[] = { {"Surface", __uuidof(IDCompositionSurface)}, {"SwapChain", IID_IDXGISwapChain}, {"DXGIObject", IID_IDXGIObject}, {"Unknown", IID_IUnknown} }; printf("  the surface is"); for (auto &i : I) { IUnknown *o; if (SUCCEEDED(u->QueryInterface(i.g, (void **)&o))) { printf(" %s", i.n); o->Release(); } } printf("\n"); }

    printf("swap chains:\n");
    { DXGI_SWAP_CHAIN_DESC1 d; auto t = [&](const char *n) { hr = chain(h, d, &c); printf("  %-22s %08lx\n", n, hr); if (c) c->Release(); };
      d = desc(16, 16); t("as it should be"); d.Width = 0; t("no width"); d = desc(16, 16); d.BufferCount = 1; t("one buffer"); d.BufferCount = 3; t("three buffers"); d.BufferCount = 17; t("seventeen buffers"); d = desc(16, 16); d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; t("flip discard"); d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; t("discard"); d.SwapEffect = DXGI_SWAP_EFFECT_SEQUENTIAL; t("sequential"); d = desc(16, 16); d.Scaling = DXGI_SCALING_NONE; t("not scaled"); d = desc(16, 16); d.AlphaMode = DXGI_ALPHA_MODE_IGNORE; t("alpha ignored"); d.AlphaMode = DXGI_ALPHA_MODE_STRAIGHT; t("straight alpha"); d.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED; t("alpha not told");
      d = desc(16, 16); d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; t("R8G8B8A8"); d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; t("R16G16B16A16_FLOAT"); d.Format = DXGI_FORMAT_R10G10B10A2_UNORM; t("R10G10B10A2"); d.Format = DXGI_FORMAT_NV12; t("NV12, alpha"); d.AlphaMode = DXGI_ALPHA_MODE_IGNORE; t("NV12"); d.Format = DXGI_FORMAT_YUY2; t("YUY2"); d.Format = DXGI_FORMAT_R32_FLOAT; t("R32_FLOAT"); }
    hr = chain(h, desc(32, 32), &c); h2 = chain(h, desc(32, 32), &c2); printf("  one %08lx, another one meanwhile %08lx\n", hr, h2); { HWND w = (HWND)7; DXGI_SWAP_CHAIN_DESC1 d = {}; hr = c->GetHwnd(&w); h2 = c->GetDesc1(&d); printf("  its window %08lx %s, described %08lx %u x %u, %u buffers, effect %u, scaling %u, alpha %u, flags %#x\n", hr, w ? "something" : "none", h2, d.Width, d.Height, d.BufferCount, d.SwapEffect, d.Scaling, d.AlphaMode, d.Flags); BOOL full = 7; hr = c->GetFullscreenState(&full, NULL); h2 = c->SetFullscreenState(TRUE, NULL); printf("  full screen %08lx %d, set %08lx\n", hr, full, h2); }

    r = fresh(); a = visual(NULL, 8, 8); r->AddVisual(a, FALSE, NULL); { IDCompositionVisual2 *warm = visual(NULL); warm->Release(); }
    hr = a->SetContent(u); printf("content %08lx\n", hr); hr = dc->Commit(); wait(1200); show("never presented"); paint(c, R); show("red, no commit after it"); paint(c, G); show("green"); hr = c->ResizeBuffers(0, 48, 48, DXGI_FORMAT_UNKNOWN, 0); printf("  larger %08lx\n", hr); show("larger, not presented"); paint(c, B); show("blue");
    c->Release(); ctx->ClearState(); ctx->Flush(); show("the swap chain is gone"); hr = chain(h, desc(32, 32), &c); printf("  a new one %08lx\n", hr); show("a new one, not presented"); if (c) { paint(c, W); show("white"); }
    { IUnknown *u2 = NULL; hr = dc->CreateSurfaceFromHandle(h, &u2); IDCompositionVisual2 *b = visual(u2, 32, 32); r->AddVisual(b, TRUE, NULL); dc->Commit(); show("a second surface of the handle"); r->RemoveVisual(b); CloseHandle(h); if (c) paint(c, Y); dc->Commit(); show("the handle closed, yellow"); a->SetContent(c); dc->Commit(); show("the swap chain itself as the content"); a->SetContent(NULL); dc->Commit(); if (c) c->Release(); ctx->ClearState(); ctx->Flush(); u->Release(); }

    printf("two processes:\n");
    { SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE}; HANDLE ir, iw, or_, ow, mine; STARTUPINFOA si = {sizeof(si)}; PROCESS_INFORMATION pi; char cmd[MAX_PATH + 32], me[MAX_PATH]; hr = make(3, &sa, &h); CreatePipe(&ir, &iw, &sa, 0); CreatePipe(&or_, &ow, &sa, 0); SetHandleInformation(iw, HANDLE_FLAG_INHERIT, 0); SetHandleInformation(or_, HANDLE_FLAG_INHERIT, 0);
      si.dwFlags = STARTF_USESTDHANDLES; si.hStdInput = ir; si.hStdOutput = ow; si.hStdError = GetStdHandle(STD_ERROR_HANDLE); GetModuleFileNameA(NULL, me, MAX_PATH); sprintf(cmd, "\"%s\" %lx", me, (unsigned long)(ULONG_PTR)h); if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) { printf("no other process %lu\n", GetLastError()); return 1; } CloseHandle(ir); CloseHandle(ow); to_child = iw; from_child = or_;
      DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &mine, 1, FALSE, 0); hr = dc->CreateSurfaceFromHandle(mine, &u); hr |= a->SetContent(u); dc->Commit(); printf("  shown here %08lx\n", hr); tell('c', "makes a swap chain"); show("not presented yet"); tell('r', "presents"); show("red of the other one"); hr = chain(h, desc(16, 16), &c); printf("  a swap chain here too %08lx\n", hr); if (c) c->Release(); tell('g', "presents"); show("green of the other one"); tell('l', "makes it larger"); show("blue, larger"); tell('m', "presents a lot"); show("cyan at last");
      tell('x', "releases it"); show("released by the other one"); tell('c', "makes another one"); tell('r', "presents"); show("red again"); tell('q', "ends"); WaitForSingleObject(pi.hProcess, 5000); wait(300); show("the other one is gone"); }
    DestroyWindow(win); return 0;
}
