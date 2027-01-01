// SPDX-License-Identifier: MIT
// controls.cpp: the toolkit asks Windows.UI.Xaml.Controls.dll, which is beside it, for the controls that Microsoft moved out of the core (N-927t, step 5): for their makers and for what the
// reader of pages has to know of their types. In Windows all of this is one library, so programs find everything through Windows.UI.Xaml.dll here too.
#include "parts.h"
#include <windows.ui.xaml.markup.h>

namespace {
HMODULE library()
{
    static HMODULE module = [] {
        wchar_t path[MAX_PATH] = {}; HMODULE self = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<PCWSTR>(&library), &self);
        DWORD length = GetModuleFileNameW(self, path, MAX_PATH); wchar_t *name = length && length < MAX_PATH ? wcsrchr(path, L'\\') : nullptr; static const wchar_t controls[] = L"Windows.UI.Xaml.Controls.dll";
        if (!name || name + 1 + ARRAYSIZE(controls) > path + MAX_PATH) return HMODULE(nullptr);
        wcscpy(name + 1, controls); return LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    }();
    return module;
}
}

extern "C" HRESULT WINAPI NisseControlsFactory(HSTRING name, IActivationFactory **factory)
{
    *factory = nullptr; static auto ask = library() ? reinterpret_cast<HRESULT(WINAPI *)(HSTRING, IActivationFactory **)>(GetProcAddress(library(), "DllTryGetActivationFactory")) : nullptr;
    return ask ? ask(name, factory) : CLASS_E_CLASSNOTAVAILABLE;
}

// the types belong to a thread, as everything of a page does
extern "C" HRESULT WINAPI NisseControlsType(HSTRING name, ABI::Windows::UI::Xaml::Markup::IXamlType **type)
{
    *type = nullptr; const wchar_t *text = WindowsGetStringRawBuffer(name, nullptr); if (wcsncmp(text, L"Windows.UI.Xaml.", 16)) return S_OK;
    static auto ask = library() ? reinterpret_cast<HRESULT(WINAPI *)(void **)>(GetProcAddress(library(), "NisseControlsTypes")) : nullptr;
    wrl::ComPtr<ABI::Windows::UI::Xaml::Markup::IXamlMetadataProvider> provider; if (!ask || FAILED(ask(reinterpret_cast<void **>(provider.GetAddressOf())))) return S_OK;
    return provider->GetXamlTypeByFullName(name, type);
}
