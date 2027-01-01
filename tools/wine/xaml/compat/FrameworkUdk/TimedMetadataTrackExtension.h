// SPDX-License-Identifier: MIT
// TimedMetadataTrackExtension.h: words under a film (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <EventToken.h>
template <typename Who, typename Handler> HRESULT TimedMetadataTrackExtension_AddCueEntered(Who *, Handler *, EventRegistrationToken *token) noexcept { token->value = 0; return S_OK; }
template <typename... Any> HRESULT TimedMetadataTrackExtension_RemoveCueEntered(Any...) noexcept { return S_OK; }
