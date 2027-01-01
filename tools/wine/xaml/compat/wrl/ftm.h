// SPDX-License-Identifier: MIT
// ftm.h: nisse's own version of WRL's FtmBase: a class that any thread may call (N-927t). From Microsoft's public reference.
#pragma once
#include <wrl/implements.h>
#include <objidl.h>

namespace Microsoft { namespace WRL {

class FtmBase : public Implements<RuntimeClassFlags<WinRtClassicComMix>, CloakedIid<IMarshal>> {
    using Super = Implements<RuntimeClassFlags<WinRtClassicComMix>, CloakedIid<IMarshal>>;
public:
    FtmBase() noexcept { ComPtr<IUnknown> made; if (SUCCEEDED(CoCreateFreeThreadedMarshaler(nullptr, made.GetAddressOf()))) made.As(&marshaler_); }
    bool CanCastTo(REFIID id, void **out) noexcept
    {
        if (InlineIsEqualGUID(id, __uuidof(IAgileObject))) { *out = static_cast<IMarshal *>(this); return true; }
        return Super::CanCastTo(id, out);
    }
    STDMETHOD(GetUnmarshalClass)(REFIID id, void *pv, DWORD to, void *more, DWORD flags, CLSID *out) override { return marshaler_ ? marshaler_->GetUnmarshalClass(id, pv, to, more, flags, out) : E_OUTOFMEMORY; }
    STDMETHOD(GetMarshalSizeMax)(REFIID id, void *pv, DWORD to, void *more, DWORD flags, DWORD *out) override { return marshaler_ ? marshaler_->GetMarshalSizeMax(id, pv, to, more, flags, out) : E_OUTOFMEMORY; }
    STDMETHOD(MarshalInterface)(IStream *s, REFIID id, void *pv, DWORD to, void *more, DWORD flags) override { return marshaler_ ? marshaler_->MarshalInterface(s, id, pv, to, more, flags) : E_OUTOFMEMORY; }
    STDMETHOD(UnmarshalInterface)(IStream *s, REFIID id, void **out) override { return marshaler_ ? marshaler_->UnmarshalInterface(s, id, out) : E_OUTOFMEMORY; }
    STDMETHOD(ReleaseMarshalData)(IStream *s) override { return marshaler_ ? marshaler_->ReleaseMarshalData(s) : E_OUTOFMEMORY; }
    STDMETHOD(DisconnectObject)(DWORD reserved) override { return marshaler_ ? marshaler_->DisconnectObject(reserved) : E_OUTOFMEMORY; }
    static HRESULT CreateGlobalInterfaceTable(IGlobalInterfaceTable **out) noexcept
    {
        return CoCreateInstance(CLSID_StdGlobalInterfaceTable, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IGlobalInterfaceTable), reinterpret_cast<void **>(out));
    }
protected:
    ComPtr<IMarshal> marshaler_;
};

template <typename... Ts> class AgileActivationFactory : public ActivationFactory<Ts..., FtmBase> {};

}} // Microsoft::WRL
