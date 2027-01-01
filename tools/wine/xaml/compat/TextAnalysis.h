// SPDX-License-Identifier: MIT
// TextAnalysis.h: what Microsoft's DirectWrite tells its friends (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <dwrite_3.h>
namespace ABI { namespace Microsoft { namespace Internal { namespace FrameworkUdk {
struct DECLSPEC_NOVTABLE ITextFormatCallbacks : public IDWriteTextAnalysisSource {
    virtual BOOL STDMETHODCALLTYPE SupportsGetLocaleNameList() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetLocaleNameList(UINT32 position, UINT32 *length, const WCHAR **names) = 0;
};
}}}}

inline HRESULT TextAnalysis_SetLocaleNameList(IDWriteTextFormat *, const WCHAR *) noexcept { return E_NOTIMPL; }    // the callers do without it
inline HRESULT TextAnalysis_CreateDWritePrivateTextAnalysisSourceProxy(ABI::Microsoft::Internal::FrameworkUdk::ITextFormatCallbacks *source, IDWriteTextAnalysisSource **proxy) noexcept { source->AddRef(); *proxy = source; return S_OK; }
// the side a text begins at: that of its first strong letter (Unicode's rules P2 and P3)
inline HRESULT TextAnalysis_GetContentReadingDirection(IDWriteTextAnalyzer *, ABI::Microsoft::Internal::FrameworkUdk::ITextFormatCallbacks *source, UINT32 at, UINT32 length, DWRITE_READING_DIRECTION *direction, BOOL *unclear) noexcept
{
    *direction = DWRITE_READING_DIRECTION_LEFT_TO_RIGHT; *unclear = TRUE;
    while (length)
    {
        const WCHAR *text = nullptr; UINT32 n = 0; HRESULT hr = source->GetTextAtPosition(at, &text, &n); if (FAILED(hr)) return hr;
        if (!text || !n) break;
        if (n > length) n = length;
        for (UINT32 i = 0; i < n; i++)
        {
            WORD kind = 0; GetStringTypeW(CT_CTYPE2, text + i, 1, &kind);
            if (kind == C2_LEFTTORIGHT || kind == C2_RIGHTTOLEFT) { *unclear = FALSE; if (kind == C2_RIGHTTOLEFT) *direction = DWRITE_READING_DIRECTION_RIGHT_TO_LEFT; return S_OK; }
        }
        at += n; length -= n;
    }
    return S_OK;
}
