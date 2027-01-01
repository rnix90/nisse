// SPDX-License-Identifier: LGPL-2.1-or-later
// fallbackaxes.cpp: which font shows a text, asked for with the axes of a font instead of weight, width and slope (IDWriteFontFallback1, N-927t). WinUI's text asks this way.
// Build: x86_64-w64-mingw32-g++ -static fallbackaxes.cpp -o fallbackaxes.exe -ldwrite
#include <windows.h>
#include <dwrite_3.h>
#include <stdio.h>
#define TAG(a, b, c, d) static_cast<DWRITE_FONT_AXIS_TAG>(DWRITE_MAKE_OPENTYPE_TAG(a, b, c, d))
typedef DWRITE_FONT_AXIS_VALUE Axis;
struct Text : IDWriteTextAnalysisSource
{
    const wchar_t *text; UINT32 length; explicit Text(const wchar_t *t) : text(t), length(t ? wcslen(t) : 0) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override { bool is = iid == __uuidof(IUnknown) || iid == __uuidof(IDWriteTextAnalysisSource); *out = is ? this : nullptr; return is ? S_OK : E_NOINTERFACE; } ULONG STDMETHODCALLTYPE AddRef() override { return 2; } ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetTextAtPosition(UINT32 at, WCHAR const **t, UINT32 *n) override { *t = at < length ? text + at : nullptr; *n = at < length ? length - at : 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetTextBeforePosition(UINT32 at, WCHAR const **t, UINT32 *n) override { *t = at && at <= length ? text : nullptr; *n = at && at <= length ? at : 0; return S_OK; }
    DWRITE_READING_DIRECTION STDMETHODCALLTYPE GetParagraphReadingDirection() override { return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT; }
    HRESULT STDMETHODCALLTYPE GetLocaleName(UINT32 at, UINT32 *n, WCHAR const **l) override { *l = L"en-us"; *n = length - at; return S_OK; } HRESULT STDMETHODCALLTYPE GetNumberSubstitution(UINT32 at, UINT32 *n, IDWriteNumberSubstitution **s) override { *s = nullptr; *n = length - at; return S_OK; }
};
static IDWriteFontFallback1 *fallback; static IDWriteFontCollection2 *fonts;
static void ask(const char *what, const wchar_t *text, UINT32 from, UINT32 length, const wchar_t *family, const Axis *v, UINT32 n, bool collection = true)
{
    Text source(text); UINT32 mapped = 77; FLOAT scale = 7; IDWriteFontFace5 *face = reinterpret_cast<IDWriteFontFace5 *>(1); HRESULT hr = fallback->MapCharacters(text ? &source : nullptr, from, length, collection ? fonts : nullptr, family, v, n, &mapped, &scale, &face);
    printf("%s: %08lx, %u characters, scale %s", what, hr, mapped, scale == 1 ? "1" : scale > 0 ? "other" : "0"); if (!face) { printf(", no face\n"); return; } if (reinterpret_cast<ULONG_PTR>(face) == 1) { printf(", face untouched\n"); return; }
    IDWriteFontFace3 *three = face; printf(", weight %d, %s, width %d\n", three->GetWeight(), three->GetStyle() ? "slanted" : "upright", three->GetStretch()); face->Release();
}
int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0); IDWriteFactory6 *factory = nullptr; HRESULT hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory6), reinterpret_cast<IUnknown **>(&factory)); if (FAILED(hr)) { printf("no factory %08lx\n", hr); return 1; }
    hr = factory->GetSystemFontCollection(FALSE, DWRITE_FONT_FAMILY_MODEL_TYPOGRAPHIC, &fonts); printf("fonts %08lx\n", hr); const wchar_t *family = L"Arial"; UINT32 at; BOOL is = FALSE; fonts->FindFamilyName(L"Open Sans", &at, &is); if (is) family = L"Open Sans"; // with its four real faces
    IDWriteFontFallback *old = nullptr; factory->GetSystemFontFallback(&old); hr = old->QueryInterface(__uuidof(IDWriteFontFallback1), reinterpret_cast<void **>(&fallback)); printf("fallback %08lx\n", hr);
    const Axis bold[] = { { TAG('w','g','h','t'), 700 } }, italic[] = { { TAG('i','t','a','l'), 1 } }, slanted[] = { { TAG('s','l','n','t'), -20 } }, odd[] = { { TAG('a','b','c','d'), 5 } };
    const Axis plain[] = { { TAG('o','p','s','z'), 12 }, { TAG('w','g','h','t'), 400 }, { TAG('w','d','t','h'), 100 }, { TAG('s','l','n','t'), 0 }, { TAG('i','t','a','l'), 0 } }, both[] = { { TAG('o','p','s','z'), 12 }, { TAG('w','g','h','t'), 700 }, { TAG('w','d','t','h'), 100 }, { TAG('s','l','n','t'), -20 }, { TAG('i','t','a','l'), 1 } };
    ask("nothing", L"Hamburg", 0, 7, family, nullptr, 0); ask("plain", L"Hamburg", 0, 7, family, plain, 5); ask("bold", L"Hamburg", 0, 7, family, bold, 1); ask("italic", L"Hamburg", 0, 7, family, italic, 1); ask("slanted", L"Hamburg", 0, 7, family, slanted, 1); ask("both", L"Hamburg", 0, 7, family, both, 5); ask("odd", L"Hamburg", 0, 7, family, odd, 1);
    ask("a part", L"Hamburg", 2, 3, family, plain, 5); ask("no text", L"Hamburg", 2, 0, family, plain, 5); ask("no family", L"Hamburg", 0, 7, nullptr, plain, 5); ask("unknown family", L"Hamburg", 0, 7, L"No Such Font", plain, 5); ask("no collection", L"Hamburg", 0, 7, family, bold, 1, false);
    ask("then another script", L"ab \x1200\x1201", 0, 5, family, plain, 5); ask("nobody has it", L"\xe123\xe124", 0, 2, family, plain, 5); ask("no source", nullptr, 0, 0, family, plain, 5);
}
