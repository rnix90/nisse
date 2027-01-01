// SPDX-License-Identifier: MIT
// Microsoft.Windows.Storage.h: the settings of an app with a package: those of Windows.Storage (N-927t). Made for the calls of WinUI's core; the numbers of the interfaces are nisse's own.
#pragma once
#include <windows.ui.xaml.h>
#include <windows.storage.h>
namespace ABI { namespace Microsoft { namespace Windows { namespace Storage {
using namespace ABI::Windows::Storage;
struct IApplicationDataStatics : public ABI::Windows::Storage::IApplicationDataStatics { HRESULT GetDefault(ABI::Windows::Storage::IApplicationData **data) { return get_Current(data); } };
}}}}
__CRT_UUID_DECL(ABI::Microsoft::Windows::Storage::IApplicationDataStatics, 0x5612147b, 0xe843, 0x45e3, 0x94, 0xd8, 0x06, 0x16, 0x9e, 0x3c, 0x8e, 0x17)
#define RuntimeClass_Microsoft_Windows_Storage_ApplicationData L"Windows.Storage.ApplicationData"
