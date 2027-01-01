// SPDX-License-Identifier: MIT
// printpreview.h: the look at a print before it is made (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
#include <inspectable.h>
#include <dxgi.h>
#define JOB_PAGE_APPLICATION_DEFINED ((UINT32)-1)
enum PageCountType { FinalPageCount = 0, IntermediatePageCount = 1 };
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a77") IPrintPreviewPageCollection : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Paginate(UINT32 page, IInspectable *settings) = 0;
    virtual HRESULT STDMETHODCALLTYPE MakePage(UINT32 page, FLOAT width, FLOAT height) = 0;
};
__CRT_UUID_DECL(IPrintPreviewPageCollection, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x77)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a78") IPrintPreviewDxgiPackageTarget : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetJobPageCount(PageCountType type, UINT32 count) = 0;
    virtual HRESULT STDMETHODCALLTYPE DrawPage(UINT32 page, IDXGISurface *surface, FLOAT dpi_x, FLOAT dpi_y) = 0;
    virtual HRESULT STDMETHODCALLTYPE InvalidatePreview() = 0;
};
__CRT_UUID_DECL(IPrintPreviewDxgiPackageTarget, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x78)
static const GUID ID_PREVIEWPACKAGETARGET_DXGI = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x79 } };
