// SPDX-License-Identifier: MIT
// MediaPlayerExtension.h: the inside of a player; nisse's toolkit shows no films yet (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <FrameworkUdk/nisse_udk.h>
template <typename Who, typename Handler> HRESULT MediaPlayerExtension_AddCastingRenderLocationChanged(Who *, Handler *, EventRegistrationToken *token) noexcept { token->value = 0; return S_OK; }
template <typename Who, typename Handler> HRESULT MediaPlayerExtension_AddIsLoopingEnabledChanged(Who *, Handler *, EventRegistrationToken *token) noexcept { token->value = 0; return S_OK; }
enum class MediaPlayerExtension_CastingRenderLocation { Local, Remote };
enum class MediaPlayerExtension_MediaPlayerCastingRenderLocation { None, RenderLocal, RenderRemote };
template <typename... Any> HRESULT MediaPlayerExtension_RemoveCastingRenderLocationChanged(Any...) noexcept { return S_OK; }
template <typename... Any> HRESULT MediaPlayerExtension_RemoveIsLoopingEnabledChanged(Any...) noexcept { return S_OK; }
template <typename... Any> HRESULT MediaPlayerExtension_GetCurrentMediaPlaybackItem(Any...) noexcept { return E_NOTIMPL; }
template <typename... Any> HRESULT MediaPlayerExtension_GetMediaPlayerCastingRenderLocation(Any...) noexcept { return E_NOTIMPL; }
template <typename... Any> HRESULT MediaPlayerExtension_GetVideoSwapchainHandle(Any...) noexcept { return E_NOTIMPL; }
