// SPDX-License-Identifier: MIT
// InputHelpers.h: to make up input that no device sent (N-927t). Not open; made for the calls of WinUI's core. Both ask nisse's own input part, by interfaces nobody else knows.
#pragma once
#include <windows.h>
#include <roapi.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include <windows.ui.xaml.h>

MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a02") INisseKeyboardSink : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE HandleMessage(const MSG *msg, boolean *handled) = 0;
};
__CRT_UUID_DECL(INisseKeyboardSink, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x02)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a03") INissePointerPointMaker : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE MakeNonClientPoint(ABI::Windows::Foundation::Point point, boolean contact, boolean before, ABI::Windows::UI::WindowId window, ABI::Windows::UI::Input::IPointerPoint **made) = 0;
};
__CRT_UUID_DECL(INissePointerPointMaker, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x03)

namespace InputHelpers {

template <typename Source> HRESULT SendKeyboardMessage(Source *source, const MSG *msg, bool *handled) noexcept
{
    *handled = false; Microsoft::WRL::ComPtr<INisseKeyboardSink> sink; boolean done = false;
    HRESULT hr = source->QueryInterface(__uuidof(INisseKeyboardSink), reinterpret_cast<void **>(sink.GetAddressOf()));
    if (SUCCEEDED(hr)) hr = sink->HandleMessage(msg, &done);
    *handled = done; return hr;
}

class PointerPointHelper {
public:
    HRESULT CreateSimulatedNonClientPointerPoint(ABI::Windows::Foundation::Point point, bool contact, bool before, ABI::Windows::UI::WindowId window, ABI::Windows::UI::Input::IPointerPoint **made) noexcept
    {
        *made = nullptr; HRESULT hr = S_OK;
        if (!maker_) hr = RoGetActivationFactory(Microsoft::WRL::Wrappers::HStringReference(L"Windows.UI.Input.PointerPoint").Get(), __uuidof(INissePointerPointMaker), reinterpret_cast<void **>(maker_.GetAddressOf()));
        return FAILED(hr) ? hr : maker_->MakeNonClientPoint(point, contact, before, window, made);
    }
private:
    Microsoft::WRL::ComPtr<INissePointerPointMaker> maker_;
};

}
