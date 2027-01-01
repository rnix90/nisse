// SPDX-License-Identifier: MIT
// fontinfo.h: how the edit control asks for fonts (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
#include <oleauto.h>
#include <dwrite.h>
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a70") IProvideFontInfo : public IUnknown {
    virtual BSTR GetSerializableFontName(DWORD id) = 0;
    virtual IDWriteFontFace *GetFontFace(DWORD id) = 0;
    virtual DWORD GetRunFontFaceId(const wchar_t *name, DWRITE_FONT_WEIGHT weight, DWRITE_FONT_STRETCH stretch, DWRITE_FONT_STYLE style, LCID lcid, const wchar_t *text, unsigned int length, DWORD current, unsigned int &run) = 0;
    virtual BSTR GetDefaultFont() = 0;
};
__CRT_UUID_DECL(IProvideFontInfo, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x70)
