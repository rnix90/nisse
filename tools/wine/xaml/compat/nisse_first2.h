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
#include <rpc.h>
#include <rpcndr.h>
// mingw-w64 reads the number of an interface and forgets it
#undef DECLSPEC_UUID
#define DECLSPEC_UUID(id) __declspec(uuid(id))
#undef MIDL_INTERFACE
#define MIDL_INTERFACE(id) struct __declspec(uuid(id)) DECLSPEC_NOVTABLE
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
#ifndef _MAX_ULTOSTR_BASE10_COUNT
#define _MAX_ULTOSTR_BASE10_COUNT (10 + 1)
#endif
#ifndef RO_E_ERROR_STRING_NOT_FOUND
#define RO_E_ERROR_STRING_NOT_FOUND ((HRESULT)0x80000016L)
#endif
#ifndef INPUT_E_OUT_OF_ORDER
#define INPUT_E_OUT_OF_ORDER ((HRESULT)0x80400000L)
#endif
#ifndef DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED
#define DCOMPOSITION_ERROR_SURFACE_BEING_RENDERED ((HRESULT)0x88980801L)
#endif
#ifndef FACILITY_WINCODEC_ERR
#define FACILITY_WINCODEC_ERR 0x898
#endif
#ifndef APPLICATION_USER_MODEL_ID_MAX_LENGTH
#define APPLICATION_USER_MODEL_ID_MAX_LENGTH 130
#endif
// which way up a photo is, in the numbers of the photo itself
enum { PHOTO_ORIENTATION_NORMAL = 1, PHOTO_ORIENTATION_FLIPHORIZONTAL, PHOTO_ORIENTATION_ROTATE180, PHOTO_ORIENTATION_FLIPVERTICAL, PHOTO_ORIENTATION_TRANSPOSE, PHOTO_ORIENTATION_ROTATE270, PHOTO_ORIENTATION_TRANSVERSE, PHOTO_ORIENTATION_ROTATE90 };
#ifndef DEVICEFAMILYINFOENUM_DESKTOP
#define DEVICEFAMILYINFOENUM_DESKTOP 3
#define DEVICEFAMILYINFOENUM_XBOX 5
#define DEVICEFAMILYINFOENUM_SERVER 9
#define DEVICEFAMILYINFOENUM_WINDOWS_CORE 0x10
extern "C" NTSYSAPI void WINAPI RtlGetDeviceFamilyInfoEnum(ULONGLONG *version, DWORD *family, DWORD *form);
extern "C" NTSYSAPI DWORD WINAPI RtlConvertDeviceFamilyInfoToString(DWORD *family_size, DWORD *form_size, WCHAR *family, WCHAR *form);
#endif
extern "C" WINBASEAPI BOOL WINAPI ImmDisableLegacyIME(void);
// languages: the program's are Windows' own already, and a list of fonts for one is not kept ("not there" makes the core go on with the one language)
inline HRESULT Mui_PropagateApplicationLanguages() noexcept { return S_OK; }
inline HRESULT Mui_GetFontFallbackLanguageList(PCWSTR, size_t, PWSTR, size_t *needed) noexcept { *needed = 0; return E_NOTIMPL; }
inline BOOL ContentPreTranslateMessage(const MSG *) noexcept { return FALSE; }
template <typename Settings> inline HRESULT TextInputProxy_putInputSettings(IUnknown *, Settings) noexcept { return S_OK; }
#define DWRITE_DECLARE_INTERFACE(id) DECLSPEC_UUID(id) DECLSPEC_NOVTABLE
#define DX_DECLARE_INTERFACE(id) DECLSPEC_UUID(id) DECLSPEC_NOVTABLE
#include <winmeta.h>
// mingw-w64's takes one word only, and a type may have commas
#undef __uuidof
#define __uuidof(...) __mingw_uuidof<__typeof(__VA_ARGS__)>()
// and it knows only what mingw-w64's own macro declared: all others have their number from __declspec(uuid), which the compiler itself can read
template <typename T> struct nisse_bare { using type = T; };
template <typename T> struct nisse_bare<T *> { using type = T; };
template <typename T> struct nisse_bare<T &> : nisse_bare<T> {};
template <typename T> constexpr const GUID &__mingw_uuidof() { return _uuidof(typename nisse_bare<T>::type); }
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
#include <oleauto.h>
inline void RoClearError() noexcept { SetErrorInfo(0, nullptr); }
MIDL_INTERFACE("cbe53fb5-f967-4258-8d34-42f5e25833de") ILanguageExceptionStackBackTrace : public IUnknown { virtual HRESULT STDMETHODCALLTYPE GetStackBackTrace(ULONG most, UINT_PTR *frames, ULONG *count) = 0; };
__CRT_UUID_DECL(ILanguageExceptionStackBackTrace, 0xcbe53fb5, 0xf967, 0x4258, 0x8d, 0x34, 0x42, 0xf5, 0xe2, 0x58, 0x33, 0xde)
inline BOOL RoTransformError(HRESULT, HRESULT now, HSTRING text) noexcept { return RoOriginateError(now, text); }
#include <windows.applicationmodel.datatransfer.dragdrop.core.h>
#include <roapi.h>
// islands and input are nisse's own and live in the toolkit itself: whoever asks for a maker asks there first (compat/content/island.cpp)
extern "C" HRESULT WINAPI NisseGetActivationFactory(HSTRING name, REFIID iid, void **out);
#define RoGetActivationFactory NisseGetActivationFactory
#include <activation.h>
extern "C" HRESULT WINAPI NisseSeamFactory(HSTRING name, IActivationFactory **out);
extern "C" BOOL WINAPI NisseSeesFirst(const MSG *message);    // the keys, before the program's own table
#include <windows.ui.composition.interop.h>
namespace ABI { namespace Windows { namespace UI { namespace Composition { using ICompositorSwapChainInterop = ICompositorInterop; } } } }    // the same three makers
// Microsoft's headers bring these, and the kind of a pointer where WinUI looks for it
namespace ABI { namespace Windows { namespace Foundation {
template <typename T> inline HRESULT ActivateInstance(HSTRING name, T **out) noexcept
{
    IInspectable *made = nullptr; IActivationFactory *own = nullptr; *out = nullptr; HRESULT hr = NisseSeamFactory(name, &own);
    if (SUCCEEDED(hr)) { hr = own->ActivateInstance(&made); own->Release(); } else hr = RoActivateInstance(name, &made);
    if (SUCCEEDED(hr)) { hr = made->QueryInterface(__uuidof(T), reinterpret_cast<void **>(out)); made->Release(); }
    return hr;
}
template <typename T> inline HRESULT GetActivationFactory(HSTRING name, T **out) noexcept { return RoGetActivationFactory(name, __uuidof(T), reinterpret_cast<void **>(out)); }
} } }
extern "C" HRESULT WINAPI NisseTransformedPoint(ABI::Windows::UI::Input::IPointerPoint *from, ABI::Windows::UI::Input::IPointerPointTransform *by, ABI::Windows::UI::Input::IPointerPoint **out);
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
    static const WCHAR name[] = L"Windows.UI.Input.PointerPoint"; HSTRING_HEADER header; HSTRING text; IPointerPointStatics *makers = nullptr; UINT32 id = 0;
    if (SUCCEEDED(NisseTransformedPoint(this, transform, point))) return S_OK;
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
inline HRESULT Initialize(RO_INIT_TYPE type) noexcept { return RoInitialize(type); }
namespace Diagnostics { enum { UseSetErrorInfo = 4, SuppressSetErrorInfo = 8 }; inline HRESULT GetErrorReportingFlags(UINT32 *flags) noexcept { return RoGetErrorReportingFlags(flags); } }
namespace Diagnostics { inline BOOL OriginateError(HRESULT error, UINT length, PCWSTR text) noexcept { return RoOriginateErrorW(error, length, text); } }
} } }
namespace ABI { namespace Windows { namespace UI {
inline HRESULT GetWindowIdFromWindow(HWND window, WindowId *id) noexcept { if (!window) return E_INVALIDARG; id->Value = reinterpret_cast<UINT_PTR>(window); return S_OK; }
inline HRESULT GetWindowFromWindowId(WindowId id, HWND *window) noexcept { *window = reinterpret_cast<HWND>(static_cast<UINT_PTR>(id.Value)); return *window ? S_OK : E_INVALIDARG; }
} } }
#include <dispatcherqueue.h>
inline HRESULT NisseQueueOnThisThread(ABI::Windows::System::IDispatcherQueueController **queue) noexcept
{
    DispatcherQueueOptions options = {sizeof(options), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE}; return CreateDispatcherQueueController(options, queue);
}
inline HRESULT NisseShutDownQueue(ABI::Windows::System::IDispatcherQueueController *queue) noexcept
{
    ABI::Windows::Foundation::IAsyncAction *end = nullptr; HRESULT hr = queue->ShutdownQueueAsync(&end); if (FAILED(hr)) return hr;
    IAsyncInfo *how = nullptr; hr = end->QueryInterface(__uuidof(IAsyncInfo), reinterpret_cast<void **>(&how)); end->Release(); if (FAILED(hr)) return hr;
    AsyncStatus now = AsyncStatus::Started; MSG message;
    while (SUCCEEDED(hr = how->get_Status(&now)) && now == AsyncStatus::Started) {
        if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); } else MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
    if (SUCCEEDED(hr) && now == AsyncStatus::Error) how->get_ErrorCode(&hr);
    how->Release(); return hr;
}
// the thread's CoreWindow, made if there is none: an interface of nisse's own engine, which has it at the factory of the class; other engines say no
MIDL_INTERFACE("3c1f8a52-6d0e-4b7b-9a41-1e6e69737365") INisseCoreWindowFactory : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetOrCreateForCurrentThread(IInspectable **window) = 0;
};
__CRT_UUID_DECL(INisseCoreWindowFactory, 0x3c1f8a52, 0x6d0e, 0x4b7b, 0x9a, 0x41, 0x1e, 0x6e, 0x69, 0x73, 0x73, 0x65)
inline HRESULT NisseWindowOfThread(IInspectable **window) noexcept
{
    static const wchar_t name[] = L"Windows.UI.Core.CoreWindow"; HSTRING_HEADER room; HSTRING text; INisseCoreWindowFactory *factory = nullptr; *window = nullptr;
    HRESULT hr = WindowsCreateStringReference(name, ARRAYSIZE(name) - 1, &room, &text);
    if (SUCCEEDED(hr)) hr = RoGetActivationFactory(text, __uuidof(INisseCoreWindowFactory), reinterpret_cast<void **>(&factory));
    if (SUCCEEDED(hr)) { hr = factory->GetOrCreateForCurrentThread(window); factory->Release(); }
    return hr;
}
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
// the descriptions set their own number again
#undef WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION
#define WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION 0x130000
#endif
