// SPDX-License-Identifier: MIT
// corewindow.h: the window below a CoreWindow (the number is public, from Microsoft's reference) (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
#include <unknwn.h>
#ifndef __ICoreWindowInterop_INTERFACE_DEFINED__
#define __ICoreWindowInterop_INTERFACE_DEFINED__
MIDL_INTERFACE("45d64a29-a63e-4cb6-b498-5781d298cb4f") ICoreWindowInterop : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_WindowHandle(HWND *window) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MessageHandled(boolean value) = 0;
};
__CRT_UUID_DECL(ICoreWindowInterop, 0x45d64a29, 0xa63e, 0x4cb6, 0xb4, 0x98, 0x57, 0x81, 0xd2, 0x98, 0xcb, 0x4f)
#endif
