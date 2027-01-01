// SPDX-License-Identifier: MIT
// textserv.h: the engine's description of the edit control without a window, and the parts of Microsoft's reference it lacks (N-927t)
#pragma once
#ifndef S_MSG_KEY_IGNORED
#define S_MSG_KEY_IGNORED MAKE_SCODE(SEVERITY_SUCCESS, FACILITY_ITF, 0x201)
#endif
#include <windows.h>
#include <richedit.h>
#include <d2d1.h>
#include_next <textserv.h>
#ifndef TXTBIT_SHOWPASSWORD
#define TXTBIT_SHOWPASSWORD 0x800000
#endif
#ifndef TXTBIT_D2DDWRITE
#define TXTBIT_D2DDWRITE 0x1000000
#define TXTBIT_D2DSIMPLETYPOGRAPHY 0x2000000
#define TXTBIT_D2DPIXELSNAPPED 0x4000000
#define TXTBIT_D2DSUBPIXELLINES 0x8000000
#define TXTBIT_FLASHLASTPASSWORDCHAR 0x10000000
#define TXTBIT_ADVANCEDINPUT 0x20000000
#endif
struct DECLSPEC_NOVTABLE ITextServices2 : public ITextServices {
    virtual HRESULT __thiscall TxGetNaturalSize2(DWORD aspect, HDC dc, HDC target, DVTARGETDEVICE *device, DWORD mode, const SIZEL *extent, LONG *width, LONG *height, LONG *ascent) = 0;
    virtual HRESULT __thiscall TxDrawD2D(ID2D1RenderTarget *target, LPCRECTL bounds, LPRECT update, LONG view) = 0;
};

// what EN_CHANGE brings along, from the public reference
#ifndef CN_TEXTCHANGED
#define CN_GENERIC 0
#define CN_TEXTCHANGED 1
#define CN_NEWUNDO 2
#define CN_NEWREDO 4
struct CHANGENOTIFY { DWORD dwChangeType; void *pvCookieData; };
#endif

// how a screen reader gets at the edit control; the first number is the one the core itself gives, the others are nisse's own
#include <uiautomation.h>
MIDL_INTERFACE("983e572d-20cd-460b-9104-83111592dd10") IRicheditWindowlessAccessibility : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateProvider(IRawElementProviderWindowlessSite *site, ::IRawElementProviderSimple **provider) = 0;
};
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a7a") IRichEditUiaInformation : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetBoundaryRectangle(UiaRect *rect) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsVisible() = 0;
};
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a7b") IRicheditUiaOverrides : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPropertyOverrideValue(PROPERTYID id, VARIANT *value) = 0;
};
__CRT_UUID_DECL(IRicheditWindowlessAccessibility, 0x983e572d, 0x20cd, 0x460b, 0x91, 0x04, 0x83, 0x11, 0x15, 0x92, 0xdd, 0x10)
__CRT_UUID_DECL(IRichEditUiaInformation, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x7a)
__CRT_UUID_DECL(IRicheditUiaOverrides, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x7b)
