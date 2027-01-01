// SPDX-License-Identifier: MIT
// HoverPointerSourceHelper.h: where the mouse is over a picture, for expressions (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <wrl/client.h>
#include <windows.ui.xaml.h>
#include <nisse_compositor.h>

class HoverPointerSourceHelper {
public:
    template <typename Object> HRESULT CreateHoverPointerSource(ABI::Windows::UI::Composition::IVisual *, Object **source) noexcept { *source = nullptr; return E_NOTIMPL; }
};
