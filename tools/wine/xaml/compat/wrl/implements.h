// SPDX-License-Identifier: MIT
// implements.h: nisse's own version of the part of WRL that mingw-w64 lacks: classes that implement COM and WinRT interfaces (N-927t).
// Written from Microsoft's public reference of WRL. Names and behavior follow the reference; the code is nisse's own.
#pragma once
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include <atomic>
#include <new>
#include <type_traits>
#include <utility>
#include <activation.h>
#include <weakreference.h>
#include <winstring.h>

#ifndef WrlFinal
#define WrlFinal final
#endif
#ifndef WrlSealed
#define WrlSealed final
#endif

namespace Microsoft { namespace WRL {

enum RuntimeClassType { WinRt = 1, ClassicCom = 2, WinRtClassicComMix = WinRt | ClassicCom, InhibitWeakReference = 4, Delegate = ClassicCom, InhibitFtmBase = 8, InhibitRoOriginateError = 16 };
template <unsigned int flags> struct RuntimeClassFlags { static const unsigned int value = flags; };
using InhibitWeakReferencePolicy = RuntimeClassFlags<WinRt | InhibitWeakReference>;

// the module counts its objects, so that the library stays loaded while there are some
class ModuleBase {
public:
    virtual ~ModuleBase() {}
    virtual unsigned long IncrementObjectCount() = 0;
    virtual unsigned long DecrementObjectCount() = 0;
    inline static ModuleBase *module_ = nullptr;
};
inline ModuleBase *GetModuleBase() noexcept { return ModuleBase::module_; }

template <typename... Ts> class ChainInterfaces {};
template <typename I> class CloakedIid {};
template <typename Derived, typename MixInType, bool hasImplements = false> class MixIn;
template <typename... Ts> class Implements;
template <typename... Ts> class RuntimeClass;

namespace Details {
    class Nil { public: unsigned long AddRef() { return 1; } unsigned long Release() { return 1; } };    // nothing; a ComPtr of it never holds any
    struct ImplementsBase {};
    struct RuntimeClassBase {};
    template <typename A, typename B> struct IsSame { static const bool value = std::is_same<A, B>::value; };

    template <typename T> constexpr T &&Forward(std::remove_reference_t<T> &v) noexcept { return static_cast<T &&>(v); }
    template <typename T> constexpr T &&Forward(std::remove_reference_t<T> &&v) noexcept { return static_cast<T &&>(v); }
    template <typename T> constexpr std::remove_reference_t<T> &&Move(T &&v) noexcept { return static_cast<std::remove_reference_t<T> &&>(v); }

    template <typename T> T ReadValueFromPointerNoFence(const volatile T *from) noexcept
    {
        static_assert(sizeof(T) == sizeof(INT_PTR), "a value of the size of a pointer");
        T value; *reinterpret_cast<INT_PTR *>(&value) = __atomic_load_n(reinterpret_cast<const volatile INT_PTR *>(from), __ATOMIC_RELAXED);
        return value;
    }

    template <typename I> struct Hold : I {};     // its own class for each interface, so that one may be the base of another

    // what one entry of a list of interfaces is: the class to inherit from, which ids it answers to, and which it tells about
    template <typename T, typename = void> struct Entry {
        using Base = Hold<T>;
        static const bool inspectable = std::is_base_of<IInspectable, T>::value;
        static IUnknown *Unknown(Base *b) noexcept { return reinterpret_cast<IUnknown *>(static_cast<T *>(b)); }
        static bool Cast(Base *b, REFIID id, void **out) noexcept { if (!InlineIsEqualGUID(id, __uuidof(T))) return false; *out = static_cast<T *>(b); return true; }
        static void Tell(Base *, IID *ids, ULONG &n) noexcept { if (inspectable) { if (ids) ids[n] = __uuidof(T); ++n; } }
    };
    template <typename T> struct Entry<CloakedIid<T>> : Entry<T> {
        static void Tell(typename Entry<T>::Base *, IID *, ULONG &) noexcept {}
    };
    template <typename First, typename... Rest> struct Entry<ChainInterfaces<First, Rest...>> {
        using Base = Hold<First>;
        static const bool inspectable = std::is_base_of<IInspectable, First>::value;
        static IUnknown *Unknown(Base *b) noexcept { return reinterpret_cast<IUnknown *>(static_cast<First *>(b)); }
        template <typename T> static bool One(Base *b, REFIID id, void **out) noexcept
        {
            if constexpr (std::is_same<T, Nil>::value) return false;
            else { if (!InlineIsEqualGUID(id, __uuidof(T))) return false; *out = static_cast<T *>(static_cast<First *>(b)); return true; }
        }
        template <typename T> static void Say(IID *ids, ULONG &n) noexcept
        {
            if constexpr (std::is_base_of<IInspectable, T>::value) { if (ids) ids[n] = __uuidof(T); ++n; }
        }
        static bool Cast(Base *b, REFIID id, void **out) noexcept { return One<First>(b, id, out) || (One<Rest>(b, id, out) || ...); }
        static void Tell(Base *, IID *ids, ULONG &n) noexcept { Say<First>(ids, n); (Say<Rest>(ids, n), ...); }
    };
    // a class with a list of its own
    template <typename T> struct Entry<T, std::enable_if_t<std::is_base_of<ImplementsBase, T>::value>> {
        using Base = T;
        static const bool inspectable = T::hasInspectable;
        static IUnknown *Unknown(Base *b) noexcept { return b->T::FirstUnknown(); }
        static bool Cast(Base *b, REFIID id, void **out) noexcept { return b->T::CanCastTo(id, out); }
        static void Tell(Base *b, IID *ids, ULONG &n) noexcept { b->T::FillIids(ids, n); }
    };
    template <typename D, typename M, bool b> struct Entry<MixIn<D, M, b>> {
        using Base = MixIn<D, M, b>;
        static const bool inspectable = Base::inspectable;
        static IUnknown *Unknown(Base *m) noexcept { return m->MixUnknown(); }
        static bool Cast(Base *m, REFIID id, void **out) noexcept { return m->MixCast(id, out); }
        static void Tell(Base *m, IID *ids, ULONG &n) noexcept { m->MixTell(ids, n); }
    };
    template <> struct Entry<Nil> {     // only inside of a ChainInterfaces; a list leaves it out
        struct Base {};
        static const bool inspectable = false;
        static IUnknown *Unknown(Base *) noexcept { return nullptr; }
        static bool Cast(Base *, REFIID, void **) noexcept { return false; }
        static void Tell(Base *, IID *, ULONG &) noexcept {}
    };

    // the list itself
    template <unsigned int flags, typename... Ts> class List : public ImplementsBase, public Entry<Ts>::Base... {
    public:
        using ClassFlags = RuntimeClassFlags<flags>;
        static const bool hasInspectable = (Entry<Ts>::inspectable || ...);
        IUnknown *FirstUnknown() noexcept { IUnknown *u = nullptr; (void)((u = Entry<Ts>::Unknown(static_cast<typename Entry<Ts>::Base *>(this))) || ...); return u; }
        IUnknown *FirstInspectable() noexcept
        {
            IUnknown *u = nullptr;
            (void)((Entry<Ts>::inspectable && (u = Entry<Ts>::Unknown(static_cast<typename Entry<Ts>::Base *>(this)))) || ...);
            return u;
        }
        bool CanCastTo(REFIID id, void **out) noexcept { return (Entry<Ts>::Cast(static_cast<typename Entry<Ts>::Base *>(this), id, out) || ...); }
        void FillIids(IID *ids, ULONG &n) noexcept { (Entry<Ts>::Tell(static_cast<typename Entry<Ts>::Base *>(this), ids, n), ...); }
    };

    // a template with empty places fills them with Nil, often more than one
    template <typename... Ts> struct Pack {};
    template <unsigned int flags, typename Done, typename... Ts> struct Without;
    template <unsigned int flags, typename... Done> struct Without<flags, Pack<Done...>> { using Type = List<flags, Done...>; };
    template <unsigned int flags, typename... Done, typename... Ts> struct Without<flags, Pack<Done...>, Nil, Ts...> : Without<flags, Pack<Done...>, Ts...> {};
    template <unsigned int flags, typename... Done, typename T, typename... Ts> struct Without<flags, Pack<Done...>, T, Ts...> : Without<flags, Pack<Done..., T>, Ts...> {};
    template <unsigned int flags, typename... Ts> using Listed = typename Without<flags, Pack<>, Ts...>::Type;
}

template <typename... Ts> class Implements : public Details::Listed<WinRt, Ts...> {};
template <unsigned int flags, typename... Ts> class Implements<RuntimeClassFlags<flags>, Ts...> : public Details::Listed<flags, Ts...> {};

// a mark in the list: the class also inherits from MixInType, and that answers as well
template <typename Derived, typename MixInType, bool hasImplements> class MixIn {
    static const bool list = std::is_base_of<Details::ImplementsBase, MixInType>::value;
    template <typename M, bool l> struct Tells { static const bool value = std::is_base_of<IInspectable, M>::value; };
    template <typename M> struct Tells<M, true> { static const bool value = M::hasInspectable; };
public:
    static const bool inspectable = Tells<MixInType, list>::value;
    IUnknown *MixUnknown() noexcept { if constexpr (list) return Other()->MixInType::FirstUnknown(); else return reinterpret_cast<IUnknown *>(Other()); }
    bool MixCast(REFIID id, void **out) noexcept
    {
        if constexpr (list) return Other()->MixInType::CanCastTo(id, out);
        else { if (!InlineIsEqualGUID(id, __uuidof(MixInType))) return false; *out = Other(); return true; }
    }
    void MixTell(IID *ids, ULONG &n) noexcept { if constexpr (list) Other()->MixInType::FillIids(ids, n); }
private:
    MixInType *Other() noexcept { return static_cast<MixInType *>(static_cast<Derived *>(this)); }
};

namespace Details {
    class CountedBase {
    public:
        virtual bool TryAddRef() noexcept = 0;
    };

    // stands for an object without keeping it. The object takes itself out under the lock when its last reference goes.
    class WeakReferenceImpl final : public ::IWeakReference {
    public:
        WeakReferenceImpl(CountedBase *count, IUnknown *unknown) noexcept : count_(count), unknown_(unknown) {}
        STDMETHOD(QueryInterface)(REFIID id, void **out) override
        {
            if (!out) return E_POINTER;
            if (InlineIsEqualGUID(id, __uuidof(IUnknown)) || InlineIsEqualGUID(id, __uuidof(IWeakReference))) { *out = static_cast<IWeakReference *>(this); AddRef(); return S_OK; }
            *out = nullptr; return E_NOINTERFACE;
        }
        STDMETHOD_(ULONG, AddRef)() override { return ++refs_; }
        STDMETHOD_(ULONG, Release)() override { ULONG left = --refs_; if (!left) delete this; return left; }
        STDMETHOD(Resolve)(REFIID id, IInspectable **out) override
        {
            *out = nullptr;
            AcquireSRWLockExclusive(&lock_);
            IUnknown *keep = count_ && count_->TryAddRef() ? unknown_ : nullptr;
            ReleaseSRWLockExclusive(&lock_);
            if (!keep) return S_OK;     // gone: success, and nothing
            HRESULT hr = keep->QueryInterface(id, reinterpret_cast<void **>(out));
            keep->Release(); return hr;
        }
        void Gone() noexcept { AcquireSRWLockExclusive(&lock_); count_ = nullptr; ReleaseSRWLockExclusive(&lock_); }
    private:
        ~WeakReferenceImpl() {}
        std::atomic<ULONG> refs_{1};
        SRWLOCK lock_ = SRWLOCK_INIT;
        CountedBase *count_;
        IUnknown *unknown_;
    };

    struct NoWeak {
        bool CastWeak(REFIID, void **) noexcept { return false; }
        void GoneWeak() noexcept {}
    };
    struct HasWeak : ::IWeakReferenceSource {
        std::atomic<WeakReferenceImpl *> weak_{nullptr};
        bool CastWeak(REFIID id, void **out) noexcept { if (!InlineIsEqualGUID(id, __uuidof(IWeakReferenceSource))) return false; *out = static_cast<IWeakReferenceSource *>(this); return true; }
        void GoneWeak() noexcept { if (WeakReferenceImpl *w = weak_.exchange(nullptr)) { w->Gone(); w->Release(); } }
        HRESULT GiveWeak(CountedBase *count, IUnknown *unknown, IWeakReference **out) noexcept
        {
            WeakReferenceImpl *w = weak_.load();
            if (!w) {
                WeakReferenceImpl *made = new (std::nothrow) WeakReferenceImpl(count, unknown);
                if (!made) { *out = nullptr; return E_OUTOFMEMORY; }
                if (weak_.compare_exchange_strong(w, made)) w = made; else made->Release();
            }
            w->AddRef(); *out = w; return S_OK;
        }
    };

    template <unsigned int flags> using WeakBase = std::conditional_t<(flags & WinRt) && !(flags & InhibitWeakReference), HasWeak, NoWeak>;

    template <typename Impl> class RuntimeClassImpl : public RuntimeClassBase, public Impl, public WeakBase<Impl::ClassFlags::value>, private CountedBase {
        static const bool weak = std::is_same<WeakBase<Impl::ClassFlags::value>, HasWeak>::value;
    public:
        using RuntimeClassT = RuntimeClassImpl;
        RuntimeClassImpl() noexcept { if (ModuleBase *m = GetModuleBase()) m->IncrementObjectCount(); }
        RuntimeClassImpl(const RuntimeClassImpl &) = delete;
        RuntimeClassImpl &operator=(const RuntimeClassImpl &) = delete;
        virtual ~RuntimeClassImpl() { this->GoneWeak(); if (ModuleBase *m = GetModuleBase()) m->DecrementObjectCount(); }
        HRESULT RuntimeClassInitialize() noexcept { return S_OK; }

        STDMETHOD(QueryInterface)(REFIID id, void **out)
        {
            if (!out) return E_POINTER;
            *out = nullptr;
            if (InlineIsEqualGUID(id, __uuidof(IUnknown))) *out = this->FirstUnknown();
            else if (Impl::hasInspectable && InlineIsEqualGUID(id, __uuidof(IInspectable))) *out = this->FirstInspectable();
            else if (!this->CanCastTo(id, out) && !this->CastWeak(id, out)) return E_NOINTERFACE;
            if (!*out) return E_NOINTERFACE;
            AddRef(); return S_OK;
        }
        STDMETHOD_(ULONG, AddRef)() { return static_cast<ULONG>(++refs_); }
        STDMETHOD_(ULONG, Release)()
        {
            long left = --refs_;
            if (left) return static_cast<ULONG>(left);
            this->GoneWeak(); refs_ = -(LONG_MAX / 2);   // what its own end still takes and gives back does not end it twice
            delete this; return 0;
        }
        // for classes that count themselves and end themselves
        ULONG GetRefCount() const noexcept { return static_cast<ULONG>(refs_.load()); }
        ULONG InternalAddRef() noexcept { return static_cast<ULONG>(++refs_); }
        ULONG InternalRelease() noexcept { return static_cast<ULONG>(--refs_); }
        STDMETHOD(GetIids)(ULONG *count, IID **ids)
        {
            ULONG n = 0; *ids = nullptr; *count = 0; this->FillIids(nullptr, n);
            if (!n) return S_OK;
            IID *list = static_cast<IID *>(CoTaskMemAlloc(n * sizeof(IID))); if (!list) return E_OUTOFMEMORY;
            n = 0; this->FillIids(list, n); *ids = list; *count = n; return S_OK;
        }
        STDMETHOD(GetRuntimeClassName)(HSTRING *name) { *name = nullptr; return E_NOTIMPL; }
        STDMETHOD(GetTrustLevel)(TrustLevel *level) { *level = BaseTrust; return S_OK; }
        STDMETHOD(GetWeakReference)(IWeakReference **out)
        {
            if constexpr (weak) return this->GiveWeak(this, this->FirstUnknown(), out); else { *out = nullptr; return E_NOTIMPL; }
        }
    protected:
        std::atomic<long> refs_{1};
    private:
        bool TryAddRef() noexcept override { long n = refs_.load(); while (n > 0) if (refs_.compare_exchange_weak(n, n + 1)) return true; return false; }
    };

    template <typename T> class MakeAllocator {
    public:
        MakeAllocator() noexcept {}
        ~MakeAllocator() noexcept { if (buffer_) ::operator delete(buffer_); }
        void *Allocate() noexcept { return buffer_ = ::operator new(sizeof(T), std::nothrow); }
        void Detach() noexcept { buffer_ = nullptr; }
    private:
        void *buffer_ = nullptr;
    };
}

template <typename... Ts> class RuntimeClass : public Details::RuntimeClassImpl<Implements<Ts...>> {};

template <typename T, typename... TArgs> ComPtr<T> Make(TArgs &&...args)
{
    ComPtr<T> made; Details::MakeAllocator<T> memory;
    if (void *at = memory.Allocate()) { T *object = new (at) T(Details::Forward<TArgs>(args)...); memory.Detach(); made.Attach(object); }
    return made;
}

template <typename T, typename I, typename... TArgs> HRESULT MakeAndInitialize(I **out, TArgs &&...args)
{
    *out = nullptr;
    Details::MakeAllocator<T> memory; void *at = memory.Allocate(); if (!at) return E_OUTOFMEMORY;
    ComPtr<T> made; made.Attach(new (at) T()); memory.Detach();
    HRESULT hr = made->RuntimeClassInitialize(Details::Forward<TArgs>(args)...); if (FAILED(hr)) return hr;
    if constexpr (std::is_convertible<T *, I *>::value) { *out = made.Detach(); return S_OK; }
    else return made->QueryInterface(__uuidof(I), reinterpret_cast<void **>(out));
}
template <typename T, typename I, typename... TArgs> HRESULT MakeAndInitialize(Details::ComPtrRef<ComPtr<I>> out, TArgs &&...args)
{
    return MakeAndInitialize<T, I>(out.ReleaseAndGetAddressOf(), Details::Forward<TArgs>(args)...);
}

// WeakRef: a pointer to what stands for an object; asking it for the object gives null when that is gone
class WeakRef : public ComPtr<IWeakReference> {
public:
    WeakRef() noexcept {}
    WeakRef(decltype(nullptr)) noexcept {}
    WeakRef(IWeakReference *p) noexcept : ComPtr<IWeakReference>(p) {}
    WeakRef(const ComPtr<IWeakReference> &p) noexcept : ComPtr<IWeakReference>(p) {}
    WeakRef(const WeakRef &) = default;
    WeakRef(WeakRef &&p) noexcept : ComPtr<IWeakReference>(static_cast<ComPtr<IWeakReference> &&>(p)) {}
    WeakRef &operator=(const WeakRef &) = default;
    WeakRef *operator&() noexcept { return this; }
    template <typename U> HRESULT As(ComPtr<U> *p) const noexcept { return Get()->Resolve(__uuidof(U), reinterpret_cast<IInspectable **>(p->ReleaseAndGetAddressOf())); }
    template <typename U> HRESULT As(Details::ComPtrRef<ComPtr<U>> p) const noexcept { return Get()->Resolve(__uuidof(U), reinterpret_cast<IInspectable **>(p.ReleaseAndGetAddressOf())); }
    HRESULT AsIID(REFIID id, ComPtr<IInspectable> *p) const noexcept { return Get()->Resolve(id, p->ReleaseAndGetAddressOf()); }
    HRESULT CopyTo(REFIID id, IInspectable **p) const noexcept { return Get()->Resolve(id, p); }
    template <typename U> HRESULT CopyTo(U **p) const noexcept { return Get()->Resolve(__uuidof(U), reinterpret_cast<IInspectable **>(p)); }
    HRESULT CopyTo(IWeakReference **p) const noexcept { return ComPtr<IWeakReference>::CopyTo(p); }
};
template <typename T> HRESULT AsWeak(T *p, WeakRef *out) noexcept
{
    ComPtr<IWeakReferenceSource> source; HRESULT hr = p->QueryInterface(__uuidof(IWeakReferenceSource), reinterpret_cast<void **>(source.GetAddressOf()));
    return FAILED(hr) ? hr : source->GetWeakReference(out->ReleaseAndGetAddressOf());
}

// factories
template <typename... Ts> class ActivationFactory : public Details::RuntimeClassImpl<Implements<RuntimeClassFlags<WinRtClassicComMix | InhibitWeakReference>, IActivationFactory, Ts...>> {
public:
    STDMETHOD(ActivateInstance)(IInspectable **out) { *out = nullptr; return E_NOTIMPL; }
};
template <typename T, typename... Ts> class SimpleActivationFactory : public ActivationFactory<Ts...> {
public:
    STDMETHOD(ActivateInstance)(IInspectable **out) { return MakeAndInitialize<T, IInspectable>(out); }
};
template <typename... Ts> class ClassFactory : public Details::RuntimeClassImpl<Implements<RuntimeClassFlags<ClassicCom>, IClassFactory, Ts...>> {
public:
    STDMETHOD(CreateInstance)(IUnknown *, REFIID, void **out) { *out = nullptr; return E_NOTIMPL; }
    STDMETHOD(LockServer)(BOOL lock) { if (ModuleBase *m = GetModuleBase()) { if (lock) m->IncrementObjectCount(); else m->DecrementObjectCount(); } return S_OK; }
};
template <typename T, typename... Ts> class SimpleClassFactory : public ClassFactory<Ts...> {
public:
    STDMETHOD(CreateInstance)(IUnknown *outer, REFIID id, void **out)
    {
        *out = nullptr; if (outer) return CLASS_E_NOAGGREGATION;
        ComPtr<T> made; HRESULT hr = MakeAndInitialize<T, T>(made.GetAddressOf()); return FAILED(hr) ? hr : made->QueryInterface(id, out);
    }
};

}} // Microsoft::WRL

#define NISSE_WRL_NAMES(name, trust) \
    public: \
        static const wchar_t *InternalGetRuntimeClassName() noexcept { return name; } \
        static TrustLevel InternalGetTrustLevel() noexcept { return trust; } \
        STDMETHOD(GetRuntimeClassName)(HSTRING *out) override { const wchar_t *text = InternalGetRuntimeClassName(); return ::WindowsCreateString(text, static_cast<UINT32>(::wcslen(text)), out); } \
        STDMETHOD(GetTrustLevel)(TrustLevel *out) override { *out = InternalGetTrustLevel(); return S_OK; } \
        STDMETHOD(GetIids)(ULONG *count, IID **ids) override { return RuntimeClassT::GetIids(count, ids); } \
        STDMETHOD(QueryInterface)(REFIID id, void **out) override { return RuntimeClassT::QueryInterface(id, out); } \
        STDMETHOD_(ULONG, AddRef)() override { return RuntimeClassT::AddRef(); } \
        STDMETHOD_(ULONG, Release)() override { return RuntimeClassT::Release(); } \
    private:
#define InspectableClass(name, trust) NISSE_WRL_NAMES(name, trust)
#define InspectableClassStatic(name, trust) NISSE_WRL_NAMES(name, trust)
#define MixInHelper()
