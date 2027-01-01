// SPDX-License-Identifier: MIT
// windows.ui.input.inputpretranslatesource.interop.h: who sees the keys of an island first (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <unknwn.h>

namespace ABI { namespace Windows { namespace UI { namespace Input {
struct IInputPreTranslateKeyboardSourceInterop;
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a04") IInputPreTranslateKeyboardSourceHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE OnDirectMessage(IInputPreTranslateKeyboardSourceInterop *source, const MSG *msg, UINT modifiers, bool *handled) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnTreeMessage(IInputPreTranslateKeyboardSourceInterop *source, const MSG *msg, UINT modifiers, bool *handled) = 0;
};
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a05") IInputPreTranslateKeyboardSourceInterop : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetPreTranslateHandler(IInputPreTranslateKeyboardSourceHandler *handler) = 0;
};
}}}}
__CRT_UUID_DECL(ABI::Windows::UI::Input::IInputPreTranslateKeyboardSourceHandler, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x04)
__CRT_UUID_DECL(ABI::Windows::UI::Input::IInputPreTranslateKeyboardSourceInterop, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x05)
