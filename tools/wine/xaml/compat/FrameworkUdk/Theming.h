// SPDX-License-Identifier: MIT
// Theming.h: to let the picture behind a window through (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <dwmapi.h>
inline HRESULT Theming_TryEnableHostBackdropBrush(HWND window) noexcept { BOOL on = TRUE; DwmSetWindowAttribute(window, 17 /* DWMWA_USE_HOSTBACKDROPBRUSH */, &on, sizeof(on)); return S_OK; }
