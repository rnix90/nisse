/* dcanim.cpp: values of DirectComposition that change with time (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static dcanim.cpp -o dcanim.exe -ldcomp -ld3d11 -ld2d1 -ldxgi -lgdi32 -luuid
 * A red square of 16 x 16 is moved over the window of dctree.cpp, and its place is read from the screen: in steps of 8, each step long enough that a slow computer sees it too. */
#define _WIN32_WINNT 0x0a00
#define NTDDI_VERSION 0x0a00000c
#include <stdio.h>
#include <math.h>
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_4.h>
#include <dcomp.h>
#include <dcompanimation.h>

static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static HWND win; static IDCompositionDesktopDevice *dc; static IDCompositionTarget *target; static IDXGIFactory2 *fac;
static const float R[4]={1,0,0,1}, HALF[4]={.5f,0,0,.5f};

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
    ID3D11Texture2D *t; ID3D11RenderTargetView *v; c->GetBuffer(0, IID_ID3D11Texture2D, (void **)&t); dev->CreateRenderTargetView(t, NULL, &v); ctx->ClearRenderTargetView(v, color); v->Release(); t->Release(); c->Present(0, 0);
}
/* all at once: a pixel read from the screen takes Windows a frame */
/* where the red square is, in blocks of 8: the left upper corner; and how wide it is */
static void where(char *b)
{
    static HDC m; static HBITMAP bits; HDC s = GetDC(NULL); RECT w; if (!m) { m = CreateCompatibleDC(s); bits = CreateCompatibleBitmap(s, 64, 64); SelectObject(m, bits); } GetWindowRect(win, &w); BitBlt(m, 0, 0, 64, 64, s, w.left, w.top, SRCCOPY); int x0 = -1, x1 = -1, y0 = -1; for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) { char l = letter(GetPixel(m, x * 8 + 4, y * 8 + 4)); if (l == 'r') { if (y0 < 0) y0 = y; if (x0 < 0 || x < x0) x0 = x; if (x > x1) x1 = x; } } ReleaseDC(NULL, s);
    if (x0 < 0) sprintf(b, "-"); else if (x1 - x0 == 1) sprintf(b, "%d,%d", x0, y0); else sprintf(b, "%d,%d(%d)", x0, y0, x1 - x0 + 1);
}
static double qpf; static double now(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart / qpf; }
/* looks in the middle of each of the steps of this many seconds */
static void watch(const char *what, double start, double step, int n) { char b[32]; printf("  %-34s", what); for (int i = 0; i < n; i++) { double t = start + (i + .5) * step; while (now() < t) wait(4); where(b); printf(" %s", b); } printf("\n"); }

int main(void)
{
    IDXGIDevice *dx; IDXGIAdapter *ad; HRESULT hr; WNDCLASSA wc = {}; LARGE_INTEGER f; QueryPerformanceFrequency(&f); qpf = (double)f.QuadPart; IDCompositionAnimation *an, *b; double t; const double S = .4;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (FARPROC g = GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext")) ((BOOL (WINAPI *)(HANDLE))g)((HANDLE)-4);
    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, &ctx); if (FAILED(hr)) { printf("no device\n"); return 1; }
    dev->QueryInterface(IID_IDXGIDevice, (void **)&dx); dx->GetAdapter(&ad); ad->GetParent(IID_IDXGIFactory2, (void **)&fac); hr = DCompositionCreateDevice3(dx, __uuidof(IDCompositionDesktopDevice), (void **)&dc); if (FAILED(hr)) { printf("no desktop device %08lx\n", hr); return 1; }
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse dcanim"; RegisterClassA(&wc); win = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, "", WS_POPUP, 40, 40, 64, 64, NULL, NULL, wc.hInstance, NULL); ShowWindow(win, SW_SHOWNOACTIVATE); UpdateWindow(win); wait(300); dc->CreateTargetForHwnd(win, TRUE, &target);
    DXGI_SWAP_CHAIN_DESC1 d = {}; d.Width = d.Height = 16; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED; IDXGISwapChain1 *red; fac->CreateSwapChainForComposition(dev, &d, NULL, &red); paint(red, R);
    IDCompositionVisual2 *r = fresh(), *a = visual(red); r->AddVisual(a, FALSE, NULL); dc->Commit(); wait(1500);

    printf("made of pieces:\n"); hr = dc->CreateAnimation(&an); printf("  made %08lx\n", hr); if (!an) return 1;
    hr = an->End(0, 0); printf("  ended before there is a piece %08lx\n", hr); an->Reset(); hr = an->AddRepeat(0, 1); printf("  repeated before there is one %08lx\n", hr); an->Reset(); hr = an->AddCubic(.5, 0, 0, 0, 0); printf("  the first piece not at 0 %08lx\n", hr); an->Reset(); hr = an->AddCubic(-1, 0, 0, 0, 0); printf("  before 0 %08lx\n", hr); an->Reset();
    hr = an->AddCubic(0, 0, 0, 0, 0); printf("  a cubic %08lx", hr); hr = an->AddCubic(0, 1, 0, 0, 0); printf(" at the same time %08lx", hr); hr = an->AddCubic(1, 1, 0, 0, 0); printf(" later %08lx", hr); hr = an->AddCubic(.5, 1, 0, 0, 0); printf(" earlier %08lx", hr); hr = an->AddSinusoidal(2, 0, 1, 1, 0); printf(" a wave %08lx", hr); hr = an->AddRepeat(3, 0); printf(" repeat nothing %08lx", hr); hr = an->AddRepeat(3, 5); printf(" more than there is %08lx", hr); hr = an->AddRepeat(3, 1); printf(" repeat %08lx", hr); hr = an->End(3, 0); printf(" end at the same time %08lx", hr); hr = an->End(4, 0); printf(" end %08lx", hr); hr = an->AddCubic(5, 0, 0, 0, 0); printf(" more after it %08lx", hr); hr = an->End(6, 0); printf(" end again %08lx", hr); hr = an->Reset(); printf(" reset %08lx\n", hr); an->AddCubic(0, 0, 0, 0, 0); hr = an->AddRepeat(1, 1); printf("  repeated %08lx", hr); hr = an->AddRepeat(1, 1); printf(" at the same time %08lx", hr); hr = an->AddRepeat(2, 1); printf(" once more %08lx", hr); hr = an->End(1, 0); printf(" end before it %08lx\n", hr); an->Reset();
    hr = a->SetOffsetX(an); printf("  an empty one for a value %08lx\n", hr); hr = dc->Commit(); printf("  committed %08lx\n", hr);

    printf("where the square is, each step:\n");
    auto steps = [&](IDCompositionAnimation *x) { x->Reset(); for (int i = 0; i < 4; i++) x->AddCubic(i * S, (float)(16 * i), 0, 0, 0); x->End(4 * S, 8); };
    a->SetOffsetX(0.0f); dc->Commit(); wait(200); steps(an); hr = a->SetOffsetX(an); wait(600); t = now(); dc->Commit(); watch("four places and an end", t, S, 6); t = now(); dc->Commit(); watch("committed again", t, S, 3); hr = a->SetOffsetX(an); t = now(); dc->Commit(); watch("given again", t, S, 6);
    a->SetOffsetX(24.0f); dc->Commit(); wait(150); { char w[32]; where(w); printf("  a number again: %s\n", w); }
    steps(an); a->SetOffsetX(an); t = now(); dc->Commit(); an->Reset(); an->AddCubic(0, 40, 0, 0, 0); watch("changed after the commit", t, S, 3); wait(80); t = now(); dc->Commit(); watch("and committed", t, S, 3);
    an->Reset(); an->AddCubic(0, 0, (float)(16 / S), 0, 0); a->SetOffsetX(an); t = now(); dc->Commit(); watch("a line", t, S, 4); an->Reset(); an->AddCubic(0, 0, 0, (float)(8 / S / S), 0); an->End(2 * S, 0); a->SetOffsetX(an); t = now(); dc->Commit(); watch("a square and an end", t, S, 4);
    an->Reset(); an->AddCubic(0, 0, 0, 0, 0); an->AddCubic(2 * S, 0, (float)(16 / S), 0, 0); a->SetOffsetX(an); t = now(); dc->Commit(); watch("a line from the second step on", t, S, 5); an->Reset(); an->AddCubic(0, 0, 0, 0, 0); an->AddCubic(S, 32, 0, 0, 0); an->AddRepeat(2 * S, 2 * S); a->SetOffsetX(an); t = now(); dc->Commit(); watch("repeated", t, S, 7); an->AddCubic(5 * S, 48, 0, 0, 0); a->SetOffsetX(an); t = now(); dc->Commit(); watch("repeated, then a place", t, S, 7);
    an->Reset(); an->AddSinusoidal(0, 24, 24, (float)(1 / (4 * S)), 0); a->SetOffsetX(an); t = now(); dc->Commit(); wait((int)(S * 500)); watch("a wave, at 0 and the quarters", t + S / 2, S, 5); an->Reset(); an->AddSinusoidal(0, 24, 24, (float)(1 / (4 * S)), 90); a->SetOffsetX(an); t = now(); dc->Commit(); wait((int)(S * 500)); watch("the same, 90 degrees on", t + S / 2, S, 5);
    { LARGE_INTEGER q; steps(an); QueryPerformanceCounter(&q); q.QuadPart -= (LONGLONG)(2 * S * qpf); hr = an->SetAbsoluteBeginTime(q); a->SetOffsetX(an); t = now(); dc->Commit(); printf("  %08lx\n", hr); watch("begun two steps ago", t, S, 4); steps(an); QueryPerformanceCounter(&q); q.QuadPart += (LONGLONG)(2 * S * qpf); an->SetAbsoluteBeginTime(q); a->SetOffsetX(4.0f * 8); dc->Commit(); a->SetOffsetX(an); t = now(); dc->Commit(); watch("begins in two steps", t, S, 5); }
    a->SetOffsetX(0.0f); dc->CreateAnimation(&b); steps(b); { IDCompositionTranslateTransform *tt; IDCompositionScaleTransform *st; IDCompositionRectangleClip *cl; IDCompositionEffectGroup *eg; dc->CreateTranslateTransform(&tt); tt->SetOffsetY(b); a->SetTransform(tt); t = now(); dc->Commit(); watch("a transform, down", t, S, 5);
      dc->CreateScaleTransform(&st); b->Reset(); b->AddCubic(0, 1, 0, 0, 0); b->AddCubic(S, 2, 0, 0, 0); b->AddCubic(2 * S, 3, 0, 0, 0); b->End(3 * S, 4); st->SetScaleX(b); a->SetTransform(st); t = now(); dc->Commit(); watch("wider", t, S, 5); a->SetTransform((IDCompositionTransform *)NULL);
      dc->CreateRectangleClip(&cl); cl->SetLeft(0.0f); cl->SetTop(0.0f); cl->SetBottom(16.0f); b->Reset(); b->AddCubic(0, 0, 0, 0, 0); b->AddCubic(S, 8, 0, 0, 0); b->End(2 * S, 16); cl->SetRight(b); a->SetClip(cl); t = now(); dc->Commit(); watch("a clip", t, S, 4); a->SetClip((IDCompositionClip *)NULL);
      dc->CreateEffectGroup(&eg); b->Reset(); b->AddCubic(0, 1, 0, 0, 0); b->AddCubic(S, 0, 0, 0, 0); b->End(2 * S, 1); eg->SetOpacity(b); a->SetEffect(eg); t = now(); dc->Commit(); watch("an opacity", t, S, 4); a->SetEffect(NULL);
      IDCompositionMatrixTransform *mt; dc->CreateMatrixTransform(&mt); mt->SetMatrix(M(1, 0, 0, 1, 0, 0)); steps(b); hr = mt->SetMatrixElement(2, 0, b); a->SetTransform(mt); t = now(); dc->Commit(); watch("an element of a matrix", t, S, 5); a->SetTransform((IDCompositionTransform *)NULL); }
    steps(an); a->SetOffsetX(an); steps(b); a->SetOffsetY(b); t = now(); dc->Commit(); an->Release(); b->Release(); watch("both ways, released", t, S, 5); a->SetOffsetY(0.0f);
    dc->CreateAnimation(&an); steps(an); { IDCompositionVisual2 *c = visual(red, 0, 32); r->AddVisual(c, FALSE, NULL); a->SetOffsetX(an); dc->Commit(); wait((int)(1500 * S)); c->SetOffsetX(an); t = now(); dc->Commit(); watch("the first of two, one begun later", t - 1.5 * S, S, 1); r->RemoveVisual(a); watch("removed, not committed", t, S, 1); dc->Commit(); watch("the later one alone", t + S, S, 4); }
    DestroyWindow(win); return 0;
}
