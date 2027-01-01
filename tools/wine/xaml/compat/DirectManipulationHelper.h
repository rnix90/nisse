// SPDX-License-Identifier: MIT
// DirectManipulationHelper.h: how the toolkit's own copy of DirectManipulation is opened; here it is that of the engine (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <unknwn.h>
#include <directmanipulation.h>

struct DirectManipulationHelper {
    static HRESULT Open(HMODULE module, REFCLSID what, IClassFactory **factory) noexcept
    {
        *factory = nullptr; auto get = module ? reinterpret_cast<HRESULT (WINAPI *)(REFCLSID, REFIID, void **)>(GetProcAddress(module, "DllGetClassObject")) : nullptr;
        return get ? get(what, __uuidof(IClassFactory), reinterpret_cast<void **>(factory)) : CoGetClassObject(what, CLSCTX_INPROC_SERVER, nullptr, __uuidof(IClassFactory), reinterpret_cast<void **>(factory));
    }
    static HRESULT GetDirectManipulationManagerFactory(HMODULE module, IClassFactory **factory) noexcept { return Open(module, CLSID_DirectManipulationManager, factory); }
    static HRESULT GetDCompManipulationCompositorFactory(HMODULE module, IClassFactory **factory) noexcept { return Open(module, CLSID_DCompManipulationCompositor, factory); }
    // what ties touch to the composition; step 4 of N-927t gives these their work
    template <typename... Any> HRESULT ProcessInputWithPointerPoint(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename... Any> HRESULT SetContact(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename... Any> HRESULT ReleaseContact(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename... Any> HRESULT SetPrimaryContentTransform(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename... Any> HRESULT SetupSecondaryContent(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename... Any> HRESULT ApplyPrimaryReflexCurves(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename... Any> HRESULT ApplySecondaryReflexCurves(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename... Any> HRESULT CreateParametricBehavior(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename... Any> HRESULT CreateSharedInteractionForViewport(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename... Any> HRESULT RemoveViewportInteraction(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename... Any> HRESULT CreateSharedContentTransformForContent(Any &&...) noexcept { return E_NOTIMPL; }
    template <typename Visual> static HRESULT SetInteraction(Visual *, IInspectable *) noexcept { return S_OK; }    // for scrolling across programs
};

class DirectManipulationHelperHolder {
public:
    HRESULT Initialize(IDirectManipulationCompositor *compositor, IDirectManipulationManager *manager) noexcept { ready_ = compositor && manager; return ready_ ? S_OK : E_INVALIDARG; }
    void Uninitialize() noexcept { ready_ = false; }
    bool IsInitialized() const noexcept { return ready_; }
    DirectManipulationHelper *Get() const noexcept { return const_cast<DirectManipulationHelper *>(&helper_); }
    DirectManipulationHelper *operator->() const noexcept { return Get(); }
private:
    DirectManipulationHelper helper_;
    bool ready_ = false;
};
