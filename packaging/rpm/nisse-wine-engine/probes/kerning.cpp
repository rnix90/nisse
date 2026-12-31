/* kerning.cpp: letters that are moved together keep whole pixels where GDI has whole pixels (N-927p: a text did not fit into its own width). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-g++ -static kerning.cpp -o kerning.exe -ldwrite -luuid
 * The fonts differ from those of Windows, so the widths are not said, only what is true of them. */
#include <initializer_list>
#include <initguid.h>
#include <windows.h>
#include <dwrite_1.h>
#include <math.h>
#include <stdio.h>
struct Src : IDWriteTextAnalysisSource, IDWriteTextAnalysisSink
{
    const WCHAR *t; UINT32 n; DWRITE_SCRIPT_ANALYSIS sa;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **o) { *o = NULL; return E_NOINTERFACE; } ULONG STDMETHODCALLTYPE AddRef() { return 1; } ULONG STDMETHODCALLTYPE Release() { return 1; }
    HRESULT STDMETHODCALLTYPE GetTextAtPosition(UINT32 p, const WCHAR **s, UINT32 *l) { *s = p < n ? t + p : NULL; *l = p < n ? n - p : 0; return S_OK; } HRESULT STDMETHODCALLTYPE GetTextBeforePosition(UINT32 p, const WCHAR **s, UINT32 *l) { *s = p ? t : NULL; *l = p; return S_OK; }
    DWRITE_READING_DIRECTION STDMETHODCALLTYPE GetParagraphReadingDirection() { return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT; } HRESULT STDMETHODCALLTYPE GetLocaleName(UINT32, UINT32 *l, const WCHAR **s) { *l = n; *s = L"en-us"; return S_OK; } HRESULT STDMETHODCALLTYPE GetNumberSubstitution(UINT32, UINT32 *l, IDWriteNumberSubstitution **s) { *l = n; *s = NULL; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetScriptAnalysis(UINT32, UINT32, const DWRITE_SCRIPT_ANALYSIS *a) { sa = *a; return S_OK; } HRESULT STDMETHODCALLTYPE SetLineBreakpoints(UINT32, UINT32, const DWRITE_LINE_BREAKPOINT *) { return S_OK; } HRESULT STDMETHODCALLTYPE SetBidiLevel(UINT32, UINT32, UINT8, UINT8) { return S_OK; } HRESULT STDMETHODCALLTYPE SetNumberSubstitution(UINT32, UINT32, IDWriteNumberSubstitution *) { return S_OK; }
};
int main(void)
{
    IDWriteFactory *f; IDWriteFontCollection *fc; IDWriteTextAnalyzer *a; DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown **)&f); f->GetSystemFontCollection(&fc); f->CreateTextAnalyzer(&a); static const DWRITE_FONT_FEATURE off[] = {{DWRITE_FONT_FEATURE_TAG_KERNING, 0}};
    for (const WCHAR *fam : {L"Arial", L"Times New Roman"}) for (float ppdip : {1.0f, 1.25f, 1.5f, 2.0f})
    {
        UINT32 i; BOOL e; int whole = 0, own = 0, all = 0, moved = 0; IDWriteFontFamily *ff; IDWriteFont *fo; IDWriteFontFace *fa; fc->FindFamilyName(fam, &i, &e); if (!e) { printf("%ls: not there\n", fam); continue; } fc->GetFontFamily(i, &ff); ff->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &fo); fo->CreateFontFace(&fa);
        for (float em = 9; em < 32; em += 1)
        {
            Src s; UINT16 cl[64], g[64]; DWRITE_SHAPING_TEXT_PROPERTIES tp[64]; DWRITE_SHAPING_GLYPH_PROPERTIES gp[64]; DWRITE_GLYPH_OFFSET o[64]; UINT32 n, len; float with[64], without[64], iw[64], io[64]; DWRITE_TYPOGRAPHIC_FEATURES tf = {(DWRITE_FONT_FEATURE *)off, 1}; const DWRITE_TYPOGRAPHIC_FEATURES *ptf = &tf;
            s.t = L"WAVE To Yo. AVATAR LT VA"; s.n = len = lstrlenW(s.t); a->AnalyzeScript(&s, 0, s.n, &s); a->GetGlyphs(s.t, s.n, fa, FALSE, FALSE, &s.sa, L"en-us", NULL, NULL, NULL, 0, 64, cl, tp, g, gp, &n);
            a->GetGdiCompatibleGlyphPlacements(s.t, cl, tp, s.n, g, gp, n, fa, em, ppdip, NULL, TRUE, FALSE, FALSE, &s.sa, L"en-us", NULL, NULL, 0, with, o); a->GetGdiCompatibleGlyphPlacements(s.t, cl, tp, s.n, g, gp, n, fa, em, ppdip, NULL, TRUE, FALSE, FALSE, &s.sa, L"en-us", &ptf, &len, 1, without, o);
            a->GetGlyphPlacements(s.t, cl, tp, s.n, g, gp, n, fa, em, FALSE, FALSE, &s.sa, L"en-us", NULL, NULL, 0, iw, o); a->GetGlyphPlacements(s.t, cl, tp, s.n, g, gp, n, fa, em, FALSE, FALSE, &s.sa, L"en-us", &ptf, &len, 1, io, o);
            for (UINT32 k = 0; k < n; k++) { float p = with[k] * ppdip, d = (with[k] - without[k]) * ppdip, want = floorf((iw[k] - io[k]) * ppdip + 0.5f); all++; whole += fabsf(p - floorf(p + 0.5f)) < 0.01f; own += fabsf(d - want) < 0.01f || fabsf(fabsf((iw[k] - io[k]) * ppdip - want) - 0.5f) < 0.1f; moved += iw[k] != io[k]; }
        }
        printf("%ls, %g pixels in a unit: %s are moved, %s of the widths are whole pixels, %s of the moves are the ideal ones rounded\n", fam, ppdip, moved ? "letters" : "none", whole == all ? "all" : "not all", own == all ? "all" : "not all");
    }
    return 0;
}
