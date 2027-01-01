// SPDX-License-Identifier: MIT
// TextInput.h: wishes to the touch keyboard; there is none (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
enum class TextInput_KeyboardSkins { Default, Bitlocker };
inline HRESULT TextInput_SetKeyboardSkin(TextInput_KeyboardSkins, HWND) noexcept { return S_OK; }
template <typename... Any> HRESULT TextInput_SetTextPrediction(Any...) noexcept { return S_OK; }
