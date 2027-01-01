// SPDX-License-Identifier: MIT
// island.exe [PATH OF Windows.UI.Xaml.dll or -] [SECONDS]: a normal window with an island of the toolkit in it: a text and a button (N-927t, the check of step 4).
// Without SECONDS the button is pressed through its automation, so that no mouse is moved; with SECONDS the window stays that long and says where the button is, for a real click from outside.
// Needs xaml.manifest inside. Build: g++ -municode -fms-extensions -static island.cpp manifest.o -lruntimeobject -lole32 -lgdi32
#include <initializer_list>
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>
#include <activation.h>
#include <stdio.h>
#include <stdlib.h>
typedef HRESULT(WINAPI *GET)(HSTRING, IActivationFactory **);
static GET get;
static int clicks, loaded;
template <typename... A> static HRESULT call(IUnknown *on, int place, A... with) { return on ? reinterpret_cast<HRESULT(STDMETHODCALLTYPE *)(void *, A...)>((*reinterpret_cast<void ***>(on))[place])(on, with...) : E_POINTER; }
static HSTRING text(const wchar_t *s) { HSTRING h; WindowsCreateString(s, wcslen(s), &h); return h; }
static IUnknown *as(IUnknown *one, const wchar_t *number) { IID iid; IUnknown *out = nullptr; IIDFromString(number, &iid); if (one) one->QueryInterface(iid, reinterpret_cast<void **>(&out)); if (!out) printf("no %ls\n", number); return out; }
static IActivationFactory *factory(const wchar_t *name)
{
    IActivationFactory *f = nullptr; HRESULT hr = get ? get(text(name), &f) : RoGetActivationFactory(text(name), __uuidof(IActivationFactory), reinterpret_cast<void **>(&f));
    if (FAILED(hr)) printf("no %ls: %08lx\n", name, hr); return f;
}
struct Handler : IUnknown { // RoutedEventHandler
    int *count; explicit Handler(int *c) : count(c) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override
    {
        static const IID mine = {0xa856e674, 0xb0b6, 0x4bc3, {0xbb, 0xa8, 0x1b, 0xa0, 0x6e, 0x40, 0xd4, 0xb5}}, agile = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
        *out = iid == mine || iid == agile || iid == __uuidof(IUnknown) ? this : nullptr; return *out ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable *, IInspectable *) { ++*count; return S_OK; }
};
static IUnknown *native2;
static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms; MSG m;
    do { while (static_cast<LONG>(end - GetTickCount()) > 0 && PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { BOOL done = FALSE; if (native2) call(native2, 5, &m, &done); if (!done) { TranslateMessage(&m); DispatchMessageW(&m); } } MsgWaitForMultipleObjects(0, nullptr, FALSE, 15, QS_ALLINPUT); } while (static_cast<LONG>(end - GetTickCount()) > 0);
}
static void sizes(const char *what, IUnknown *element)
{
    IUnknown *f = as(element, L"{a391d09b-4a99-4b7c-9d8d-6fa5d01f6fbf}"); double w = 0, h = 0; HRESULT hr = call(f, 13, &w); call(f, 14, &h); printf("%s %08lx %gx%g\n", what, hr, w, h);
}
// what is on the screen: the page's color, letters on it, and the middle color of the button's left part
static void seen(const char *when)
{
    static COLORREF all[240][400]; HANDLE was = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); HDC dc = GetDC(nullptr); double k = GetDeviceCaps(dc, LOGPIXELSX) / 96.0; // the screen's own pixels
    HDC copy = CreateCompatibleDC(dc); BITMAPINFO info = {}; info.bmiHeader = {sizeof(info.bmiHeader), static_cast<LONG>(400 * k), -static_cast<LONG>(240 * k), 1, 32}; DWORD *bits = nullptr;
    HBITMAP picture = CreateDIBSection(copy, &info, DIB_RGB_COLORS, reinterpret_cast<void **>(&bits), nullptr, 0); SelectObject(copy, picture); BitBlt(copy, 0, 0, static_cast<int>(400 * k), static_cast<int>(240 * k), dc, static_cast<int>(40 * k), static_cast<int>(40 * k), SRCCOPY); GdiFlush();
    for (int y = 0; y < 240; y++) for (int x = 0; x < 400; x++) { DWORD c = bits[static_cast<int>(y * k) * info.bmiHeader.biWidth + static_cast<int>(x * k)]; all[y][x] = RGB(c >> 16 & 255, c >> 8 & 255, c & 255); }
    DeleteDC(copy); DeleteObject(picture); auto at = [&](int x, int y) { return all[y][x]; };
    COLORREF page = at(390, 230), button = at(30, 90); int letters = 0, dark = 0;
    for (int y = 20; y < 60; y++) for (int x = 20; x < 280; x++) letters += GetGValue(at(x, y)) < 60;
    for (int y = 75; y < 105; y++) for (int x = 50; x < 110; x++) dark += GetGValue(at(x, y)) < 60;
    ReleaseDC(nullptr, dc); SetThreadDpiAwarenessContext(static_cast<DPI_AWARENESS_CONTEXT>(was)); printf("%s: page %06lx, its text %s, button %06lx, its text %s\n", when, page, letters > 300 ? "there" : "not there", button, dark > 20 ? "there" : "not there");
}
int wmain(int argc, wchar_t **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0); HRESULT hr; int seconds = argc > 2 ? _wtoi(argv[2]) : 0;
    if (argc > 1 && wcscmp(argv[1], L"-")) { HMODULE dll = LoadLibraryExW(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH); if (!dll) { printf("not loaded: %lu\n", GetLastError()); return 1; } get = reinterpret_cast<GET>(GetProcAddress(dll, "DllGetActivationFactory")); }
    RoInitialize(RO_INIT_SINGLETHREADED);
    WNDCLASSW c = {}; c.lpfnWndProc = DefWindowProcW; c.lpszClassName = L"nisse island"; c.hInstance = GetModuleHandleW(nullptr); c.hbrBackground = CreateSolidBrush(RGB(230, 240, 230)); RegisterClassW(&c);
    HWND window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, c.lpszClassName, L"Island", WS_POPUP | WS_CLIPCHILDREN, 40, 40, 400, 240, nullptr, nullptr, c.hInstance, nullptr); ShowWindow(window, SW_SHOWNOACTIVATE);
    IInspectable *manager = nullptr, *source = nullptr, *page = nullptr, *title = nullptr, *child = nullptr, *children = nullptr, *none = nullptr; IUnknown *u; HWND island = nullptr; RECT r = {};
    hr = call(as(factory(L"Windows.UI.Xaml.Hosting.WindowsXamlManager"), L"{28258a12-7d82-505b-b210-712b04a58882}"), 6, &manager); printf("thread %08lx\n", hr); if (FAILED(hr)) return 2;
    hr = call(as(factory(L"Windows.UI.Xaml.Hosting.DesktopWindowXamlSource"), L"{5cd61dc0-2561-56e1-8e75-6e44173805e3}"), 6, static_cast<IInspectable *>(nullptr), &none, &source); printf("source %08lx\n", hr); if (!source) return 3;
    u = as(source, L"{3cbcf1bf-2f76-4e9c-96ab-e84b37972554}"); hr = call(u, 3, window); printf("attached %08lx", hr); hr = call(u, 4, &island); printf(", its window %08lx %d, child of ours %d\n", hr, IsWindow(island) != 0, GetParent(island) == window);
    wchar_t name[80] = L""; GetClassNameW(island, name, 80); printf("called %ls, style %08lx %08lx\n", name, GetWindowLongW(island, GWL_STYLE), GetWindowLongW(island, GWL_EXSTYLE)); GetClientRect(island, &r); printf("at first %ldx%ld\n", r.right, r.bottom);
    native2 = as(source, L"{e3dcd8c7-3057-4692-99c3-7b7720afda31}");
    hr = call(as(factory(L"Windows.UI.Xaml.Markup.XamlReader"), L"{9891c6bd-534f-4955-b85a-8a8dc0dca602}"), 6, text(L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Background='#FFE8C8' RequestedTheme='Light'><TextBlock Text='Hello from the island' FontSize='24' Margin='20'/><Button Content='Press' Width='120' Height='40' Margin='20,0'/></StackPanel>"), &page);
    printf("page %08lx\n", hr); if (!page) return 4;
    call(as(page, L"{a50a4bbd-8361-469c-90da-e9a40c7474df}"), 6, &children); call(as(children, L"{b4c1e3ac-8768-5b9d-a661-f63330b8507b}"), 6, 1u, &child); call(as(children, L"{b4c1e3ac-8768-5b9d-a661-f63330b8507b}"), 6, 0u, &title);
    Handler click(&clicks), load(&loaded); INT64 token = 0; IUnknown *element = as(page, L"{a391d09b-4a99-4b7c-9d8d-6fa5d01f6fbf}");
    hr = call(as(child, L"{fa002c1a-494e-46cf-91d4-e14a8d798674}"), 14, &click, &token); printf("click %08lx\n", hr); hr = call(element, 43, &load, &token); printf("loaded %08lx\n", hr);
    u = as(source, L"{d585bfe1-00ff-51be-ba1d-a1329956ea0a}"); hr = call(u, 7, reinterpret_cast<IUnknown *>(as(page, L"{676d0be9-b65c-41c6-ba40-58cf87f201c1}"))); printf("content %08lx\n", hr);
    SetWindowPos(island, nullptr, 0, 0, 400, 240, SWP_SHOWWINDOW | SWP_NOACTIVATE | SWP_NOZORDER); for (int i = 0; i < 100 && !loaded; i++) pump(100); pump(800);
    printf("loaded %d time(s)\n", loaded); sizes("page", page); sizes("button", child); { double w = 0, h = 0; IUnknown *f = as(title, L"{a391d09b-4a99-4b7c-9d8d-6fa5d01f6fbf}"); call(f, 13, &w); call(f, 14, &h); printf("the text is %s\n", w > 180 && w < 300 && h > 24 && h < 40 ? "as large as one line of it is" : "of another size"); }
    for (int i = 0; i < 100; i++) { HDC dc = GetDC(nullptr); COLORREF c = GetPixel(dc, 430, 270); ReleaseDC(nullptr, dc); if (c == RGB(255, 232, 200)) break; pump(100); } pump(300); seen("as it is"); // a busy computer draws later
    if (seconds) { printf("the button is at 100 140\n"); for (int i = 0; i < seconds * 10 && !clicks; i++) pump(100); }
    else {
        IInspectable *peer = nullptr; hr = call(as(factory(L"Windows.UI.Xaml.Automation.Peers.ButtonAutomationPeer"), L"{3fdb9f49-f4ab-4780-8644-03376299a175}"), 6, as(child, L"{280335ae-5570-46c7-8e0b-602be71229a2}"), static_cast<IInspectable *>(nullptr), &none, &peer); printf("peer %08lx\n", hr);
        hr = call(as(peer, L"{f7d1a187-b13c-4540-b09e-6778e2dc9ba5}"), 6); printf("invoke %08lx\n", hr); pump(300);
        IUnknown *states = as(factory(L"Windows.UI.Xaml.VisualStateManager"), L"{01d0e9e0-d713-414e-a74e-e63ec7ac8c3d}"); IUnknown *control = as(child, L"{a8912263-2951-4f58-a9c5-5a134eaa7f07}"); boolean went = 0;
        for (const wchar_t *state : {L"PointerOver", L"Pressed", L"Normal"}) { char line[40]; hr = call(states, 10, control, text(state), static_cast<boolean>(FALSE), &went); pump(700); sprintf(line, "%ls %08lx %d", state, hr, went); seen(line); }
    }
    printf("clicked %d time(s)\n", clicks); pump(seconds ? 1000 : 50); printf("done\n"); ExitProcess(0);
}
