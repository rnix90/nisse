// SPDX-License-Identifier: MIT
// async.h: nisse's own version of WRL's AsyncBase: the life of an operation that ends later (N-927t). From Microsoft's public reference.
#pragma once
#include <wrl/implements.h>
#include <wrl/event.h>
#include <asyncinfo.h>

// of winerror.h, as Microsoft's reference lists them
#ifndef E_ILLEGAL_STATE_CHANGE
#define E_ILLEGAL_STATE_CHANGE ((HRESULT)0x8000000DL)
#define E_ILLEGAL_METHOD_CALL ((HRESULT)0x8000000EL)
#define E_ILLEGAL_DELEGATE_ASSIGNMENT ((HRESULT)0x80000018L)
#endif

namespace Microsoft { namespace WRL {

enum AsyncResultType { SingleResult = 1, MultipleResults = 2 };
enum class CancelTransitionPolicy { RemainCanceled = 0, TransitionFromCanceled };
template <PCWSTR OpName = nullptr, int traceLevel = 0> struct AsyncOptions { static const PCWSTR opName; static const bool hasCausalityOptions = false; static const CancelTransitionPolicy CancelTransitionPolicy_ = CancelTransitionPolicy::RemainCanceled; };

template <PCWSTR OpName = nullptr> using AsyncCausalityOptions = AsyncOptions<OpName>;    // causality is a trace for debuggers; nisse has none

namespace Details {
    enum AsyncStatusInternal { _Created = -2, _Started = static_cast<int>(::AsyncStatus::Started), _Completed = static_cast<int>(::AsyncStatus::Completed), _Canceled = static_cast<int>(::AsyncStatus::Canceled),
                               _Error = static_cast<int>(::AsyncStatus::Error), _Closed = 4, _Undefined = 5 };
    template <typename T, typename Method> struct AsyncArgs;
    template <typename T, typename C, typename A, typename B, bool quiet> struct AsyncArgs<T, HRESULT (STDMETHODCALLTYPE C::*)(A, B) noexcept(quiet)> { using Operation = std::remove_pointer_t<A>; using Second = B; };
    template <typename T> struct AsyncArgsOf : AsyncArgs<T, decltype(&T::Invoke)> {};
    template <> struct AsyncArgsOf<Nil> { using Second = int; };
}

template <typename TComplete, typename TProgress = Details::Nil, AsyncResultType resultType = SingleResult, typename TOptions = AsyncOptions<>>
class AsyncBase : public Implements<IAsyncInfo> {
    using Operation = typename Details::AsyncArgsOf<TComplete>::Operation;
    using ProgressValue = typename Details::AsyncArgsOf<TProgress>::Second;
public:
    AsyncBase() noexcept { static std::atomic<unsigned int> ids{0}; do id_ = ++ids; while (!id_); }
    STDMETHOD(get_Id)(unsigned int *id) override { *id = id_; return CheckOpen(); }
    STDMETHOD(put_Id)(const unsigned int id) noexcept { if (!id) return E_INVALIDARG; if (status_ != Details::_Created) return E_ILLEGAL_METHOD_CALL; id_ = id; return S_OK; }
    STDMETHOD(get_Status)(::AsyncStatus *status) override
    {
        int s = status_; *status = ::AsyncStatus::Started;
        if (s == Details::_Closed) return E_ILLEGAL_METHOD_CALL;
        if (s != Details::_Created) *status = static_cast<::AsyncStatus>(s);
        return S_OK;
    }
    STDMETHOD(get_ErrorCode)(HRESULT *error) override { *error = S_OK; HRESULT hr = CheckOpen(); if (SUCCEEDED(hr)) *error = error_; return hr; }
    STDMETHOD(Cancel)() override
    {
        if (Transition(Details::_Canceled)) OnCancel();
        return S_OK;
    }
    STDMETHOD(Close)() override
    {
        int s = status_; if (s == Details::_Closed) return S_OK;
        if (s == Details::_Started || s == Details::_Created) return E_ILLEGAL_STATE_CHANGE;
        if (Transition(Details::_Closed)) OnClose();
        return S_OK;
    }
    STDMETHOD(PutOnComplete)(TComplete *call) noexcept
    {
        HRESULT hr = CheckValidStateForDelegateCall(); if (FAILED(hr)) return hr;
        if (put_.exchange(true)) return E_ILLEGAL_DELEGATE_ASSIGNMENT;
        complete_ = call; if (++ready_ == 2) Tell();    // the other half is the end itself: who comes second tells
        return S_OK;
    }
    STDMETHOD(GetOnComplete)(TComplete **call) noexcept { *call = nullptr; HRESULT hr = CheckValidStateForDelegateCall(); return FAILED(hr) ? hr : complete_ ? complete_.CopyTo(call) : S_OK; }
    template <typename P> HRESULT PutOnProgress(P *call) noexcept { HRESULT hr = CheckValidStateForDelegateCall(); if (SUCCEEDED(hr)) progress_ = call; return hr; }
    template <typename P> HRESULT GetOnProgress(P **call) noexcept { *call = nullptr; HRESULT hr = CheckValidStateForDelegateCall(); return FAILED(hr) ? hr : progress_ ? progress_.CopyTo(call) : S_OK; }
    HRESULT FireCompletion() noexcept { if (!ended_.exchange(true) && ++ready_ == 2) Tell(); return S_OK; }
    HRESULT FireProgress(const ProgressValue value) noexcept
    {
        if constexpr (!std::is_same<TProgress, Details::Nil>::value) { ComPtr<TProgress> call = progress_; if (call) return call->Invoke(This(), value); }
        return S_OK;
    }
protected:
    HRESULT Start() noexcept { int from = Details::_Created; if (!status_.compare_exchange_strong(from, Details::_Started)) return E_ILLEGAL_STATE_CHANGE; HRESULT hr = OnStart(); if (FAILED(hr)) TryTransitionToError(hr); return hr; }
    virtual HRESULT OnStart() = 0;
    virtual void OnClose() = 0;
    virtual void OnCancel() = 0;
    bool TryTransitionToCompleted(CancelTransitionPolicy = CancelTransitionPolicy::RemainCanceled) noexcept { return Transition(Details::_Completed); }
    bool TryTransitionToError(const HRESULT error, CancelTransitionPolicy = CancelTransitionPolicy::RemainCanceled) noexcept { error_ = error; return Transition(Details::_Error); }
    void CurrentStatus(Details::AsyncStatusInternal *s) const noexcept { *s = static_cast<Details::AsyncStatusInternal>(status_.load()); }
    void ErrorCode(HRESULT *error) const noexcept { *error = error_; }
    bool ContinueAsyncOperation() const noexcept { return status_ == Details::_Started; }
    HRESULT CheckValidStateForDelegateCall() const noexcept { return CheckOpen(); }
    HRESULT CheckValidStateForResultsCall() const noexcept
    {
        int s = status_; if (s == Details::_Closed) return E_ILLEGAL_METHOD_CALL;
        if (s == Details::_Error) return error_;
        return s == Details::_Completed || (resultType == MultipleResults && s == Details::_Started) ? S_OK : E_ILLEGAL_METHOD_CALL;
    }
private:
    HRESULT CheckOpen() const noexcept { return status_ == Details::_Closed ? E_ILLEGAL_METHOD_CALL : S_OK; }
    // started -> completed, canceled or failed -> closed
    bool Transition(int to) noexcept
    {
        int from = status_;
        do { if (to == Details::_Closed ? from <= Details::_Started : from != Details::_Started && !(from == Details::_Created && to == Details::_Canceled)) return false; if (from == Details::_Closed) return false; }
        while (!status_.compare_exchange_weak(from, to));
        return true;
    }
    Operation *This() noexcept { ComPtr<Operation> me; static_cast<IAsyncInfo *>(this)->QueryInterface(__uuidof(Operation), reinterpret_cast<void **>(me.GetAddressOf())); return me.Get(); }
    void Tell() noexcept
    {
        ComPtr<TComplete> call; call.Swap(complete_); if (!call) return;
        ::AsyncStatus s = ::AsyncStatus::Error; get_Status(&s); call->Invoke(This(), static_cast<typename Details::AsyncArgsOf<TComplete>::Second>(s));
    }
    std::atomic<int> status_{Details::_Created};
    std::atomic<HRESULT> error_{S_OK};
    std::atomic<int> ready_{0};
    std::atomic<bool> put_{false}, ended_{false};
    ComPtr<TComplete> complete_;
    ComPtr<TProgress> progress_;
    unsigned int id_;
};

}} // Microsoft::WRL
