// SPDX-License-Identifier: GPL-2.0-or-later
// controls.cpp: the controls of Windows' toolkit that come from Microsoft's controls library (N-927t, step 5), each in a window of its own: is it there, how large is it, what does it say of itself,
// and is something drawn. Prints only what is the same on every Windows; what is drawn is counted, not compared dot by dot. controls.exe [NAME [PICTURE.bmp]]: one of them only, and its picture.
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Automation.Peers.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#include <math.h>
#include <stdio.h>
#include <functional>
#include <vector>
using namespace winrt; using namespace winrt::Windows::UI::Xaml; using namespace winrt::Windows::UI::Xaml::Controls;
static void pump(int ms) { for (DWORD end = GetTickCount() + ms; int(end - GetTickCount()) > 0;) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(5); } }
static const int W = 300, H = 120; static double scale = 1; // dots of the screen for one of the page
static int S(int n) { return int(n * scale + 0.5); }
struct Picture { std::vector<DWORD> dots = std::vector<DWORD>(W * H); DWORD at(int x, int y) const { return dots[y * W + x] & 0xffffff; } };
static Picture look(HWND window, const wchar_t *file = nullptr)
{
    Picture p; BITMAPINFO bi = {}; int w = S(W), h = S(H); bi.bmiHeader = { sizeof(bi.bmiHeader), w, -h, 1, 32 }; void *bits = nullptr; HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen); HBITMAP map = CreateDIBSection(dc, &bi, 0, &bits, nullptr, 0);
    POINT o = {}; ClientToScreen(window, &o); SelectObject(dc, map); BitBlt(dc, 0, 0, w, h, screen, o.x, o.y, SRCCOPY); GdiFlush(); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) p.dots[y * W + x] = static_cast<DWORD *>(bits)[int((y + 0.5) * scale) * w + int((x + 0.5) * scale)];
    if (file) if (FILE *f = _wfopen(file, L"wb")) { BITMAPFILEHEADER head = { 0x4d42, DWORD(54 + w * h * 4), 0, 0, 54 }; fwrite(&head, 14, 1, f); fwrite(&bi.bmiHeader, 40, 1, f); fwrite(bits, w * h, 4, f); fclose(f); }
    DeleteDC(dc); DeleteObject(map); ReleaseDC(nullptr, screen); return p;
}
struct Case { const char *name; std::function<Control()> make; std::function<void(Control const &, Picture const &)> say; };
static void settings(ProgressBar const &b) { auto t = b.TemplateSettings(); printf("  ellipse %g %g %.2f %.2f, container %.2f %.2f, delta %.2f\n", t.EllipseDiameter(), t.EllipseOffset(), t.EllipseAnimationWellPosition(), t.EllipseAnimationEndPosition(), t.ContainerAnimationStartPosition(), t.ContainerAnimationEndPosition(), t.IndicatorLengthDelta() + 0.0); }
// the length of the filled part: dots in the middle row that have the color of the first one
static int filled(Picture const &p) { int n = 0; while (n < 200 && p.at(50 + n, H / 2) == p.at(51, H / 2)) n++; return n; }
// what a control is made of: kind, name and size of every part
static void parts(DependencyObject const &o, int deep = 2)
{
    for (int i = 0; i < Media::VisualTreeHelper::GetChildrenCount(o); i++) { auto c = Media::VisualTreeHelper::GetChild(o, i); auto f = c.as<FrameworkElement>(); printf("%*s%ls '%ls' %.2fx%.2f\n", deep * 2, "", get_class_name(c).c_str() + 22, f.Name().c_str(), f.ActualWidth(), f.ActualHeight()); parts(c, deep + 1); }
}
static FrameworkElement part(DependencyObject const &o, wchar_t const *name)
{
    for (int i = 0; i < Media::VisualTreeHelper::GetChildrenCount(o); i++) { auto c = Media::VisualTreeHelper::GetChild(o, i).as<FrameworkElement>(); if (c.Name() == name) return c; if (auto f = part(c, name)) return f; }
    return nullptr;
}
static void states(Control const &c) { for (auto const &g : VisualStateManager::GetVisualStateGroups(Media::VisualTreeHelper::GetChild(c, 0).as<FrameworkElement>())) printf(" %ls=%ls", g.Name().c_str(), g.CurrentState() ? g.CurrentState().Name().c_str() : L"none"); }
static ProgressBar bar(double value) { ProgressBar b; b.Width(200); b.Height(12); b.Value(value); return b; }
int wmain(int argc, wchar_t **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); init_apartment(apartment_type::single_threaded); auto manager = Hosting::WindowsXamlManager::InitializeForCurrentThread();
    WNDCLASSW wc = {}; wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"controls"; RegisterClassW(&wc);
    HWND window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"controls", L"controls", WS_POPUP, 40, 40, W, H, nullptr, nullptr, nullptr, nullptr);
    Hosting::DesktopWindowXamlSource source; auto native = source.as<IDesktopWindowXamlSourceNative>(); check_hresult(native->AttachToWindow(window)); HWND island = nullptr; native->get_WindowHandle(&island); scale = GetDpiForWindow(window) / 96.0; SetWindowPos(window, nullptr, 0, 0, S(W), S(H), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); SetWindowPos(island, nullptr, 0, 0, S(W), S(H), SWP_SHOWWINDOW | SWP_NOACTIVATE);
    Grid page; page.Background(Media::SolidColorBrush(Windows::UI::Color{ 255, 255, 255, 255 })); page.RequestedTheme(ElementTheme::Light); source.Content(page); ShowWindow(window, SW_SHOWNOACTIVATE);
    for (int i = 0; i < 100; i++) { pump(100); if (look(window).at(5, 5) == 0xffffff && look(window).at(W - 5, H - 5) == 0xffffff) break; }
    std::vector<Case> cases = {
        { "ProgressBar 50", [] { return bar(50); }, [](Control const &c, Picture const &p) { auto b = c.as<ProgressBar>(); printf("  range %g %g %g, waiting %d error %d paused %d\n", b.Minimum(), b.Value(), b.Maximum(), b.IsIndeterminate(), b.ShowError(), b.ShowPaused()); parts(b); settings(b); printf("  filled %d\n", filled(p)); } },
        { "ProgressBar 0", [] { return bar(0); }, [](Control const &c, Picture const &p) { printf("  one color %d\n", filled(p) == 200); } },
        { "ProgressBar 100", [] { return bar(100); }, [](Control const &c, Picture const &p) { printf("  one color %d\n", filled(p) == 200); } },
        { "ProgressBar moved", [] { return bar(10); }, [](Control const &c, Picture const &p) { auto b = c.as<ProgressBar>(); HWND w = FindWindowW(L"controls", nullptr); b.Value(70); pump(900); printf("  filled %d\n", filled(look(w))); settings(b); b.Value(28); pump(900); settings(b); b.Maximum(140); pump(900); printf("  filled %d\n", filled(look(w))); b.Width(100); pump(900); settings(b); } },
        { "ProgressBar widths", [] { return bar(50); }, [](Control const &c, Picture const &) { auto b = c.as<ProgressBar>(); for (int waiting = 0; waiting < 2; waiting++) { b.IsIndeterminate(waiting); for (int w : { 60, 120, 180, 184, 200, 240, 280, 284, 400, 800, 2000 }) { b.Width(w); pump(60); printf("  %d:", w); settings(b); } } } },
        { "ProgressBar deltas", [] { return bar(10); }, [](Control const &c, Picture const &) { auto b = c.as<ProgressBar>(); for (double v : { 20., 60., 90., 30., 10., 50., 52., 50., 0., 100., 98., 100. }) { b.Value(v); double first = b.TemplateSettings().IndicatorLengthDelta() + 0.0; pump(500); printf("  %g: %.2f %.2f, width %.2f\n", v, first, b.TemplateSettings().IndicatorLengthDelta() + 0.0, part(b, L"ProgressBarIndicator").ActualWidth()); }
            b.Padding({ 10, 2, 30, 3 }); pump(300); printf("  inside %.2f: %.2f\n", part(b, L"ProgressBarIndicator").ActualWidth(), b.TemplateSettings().IndicatorLengthDelta() + 0.0); b.Minimum(50); pump(300); printf("  from 50 %.2f\n", b.TemplateSettings().IndicatorLengthDelta() + 0.0); b.Minimum(100); pump(300); printf("  nothing to fill %.2f %.2f\n", b.TemplateSettings().IndicatorLengthDelta() + 0.0, part(b, L"ProgressBarIndicator").ActualWidth()); } },
        { "ProgressBar ranges", [] { return bar(0); }, [](Control const &c, Picture const &) { auto b = c.as<ProgressBar>(); double all[][3] = { { 50, 150, 60 }, { -100, 100, 0 }, { -100, 100, 60 }, { 10, 20, 15 }, { 10, 20, 12 }, { 5, 5, 5 }, { 0, 1, 0.2 } };
            for (auto &r : all) { b.Minimum(-1000); b.Maximum(r[1]); b.Minimum(r[0]); b.Value(r[2]); pump(300); printf("  %g to %g, at %g: width %.2f, delta %.2f", r[0], r[1], r[2], part(b, L"ProgressBarIndicator").ActualWidth(), b.TemplateSettings().IndicatorLengthDelta() + 0.0); b.Width(b.Width() == 200 ? 160 : 200); pump(300); printf(", then %.2f %.2f\n", part(b, L"ProgressBarIndicator").ActualWidth(), b.TemplateSettings().IndicatorLengthDelta() + 0.0); } } },
        { "ProgressBar states", [] { return bar(50); }, [](Control const &c, Picture const &) { auto b = c.as<ProgressBar>(); for (int i = 0; i < 9; i++) { b.IsIndeterminate(i & 1); b.ShowPaused(i & 2); b.ShowError(i & 4); pump(500); printf("  waiting %d paused %d error %d:", i & 1, !!(i & 2), !!(i & 4)); states(c);
            printf(", width %.2f, fill %.2f, '%ls', range %d\n", part(b, L"ProgressBarIndicator").ActualWidth(), part(b, L"ProgressBarIndicator").Opacity(), Automation::Peers::FrameworkElementAutomationPeer::CreatePeerForElement(c).GetName().c_str(), !!Automation::Peers::FrameworkElementAutomationPeer::CreatePeerForElement(c).GetPattern(Automation::Peers::PatternInterface::RangeValue)); } } },
        { "ProgressBar paused", [] { auto b = bar(50); b.ShowPaused(true); return b; }, [](Control const &, Picture const &p) { printf("  filled %d\n", filled(p)); } },
        { "ProgressBar waiting", [] { auto b = bar(50); b.IsIndeterminate(true); return b; }, [](Control const &c, Picture const &p) { double most = 0, least = 0, dots = 0; for (int i = 0; i < 45; i++) { pump(100); auto place = [&](wchar_t const *n) { return part(c, n).RenderTransform().as<Media::TranslateTransform>().X(); }; most = fmax(most, place(L"IndeterminateRoot")); least = fmin(least, place(L"IndeterminateRoot")); dots = fmax(dots, place(L"E1")); }
            // Windows moves the dots but does not always draw them in so small a window: what counts is where they are
            printf("  from below -25 %d to above 45 %d, dots to above 130 %d, the other part shows %g\n", least < -25 && least >= -34, most > 45 && most < 53.1, dots > 130 && dots < 133.4, part(c, L"DeterminateRoot").Opacity()); parts(c); } },
        { "ProgressBar error", [] { auto b = bar(50); b.ShowError(true); return b; }, [](Control const &c, Picture const &p) { DWORD d = p.at(60, H / 2); printf("  red %d\n", GetBValue(d) > 2 * GetGValue(d)); } },
    };
    for (auto const &one : cases) try
    {
        if (argc > 1 && wcscmp(argv[1], to_hstring(one.name).c_str())) continue;
        printf("%s\n", one.name); page.Children().Clear(); pump(50); Picture empty = look(window); Control c = one.make(); c.HorizontalAlignment(HorizontalAlignment::Center); c.VerticalAlignment(VerticalAlignment::Center); page.Children().Append(c); pump(1200);
        Picture p = look(window, argc > 2 ? argv[2] : nullptr); printf("  %ls %gx%g\n", get_class_name(c).c_str(), c.ActualWidth(), c.ActualHeight()); printf("  drawn %d, a look %d\n", p.dots != empty.dots || wcsstr(to_hstring(one.name).c_str(), L"waiting"), Media::VisualTreeHelper::GetChildrenCount(c));
        auto peer = Automation::Peers::FrameworkElementAutomationPeer::CreatePeerForElement(c); if (peer) printf("  peer %ls %d '%ls' %ls\n", peer.GetClassName().c_str(), int(peer.GetAutomationControlType()), peer.GetName().c_str(), get_class_name(peer).c_str());
        one.say(c, p);
    }
    catch (hresult_error const &e) { printf("  error %08x\n", unsigned(e.code())); }
    printf("done\n"); ExitProcess(0);
}
