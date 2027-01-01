// SPDX-License-Identifier: MIT
// BackButtonIntegration.h: who wants to hear the back button of a device (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <FrameworkUdk/nisse_udk.h>
#include <vector>
namespace ABI { namespace Microsoft { namespace Internal { namespace FrameworkUdk {
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a11") IBackButtonPressedListener : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE OnBackButtonPressed(BOOLEAN *handled) = 0;
};
}}}}
__CRT_UUID_DECL(ABI::Microsoft::Internal::FrameworkUdk::IBackButtonPressedListener, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x11)

namespace nisse { inline std::vector<ABI::Microsoft::Internal::FrameworkUdk::IBackButtonPressedListener *> &BackListeners() { static thread_local std::vector<ABI::Microsoft::Internal::FrameworkUdk::IBackButtonPressedListener *> all; return all; } }
inline HRESULT BackButtonIntegration_UnregisterListener(ABI::Microsoft::Internal::FrameworkUdk::IBackButtonPressedListener *who) noexcept { auto &all = nisse::BackListeners(); for (size_t i = all.size(); i--;) if (all[i] == who) all.erase(all.begin() + i); return S_OK; }
inline HRESULT BackButtonIntegration_RegisterListener(ABI::Microsoft::Internal::FrameworkUdk::IBackButtonPressedListener *who) noexcept { BackButtonIntegration_UnregisterListener(who); nisse::BackListeners().push_back(who); return S_OK; }
// the last one that opened is asked first
inline HRESULT BackButtonIntegration_InjectBackButtonPress(BOOL *handled) noexcept
{
    *handled = FALSE; auto all = nisse::BackListeners(); BOOLEAN done = FALSE; HRESULT hr = S_OK;
    for (size_t i = all.size(); i-- && SUCCEEDED(hr) && !done;) hr = all[i]->OnBackButtonPressed(&done);
    *handled = done; return hr;
}
