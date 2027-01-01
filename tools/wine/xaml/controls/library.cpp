// SPDX-License-Identifier: MIT
// library.cpp: Windows.UI.Xaml.Controls.dll itself: its classes, its types and its words (N-927t, step 5)
#include "pch.h"
#include <winstring.h>
#include "common.h"
#include "headers.g.h"
#include "XamlMetadataProvider.h"
#include "XamlType.h"
#include "ResourceAccessor.h"

HINSTANCE g_hInstance = nullptr;
#define CLASS(name, make) void *make();
#include "classes.g.h"
#undef CLASS

namespace {
struct Entry { winrt::hstring name; std::function<winrt::IXamlType()> make; winrt::IXamlType type; };
std::vector<Entry> &Types() { static auto *all = new std::vector<Entry>; return *all; } // kept to the end: the toolkit lets go of them later than C++ would
}
#include "types.g.h"
void XamlMetadataProvider::Initialize() { if (Types().empty()) RegisterTypes(); }
bool XamlMetadataProvider::RegisterXamlType(PCWSTR name, std::function<winrt::IXamlType()> make) { Types().push_back({ name, make, nullptr }); return true; }
winrt::IXamlType XamlMetadataProvider::GetXamlType(wstring_view const &name)
{
    for (size_t i = 0; i < Types().size(); i++) if (name == Types()[i].name) { if (!Types()[i].type) { auto made = Types()[i].make(); Types()[i].type = made; } return Types()[i].type; }
    return nullptr;
}

// the looks are with those of the toolkit itself, so only the name is told
void SetDefaultStyleKeyWorker(winrt::IControlProtected const &control, std::wstring_view const &name) { control.DefaultStyleKey(winrt::box_value(name)); }

winrt::hstring ResourceAccessor::GetLocalizedStringResource(const wstring_view &name)
{
    static const struct { PCWSTR name, text; } words[] = {
#include "strings.g.h"
    };
    for (auto const &w : words) if (name == w.name) return w.text;
    return {};
}
winrt::IInspectable ResourceAccessor::ResourceLookup(const winrt::Control &control, const winrt::IInspectable &key) { return control.Resources().HasKey(key) ? control.Resources().Lookup(key) : winrt::Application::Current().Resources().TryLookup(key); }

// COM keeps what it gets here; a class that is not there is an ordinary answer, since the toolkit looks here first
extern "C" HRESULT WINAPI DllTryGetActivationFactory(HSTRING name, ::IActivationFactory **factory)
{
    const wchar_t *text = WindowsGetStringRawBuffer(name, nullptr); *factory = nullptr;
    try
    {
#define CLASS(known, make) if (!wcscmp(text, known)) { *factory = static_cast<::IActivationFactory *>(make()); return S_OK; }
#include "classes.g.h"
#undef CLASS
    }
    catch (...) { return winrt::to_hresult(); }
    return CLASS_E_CLASSNOTAVAILABLE;
}
extern "C" HRESULT WINAPI DllGetActivationFactory(HSTRING name, ::IActivationFactory **factory) { return DllTryGetActivationFactory(name, factory); }
extern "C" HRESULT WINAPI DllCanUnloadNow() { return S_FALSE; }
// the toolkit's XamlLibMetadataProvider asks here for types it does not know
extern "C" HRESULT WINAPI NisseControlsTypes(void **provider)
{
    *provider = nullptr;
    try { XamlMetadataProvider::Initialize(); *provider = winrt::detach_abi(winrt::make<XamlMetadataProvider>()); return S_OK; } catch (...) { return winrt::to_hresult(); }
}
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, void *) { if (reason == DLL_PROCESS_ATTACH) { g_hInstance = self; DisableThreadLibraryCalls(self); } return TRUE; }
