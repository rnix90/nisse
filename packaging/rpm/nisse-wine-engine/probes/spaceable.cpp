// SPDX-License-Identifier: LGPL-2.1-or-later
// spaceable.cpp: where a line may be stretched or squeezed, glyph by glyph (IDWriteTextAnalyzer1::GetJustificationOpportunities), and which text needs no shaping (GetTextComplexity). N-927t: WinUI asks the first for letter spacing
// and the second for every text. Needs DejaVu Sans for the second part, so that both sides have the same kerning pairs and ligatures.
// Build: x86_64-w64-mingw32-g++ -static spaceable.cpp -o spaceable.exe -ldwrite
#include <windows.h>
#include <dwrite_3.h>
#include <stdio.h>
#include <initializer_list>
static IDWriteFactory *factory; static IDWriteTextAnalyzer *analyzer; static IDWriteTextAnalyzer1 *one; static IDWriteFontCollection *fonts;
struct Text : IDWriteTextAnalysisSource, IDWriteTextAnalysisSink
{
    const wchar_t *text; UINT32 length; DWRITE_SCRIPT_ANALYSIS script[64]; explicit Text(const wchar_t *t) : text(t), length(wcslen(t)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **out) override { *out = nullptr; return E_NOINTERFACE; } ULONG STDMETHODCALLTYPE AddRef() override { return 2; } ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetTextAtPosition(UINT32 at, WCHAR const **t, UINT32 *n) override { *t = at < length ? text + at : nullptr; *n = at < length ? length - at : 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetTextBeforePosition(UINT32 at, WCHAR const **t, UINT32 *n) override { *t = at && at <= length ? text : nullptr; *n = at && at <= length ? at : 0; return S_OK; }
    DWRITE_READING_DIRECTION STDMETHODCALLTYPE GetParagraphReadingDirection() override { return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT; }
    HRESULT STDMETHODCALLTYPE GetLocaleName(UINT32 at, UINT32 *n, WCHAR const **l) override { *l = L"en-us"; *n = length - at; return S_OK; } HRESULT STDMETHODCALLTYPE GetNumberSubstitution(UINT32 at, UINT32 *n, IDWriteNumberSubstitution **s) override { *s = nullptr; *n = length - at; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetScriptAnalysis(UINT32 at, UINT32 n, DWRITE_SCRIPT_ANALYSIS const *s) override { while (n--) script[at++] = *s; return S_OK; } HRESULT STDMETHODCALLTYPE SetLineBreakpoints(UINT32, UINT32, DWRITE_LINE_BREAKPOINT const *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE SetBidiLevel(UINT32, UINT32, UINT8, UINT8) override { return S_OK; } HRESULT STDMETHODCALLTYPE SetNumberSubstitution(UINT32, UINT32, IDWriteNumberSubstitution *) override { return S_OK; }
};
static IDWriteFontFace *face(const wchar_t *name)
{
    UINT32 at; BOOL is = FALSE; IDWriteFontFamily *family = nullptr; IDWriteFont *font = nullptr; IDWriteFontFace *f = nullptr; fonts->FindFamilyName(name, &at, &is); if (!is) return nullptr;
    fonts->GetFontFamily(at, &family); family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font); font->CreateFontFace(&f); font->Release(); family->Release(); return f;
}
static void stretch(const char *what, const wchar_t *text, IDWriteFontFace *given, float size)
{
    // one glyph for each character, as the plain text of WinUI is asked about: no font is needed for it
    Text t(text); analyzer->AnalyzeScript(&t, 0, t.length, &t); printf("%s%s\n", what, given ? ", with a font" : "");
    for (UINT32 from = 0, to; from < t.length; from = to) {
        for (to = from + 1; to < t.length && t.script[to].script == t.script[from].script && t.script[to].shapes == t.script[from].shapes; to++);
        DWRITE_SCRIPT_PROPERTIES q = {}; one->GetScriptProperties(t.script[from], &q); if (!given) printf("  (caret %u, dividers %u, discrete %u, block %u, spread %u, connected %u, cursive %u, filler %x, shapes %u)\n", q.restrictCaretToClusters, q.usesWordDividers, q.isDiscreteWriting, q.isBlockWriting, q.isDistributedWithinCluster, q.isConnectedWriting, q.isCursiveWriting, q.justificationCharacter, t.script[from].shapes);
        UINT16 map[64]; DWRITE_SHAPING_GLYPH_PROPERTIES p[64] = {}; DWRITE_JUSTIFICATION_OPPORTUNITY j[64]; memset(j, 0xaa, sizeof(j)); UINT32 n = to - from; for (UINT32 i = 0; i < n; i++) { map[i] = i; p[i].justification = 2; p[i].isClusterStart = 1; }
        HRESULT hr = one->GetJustificationOpportunities(given, size, t.script[from], n, n, text + from, map, p, j); if (FAILED(hr)) printf("  %08lx\n", hr);
        else for (UINT32 i = 0; i < n; i++) printf("  %04x: more %g to %g, less %g, priorities %u %u, rest %u, ends %u %u\n", text[from + i], j[i].expansionMinimum, j[i].expansionMaximum, j[i].compressionMaximum, j[i].expansionPriority, j[i].compressionPriority, j[i].allowResidualExpansion + 2 * j[i].allowResidualCompression, j[i].applyToLeadingEdge, j[i].applyToTrailingEdge);
    }
}
static void kinds(const char *what, unsigned kind, unsigned cluster, unsigned mark, unsigned zero)
{
    Text t(L"abc"); analyzer->AnalyzeScript(&t, 0, 3, &t); UINT16 map[] = { 0, 1, 2 }; DWRITE_SHAPING_GLYPH_PROPERTIES p[3] = {}; DWRITE_JUSTIFICATION_OPPORTUNITY j[3] = {}; for (auto &x : p) { x.justification = 2; x.isClusterStart = 1; } p[1].justification = kind; p[1].isClusterStart = cluster; p[1].isDiacritic = mark; p[1].isZeroWidthSpace = zero; if (!cluster) map[1] = 0;
    HRESULT hr = one->GetJustificationOpportunities(nullptr, 0, t.script[0], 3, 3, L"abc", map, p, j); printf("%s %08lx:", what, hr); for (auto &x : j) printf(" [%g %g %g, %u %u, %u, %u %u]", x.expansionMinimum, x.expansionMaximum, x.compressionMaximum, x.expansionPriority, x.compressionPriority, x.allowResidualExpansion + 2 * x.allowResidualCompression, x.applyToLeadingEdge, x.applyToTrailingEdge); printf("\n");
}
static void simple(IDWriteFontFace *f, const wchar_t *text)
{
    BOOL is = 7; UINT32 read = 77; UINT16 glyphs[64] = {}; HRESULT hr = one->GetTextComplexity(text, wcslen(text), f, &is, &read, glyphs); printf("  %ls: %08lx %d %u, glyphs %d\n", text[0] < 128 ? text : L"(other)", hr, is, read, glyphs[0] != 0);
}
int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0); DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown **>(&factory)); factory->GetSystemFontCollection(&fonts, FALSE); factory->CreateTextAnalyzer(&analyzer); analyzer->QueryInterface(__uuidof(IDWriteTextAnalyzer1), reinterpret_cast<void **>(&one));
    IDWriteFontFace *dejavu = face(L"DejaVu Sans"); if (!dejavu) { printf("no DejaVu Sans\n"); return 1; }
    for (IDWriteFontFace *f : { static_cast<IDWriteFontFace *>(nullptr), dejavu }) {
        stretch("english", L"ab 1,-\x2003.\xa0z", f, f ? 16 : 0); stretch("spaces", L"a\xa" L"b\xd" L"c\x85" L"d\x1680" L"e\x2000" L"f\x2007" L"g\x2009" L"h\x200a" L"i\x2028" L"j\x2029" L"k\x202f" L"l\x205f" L"m\x3000" L"n\xfeff" L"o\x2060" L"p\x1", f, f ? 16 : 0);
        stretch("controls", L"a\x9" L"b\x200b\x200c\x200d\xad" L"c", f, f ? 16 : 0); stretch("greek", L"\x3b1\x3b2 ", f, f ? 16 : 0); stretch("accent", L"e\x301x", f, f ? 16 : 0); stretch("hebrew", L"\x5e9\x5b8\x5dc \x5d5", f, f ? 16 : 0); stretch("arabic", L"\x645\x631\x640\x62d \x628", f, f ? 16 : 0);
        stretch("thai", L"\xe01\xe33\xe19 \xe01\xe34", f, f ? 16 : 0); stretch("hindi", L"\x915\x93f \x915", f, f ? 16 : 0); stretch("chinese", L"\x4e2d\x6587\x3002\x3000", f, f ? 16 : 0); stretch("japanese", L"\x3042\x30a2\x3001\xff08", f, f ? 16 : 0); stretch("korean", L"\xd55c\xae00 ", f, f ? 16 : 0);
    }
    for (unsigned kind = 0; kind < 16; kind++) { char what[20]; sprintf(what, "kind %u", kind); kinds(what, kind, 1, 0, 0); } kinds("inside a cluster", 2, 0, 0, 0); kinds("a mark", 2, 1, 1, 0); kinds("no width", 2, 1, 0, 1);
    for (const wchar_t *t : { L"abc", L"f", L"fi", L"fox", L"AVA", L"A", L"o", L"hello world", L"The quick brown fox", L"123", L" ", L"a b", L"...", L"abcdefi", L"mnm", L"abc\x5d0", L"\x5d0", L"\x3b1", L"\x416", L"\xe9", L"e\x301" }) simple(dejavu, t);
    { IDWriteFontFace *fresh = face(L"DejaVu Sans"); printf(" a font nobody asked before:"); simple(fresh, L"abc"); fresh->Release(); }
    printf("where it stops\n"); for (const wchar_t *t : { L"E\x301", L"aE\x301", L"aaE\x301z", L"E\x301z", L"a\x610", L"ab\x610", L"a\x5d0", L"ab\x5d0", L"a\x5b8", L"ab\x5b8", L"fE", L"ffE", L"f\x301" L"E", L"\x5d0\x5d1 a", L"\x301" L"a", L"a\x301", L"af", L"aaf", L"aif", L" f", L"  f", L"a\x200d", L"ab\x200d" L"c", L"a\xad" L"b", L"ab\xad" L"b", L"a\x2044" L"b", L"ab\xd835\xdc00", L"a\xd835\xdc00", L"\xd835\xdc00" L"a", L"a\x93f", L"ab\x93f", L"ab\x915", L"ab\x4e00", L"\x4e00" L"a", L"ab\xfe0f", L"ab\x20e3", L"ab\x202d", L"a\x202d", L"ab\x3099", L"a\x303f", L"ab\x900", L"f  E", L"ab\x1100", L"ab\xa66f", L"ab\xfffd", L"ab\x378" }) {
        BOOL is = 7; UINT32 read = 77; HRESULT hr = one->GetTextComplexity(t, wcslen(t), dejavu, &is, &read, nullptr); printf(" "); for (const wchar_t *p = t; *p; p++) if (*p < 127) printf("%lc", *p); else printf("<%x>", *p); printf(": %08lx %d %u\n", hr, is, read);
    }
    printf(" simple one by one:"); for (wchar_t c = 33; c < 127; c++) { BOOL is = FALSE; UINT32 read; UINT16 g; one->GetTextComplexity(&c, 1, dejavu, &is, &read, &g); printf("%lc", is ? c : L'_'); } printf("\n");
}
