// SPDX-License-Identifier: LGPL-2.1-or-later
// axes.cpp: a part of a text set bolder, narrower or slanted by the axes of its font (patch 0077, N-927t). Widths are compared with those of the older calls, so any Arial will do.
// Build: x86_64-w64-mingw32-g++ -municode -static axes.cpp -o axes.exe -ldwrite
#include <windows.h>
#include <dwrite_3.h>
#include <stdio.h>
#define TAG(a, b, c, d) static_cast<DWRITE_FONT_AXIS_TAG>(DWRITE_MAKE_OPENTYPE_TAG(a, b, c, d))
typedef DWRITE_FONT_AXIS_VALUE Axis;
static IDWriteFactory6 *factory; static IDWriteFontCollection2 *fonts;
static const wchar_t *family = L"Arial"; // with its four real faces; Wine's own Arial has one, so there it is Open Sans
static const wchar_t words[] = L"Hamburgefonts Hamburgefonts";
static IDWriteTextLayout4 *layout(bool typographic)
{
    IDWriteTextFormat *format = nullptr; IDWriteTextLayout *one = nullptr; IDWriteTextLayout4 *four = nullptr;
    static_cast<IDWriteFactory *>(factory)->CreateTextFormat(family, typographic ? fonts : nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 40, L"en-us", &format);
    factory->CreateTextLayout(words, wcslen(words), format, 4000, 400, &one); one->QueryInterface(__uuidof(IDWriteTextLayout4), reinterpret_cast<void **>(&four)); return four;
}
static float width(IDWriteTextLayout *l) { DWRITE_TEXT_METRICS m = {}; l->GetMetrics(&m); return m.width; }
static float usual(bool typographic, int weight, int style)
{
    IDWriteTextLayout4 *l = layout(typographic); DWRITE_TEXT_RANGE all = { 0, 1000 }; l->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(weight), all); l->SetFontStyle(static_cast<DWRITE_FONT_STYLE>(style), all); float w = width(l); l->Release(); return w;
}
static void state(IDWriteTextLayout4 *l, UINT32 at)
{
    DWRITE_FONT_WEIGHT weight = {}; DWRITE_FONT_STYLE style = {}; DWRITE_FONT_STRETCH stretch = {}; DWRITE_TEXT_RANGE r = { 7, 7 }; Axis v[8] = {}; IDWriteTextLayout *old = l; old->GetFontWeight(at, &weight); old->GetFontStyle(at, &style); old->GetFontStretch(at, &stretch);
    UINT32 n = l->GetFontAxisValueCount(at); HRESULT hr = l->GetFontAxisValues(at, v, 8, &r); printf("   at %u: weight %d style %d stretch %d, %u axes %08lx [%u %u]", at, weight, style, stretch, n, hr, r.startPosition, r.length);
    for (UINT32 i = 0; i < n && i < 8; i++) printf(" %.4s=%g", reinterpret_cast<char *>(&v[i].axisTag), v[i].value); printf("\n");
}
static void drawn(IDWriteTextLayout4 *l, UINT32 at, const char *what)
{
    // the face the text is really drawn with
    struct Draw : IDWriteTextRenderer {
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override { bool is = iid == __uuidof(IUnknown) || iid == __uuidof(IDWritePixelSnapping) || iid == __uuidof(IDWriteTextRenderer); *out = is ? this : nullptr; return is ? S_OK : E_NOINTERFACE; } ULONG STDMETHODCALLTYPE AddRef() override { return 2; } ULONG STDMETHODCALLTYPE Release() override { return 1; }
        HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void *, BOOL *v) override { *v = TRUE; return S_OK; } HRESULT STDMETHODCALLTYPE GetCurrentTransform(void *, DWRITE_MATRIX *m) override { *m = { 1, 0, 0, 1, 0, 0 }; return S_OK; }
        HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void *, FLOAT *v) override { *v = 1; return S_OK; }
        HRESULT STDMETHODCALLTYPE DrawGlyphRun(void *, FLOAT, FLOAT, DWRITE_MEASURING_MODE, DWRITE_GLYPH_RUN const *run, DWRITE_GLYPH_RUN_DESCRIPTION const *d, IUnknown *) override
        {
            IDWriteFontFace3 *f = nullptr; run->fontFace->QueryInterface(__uuidof(IDWriteFontFace3), reinterpret_cast<void **>(&f)); printf(" [%u %u] weight %d %s", d->textPosition, d->stringLength, f->GetWeight(), f->GetStyle() ? "slanted" : "upright"); f->Release(); return S_OK;
        }
        HRESULT STDMETHODCALLTYPE DrawUnderline(void *, FLOAT, FLOAT, DWRITE_UNDERLINE const *, IUnknown *) override { return S_OK; } HRESULT STDMETHODCALLTYPE DrawStrikethrough(void *, FLOAT, FLOAT, DWRITE_STRIKETHROUGH const *, IUnknown *) override { return S_OK; }
        HRESULT STDMETHODCALLTYPE DrawInlineObject(void *, FLOAT, FLOAT, IDWriteInlineObject *, BOOL, BOOL, IUnknown *) override { return S_OK; }
    } d;
    printf("   %s drawn:", what); l->Draw(nullptr, &d, 0, 0); printf("\n"); (void)at;
}
static void tell(bool typographic, const char *what, const Axis *v, UINT32 n)
{
    IDWriteTextLayout4 *l = layout(typographic); DWRITE_TEXT_RANGE all = { 0, 1000 }; HRESULT hr = l->SetFontAxisValues(v, n, all); float w = width(l);
    printf(" %s: %08lx, wider than plain %d\n", what, hr, w > 1.02f * usual(typographic, 400, n == 5 ? 2 : 0)); state(l, 0); drawn(l, 0, "it is"); l->Release();
}
int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0); HRESULT hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory6), reinterpret_cast<IUnknown **>(&factory)); if (FAILED(hr)) { printf("no factory %08lx\n", hr); return 1; }
    hr = factory->GetSystemFontCollection(FALSE, DWRITE_FONT_FAMILY_MODEL_TYPOGRAPHIC, &fonts); printf("fonts %08lx\n", hr); UINT32 at; BOOL is = FALSE; fonts->FindFamilyName(L"Open Sans", &at, &is); if (is) family = L"Open Sans";
    for (int t = 0; t < 2; t++) {
        printf("%s\n", t ? "by design" : "by weight, width and slope"); bool kind = t != 0;
        const Axis bold[] = { { TAG('w','g','h','t'), 700 } }, italic[] = { { TAG('i','t','a','l'), 1 } }, slanted[] = { { TAG('s','l','n','t'), -12 } }, narrow[] = { { TAG('w','d','t','h'), 75 } };
        const Axis all[] = { { TAG('w','g','h','t'), 700 }, { TAG('w','d','t','h'), 100 }, { TAG('i','t','a','l'), 1 }, { TAG('s','l','n','t'), -20 }, { TAG('o','p','s','z'), 24 } }, strange[] = { { TAG('a','b','c','d'), 5 } };
        // "narrow" is not compared: only some Arials have one is not compared: only some Arials have one
        tell(kind, "nothing", nullptr, 0); tell(kind, "bold", bold, 1); tell(kind, "italic", italic, 1); tell(kind, "slanted", slanted, 1); { IDWriteTextLayout4 *l = layout(kind); HRESULT n = l->SetFontAxisValues(narrow, 1, { 0, 1000 }); printf(" narrow: %08lx\n", n); state(l, 0); l->Release(); }
        tell(kind, "all", all, 5); tell(kind, "strange", strange, 1);
        IDWriteTextLayout4 *l = layout(kind); hr = l->SetFontAxisValues(bold, 1, { 4, 5 }); printf(" a part: %08lx\n", hr); state(l, 0); state(l, 4); state(l, 9); drawn(l, 0, "a part is");
        hr = l->SetFontWeight(DWRITE_FONT_WEIGHT_NORMAL, { 0, 1000 }); printf(" the weight after it: %08lx\n", hr); state(l, 4); drawn(l, 0, "after it");
        hr = l->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, { 0, 1000 }); drawn(l, 0, "and slanted after it");
        hr = l->SetFontAxisValues(nullptr, 0, { 0, 1000 }); printf(" none again: %08lx\n", hr); state(l, 4); l->Release();
    }
    IDWriteTextFormat3 *format = nullptr; IDWriteTextLayout *one = nullptr; IDWriteTextLayout4 *four = nullptr; const Axis bold = { TAG('w','g','h','t'), 700 };
    hr = factory->CreateTextFormat(family, fonts, &bold, 1, 40, L"en-us", &format); printf("a format of its own: %08lx, weight %d, %u axes\n", hr, format ? format->GetFontWeight() : 0, format ? format->GetFontAxisValueCount() : 0);
    if (format) { factory->CreateTextLayout(words, wcslen(words), format, 4000, 400, &one); one->QueryInterface(__uuidof(IDWriteTextLayout4), reinterpret_cast<void **>(&four)); state(four, 0); drawn(four, 0, "its text is"); }
    printf("done\n"); return 0;
}
