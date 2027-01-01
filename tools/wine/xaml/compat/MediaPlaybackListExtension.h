// SPDX-License-Identifier: MIT
// MediaPlaybackListExtension.h: events of a list that plays (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <EventToken.h>
template <typename Who, typename Handler> HRESULT MediaPlaybackListExtension_AddAutoRepeatChanged(Who *, Handler *, EventRegistrationToken *token) noexcept { token->value = 0; return S_OK; }
template <typename... Any> HRESULT MediaPlaybackListExtension_RemoveAutoRepeatChanged(Any...) noexcept { return S_OK; }
