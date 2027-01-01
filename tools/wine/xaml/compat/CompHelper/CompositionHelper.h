// SPDX-License-Identifier: MIT
// CompositionHelper.h: the compositor of a thread and what its pictures are made with (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <wrl/client.h>
#include <windows.ui.xaml.h>
#include <nisse_compositor.h>

class CompositionHelper {
public:
    HRESULT Initialize() noexcept { return DCompositionCreateDevice3(nullptr, __uuidof(IDCompositionDevice2), reinterpret_cast<void **>(device_.ReleaseAndGetAddressOf())); }
    IDCompositionDevice2 *GetMainDevice() const noexcept { return device_.Get(); }
    IDCompositionSurfaceFactory *GetSurfaceFactory() const noexcept { return factory_.Get(); }
    HRESULT CreateSurfaceFactory(IUnknown *rendering) noexcept { return device_->CreateSurfaceFactory(rendering, factory_.ReleaseAndGetAddressOf()); }
    HRESULT CreateSurface(UINT width, UINT height, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha, bool /* alone */, IDCompositionSurface **surface) noexcept { *surface = nullptr; return factory_ ? factory_->CreateSurface(width, height, format, alpha, surface) : E_UNEXPECTED; }
    HRESULT CreateSurface(IDCompositionSurfaceFactory *by, UINT width, UINT height, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha, bool /* alone */, IDCompositionSurface **surface) noexcept { *surface = nullptr; return by ? by->CreateSurface(width, height, format, alpha, surface) : E_UNEXPECTED; }
    HRESULT CreateCompositionSurfaceForDCompositionSurface(IDCompositionSurface *inner, ABI::Windows::UI::Composition::ICompositionSurface **surface) noexcept
    {
        *surface = nullptr; Microsoft::WRL::ComPtr<INisseCompositor> by; HRESULT hr = device_.As(&by); return FAILED(hr) ? hr : by->WrapSurface(inner, surface);
    }
    // pictures are never taken back to save memory, and batches are not counted
    HRESULT OfferSurfaceResources(IDCompositionSurfaceFactory *) noexcept { return S_OK; }
    HRESULT ReclaimSurfaceResources(IDCompositionSurfaceFactory *, BOOL *lost) noexcept { *lost = FALSE; return S_OK; }
    HRESULT FlushSurfaceFactory(IDCompositionSurfaceFactory *) noexcept { return S_OK; }
    HRESULT HintSize(UINT, UINT) noexcept { return S_OK; }
    HRESULT Flush() noexcept { return S_OK; }
    template <typename Id> HRESULT GetCurrentBatchID(Id &&id) noexcept { *id = 0; return S_OK; }
    template <typename Id> HRESULT GetLastConfirmedBatchId(Id &&id) noexcept { *id = 0; return S_OK; }
    UINT GetMaxTextureSize() const noexcept { return 16384; }
    void SetAutoCompleteKeyFrameAnimationsOnScreenOccluded(bool) noexcept {}
    void ReleaseGraphicsResources() noexcept { factory_.Reset(); }
    void ReleaseObjectsForClosedDevice() noexcept { factory_.Reset(); }
    void ReleaseResources(bool /* later */) noexcept { factory_.Reset(); }
    void CloseAndReleaseInteropCompositor() noexcept
    {
        factory_.Reset(); Microsoft::WRL::ComPtr<ABI::Windows::Foundation::IClosable> end; if (device_ && SUCCEEDED(device_.As(&end))) end->Close();
        device_.Reset();
    }
private:
    Microsoft::WRL::ComPtr<IDCompositionDevice2> device_;
    Microsoft::WRL::ComPtr<IDCompositionSurfaceFactory> factory_;
};

class CompositionHelperHolder {
public:
    template <typename Host> HRESULT Initialize(Host *) noexcept { HRESULT hr = helper_.Initialize(); ready_ = SUCCEEDED(hr); return hr; }
    void Uninitialize() noexcept { ready_ = false; }
    bool IsInitialized() const noexcept { return ready_; }
    CompositionHelper *Get() const noexcept { return const_cast<CompositionHelper *>(&helper_); }
    CompositionHelper *operator->() const noexcept { return Get(); }
private:
    CompositionHelper helper_;
    bool ready_ = false;
};
