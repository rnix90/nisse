// SPDX-License-Identifier: LGPL-2.1-or-later
// matchfonts.cpp: the fonts of a family, best match first, asked for by weight, width and slope or by axes (N-927t). WinUI takes the first one.
// Build: x86_64-w64-mingw32-g++ -static matchfonts.cpp -o matchfonts.exe -ldwrite
#include <windows.h>
#include <dwrite_3.h>
#include <stdio.h>
#include <initializer_list>
#define TAG(a, b, c, d) static_cast<DWRITE_FONT_AXIS_TAG>(DWRITE_MAKE_OPENTYPE_TAG(a, b, c, d))
typedef DWRITE_FONT_AXIS_VALUE Axis;
static void first(const char *what, HRESULT hr, IDWriteFontList *list)
{
    printf("%s: %08lx", what, hr); if (!list) { printf(", no list\n"); return; } UINT32 n = list->GetFontCount(); IDWriteFont *font = nullptr; HRESULT got = list->GetFont(0, &font); printf(", %s, first %08lx", n ? "some" : "none", got);
    if (font) { printf(" weight %d, %s, width %d, %s", font->GetWeight(), font->GetStyle() ? "slanted" : "upright", font->GetStretch(), font->GetSimulations() ? "simulated" : "real"); font->Release(); } printf("\n"); list->Release();
}
int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0); IDWriteFactory6 *factory = nullptr; HRESULT hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory6), reinterpret_cast<IUnknown **>(&factory)); if (FAILED(hr)) { printf("no factory %08lx\n", hr); return 1; }
    for (int kind = 0; kind < 2; kind++) {
        IDWriteFontCollection2 *fonts = nullptr; hr = factory->GetSystemFontCollection(FALSE, kind ? DWRITE_FONT_FAMILY_MODEL_TYPOGRAPHIC : DWRITE_FONT_FAMILY_MODEL_WEIGHT_STRETCH_STYLE, &fonts); printf("%s %08lx\n", kind ? "by design" : "by weight, width and slope", hr);
        const wchar_t *name = L"Arial"; UINT32 at = 0; BOOL is = FALSE; fonts->FindFamilyName(L"Open Sans", &at, &is); if (is) name = L"Open Sans"; else fonts->FindFamilyName(name, &at, &is); // with its four real faces
        IDWriteFontFamily *family = nullptr; static_cast<IDWriteFontCollection *>(fonts)->GetFontFamily(at, &family); IDWriteFontFamily2 *two = nullptr; family->QueryInterface(__uuidof(IDWriteFontFamily2), reinterpret_cast<void **>(&two));
        for (int weight : { 400, 700 }) for (int style : { 0, 2, 1 }) {
            char what[60]; IDWriteFontList *list = nullptr; IDWriteFontList2 *list2 = nullptr; sprintf(what, " %d %d", weight, style); hr = family->GetMatchingFonts(static_cast<DWRITE_FONT_WEIGHT>(weight), DWRITE_FONT_STRETCH_NORMAL, static_cast<DWRITE_FONT_STYLE>(style), &list); first(what, hr, list);
            const Axis v[] = { { TAG('w','g','h','t'), float(weight) }, { TAG('w','d','t','h'), 100 }, { TAG('i','t','a','l'), style == 2 ? 1.f : 0.f }, { TAG('s','l','n','t'), style ? -20.f : 0.f }, { TAG('o','p','s','z'), 12 } }; hr = two->GetMatchingFonts(v, 5, &list2); strcat(what, " axes"); first(what, hr, list2);
            list2 = nullptr; hr = fonts->GetMatchingFonts(name, v, 5, &list2); strcat(what, " by name"); first(what, hr, list2);
        }
        IDWriteFontList2 *list = nullptr; hr = two->GetMatchingFonts(nullptr, 0, &list); first(" no axes", hr, list); list = nullptr; hr = fonts->GetMatchingFonts(L"No Such Font", nullptr, 0, &list); first(" no such family", hr, list);
        two->Release(); family->Release(); fonts->Release();
    }
}
