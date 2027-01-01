// SPDX-License-Identifier: MIT
// atlbase.h: the little of Microsoft's ATL that WinUI's core stands on: counted COM objects with a table of interfaces (N-927t). From the public reference.
#pragma once
#include <windows.h>
#include <unknwn.h>
#include <new>

namespace ATL {

struct CComModule {};
struct CComSingleThreadModel { static ULONG Up(LONG *n) noexcept { return ++*n; } static ULONG Down(LONG *n) noexcept { return --*n; } };
struct CComMultiThreadModel { static ULONG Up(LONG *n) noexcept { return InterlockedIncrement(n); } static ULONG Down(LONG *n) noexcept { return InterlockedDecrement(n); } };

template <typename Model> class CComObjectRootEx {
public:
    HRESULT FinalConstruct() noexcept { return S_OK; }
    void FinalRelease() noexcept {}
protected:
    ULONG InternalAddRef() noexcept { return Model::Up(&count_); }
    ULONG InternalRelease() noexcept { return Model::Down(&count_); }
    LONG count_ = 0;
};

// starts with a count of none, as the reference says: who makes one adds the first reference
template <typename Base> class CComObject final : public Base {
public:
    static HRESULT CreateInstance(CComObject **object) noexcept
    {
        *object = nullptr; CComObject *made = new (std::nothrow) CComObject; if (!made) return E_OUTOFMEMORY;
        made->InternalAddRef(); HRESULT hr = made->FinalConstruct(); made->InternalRelease();
        if (FAILED(hr)) delete made; else *object = made;
        return hr;
    }
    STDMETHOD_(ULONG, AddRef)() override { return this->InternalAddRef(); }
    STDMETHOD_(ULONG, Release)() override { ULONG left = this->InternalRelease(); if (!left) { this->count_ = 1; this->FinalRelease(); delete this; } return left; }
    STDMETHOD(QueryInterface)(REFIID iid, void **object) override { return this->FindInterface(iid, object); }
};

} // ATL
using namespace ATL;

#define DECLARE_NOT_AGGREGATABLE(x)
#define DECLARE_PROTECT_FINAL_CONSTRUCT()
#define BEGIN_COM_MAP(x) public: HRESULT FindInterface(REFIID iid, void **object) noexcept { if (!object) return E_POINTER; *object = nullptr; IUnknown *first = nullptr; (void)first;
#define COM_INTERFACE_ENTRY(x) if (!first) first = static_cast<x *>(this); if (iid == __uuidof(x)) { static_cast<x *>(this)->AddRef(); *object = static_cast<x *>(this); return S_OK; }
#define END_COM_MAP() if (iid == __uuidof(IUnknown)) { first->AddRef(); *object = first; return S_OK; } return E_NOINTERFACE; }
