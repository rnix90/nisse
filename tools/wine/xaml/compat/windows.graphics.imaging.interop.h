// SPDX-License-Identifier: MIT
// windows.graphics.imaging.interop.h: to make a SoftwareBitmap of a picture of WIC (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
#include <wincodec.h>
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a74") ISoftwareBitmapNativeFactory : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateFromWICBitmap(IWICBitmap *data, BOOL read_only, REFIID iid, void **out) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateFromMF2DBuffer2(IUnknown *data, REFGUID subtype, UINT32 width, UINT32 height, const void *aperture, REFIID iid, void **out) = 0;
};
__CRT_UUID_DECL(ISoftwareBitmapNativeFactory, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x74)
static const GUID CLSID_SoftwareBitmapNativeFactory = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x75 } };
