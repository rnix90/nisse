/* dctree.cpp: what DirectComposition draws of a tree of visuals (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static dctree.cpp -o dctree.exe -ldcomp -ld3d11 -ldxgi -lgdi32 -luuid
 * A window of 64 x 64 without a frame, painted in magenta (m) by GDI, is composed and read back; each letter stands for a block of 8 x 8: r g b w k(black) y(yellow) c(cyan) for full colors, a digit
 * for a mixture (how much red, in quarters), ? where a block is of more than one color. What is on the edge of a block is not compared: all numbers are chosen to lie on the edges. */
#define _WIN32_WINNT 0x0a00
#define NTDDI_VERSION 0x0a00000c
#include <stdio.h>
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>

static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static IDXGIFactory2 *fac; static HWND win;
static IDCompositionDesktopDevice *dc; static IDCompositionTarget *target;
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

struct Chain { IDXGISwapChain1 *c; };
static void paint(IDXGISwapChain1 *c, const float *color, const float *corner = NULL)
{
    ID3D11Texture2D *t; ID3D11RenderTargetView *v; DXGI_SWAP_CHAIN_DESC1 d; c->GetDesc1(&d); c->GetBuffer(0, IID_ID3D11Texture2D, (void **)&t); dev->CreateRenderTargetView(t, NULL, &v); ctx->ClearRenderTargetView(v, color);
    if (corner) { UINT n = d.Width / 2; DWORD *p = new DWORD[n * n]; BYTE q[4] = {(BYTE)(corner[2]*255),(BYTE)(corner[1]*255),(BYTE)(corner[0]*255),(BYTE)(corner[3]*255)}; for (UINT i = 0; i < n * n; i++) memcpy(p + i, q, 4); D3D11_BOX b = {0,0,0,n,n,1}; ctx->UpdateSubresource(t, 0, &b, p, n * 4, 0); delete[] p; }
    v->Release(); t->Release(); c->Present(0, 0);
}
static IDXGISwapChain1 *chain(UINT size, const float *color, const float *corner = NULL, DXGI_ALPHA_MODE alpha = DXGI_ALPHA_MODE_PREMULTIPLIED)
{
    DXGI_SWAP_CHAIN_DESC1 d = {}; d.Width = d.Height = size; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.Scaling = DXGI_SCALING_STRETCH; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = alpha;
    IDXGISwapChain1 *c = NULL; HRESULT hr = fac->CreateSwapChainForComposition(dev, &d, NULL, &c); if (FAILED(hr)) { printf("no swap chain %08lx\n", hr); exit(1); } if (color) paint(c, color, corner); return c;
}
static IDCompositionVisual2 *visual(IUnknown *content, float x = 0, float y = 0) { IDCompositionVisual2 *v; dc->CreateVisual(&v); if (content) v->SetContent(content); v->SetOffsetX(x); v->SetOffsetY(y); return v; }
static D2D_MATRIX_3X2_F M(float a, float b, float c, float d, float e, float f) { D2D_MATRIX_3X2_F m; float v[6] = {a,b,c,d,e,f}; memcpy(&m, v, sizeof(m)); return m; }
static IDCompositionVisual2 *fresh(void) { IDCompositionVisual2 *r = visual(NULL); target->SetRoot(r); return r; }

static void interfaces(const char *what, IUnknown *u)
{
    static const struct { const char *name; GUID iid; } list[] = { {"Device", __uuidof(IDCompositionDevice)}, {"Device2", __uuidof(IDCompositionDevice2)}, {"DesktopDevice", __uuidof(IDCompositionDesktopDevice)}, {"Device3", __uuidof(IDCompositionDevice3)}, {"DeviceDebug", __uuidof(IDCompositionDeviceDebug)} };
    printf("  %-20s", what); for (auto &l : list) { IUnknown *o = NULL; if (SUCCEEDED(u->QueryInterface(l.iid, (void **)&o))) { printf(" %s", l.name); o->Release(); } } printf("\n");
}

int main(void)
{
    IDXGIDevice *dx; IDXGIAdapter *ad; HRESULT hr; IUnknown *u; WNDCLASSA wc = {}; IDCompositionVisual2 *r, *a, *b, *c; IDCompositionDevice *d1; IDCompositionTarget *t2; IDCompositionRectangleClip *clip; IDCompositionEffectGroup *eg; D2D_RECT_F rect; IDCompositionVisual *v1;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (FARPROC f = GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext")) ((BOOL (WINAPI *)(HANDLE))f)((HANDLE)-4);
    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, &ctx); if (FAILED(hr)) { printf("no device\n"); return 1; }
    dev->QueryInterface(IID_IDXGIDevice, (void **)&dx); dx->GetAdapter(&ad); ad->GetParent(IID_IDXGIFactory2, (void **)&fac);

    printf("devices:\n");
    hr = DCompositionCreateDevice(dx, __uuidof(IUnknown), (void **)&u); printf("  as IUnknown %08lx\n", hr); hr = DCompositionCreateDevice(dx, __uuidof(IDCompositionDevice), (void **)&u); if (!hr) { interfaces("of CreateDevice", u); u->Release(); }
    hr = DCompositionCreateDevice2(dx, __uuidof(IUnknown), (void **)&u); printf("  as IUnknown %08lx\n", hr); hr = DCompositionCreateDevice2(dx, __uuidof(IDCompositionDevice), (void **)&u); if (!hr) { interfaces("of CreateDevice2", u); u->Release(); }
    hr = DCompositionCreateDevice3(dx, __uuidof(IUnknown), (void **)&u); printf("  as IUnknown %08lx\n", hr); hr = DCompositionCreateDevice3(dx, __uuidof(IDCompositionDevice), (void **)&u); if (!hr) { interfaces("of CreateDevice3", u); u->Release(); }
    hr = DCompositionCreateDevice(dx, __uuidof(IDCompositionDesktopDevice), (void **)&u); printf("  1 as a desktop device %08lx\n", hr); hr = DCompositionCreateDevice2(dx, __uuidof(IDCompositionDevice), (void **)&u); printf("  2 as a device %08lx\n", hr); hr = DCompositionCreateDevice2(dx, __uuidof(IDCompositionDevice2), (void **)&u); printf("  2 as a device 2 %08lx\n", hr); hr = DCompositionCreateDevice2(dx, __uuidof(IDCompositionDevice3), (void **)&u); printf("  2 as a device 3 %08lx\n", hr);
    hr = DCompositionCreateDevice2(dx, __uuidof(IDCompositionDesktopDevice), (void **)&u); if (!hr) { interfaces("a desktop device", u); u->Release(); }
    hr = DCompositionCreateDevice3(NULL, __uuidof(IDCompositionDesktopDevice), (void **)&u); printf("  3 without a graphics device %08lx\n", hr); if (!hr) u->Release(); hr = DCompositionCreateDevice(NULL, __uuidof(IDCompositionDevice), (void **)&u); printf("  1 without a graphics device %08lx\n", hr); if (!hr) u->Release();
    hr = DCompositionCreateDevice3(dx, __uuidof(IDCompositionDesktopDevice), (void **)&dc); if (FAILED(hr)) { printf("no desktop device %08lx\n", hr); return 1; }

    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse dctree"; RegisterClassA(&wc);
    win = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, "", WS_POPUP, 40, 40, 64, 64, NULL, NULL, wc.hInstance, NULL); ShowWindow(win, SW_SHOWNOACTIVATE); UpdateWindow(win); wait(300);
    hr = dc->CreateTargetForHwnd(win, TRUE, &target); printf("target %08lx\n", hr); hr = dc->CreateTargetForHwnd(win, TRUE, &t2); printf("a second one %08lx\n", hr); hr = dc->CreateTargetForHwnd(win, FALSE, &t2); printf("one below the children %08lx\n", hr); if (!hr) t2->Release();
    show("nothing composed yet");
    /* the first drawing may take its time, and what comes after it is not to wait for that */
    { IDXGISwapChain1 *first = chain(8, R); r = fresh(); a = visual(first); r->AddVisual(a, FALSE, NULL); dc->Commit(); wait(1500); fresh(); dc->Commit(); show("something, and nothing again"); }

    IDXGISwapChain1 *red = chain(32, R), *green = chain(32, G, W), *blue = chain(32, B), *half = chain(32, HALF), *hole = chain(32, NONE, C), *opaque = chain(32, HALF, NULL, DXGI_ALPHA_MODE_IGNORE);
    r = fresh(); a = visual(red); hr = r->AddVisual(a, FALSE, NULL); printf("added %08lx\n", hr); show("not committed"); dc->Commit(); show("a red square"); a->SetOffsetX(16); a->SetOffsetY(8); show("moved, not committed"); dc->Commit(); show("moved");
    paint(red, Y); show("presented yellow, without a commit"); paint(red, R);
    { D2D_MATRIX_3X2_F m = M(1.5f, 0, 0, .5f, 0, 0); a->SetTransform(m); dc->Commit(); show("moved by 16, 8 and scaled by 1.5, 0.5"); m = M(.5f, 0, 0, .5f, 8, 16); a->SetTransform(m); dc->Commit(); show("scaled by a half and moved by 8, 16 in the matrix"); m = M(0, 1, -1, 0, 32, 0); a->SetContent(green); a->SetTransform(m); dc->Commit(); show("turned by a right angle, white corner"); }

    r = fresh(); a = visual(green, 8, 8); r->AddVisual(a, FALSE, NULL); rect.left = 8; rect.top = 0; rect.right = 24; rect.bottom = 24; a->SetClip(rect); dc->Commit(); show("clipped to 8..24, 0..24, moved by 8, 8"); a->SetTransform(M(2, 0, 0, 2, 0, 0)); dc->Commit(); show("and scaled by 2"); b = visual(blue, 16, 16); a->SetTransform(M(1, 0, 0, 1, 0, 0)); a->AddVisual(b, FALSE, NULL); dc->Commit(); show("a child is clipped too"); 
    dc->CreateRectangleClip(&clip); clip->SetLeft(0.0f); clip->SetTop(0.0f); clip->SetRight(24); clip->SetBottom(16); a->SetClip(clip); dc->Commit(); show("a clip object"); clip->SetRight(8); show("changed, not committed"); dc->Commit(); show("changed"); hr = a->SetClip((IDCompositionClip *)NULL); dc->Commit(); show("no clip");

    r = fresh(); a = visual(red); b = visual(green, 8, 8); c = visual(blue, 16, 16); r->AddVisual(a, TRUE, NULL); r->AddVisual(b, TRUE, NULL); r->AddVisual(c, TRUE, NULL); dc->Commit(); show("red, green, blue added above nothing"); r->RemoveAllVisuals(); r->AddVisual(a, FALSE, NULL); r->AddVisual(b, FALSE, NULL); r->AddVisual(c, FALSE, NULL); dc->Commit(); show("added below nothing");
    r->RemoveVisual(a); r->AddVisual(a, TRUE, b); dc->Commit(); show("red above green"); r->RemoveVisual(a); r->AddVisual(a, FALSE, c); dc->Commit(); show("red below blue"); r->SetContent(chain(64, C)); dc->Commit(); show("the root has a picture of its own");

    r = fresh(); a = visual(green); b = visual(half, 16, 0); r->AddVisual(a, TRUE, NULL); r->AddVisual(b, FALSE, NULL); dc->Commit(); show("half red over green and over the window"); b->SetContent(opaque); dc->Commit(); show("the same without alpha"); b->SetContent(hole); dc->Commit(); show("a hole");
    r = fresh(); dc->CreateEffectGroup(&eg); a = visual(NULL); a->SetEffect(eg); b = visual(red); c = visual(green, 16, 16); r->AddVisual(a, FALSE, NULL); a->AddVisual(b, FALSE, NULL); a->AddVisual(c, FALSE, NULL); eg->SetOpacity(1.0f); dc->Commit(); show("a group"); eg->SetOpacity(0.0f); dc->Commit(); show("not opaque at all"); eg->SetOpacity(0.5f); dc->Commit(); show("half opaque");
    a->SetOpacityMode(DCOMPOSITION_OPACITY_MODE_MULTIPLY); dc->Commit(); show("each by itself");

    r = fresh(); a = visual(NULL, 8, 0); b = visual(NULL, 0, 8); c = visual(red, 8, 8); r->AddVisual(a, FALSE, NULL); a->AddVisual(b, FALSE, NULL); b->AddVisual(c, FALSE, NULL); a->SetTransform(M(.5f, 0, 0, .5f, 0, 0)); b->SetTransform(M(2, 0, 0, 2, 0, 0)); dc->Commit(); show("three on top of each other: moved, halved, doubled"); { IDCompositionVisual2 *p = visual(NULL, 24, 24); r->AddVisual(p, FALSE, NULL); hr = c->SetTransformParent(p); printf("another parent for the place %08lx\n", hr); dc->Commit(); show("placed by it"); }

    { IDCompositionTranslateTransform *tt; IDCompositionScaleTransform *st; IDCompositionTransform *both[2], *group; r = fresh(); a = visual(green); r->AddVisual(a, FALSE, NULL); dc->CreateTranslateTransform(&tt); tt->SetOffsetX(8); tt->SetOffsetY(16); dc->CreateScaleTransform(&st); st->SetScaleX(.5f); st->SetScaleY(.5f); st->SetCenterX(16); st->SetCenterY(16); a->SetTransform(st); dc->Commit(); show("halved around 16, 16"); both[0] = st; both[1] = tt; dc->CreateTransformGroup(both, 2, &group); a->SetTransform(group); dc->Commit(); show("then moved by 8, 16"); both[0] = tt; both[1] = st; dc->CreateTransformGroup(both, 2, &group); a->SetTransform(group); dc->Commit(); show("moved, then halved"); }
    { IDCompositionRotateTransform *rt; dc->CreateRotateTransform(&rt); rt->SetAngle(90); rt->SetCenterX(16); rt->SetCenterY(16); a->SetTransform(rt); dc->Commit(); show("turned by 90 degrees"); }
    { IDCompositionTranslateTransform3D *t3; dc->CreateTranslateTransform3D(&t3); t3->SetOffsetX(16); t3->SetOffsetY(8); t3->SetOffsetZ(0.0f); a->SetTransform(M(1, 0, 0, 1, 0, 0)); eg->SetOpacity(1); eg->SetTransform3D(t3); a->SetEffect(eg); a->SetOffsetX(8); dc->Commit(); show("moved by an effect group"); }

    r = fresh(); a = visual(green, 0, 0); r->AddVisual(a, FALSE, NULL); dc->CreateRectangleClip(&clip); clip->SetLeft(0.0f); clip->SetTop(0.0f); clip->SetRight(32); clip->SetBottom(32); clip->SetTopLeftRadiusX(27.8f); clip->SetTopLeftRadiusY(27.8f); a->SetClip(clip); a->SetTransform(M(2, 0, 0, 2, 0, 0)); dc->Commit(); show("a round corner");
    { IDXGISwapChain1 *tiny = chain(2, R, W); r = fresh(); a = visual(tiny); r->AddVisual(a, FALSE, NULL); a->SetTransform(M(32, 0, 0, 32, 0, 0)); a->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR); dc->Commit(); show("four pixels, enlarged"); }
    { IDXGISwapChain1 *grow = chain(32, R); r = fresh(); a = visual(grow); r->AddVisual(a, FALSE, NULL); dc->Commit(); grow->ResizeBuffers(0, 48, 48, DXGI_FORMAT_UNKNOWN, 0); paint(grow, G); show("a swap chain that grew"); DXGI_MATRIX_3X2_F gm = { .5f, 0, 0, .5f, 8, 8 }; IDXGISwapChain2 *g2; grow->QueryInterface(IID_IDXGISwapChain2, (void **)&g2); g2->SetMatrixTransform(&gm); paint(grow, B); show("with a matrix of its own"); }
    { IDXGISwapChain1 *never = chain(32, NULL); r = fresh(); a = visual(never); r->AddVisual(a, FALSE, NULL); dc->Commit(); show("a swap chain that never presented"); }

    printf("a device of the first kind:\n"); hr = DCompositionCreateDevice(dx, __uuidof(IDCompositionDevice), (void **)&d1); target->Release(); hr = d1->CreateTargetForHwnd(win, TRUE, &target); printf("  target %08lx\n", hr); dc->Commit(); show("the other target is gone"); d1->CreateVisual(&v1); v1->SetContent(blue); v1->SetOffsetX(16); hr = target->SetRoot(v1); printf("  root %08lx\n", hr); d1->Commit(); show("drawn by it");
    hr = v1->QueryInterface(__uuidof(IDCompositionVisual2), (void **)&u); printf("  its visual as a visual 2 %08lx\n", hr); hr = d1->WaitForCommitCompletion(); printf("  waited %08lx\n", hr); { BOOL ok = 7; hr = d1->CheckDeviceState(&ok); printf("  state %08lx %d\n", hr, ok); }
    SetWindowPos(win, NULL, 0, 0, 64, 32, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); wait(100); SetWindowPos(win, NULL, 0, 0, 64, 64, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); show("made smaller and larger"); hr = target->SetRoot(NULL); d1->Commit(); show("no root"); hr = v1->SetContent(dev); printf("something that is no picture %08lx\n", hr);
    DestroyWindow(win); return 0;
}
