// SPDX-License-Identifier: MIT
// MediaPlaybackSessionExtension.h: which speeds a player has (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
template <typename Session, typename Answer> HRESULT MediaPlaybackSessionExtension_IsPlaybackRateSupported(Session *, double, Answer *yes) noexcept { *yes = false; return S_OK; }
