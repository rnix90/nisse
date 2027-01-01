// SPDX-License-Identifier: LGPL-2.1-or-later
// classkern.cpp: kerning by classes of glyphs (GPOS pair positioning, second format), as IDWriteTextAnalyzer::GetGlyphPlacements applies it by itself. N-927t. A font has far more than four such classes. Needs DejaVu Sans.
// Build: x86_64-w64-mingw32-g++ -static classkern.cpp -o classkern.exe -ldwrite
#include <windows.h>
#include <dwrite.h>
#include <stdio.h>
#include <initializer_list>
int main()
{
    IDWriteFactory *factory; IDWriteTextAnalyzer *analyzer; IDWriteFontCollection *fonts; UINT32 at; BOOL is = FALSE; IDWriteFontFamily *family; IDWriteFont *font; IDWriteFontFace *face;
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown **>(&factory)); factory->CreateTextAnalyzer(&analyzer); factory->GetSystemFontCollection(&fonts, FALSE);
    fonts->FindFamilyName(L"DejaVu Sans", &at, &is); if (!is) { printf("no DejaVu Sans\n"); return 1; }
    fonts->GetFontFamily(at, &family); family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font); font->CreateFontFace(&face);
    DWRITE_SCRIPT_ANALYSIS script = {}; script.script = 49; // Latin in Windows; asked for below
    struct Sink : IDWriteTextAnalysisSource, IDWriteTextAnalysisSink
    {
        DWRITE_SCRIPT_ANALYSIS found = {};
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **out) override { *out = nullptr; return E_NOINTERFACE; } ULONG STDMETHODCALLTYPE AddRef() override { return 2; } ULONG STDMETHODCALLTYPE Release() override { return 1; }
        HRESULT STDMETHODCALLTYPE GetTextAtPosition(UINT32 p, WCHAR const **t, UINT32 *n) override { *t = p < 2 ? L"AV" + p : nullptr; *n = p < 2 ? 2 - p : 0; return S_OK; } HRESULT STDMETHODCALLTYPE GetTextBeforePosition(UINT32, WCHAR const **t, UINT32 *n) override { *t = nullptr; *n = 0; return S_OK; }
        DWRITE_READING_DIRECTION STDMETHODCALLTYPE GetParagraphReadingDirection() override { return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT; } HRESULT STDMETHODCALLTYPE GetLocaleName(UINT32, UINT32 *n, WCHAR const **l) override { *l = L"en-us"; *n = 2; return S_OK; }
        HRESULT STDMETHODCALLTYPE GetNumberSubstitution(UINT32, UINT32 *n, IDWriteNumberSubstitution **s) override { *s = nullptr; *n = 2; return S_OK; } HRESULT STDMETHODCALLTYPE SetScriptAnalysis(UINT32, UINT32, DWRITE_SCRIPT_ANALYSIS const *s) override { found = *s; return S_OK; }
        HRESULT STDMETHODCALLTYPE SetLineBreakpoints(UINT32, UINT32, DWRITE_LINE_BREAKPOINT const *) override { return S_OK; } HRESULT STDMETHODCALLTYPE SetBidiLevel(UINT32, UINT32, UINT8, UINT8) override { return S_OK; } HRESULT STDMETHODCALLTYPE SetNumberSubstitution(UINT32, UINT32, IDWriteNumberSubstitution *) override { return S_OK; }
    } sink; analyzer->AnalyzeScript(&sink, 0, 2, &sink); script = sink.found;
    for (const wchar_t *t : { L"AV", L"AVA", L"AVATAR", L"TAR", L"To", L"Ty", L"brown", L"fox", L"file", L"L'", L"P.", L"A-T", L"Yes", L"We", L"rv", L"kno", L"HH" }) {
        UINT16 map[16], glyphs[64]; DWRITE_SHAPING_TEXT_PROPERTIES tp[16]; DWRITE_SHAPING_GLYPH_PROPERTIES gp[64]; UINT32 n = 0; float w[64]; DWRITE_GLYPH_OFFSET o[64]; UINT32 len = wcslen(t);
        HRESULT hr = analyzer->GetGlyphs(t, len, face, FALSE, FALSE, &script, L"en-us", nullptr, nullptr, nullptr, 0, 64, map, tp, glyphs, gp, &n), h2 = analyzer->GetGlyphPlacements(t, map, tp, len, glyphs, gp, n, face, 16, FALSE, FALSE, &script, L"en-us", nullptr, nullptr, 0, w, o);
        printf("%ls: %08lx %08lx %u glyphs", t, hr, h2, n); for (UINT32 i = 0; i < n; i++) printf(" %.2f", w[i]); printf("\n");
    }
}
