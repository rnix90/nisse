// SPDX-License-Identifier: MIT
// CompositionSurfaceHelper.h: to put another picture into a surface (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <wrl/client.h>
#include <windows.ui.xaml.h>
#include <nisse_compositor.h>

// the rim around a picture that a surface wants filled as well; nisse's wants none
struct COMPOSITION_HELPER_GUTTERS { LONG leftWidth, topWidth, rightWidth, bottomWidth; };

class CompositionSurfaceHelper {
public:
    HRESULT Initialize(IDCompositionSurface *surface) noexcept { surface_ = surface; return S_OK; }
    bool HasSurface() const noexcept { return surface_ != nullptr; }
    HRESULT BeginDrawWithGutters(const RECT *part, REFIID id, void **out, POINT *offset, COMPOSITION_HELPER_GUTTERS *gutters) noexcept { *gutters = {}; return surface_ ? surface_->BeginDraw(part, id, out, offset) : E_UNEXPECTED; }
    template <typename T> HRESULT CopySurface(T **out) noexcept { *out = nullptr; return E_NOTIMPL; }    // to read a picture back: step 4
    HRESULT ResetWinRTSurface(ABI::Windows::UI::Composition::ICompositionSurface *surface, IDCompositionSurface *inner) noexcept { Microsoft::WRL::ComPtr<INisseCompositor> by; HRESULT hr = nisse::CompositorOf(surface, &by); return FAILED(hr) ? hr : by->SetWrappedSurface(surface, inner); }
private:
    Microsoft::WRL::ComPtr<IDCompositionSurface> surface_;
};
