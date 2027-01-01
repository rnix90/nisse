// SPDX-License-Identifier: MIT
// CompositionAnimationHelper.h: to start an animation, hold it and move in it: the public AnimationController does it (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <wrl/client.h>
#include <windows.ui.xaml.h>
#include <nisse_compositor.h>

struct DECLSPEC_NOVTABLE ICompositionAnimationController : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Start() = 0;
    virtual HRESULT STDMETHODCALLTYPE Pause() = 0;
    virtual HRESULT STDMETHODCALLTYPE Stop() = 0;
    virtual HRESULT STDMETHODCALLTYPE Seek(INT64 at) = 0;    // 100 ns
};

class CompositionAnimationHelper {
    class One final : public ICompositionAnimationController {
    public:
        One(ABI::Windows::UI::Composition::ICompositionObject *object, HSTRING name, ABI::Windows::UI::Composition::ICompositionAnimation *animation) : object_(object), animation_(animation) { WindowsDuplicateString(name, &name_); }
        ~One() { WindowsDeleteString(name_); }
        STDMETHOD(QueryInterface)(REFIID iid, void **out) override { if (iid != __uuidof(IUnknown)) { *out = nullptr; return E_NOINTERFACE; } AddRef(); *out = this; return S_OK; }
        STDMETHOD_(ULONG, AddRef)() override { return InterlockedIncrement(&count_); }
        STDMETHOD_(ULONG, Release)() override { ULONG left = InterlockedDecrement(&count_); if (!left) delete this; return left; }
        STDMETHOD(Start)() override
        {
            if (control_) return control_->Resume();
            HRESULT hr = object_->StartAnimation(name_, animation_.Get()); if (FAILED(hr)) return hr;
            Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::ICompositionObject4> more; if (SUCCEEDED(object_.As(&more))) more->TryGetAnimationController(name_, &control_);
            return S_OK;
        }
        STDMETHOD(Pause)() override { return control_ ? control_->Pause() : S_OK; }
        STDMETHOD(Stop)() override { control_.Reset(); return object_->StopAnimation(name_); }
        STDMETHOD(Seek)(INT64 at) override
        {
            Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::IKeyFrameAnimation> frames; ABI::Windows::Foundation::TimeSpan length = {}; if (!control_) return S_OK;
            HRESULT hr = animation_.As(&frames); if (SUCCEEDED(hr)) hr = frames->get_Duration(&length); if (FAILED(hr)) return hr;
            float part = length.Duration > 0 ? static_cast<float>(static_cast<double>(at) / length.Duration) : 1.0f;
            return control_->put_Progress(part < 0 ? 0.0f : part > 1 ? 1.0f : part);
        }
    private:
        LONG count_ = 1; HSTRING name_ = nullptr;
        Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::ICompositionObject> object_;
        Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::ICompositionAnimation> animation_;
        Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::IAnimationController> control_;
    };
public:
    HRESULT ConnectAnimation(ABI::Windows::UI::Composition::ICompositionObject *object, const WCHAR *name, ABI::Windows::UI::Composition::ICompositionAnimation *animation, ICompositionAnimationController **made) noexcept
    {
        HSTRING text = nullptr; *made = nullptr; HRESULT hr = WindowsCreateString(name, static_cast<UINT32>(wcslen(name)), &text); if (FAILED(hr)) return hr;
        *made = new (std::nothrow) One(object, text, animation); WindowsDeleteString(text); return *made ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT Start(ICompositionAnimationController *one) noexcept { return one->Start(); }
    HRESULT Pause(ICompositionAnimationController *one) noexcept { return one->Pause(); }
    HRESULT Stop(ICompositionAnimationController *one) noexcept { return one->Stop(); }
    HRESULT Seek(ICompositionAnimationController *one, INT64 at) noexcept { return one->Seek(at); }
};
