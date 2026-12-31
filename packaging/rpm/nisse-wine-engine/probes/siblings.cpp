/* siblings.cpp: which of two windows in one window is seen when both show pictures of a graphics card (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static siblings.cpp -o siblings.exe -ldcomp -ld3d11 -ldxgi -lgdi32 -luuid
 * Power BI Desktop has five pages in five panels of one size, each with WS_EX_TRANSPARENT, and the page in front is the one to be seen, whichever painted last. */
#define _WIN32_WINNT 0x0a00
#define NTDDI_VERSION 0x0a00000c
#include <stdio.h>
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>

static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static IDXGIFactory2 *fac; static IDCompositionDesktopDevice *dc; static HWND top;
enum how { TARGET, FLIP, GDI }; static const char *names[] = {"a composition target", "a flip swap chain", "GDI"};
static const float RED[4] = {1,0,0,1}, GREEN[4] = {0,1,0,1};

static bool erase;
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ERASEBKGND && erase) { RECT r; GetClientRect(h, &r); FillRect((HDC)w, &r, (HBRUSH)GetStockObject(WHITE_BRUSH)); return 1; }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) { PAINTSTRUCT p; HDC d = BeginPaint(h, &p); if (COLORREF c = (COLORREF)GetWindowLongPtrA(h, GWLP_USERDATA)) { RECT r; HBRUSH b = CreateSolidBrush(c); GetClientRect(h, &r); FillRect(d, &r, b); DeleteObject(b); } EndPaint(h, &p); return 0; }
    return DefWindowProcA(h, m, w, l);
}
static void wait(int ms) { DWORD end = GetTickCount() + ms; MSG m; while ((int)(end - GetTickCount()) > 0) { while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(5); } }

struct Page
{
    HWND panel, inner; how kind; const float *color; IDXGISwapChain1 *chain = NULL; IDCompositionTarget *target = NULL; IDCompositionVisual2 *visual = NULL; DXGI_ALPHA_MODE mode;
    Page(how k, const float *c, int x, DWORD ex, DWORD style, DWORD inner_ex = 0, DXGI_ALPHA_MODE alpha = DXGI_ALPHA_MODE_UNSPECIFIED) : kind(k), color(c), mode(alpha)
    {
        panel = CreateWindowExA(ex, "nisse siblings", "", WS_CHILD | WS_VISIBLE | style, x, 0, 48, 64, top, NULL, NULL, NULL); SetWindowPos(panel, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        inner = CreateWindowExA(inner_ex, "nisse siblings", "", WS_CHILD | WS_VISIBLE | style, 0, 0, 48, 64, panel, NULL, NULL, NULL); if (inner_ex & WS_EX_LAYERED) SetLayeredWindowAttributes(inner, 0, 255, LWA_ALPHA);
        make(48);
    }
    void make(int width)
    {
        DXGI_SWAP_CHAIN_DESC1 d = {}; d.Width = width; d.Height = 64; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = mode;
        if (kind == TARGET) { fac->CreateSwapChainForComposition(dev, &d, NULL, &chain); dc->CreateTargetForHwnd(inner, TRUE, &target); dc->CreateVisual(&visual); visual->SetContent(chain); target->SetRoot(visual); }
        else if (kind != GDI) fac->CreateSwapChainForHwnd(dev, inner, &d, NULL, NULL, &chain);
        paint(); if (kind == TARGET) dc->Commit();
    }
    void forget()
    {
        if (target) { target->SetRoot(NULL); dc->Commit(); target->Release(); visual->Release(); target = NULL; visual = NULL; } if (chain) chain->Release(); chain = NULL; ctx->ClearState(); ctx->Flush(); wait(50);
    }
    /* everything to draw with is made anew, as a browser does when its page gets another size */
    void anew(int width) { forget(); MoveWindow(panel, 64 - width, 0, width, 64, TRUE); MoveWindow(inner, 0, 0, width, 64, TRUE); make(width); }
    void paint()
    {
        if (kind == GDI) { SetWindowLongPtrA(inner, GWLP_USERDATA, RGB((int)(color[0] * 255), (int)(color[1] * 255), 0)); InvalidateRect(inner, NULL, FALSE); UpdateWindow(inner); return; }
        ID3D11Texture2D *t; ID3D11RenderTargetView *v; chain->GetBuffer(0, IID_ID3D11Texture2D, (void **)&t); dev->CreateRenderTargetView(t, NULL, &v); ctx->ClearRenderTargetView(v, color); v->Release(); t->Release(); chain->Present(0, 0);
    }
    ~Page() { forget(); DestroyWindow(panel); wait(50); }
};
static void show(const char *what)
{
    HDC s = GetDC(NULL), m = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, 64, 64); RECT r; SelectObject(m, b); wait(250); GetWindowRect(top, &r); BitBlt(m, 0, 0, 64, 64, s, r.left, r.top, SRCCOPY); printf("    %-34s", what);
    for (int x = 0; x < 64; x += 16) { COLORREF c = GetPixel(m, x + 8, 32); putchar(GetRValue(c) > 240 && GetGValue(c) < 15 ? 'r' : GetGValue(c) > 240 && GetRValue(c) < 15 ? 'g' : GetBValue(c) > 240 && GetGValue(c) < 15 ? 'b' : GetBValue(c) > 240 && GetGValue(c) > 240 && GetRValue(c) > 240 ? 'w' : '?'); } printf("\n");
    DeleteDC(m); DeleteObject(b); ReleaseDC(NULL, s);
}

/* only a program that says it knows Windows 8 may have layered windows inside of others: a copy with that manifest at its side */
static int again(void)
{
    static const char manifest[] = "<assembly xmlns='urn:schemas-microsoft-com:asm.v1' manifestVersion='1.0'><compatibility xmlns='urn:schemas-microsoft-com:compatibility.v1'><application>"
        "<supportedOS Id='{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}'/></application></compatibility></assembly>";
    char self[MAX_PATH], copy[MAX_PATH + 40], file[MAX_PATH + 60], line[MAX_PATH + 60]; STARTUPINFOA si = {sizeof(si)}; PROCESS_INFORMATION pi; DWORD code = 1, n;
    GetModuleFileNameA(NULL, self, MAX_PATH); sprintf(copy, "%s.%lx.exe", self, GetCurrentProcessId()); sprintf(file, "%s.manifest", copy); sprintf(line, "\"%s\" again", copy);
    HANDLE f = CreateFileA(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); WriteFile(f, manifest, sizeof(manifest) - 1, &n, NULL); CloseHandle(f); CopyFileA(self, copy, FALSE);
    if (CreateProcessA(copy, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) { WaitForSingleObject(pi.hProcess, INFINITE); GetExitCodeProcess(pi.hProcess, &code); } else printf("not started: %lu\n", GetLastError());
    DeleteFileA(copy); DeleteFileA(file); return code;
}

int main(int argc, char **argv)
{
    if (argc < 2) return again();
    IDXGIDevice *dx; IDXGIAdapter *ad; WNDCLASSA wc = {};
    setvbuf(stdout, NULL, _IONBF, 0);
    if (FARPROC f = GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext")) ((BOOL (WINAPI *)(HANDLE))f)((HANDLE)-4);
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, &ctx))) { printf("no device\n"); return 1; }
    dev->QueryInterface(IID_IDXGIDevice, (void **)&dx); dx->GetAdapter(&ad); ad->GetParent(IID_IDXGIFactory2, (void **)&fac); if (FAILED(DCompositionCreateDevice3(dx, __uuidof(IDCompositionDesktopDevice), (void **)&dc))) { printf("no desktop device\n"); return 1; }
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse siblings"; RegisterClassA(&wc);
    top = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, "", WS_POPUP | WS_CLIPCHILDREN, 40, 40, 64, 64, NULL, NULL, wc.hInstance, NULL); SetWindowLongPtrA(top, GWLP_USERDATA, RGB(0, 0, 255)); ShowWindow(top, SW_SHOWNOACTIVATE); UpdateWindow(top); wait(100);
    { Page first(TARGET, RED, 0, 0, WS_CLIPSIBLINGS | WS_CLIPCHILDREN); wait(1500); }

    for (int clip = 1; clip >= 0; clip--) for (int see = 0; see < 2; see++) for (int k = TARGET; k <= GDI; k++)
    {
        DWORD style = clip ? WS_CLIPSIBLINGS | WS_CLIPCHILDREN : 0, ex = see ? WS_EX_TRANSPARENT : 0;
        printf("%s%s, %s\n", names[k], see ? ", the panels WS_EX_TRANSPARENT" : "", clip ? "clipped" : "not clipped");
        Page behind((how)k, RED, 0, ex, style); Page front((how)k, GREEN, 16, ex, style); show("green made in front");
        behind.paint(); show("red painted again"); front.paint(); show("green painted again");
        SetWindowPos(behind.panel, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); show("red moved to the front"); front.paint(); show("green painted, now behind");
        ShowWindow(behind.panel, SW_HIDE); show("red hidden"); behind.paint(); show("red painted, hidden"); ShowWindow(behind.panel, SW_SHOWNA); show("red shown again");
    }
    /* the drawing window of a browser, whose picture is opaque or not */
    for (int see = 0; see < 2; see++) for (int alpha = 0; alpha < 3; alpha++)
    {
        static const char *with[] = {"opaque pictures", "pictures with alpha, all of it 1", "a front with alpha 0"}; static const float nothing[4] = {0,0,0,0}; const DWORD browser = WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP | WS_EX_TRANSPARENT | WS_EX_NOPARENTNOTIFY;
        DWORD style = WS_CLIPSIBLINGS | WS_CLIPCHILDREN, ex = see ? WS_EX_TRANSPARENT : 0; DXGI_ALPHA_MODE mode = alpha ? DXGI_ALPHA_MODE_PREMULTIPLIED : DXGI_ALPHA_MODE_IGNORE;
        printf("windows of a browser, %s%s\n", with[alpha], see ? ", the panels WS_EX_TRANSPARENT" : "");
        Page behind(TARGET, RED, 0, ex, style, browser, mode); Page front(TARGET, alpha == 2 ? nothing : GREEN, 16, ex, style, browser, mode); show("green made in front");
        behind.paint(); show("red painted again"); front.paint(); show("green painted again");
        SetWindowPos(behind.panel, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); show("red moved to the front"); front.paint(); show("green painted, now behind");
        ShowWindow(behind.panel, SW_HIDE); show("red hidden"); ShowWindow(behind.panel, SW_SHOWNA); show("red shown again");
    }
    /* the background of a window that shows pictures is erased, in white */
    for (int k = 0; k < 3; k++) for (int see = 0; see < 2; see++)
    {
        static const char *with[] = {"a browser's windows", "a composition target", "a flip swap chain"}; const DWORD browser = k ? 0 : WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP | WS_EX_TRANSPARENT | WS_EX_NOPARENTNOTIFY; DWORD style = WS_CLIPSIBLINGS | WS_CLIPCHILDREN, ex = see ? WS_EX_TRANSPARENT : 0;
        printf("%s, erased%s\n", with[k], see ? ", the panels WS_EX_TRANSPARENT" : "");
        Page behind(k == 2 ? FLIP : TARGET, RED, 0, ex, style, browser); Page front(k == 2 ? FLIP : TARGET, GREEN, 16, ex, style, browser); show("green made in front"); erase = true;
        RedrawWindow(behind.inner, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW); show("red erased"); behind.paint(); show("red painted again"); RedrawWindow(front.inner, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW); show("green erased"); front.paint(); show("green painted again"); erase = false;
    }
    /* neighbors of two kinds, and one in front that paints nothing at all */
    for (int see = 0; see < 2; see++) for (int k = TARGET; k <= FLIP; k++) for (int order = 0; order < 3; order++)
    {
        static const char *with[] = {"behind GDI", "in front of GDI", "behind a window that paints nothing"}; DWORD style = WS_CLIPSIBLINGS | WS_CLIPCHILDREN, ex = see ? WS_EX_TRANSPARENT : 0; static const float nothing[4] = {0,0,0,1};
        printf("%s %s%s\n", names[k], with[order], see ? ", the panels WS_EX_TRANSPARENT" : "");
        Page behind(order == 1 ? GDI : (how)k, RED, 0, ex, style); Page front(order == 1 ? (how)k : GDI, order == 2 ? nothing : GREEN, 16, ex, style); show("green made in front");
        behind.paint(); show("red painted again"); front.paint(); show("green painted again");
        SetWindowPos(behind.panel, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); show("red moved to the front"); ShowWindow(behind.panel, SW_HIDE); show("red hidden"); ShowWindow(behind.panel, SW_SHOWNA); show("red shown again");
        MoveWindow(behind.panel, 0, 0, 24, 64, TRUE); show("red made narrower"); MoveWindow(behind.panel, 0, 0, 48, 64, TRUE); show("red made wide again"); behind.paint(); show("red painted again");
    }
    /* the page in front gets another size, and the one behind goes on painting */
    for (int see = 0; see < 2; see++) for (int k = 0; k < 3; k++)
    {
        static const char *with[] = {"windows of a browser", "a composition target", "a flip swap chain"}; const DWORD browser = k ? 0 : WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP | WS_EX_TRANSPARENT | WS_EX_NOPARENTNOTIFY; DWORD style = WS_CLIPSIBLINGS | WS_CLIPCHILDREN, ex = see ? WS_EX_TRANSPARENT : 0;
        printf("%s, made anew%s\n", with[k], see ? ", the panels WS_EX_TRANSPARENT" : "");
        Page behind(k == 2 ? FLIP : TARGET, RED, 0, ex, style, browser); Page front(k == 2 ? FLIP : TARGET, GREEN, 16, ex, style, browser); show("green made in front");
        front.anew(32); show("green made anew, narrower"); behind.paint(); show("red painted again"); front.anew(48); show("green made anew, wide"); behind.paint(); show("red painted again"); front.paint(); behind.paint(); show("both painted again");
    }
    return 0;
}
