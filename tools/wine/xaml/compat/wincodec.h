// SPDX-License-Identifier: MIT
// wincodec.h: to read a picture smaller than it is, which mingw-w64's lacks (N-927t). From Microsoft's public reference.
#pragma once
#include_next <wincodec.h>
#define WICBitmapInterpolationModeHighQualityCubic ((WICBitmapInterpolationMode)4)
#ifdef __cplusplus
MIDL_INTERFACE("3b16811b-6a43-4ec9-b713-3d5a0c13b940") IWICBitmapSourceTransform : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *part, UINT width, UINT height, WICPixelFormatGUID *format, WICBitmapTransformOptions turn, UINT stride, UINT size, BYTE *bits) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetClosestSize(UINT *width, UINT *height) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetClosestPixelFormat(WICPixelFormatGUID *format) = 0;
    virtual HRESULT STDMETHODCALLTYPE DoesSupportTransform(WICBitmapTransformOptions turn, BOOL *yes) = 0;
};
__CRT_UUID_DECL(IWICBitmapSourceTransform, 0x3b16811b, 0x6a43, 0x4ec9, 0xb7, 0x13, 0x3d, 0x5a, 0x0c, 0x13, 0xb9, 0x40)
#endif
