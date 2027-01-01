// SPDX-License-Identifier: MIT
// module.h: nisse's own version of WRL's Module: the classes that a library offers (N-927t). From Microsoft's public reference.
#pragma once
#include <wrl/implements.h>
#include <wrl/ftm.h>

namespace Microsoft { namespace WRL {

enum ModuleType { InProc = 1, OutOfProc = 2, DisableCaching = 4, InProcDisableCaching = InProc | DisableCaching, OutOfProcDisableCaching = OutOfProc | DisableCaching };

namespace Details {
    // one class on offer; the entries find one another when the library starts
    struct Offer {
        const wchar_t *(*name)();                   // for WinRT
        const CLSID *id;                            // for COM
        HRESULT (*make)(REFIID, void **);
        Offer *next;
        inline static Offer *first = nullptr;
        Offer(const wchar_t *(*n)(), const CLSID *i, HRESULT (*m)(REFIID, void **)) noexcept : name(n), id(i), make(m), next(first) { first = this; }
    };
    template <typename F> HRESULT MakeFactory(REFIID id, void **out) { *out = nullptr; ComPtr<F> f = Make<F>(); return f ? f->QueryInterface(id, out) : E_OUTOFMEMORY; }
}

template <unsigned int type> class Module : public ModuleBase {
public:
    static Module &GetModule() noexcept { static Module one; return one; }
    static Module &Create() noexcept { return GetModule(); }
    unsigned long IncrementObjectCount() override { return ++count_; }
    unsigned long DecrementObjectCount() override { return --count_; }
    unsigned long GetObjectCount() const noexcept { return count_; }
    bool Terminate() noexcept { return count_ == 0; }
    HRESULT GetActivationFactory(HSTRING name, IActivationFactory **out) noexcept
    {
        *out = nullptr; const wchar_t *text = WindowsGetStringRawBuffer(name, nullptr);
        for (auto *o = Details::Offer::first; o; o = o->next) if (o->name && !wcscmp(o->name(), text)) return o->make(__uuidof(IActivationFactory), reinterpret_cast<void **>(out));
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    template <typename I> HRESULT GetActivationFactory(HSTRING name, Details::ComPtrRef<ComPtr<I>> out) noexcept { return GetActivationFactory(name, reinterpret_cast<IActivationFactory **>(out.ReleaseAndGetAddressOf())); }
    HRESULT GetClassObject(REFCLSID id, REFIID wanted, void **out) noexcept
    {
        *out = nullptr;
        for (auto *o = Details::Offer::first; o; o = o->next) if (o->id && InlineIsEqualGUID(*o->id, id)) return o->make(wanted, out);
        return CLASS_E_CLASSNOTAVAILABLE;
    }
private:
    Module() noexcept { module_ = this; }
    std::atomic<unsigned long> count_{0};
};

}} // Microsoft::WRL

#define ActivatableClassWithFactory(name, factory) static ::Microsoft::WRL::Details::Offer nisse_offer_##name(&name::InternalGetRuntimeClassName, nullptr, &::Microsoft::WRL::Details::MakeFactory<factory>);
#define ActivatableClass(name) ActivatableClassWithFactory(name, ::Microsoft::WRL::SimpleActivationFactory<name>)
#define ActivatableStaticOnlyFactory(factory) ActivatableClassWithFactory(factory, factory)
#define CoCreatableClassWithFactory(name, factory) static ::Microsoft::WRL::Details::Offer nisse_offer_##name(nullptr, &__uuidof(name), &::Microsoft::WRL::Details::MakeFactory<factory>);
#define CoCreatableClass(name) CoCreatableClassWithFactory(name, ::Microsoft::WRL::SimpleClassFactory<name>)
