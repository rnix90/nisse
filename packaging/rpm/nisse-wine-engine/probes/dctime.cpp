/* dctime.cpp: the clock of the composition: when the next frame is, and when a commit is seen (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static dctime.cpp -o dctime.exe -ldcomp -ld3d11 -ld2d1 -ldxgi -ldwmapi -lgdi32 -luuid
 * Times are different on every computer, so what is printed is what they are in frames of the display, roughly, and how the clocks go together. */
#define _WIN32_WINNT 0x0a00
#define NTDDI_VERSION 0x0a00000c
#include <stdio.h>
#include <math.h>
#include <initializer_list>
#include <algorithm>
#include <vector>
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_4.h>
#include <dcomp.h>
#include <dwmapi.h>

static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static HWND win; static IDCompositionDesktopDevice *dc; static IDCompositionTarget *target; static IDXGIFactory2 *fac;
static const float R[4]={1,0,0,1}, G[4]={0,1,0,1};
static double qpf; static double now(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart * 1000.0 / qpf; }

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
static double period; /* of the display, in milliseconds */
/* the middle one of the times between calls, in frames */
template <typename F> static double beat(F f, int n = 21) { std::vector<double> d; f(); double last = now(); for (int i = 0; i < n; i++) { f(); double t = now(); d.push_back(t - last); last = t; } std::sort(d.begin(), d.end()); return d[n / 2] / period; }
static const char *frames(double f) { static char b[4][24]; static int i; i = (i + 1) & 3; if (f < 0.25) return "at once"; if (fabs(f - floor(f + .5)) <= .25) { sprintf(b[i], "%d frame%s", (int)floor(f + .5), floor(f + .5) == 1 ? "" : "s"); return b[i]; } return "neither one frame nor two"; }
/* how far two times are apart in the beat of the display, from 0 to a half */
static double off(double a, double b) { double d = fmod(fabs(a - b), period) / period; return d > .5 ? 1 - d : d; }
/* the middle one of several */
template <typename F> static double middle(F f, int n = 21) { std::vector<double> d; for (int i = 0; i < n; i++) d.push_back(f()); std::sort(d.begin(), d.end()); return d[n / 2]; }

int main(void)
{
    IDXGIDevice *dx; IDXGIAdapter *ad; IDXGIOutput *o = NULL; HRESULT hr; WNDCLASSA wc = {}; LARGE_INTEGER f; QueryPerformanceFrequency(&f); qpf = (double)f.QuadPart; HMODULE m = LoadLibraryA("dcomp");
    setvbuf(stdout, NULL, _IONBF, 0);
    if (FARPROC g = GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext")) ((BOOL (WINAPI *)(HANDLE))g)((HANDLE)-4);
    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, &ctx); if (FAILED(hr)) { printf("no device\n"); return 1; }
    dev->QueryInterface(IID_IDXGIDevice, (void **)&dx); dx->GetAdapter(&ad); ad->GetParent(IID_IDXGIFactory2, (void **)&fac); hr = DCompositionCreateDevice3(dx, __uuidof(IDCompositionDesktopDevice), (void **)&dc); if (FAILED(hr)) { printf("no desktop device %08lx\n", hr); return 1; }
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse dctime"; RegisterClassA(&wc); win = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, "", WS_POPUP, 40, 40, 64, 64, NULL, NULL, wc.hInstance, NULL); ShowWindow(win, SW_SHOWNOACTIVATE); UpdateWindow(win); wait(300); dc->CreateTargetForHwnd(win, TRUE, &target);
    DXGI_SWAP_CHAIN_DESC1 d = {}; d.Width = d.Height = 64; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED; IDXGISwapChain1 *red, *green; fac->CreateSwapChainForComposition(dev, &d, NULL, &red); fac->CreateSwapChainForComposition(dev, &d, NULL, &green); paint(red, R); paint(green, G);
    IDCompositionVisual2 *r = fresh(), *a = visual(red); r->AddVisual(a, FALSE, NULL); dc->Commit(); wait(1500);

    DWM_TIMING_INFO ti = {sizeof(ti)}; hr = DwmGetCompositionTimingInfo(NULL, &ti); period = ti.qpcRefreshPeriod * 1000.0 / qpf; HMONITOR mon = MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST); MONITORINFOEXA mi; mi.cbSize = sizeof(mi); GetMonitorInfoA(mon, &mi); DEVMODEA mode = {}; mode.dmSize = sizeof(mode); EnumDisplaySettingsA(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode); if (mode.dmDisplayFrequency <= 1) mode.dmDisplayFrequency = 60; /* the default, whatever that is */
    double rate = ti.rateRefresh.uiDenominator ? (double)ti.rateRefresh.uiNumerator / ti.rateRefresh.uiDenominator : 0; printf("timing of the desktop %08lx: the rate is that of the display: %s, the period is that of the rate: %s\n", hr, fabs(rate - mode.dmDisplayFrequency) < 1.5 ? "yes" : "no", fabs(1000 / period - rate) < 1 ? "yes" : "no");
    { double t = now(); DwmGetCompositionTimingInfo(NULL, &ti); double v = ti.qpcVBlank * 1000.0 / qpf; printf("  the vertical blank is within two frames: %s, of now\n", fabs(t - v) < 2.2 * period ? "yes" : "no"); DWM_TIMING_INFO t2 = {sizeof(t2)}; Sleep(200); DwmGetCompositionTimingInfo(NULL, &t2); double n = 200 / period; printf("  after 200 ms: refreshes counted %s, frames counted %s\n", fabs((double)(t2.cRefresh - ti.cRefresh) - n) <= 3 ? "as many as there were" : t2.cRefresh == ti.cRefresh ? "none" : "another number", t2.cFrame >= ti.cFrame ? "not fewer" : "fewer"); }
    { DCOMPOSITION_FRAME_STATISTICS st = {}; hr = dc->GetFrameStatistics(&st); double q = (double)st.timeFrequency.QuadPart, last = st.lastFrameTime.QuadPart * 1000.0 / q, cur = st.currentTime.QuadPart * 1000.0 / q, next = st.nextEstimatedFrameTime.QuadPart * 1000.0 / q, n = now(); double cr = st.currentCompositionRate.Denominator ? (double)st.currentCompositionRate.Numerator / st.currentCompositionRate.Denominator : 0;
      printf("statistics of the device %08lx: the clock is the performance counter: %s, now is now: %s, the rate is that of the display: %s\n", hr, q == qpf ? "yes" : "no", fabs(n - cur) < 5 ? "yes" : "no", fabs(cr - mode.dmDisplayFrequency) < 1.5 ? "yes" : "no"); printf("  last <= now %s, now < next %s\n", last <= cur ? "yes" : "no", cur < next ? "yes" : "no"); hr = dc->GetFrameStatistics(NULL); printf("  without a place %08lx\n", hr); }
    { double x = middle([] { DCOMPOSITION_FRAME_STATISTICS st; DWM_TIMING_INFO t = {sizeof(t)}; Sleep(3); dc->GetFrameStatistics(&st); DwmGetCompositionTimingInfo(NULL, &t); return off(st.lastFrameTime.QuadPart * 1000.0 / qpf, t.qpcVBlank * 1000.0 / qpf); }); printf("  its last frame and the vertical blank are in one beat: %s\n", x < .15 ? "yes" : "no");
      x = middle([] { DCOMPOSITION_FRAME_STATISTICS st; Sleep(3); dc->GetFrameStatistics(&st); return off(st.lastFrameTime.QuadPart * 1000.0 / qpf, st.nextEstimatedFrameTime.QuadPart * 1000.0 / qpf); }); printf("  its last and its next frame are in one beat: %s\n", x < .15 ? "yes" : "no"); }

    printf("a flush of the desktop takes %s\n", frames(beat([] { DwmFlush(); }))); for (UINT i = 0; !o && !ad->EnumOutputs(i, &o); i++) { DXGI_OUTPUT_DESC od; o->GetDesc(&od); if (od.Monitor != mon) { o->Release(); o = NULL; } } if (!o) { IDXGIAdapter *x; for (UINT k = 0; !o && !fac->EnumAdapters(k, &x); k++) for (UINT i = 0; !o && !x->EnumOutputs(i, &o); i++) { DXGI_OUTPUT_DESC od; o->GetDesc(&od); if (od.Monitor != mon) { o->Release(); o = NULL; } } }
    if (o) { printf("a wait for the vertical blank takes %s", frames(beat([&] { o->WaitForVBlank(); }))); double x = middle([&] { o->WaitForVBlank(); double t = now(); DWM_TIMING_INFO i = {sizeof(i)}; DwmGetCompositionTimingInfo(NULL, &i); return off(t, i.qpcVBlank * 1000.0 / qpf); }); printf(", and ends in the beat of the timing: %s\n", x < .2 ? "yes" : "no"); }

    printf("commits:\n"); printf("  a commit and the wait for it take %s\n", frames(beat([&] { a->SetOffsetX(0.0f); dc->Commit(); dc->WaitForCommitCompletion(); }))); dc->WaitForCommitCompletion(); double t0 = now(); hr = dc->WaitForCommitCompletion(); printf("  waiting again %08lx takes %s\n", hr, frames((now() - t0) / period)); t0 = now(); for (int i = 0; i < 50; i++) dc->Commit(); printf("  fifty commits do not wait: %s\n", now() - t0 < 20 * period ? "yes" : "no"); dc->WaitForCommitCompletion();
    { int seen = 0; for (int i = 0; i < 10; i++) { a->SetContent(i & 1 ? red : green); dc->Commit(); dc->WaitForCommitCompletion(); DwmFlush(); DwmFlush(); DwmFlush(); HDC s = GetDC(NULL); COLORREF c = GetPixel(s, 60, 60); ReleaseDC(NULL, s); if (c == (i & 1 ? RGB(255, 0, 0) : RGB(0, 255, 0))) seen++; } printf("  three frames after the wait it is seen: %s\n", seen >= 9 ? "yes" : seen ? "sometimes" : "no"); }
    { IDCompositionDesktopDevice *n; DCompositionCreateDevice3(dx, __uuidof(IDCompositionDesktopDevice), (void **)&n); t0 = now(); hr = n->WaitForCommitCompletion(); printf("  a device that never committed: %08lx, %s\n", hr, frames((now() - t0) / period)); n->Release(); }

    printf("the clock of the compositor:\n");
    typedef DWORD (WINAPI *clock_t_)(UINT, const HANDLE *, DWORD); typedef HRESULT (WINAPI *boost_t)(BOOL); typedef ULONG64 frame_id; typedef HRESULT (WINAPI *frameid_t)(int, frame_id *); struct frame_stats { LARGE_INTEGER startTime, targetTime, framePeriod; }; typedef HRESULT (WINAPI *stats_t)(frame_id, frame_stats *, UINT, void *, UINT *);
    clock_t_ clock = (clock_t_)GetProcAddress(m, "DCompositionWaitForCompositorClock"); boost_t boost = (boost_t)GetProcAddress(m, "DCompositionBoostCompositorClock"); frameid_t frameid = (frameid_t)GetProcAddress(m, "DCompositionGetFrameId"); stats_t stats = (stats_t)GetProcAddress(m, "DCompositionGetStatistics");
    printf("  there: %d %d %d %d\n", !!clock, !!boost, !!frameid, !!stats);
    if (clock) { HANDLE e[2] = { CreateEventA(NULL, TRUE, FALSE, NULL), CreateEventA(NULL, TRUE, FALSE, NULL) }; DWORD w = clock(0, NULL, INFINITE); printf("  one tick %lx, ticks take %s\n", w, frames(beat([&] { clock(0, NULL, INFINITE); }))); w = clock(2, e, INFINITE); printf("  with two events that are not set %lx\n", w); SetEvent(e[1]); w = clock(2, e, INFINITE); printf("  with the second one set %lx\n", w); SetEvent(e[0]); w = clock(2, e, INFINITE); printf("  with both %lx\n", w); clock(0, NULL, INFINITE); w = clock(0, NULL, 0); printf("  no time to wait %lx\n", w); HANDLE bad = (HANDLE)0x7777; w = clock(1, &bad, INFINITE); printf("  a bad handle %lx\n", w); w = clock(1, NULL, INFINITE); printf("  no handles where one is told %lx\n", w);
      double x = middle([&] { clock(0, NULL, INFINITE); double t = now(); DWM_TIMING_INFO i = {sizeof(i)}; DwmGetCompositionTimingInfo(NULL, &i); return off(t, i.qpcVBlank * 1000.0 / qpf); }); printf("  a tick is in the beat of the timing: %s\n", x < .3 ? "yes" : "no"); }
    if (boost) { hr = boost(TRUE); HRESULT h2 = boost(FALSE), h3 = boost(FALSE); printf("  boost %08lx, ended %08lx, ended again %08lx\n", hr, h2, h3); }
    if (frameid) { for (int k = -1; k < 5; k++) { frame_id i1 = 0, i2 = 0; hr = frameid(k, &i1); Sleep(100); frameid(k, &i2); printf("  frame id %d %08lx: %s\n", k, hr, FAILED(hr) ? "-" : i2 > i1 ? "goes on" : i2 == i1 ? "stays" : "goes back"); } hr = frameid(0, NULL); printf("  no place for it %08lx\n", hr); frame_id c = 0, k = 0; frameid(2, &c); frameid(0, &k); printf("  created >= completed: %s\n", k >= c ? "yes" : "no");
      if (stats) { frame_stats fs = {}; UINT n = 77; hr = stats(c, &fs, 0, NULL, &n); double p = fs.framePeriod.QuadPart * 1000.0 / qpf; printf("  statistics %08lx, targets: %s, the period is that of the display: %s, start < target: %s\n", hr, n == 77 ? "not told" : n ? "some" : "none", fabs(p - period) < .1 * period ? "yes" : "no", fs.startTime.QuadPart < fs.targetTime.QuadPart ? "yes" : "no"); hr = stats(c + 100000, &fs, 0, NULL, &n); printf("  of a frame that is not there yet %08lx\n", hr); hr = stats(1, &fs, 0, NULL, &n); printf("  of one long gone %08lx\n", hr); } }
    DestroyWindow(win); return 0;
}
