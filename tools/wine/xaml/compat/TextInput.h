// SPDX-License-Identifier: MIT
// TextInput.h: wishes to the touch keyboard; there is none (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
enum class TextInput_KeyboardSkins { Default, Bitlocker };
inline HRESULT TextInput_SetKeyboardSkin(TextInput_KeyboardSkins, HWND) noexcept { return S_OK; }
template <typename... Any> HRESULT TextInput_SetTextPrediction(Any...) noexcept { return S_OK; }
// wishes of a text box to the keyboard; only nisse's edit control hears them
enum class TextInput_InputSettings : UINT32 { None = 0, EnableSpellCheck = 1u << 0, DisableSpellCheck = 1u << 1, EnableAutoCorrect = 1u << 2, DisableAutoCorrect = 1u << 3, EnableAutoSuggest = 1u << 4, DisableAutoSuggest = 1u << 5, EnableHaveTrailer = 1u << 6, DisableHaveTrailer = 1u << 7, EnableAutoCapitalization = 1u << 8, DisableAutoCapitalization = 1u << 9, EnableCandidatesOnDemand = 1u << 10, DisableCandidatesOnDemand = 1u << 11, EnableManualInputPane = 1u << 12, DisableManualInputPane = 1u << 13, EnablePrivateInputSetting = 1u << 14, DisablePrivateInputSetting = 1u << 15, PasswordObfuscated = 1u << 16, BottomEdgeCandidateWindowAlignment = 1u << 17 };
