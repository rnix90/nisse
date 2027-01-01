// SPDX-License-Identifier: MIT
// FrameworkInputView.h: who wants to hear that a touch keyboard covers the window; there is none (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <FrameworkUdk/nisse_udk.h>
namespace ABI { namespace Microsoft { namespace Internal { namespace FrameworkUdk {
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a13") IFrameworkInputViewOcculusionsChangedListener {    // not even an IUnknown: who listens counts its references its own way
    virtual HRESULT STDMETHODCALLTYPE OnFrameworkInputViewOcclusionsChanged(boolean handled, ABI::Windows::Foundation::Collections::IVectorView<ABI::Windows::UI::ViewManagement::Core::CoreInputViewOcclusion *> *occlusions) = 0;
};
}}}}
__CRT_UUID_DECL(ABI::Microsoft::Internal::FrameworkUdk::IFrameworkInputViewOcculusionsChangedListener, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x13)

template <typename View, typename Who> HRESULT FrameworkInputView_RegisterListener(View *, Who *) noexcept { return S_OK; }
template <typename View, typename Who> HRESULT FrameworkInputView_UnregisterListener(View *, Who *) noexcept { return S_OK; }
