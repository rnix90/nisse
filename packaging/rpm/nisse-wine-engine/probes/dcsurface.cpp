/* dcsurface.cpp: the surfaces of DirectComposition, which a program draws into without a swap chain (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static dcsurface.cpp -o dcsurface.exe -ldcomp -ld3d11 -ld2d1 -ldxgi -lgdi32 -luuid
 * The window and the letters are those of dctree.cpp. Where in the texture it gets a program is to draw is told by Windows and is another place each time: only that it fits is said here. */
#define _WIN32_WINNT 0x0a00
#define NTDDI_VERSION 0x0a00000c
#include <stdio.h>
#include <initguid.h>
#include <windows.h>
#include <d3d11_4.h>
#include <d2d1_1.h>
#include <dxgi1_3.h>
#include <dcomp.h>
/* mingw-w64 has these without their numbers */
__CRT_UUID_DECL(IDCompositionSurface, 0xbb8a4953, 0x2c99, 0x4f5a, 0x96, 0xf5, 0x48, 0x19, 0x02, 0x7f, 0xa3, 0xac)
__CRT_UUID_DECL(IDCompositionVirtualSurface, 0xae471c51, 0x5f53, 0x4a24, 0x8d, 0x3e, 0xd0, 0xc3, 0x9c, 0x30, 0xb3, 0xf0)

static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static HWND win; static IDCompositionDesktopDevice *dc; static IDCompositionTarget *target;
static const float R[4]={1,0,0,1}, G[4]={0,1,0,1}, B[4]={0,0,1,1}, W[4]={1,1,1,1}, Y[4]={1,1,0,1}, C[4]={0,1,1,1}, HALF[4]={.5f,0,0,.5f}, NONE[4]={0,0,0,0};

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

/* what the texture is, and whether the place in it is for the rectangle */
static HRESULT begin(IDCompositionSurface *s, const RECT *r, ID3D11Texture2D **t, POINT *at) { *t = NULL; at->x = at->y = -7777; return s->BeginDraw(r, IID_ID3D11Texture2D, (void **)t, at); }
static void fill(ID3D11Texture2D *t, int x, int y, int w, int h, const float *c)
{
    /* only what belongs to the drawing may be changed: the texture has other surfaces in it */
    DWORD *p = new DWORD[w * h]; BYTE q[4] = {(BYTE)(c[2]*255), (BYTE)(c[1]*255), (BYTE)(c[0]*255), (BYTE)(c[3]*255)}; for (int i = 0; i < w * h; i++) memcpy(p + i, q, 4);
    D3D11_BOX b = {(UINT)x, (UINT)y, 0, (UINT)(x + w), (UINT)(y + h), 1}; ctx->UpdateSubresource(t, 0, &b, p, w * 4, 0); delete[] p;
}
static HRESULT draw(IDCompositionSurface *s, const RECT *r, int w, int h, const float *c)
{
    ID3D11Texture2D *t; POINT at; HRESULT hr = begin(s, r, &t, &at); if (FAILED(hr)) return hr; fill(t, at.x, at.y, w, h, c); t->Release(); return s->EndDraw();
}
static IDCompositionSurface *surface(UINT w, UINT h, const float *c, DXGI_ALPHA_MODE alpha = DXGI_ALPHA_MODE_PREMULTIPLIED) { IDCompositionSurface *s = NULL; HRESULT hr = dc->CreateSurface(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, alpha, &s); if (FAILED(hr)) { printf("no surface %08lx\n", hr); exit(1); } if (c) { hr = draw(s, NULL, w, h, c); if (hr) printf("  drawn %08lx\n", hr); } return s; }

int main(void)
{
    IDXGIDevice *dx; HRESULT hr, h2, h3; WNDCLASSA wc = {}; IDCompositionVisual2 *r, *a, *b; IDCompositionSurface *s, *z; IDCompositionVirtualSurface *v; ID3D11Texture2D *t, *t2; POINT at; RECT x; IUnknown *u;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (FARPROC f = GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext")) ((BOOL (WINAPI *)(HANDLE))f)((HANDLE)-4);
    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, &ctx); if (FAILED(hr)) { printf("no device\n"); return 1; }
    dev->QueryInterface(IID_IDXGIDevice, (void **)&dx); hr = DCompositionCreateDevice3(dx, __uuidof(IDCompositionDesktopDevice), (void **)&dc); if (FAILED(hr)) { printf("no desktop device %08lx\n", hr); return 1; }
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse dcsurface"; RegisterClassA(&wc);
    win = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, "", WS_POPUP, 40, 40, 64, 64, NULL, NULL, wc.hInstance, NULL); ShowWindow(win, SW_SHOWNOACTIVATE); UpdateWindow(win); wait(300); dc->CreateTargetForHwnd(win, TRUE, &target);

    printf("made:\n");
    { static const struct { const char *n; DXGI_FORMAT f; } FM[] = { {"B8G8R8A8_UNORM", DXGI_FORMAT_B8G8R8A8_UNORM}, {"R8G8B8A8_UNORM", DXGI_FORMAT_R8G8B8A8_UNORM}, {"R16G16B16A16_FLOAT", DXGI_FORMAT_R16G16B16A16_FLOAT}, {"R10G10B10A2_UNORM", DXGI_FORMAT_R10G10B10A2_UNORM}, {"A8_UNORM", DXGI_FORMAT_A8_UNORM}, {"R8_UNORM", DXGI_FORMAT_R8_UNORM}, {"B8G8R8X8_UNORM", DXGI_FORMAT_B8G8R8X8_UNORM}, {"B8G8R8A8_UNORM_SRGB", DXGI_FORMAT_B8G8R8A8_UNORM_SRGB}, {"B8G8R8A8_TYPELESS", DXGI_FORMAT_B8G8R8A8_TYPELESS}, {"NV12", DXGI_FORMAT_NV12}, {"UNKNOWN", DXGI_FORMAT_UNKNOWN} };
      for (auto &f : FM) { printf("  %-20s", f.n); for (int alpha = 0; alpha < 5; alpha++) { s = NULL; hr = dc->CreateSurface(8, 8, f.f, (DXGI_ALPHA_MODE)alpha, &s); printf(" %08lx", hr); if (s) s->Release(); } printf("\n"); }
      static const UINT S[][2] = { {0, 8}, {8, 0}, {1, 1}, {4096, 1}, {16384, 1}, {16385, 1}, {1, 16385}, {1 << 24, 1}, {(1 << 24) + 1, 1} };
      for (auto &q : S) { s = NULL; v = NULL; hr = dc->CreateSurface(q[0], q[1], DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, &s); h2 = dc->CreateVirtualSurface(q[0], q[1], DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, &v); printf("  %u x %u: %08lx virtual %08lx\n", q[0], q[1], hr, h2); if (s) s->Release(); if (v) v->Release(); }
    }
    { static const struct { const char *n; GUID g; } I[] = { {"Surface", __uuidof(IDCompositionSurface)}, {"VirtualSurface", __uuidof(IDCompositionVirtualSurface)}, {"DXGIObject", IID_IDXGIObject}, {"DXGISurface", IID_IDXGISurface}, {"Unknown", IID_IUnknown} };
      s = surface(8, 8, NULL); dc->CreateVirtualSurface(8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &v); printf("  a surface is"); for (auto &i : I) if (SUCCEEDED(s->QueryInterface(i.g, (void **)&u))) { printf(" %s", i.n); u->Release(); } printf("\n  a virtual one is"); for (auto &i : I) if (SUCCEEDED(v->QueryInterface(i.g, (void **)&u))) { printf(" %s", i.n); u->Release(); } printf("\n"); s->Release(); v->Release(); }

    printf("begun:\n");
    { static const struct { const char *n; GUID g; } I[] = { {"ID3D11Texture2D", IID_ID3D11Texture2D}, {"ID3D11Resource", IID_ID3D11Resource}, {"IDXGISurface", IID_IDXGISurface}, {"IDXGISurface1", IID_IDXGISurface1}, {"IDXGIResource", IID_IDXGIResource}, {"IUnknown", IID_IUnknown}, {"ID2D1DeviceContext", IID_ID2D1DeviceContext}, {"ID2D1RenderTarget", IID_ID2D1RenderTarget}, {"ID3D11Buffer", IID_ID3D11Buffer} };
      for (auto &i : I) { s = surface(16, 16, NULL); u = NULL; hr = s->BeginDraw(NULL, i.g, (void **)&u, &at); if (u) u->Release(); h2 = s->EndDraw(); printf("  as %-20s %08lx ended %08lx\n", i.n, hr, h2); s->Release(); } }
    s = surface(40, 24, NULL); hr = begin(s, NULL, &t, &at); if (t) { D3D11_TEXTURE2D_DESC d; t->GetDesc(&d); printf("  %08lx: format %u, mips %u, array %u, samples %u, usage %u, bind %#x, cpu %#x, for GDI: %s\n", hr, d.Format, d.MipLevels, d.ArraySize, d.SampleDesc.Count, d.Usage, d.BindFlags, d.CPUAccessFlags, d.MiscFlags & D3D11_RESOURCE_MISC_GDI_COMPATIBLE ? "yes" : "no"); printf("  the place is in it: %s\n", at.x >= 0 && at.y >= 0 && at.x + 40 <= (int)d.Width && at.y + 24 <= (int)d.Height ? "yes" : "no"); ID3D11Device *o; t->GetDevice(&o); printf("  of the device of the program: %s\n", o == dev ? "yes" : "no"); }
    hr = begin(s, NULL, &t2, &at); printf("  again %08lx\n", hr); z = surface(8, 8, NULL); hr = begin(z, NULL, &t2, &at); printf("  another one meanwhile %08lx\n", hr); if (t2) t2->Release(); h2 = z->EndDraw(); printf("  ended %08lx\n", h2);
    hr = s->SuspendDraw(); h2 = s->SuspendDraw(); printf("  suspended %08lx %08lx\n", hr, h2); hr = begin(z, NULL, &t2, &at); printf("  another one now %08lx\n", hr); if (t2) t2->Release(); hr = s->ResumeDraw(); printf("  resumed meanwhile %08lx\n", hr); h2 = z->EndDraw(); hr = s->ResumeDraw(); h3 = s->ResumeDraw(); printf("  ended %08lx, resumed %08lx %08lx\n", h2, hr, h3);
    hr = dc->Commit(); printf("  committed while it is drawn %08lx\n", hr); if (t) t->Release(); hr = s->EndDraw(); h2 = s->EndDraw(); printf("  ended %08lx %08lx\n", hr, h2); hr = s->SuspendDraw(); h2 = s->ResumeDraw(); printf("  not begun: suspend %08lx resume %08lx\n", hr, h2);
    hr = s->BeginDraw(NULL, IID_ID3D11Texture2D, NULL, &at); h2 = s->BeginDraw(NULL, IID_ID3D11Texture2D, (void **)&t, NULL); printf("  without a place for the object %08lx, for the offset %08lx\n", hr, h2); s->EndDraw(); s->Release();
    { static const RECT Q[] = { {0, 0, 32, 32}, {0, 0, 16, 32}, {8, 8, 8, 8}, {16, 16, 8, 8}, {-8, 0, 32, 32}, {0, 0, 33, 32}, {32, 0, 40, 32} };
      for (auto &q : Q) { s = surface(32, 32, NULL); hr = begin(s, &q, &t, &at); if (t) t->Release(); if (SUCCEEDED(hr)) s->EndDraw(); s->Release(); s = surface(32, 32, NONE); h2 = begin(s, &q, &t, &at); if (t) t->Release(); if (SUCCEEDED(h2)) s->EndDraw(); s->Release(); dc->CreateVirtualSurface(32, 32, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &v); h3 = begin(v, &q, &t, &at); if (t) t->Release(); if (SUCCEEDED(h3)) v->EndDraw(); v->Release();
        printf("  %ld,%ld - %ld,%ld: first %08lx later %08lx virtual %08lx\n", q.left, q.top, q.right, q.bottom, hr, h2, h3); } }

    { IDCompositionSurface *w = surface(8, 8, W); r = fresh(); a = visual(w); r->AddVisual(a, FALSE, NULL); dc->Commit(); wait(1500); }
    r = fresh(); s = surface(32, 32, NULL); a = visual(NULL, 8, 8); hr = a->SetContent(s); printf("content %08lx\n", hr); r->AddVisual(a, FALSE, NULL); dc->Commit(); show("never drawn"); hr = draw(s, NULL, 32, 32, R); show("red, not committed"); dc->Commit(); show("red");
    x = rc(8, 8, 24, 24); hr = draw(s, &x, 16, 16, G); printf("a part %08lx\n", hr); show("green in the middle, not committed"); dc->Commit(); show("green in the middle");
    x = rc(0, 0, 8, 8); draw(s, &x, 8, 8, B); x = rc(24, 24, 32, 32); draw(s, &x, 8, 8, W); dc->Commit(); show("two parts drawn between commits"); x = rc(0, 0, 16, 16); draw(s, &x, 16, 16, C); x = rc(8, 8, 24, 24); draw(s, &x, 16, 16, Y); dc->Commit(); show("cyan, and yellow over it");
    hr = begin(s, NULL, &t, &at); fill(t, at.x, at.y, 32, 32, W); hr = dc->Commit(); printf("committed while it is drawn %08lx\n", hr); show("white, not ended"); t->Release(); s->EndDraw(); show("ended, not committed"); hr = dc->Commit(); printf("committed %08lx\n", hr); show("white");
    x = rc(0, 0, 16, 16); begin(s, &x, &t, &at); fill(t, at.x, at.y, 16, 16, R); t->Release(); x = rc(16, 16, 32, 32); hr = begin(s, &x, &t, &at); fill(t, at.x, at.y, 16, 16, B); t->Release(); hr = s->EndDraw(); h2 = s->EndDraw(); printf("two parts begun, ended once %08lx %08lx\n", hr, h2); dc->Commit(); show("two parts begun, ended once");
    b = visual(s, 32, 32); r->AddVisual(b, TRUE, NULL); draw(s, NULL, 32, 32, R); dc->Commit(); show("in two visuals"); r->RemoveVisual(b); dc->Commit(); a->SetContent(NULL); draw(s, NULL, 32, 32, G); dc->Commit(); show("no content"); a->SetContent(s); dc->Commit(); show("back, drawn while it was not seen");
    a->SetContent(surface(32, 32, HALF)); dc->Commit(); show("half red"); a->SetContent(surface(32, 32, HALF, DXGI_ALPHA_MODE_IGNORE)); dc->Commit(); show("the same without alpha"); a->SetContent(surface(32, 32, HALF, DXGI_ALPHA_MODE_UNSPECIFIED)); dc->Commit(); show("the same with alpha not told");
    s->Release(); a->SetContent(surface(32, 32, Y)); dc->Commit(); a->SetTransform(M(.5f, 0, 0, 1.5f, 0, 0)); dc->Commit(); show("scaled"); a->SetTransform(M(1, 0, 0, 1, 0, 0));

    printf("scrolled:\n"); s = surface(32, 32, R); x = rc(0, 0, 16, 16); draw(s, &x, 16, 16, G); a->SetContent(s); dc->Commit(); show("green in red"); hr = s->Scroll(NULL, NULL, 8, 8); printf("  %08lx\n", hr); show("by 8, 8, not committed"); dc->Commit(); show("by 8, 8");
    x = rc(0, 0, 16, 16); { RECT cl = rc(16, 0, 32, 24); hr = s->Scroll(&x, &cl, 16, 0); printf("  %08lx\n", hr); dc->Commit(); show("a part by 16, 0 into a clip"); } hr = s->Scroll(NULL, NULL, 0, 0); h2 = s->Scroll(NULL, NULL, 100, 0); printf("  by nothing %08lx, away %08lx\n", hr, h2); dc->Commit(); show("away"); x = rc(0, 0, 40, 40); hr = s->Scroll(&x, NULL, 1, 1); h2 = s->Scroll(NULL, &x, 1, 1); printf("  more than there is %08lx, clipped to more %08lx\n", hr, h2);
    /* what moves where: a picture of four squares, each time anew */
    { static const struct { const char *n; int has, s[4], hasc, c[4], dx, dy; } Q[] = { {"left part by 8, 0", 1, {0,0,16,32}, 0, {0}, 8, 0}, {"left part by 16, 0", 1, {0,0,16,32}, 0, {0}, 16, 0}, {"left part by -8, 0", 1, {0,0,16,32}, 0, {0}, -8, 0}, {"right part by -8, 0", 1, {16,0,32,32}, 0, {0}, -8, 0}, {"three quarters by 8, 8", 1, {0,0,24,24}, 0, {0}, 8, 8},
          {"the same, clipped to the right half", 1, {0,0,24,24}, 1, {16,0,32,32}, 8, 8}, {"the same, clipped to the left half", 1, {0,0,24,24}, 1, {0,0,16,32}, 8, 8}, {"all by 8, 0, clipped to the right half", 0, {0}, 1, {16,0,32,32}, 8, 0}, {"all by -8, -8", 0, {0}, 0, {0}, -8, -8} };
      for (auto &q : Q) { RECT m = rc(q.s[0], q.s[1], q.s[2], q.s[3]), n = rc(q.c[0], q.c[1], q.c[2], q.c[3]); draw(s, NULL, 32, 32, R); x = rc(16, 0, 32, 16); draw(s, &x, 16, 16, G); x = rc(0, 16, 16, 32); draw(s, &x, 16, 16, B); x = rc(16, 16, 32, 32); draw(s, &x, 16, 16, Y); hr = s->Scroll(q.has ? &m : NULL, q.hasc ? &n : NULL, q.dx, q.dy); printf("  %08lx\n", hr); dc->Commit(); show(q.n); } }
    z = surface(32, 32, NULL); hr = z->Scroll(NULL, NULL, 8, 8); printf("  never drawn %08lx\n", hr); begin(z, NULL, &t, &at); hr = z->Scroll(NULL, NULL, 8, 8); printf("  while it is drawn %08lx\n", hr); t->Release(); z->EndDraw(); z->Release(); s->Release();

    printf("virtual:\n"); dc->CreateVirtualSurface(4096, 4096, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &v); r = fresh(); a = visual(v); r->AddVisual(a, FALSE, NULL); dc->Commit(); show("nothing drawn"); x = rc(8, 8, 32, 24); hr = draw(v, &x, 24, 16, R); printf("  %08lx\n", hr); dc->Commit(); show("a part drawn");
    x = rc(504, 504, 536, 536); hr = draw(v, &x, 32, 32, B); printf("  far away %08lx\n", hr); a->SetOffsetX(-496.f); a->SetOffsetY(-496.f); dc->Commit(); show("seen there"); a->SetOffsetX(0.f); a->SetOffsetY(0.f);
    { RECT k[2] = { rc(16, 8, 24, 24), rc(504, 504, 536, 536) }; hr = v->Trim(k, 1); printf("  trimmed %08lx\n", hr); dc->Commit(); wait(100); x = rc(16, 0, 24, 32); r->SetClip(F(16, 8, 24, 24)); dc->Commit(); show("what was kept"); r->SetClip(F(0, 0, 64, 64)); }
    hr = v->Resize(24, 4096); printf("  narrower %08lx\n", hr); x = rc(0, 0, 24, 40); draw(v, &x, 24, 40, G); dc->Commit(); show("24 wide"); hr = v->Resize(4096, 4096); printf("  wider %08lx\n", hr); dc->Commit(); show("wide again"); hr = v->Resize(0, 0); printf("  to nothing %08lx\n", hr); dc->Commit(); show("nothing left"); hr = v->Trim(NULL, 0); printf("  trimmed to nothing %08lx\n", hr); v->Resize(64, 64); x = rc(0, 0, 32, 32); draw(v, &x, 32, 32, C); dc->Commit(); show("and again"); hr = v->Trim(NULL, 0); dc->Commit(); show("trimmed to nothing");
    begin(v, &x, &t, &at); hr = v->Resize(32, 32); h2 = v->Trim(NULL, 0); printf("  while it is drawn: size %08lx trim %08lx\n", hr, h2); if (t) t->Release(); v->EndDraw();
    { x = rc(0, 0, 3000, 3000); v->Resize(4096, 4096); hr = begin(v, &x, &t, &at); printf("  3000 x 3000 at once %08lx\n", hr); if (t) { t->Release(); v->EndDraw(); } } v->Release();

    printf("factories:\n");
    { IDCompositionSurfaceFactory *f = NULL; ID3D11Device *d2; ID3D11DeviceContext *c2; IDCompositionDesktopDevice *own; hr = dc->CreateSurfaceFactory(NULL, &f); printf("  of nothing %08lx\n", hr); D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &d2, NULL, &c2); hr = dc->CreateSurfaceFactory(d2, &f); printf("  of another device %08lx\n", hr);
      if (f) { hr = f->CreateSurface(32, 32, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s); printf("  a surface %08lx\n", hr); hr = begin(s, NULL, &t, &at); ID3D11Device *o = NULL; if (t) t->GetDevice(&o); printf("  begun %08lx, of that device: %s\n", hr, o == d2 ? "yes" : "no"); if (t) { ID3D11DeviceContext *k = ctx; ctx = c2; fill(t, at.x, at.y, 32, 32, B); ctx = k; t->Release(); } z = surface(8, 8, NULL); hr = begin(z, NULL, &t2, &at); printf("  one of the first device meanwhile %08lx\n", hr); if (t2) { t2->Release(); z->EndDraw(); } s->EndDraw(); r = fresh(); a = visual(s, 16, 16); r->AddVisual(a, FALSE, NULL); dc->Commit(); show("drawn by the other device"); hr = f->CreateVirtualSurface(8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &v); printf("  a virtual one %08lx\n", hr); }
      { IDCompositionSurfaceFactory *g = NULL; IDCompositionSurface *y = NULL; hr = dc->CreateSurfaceFactory(dev, &g); g->CreateSurface(8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &y); s = surface(8, 8, NULL); begin(s, NULL, &t, &at); hr = begin(y, NULL, &t2, &at); printf("  one of a factory of the same device meanwhile %08lx\n", hr); if (t2) { t2->Release(); y->EndDraw(); } t->Release(); s->EndDraw(); s->Release();
        IDCompositionDesktopDevice *two; DCompositionCreateDevice3(dx, __uuidof(IDCompositionDesktopDevice), (void **)&two); s = surface(32, 32, NULL); two->CreateSurface(8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &z); POINT at2; begin(s, NULL, &t, &at); hr = begin(z, NULL, &t2, &at2); printf("  one of another composition device meanwhile %08lx\n", hr); if (t2) { t2->Release(); z->EndDraw(); } fill(t, at.x, at.y, 32, 32, G); t->Release(); s->EndDraw(); r = fresh(); a = visual(s); r->AddVisual(a, FALSE, NULL); two->Commit(); show("committed by another composition device"); dc->Commit(); show("by its own"); draw(s, NULL, 32, 32, Y); two->Commit(); show("drawn again, committed by the other one"); dc->Commit(); show("by its own again"); }
      hr = DCompositionCreateDevice3(NULL, __uuidof(IDCompositionDesktopDevice), (void **)&own); s = NULL; hr = own->CreateSurface(8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s); printf("  a device without a graphics device makes %08lx\n", hr); hr = own->CreateSurfaceFactory(dev, &f); printf("  and a factory %08lx\n", hr); if (f) { hr = f->CreateSurface(8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s); printf("  that makes %08lx\n", hr); } }

    printf("Direct2D:\n");
    { ID2D1Factory1 *fac; ID2D1Device *dd; ID2D1DeviceContext *cc = NULL; ID2D1SolidColorBrush *br; IDCompositionDesktopDevice *d2; IDCompositionSurfaceFactory *f = NULL; D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory1), NULL, (void **)&fac); fac->CreateDevice(dx, &dd); hr = dc->CreateSurfaceFactory(dd, &f); printf("  a factory %08lx\n", hr);
      hr = f->CreateSurface(32, 32, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s); hr = begin(s, NULL, &t, &at); printf("  %08lx begun as a texture\n", hr); if (t) { t->Release(); s->EndDraw(); } hr = s->BeginDraw(NULL, IID_IDXGISurface, (void **)&u, &at); printf("  %08lx begun as a surface\n", hr); if (!hr) { u->Release(); s->EndDraw(); }
      hr = s->BeginDraw(NULL, IID_ID2D1DeviceContext, (void **)&cc, &at); printf("  %08lx begun\n", hr); if (cc) { ID2D1Image *im = NULL; ID2D1Bitmap1 *bm = NULL; D2D1_MATRIX_3X2_F m; float dx1, dy1; cc->GetTarget(&im); cc->GetTransform(&m); cc->GetDpi(&dx1, &dy1); printf("  a target: %s, turned or moved: %s, dpi %g %g\n", im ? "yes" : "no", m._11 != 1 || m._12 || m._21 || m._22 != 1 || m._31 || m._32 ? "yes" : "no", dx1, dy1); if (im && !im->QueryInterface(__uuidof(ID2D1Bitmap1), (void **)&bm)) { D2D1_SIZE_U z2 = bm->GetPixelSize(); D2D1_PIXEL_FORMAT pf = bm->GetPixelFormat(); printf("  the place is in it: %s, format %u, alpha %u, options %#x\n", at.x >= 0 && at.y >= 0 && at.x + 32 <= (int)z2.width && at.y + 32 <= (int)z2.height ? "yes" : "no", pf.format, pf.alphaMode, bm->GetOptions()); }
        cc->SetTransform(M(1, 0, 0, 1, (float)at.x, (float)at.y)); cc->CreateSolidColorBrush(K(1, 0, 0), &br); cc->FillRectangle(F(0, 0, 32, 32), br); br->SetColor(K(0, 1, 0)); cc->FillRectangle(F(8, 8, 16, 16), br); h3 = cc->EndDraw(); hr = s->EndDraw(); printf("  its EndDraw %08lx, the surface's %08lx\n", h3, hr); r = fresh(); a = visual(s, 8, 8); r->AddVisual(a, FALSE, NULL); dc->Commit(); show("drawn with Direct2D");
        x = rc(16, 16, 32, 32); ID2D1DeviceContext *cd = NULL; hr = s->BeginDraw(&x, IID_ID2D1DeviceContext, (void **)&cd, &at); if (cd) { cd->GetTransform(&m); printf("  a part %08lx, the same context: %s, the transform is left: %s\n", hr, cc == cd ? "yes" : "no", m._31 || m._32 ? "yes" : "no"); cd->SetTransform(M(1, 0, 0, 1, 0, 0)); br->SetColor(K(0, 0, 1)); cd->FillRectangle(F((float)at.x, (float)at.y, at.x + 16.f, at.y + 16.f), br); s->SuspendDraw(); s->ResumeDraw(); cd->FillRectangle(F((float)at.x, (float)at.y, at.x + 8.f, at.y + 8.f), br); s->EndDraw(); cd->Release(); dc->Commit(); show("a part with Direct2D"); } } 
      hr = DCompositionCreateDevice3(dd, __uuidof(IDCompositionDesktopDevice), (void **)&d2); printf("  a device of a Direct2D device %08lx\n", hr); if (!hr) { hr = d2->CreateSurface(8, 8, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s); cc = NULL; h2 = hr ? 0 : s->BeginDraw(NULL, IID_ID2D1DeviceContext, (void **)&cc, &at); printf("  its surface %08lx begun %08lx\n", hr, h2); } }
    { ID2D1Factory1 *fac; ID2D1Device *dd; ID2D1DeviceContext *cd = NULL; IDCompositionSurfaceFactory *f; D2D1_COLOR_F blue = K(0, 0, 1), red = K(1, 0, 0); D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory1), NULL, (void **)&fac); fac->CreateDevice(dx, &dd); dc->CreateSurfaceFactory(dd, &f); f->CreateSurface(32, 32, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s); f->CreateSurface(16, 16, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &z);
      s->BeginDraw(NULL, IID_ID2D1DeviceContext, (void **)&cd, &at); cd->Clear(&red); cd->Release(); s->EndDraw(); z->BeginDraw(NULL, IID_ID2D1DeviceContext, (void **)&cd, &at); cd->Clear(&red); cd->Release(); z->EndDraw(); r = fresh(); r->AddVisual(visual(s, 8, 8), FALSE, NULL); r->AddVisual(visual(z, 48, 48), FALSE, NULL); dc->Commit(); show("two cleared in red with Direct2D");
      x = rc(8, 8, 16, 16); s->BeginDraw(&x, IID_ID2D1DeviceContext, (void **)&cd, &at); cd->Clear(&blue); cd->Release(); s->EndDraw(); dc->Commit(); show("a part cleared in blue"); }
    dc->CreateVirtualSurface(64, 64, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, &v); r = fresh(); a = visual(v); r->AddVisual(a, FALSE, NULL); x = rc(8, 8, 32, 24); draw(v, &x, 24, 16, R); x = rc(24, 16, 48, 40); draw(v, &x, 24, 24, G); dc->Commit(); show("a virtual one without alpha, partly drawn"); x = rc(8, 8, 32, 24); hr = v->Scroll(&x, NULL, 32, 24); printf("  scrolled %08lx\n", hr); dc->Commit(); show("scrolled"); v->Release();
    s = surface(32, 32, G); r = fresh(); a = visual(s); s->Release(); r->AddVisual(a, FALSE, NULL); dc->Commit(); show("released by the program"); DestroyWindow(win); return 0;
}
