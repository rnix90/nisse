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
    template <typename Visual> static HRESULT SetInteraction(Visual *, IInspectable *) noexcept { return S_OK; }    // for scrolling across programs
};
