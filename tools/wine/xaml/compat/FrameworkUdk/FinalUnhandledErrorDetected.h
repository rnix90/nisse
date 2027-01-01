// SPDX-License-Identifier: MIT
// FinalUnhandledErrorDetected.h: the last call before a program falls; nobody makes it here (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <EventToken.h>
template <typename Handler> HRESULT FinalUnhandledErrorDetected_RegisterHandler(Handler *, EventRegistrationToken *token) noexcept { token->value = 1; return S_OK; }
inline HRESULT FinalUnhandledErrorDetected_UnregisterHandler(EventRegistrationToken *token) noexcept { token->value = 0; return S_OK; }
