// SPDX-License-Identifier: MIT
// nisse_first2.h: read before every file of WinUI's core, for a compiler that is not Microsoft's (N-927t)
#pragma once
#ifdef __cplusplus
// all that Windows 11 describes; the descriptions are nisse's own, and some need the newest number
#undef WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION
#define WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION 0x130000
#define WINDOWS_FOUNDATION_COLLECTIONS_H    // what the core asks for
#include <tchar.h>
#include <cfloat>
#include <windows.h>
#undef GetClassName    // a method here, and the same word in every file
#include <inspectable.h>
#include <asyncinfo.h>
#include <winstring.h>
#define __WINSTRING_H_    // what WIL asks for
#ifndef RO_E_CLOSED
#define RO_E_CLOSED ((HRESULT)0x80000013L)
#endif
#ifndef RO_E_CHANGE_NOTIFICATION_IN_PROGRESS
#define RO_E_CHANGE_NOTIFICATION_IN_PROGRESS ((HRESULT)0x80000015L)
#endif
#ifndef E_CHANGED_STATE
#define E_CHANGED_STATE ((HRESULT)0x8000000CL)
#endif
#ifndef UI_E_OBJECT_SEALED
#define UI_E_OBJECT_SEALED ((HRESULT)0x802A0004L)
#endif
#ifndef E_ASYNC_OPERATION_NOT_STARTED
#define E_ASYNC_OPERATION_NOT_STARTED ((HRESULT)0x80000019L)
#endif
#ifndef _MAX_ITOSTR_BASE10_COUNT
#define _MAX_ITOSTR_BASE10_COUNT (1 + 10 + 1)
#endif
#define DWRITE_DECLARE_INTERFACE(id) DECLSPEC_UUID(id) DECLSPEC_NOVTABLE
#define DX_DECLARE_INTERFACE(id) DECLSPEC_UUID(id) DECLSPEC_NOVTABLE
#include <winmeta.h>
// mingw-w64's takes one word only, and a type may have commas
#undef __uuidof
#define __uuidof(...) __mingw_uuidof<__typeof(__VA_ARGS__)>()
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
#include <windows.globalization.h>
#include <restrictederrorinfo.h>
#include <roerrorapi.h>
#include <windows.media.mediaproperties.h>
inline BOOL RoTransformError(HRESULT, HRESULT now, HSTRING text) noexcept { return RoOriginateError(now, text); }
#include <windows.applicationmodel.datatransfer.dragdrop.core.h>
#include <roapi.h>
#include <windows.ui.composition.interop.h>
namespace ABI { namespace Windows { namespace UI { namespace Composition { using ICompositorSwapChainInterop = ICompositorInterop; } } } }    // the same three makers
// Microsoft's headers bring these, and the kind of a pointer where WinUI looks for it
namespace ABI { namespace Windows { namespace Foundation {
template <typename T> inline HRESULT ActivateInstance(HSTRING name, T **out) noexcept
{
    IInspectable *made = nullptr; *out = nullptr; HRESULT hr = RoActivateInstance(name, &made);
    if (SUCCEEDED(hr)) { hr = made->QueryInterface(__uuidof(T), reinterpret_cast<void **>(out)); made->Release(); }
    return hr;
}
template <typename T> inline HRESULT GetActivationFactory(HSTRING name, T **out) noexcept { return RoGetActivationFactory(name, __uuidof(T), reinterpret_cast<void **>(out)); }
} } }
namespace ABI { namespace Windows { namespace UI { namespace Input {
using ABI::Windows::Devices::Input::PointerDeviceType;
using ABI::Windows::Devices::Input::PointerDeviceType_Touch;
using ABI::Windows::Devices::Input::PointerDeviceType_Pen;
using ABI::Windows::Devices::Input::PointerDeviceType_Mouse;
inline HRESULT IPointerPoint::get_PointerDeviceType(PointerDeviceType *type)
{
    ABI::Windows::Devices::Input::IPointerDevice *device = nullptr; HRESULT hr = get_PointerDevice(&device);
    if (SUCCEEDED(hr)) { hr = device->get_PointerDeviceType(type); device->Release(); }
    return hr;
}
inline HRESULT IPointerPoint::GetTransformedPoint(IPointerPointTransform *transform, IPointerPoint **point)
{
    static const WCHAR name[] = L"Windows.UI.Input.PointerPoint"; HSTRING_HEADER header; HSTRING text; IPointerPointStatics *makers = nullptr; UINT32 id = 0; *point = nullptr;
    HRESULT hr = WindowsCreateStringReference(name, ARRAYSIZE(name) - 1, &header, &text);
    if (SUCCEEDED(hr)) hr = get_PointerId(&id);
    if (SUCCEEDED(hr)) hr = RoGetActivationFactory(text, __uuidof(IPointerPointStatics), reinterpret_cast<void **>(&makers));
    if (SUCCEEDED(hr)) { hr = makers->GetCurrentPointTransformed(id, transform, point); makers->Release(); }
    return hr;
}
} } } }
// the same numbers in the core's own struct for reckoning and in the one that goes over an interface
template <typename F> inline auto NisseVector(const F &from) noexcept
{
    if constexpr (sizeof(F) == sizeof(ABI::Windows::Foundation::Numerics::Vector2)) { ABI::Windows::Foundation::Numerics::Vector2 to; memcpy(&to, &from, sizeof(to)); return to; }
    else { static_assert(sizeof(F) == sizeof(ABI::Windows::Foundation::Numerics::Vector3), "two or three numbers"); ABI::Windows::Foundation::Numerics::Vector3 to; memcpy(&to, &from, sizeof(to)); return to; }
}
namespace ABI { namespace Windows { namespace Foundation {
namespace Collections { using __FIVectorView_1_HSTRING_t = IVectorView<HSTRING>; using __FIIterable_1_HSTRING_t = IIterable<HSTRING>; }
namespace Diagnostics { inline BOOL OriginateError(HRESULT error, UINT length, PCWSTR text) noexcept { return RoOriginateErrorW(error, length, text); } }
} } }
#ifndef DEVICE_NOTIFY_CALLBACK
#define DEVICE_NOTIFY_CALLBACK 2
typedef ULONG CALLBACK DEVICE_NOTIFY_CALLBACK_ROUTINE(PVOID context, ULONG type, PVOID setting);
typedef DEVICE_NOTIFY_CALLBACK_ROUTINE *PDEVICE_NOTIFY_CALLBACK_ROUTINE;
typedef struct _DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS { PDEVICE_NOTIFY_CALLBACK_ROUTINE Callback; PVOID Context; } DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS, *PDEVICE_NOTIFY_SUBSCRIBE_PARAMETERS;
#endif
// what Windows 11 does to a window in one go, from Microsoft's public reference
enum WINDOW_ACTION_KINDS { WAK_NONE = 0, WAK_VISIBILITY = 1, WAK_POSITION = 2, WAK_SIZE = 4, WAK_INSERT_AFTER = 8, WAK_ACTIVATE = 0x10, WAK_PLACEMENT_STATE = 0x20, WAK_NORMAL_RECT = 0x40, WAK_MOVE_TO_MONITOR = 0x80, WAK_FIT_TO_MONITOR = 0x100, WAK_DISPLAY_CHANGE = 0x200, WAK_SYSTEM_OPERATION = 0x400 };
enum WINDOW_ACTION_MODIFIERS { WAM_NONE = 0, WAM_FRAME_BOUNDS = 1, WAM_ACTIVATE_FOREGROUND = 2, WAM_ACTIVATE_INPUT = 4, WAM_ACTIVATE_NO_ZORDER = 8, WAM_INSERT_AFTER_NO_OWNER = 0x10, WAM_RESTORE_TO_NORMAL = 0x20, WAM_RESTORE_TO_MAXIMIZED = 0x40, WAM_RESTORE_TO_ARRANGED = 0x80, WAM_WORK_AREA = 0x100, WAM_DPI = 0x200, WAM_SCALED_TO_MONITOR = 0x400 };
NISSE_FLAGS(WINDOW_ACTION_KINDS)
NISSE_FLAGS(WINDOW_ACTION_MODIFIERS)
enum WINDOW_PLACEMENT_STATE { WPS_NORMAL, WPS_MAXIMIZED, WPS_MINIMIZED, WPS_ARRANGED };
struct WINDOW_ACTION {
    WINDOW_ACTION_KINDS kinds; WINDOW_ACTION_MODIFIERS modifiers; BOOL visible; POINT position; SIZE size; HWND insertAfter; WINDOW_PLACEMENT_STATE placementState;
    RECT normalRect, workArea; UINT dpi; POINT pointOnMonitor; UINT monitorTopologyId;
};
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
