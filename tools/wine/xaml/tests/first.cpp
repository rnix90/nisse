// SPDX-License-Identifier: MIT
// first.cpp [PATH OF Windows.UI.Xaml.dll]: the toolkit's first objects (N-927t, step 3). Without a path, the one the system has. What needs no thread of its own comes first.
// Build: clang++ -fms-extensions tests/first.cpp -lruntimeobject -lole32
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>
#include <activation.h>
#include <stdio.h>
typedef HRESULT (WINAPI *GET)(HSTRING, IActivationFactory **);
static GET get;
static void ask(const wchar_t *name, bool make)
{
    HSTRING text; WindowsCreateString(name, wcslen(name), &text); IActivationFactory *factory = nullptr; IInspectable *one = nullptr; HRESULT hr;
    hr = get ? get(text, &factory) : RoGetActivationFactory(text, __uuidof(IInspectable), reinterpret_cast<void **>(&factory));
    printf("%ls: factory %08lx", name + 16, hr);
    if (SUCCEEDED(hr) && make) {
        IActivationFactory *maker = nullptr; hr = factory->QueryInterface(__uuidof(IActivationFactory), reinterpret_cast<void **>(&maker));
        if (SUCCEEDED(hr)) { hr = maker->ActivateInstance(&one); maker->Release(); }
        printf(", made %08lx", hr);
        if (one) { HSTRING said = nullptr; one->GetRuntimeClassName(&said); printf(", it is %ls", WindowsGetStringRawBuffer(said, nullptr)); WindowsDeleteString(said); one->Release(); }
    }
    if (factory) factory->Release();
    printf("\n"); fflush(stdout); WindowsDeleteString(text);
}
int wmain(int argc, wchar_t **argv)
{
    if (argc > 1) {
        HMODULE dll = LoadLibraryExW(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH); printf("loaded %d, error %lu\n", dll != nullptr, dll ? 0 : GetLastError()); fflush(stdout); if (!dll) return 1;
        get = reinterpret_cast<GET>(GetProcAddress(dll, "DllGetActivationFactory"));
    }
    RoInitialize(RO_INIT_SINGLETHREADED);
    ask(L"Windows.UI.Xaml.Nobody", false); ask(L"Windows.UI.Xaml.PropertyMetadata", false); ask(L"Windows.UI.Xaml.GridLengthHelper", false); ask(L"Windows.UI.Xaml.Hosting.WindowsXamlManager", false);
    ask(L"Windows.UI.Xaml.Media.SolidColorBrush", true); ask(L"Windows.UI.Xaml.Controls.Button", false);
    return 0;
}
