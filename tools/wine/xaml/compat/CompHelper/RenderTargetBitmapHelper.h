// SPDX-License-Identifier: MIT
// RenderTargetBitmapHelper.h: to take a picture of a part of the window (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <wrl/client.h>
#include <windows.ui.xaml.h>
#include <nisse_compositor.h>
#include <dxgi1_2.h>

class RenderTargetBitmapHelper {
public:
    template <typename... Any> HRESULT CaptureAsync(Any...) noexcept { return E_NOTIMPL; }
    template <typename Surface> HRESULT HasValidPixels(Surface *, BOOL *valid) noexcept { *valid = TRUE; return S_OK; }
    template <typename Surface, typename Out> HRESULT CopySurface(Surface *, Out &&) noexcept { return E_NOTIMPL; }
};
