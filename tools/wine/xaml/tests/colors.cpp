// SPDX-License-Identifier: GPL-2.0-or-later
// colors.cpp: the three classes of Windows.UI.Xaml.dll outside Windows.UI.Xaml: ColorHelper, Colors and FontWeights (N-927t, step 5). Asked by number and place, as a program does.
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <activation.h>
#include <stdio.h>
struct Color { BYTE a, r, g, b; };
template <typename... A> static HRESULT call(IUnknown *on, int slot, A... a) { return reinterpret_cast<HRESULT(STDMETHODCALLTYPE *)(IUnknown *, A...)>((*reinterpret_cast<void ***>(on))[slot])(on, a...); }
static IUnknown *as(IUnknown *from, const wchar_t *id) { IID iid; IIDFromString(id, &iid); void *out = nullptr; HRESULT hr = from ? from->QueryInterface(iid, &out) : E_POINTER; printf("%ls %08lx\n", id, hr); return static_cast<IUnknown *>(out); }
static IUnknown *factory(const wchar_t *name)
{
    HSTRING s; WindowsCreateString(name, wcslen(name), &s); IActivationFactory *f = nullptr; HRESULT hr = RoGetActivationFactory(s, __uuidof(IActivationFactory), reinterpret_cast<void **>(&f)); printf("%ls %08lx\n", name, hr); if (!f) return nullptr;
    IInspectable *one = nullptr; hr = f->ActivateInstance(&one); printf("made %08lx %d\n", hr, one != nullptr); HSTRING called = nullptr; hr = f->GetRuntimeClassName(&called); printf("called %08lx %ls\n", hr, WindowsGetStringRawBuffer(called, nullptr)); TrustLevel t = FullTrust; f->GetTrustLevel(&t); printf("trust %d\n", t); return f;
}
int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0); RoInitialize(RO_INIT_SINGLETHREADED); IUnknown *u; Color c = {}; HRESULT hr;
    u = factory(L"Windows.UI.ColorHelper"); as(u, L"{193cfbe7-65c7-4540-ad08-6283ba76879a}");
    if (IUnknown *s = as(u, L"{8504dbea-fb6a-4144-a6c2-33499c9284f5}")) { hr = call(s, 6, BYTE(1), BYTE(2), BYTE(3), BYTE(4), &c); printf("from argb %08lx %d %d %d %d\n", hr, c.a, c.r, c.g, c.b); }
    as(u, L"{24d9af02-6eb0-4b94-855c-fcf0818d9a16}"); // not called: Windows itself stops here when the toolkit does not run on the thread
    u = factory(L"Windows.UI.Colors"); as(u, L"{9b8c9326-4ca6-4ce5-8994-9eff65cabdcc}");
    if (IUnknown *s = as(u, L"{cff52e04-cca6-4614-a17e-754910c84a99}")) for (int i = 6; i < 6 + 141; i++) { c = {}; hr = call(s, i, &c); printf("%d %08lx %02x%02x%02x%02x\n", i, hr, c.a, c.r, c.g, c.b); }
    u = factory(L"Windows.UI.Text.FontWeights"); as(u, L"{7880a444-01ab-4997-8517-df822a0c45f1}");
    if (IUnknown *s = as(u, L"{b3b579d5-1ba9-48eb-9dad-c095e8c23ba3}")) for (int i = 6; i < 6 + 11; i++) { WORD w = 0; hr = call(s, i, &w); printf("%d %08lx %d\n", i, hr, w); }
    printf("done\n"); ExitProcess(0);
}
