// SPDX-License-Identifier: MIT
// MediaPlaybackDataSourceExtension.h: the buttons of a player (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
enum class MediaPlaybackDataSourceExtension_MediaPlaybackCommands { MediaPlaybackCommand_Play, MediaPlaybackCommand_Pause, MediaPlaybackCommand_Next, MediaPlaybackCommand_Previous, MediaPlaybackCommand_FastForward, MediaPlaybackCommand_Rewind };
enum class MediaPlaybackDataSourceExtension_RepeatMode { None, One, All };
template <typename... Any> HRESULT MediaPlaybackDataSourceExtension_SendMediaPlaybackCommand(Any...) noexcept { return S_OK; }
template <typename... Any> HRESULT MediaPlaybackDataSourceExtension_SendPlaybackPositionChangeRequest(Any...) noexcept { return S_OK; }
template <typename... Any> HRESULT MediaPlaybackDataSourceExtension_SendPlaybackRateChangeRequest(Any...) noexcept { return S_OK; }
template <typename... Any> HRESULT MediaPlaybackDataSourceExtension_SendRepeatModeChangeRequest(Any...) noexcept { return S_OK; }
