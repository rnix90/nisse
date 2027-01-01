// SPDX-License-Identifier: MIT
// object.exe [PATH OF Windows.UI.Xaml.dll]: an own program makes objects of the toolkit and uses them by the numbers and the order of Windows (N-927t, the check of step 3).
// Without a path it asks the toolkit of Windows; both have to say the same. Needs xaml.manifest inside. Build: g++ -municode -fms-extensions -static object.cpp manifest.o -lruntimeobject -lole32
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>
#include <activation.h>
#include <stdio.h>
typedef HRESULT(WINAPI *GET)(HSTRING, IActivationFactory **);
static GET get;
template <typename... A> static HRESULT call(IUnknown *on, int place, A... with) { return reinterpret_cast<HRESULT(STDMETHODCALLTYPE *)(void *, A...)>((*reinterpret_cast<void ***>(on))[place])(on, with...); }
static HSTRING text(const wchar_t *s) { HSTRING h; WindowsCreateString(s, wcslen(s), &h); return h; }
static IUnknown *as(IUnknown *one, const wchar_t *number)
{
    IID iid; IUnknown *out = nullptr; IIDFromString(number, &iid); if (one) one->QueryInterface(iid, reinterpret_cast<void **>(&out)); if (!out) printf("no %ls\n", number); return out;
}
static IActivationFactory *factory(const wchar_t *name)
{
    IActivationFactory *f = nullptr; HRESULT hr = get ? get(text(name), &f) : RoGetActivationFactory(text(name), __uuidof(IActivationFactory), reinterpret_cast<void **>(&f));
    if (FAILED(hr)) printf("no %ls: %08lx\n", name, hr); return f;
}
static IInspectable *make(const wchar_t *name) { IInspectable *one = nullptr; IActivationFactory *f = factory(name), *m = nullptr; if (f) f->QueryInterface(__uuidof(IActivationFactory), reinterpret_cast<void **>(&m)); HRESULT hr = m ? m->ActivateInstance(&one) : E_FAIL; printf("make %ls: %08lx\n", name + 16, hr); return one; }
static void is(const char *what, IInspectable *one) { HSTRING h = nullptr; if (one) one->GetRuntimeClassName(&h); printf("%s is %ls\n", what, WindowsGetStringRawBuffer(h, nullptr)); }

int wmain(int argc, wchar_t **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0); HRESULT hr;
    if (argc > 1) { HMODULE dll = LoadLibraryExW(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH); if (!dll) { printf("not loaded: %lu\n", GetLastError()); return 1; } get = reinterpret_cast<GET>(GetProcAddress(dll, "DllGetActivationFactory")); }
    RoInitialize(RO_INIT_SINGLETHREADED);
    IInspectable *manager = nullptr, *page = nullptr, *child = nullptr; IUnknown *u = as(factory(L"Windows.UI.Xaml.Hosting.WindowsXamlManager"), L"{28258a12-7d82-505b-b210-712b04a58882}");
    hr = call(u, 6, &manager); printf("thread %08lx\n", hr); if (FAILED(hr)) return 2;

    // a color goes in and comes out
    DWORD in = 0xffc08040, out = 0; u = as(make(L"Windows.UI.Xaml.Media.SolidColorBrush"), L"{9d850850-66f3-48df-9a8f-824bd5e070af}"); if (u) { hr = call(u, 7, in); printf("color %08lx", hr); hr = call(u, 6, &out); printf(" %08lx %08lx\n", hr, out); }
    // a text, by the number Windows gives ITextBlock
    HSTRING said = nullptr; double size = 0; IInspectable *t = make(L"Windows.UI.Xaml.Controls.TextBlock"); u = as(t, L"{ae2d9271-3b4a-45fc-8468-f7949548f4d5}");
    if (u) { hr = call(u, 6, &size); printf("size of letters %08lx %g", hr, size); hr = call(u, 27, text(L"Good morning.")); printf(", text %08lx", hr); hr = call(u, 26, &said); printf(" %08lx %ls\n", hr, WindowsGetStringRawBuffer(said, nullptr)); }
    // a page out of its description, and what stands in it
    u = as(factory(L"Windows.UI.Xaml.Markup.XamlReader"), L"{9891c6bd-534f-4955-b85a-8a8dc0dca602}");
    if (u) hr = call(u, 6, text(L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='240' Background='Red'><TextBlock Text='Hello'/><Button Content='Press' Width='120'/></StackPanel>"), &page);
    printf("page %08lx\n", hr); is("the page", page); if (!page) return 3;
    u = as(page, L"{a391d09b-4a99-4b7c-9d8d-6fa5d01f6fbf}"); if (u) { double w = 0; hr = call(u, 15, &w); printf("its width %08lx %g", hr, w); call(u, 16, 300.0); call(u, 15, &w); printf(", then %g\n", w); }
    u = as(page, L"{a50a4bbd-8361-469c-90da-e9a40c7474df}"); IInspectable *children = nullptr, *brush = nullptr; if (u) { call(u, 7, &brush); is("its ground", brush); hr = call(u, 6, &children); printf("children %08lx\n", hr); is("they", children); }
    // IVector<UIElement>: GetAt 6, get_Size 7
    u = as(children, L"{b4c1e3ac-8768-5b9d-a661-f63330b8507b}"); UINT32 n = 0; if (u) { call(u, 7, &n); printf("%u of them\n", n); for (UINT32 i = 0; i < n; i++) { child = nullptr; hr = call(u, 6, i, &child); printf("%u %08lx ", i, hr); is("it", child); } }
    u = as(child, L"{a26dd1dc-cd44-435c-be94-01d6241c231c}"); IInspectable *content = nullptr; if (u) { hr = call(u, 6, &content); printf("the button says %08lx ", hr); is("it", content); IUnknown *v = as(content, L"{4bd682dd-7554-40e9-9a9b-82654ede7e62}"); HSTRING s = nullptr; if (v) { hr = call(v, 19, &s); printf("%08lx %ls\n", hr, WindowsGetStringRawBuffer(s, nullptr)); } }
    printf("done\n"); ExitProcess(0);
}
