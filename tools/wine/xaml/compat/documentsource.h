// SPDX-License-Identifier: MIT
// documentsource.h: who gives the pages of a print (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
#include <inspectable.h>
#include <documenttarget.h>
#include <printpreview.h>
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a76") IPrintDocumentPageSource : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPreviewPageCollection(IPrintDocumentPackageTarget *target, IPrintPreviewPageCollection **pages) = 0;
    virtual HRESULT STDMETHODCALLTYPE MakeDocument(IInspectable *settings, IPrintDocumentPackageTarget *target) = 0;
};
__CRT_UUID_DECL(IPrintDocumentPageSource, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x76)
