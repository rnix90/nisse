// SPDX-License-Identifier: LGPL-2.1-or-later
// slowshader.c: work that takes longer than five seconds on the software driver ends properly and the device stays. N-927t: iCUE's installer stayed black since its first shader took that long to get ready. Always the software driver, no card is used.
// Build: x86_64-w64-mingw32-gcc -static slowshader.c -o slowshader.exe -ld3d11 -ld3dcompiler_47 -ldxguid -luuid
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
static const char code[] = "RWStructuredBuffer<uint> o : register(u0); cbuffer c : register(b0) { uint n; }; [numthreads(1,1,1)] void main(uint3 id : SV_DispatchThreadID) { uint x = id.x + 1; [loop] for (uint i = 0; i < n; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; } o[0] = x | 1; }";
int main(void)
{
    ID3D11Device *d; ID3D11DeviceContext *c; ID3DBlob *b, *e = NULL; ID3D11ComputeShader *s; ID3D11Buffer *out, *in, *read; ID3D11UnorderedAccessView *v; D3D11_MAPPED_SUBRESOURCE m; HRESULT hr; UINT n = 20000000, data[4] = {0}, round; double took = 0;
    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &d, NULL, &c); printf("device %08lx\n", hr); if (FAILED(hr)) return 1;
    hr = D3DCompile(code, sizeof(code) - 1, NULL, NULL, NULL, "main", "cs_5_0", 0, 0, &b, &e); printf("shader %08lx %s\n", hr, e ? (char *)ID3D10Blob_GetBufferPointer(e) : ""); if (FAILED(hr)) return 1;
    ID3D11Device_CreateComputeShader(d, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &s);
    { D3D11_BUFFER_DESC o = {4, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 4}, i = {16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER}, r = {4, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ};
      ID3D11Device_CreateBuffer(d, &o, NULL, &out); ID3D11Device_CreateBuffer(d, &i, NULL, &in); ID3D11Device_CreateBuffer(d, &r, NULL, &read); ID3D11Device_CreateUnorderedAccessView(d, (ID3D11Resource *)out, NULL, &v); }
    // find the amount of work that takes about eight seconds here
    for (round = 0; round < 12 && took < 7.0; round++) {
        LARGE_INTEGER f, a, z; data[0] = n; ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)in, 0, NULL, data, 0, 0); ID3D11DeviceContext_CSSetShader(c, s, NULL, 0); ID3D11DeviceContext_CSSetConstantBuffers(c, 0, 1, &in); ID3D11DeviceContext_CSSetUnorderedAccessViews(c, 0, 1, &v, NULL);
        QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); ID3D11DeviceContext_Dispatch(c, 1, 1, 1); ID3D11DeviceContext_CopyResource(c, (ID3D11Resource *)read, (ID3D11Resource *)out);
        hr = ID3D11DeviceContext_Map(c, (ID3D11Resource *)read, 0, D3D11_MAP_READ, 0, &m); QueryPerformanceCounter(&z); if (FAILED(hr)) break; if (!*(UINT *)m.pData) hr = E_FAIL; ID3D11DeviceContext_Unmap(c, (ID3D11Resource *)read, 0); if (FAILED(hr)) break;
        took = (double)(z.QuadPart - a.QuadPart) / f.QuadPart; fprintf(stderr, "%u: %.2f s\n", n, took); if (took < 7.0) { double k = took > 0.05 ? 8.0 / took : 20; if (n * k > 4.2e9) break; n *= k > 20 ? 20 : k; }
    }
    printf("work of more than five seconds: %08lx, %s\n", hr, took >= 5.5 ? "done" : "not done"); printf("the device afterwards: %08lx\n", ID3D11Device_GetDeviceRemovedReason(d)); return 0;
}
