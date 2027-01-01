// SPDX-License-Identifier: MIT
// event.h: nisse's own version of WRL's Callback and EventSource (N-927t). From Microsoft's public reference.
#pragma once
#include <wrl/implements.h>
#include <wrl/ftm.h>
#include <eventtoken.h>
#include <memory>
#include <vector>

namespace Microsoft { namespace WRL {

enum InvokeMode { StopOnFirstError = 1, FireAll = 2 };
template <InvokeMode mode> struct InvokeModeOptions { static const InvokeMode invokeMode = mode; };

namespace Details {
    template <typename T> struct DelegateOf { using Interface = T; using Class = RuntimeClass<RuntimeClassFlags<Delegate>, T>; };
    template <unsigned int f, typename T, typename... More> struct DelegateOf<Implements<RuntimeClassFlags<f>, T, More...>> { using Interface = T; using Class = RuntimeClass<RuntimeClassFlags<f>, T, More...>; };
    template <typename T, typename... More> struct DelegateOf<Implements<T, More...>> { using Interface = T; using Class = RuntimeClass<RuntimeClassFlags<WinRtClassicComMix>, T, More...>; };

    template <typename Method> struct ArgTraits;
    template <typename C, bool quiet, typename... Args> struct ArgTraits<HRESULT (STDMETHODCALLTYPE C::*)(Args...) noexcept(quiet)> {
        static const int args = sizeof...(Args);
        template <int n, typename None, typename... A> struct At { using Type = None; };
        template <typename None, typename A, typename... More> struct At<0, None, A, More...> { using Type = A; };
        template <int n, typename None, typename A, typename... More> struct At<n, None, A, More...> : At<n - 1, None, More...> {};
        using Arg1Type = typename At<0, Nil, Args...>::Type; using Arg2Type = typename At<1, Nil, Args...>::Type;
    };
    template <typename T> struct ArgTraitsHelper { using Interface = typename DelegateOf<T>::Interface; using Traits = ArgTraits<decltype(&Interface::Invoke)>; };

    template <typename Class, typename F, typename Method> class Invoker;
    template <typename Class, typename F, typename C, bool quiet, typename... Args> class Invoker<Class, F, HRESULT (STDMETHODCALLTYPE C::*)(Args...) noexcept(quiet)> final : public Class {
    public:
        explicit Invoker(F &&f) : f_(static_cast<F &&>(f)) {}
        STDMETHOD(Invoke)(Args... args) override
        {
            if constexpr (std::is_void<decltype(f_(static_cast<Args &&>(args)...))>::value) { f_(static_cast<Args &&>(args)...); return S_OK; }
            else return f_(static_cast<Args &&>(args)...);
        }
    private:
        F f_;
    };
}

template <typename TDelegate, typename F> ComPtr<typename Details::DelegateOf<TDelegate>::Interface> Callback(F f)
{
    using Of = Details::DelegateOf<TDelegate>; using Made = Details::Invoker<typename Of::Class, F, decltype(&Of::Interface::Invoke)>;
    ComPtr<typename Of::Interface> out; ComPtr<Made> made = Make<Made>(static_cast<F &&>(f));
    if (made) out.Attach(static_cast<typename Of::Interface *>(made.Detach()));
    return out;
}
template <typename TDelegate, typename TObject, typename C, typename... Args> ComPtr<typename Details::DelegateOf<TDelegate>::Interface> Callback(TObject *object, HRESULT (C::*method)(Args...))
{
    return Callback<TDelegate>([object, method](Args... args) -> HRESULT { return (static_cast<C *>(object)->*method)(static_cast<Args &&>(args)...); });
}
#if defined(__i386__)
template <typename TDelegate, typename TObject, typename C, typename... Args> ComPtr<typename Details::DelegateOf<TDelegate>::Interface> Callback(TObject *object, HRESULT (STDMETHODCALLTYPE C::*method)(Args...))
{
    return Callback<TDelegate>([object, method](Args... args) -> HRESULT { return (static_cast<C *>(object)->*method)(static_cast<Args &&>(args)...); });
}
#endif

// EventSource: those who want to hear of an event. Everybody who was there when it began hears it, also when the list changes meanwhile.
template <typename TDelegate, typename TOptions = InvokeModeOptions<StopOnFirstError>> class EventSource {
    struct Listener { INT64 token; ComPtr<TDelegate> call; };
    using Listeners = std::shared_ptr<std::vector<Listener>>;
public:
    EventSource() noexcept {}
    EventSource(const EventSource &) = delete;
    EventSource &operator=(const EventSource &) = delete;
    HRESULT Add(TDelegate *call, EventRegistrationToken *token) noexcept
    {
        token->value = 0; if (!call) return E_INVALIDARG;
        Lock lock(lock_); auto list = list_ ? std::make_shared<std::vector<Listener>>(*list_) : std::make_shared<std::vector<Listener>>();
        token->value = ++last_; list->push_back({ token->value, call }); list_ = list; return S_OK;
    }
    HRESULT Remove(EventRegistrationToken token) noexcept
    {
        Listeners old; Lock lock(lock_); if (!list_) return S_OK;
        auto list = std::make_shared<std::vector<Listener>>(); for (auto &l : *list_) if (l.token != token.value) list->push_back(l);
        old = list_; list_ = list->empty() ? nullptr : list; return S_OK;
    }
    template <typename... Args> HRESULT InvokeAll(Args... args)
    {
        Listeners list; { Lock lock(lock_); list = list_; }
        HRESULT result = S_OK;
        if (list) for (auto &l : *list) {
            HRESULT hr = l.call->Invoke(args...); if (SUCCEEDED(hr)) continue;
            if (hr == RPC_E_DISCONNECTED || hr == HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE) || hr == JSCRIPT_E_CANTEXECUTE) { Remove({ l.token }); continue; }
            result = hr; if (TOptions::invokeMode == StopOnFirstError) break;
        }
        return TOptions::invokeMode == FireAll ? S_OK : result;
    }
    size_t GetSize() const noexcept { Lock lock(lock_); return list_ ? list_->size() : 0; }
private:
    struct Lock { SRWLOCK &l; explicit Lock(SRWLOCK &lock) noexcept : l(lock) { AcquireSRWLockExclusive(&l); } ~Lock() { ReleaseSRWLockExclusive(&l); } };
    static const HRESULT JSCRIPT_E_CANTEXECUTE = static_cast<HRESULT>(0x89020001L);
    mutable SRWLOCK lock_ = SRWLOCK_INIT;
    Listeners list_;
    INT64 last_ = 0;
};
template <typename TDelegate, typename TOptions = InvokeModeOptions<StopOnFirstError>> using AgileEventSource = EventSource<TDelegate, TOptions>;

}} // Microsoft::WRL
