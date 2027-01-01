// SPDX-License-Identifier: MIT
// MFSharingEngine.h: to show a picture on another screen; the class is never there, so the core hears that it cannot (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
#include <mfobjects.h>
#include <mfmediaengine.h>
enum { MF_SHARING_ENGINE_EVENT_DISCONNECT = 2000, MF_SHARING_ENGINE_EVENT_LOCALRENDERINGSTARTED, MF_SHARING_ENGINE_EVENT_LOCALRENDERINGENDED, MF_SHARING_ENGINE_EVENT_STOPPED };
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a64") IMFSharingEngineClassFactory : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateInstance(DWORD flags, IMFAttributes *attributes, IUnknown **engine) = 0;
};
__CRT_UUID_DECL(IMFSharingEngineClassFactory, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x64)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a65") IMFImageSharingEngine : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetSource(IUnknown *stream) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDevice(void *device) = 0;
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;
};
__CRT_UUID_DECL(IMFImageSharingEngine, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x65)
static const GUID CLSID_MFImageSharingEngineClassFactory = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x66 } };
static const GUID MF_SHARING_ENGINE_CALLBACK = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x67 } };
static const GUID MF_SHARING_ENGINE_SHAREDRENDERER = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x68 } };
static const GUID MF_SHUTDOWN_RENDERER_ON_ENGINE_SHUTDOWN = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x69 } };
static const GUID MF_PREFERRED_SOURCE_URI = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x6a } };
