// SPDX-License-Identifier: MIT
// windows.graphics.interop.h: the DirectWrite-side of a shape for the compositor (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
#include <d2d1_1.h>
namespace ABI { namespace Windows { namespace Graphics {
// the number is Windows' (public: the sources of Win2D carry it)
MIDL_INTERFACE("0657af73-53fd-47cf-84ff-c8492d2a80a3") IGeometrySource2DInterop : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetGeometry(ID2D1Geometry **value) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetGeometryUsingFactory(ID2D1Factory *factory, ID2D1Geometry **value) = 0;
};
}}}
__CRT_UUID_DECL(ABI::Windows::Graphics::IGeometrySource2DInterop, 0x0657af73, 0x53fd, 0x47cf, 0x84, 0xff, 0xc8, 0x49, 0x2d, 0x2a, 0x80, 0xa3)
