// SPDX-License-Identifier: MIT
// ctffunc.h: the engine's, and who hears of the window of an input method (N-927t); its number is nisse's own, for it is in no free header
#pragma once
#include_next <ctffunc.h>
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a7d") IUIManagerEventSink : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE OnWindowOpening(RECT *bounds) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnWindowOpened(RECT *bounds) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnWindowUpdating(RECT *bounds) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnWindowUpdated(RECT *bounds) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnWindowClosing() = 0;
    virtual HRESULT STDMETHODCALLTYPE OnWindowClosed() = 0;
};
__CRT_UUID_DECL(IUIManagerEventSink, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x7d)
#define IID_IUIManagerEventSink __uuidof(IUIManagerEventSink)
