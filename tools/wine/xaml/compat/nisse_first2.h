// SPDX-License-Identifier: MIT
// nisse_first2.h: read before every file of WinUI's core, for a compiler that is not Microsoft's (N-927t)
#pragma once
#ifdef __cplusplus
// all that Windows 11 describes; the descriptions are nisse's own, and some need the newest number
#undef WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION
#define WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION 0x130000
#include <tchar.h>
#include <windows.h>
#include <inspectable.h>
#include <asyncinfo.h>
#include <winstring.h>
#define __WINSTRING_H_    // what WIL asks for
#ifndef E_CHANGED_STATE
#define E_CHANGED_STATE ((HRESULT)0x8000000CL)
#endif
#define NISSE_FLAGS(E) \
    constexpr E operator~(E a) noexcept { return static_cast<E>(~static_cast<unsigned int>(a)); } \
    constexpr E operator|(E a, E b) noexcept { return static_cast<E>(static_cast<unsigned int>(a) | static_cast<unsigned int>(b)); } \
    constexpr E operator&(E a, E b) noexcept { return static_cast<E>(static_cast<unsigned int>(a) & static_cast<unsigned int>(b)); } \
    constexpr E operator^(E a, E b) noexcept { return static_cast<E>(static_cast<unsigned int>(a) ^ static_cast<unsigned int>(b)); } \
    inline E &operator|=(E &a, E b) noexcept { return a = a | b; } \
    inline E &operator&=(E &a, E b) noexcept { return a = a & b; } \
    inline E &operator^=(E &a, E b) noexcept { return a = a ^ b; }
// mingw-w64's assigns the value to itself, which a const one cannot do
#undef UNREFERENCED_PARAMETER
#define UNREFERENCED_PARAMETER(x) ((void)(x))
#undef DBG_UNREFERENCED_PARAMETER
#define DBG_UNREFERENCED_PARAMETER(x) ((void)(x))
#undef DBG_UNREFERENCED_LOCAL_VARIABLE
#define DBG_UNREFERENCED_LOCAL_VARIABLE(x) ((void)(x))
// notes for Microsoft's checker that mingw-w64 does not know
#define __deref
#define __deref_ecount(n)
#define __deref_inout_ecount(n)
#define __ecount_opt(n)
#define __bcount(n)
#define __in_ecount_z(n)
#define __in_ecount_z_opt(n)
#define __in_xcount(n)
#define __out_bcount_full_opt(n)
#define __maybenull
#define __range(a, b)
#define __format_string
#define __control_entrypoint(x)
#define __pre_deref_except_maybenull
#define __override
#define __fallthrough
#define __analysis_assume(x)
#define _Acquires_lock_(x)
#define _Acquires_shared_lock_(x)
#define _Releases_lock_(x)
#define _Guarded_by_(x)
#define _Inexpressible_(x)
#define _Deref_pre_z_
#define _Deref_post_opt_count_(n)
#define _Maybenull_impl_
// The numbers of generic types for values are worked out from a name; Microsoft's headers mark the structs that take part.
namespace Windows { namespace Foundation { namespace Collections { template <class T> struct is_foundation_struct { enum { value = 0 }; }; } } }
namespace ABI { namespace Windows { namespace Foundation { namespace Collections { template <class T> struct is_foundation_struct { enum { value = 0 }; }; } } } }
#include <windows.ui.xaml.h>
#include <windows.devices.input.h>
#include <windows.ui.viewmanagement.core.h>
#include <windows.media.playback.h>
#include <restrictederrorinfo.h>
#include <windows.ui.composition.interop.h>
namespace ABI { namespace Windows { namespace UI { namespace Composition { using ICompositorSwapChainInterop = ICompositorInterop; } } } }    // the same three makers
// Microsoft's headers name these two without the I of an interface
namespace ABI { namespace Windows { namespace Foundation { namespace Collections {
template <class T> using VectorChangedEventHandler = IVectorChangedEventHandler<T>;
template <class K, class V> using MapChangedEventHandler = IMapChangedEventHandler<K, V>;
} } } }
// and bring these along
#include <list>
#include <deque>
#include <map>
#include <queue>
// Microsoft's headers have both under this name too, and the names of interfaces as text
namespace ABI { namespace Windows { namespace Foundation { using ::AsyncStatus; using ::IAsyncInfo; } } }
extern const __declspec(selectany) WCHAR InterfaceName_Windows_Foundation_IAsyncAction[] = L"Windows.Foundation.IAsyncAction";
extern const __declspec(selectany) WCHAR InterfaceName_Windows_UI_Xaml_Controls_ILayoutDataInfoProvider[] = L"Windows.UI.Xaml.Controls.ILayoutDataInfoProvider";
#endif
