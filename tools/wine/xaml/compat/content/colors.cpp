// SPDX-License-Identifier: MIT
// colors.cpp: the classes of Windows.UI.Xaml.dll that are not called Windows.UI.Xaml: ColorHelper, Colors and FontWeights (N-927t, step 5). Not open at Microsoft's; made from the public
// reference and from what Windows answers (tests/colors.windows).
#include "parts.h"

MIDL_INTERFACE("b3b579d5-1ba9-48eb-9dad-c095e8c23ba3") INisseFontWeights : public IInspectable
{
#define ONE(Name) virtual HRESULT STDMETHODCALLTYPE get_##Name(ABI::Windows::UI::Text::FontWeight *value) = 0;
    ONE(Black) ONE(Bold) ONE(ExtraBlack) ONE(ExtraBold) ONE(ExtraLight) ONE(Light) ONE(Medium) ONE(Normal) ONE(SemiBold) ONE(SemiLight) ONE(Thin)
#undef ONE
};
#ifdef __CRT_UUID_DECL
__CRT_UUID_DECL(INisseFontWeights, 0xb3b579d5, 0x1ba9, 0x48eb, 0x9d, 0xad, 0xc0, 0x95, 0xe8, 0xc2, 0x3b, 0xa3)
#endif

namespace nisse {
namespace {
namespace ui = ABI::Windows::UI;
#define UNNAMED IFACEMETHODIMP GetRuntimeClassName(HSTRING *name) override { *name = nullptr; return S_OK; } // as on Windows
class ColorHelper : public wrl::ActivationFactory<ui::IColorHelperStatics, ui::IColorHelperStatics2> {
public:
    UNNAMED
    IFACEMETHODIMP FromArgb(BYTE a, BYTE r, BYTE g, BYTE b, ui::Color *value) override { *value = { a, r, g, b }; return S_OK; }
    IFACEMETHODIMP ToDisplayName(ui::Color, HSTRING *name) override { *name = nullptr; return S_OK; } // no names yet: nothing to read out is better than a program that ends
};
class Colors : public wrl::ActivationFactory<ui::IColorsStatics> {
public:
    UNNAMED
#define ONE(Name, argb) IFACEMETHODIMP get_##Name(ui::Color *value) override { *value = { BYTE(argb >> 24), BYTE(argb >> 16), BYTE(argb >> 8), BYTE(argb) }; return S_OK; }
    ONE(AliceBlue, 0xFFF0F8FF) ONE(AntiqueWhite, 0xFFFAEBD7) ONE(Aqua, 0xFF00FFFF) ONE(Aquamarine, 0xFF7FFFD4) ONE(Azure, 0xFFF0FFFF) ONE(Beige, 0xFFF5F5DC) ONE(Bisque, 0xFFFFE4C4)
    ONE(Black, 0xFF000000) ONE(BlanchedAlmond, 0xFFFFEBCD) ONE(Blue, 0xFF0000FF) ONE(BlueViolet, 0xFF8A2BE2) ONE(Brown, 0xFFA52A2A) ONE(BurlyWood, 0xFFDEB887)
    ONE(CadetBlue, 0xFF5F9EA0) ONE(Chartreuse, 0xFF7FFF00) ONE(Chocolate, 0xFFD2691E) ONE(Coral, 0xFFFF7F50) ONE(CornflowerBlue, 0xFF6495ED) ONE(Cornsilk, 0xFFFFF8DC)
    ONE(Crimson, 0xFFDC143C) ONE(Cyan, 0xFF00FFFF) ONE(DarkBlue, 0xFF00008B) ONE(DarkCyan, 0xFF008B8B) ONE(DarkGoldenrod, 0xFFB8860B) ONE(DarkGray, 0xFFA9A9A9)
    ONE(DarkGreen, 0xFF006400) ONE(DarkKhaki, 0xFFBDB76B) ONE(DarkMagenta, 0xFF8B008B) ONE(DarkOliveGreen, 0xFF556B2F) ONE(DarkOrange, 0xFFFF8C00) ONE(DarkOrchid, 0xFF9932CC)
    ONE(DarkRed, 0xFF8B0000) ONE(DarkSalmon, 0xFFE9967A) ONE(DarkSeaGreen, 0xFF8FBC8F) ONE(DarkSlateBlue, 0xFF483D8B) ONE(DarkSlateGray, 0xFF2F4F4F) ONE(DarkTurquoise, 0xFF00CED1)
    ONE(DarkViolet, 0xFF9400D3) ONE(DeepPink, 0xFFFF1493) ONE(DeepSkyBlue, 0xFF00BFFF) ONE(DimGray, 0xFF696969) ONE(DodgerBlue, 0xFF1E90FF) ONE(Firebrick, 0xFFB22222)
    ONE(FloralWhite, 0xFFFFFAF0) ONE(ForestGreen, 0xFF228B22) ONE(Fuchsia, 0xFFFF00FF) ONE(Gainsboro, 0xFFDCDCDC) ONE(GhostWhite, 0xFFF8F8FF) ONE(Gold, 0xFFFFD700)
    ONE(Goldenrod, 0xFFDAA520) ONE(Gray, 0xFF808080) ONE(Green, 0xFF008000) ONE(GreenYellow, 0xFFADFF2F) ONE(Honeydew, 0xFFF0FFF0) ONE(HotPink, 0xFFFF69B4)
    ONE(IndianRed, 0xFFCD5C5C) ONE(Indigo, 0xFF4B0082) ONE(Ivory, 0xFFFFFFF0) ONE(Khaki, 0xFFF0E68C) ONE(Lavender, 0xFFE6E6FA) ONE(LavenderBlush, 0xFFFFF0F5)
    ONE(LawnGreen, 0xFF7CFC00) ONE(LemonChiffon, 0xFFFFFACD) ONE(LightBlue, 0xFFADD8E6) ONE(LightCoral, 0xFFF08080) ONE(LightCyan, 0xFFE0FFFF) ONE(LightGoldenrodYellow, 0xFFFAFAD2)
    ONE(LightGreen, 0xFF90EE90) ONE(LightGray, 0xFFD3D3D3) ONE(LightPink, 0xFFFFB6C1) ONE(LightSalmon, 0xFFFFA07A) ONE(LightSeaGreen, 0xFF20B2AA) ONE(LightSkyBlue, 0xFF87CEFA)
    ONE(LightSlateGray, 0xFF778899) ONE(LightSteelBlue, 0xFFB0C4DE) ONE(LightYellow, 0xFFFFFFE0) ONE(Lime, 0xFF00FF00) ONE(LimeGreen, 0xFF32CD32) ONE(Linen, 0xFFFAF0E6)
    ONE(Magenta, 0xFFFF00FF) ONE(Maroon, 0xFF800000) ONE(MediumAquamarine, 0xFF66CDAA) ONE(MediumBlue, 0xFF0000CD) ONE(MediumOrchid, 0xFFBA55D3) ONE(MediumPurple, 0xFF9370DB)
    ONE(MediumSeaGreen, 0xFF3CB371) ONE(MediumSlateBlue, 0xFF7B68EE) ONE(MediumSpringGreen, 0xFF00FA9A) ONE(MediumTurquoise, 0xFF48D1CC) ONE(MediumVioletRed, 0xFFC71585)
    ONE(MidnightBlue, 0xFF191970) ONE(MintCream, 0xFFF5FFFA) ONE(MistyRose, 0xFFFFE4E1) ONE(Moccasin, 0xFFFFE4B5) ONE(NavajoWhite, 0xFFFFDEAD) ONE(Navy, 0xFF000080)
    ONE(OldLace, 0xFFFDF5E6) ONE(Olive, 0xFF808000) ONE(OliveDrab, 0xFF6B8E23) ONE(Orange, 0xFFFFA500) ONE(OrangeRed, 0xFFFF4500) ONE(Orchid, 0xFFDA70D6)
    ONE(PaleGoldenrod, 0xFFEEE8AA) ONE(PaleGreen, 0xFF98FB98) ONE(PaleTurquoise, 0xFFAFEEEE) ONE(PaleVioletRed, 0xFFDB7093) ONE(PapayaWhip, 0xFFFFEFD5) ONE(PeachPuff, 0xFFFFDAB9)
    ONE(Peru, 0xFFCD853F) ONE(Pink, 0xFFFFC0CB) ONE(Plum, 0xFFDDA0DD) ONE(PowderBlue, 0xFFB0E0E6) ONE(Purple, 0xFF800080) ONE(Red, 0xFFFF0000) ONE(RosyBrown, 0xFFBC8F8F)
    ONE(RoyalBlue, 0xFF4169E1) ONE(SaddleBrown, 0xFF8B4513) ONE(Salmon, 0xFFFA8072) ONE(SandyBrown, 0xFFF4A460) ONE(SeaGreen, 0xFF2E8B57) ONE(SeaShell, 0xFFFFF5EE)
    ONE(Sienna, 0xFFA0522D) ONE(Silver, 0xFFC0C0C0) ONE(SkyBlue, 0xFF87CEEB) ONE(SlateBlue, 0xFF6A5ACD) ONE(SlateGray, 0xFF708090) ONE(Snow, 0xFFFFFAFA) ONE(SpringGreen, 0xFF00FF7F)
    ONE(SteelBlue, 0xFF4682B4) ONE(Tan, 0xFFD2B48C) ONE(Teal, 0xFF008080) ONE(Thistle, 0xFFD8BFD8) ONE(Tomato, 0xFFFF6347) ONE(Transparent, 0x00FFFFFF) ONE(Turquoise, 0xFF40E0D0)
    ONE(Violet, 0xFFEE82EE) ONE(Wheat, 0xFFF5DEB3) ONE(White, 0xFFFFFFFF) ONE(WhiteSmoke, 0xFFF5F5F5) ONE(Yellow, 0xFFFFFF00) ONE(YellowGreen, 0xFF9ACD32)
#undef ONE
};
class FontWeights : public wrl::ActivationFactory<INisseFontWeights> {
public:
    UNNAMED
#define ONE(Name, weight) IFACEMETHODIMP get_##Name(ui::Text::FontWeight *value) override { value->Weight = weight; return S_OK; }
    ONE(Black, 900) ONE(Bold, 700) ONE(ExtraBlack, 950) ONE(ExtraBold, 800) ONE(ExtraLight, 200) ONE(Light, 300) ONE(Medium, 500) ONE(Normal, 400) ONE(SemiBold, 600) ONE(SemiLight, 350) ONE(Thin, 100)
#undef ONE
};
}
}

// register.py reads these names: what the library answers to beside the toolkit's own classes
extern "C" HRESULT WINAPI NisseOtherFactory(HSTRING name, IActivationFactory **out)
{
    const wchar_t *text = WindowsGetStringRawBuffer(name, nullptr); *out = nullptr;
    if (!wcscmp(text, L"Windows.UI.ColorHelper")) return nisse::Give<nisse::ColorHelper>(out);
    if (!wcscmp(text, L"Windows.UI.Colors")) return nisse::Give<nisse::Colors>(out);
    if (!wcscmp(text, L"Windows.UI.Text.FontWeights")) return nisse::Give<nisse::FontWeights>(out);
    return CLASS_E_CLASSNOTAVAILABLE;
}
