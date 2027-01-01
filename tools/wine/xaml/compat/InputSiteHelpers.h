// SPDX-License-Identifier: MIT
// InputSiteHelpers.h: where the input of a content island comes from (N-927t). Not open; made for the calls of WinUI's core. nisse's island gives it out itself.
#pragma once
#include <windows.h>
#include <unknwn.h>
#include <windows.ui.xaml.h>

namespace InputSiteHelper {

MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a01") IIslandInputSite : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_InputHwnd(HWND *window) = 0;
};

inline HRESULT GetIslandInputSite(ABI::Windows::UI::Content::IContentIsland *island, IIslandInputSite **site) noexcept;

}
__CRT_UUID_DECL(InputSiteHelper::IIslandInputSite, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x01)

inline HRESULT InputSiteHelper::GetIslandInputSite(ABI::Windows::UI::Content::IContentIsland *island, IIslandInputSite **site) noexcept
{
    *site = nullptr; return island ? island->QueryInterface(__uuidof(IIslandInputSite), reinterpret_cast<void **>(site)) : E_INVALIDARG;
}
namespace InputSiteHelper {
inline bool GetUnderlyingInputWindowId(IIslandInputSite *site, ABI::Windows::UI::WindowId *id) noexcept
{
    HWND window = nullptr; if (FAILED(site->get_InputHwnd(&window)) || !window) return false;
    id->Value = reinterpret_cast<UINT_PTR>(window); return true;
}
}
