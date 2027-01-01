// SPDX-License-Identifier: MIT
// nisse_compositor.h: what the toolkit asks of nisse's engine: one object that is both the compositor of Windows.UI.Composition and the device of DirectComposition (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <windows.ui.xaml.h>

// who is told that something was changed and waits to be shown
struct INotifyCompositionDirty { virtual HRESULT NotifyCompositionDirty() = 0; };
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a40") INisseCompositor : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE WrapSurface(IDCompositionSurface *inner, ABI::Windows::UI::Composition::ICompositionSurface **surface) = 0;    // inner may be none and come later
    virtual HRESULT STDMETHODCALLTYPE SetWrappedSurface(ABI::Windows::UI::Composition::ICompositionSurface *surface, IDCompositionSurface *inner) = 0;
    virtual HRESULT STDMETHODCALLTYPE EnableImplicitAnimations(ABI::Windows::UI::Composition::ICompositionObject *object, BOOL on) = 0;
    virtual HRESULT STDMETHODCALLTYPE FreezeVisualSurface(ABI::Windows::UI::Composition::ICompositionVisualSurface *surface) = 0;
};
__CRT_UUID_DECL(INisseCompositor, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x40)

namespace nisse {
// of any object its compositor made
template <typename T> HRESULT CompositorOf(T *object, INisseCompositor **found) noexcept
{
    *found = nullptr; Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::ICompositionObject> one; Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::ICompositor> by;
    HRESULT hr = object->QueryInterface(__uuidof(ABI::Windows::UI::Composition::ICompositionObject), reinterpret_cast<void **>(one.GetAddressOf()));
    if (SUCCEEDED(hr)) hr = one->get_Compositor(&by);
    return FAILED(hr) ? hr : by->QueryInterface(__uuidof(INisseCompositor), reinterpret_cast<void **>(found));
}
}
