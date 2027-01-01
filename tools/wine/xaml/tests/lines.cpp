// SPDX-License-Identifier: GPL-2.0-or-later
// lines.cpp: how Windows' toolkit breaks, measures and orders text that is more than one plain run (N-927t, step 5). Each case is a piece of markup; its size and the place of every character are printed.
// The cases named "plain" do not go through the line maker: a difference there is the font's or DirectWrite's. All use DejaVu Sans, which has to be the same file on both sides. lines.exe [NAME [PICTURE.bmp]]: one case only.
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Documents.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#include <stdio.h>
#include <string>
#include <vector>
using namespace winrt; using namespace winrt::Windows::UI::Xaml; using namespace winrt::Windows::UI::Xaml::Controls; using namespace winrt::Windows::UI::Xaml::Documents;
static void pump(int ms) { for (DWORD end = GetTickCount() + ms; int(end - GetTickCount()) > 0;) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(5); } }
static const int W = 420, H = 260; static double scale = 1;
static int S(int n) { return int(n * scale + 0.5); }
static DWORD look(HWND window, const wchar_t *file)
{
    BITMAPINFO bi = {}; int w = S(W), h = S(H); bi.bmiHeader = { sizeof(bi.bmiHeader), w, -h, 1, 32 }; void *bits = nullptr; HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen); HBITMAP map = CreateDIBSection(dc, &bi, 0, &bits, nullptr, 0);
    POINT o = {}; ClientToScreen(window, &o); SelectObject(dc, map); BitBlt(dc, 0, 0, w, h, screen, o.x, o.y, SRCCOPY); GdiFlush(); DWORD corner = static_cast<DWORD *>(bits)[(h - 3) * w + w - 3] & 0xffffff;
    if (file) if (FILE *f = _wfopen(file, L"wb")) { BITMAPFILEHEADER head = { 0x4d42, DWORD(54 + w * h * 4), 0, 0, 54 }; fwrite(&head, 14, 1, f); fwrite(&bi.bmiHeader, 40, 1, f); fwrite(bits, w * h, 4, f); fclose(f); }
    DeleteDC(dc); DeleteObject(map); ReleaseDC(nullptr, screen); return corner;
}
#define T(more, inside) L"<TextBlock FontFamily='DejaVu Sans' FontSize='16' UseLayoutRounding='False' " more L">" inside L"</TextBlock>"
#define R(more, inside) L"<RichTextBlock FontFamily='DejaVu Sans' FontSize='16' UseLayoutRounding='False' " more L"><Paragraph>" inside L"</Paragraph></RichTextBlock>"
#define HEB L"&#x5E9;&#x5DC;&#x5D5;&#x5DD; &#x5E2;&#x5D5;&#x5DC;&#x5DD;"
#define ARA L"&#x645;&#x631;&#x62D;&#x628;&#x627; &#x628;&#x643;"
#define WORDS L"The quick <Bold>brown fox</Bold> jumps over the lazy dog near the river bank."
struct Case { const char *name; const wchar_t *markup; };
static const Case cases[] = {
    { "plain", T(L"", L"The quick brown fox") }, { "plain wrap", T(L"Width='200' TextWrapping='Wrap'", L"The quick brown fox jumps over the lazy dog near the river bank.") }, { "plain bold", T(L"FontWeight='Bold'", L"brown fox") },
    { "runs", T(L"", L"The quick <Bold>brown fox</Bold> jumps") }, { "split word", T(L"", L"<Run Text='AVA'/><Run Text='TAR fi'/><Run Text='le'/>") }, { "wrap", T(L"Width='200' TextWrapping='Wrap'", WORDS) },
    { "wrap break in a word", T(L"Width='100' TextWrapping='Wrap'", L"An <Bold>incomprehensibilities</Bold> example") }, { "wrap whole words", T(L"Width='100' TextWrapping='WrapWholeWords'", L"An <Bold>incomprehensibilities</Bold> example") },
    { "one very narrow", T(L"Width='5' TextWrapping='Wrap'", L"<Bold>ab</Bold>c") }, { "spaces at the wrap", T(L"Width='100' TextWrapping='Wrap'", L"<Run Text='one two      '/><Run Text='    three '/><LineBreak/><Run Text='four  '/>") },
    { "spaces to the end", T(L"", L"<Run Text='  a'/><Run Text='b   '/>") }, { "line breaks", T(L"", L"a<LineBreak/><LineBreak/>b<LineBreak/>") }, { "empty", T(L"", L"<Run Text=''/><Run Text=''/>") }, { "tabs", T(L"", L"<Run Text='a&#9;b'/><Run Text='&#9;&#9;c'/>") }, { "tab wrap", T(L"Width='100' TextWrapping='Wrap'", L"<Run Text='abcdefgh&#9;b'/><Run Text='&#9;c'/>") },
    { "two sizes", T(L"Width='200' TextWrapping='Wrap'", L"small <Run FontSize='30'>large</Run> small again and again <Run FontSize='8'>tiny</Run>") }, { "right", T(L"Width='200' TextWrapping='Wrap' TextAlignment='Right'", WORDS) }, { "center", T(L"Width='200' TextWrapping='Wrap' TextAlignment='Center'", WORDS) },
    { "justify", T(L"Width='200' TextWrapping='Wrap' TextAlignment='Justify'", WORDS) }, { "justify and break", T(L"Width='200' TextWrapping='Wrap' TextAlignment='Justify'", L"The quick <Bold>brown</Bold> fox jumps over<LineBreak/>the lazy dog and the cat") }, { "justify one word", T(L"Width='150' TextWrapping='Wrap' TextAlignment='Justify'", L"extra<Bold>ordinary</Bold> incomprehensible") },
    { "trim character", T(L"Width='150' TextTrimming='CharacterEllipsis'", WORDS) }, { "trim word", T(L"Width='150' TextTrimming='WordEllipsis'", WORDS) }, { "trim clip", T(L"Width='150' TextTrimming='Clip'", WORDS) }, { "trim after wrap", T(L"Width='150' TextWrapping='Wrap' MaxLines='2' TextTrimming='WordEllipsis'", WORDS) }, { "trim small", T(L"Width='10' TextTrimming='CharacterEllipsis'", WORDS) }, { "trim first word", T(L"Width='60' TextTrimming='WordEllipsis'", L"<Bold>incom</Bold>prehensible words") },
    { "spaced", T(L"CharacterSpacing='200'", L"spaced <Bold>out</Bold> far") }, { "spaced wrap", T(L"Width='100' TextWrapping='Wrap' CharacterSpacing='100'", L"spaced out far away") }, { "spaced closer", T(L"CharacterSpacing='-100'", L"closer <Bold>in</Bold>") },
    { "line height", T(L"Width='200' TextWrapping='Wrap' LineHeight='40' LineStackingStrategy='BlockLineHeight'", WORDS) }, { "tight bounds", T(L"Width='200' TextWrapping='Wrap' TextLineBounds='Tight'", WORDS) }, { "optical", T(L"Width='200' TextWrapping='Wrap' OpticalMarginAlignment='TrimSideBearings'", WORDS) },
    { "underline", T(L"", L"no <Underline>under <Bold>line</Bold> here</Underline> no") }, { "link", T(L"Width='200' TextWrapping='Wrap'", L"Read the <Hyperlink NavigateUri='https://example.invalid/'>terms of service</Hyperlink> first.") }, { "struck", T(L"TextDecorations='Strikethrough'", L"struck <Run FontSize='24'>out</Run>") },
    { "hyphen", T(L"Width='100' TextWrapping='Wrap'", L"well<Bold>-known</Bold>-fact and/or this") }, { "soft hyphen", T(L"Width='80' TextWrapping='Wrap'", L"<Run Text='extra&#xAD;'/><Run Text='ordinary'/>") }, { "no-break space", T(L"Width='100' TextWrapping='Wrap'", L"<Run Text='one two&#xA0;'/><Run Text='three'/>") },
    { "hebrew", T(L"", HEB L"<Run Text=' abc'/>") }, { "hebrew in english", T(L"", L"<Run Text='ab '/>" HEB L"<Run Text=' 123 cd'/>") }, { "hebrew wrap", T(L"Width='90' TextWrapping='Wrap'", L"<Run Text='ab '/>" HEB L" " HEB L"<Run Text=' cd'/>") }, { "right to left", T(L"Width='150' FlowDirection='RightToLeft' TextWrapping='Wrap'", HEB L"<Run Text=' abc 12 '/>" HEB) }, { "arabic", T(L"", ARA L"<Run Text=' ok'/>") }, { "reading order", T(L"Width='200' TextReadingOrder='DetectFromContent'", HEB L"<Run Text=' abc'/>") }, { "align from content", T(L"Width='200' TextAlignment='DetectFromContent' TextReadingOrder='UseFlowDirection'", HEB L"<Run Text=' abc'/>") }, { "trim hebrew", T(L"Width='60' FlowDirection='RightToLeft' TextTrimming='CharacterEllipsis'", HEB L"<Run Text=' abc'/>" HEB) },
    { "hebrew lines", T(L"Width='100' TextWrapping='Wrap' TextReadingOrder='UseFlowDirection'", L"<Run Text=''/>" HEB L" " HEB L" " HEB) }, { "hebrew lines right", T(L"Width='100' TextWrapping='Wrap' TextAlignment='Right' TextReadingOrder='UseFlowDirection'", L"<Run Text=''/>" HEB L" " HEB L" " HEB) }, { "hebrew wrap right", T(L"Width='90' TextWrapping='Wrap' TextAlignment='Right'", L"<Run Text='ab '/>" HEB L" " HEB L" " HEB L"<Run Text=' cd'/>") },
    { "hebrew ends", T(L"Width='100' TextAlignment='Right'", L"<Run Text='ab '/>&#x5E9;&#x5DC; <Run Text='&#x5DC;  '/>") }, { "hebrew before english at the wrap", T(L"Width='90' TextWrapping='Wrap' TextAlignment='Right'", L"<Run Text='ab '/>&#x5E9;&#x5DC;<Run Text=' english words'/>") }, { "english in hebrew at the wrap", T(L"Width='90' TextWrapping='Wrap' FlowDirection='RightToLeft'", HEB L"<Run Text=' abc def '/>" HEB) }, { "english lines in hebrew", T(L"Width='60' TextWrapping='Wrap' FlowDirection='RightToLeft'", L"<Run Text=''/>&#x5E9; abc def ghij klm") }, { "hebrew justified", T(L"Width='100' TextWrapping='Wrap' TextAlignment='Justify' FlowDirection='RightToLeft'", L"<Run Text=''/>" HEB L" &#x5E9;&#x5DC; " HEB L" ab cd") },
    { "tab at the end", T(L"Width='200' TextAlignment='Right'", L"<Run Text='a'/><Run Text='b&#9; '/>") }, { "justify with a tab", T(L"Width='150' TextWrapping='Wrap' TextAlignment='Justify'", L"<Run Text='a b&#9;c d e'/><Run Text='f and the rest of it'/>") }, { "spaces wider than the line", T(L"Width='60' TextWrapping='Wrap' TextAlignment='Right'", L"<Run Text='a                    '/><Run Text='b'/>") },
    { "emoji pair", T(L"", L"<Run Text='a&#x1D400;'/><Run Text='b'/>") }, { "accents", T(L"", L"<Run Text='e&#x301;a'/><Run Text='&#x308;o'/>") }, { "small caps", T(L"Typography.Capitals='SmallCaps' Typography.StandardLigatures='False'", L"<Run Text='file'/><Run Text=' fi'/>") },
    { "rich", R(L"Width='200'", WORDS) }, { "rich indent", R(L"Width='200' TextIndent='24'", WORDS) }, { "rich object", R(L"Width='200'", L"before <InlineUIContainer><Border Width='30' Height='40' Background='Red'/></InlineUIContainer> and some words after it") }, { "rich objects", R(L"Width='100'", L"<InlineUIContainer><Border Width='70' Height='10' Background='Red'/></InlineUIContainer><InlineUIContainer><Border Width='70' Height='20' Background='Blue'/></InlineUIContainer>x") }, { "rich lines", R(L"Width='200' MaxLines='2' TextTrimming='CharacterEllipsis'", WORDS) }, { "rich hebrew", R(L"Width='200'", L"ab " HEB L" cd") },
};
template<class Text> static void places(Text const &t)
{
    auto start = t.ContentStart(); int last = t.ContentEnd().Offset() - start.Offset(); float y = -1e9f, h = 0;
    for (int i = 0; i <= last; i++) { auto p = start.GetPositionAtOffset(i, LogicalDirection::Forward); if (!p) continue; auto r = p.GetCharacterRect(LogicalDirection::Forward); if (r.Y != y || r.Height != h) { printf("\n  %.2f+%.2f:", r.Y + 0.0, r.Height); y = r.Y; h = r.Height; } printf(" %.2f", r.X + 0.0); if (r.Width) printf("(%.2f)", r.Width); }
    printf("\n");
}
int wmain(int argc, wchar_t **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); init_apartment(apartment_type::single_threaded); auto manager = Hosting::WindowsXamlManager::InitializeForCurrentThread();
    WNDCLASSW wc = {}; wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"lines"; RegisterClassW(&wc);
    HWND window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"lines", L"lines", WS_POPUP, 40, 40, W, H, nullptr, nullptr, nullptr, nullptr);
    Hosting::DesktopWindowXamlSource source; auto native = source.as<IDesktopWindowXamlSourceNative>(); check_hresult(native->AttachToWindow(window)); HWND island = nullptr; native->get_WindowHandle(&island); scale = GetDpiForWindow(window) / 96.0; SetWindowPos(window, nullptr, 0, 0, S(W), S(H), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); SetWindowPos(island, nullptr, 0, 0, S(W), S(H), SWP_SHOWWINDOW | SWP_NOACTIVATE);
    Canvas page; page.Background(Media::SolidColorBrush(Windows::UI::Color{ 255, 255, 255, 255 })); page.RequestedTheme(ElementTheme::Light); source.Content(page); ShowWindow(window, SW_SHOWNOACTIVATE);
    bool loaded = false; page.Loaded([&](auto &&, auto &&) { loaded = true; });
    { TextBlock early; early.Text(L"early"); page.Children().Append(early); page.UpdateLayout(); printf("before the first frame: laid out %d, loaded %d\n", early.ActualWidth() > 0, loaded); }
    for (int i = 0; i < 100 && (!loaded || look(window, nullptr) != 0xffffff); i++) pump(100);
    for (auto const &c : cases) {
        if (argc > 1 && std::wstring(argv[1]) != to_hstring(c.name)) continue;
        printf("%s\n", c.name);
        try {
            std::wstring markup = c.markup; markup.insert(markup.find(L' '), L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"); auto e = Markup::XamlReader::Load(markup).as<FrameworkElement>();
            Canvas::SetLeft(e, 20); Canvas::SetTop(e, 20); page.Children().Clear(); page.Children().Append(e); page.UpdateLayout(); printf("  %.2f x %.2f", e.ActualWidth(), e.ActualHeight());
            if (auto t = e.try_as<TextBlock>()) { printf(", base %.2f, trimmed %d", t.BaselineOffset(), t.IsTextTrimmed()); if (strncmp(c.name, "plain", 5)) places(t); else printf("\n"); }
            if (auto t = e.try_as<RichTextBlock>()) { printf(", base %.2f, trimmed %d", t.BaselineOffset(), t.IsTextTrimmed()); places(t); int from = t.ContentStart().Offset(); for (float y : { 5.f, 25.f, 45.f }) { printf("  at %g:", y); for (float x = -5; x < 215; x += 11) { auto p = t.GetPositionFromPoint({ x, y }); if (p) printf(" %d%c", p.Offset() - from, p.LogicalDirection() == LogicalDirection::Forward ? 'f' : 'b'); else printf(" -"); } printf("\n"); } }
        } catch (hresult_error const &e) { printf("  error %08x\n", int(e.code())); }
        if (argc > 2) { pump(600); look(window, argv[2]); }
    }
    source.Close(); DestroyWindow(window); TerminateProcess(GetCurrentProcess(), 0);
}
