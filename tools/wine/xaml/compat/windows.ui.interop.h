// SPDX-License-Identifier: MIT
// windows.ui.interop.h: the number of a window (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <windows.ui.xaml.h>
inline HRESULT Windowing_GetWindowIdFromWindow(HWND window, ABI::Windows::UI::WindowId *id) noexcept { if (!window) return E_INVALIDARG; id->Value = reinterpret_cast<UINT_PTR>(window); return S_OK; }
inline HRESULT Windowing_GetWindowFromWindowId(ABI::Windows::UI::WindowId id, HWND *window) noexcept { *window = reinterpret_cast<HWND>(static_cast<UINT_PTR>(id.Value)); return *window ? S_OK : E_INVALIDARG; }
