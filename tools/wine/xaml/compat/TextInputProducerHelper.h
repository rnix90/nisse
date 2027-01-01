// SPDX-License-Identifier: MIT
// TextInputProducerHelper.h: the keys of a window of an app from the store; nisse's toolkit lives in ordinary windows only (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
class TextInputProducerHelper {
public:
    template <typename Window> void Init(Window *) noexcept {}
    bool IsValid() const noexcept { return false; }
    void SetKeyDownHandled() noexcept {}
    static void EnableTemporaryUWPTestMode(bool) noexcept {}
};
