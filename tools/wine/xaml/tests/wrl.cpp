// SPDX-License-Identifier: MIT
// wrl.cpp: does nisse's WRL do what Microsoft's reference says? (N-927t) Build: clang++ -fms-extensions -Icompat -IWORK/winc tests/wrl.cpp -lruntimeobject -lole32 -luuid
#include <wrl.h>
#include <stdio.h>
#include <string>
using namespace Microsoft::WRL;

static int bad, gone;
#define OK(x) do { bool ok = (x); if (!ok) ++bad; printf("%s %s\n", ok ? "ok " : "BAD", #x); } while (0)

MIDL_INTERFACE("11111111-aaaa-4bbb-8ccc-000000000001") IOne : IUnknown { STDMETHOD(One)(int *) = 0; };
MIDL_INTERFACE("11111111-aaaa-4bbb-8ccc-000000000002") ITwo : IOne { STDMETHOD(Two)(int *) = 0; };
MIDL_INTERFACE("11111111-aaaa-4bbb-8ccc-000000000003") IRt : IInspectable { STDMETHOD(Rt)(int *) = 0; };
MIDL_INTERFACE("11111111-aaaa-4bbb-8ccc-000000000004") ICall : IUnknown { STDMETHOD(Invoke)(IUnknown *, int) = 0; };
MIDL_INTERFACE("11111111-aaaa-4bbb-8ccc-000000000005") IHid : IInspectable { STDMETHOD(Hid)() = 0; };
#define ID(i, n) __CRT_UUID_DECL(i, 0x11111111, 0xaaaa, 0x4bbb, 0x8c, 0xcc, 0, 0, 0, 0, 0, n)
ID(IOne, 1) ID(ITwo, 2) ID(IRt, 3) ID(ICall, 4) ID(IHid, 5)

class Plain : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ChainInterfaces<ITwo, IOne>, FtmBase> {
public:
    HRESULT RuntimeClassInitialize(int n) { n_ = n; return n < 0 ? E_INVALIDARG : S_OK; }
    ~Plain() { ++gone; ComPtr<IOne> me(this); }     // taking itself once more must not end it twice
    STDMETHOD(One)(int *n) override { *n = n_; return S_OK; }
    STDMETHOD(Two)(int *n) override { *n = n_ * 2; return S_OK; }
    int n_ = 7;
};
class Real : public RuntimeClass<RuntimeClassFlags<WinRtClassicComMix>, IRt, CloakedIid<IHid>, IOne> {
    InspectableClass(L"Nisse.Rt", TrustLevel::BaseTrust);
public:
    STDMETHOD(One)(int *n) override { *n = 1; return S_OK; }
    STDMETHOD(Rt)(int *n) override { *n = 2; return S_OK; }
    STDMETHOD(Hid)() override { return S_OK; }
};
ActivatableClass(Real)
class Part : public Implements<RuntimeClassFlags<WinRtClassicComMix>, IRt, IOne> {
public:
    STDMETHOD(One)(int *n) override { *n = 11; return S_OK; }
};
class Mixed : public RuntimeClass<RuntimeClassFlags<WinRtClassicComMix>, MixIn<Mixed, Part>>, public Part {
    InspectableClass(L"Nisse.Mixed", BaseTrust);
public:
    STDMETHOD(Rt)(int *n) override { *n = 12; return S_OK; }
};
struct Hears { int sum = 0; HRESULT On(IUnknown *, int n) { sum += n; return S_OK; } };
template <typename T, typename U> bool Has(U *p) { ComPtr<T> q; return SUCCEEDED(p->QueryInterface(__uuidof(T), reinterpret_cast<void **>(q.GetAddressOf()))) && q; }

int main()
{
    RoInitialize(RO_INIT_MULTITHREADED); int n = 0;
    {
        auto &module = Module<InProc>::GetModule(); ComPtr<Plain> p = Make<Plain>(); ComPtr<IOne> one; ComPtr<IUnknown> a, b;
        OK(p && module.GetObjectCount() == 1);
        OK(SUCCEEDED(p.As(&one)) && one->One(&n) == S_OK && n == 7);
        OK(Has<ITwo>(one.Get()) && Has<IAgileObject>(one.Get()) && Has<IMarshal>(one.Get()) && !Has<IInspectable>(one.Get()) && !Has<IWeakReferenceSource>(one.Get()));
        p.As(&a); one.As(&b); OK(a.Get() == b.Get());
        p = nullptr; one = nullptr; a = nullptr; OK(!gone); b = nullptr; OK(gone == 1 && module.GetObjectCount() == 0);
        ComPtr<IOne> init; OK(MakeAndInitialize<Plain>(&init, 5) == S_OK && init->One(&n) == S_OK && n == 5);
        OK(MakeAndInitialize<Plain>(&init, -1) == E_INVALIDARG && !init && gone == 3);
    }
    {
        ComPtr<Real> r = Make<Real>(); HSTRING name; const wchar_t *text; ULONG count; IID *ids; WeakRef w; ComPtr<IRt> back;
        r->GetRuntimeClassName(&name); text = WindowsGetStringRawBuffer(name, nullptr); OK(!wcscmp(text, L"Nisse.Rt")); WindowsDeleteString(name);
        OK(r->GetIids(&count, &ids) == S_OK && count == 1 && ids[0] == __uuidof(IRt)); CoTaskMemFree(ids);
        OK(Has<IHid>(r.Get()) && Has<IOne>(r.Get()) && Has<IInspectable>(r.Get()));
        OK(AsWeak(r.Get(), &w) == S_OK && w.As(&back) == S_OK && back.Get() == r.Get());
        WeakRef v; ComPtr<IRt> asked; OK(r.AsWeak(&v) == S_OK && v.Get() == w.Get() && v->Resolve<IRt>(&asked) == S_OK && asked.Get() == r.Get());     // needs prepare.py's client.h and weakreference.h
        asked = nullptr; back = nullptr; OK(r->GetRefCount() == 1 && r->InternalAddRef() == 2 && r->InternalRelease() == 1 && r->GetRefCount() == 1);
        back = nullptr; r = nullptr; OK(w.As(&back) == S_OK && !back);
        ComPtr<IActivationFactory> f; ComPtr<IInspectable> made; Wrappers::HString id; id.Set(L"Nisse.Rt");
        OK(Module<InProc>::GetModule().GetActivationFactory(id.Get(), f.GetAddressOf()) == S_OK && f->ActivateInstance(&made) == S_OK && Has<IRt>(made.Get()));
        id.Set(L"Nisse.None"); OK(Module<InProc>::GetModule().GetActivationFactory(id.Get(), f.ReleaseAndGetAddressOf()) == CLASS_E_CLASSNOTAVAILABLE);
    }
    {
        ComPtr<Mixed> m = Make<Mixed>(); ComPtr<IRt> rt; ComPtr<IOne> one; ComPtr<IUnknown> a, b; ULONG count; IID *ids;
        OK(m.As(&rt) == S_OK && rt->Rt(&n) == S_OK && n == 12 && rt.As(&one) == S_OK && one->One(&n) == S_OK && n == 11);
        rt.As(&a); m.As(&b); OK(a.Get() == b.Get() && Has<IInspectable>(one.Get()) && Has<IWeakReferenceSource>(one.Get()));
        OK(m->GetIids(&count, &ids) == S_OK && count == 1); CoTaskMemFree(ids);
    }
    {
        Hears h; EventSource<ICall> source; EventRegistrationToken t1, t2, t3; int late = 0;
        auto first = Callback<ICall>(&h, &Hears::On); OK(first && !Has<IAgileObject>(first.Get()));
        OK(source.Add(first.Get(), &t1) == S_OK && t1.value);
        source.Add(Callback<Implements<RuntimeClassFlags<ClassicCom>, ICall, FtmBase>>([&](IUnknown *, int) -> HRESULT { source.Add(Callback<ICall>([&](IUnknown *, int) { ++late; return S_OK; }).Get(), &t3); return S_OK; }).Get(), &t2);
        source.InvokeAll(nullptr, 4); OK(h.sum == 4 && !late && source.GetSize() == 3);      // who comes while it runs hears the next one
        source.Remove(t1); source.Remove(t2); source.InvokeAll(nullptr, 4); OK(h.sum == 4 && late == 1 && source.GetSize() == 1);
        source.Add(Callback<ICall>([&](IUnknown *, int) { return E_FAIL; }).Get(), &t1); OK(source.InvokeAll(nullptr, 1) == E_FAIL);
        OK(Has<IAgileObject>(Callback<Implements<RuntimeClassFlags<ClassicCom>, ICall, FtmBase>>([](IUnknown *, int) { return S_OK; }).Get()));
    }
    printf(bad ? "FAIL %d\n" : "PASS\n", bad); return bad != 0;
}
