// SPDX-License-Identifier: MIT
// castinginterop.h: what a picture tells the one who shows it on another screen; nobody asks here (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
#include <unknwn.h>
#include <propsys.h>
enum CASTING_CONNECTION_STATE { CASTING_CONNECTION_STATE_DISCONNECTED, CASTING_CONNECTION_STATE_CONNECTED, CASTING_CONNECTION_STATE_RENDERING, CASTING_CONNECTION_STATE_DISCONNECTING, CASTING_CONNECTION_STATE_CONNECTING };
enum CASTING_CONNECTION_ERROR_STATUS { CASTING_CONNECTION_ERROR_STATUS_SUCCEEDED };
#define CastingSourceInfo_Property_PreferredSourceUriScheme L"PreferredSourceUriScheme"
#define CastingSourceInfo_Property_CastingTypes L"CastingTypes"
#define CastingSourceInfo_Property_ProtectedMedia L"ProtectedMedia"
#ifndef __INamedPropertyStore_INTERFACE_DEFINED__
#define __INamedPropertyStore_INTERFACE_DEFINED__
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a60") INamedPropertyStore : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetNamedValue(LPCWSTR name, PROPVARIANT *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetNamedValue(LPCWSTR name, REFPROPVARIANT value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetNameCount(DWORD *count) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetNameAt(DWORD at, BSTR *name) = 0;
};
__CRT_UUID_DECL(INamedPropertyStore, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x60)
#endif
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a61") ICastingEventHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE OnStateChanged(CASTING_CONNECTION_STATE state) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnError(CASTING_CONNECTION_ERROR_STATUS status, LPCWSTR text) = 0;
};
__CRT_UUID_DECL(ICastingEventHandler, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x61)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a62") ICastingController : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Initialize(IUnknown *engine, IUnknown *source) = 0;
    virtual HRESULT STDMETHODCALLTYPE Connect() = 0;
    virtual HRESULT STDMETHODCALLTYPE Disconnect() = 0;
    virtual HRESULT STDMETHODCALLTYPE Advise(ICastingEventHandler *handler, DWORD *cookie) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnAdvise(DWORD cookie) = 0;
};
__CRT_UUID_DECL(ICastingController, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x62)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a63") ICastingSourceInfo : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetController(ICastingController **controller) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProperties(INamedPropertyStore **properties) = 0;
};
__CRT_UUID_DECL(ICastingSourceInfo, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x63)
