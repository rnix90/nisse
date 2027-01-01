// SPDX-License-Identifier: MIT
// CompositionSurfaceHelper.h: to put another picture into a surface (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <wrl/client.h>
#include <windows.ui.xaml.h>
#include <nisse_compositor.h>

class CompositionSurfaceHelper {
public:
    HRESULT Initialize(IDCompositionSurface *) noexcept { return S_OK; }
    HRESULT ResetWinRTSurface(ABI::Windows::UI::Composition::ICompositionSurface *surface, IDCompositionSurface *inner) noexcept { Microsoft::WRL::ComPtr<INisseCompositor> by; HRESULT hr = nisse::CompositorOf(surface, &by); return FAILED(hr) ? hr : by->SetWrappedSurface(surface, inner); }
};
