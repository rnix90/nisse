// SPDX-License-Identifier: MIT
// xamltexthost.h: what the edit control asks a text box beyond ITextHost2 (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
#include <unknwn.h>
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a71") IXamlTextHost : public IUnknown {
    virtual HRESULT TxGetViewportRect(RECT *rect) = 0;
    virtual HRESULT TxGetContentPadding(RECT *padding) = 0;
    virtual bool TxGetShouldUseVisualPixels() = 0;
};
__CRT_UUID_DECL(IXamlTextHost, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x71)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a72") IGripperHost : public IUnknown {
    virtual HRESULT ShowGrippers(POINT *begin, float begin_height, POINT *end, float end_height) = 0;
    virtual HRESULT GetVisibleRect(RECT *rect) = 0;
    virtual HRESULT EnsureRectVisible(const RECT &rect) = 0;
    virtual HRESULT GetGripperMetrics(int *diameter, int *below) = 0;
};
__CRT_UUID_DECL(IGripperHost, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x72)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a73") IGripperHost2 : public IGripperHost {
    virtual HRESULT EnsureRectVisibleWithPadding(const RECT &rect) = 0;
};
__CRT_UUID_DECL(IGripperHost2, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x73)
