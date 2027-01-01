// SPDX-License-Identifier: MIT
// ContentExternalLinkHelper.h: the picture behind a popup in its own window (N-927t). Not open; made for the calls of WinUI's core. nisse's is a picture in the popup itself, whose brush is the backdrop.
#pragma once
#include <memory>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <windows.ui.xaml.h>

class ContentExternalBackdropLinkHelper {
    using Brush = ABI::Windows::UI::Composition::ICompositionBrush;
    class Target : public Microsoft::WRL::RuntimeClass<ABI::Windows::UI::Composition::ICompositionSupportsSystemBackdrop> {
        InspectableClass(L"Nisse.Xaml.PopupBackdrop", BaseTrust);
    public:
        explicit Target(ABI::Windows::UI::Composition::ISpriteVisual *picture) : picture_(picture) {}
        IFACEMETHODIMP get_SystemBackdrop(Brush **brush) override { return picture_->get_Brush(brush); }
        IFACEMETHODIMP put_SystemBackdrop(Brush *brush) override { return picture_->put_Brush(brush); }
    private:
        Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::ISpriteVisual> picture_;
    };
public:
    static HRESULT Create(ABI::Windows::UI::Composition::ICompositor *compositor, std::unique_ptr<ContentExternalBackdropLinkHelper> &made) noexcept
    {
        std::unique_ptr<ContentExternalBackdropLinkHelper> one(new (std::nothrow) ContentExternalBackdropLinkHelper); if (!one) return E_OUTOFMEMORY;
        HRESULT hr = compositor->CreateSpriteVisual(&one->picture_);
        if (SUCCEEDED(hr)) { one->target_ = Microsoft::WRL::Make<Target>(one->picture_.Get()); if (!one->target_) hr = E_OUTOFMEMORY; }
        if (SUCCEEDED(hr)) made = std::move(one);
        return hr;
    }
    ~ContentExternalBackdropLinkHelper() { if (picture_) picture_->put_Brush(nullptr); }
    HRESULT GetPlacementVisual(ABI::Windows::UI::Composition::IVisual **visual) noexcept { return picture_.CopyTo(visual); }
    HRESULT SetExternalBackdropBorderMode(ABI::Windows::UI::Composition::CompositionBorderMode mode) noexcept
    {
        Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::IVisual> visual; HRESULT hr = picture_.As(&visual); return FAILED(hr) ? hr : visual->put_BorderMode(mode);
    }
    HRESULT AsSystemBackdropTarget(ABI::Windows::UI::Composition::ICompositionSupportsSystemBackdrop **target) noexcept { return target_.CopyTo(target); }
private:
    Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::ISpriteVisual> picture_;
    Microsoft::WRL::ComPtr<Target> target_;
};
