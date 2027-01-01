// SPDX-License-Identifier: MIT
// CompositionVisualSurfaceHelper.h: how the picture of a picture is made (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <wrl/client.h>
#include <windows.ui.xaml.h>
#include <nisse_compositor.h>

struct CompositionVisualSurfaceHelper {
    template <typename Size> static HRESULT SetSurfaceRealizationSize(ABI::Windows::UI::Composition::ICompositionVisualSurface *, const Size &) noexcept { return S_OK; }    // it is made as large as its source
    static HRESULT SetSurfaceStretch(ABI::Windows::UI::Composition::ICompositionVisualSurface *, ABI::Windows::UI::Composition::CompositionStretch) noexcept { return S_OK; }
    static HRESULT SetSurfaceFreeze(ABI::Windows::UI::Composition::ICompositionVisualSurface *surface) noexcept { Microsoft::WRL::ComPtr<INisseCompositor> by; HRESULT hr = nisse::CompositorOf(surface, &by); return FAILED(hr) ? hr : by->FreezeVisualSurface(surface); }
};
