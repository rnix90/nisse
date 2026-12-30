/* lastframe.cpp: a child window whose program draws a few pictures and then no more shows the last one (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static lastframe.cpp -o lastframe.exe -ld3d11 -ldxgi -lgdi32 -luuid
 * The drivers deliver a picture after Present has returned, and Wine copies it out of a hidden window. The pictures are large so that they are late. */
#define _WIN32_WINNT 0x0a00
#include <stdio.h>
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>

static void wait(int ms) { DWORD end = GetTickCount() + ms; MSG m; while ((int)(end - GetTickCount()) > 0) { while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(5); } }

int main(void)
{
    ID3D11Device *dev; ID3D11DeviceContext *ctx; IDXGIDevice *dx; IDXGIAdapter *ad; IDXGIFactory2 *fac; WNDCLASSA wc = {}; enum { W = 900, H = 700 };
    setvbuf(stdout, NULL, _IONBF, 0);
    if (FARPROC f = GetProcAddress(GetModuleHandleA("user32"), "SetProcessDpiAwarenessContext")) ((BOOL (WINAPI *)(HANDLE))f)((HANDLE)-4);
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, &ctx))) { printf("no device\n"); return 1; }
    dev->QueryInterface(IID_IDXGIDevice, (void **)&dx); dx->GetAdapter(&ad); ad->GetParent(IID_IDXGIFactory2, (void **)&fac);
    wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse lastframe"; RegisterClassA(&wc);
    HWND top = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, "", WS_POPUP | WS_CLIPCHILDREN, 20, 20, W, H, NULL, NULL, wc.hInstance, NULL); ShowWindow(top, SW_SHOWNOACTIVATE); wait(100);
    for (int frames = 1; frames <= 4; frames++)
    {
        int right = 0; enum { TIMES = 6 };
        for (int time = 0; time < TIMES; time++)
        {
            HWND child = CreateWindowExA(0, wc.lpszClassName, "", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, W, H, top, NULL, NULL, NULL); IDXGISwapChain1 *chain;
            DXGI_SWAP_CHAIN_DESC1 d = {}; d.Width = W; d.Height = H; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            fac->CreateSwapChainForHwnd(dev, child, &d, NULL, NULL, &chain);
            for (int i = frames; i; i--)
            {
                static const float colors[][4] = {{0,0,0,1}, {0,1,0,1}, {1,0,0,1}, {0,0,1,1}, {1,1,0,1}}; ID3D11Texture2D *t; ID3D11RenderTargetView *v;
                chain->GetBuffer(0, IID_ID3D11Texture2D, (void **)&t); dev->CreateRenderTargetView(t, NULL, &v); ctx->ClearRenderTargetView(v, colors[i]); v->Release(); t->Release(); chain->Present(1, 0);
            }
            wait(400); HDC s = GetDC(NULL); COLORREF a = GetPixel(s, 40, 40), z = GetPixel(s, 20 + W - 20, 20 + H - 20); ReleaseDC(NULL, s); if (a == RGB(0, 255, 0) && z == a) right++; else fprintf(stderr, "%d of %d: %06lx %06lx\n", time, frames, a, z);
            chain->Release(); ctx->ClearState(); ctx->Flush(); DestroyWindow(child); wait(50);
        }
        printf("%d picture%s: the last one is seen %s\n", frames, frames == 1 ? "" : "s", right == TIMES ? "always" : right ? "sometimes" : "never");
    }
    return 0;
}
