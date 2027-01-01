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

struct CANVASTOUCHPARAMS { POINT ptTouch; int tapCnt; INT32 *pcpResult; };
struct GETRECTSOFRANGE { CHARRANGE chrg; PVOID pvArg; BOOL (*pfnCallback)(PVOID arg, LPCRECT rect); };
struct NisseContextMenu { CHARRANGE chrg; DWORD dwFlags; POINT pt; IEnumString *pSpellingSuggestions; BSTR bstrAutoCorrectedWord; };
#define GETCONTEXTMENUEX NisseContextMenu
#define GCMF_SPELLING_REPEATEDWORD 0x00010000
#define GCMF_SPELLING_AUTOCORRECTED 0x00020000
