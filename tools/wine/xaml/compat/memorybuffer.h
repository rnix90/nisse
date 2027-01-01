// SPDX-License-Identifier: MIT
// memorybuffer.h: the bytes of a memory buffer (the number is public, from Microsoft's reference) (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.h>
#include <unknwn.h>
namespace Windows { namespace Foundation {
MIDL_INTERFACE("5b0d3235-4dba-4d44-865e-8f1d0e4fd04d") IMemoryBufferByteAccess : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetBuffer(BYTE **value, UINT32 *capacity) = 0;
};
}}
__CRT_UUID_DECL(Windows::Foundation::IMemoryBufferByteAccess, 0x5b0d3235, 0x4dba, 0x4d44, 0x86, 0x5e, 0x8f, 0x1d, 0x0e, 0x4f, 0xd0, 0x4d)
