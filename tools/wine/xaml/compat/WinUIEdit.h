// SPDX-License-Identifier: MIT
// WinUIEdit.h: what a text box says to the edit control below it (N-927t). Microsoft's control is not open; the toolkit's is
// Wine's rich edit, taught the rest by nisse, so the numbers that no public header gives are nisse's own.
#pragma once
#include <windows.h>
#undef _RICHEDIT_VER
#define _RICHEDIT_VER 0x0800
#include <richedit.h>
#include <tom.h>
#include <textserv.h>
#include <oleauto.h>
#include <vector>
#ifndef tomAllowOffClient
#define tomAllowOffClient 0x200
#endif

#define EM_CLEARIMAGECACHE (WM_USER + 0x900)
#define EM_GETCOMPOSITIONRANGE (WM_USER + 0x901)
#define EM_GETFREEZECOUNT (WM_USER + 0x902)
#define EM_GETRECTSOFRANGE (WM_USER + 0x903)
#define EM_GETSELECTIONEDGES (WM_USER + 0x904)
#define EM_GETSPELLINGINFOFORCP (WM_USER + 0x905)
#define EM_GETTSF (WM_USER + 0x906)
#define EM_HANDLELINKNOTIFICATION (WM_USER + 0x907)
#define EM_MOUSEINPUT (WM_USER + 0x908)
#define EM_ONCANVASTOUCHHOLD (WM_USER + 0x909)
#define EM_ONCANVASTOUCHTAP (WM_USER + 0x90a)
#define EM_RESETHWND (WM_USER + 0x90b)
#define EM_SETCTFINPUTSCOPES (WM_USER + 0x90c)
#define EM_SETDPI (WM_USER + 0x90d)
#define EM_SETFORMATACCELERATORS (WM_USER + 0x90e)
#define EM_SETSIPDISPLAYPOLICY (WM_USER + 0x90f)
#define EM_SETTOUCHSCALE (WM_USER + 0x910)
#define EM_SPELLCHECKINVOKE (WM_USER + 0x911)
#define EM_TERMINATECOMPOSITION (WM_USER + 0x912)
#define EM_VISIBLERECTCHANGED (WM_USER + 0x913)
#define EN_COPYREQUESTED 0x780
#define EN_CUTREQUESTED 0x781
#define EN_PASTEREQUESTED 0x782
#define EN_UIASELECT 0x783
#define EN_LINK_DO_DEFAULT 1
#ifndef AURL_DISABLEAUTOFORMAT
#define AURL_DISABLEAUTOFORMAT 0x1000
#endif
#define RTO_DISABLECONTEXTMENU 0x100
#define RTO_SHOWHANDLES_IGNOREDRAG 0x101

struct RE_MOUSEINPUT { UINT msg; WPARAM wparam; POINT pt; POINT screenPtInRawPixels; bool isPenInput; };
struct CANVASTOUCHPARAMS { POINT ptTouch; int tapCnt; INT32 *pcpResult; };
struct GETRECTSOFRANGE { CHARRANGE chrg; PVOID pvArg; BOOL (*pfnCallback)(PVOID arg, LPCRECT rect); };
struct NisseContextMenu { CHARRANGE chrg; DWORD dwFlags; POINT pt; IEnumString *pSpellingSuggestions; BSTR bstrAutoCorrectedWord; };
#define GETCONTEXTMENUEX NisseContextMenu
#define GCMF_SPELLING_REPEATEDWORD 0x00010000
#define GCMF_SPELLING_AUTOCORRECTED 0x00020000

// the lines below words that the edit control asks its screen for
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a7c") ID2DRenderTargetRichEditExtensions : public IUnknown {
    virtual bool DrawUnderline(BYTE kind, DWORD color, const RECT *where) = 0;
};
__CRT_UUID_DECL(ID2DRenderTargetRichEditExtensions, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x7c)

// a finger on the ends of a selection
struct ITouchSelectionHandlesHost {
    enum TouchHandleId { thStart, thEnd };
    enum TouchInputType { toStart = 1, toDrag = 2, toEnd = 4 };
};
#ifndef EM_SELHANDLETOUCHOP
#define EM_SELHANDLETOUCHOP (WM_USER + 0x914)
struct SELHANDLETOUCHOPPARAMS { ITouchSelectionHandlesHost::TouchHandleId id; DWORD op; POINT pt; UINT32 pointerId; };
#endif
#ifndef CARET_RTL
#define CARET_RTL 2
#endif
// what to do with a word that is not in the dictionary
enum { SCI_REPLACE = 1, SCI_ADDTODICTIONARY, SCI_IGNORE, SCI_DELETEREPEATED, SCI_IGNOREONCE, SCI_STOPCORRECTING };

// Of the second kind of font and paragraph, the two things the core asks for. Microsoft's have far more, so these have numbers of their own: one is never taken for the other.
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a7e") ITextFont2 : public ITextFont { virtual HRESULT STDMETHODCALLTYPE SetCookie(LONG cookie) = 0; };
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a7f") ITextPara2 : public ITextPara {
    virtual HRESULT STDMETHODCALLTYPE GetEffects(LONG *value, LONG *mask) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEffects(LONG value, LONG mask) = 0;
};
__CRT_UUID_DECL(ITextFont2, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x7e)
__CRT_UUID_DECL(ITextPara2, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x7f)
// what the core asks the edit window for; 0x2000 and 8 are public, the others nisse's own numbers, since nisse's edit window hears them
#ifndef IMF_IMEUIINTEGRATION
#define IMF_IMEUIINTEGRATION 0x2000
#endif
#define IMF_COPYPLAINTEXTONLY 0x40000000
#define CFU_UNDERLINEIMEWAVE 0xe0
enum { nisse_tomAllowFinalEOP = 8, nisse_tomCanUndo = 0x6e690001, nisse_tomCanRedo = 0x6e690002 };
#define tomAllowFinalEOP nisse_tomAllowFinalEOP
#define tomCanUndo nisse_tomCanUndo
#define tomCanRedo nisse_tomCanRedo
