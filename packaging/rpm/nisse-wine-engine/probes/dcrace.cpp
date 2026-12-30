/* dcrace.cpp: a program that draws with its device without a pause while its pictures are composed (N-927q). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static dcrace.cpp -o dcrace.exe -ldcomp -ld3d11 -ldxgi -lgdi32 -luuid
 * On Windows the composition is made by another process, so the program's immediate context is its own: nothing crashes, what it draws is right, and what it had set is still set. */
#define _WIN32_WINNT 0x0a00
#define NTDDI_VERSION 0x0a00000c
#include <stdio.h>
#include <initguid.h>
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>

static LONG CALLBACK crashed(EXCEPTION_POINTERS *e)
{
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    printf("crashed\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 3); return 0;
}

int main(void)
{
    ID3D11Device *dev; ID3D11DeviceContext *ctx; IDXGIDevice *dx; IDXGIAdapter *ad; IDXGIFactory2 *fac; IDCompositionDesktopDevice *dc; IDCompositionTarget *target; IDCompositionVisual2 *root, *v[2]; IDXGISwapChain1 *c[2];
    ID3D11Texture2D *tex[8], *back; ID3D11ShaderResourceView *view[8]; WNDCLASSA wc = {}; MSG m; int wrong = 0, lost = 0, rounds = 0; static DWORD data[64 * 64];
    AddVectoredExceptionHandler(1, crashed);
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, &ctx))) { printf("no device\n"); return 1; }
    dev->QueryInterface(IID_IDXGIDevice, (void **)&dx); dx->GetAdapter(&ad); ad->GetParent(IID_IDXGIFactory2, (void **)&fac);
    if (FAILED(DCompositionCreateDevice3(dx, __uuidof(IDCompositionDesktopDevice), (void **)&dc))) { printf("no desktop device\n"); return 1; }
    wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "nisse dcrace"; RegisterClassA(&wc);
    HWND win = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, "", WS_POPUP, 40, 40, 128, 64, NULL, NULL, wc.hInstance, NULL); ShowWindow(win, SW_SHOWNOACTIVATE);
    dc->CreateTargetForHwnd(win, TRUE, &target); dc->CreateVisual(&root); target->SetRoot(root);

    DXGI_SWAP_CHAIN_DESC1 d = {}; d.Width = d.Height = 64; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    for (int i = 0; i < 2; i++) { fac->CreateSwapChainForComposition(dev, &d, NULL, &c[i]); dc->CreateVisual(&v[i]); v[i]->SetContent(c[i]); v[i]->SetOffsetX(i * 48.0f); root->AddVisual(v[i], TRUE, NULL); }
    D3D11_TEXTURE2D_DESC t = {}; t.Width = t.Height = 64; t.MipLevels = t.ArraySize = 1; t.Format = DXGI_FORMAT_B8G8R8A8_UNORM; t.SampleDesc.Count = 1; t.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    for (int i = 0; i < 8; i++) { dev->CreateTexture2D(&t, NULL, &tex[i]); dev->CreateShaderResourceView(tex[i], NULL, &view[i]); }
    t.BindFlags = 0; t.Usage = D3D11_USAGE_STAGING; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ; dev->CreateTexture2D(&t, NULL, &back);
    dc->Commit();

    for (DWORD end = GetTickCount() + 8000; (int)(end - GetTickCount()) > 0; rounds++)
    {
        IDXGISwapChain1 *to = c[rounds & 1]; ID3D11Texture2D *b; ID3D11RenderTargetView *r, *r2 = NULL; DWORD color = 0xff000000 | (rounds * 0x010307); float black[4] = {0, 0, 0, 1};
        to->GetBuffer(0, IID_ID3D11Texture2D, (void **)&b); dev->CreateRenderTargetView(b, NULL, &r); ctx->ClearRenderTargetView(r, black);
        D3D11_VIEWPORT p = {(float)(rounds % 7), 0, 33, 44, 0, 1}, p2 = {}; UINT n = 1; ctx->RSSetViewports(1, &p); ctx->OMSetRenderTargets(1, &r, NULL);
        for (int i = 0; i < 64; i++) { ID3D11ShaderResourceView *none = NULL; ctx->PSSetShaderResources(i % 4, 1, &view[i % 8]); ctx->VSSetShaderResources(i % 4, 1, &view[(i + 3) % 8]); ctx->PSSetShaderResources(i % 4, 1, &none); ctx->VSSetShaderResources(i % 4, 1, &none); }
        for (int i = 0; i < 64 * 64; i++) data[i] = color;
        for (int i = 0; i < 8; i++) ctx->UpdateSubresource(tex[i], 0, NULL, data, 256, 0);
        ctx->CopyResource(b, tex[rounds % 8]); ctx->RSGetViewports(&n, &p2); ctx->OMGetRenderTargets(1, &r2, NULL); if (n != 1 || memcmp(&p, &p2, sizeof(p)) || r2 != r) lost++; if (r2) r2->Release();
        if (rounds % 16 == 0) { D3D11_MAPPED_SUBRESOURCE map; ctx->CopyResource(back, b); if (FAILED(ctx->Map(back, 0, D3D11_MAP_READ, 0, &map))) wrong++; else { if (((DWORD *)map.pData)[70] != color) wrong++; ctx->Unmap(back, 0); } }
        r->Release(); b->Release(); to->Present(0, 0);
        if (rounds % 3 == 0) { v[0]->SetOffsetY((float)(rounds % 5)); dc->Commit(); }
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
    printf("drew for 8 seconds: %s\nwhat was drawn: %s\nwhat was set: %s\n", rounds > 50 ? "often" : "hardly", wrong ? "wrong" : "right", lost ? "lost" : "kept");
    fprintf(stderr, "%d rounds, %d wrong, %d lost\n", rounds, wrong, lost); return 0;
}
