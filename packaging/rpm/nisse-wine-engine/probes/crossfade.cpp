/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* What Direct2D's cross fade makes of two colors, by weight, on Windows (Wine draws no effects): which input the weight belongs to, and how transparency counts. */
#include <stdio.h>
#include <initializer_list>
#include <initguid.h>
#include <d3d11.h>
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <d2d1effects_1.h>
static const GUID CrossFade = {0x12f575e8,0x4db1,0x485f,{0x9a,0x84,0x03,0xa0,0x7d,0xd3,0x82,0x9f}};
int main()
{
    ID3D11Device *d3d; IDXGIDevice *dxgi; ID2D1Factory1 *f; ID2D1Device *d; ID2D1DeviceContext *c; ID2D1Effect *a, *b, *x; HRESULT hr;
    D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &d3d, NULL, NULL);
    d3d->QueryInterface(IID_IDXGIDevice, (void **)&dxgi); D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_ID2D1Factory1, NULL, (void **)&f);
    f->CreateDevice(dxgi, &d); d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &c);
    c->CreateEffect(CLSID_D2D1Flood, &a); c->CreateEffect(CLSID_D2D1Flood, &b); hr = c->CreateEffect(CrossFade, &x); printf("effect %08lx inputs %u\n", hr, x->GetInputCount());
    float w = -1; x->GetValue(0, D2D1_PROPERTY_TYPE_UNKNOWN, (BYTE *)&w, 4); printf("weight at first %.2f\n", w);
    D2D1_BITMAP_PROPERTIES1 p = {{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96, D2D1_BITMAP_OPTIONS_TARGET}, q = {{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96, D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW};
    ID2D1Bitmap1 *t, *r; D2D1_SIZE_U s = {4, 4}; c->CreateBitmap(s, NULL, 0, &p, &t); c->CreateBitmap(s, NULL, 0, &q, &r);
    static const float colors[][8] = {{1,0,0,1, 0,0,1,1}, {1,0,0,1, 0,0,0,0}, {0,0,0,0, 0,0,1,1}, {1,0,0,.5f, 0,0,1,1}, {1,0,0,.5f, 0,0,1,.5f}};
    for (auto &k : colors) for (float v : {0.f, .25f, .5f, 1.f})
    {
        a->SetValue(0, D2D1_PROPERTY_TYPE_UNKNOWN, (const BYTE *)k, 16); b->SetValue(0, D2D1_PROPERTY_TYPE_UNKNOWN, (const BYTE *)(k + 4), 16);
        ID2D1Image *i; a->GetOutput(&i); x->SetInput(0, i); i->Release(); b->GetOutput(&i); x->SetInput(1, i); i->Release();
        x->SetValue(0, D2D1_PROPERTY_TYPE_UNKNOWN, (const BYTE *)&v, 4);
        D2D1_COLOR_F none = {0,0,0,0}; c->SetTarget(t); c->BeginDraw(); c->Clear(&none); x->GetOutput(&i); c->DrawImage(i); i->Release(); hr = c->EndDraw(); c->SetTarget(NULL);
        r->CopyFromBitmap(NULL, t, NULL); D2D1_MAPPED_RECT m; r->Map(D2D1_MAP_OPTIONS_READ, &m);
        printf("first %.0f%.0f%.0f/%.2f second %.0f%.0f%.0f/%.2f weight %.2f: %08lx r %02x g %02x b %02x a %02x\n", k[0], k[1], k[2], k[3], k[4], k[5], k[6], k[7], v, hr, m.bits[2], m.bits[1], m.bits[0], m.bits[3]); r->Unmap();
    }
    return 0;
}
