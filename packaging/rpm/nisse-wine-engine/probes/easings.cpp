// SPDX-License-Identifier: LGPL-2.1-or-later
// easings.cpp: the easing functions a program makes without asking the compositor, and a path to animate along (patch 0076, N-927t).
// Build: x86_64-w64-mingw32-g++ -municode -static easings.cpp -o easings.exe -lruntimeobject -lole32 -ld2d1
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>
#include <activation.h>
#include <d2d1.h>
#include <stdio.h>
struct V2 { float x, y; };
template <typename... A> static HRESULT call(IUnknown *on, int place, A... with) { return on ? reinterpret_cast<HRESULT(STDMETHODCALLTYPE *)(void *, A...)>((*reinterpret_cast<void ***>(on))[place])(on, with...) : E_POINTER; }
static HSTRING text(const wchar_t *s) { HSTRING h; WindowsCreateString(s, wcslen(s), &h); return h; }
static IUnknown *as(IUnknown *one, const wchar_t *number) { IID iid; IUnknown *out = nullptr; IIDFromString(number, &iid); if (one) one->QueryInterface(iid, reinterpret_cast<void **>(&out)); return out; }
static IUnknown *statics(const wchar_t *name, const wchar_t *number)
{
    IID iid; IUnknown *out = nullptr; IIDFromString(number, &iid); HRESULT hr = RoGetActivationFactory(text(name), iid, reinterpret_cast<void **>(&out)); printf("%ls %08lx\n", name, hr); return out;
}
static void kind(const char *what, HRESULT hr, IInspectable *one, const wchar_t *number, int numbers)
{
    HSTRING name = nullptr; printf("%-28s %08lx", what, hr); if (FAILED(hr) || !one) { printf(" %s\n", one ? "something" : "nothing"); return; }
    one->GetRuntimeClassName(&name); printf(" %ls", WindowsGetStringRawBuffer(name, nullptr)); WindowsDeleteString(name);
    IUnknown *own = number ? as(one, number) : nullptr, *base = as(one, L"{5145e356-bf79-4ea8-8cc2-6b5b472e6c9a}"); printf(" own %d, easing %d, object %d", own != nullptr, base != nullptr, as(one, L"{bcb4ad45-7609-4550-934f-16002a68fded}") != nullptr);
    if (own) for (int i = 0; i < numbers; i++) { union { float f; int n; } v = {}; v.n = 77; call(own, 6 + i, &v); if (v.n > -100 && v.n < 1000) printf(" %d", v.n); else printf(" %g", v.f); }
    printf("\n");
}
static ID2D1Factory *d2d; static int asked;
struct Interop : IUnknown { virtual HRESULT STDMETHODCALLTYPE GetGeometry(ID2D1Geometry **out) = 0; virtual HRESULT STDMETHODCALLTYPE TryGetGeometryUsingFactory(ID2D1Factory *factory, ID2D1Geometry **out) = 0; };
struct Source : IInspectable, Interop { // an IGeometrySource2D of our own
    bool knows; explicit Source(bool k) : knows(k) {}
    HRESULT STDMETHODCALLTYPE GetGeometry(ID2D1Geometry **out) override { asked++; D2D1_RECT_F r = {1, 2, 3, 4}; return d2d->CreateRectangleGeometry(&r, reinterpret_cast<ID2D1RectangleGeometry **>(out)); }
    HRESULT STDMETHODCALLTYPE TryGetGeometryUsingFactory(ID2D1Factory *, ID2D1Geometry **out) override { asked++; *out = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override
    {
        static const IID mine = {0xcaff7902, 0x670c, 0x4181, {0xa6, 0x24, 0xda, 0x97, 0x72, 0x03, 0xb8, 0x45}};
        static const IID interop = {0x0657af73, 0x53fd, 0x47cf, {0x84, 0xff, 0xc8, 0x49, 0x2d, 0x2a, 0x80, 0xa3}};
        *out = iid == mine || iid == __uuidof(IUnknown) || iid == __uuidof(IInspectable) ? static_cast<IInspectable *>(this) : knows && iid == interop ? static_cast<void *>(static_cast<Interop *>(this)) : nullptr; return *out ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetIids(ULONG *n, IID **) override { *n = 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING *n) override { *n = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetTrustLevel(TrustLevel *t) override { *t = BaseTrust; return S_OK; }
};
int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0); RoInitialize(RO_INIT_SINGLETHREADED);
    struct { DWORD size; int type, apartment; } options = {12, 2, 0}; IUnknown *queue = nullptr; // a dispatcher queue for this thread
    reinterpret_cast<HRESULT(WINAPI *)(decltype(options), IUnknown **)>(GetProcAddress(LoadLibraryW(L"coremessaging.dll"), "CreateDispatcherQueueController"))(options, &queue);
    IInspectable *c = nullptr, *o; HRESULT hr = RoActivateInstance(text(L"Windows.UI.Composition.Compositor"), &c); printf("compositor %08lx\n", hr);
    IUnknown *compositor = as(c, L"{b403ca50-7f8c-4e83-985f-cc45060036d8}"), *s = statics(L"Windows.UI.Composition.CompositionEasingFunction", L"{17a766b6-2936-53ea-b5af-c642f4a61083}");
    if (s) {
#define MAKE(what, number, count, place, ...) o = nullptr; hr = call(s, place, compositor, __VA_ARGS__, &o); kind(what, hr, o, number, count)
#define BACK L"{b8560da4-5e3c-545d-b263-7987a2bd27cb}"
#define BOUNCE L"{e7fdb44b-aad5-5174-9421-eef8b75a6a43}"
#define CIRCLE L"{1e07222a-6f82-5a28-8748-2e92fc46ee2b}"
#define ELASTIC L"{66de6285-054e-5594-8475-c22cb51f1bd5}"
#define EXPONENT L"{6f7d1a51-98d2-5638-a34a-00486554c750}"
#define POWER L"{c3ff53d6-138b-5815-891a-b7f615ccc563}"
#define SINE L"{f1b518bf-9563-5474-bd13-44b2df4b1d58}"
        MAKE("curve", L"{32350666-c1e8-44f9-96b8-c98acf0ae698}", 0, 6, V2{0.1f, 0.2f}, V2{0.3f, 1.0f}); MAKE("curve back in time", nullptr, 0, 6, V2{-0.1f, 0.2f}, V2{0.3f, 1.0f});
        o = nullptr; hr = call(s, 7, compositor, &o); kind("linear", hr, o, L"{9400975a-c7a6-46b3-acf7-1a268a0a117d}", 0); o = nullptr; hr = call(s, 8, compositor, &o); kind("steps", hr, o, L"{d0caa74b-560c-4a0b-a5f6-206ca8c3ecd6}", 2);
        MAKE("steps 4", L"{d0caa74b-560c-4a0b-a5f6-206ca8c3ecd6}", 2, 9, 4); MAKE("steps 0", nullptr, 0, 9, 0);
        MAKE("back", BACK, 2, 10, 1, 0.5f); MAKE("back 0", BACK, 2, 10, 0, 0.0f); MAKE("back -1", BACK, 2, 10, 2, -1.0f); MAKE("back, mode 3", BACK, 2, 10, 3, 1.0f); MAKE("back, mode -1", BACK, 2, 10, -1, 1.0f);
        MAKE("bounce", BOUNCE, 3, 11, 1, 3, 2.5f); MAKE("bounce 0", BOUNCE, 3, 11, 0, 0, 2.5f); MAKE("bounce -1", BOUNCE, 3, 11, 0, -1, 2.5f); MAKE("bounce by 1", BOUNCE, 3, 11, 0, 3, 1.0f); MAKE("bounce by 0.5", BOUNCE, 3, 11, 0, 3, 0.5f); MAKE("bounce by 0", BOUNCE, 3, 11, 0, 3, 0.0f); MAKE("bounce by -1", BOUNCE, 3, 11, 0, 3, -1.0f);
        MAKE("circle", CIRCLE, 1, 12, 2); MAKE("circle, mode 3", CIRCLE, 1, 12, 3);
        MAKE("elastic", ELASTIC, 3, 13, 1, 3, 2.5f); MAKE("elastic 0", ELASTIC, 3, 13, 0, 0, 0.0f); MAKE("elastic -1", ELASTIC, 3, 13, 0, -1, 1.5f); MAKE("elastic by -1", ELASTIC, 3, 13, 0, 1, -1.5f);
        MAKE("exponent", EXPONENT, 2, 14, 1, 2.5f); MAKE("exponent 0", EXPONENT, 2, 14, 0, 0.0f); MAKE("exponent -2.5", EXPONENT, 2, 14, 0, -2.5f);
        MAKE("power", POWER, 2, 15, 1, 2.5f); MAKE("power 0", POWER, 2, 15, 0, 0.0f); MAKE("power -2.5", POWER, 2, 15, 0, -2.5f);
        MAKE("sine", SINE, 1, 16, 0); MAKE("sine, mode 7", SINE, 1, 16, 7);
        o = nullptr; hr = call(s, 16, static_cast<IUnknown *>(nullptr), 0, &o); kind("no compositor", hr, o, SINE, 1);
    }
    IUnknown *paths = statics(L"Windows.UI.Composition.CompositionPath", L"{9c1e8c6a-0f33-4751-9437-eb3fb9d3ab07}"); Source source(true), dumb(false); IInspectable *path = nullptr; D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d);
    if (paths) {
        hr = call(paths, 6, static_cast<IInspectable *>(&dumb), &path); kind("path without a geometry", hr, path, nullptr, 0); path = nullptr; hr = call(paths, 6, static_cast<IInspectable *>(&source), &path); kind("path", hr, path, L"{66da1d5f-2e10-4f22-8a06-0a8151919e60}", 0); IUnknown *of = as(path, L"{caff7902-670c-4181-a624-da977203b845}"); printf("its source: %s\n", !of ? "none" : of == static_cast<IInspectable *>(&source) ? "ours" : "the path itself");
        IUnknown *its = as(path, L"{0657af73-53fd-47cf-84ff-c8492d2a80a3}"); printf("it gives a geometry itself: %d, asked %d time(s)\n", its != nullptr, asked);
        path = nullptr; hr = call(paths, 6, static_cast<IInspectable *>(nullptr), &path); kind("path of nothing", hr, path, L"{66da1d5f-2e10-4f22-8a06-0a8151919e60}", 0);
    }
    IUnknown *objects = statics(L"Windows.UI.Composition.CompositionObject", L"{c1ed052f-1ba2-44ba-a904-6a882a0a5adb}"); printf("objects %d\n", objects != nullptr);
    printf("done\n"); ExitProcess(0);
}
