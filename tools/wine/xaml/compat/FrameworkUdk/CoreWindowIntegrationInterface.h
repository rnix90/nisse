// SPDX-License-Identifier: MIT
// CoreWindowIntegrationInterface.h: who wants to hear that the window of an app from the store moved (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <FrameworkUdk/nisse_udk.h>
namespace ABI { namespace Microsoft { namespace Internal { namespace FrameworkUdk {
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a12") ICoreWindowPositionChangedListener : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE OnCoreWindowPositionChanged() = 0;
};
// nobody moves such a window by itself here
inline HRESULT WindowPositionChanged_RegisterListener(ICoreWindowPositionChangedListener *) noexcept { return S_OK; }
inline HRESULT WindowPositionChanged_UnregisterListener(ICoreWindowPositionChangedListener *) noexcept { return S_OK; }
}}}}
__CRT_UUID_DECL(ABI::Microsoft::Internal::FrameworkUdk::ICoreWindowPositionChangedListener, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x12)
