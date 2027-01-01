// SPDX-License-Identifier: MIT
// InputPaneFramework.h: who wants to hear that a touch keyboard came; there is none (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <FrameworkUdk/nisse_udk.h>
#include <shobjidl.h>
namespace ABI { namespace Microsoft { namespace Internal { namespace FrameworkUdk {
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a14") IInputPaneVisibilityChangedListener : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE OnFrameworkInputPaneVisibilityChanged(ABI::Windows::Foundation::Rect rect, boolean visible, boolean keep_in_view, boolean tell_of_lost_focus) = 0;
};
}}}}
__CRT_UUID_DECL(ABI::Microsoft::Internal::FrameworkUdk::IInputPaneVisibilityChangedListener, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x14)

template <typename Pane, typename Who> HRESULT InputPaneFramework_RegisterListener(Pane *, Who *) noexcept { return S_OK; }
template <typename Pane, typename Who> HRESULT InputPaneFramework_UnregisterListener(Pane *, Who *) noexcept { return S_OK; }
template <typename Window> HRESULT InputPaneFramework_Advise(IFrameworkInputPane *pane, Window *window, IFrameworkInputPaneHandler *handler, DWORD *cookie) noexcept { return pane->Advise(window, handler, cookie); }
