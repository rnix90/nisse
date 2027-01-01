// SPDX-License-Identifier: MIT
// OrientationSupportedLegacy.h: tablets that turn (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
template <typename... Any> inline bool IsOrientationSupportedLegacy(Any...) noexcept { return true; }
