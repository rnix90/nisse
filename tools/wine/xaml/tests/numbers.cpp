// SPDX-License-Identifier: MIT
// numbers.cpp LIST [PATH OF Windows.UI.Xaml.dll]: asks each class for each number that Windows describes (N-927t, step 3). LIST is from numbers.py. Without a path, the toolkit of the system.
// One line for each: "CLASS INTERFACE yes|no". Objects are made only with a fourth word "make", for they need a thread that the toolkit has taken.
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>
#include <activation.h>
#include <stdio.h>
#include <setjmp.h>
#include <string>
#include <map>
typedef HRESULT (WINAPI *GET)(HSTRING, IActivationFactory **);
static const IID IID_IWindowsXamlManagerStatics_ = { 0x28258a12, 0x7d82, 0x505b, { 0xb2, 0x10, 0x71, 0x2b, 0x04, 0xa5, 0x88, 0x82 } };
struct ManagerStatics : IInspectable { virtual HRESULT WINAPI InitializeForCurrentThread(IInspectable **) = 0; };
static GET get;
// some classes end the program when they are made alone, in Windows too
static jmp_buf back; static volatile bool making; static HMODULE lib;
static void place()
{
    void *from[60]; int n = CaptureStackBackTrace(1, 60, from, nullptr);
    for (int i = 0; i < n; i++) { HMODULE in = nullptr; if (GetModuleHandleExW(6, (const wchar_t *)from[i], &in) && in == lib) printf(" 0x%llx", (unsigned long long)((char *)from[i] - (char *)in)); }
    printf("\n"); fflush(stdout);
}
static LONG CALLBACK fell(EXCEPTION_POINTERS *what) { if (making && what->ExceptionRecord->ExceptionCode >= 0xc0000000) { making = false; printf("  %08lx at %llx", what->ExceptionRecord->ExceptionCode, (unsigned long long)((char *)what->ExceptionRecord->ExceptionAddress - (char *)lib)); place(); longjmp(back, 1); } return EXCEPTION_CONTINUE_SEARCH; }
static HRESULT factory_of(const wchar_t *name, IActivationFactory **out)
{
    HSTRING text; WindowsCreateString(name, wcslen(name), &text); HRESULT hr = get ? get(text, out) : RoGetActivationFactory(text, __uuidof(IInspectable), reinterpret_cast<void **>(out)); WindowsDeleteString(text); return hr;
}
// "make" also hears the call that ends a program at once, says from where it came (places in the library) and goes on with the next class
static void WINAPI ended(EXCEPTION_RECORD *, CONTEXT *, DWORD)
{
    printf("  ends at"); place(); if (making) { making = false; longjmp(back, 1); } ExitProcess(7);
}
static void hear()
{
    char *at = (char *)GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "RaiseFailFastException"); DWORD was; if (!at || !VirtualProtect(at, 12, PAGE_EXECUTE_READWRITE, &was)) return;
    void *to = (void *)ended; at[0] = 0x48; at[1] = (char)0xb8; memcpy(at + 2, &to, 8); at[10] = (char)0xff; at[11] = (char)0xe0; VirtualProtect(at, 12, was, &was); FlushInstructionCache(GetCurrentProcess(), at, 12);
}
int wmain(int argc, wchar_t **argv)
{
    bool make = argc > 3 && !wcscmp(argv[3], L"make"); FILE *list = argc > 1 ? _wfopen(argv[1], L"r") : nullptr; if (!list) return 1;
    if (argc > 2 && wcscmp(argv[2], L"-")) { HMODULE dll = lib = LoadLibraryExW(argv[2], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH); if (!dll) { printf("not loaded: %lu\n", GetLastError()); return 1; } get = reinterpret_cast<GET>(GetProcAddress(dll, "DllGetActivationFactory")); }
    RoInitialize(RO_INIT_SINGLETHREADED); AddVectoredExceptionHandler(1, fell); if (make && lib) hear();
    if (make) {
        IActivationFactory *f = nullptr; ManagerStatics *statics = nullptr; IInspectable *manager = nullptr; HRESULT hr = factory_of(L"Windows.UI.Xaml.Hosting.WindowsXamlManager", &f);
        if (SUCCEEDED(hr)) hr = f->QueryInterface(IID_IWindowsXamlManagerStatics_, reinterpret_cast<void **>(&statics));
        if (SUCCEEDED(hr)) hr = statics->InitializeForCurrentThread(&manager);
        fprintf(stderr, "the thread: %08lx\n", hr); if (FAILED(hr)) return 2;
    }
    std::map<std::wstring, IActivationFactory *> factories; std::map<std::wstring, IInspectable *> objects; wchar_t name[200], kind[4], interface_[200], number[60];
    while (fwscanf(list, L"%199ls %3ls %199ls %59ls", name, kind, interface_, number) == 4) {
        IID iid; IIDFromString((L"{" + std::wstring(number) + L"}").c_str(), &iid);
        if (!factories.count(name)) { IActivationFactory *f = nullptr; if (FAILED(factory_of(name, &f))) f = nullptr; factories[name] = f; }
        IActivationFactory *f = factories[name]; IUnknown *who = f, *got = nullptr;
        if (kind[0] == 'i') {
            if (!make) continue;
            if (!objects.count(name)) {
                IActivationFactory *maker = nullptr; IInspectable *one = nullptr; if (f && SUCCEEDED(f->QueryInterface(__uuidof(IActivationFactory), reinterpret_cast<void **>(&maker)))) { making = true; if (setjmp(back)) { one = nullptr; printf("%ls falls\n", name + 16); } else if (FAILED(maker->ActivateInstance(&one))) one = nullptr; making = false; maker->Release(); }
                objects[name] = one;
            }
            who = objects[name];
        }
        if (!who) { printf("%ls %ls nobody\n", name + 16, interface_); continue; }
        HRESULT hr = who->QueryInterface(iid, reinterpret_cast<void **>(&got)); printf("%ls %ls %s\n", name + 16, interface_, SUCCEEDED(hr) ? "yes" : "no"); if (got) got->Release();
        fflush(stdout);
    }
    fflush(stdout); ExitProcess(0);
}
