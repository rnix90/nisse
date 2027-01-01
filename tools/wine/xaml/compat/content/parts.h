// SPDX-License-Identifier: MIT
// parts.h: what the two halves of nisse's content islands know of one another (N-927t): island.cpp has the windows and the pictures, input.cpp the mouse, the keys and the focus.
#pragma once
#include <windows.h>
#include <windowsx.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.ui.xaml.h>
#include <windows.ui.content.h>
#include <windows.ui.input.h>
#include <windows.ui.input.dragdrop.h>
#include <windows.ui.composition.h>
#include <windows.ui.composition.interop.h>
#include <windows.devices.input.h>
#include <windows.system.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <wrl/event.h>
#include <InputSiteHelpers.h>
#include <InputHelpers.h>
#include <windows.ui.input.inputpretranslatesource.interop.h>
#include <functional>
#include <math.h>
#include <memory>
#include <new>
#include <vector>
#undef RoGetActivationFactory

namespace nisse {
namespace wrl = Microsoft::WRL;
namespace found = ABI::Windows::Foundation;
namespace pics = ABI::Windows::UI::Composition;
namespace isle = ABI::Windows::UI::Content;
namespace keys = ABI::Windows::UI::Input;
namespace sys = ABI::Windows::System;
using ABI::Windows::UI::WindowId;

#define NISSE_EVENT(Name, Sender, Args) \
    wrl::EventSource<found::ITypedEventHandler<Sender *, Args *>> Name##_; \
    IFACEMETHODIMP add_##Name(found::ITypedEventHandler<Sender *, Args *> *call, EventRegistrationToken *token) override { return Name##_.Add(call, token); } \
    IFACEMETHODIMP remove_##Name(EventRegistrationToken token) override { return Name##_.Remove(token); }
#define NISSE_CLOSE_EVENT(Name) \
    wrl::EventSource<ABI::Windows::UI::IClosableNotifierHandler> Name##_; \
    IFACEMETHODIMP add_##Name(ABI::Windows::UI::IClosableNotifierHandler *call, EventRegistrationToken *token) override { return Name##_.Add(call, token); } \
    IFACEMETHODIMP remove_##Name(EventRegistrationToken token) override { return Name##_.Remove(token); }

inline WindowId IdOf(HWND window) noexcept { WindowId id = {}; id.Value = reinterpret_cast<UINT_PTR>(window); return id; }
inline HWND WindowOf(WindowId id) noexcept { return reinterpret_cast<HWND>(static_cast<UINT_PTR>(id.Value)); }
HRESULT QueueOfThread(sys::IDispatcherQueue **queue) noexcept;
inline float ScaleOf(HWND window) noexcept { UINT dpi = window ? GetDpiForWindow(window) : 0; return dpi ? dpi / 96.0f : 1.0f; }

// the input of one island. The window is the one that the system sends mouse and keys to; without one nothing comes.
class Input {
public:
    virtual ~Input() {}
    virtual void Connect(HWND window, float scale) noexcept = 0;      // also when the scale changes
    virtual void Disconnect() noexcept = 0;
    virtual bool Message(HWND window, UINT message, WPARAM w, LPARAM l, LRESULT *result) noexcept = 0;
    virtual HRESULT Get(REFIID iid, void **out) noexcept = 0;         // one of the sources, by its interface
    virtual void ShowActivation() noexcept = 0;
    virtual bool PreTranslate(const MSG *message) noexcept = 0;       // true: the message is done with
};
std::unique_ptr<Input> MakeInput() noexcept;
Input *InputOfIsland(isle::IContentIsland *island) noexcept;
Input *InputOfWindow(HWND window) noexcept;

HRESULT IslandFactory(const wchar_t *name, IActivationFactory **out) noexcept;
HRESULT InputFactory(const wchar_t *name, IActivationFactory **out) noexcept;
HRESULT GestureFactory(const wchar_t *name, IActivationFactory **out) noexcept;
template <typename F> HRESULT Give(IActivationFactory **out) noexcept { wrl::ComPtr<F> one = wrl::Make<F>(); if (!one) return E_OUTOFMEMORY; return one->QueryInterface(__uuidof(IActivationFactory), reinterpret_cast<void **>(out)); }
}
