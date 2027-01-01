// SPDX-License-Identifier: MIT
// input.cpp: the mouse, the keys and the focus of nisse's content islands (N-927t, step 4). Not open at Microsoft's; made from what WinUI's core calls and from the public reference.
// The messages of the island's inner window become the events of the sources. Of several buttons of a mouse only the first pressed and the last let go are "pressed" and "released", those
// in between are a move that says which button it was, as the reference of PointerPressed tells.
#include "parts.h"

namespace nisse {
namespace {
namespace dev = ABI::Windows::Devices::Input;
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a07") INissePoint : public IUnknown { virtual HRESULT STDMETHODCALLTYPE Transformed(keys::IPointerPointTransform *by, keys::IPointerPoint **out) = 0; };
const IID pointId = {0x6a5d2f0e, 0x7f0c, 0x4a55, {0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x07}};
enum { Left = 1, Right = 2, Middle = 4, X1 = 8, X2 = 16 };
const UINT32 mouseId = 1;

class Mouse : public wrl::RuntimeClass<dev::IPointerDevice> {
    InspectableClass(L"Windows.Devices.Input.PointerDevice", BaseTrust);
public:
    IFACEMETHODIMP get_PointerDeviceType(dev::PointerDeviceType *value) override { *value = dev::PointerDeviceType_Mouse; return S_OK; }
    IFACEMETHODIMP get_IsIntegrated(boolean *value) override { *value = FALSE; return S_OK; }
    IFACEMETHODIMP get_MaxContacts(UINT32 *value) override { *value = 1; return S_OK; }
    IFACEMETHODIMP get_PhysicalDeviceRect(found::Rect *value) override { return get_ScreenRect(value); }
    IFACEMETHODIMP get_ScreenRect(found::Rect *value) override
    {
        *value = { static_cast<float>(GetSystemMetrics(SM_XVIRTUALSCREEN)), static_cast<float>(GetSystemMetrics(SM_YVIRTUALSCREEN)), static_cast<float>(GetSystemMetrics(SM_CXVIRTUALSCREEN)), static_cast<float>(GetSystemMetrics(SM_CYVIRTUALSCREEN)) }; return S_OK;
    }
    IFACEMETHODIMP get_SupportedUsages(found::Collections::IVectorView<dev::PointerDeviceUsage> **value) override { *value = nullptr; return E_NOTIMPL; }
};

struct Facts { found::Point at, raw; UINT buttons; INT32 wheel; bool sideways, inRange, canceled; keys::PointerUpdateKind kind; UINT32 frame; UINT64 time; };
class Properties : public wrl::RuntimeClass<keys::IPointerPointProperties, keys::IPointerPointProperties2> {
    InspectableClass(L"Windows.UI.Input.PointerPointProperties", BaseTrust);
public:
    explicit Properties(const Facts &f) : f_(f) {}
#define ONE(Name, Type, what) IFACEMETHODIMP get_##Name(Type *value) override { *value = what; return S_OK; }
    ONE(Pressure, FLOAT, 0.5f) ONE(IsInverted, boolean, FALSE) ONE(IsEraser, boolean, FALSE) ONE(Orientation, FLOAT, 0) ONE(XTilt, FLOAT, 0) ONE(YTilt, FLOAT, 0) ONE(Twist, FLOAT, 0)
    ONE(TouchConfidence, boolean, TRUE) ONE(IsLeftButtonPressed, boolean, (f_.buttons & Left) != 0) ONE(IsRightButtonPressed, boolean, (f_.buttons & Right) != 0) ONE(IsMiddleButtonPressed, boolean, (f_.buttons & Middle) != 0)
    ONE(MouseWheelDelta, INT32, f_.wheel) ONE(IsHorizontalMouseWheel, boolean, f_.sideways) ONE(IsPrimary, boolean, TRUE) ONE(IsInRange, boolean, f_.inRange) ONE(IsCanceled, boolean, f_.canceled) ONE(IsBarrelButtonPressed, boolean, FALSE)
    ONE(IsXButton1Pressed, boolean, (f_.buttons & X1) != 0) ONE(IsXButton2Pressed, boolean, (f_.buttons & X2) != 0) ONE(PointerUpdateKind, keys::PointerUpdateKind, f_.kind)
#undef ONE
    IFACEMETHODIMP get_ContactRect(found::Rect *value) override { *value = { f_.at.X, f_.at.Y, 0, 0 }; return S_OK; }
    IFACEMETHODIMP get_ContactRectRaw(found::Rect *value) override { *value = { f_.raw.X, f_.raw.Y, 0, 0 }; return S_OK; }
    IFACEMETHODIMP HasUsage(UINT32, UINT32, boolean *value) override { *value = FALSE; return S_OK; }
    IFACEMETHODIMP GetUsageValue(UINT32, UINT32, INT32 *value) override { *value = 0; return E_INVALIDARG; }
    IFACEMETHODIMP get_ZDistance(found::IReference<FLOAT> **value) override { *value = nullptr; return S_OK; }
private:
    Facts f_;
};
class Point : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>, keys::IPointerPoint, wrl::CloakedIid<INissePoint>> {
    InspectableClass(L"Windows.UI.Input.PointerPoint", BaseTrust);
public:
    explicit Point(const Facts &f) : f_(f) {}
    IFACEMETHODIMP get_PointerDevice(dev::IPointerDevice **value) override { *value = nullptr; auto one = wrl::Make<Mouse>(); if (!one) return E_OUTOFMEMORY; *value = one.Detach(); return S_OK; }
    IFACEMETHODIMP get_Position(found::Point *value) override { *value = f_.at; return S_OK; }
    IFACEMETHODIMP get_RawPosition(found::Point *value) override { *value = f_.raw; return S_OK; }
    IFACEMETHODIMP get_PointerId(UINT32 *value) override { *value = mouseId; return S_OK; }
    IFACEMETHODIMP get_FrameId(UINT32 *value) override { *value = f_.frame; return S_OK; }
    IFACEMETHODIMP get_Timestamp(UINT64 *value) override { *value = f_.time; return S_OK; }
    IFACEMETHODIMP get_IsInContact(boolean *value) override { *value = f_.buttons != 0; return S_OK; }
    IFACEMETHODIMP get_Properties(keys::IPointerPointProperties **value) override { *value = nullptr; auto one = wrl::Make<Properties>(f_); if (!one) return E_OUTOFMEMORY; *value = one.Detach(); return S_OK; }
    IFACEMETHODIMP Transformed(keys::IPointerPointTransform *by, keys::IPointerPoint **out) override
    {
        *out = nullptr; Facts f = f_; boolean done = TRUE; if (by) { HRESULT hr = by->TryTransform(f_.at, &f.at, &done); if (FAILED(hr)) return hr; if (!done) f.at = f_.at; }
        auto one = wrl::Make<Point>(f); if (!one) return E_OUTOFMEMORY; *out = one.Detach(); return S_OK;
    }
private:
    Facts f_;
};
class Points : public wrl::RuntimeClass<found::Collections::IVector<keys::PointerPoint *>> {
    InspectableClass(L"Windows.Foundation.Collections.IVector`1<Windows.UI.Input.PointerPoint>", BaseTrust);
public:
    IFACEMETHODIMP GetAt(unsigned at, keys::IPointerPoint **item) override { *item = nullptr; return at < all_.size() ? all_[at].CopyTo(item) : E_BOUNDS; }
    IFACEMETHODIMP get_Size(unsigned *size) override { *size = static_cast<unsigned>(all_.size()); return S_OK; }
    IFACEMETHODIMP GetView(found::Collections::IVectorView<keys::PointerPoint *> **view) override { *view = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP IndexOf(keys::IPointerPoint *item, unsigned *at, boolean *is) override { *is = FALSE; for (*at = 0; *at < all_.size(); ++*at) if (all_[*at].Get() == item) { *is = TRUE; return S_OK; } *at = 0; return S_OK; }
    IFACEMETHODIMP SetAt(unsigned at, keys::IPointerPoint *item) override { if (at >= all_.size()) return E_BOUNDS; all_[at] = item; return S_OK; }
    IFACEMETHODIMP InsertAt(unsigned at, keys::IPointerPoint *item) override { if (at > all_.size()) return E_BOUNDS; all_.insert(all_.begin() + at, item); return S_OK; }
    IFACEMETHODIMP RemoveAt(unsigned at) override { if (at >= all_.size()) return E_BOUNDS; all_.erase(all_.begin() + at); return S_OK; }
    IFACEMETHODIMP Append(keys::IPointerPoint *item) override { all_.push_back(item); return S_OK; }
    IFACEMETHODIMP RemoveAtEnd() override { if (all_.empty()) return E_BOUNDS; all_.pop_back(); return S_OK; }
    IFACEMETHODIMP Clear() override { all_.clear(); return S_OK; }
    IFACEMETHODIMP GetMany(unsigned from, unsigned room, keys::IPointerPoint **items, unsigned *got) override { for (*got = 0; *got < room && from + *got < all_.size(); ++*got) all_[from + *got].CopyTo(items + *got); return S_OK; }
    IFACEMETHODIMP ReplaceAll(unsigned count, keys::IPointerPoint **items) override { all_.assign(items, items + count); return S_OK; }
private:
    std::vector<wrl::ComPtr<keys::IPointerPoint>> all_;
};
// the newest point, for those who ask by the number of the pointer
thread_local wrl::ComPtr<keys::IPointerPoint> newest;
UINT32 NextFrame() noexcept { static LONG last; return static_cast<UINT32>(InterlockedIncrement(&last)); }

bool Held(int key) noexcept { return (GetKeyState(key) & 0x8000) != 0; }
class PointerArgs : public wrl::RuntimeClass<keys::IPointerEventArgs> {
    InspectableClass(L"Windows.UI.Input.PointerEventArgs", BaseTrust);
public:
    explicit PointerArgs(Point *point) : point_(point)
    {
        int m = sys::VirtualKeyModifiers_None; if (Held(VK_CONTROL)) m |= sys::VirtualKeyModifiers_Control; if (Held(VK_MENU)) m |= sys::VirtualKeyModifiers_Menu; if (Held(VK_SHIFT)) m |= sys::VirtualKeyModifiers_Shift;
        if (Held(VK_LWIN) || Held(VK_RWIN)) m |= sys::VirtualKeyModifiers_Windows; with_ = static_cast<sys::VirtualKeyModifiers>(m);
    }
    IFACEMETHODIMP get_CurrentPoint(keys::IPointerPoint **value) override { point_->AddRef(); *value = point_.Get(); return S_OK; }
    IFACEMETHODIMP get_Handled(boolean *value) override { *value = handled_; return S_OK; }
    IFACEMETHODIMP put_Handled(boolean value) override { handled_ = value; return S_OK; }
    IFACEMETHODIMP get_KeyModifiers(sys::VirtualKeyModifiers *value) override { *value = with_; return S_OK; }
    IFACEMETHODIMP GetIntermediatePoints(found::Collections::IVector<keys::PointerPoint *> **result) override { return GetIntermediateTransformedPoints(nullptr, result); }
    IFACEMETHODIMP GetIntermediateTransformedPoints(keys::IPointerPointTransform *by, found::Collections::IVector<keys::PointerPoint *> **result) override
    {
        *result = nullptr; auto list = wrl::Make<Points>(); wrl::ComPtr<keys::IPointerPoint> one; if (!list) return E_OUTOFMEMORY; HRESULT hr = point_->Transformed(by, &one); if (FAILED(hr)) return hr;
        list->Append(one.Get()); *result = list.Detach(); return S_OK;
    }
private:
    wrl::ComPtr<Point> point_; boolean handled_ = FALSE; sys::VirtualKeyModifiers with_;
};

// what all sources have
#define NISSE_QUEUE IFACEMETHODIMP get_DispatcherQueue(sys::IDispatcherQueue **value) override { return QueueOfThread(value); }

class Cursor : public wrl::RuntimeClass<keys::IInputSystemCursor, keys::IInputCursor, found::IClosable> {
    InspectableClass(L"Windows.UI.Input.InputSystemCursor", BaseTrust);
public:
    explicit Cursor(keys::InputSystemCursorShape shape) : shape_(shape) {}
    IFACEMETHODIMP get_CursorShape(keys::InputSystemCursorShape *value) override { *value = shape_; return S_OK; }
    IFACEMETHODIMP Close() override { return S_OK; }
private:
    keys::InputSystemCursorShape shape_;
};
HCURSOR Picture(keys::IInputCursor *cursor) noexcept
{
    // in the order of InputSystemCursorShape
    static const int numbers[] = { 32512, 32515, 32649, 32651, 32513, 32646, 32643, 32645, 32642, 32644, 32648, 32516, 32514, 32671, 32672, 32650 };
    wrl::ComPtr<keys::IInputSystemCursor> one; keys::InputSystemCursorShape shape = keys::InputSystemCursorShape_Arrow; if (!cursor) return nullptr; // no cursor at all
    if (SUCCEEDED(cursor->QueryInterface(__uuidof(keys::IInputSystemCursor), reinterpret_cast<void **>(one.GetAddressOf())))) one->get_CursorShape(&shape);
    HCURSOR found = static_cast<UINT>(shape) < ARRAYSIZE(numbers) ? LoadCursorW(nullptr, MAKEINTRESOURCEW(numbers[shape])) : nullptr; return found ? found : LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
}

class PointerSource : public wrl::RuntimeClass<keys::IInputPointerSource, keys::IInputPointerSource2, keys::IInputObject> {
    InspectableClass(L"Windows.UI.Input.InputPointerSource", BaseTrust);
public:
    PointerSource() { cursor_ = wrl::Make<Cursor>(keys::InputSystemCursorShape_Arrow); }
    NISSE_QUEUE
    void Connect(HWND window, float scale) noexcept { window_ = window; scale_ = scale; }
    void Disconnect() noexcept { if (window_ && GetCapture() == window_) { letting_ = true; ReleaseCapture(); letting_ = false; } window_ = nullptr; buttons_ = 0; inside_ = false; }
    bool Message(UINT message, WPARAM w, LPARAM l, LRESULT *result) noexcept
    {
        UINT button = 0; keys::PointerUpdateKind kind = keys::PointerUpdateKind_Other; bool down = false; *result = 0;
        switch (message) {
        case WM_SETCURSOR: if (LOWORD(l) != HTCLIENT) return false; SetCursor(Picture(cursor_.Get())); *result = TRUE; return true;
        case WM_MOUSEMOVE: {
            POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }; bool same = inside_ && p.x == at_.x && p.y == at_.y; at_ = p; Enter(); if (!same) Raise(PointerMoved_, kind); return true;
        }
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: button = Left; down = true; kind = keys::PointerUpdateKind_LeftButtonPressed; break;
        case WM_LBUTTONUP: button = Left; kind = keys::PointerUpdateKind_LeftButtonReleased; break;
        case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: button = Right; down = true; kind = keys::PointerUpdateKind_RightButtonPressed; break;
        case WM_RBUTTONUP: button = Right; kind = keys::PointerUpdateKind_RightButtonReleased; break;
        case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: button = Middle; down = true; kind = keys::PointerUpdateKind_MiddleButtonPressed; break;
        case WM_MBUTTONUP: button = Middle; kind = keys::PointerUpdateKind_MiddleButtonReleased; break;
        case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK: down = true; button = HIWORD(w) == XBUTTON1 ? X1 : X2; kind = button == X1 ? keys::PointerUpdateKind_XButton1Pressed : keys::PointerUpdateKind_XButton2Pressed; *result = TRUE; break;
        case WM_XBUTTONUP: button = HIWORD(w) == XBUTTON1 ? X1 : X2; kind = button == X1 ? keys::PointerUpdateKind_XButton1Released : keys::PointerUpdateKind_XButton2Released; *result = TRUE; break;
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: {
            at_ = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ScreenToClient(window_, &at_); return Raise(PointerWheelChanged_, kind, GET_WHEEL_DELTA_WPARAM(w), message == WM_MOUSEHWHEEL); // not wanted: the window outside may have it
        }
        case WM_MOUSELEAVE: if (!buttons_ && inside_) { inside_ = false; Raise(PointerExited_, kind, 0, false, false); } return true;
        case WM_CAPTURECHANGED: if (buttons_ && !letting_ && reinterpret_cast<HWND>(l) != window_) { buttons_ = 0; Raise(PointerCaptureLost_, kind, 0, false, true, true); } return true;
        case WM_MOUSEACTIVATE: if (behavior_ == keys::InputPointerActivationBehavior_NoActivate) { *result = MA_NOACTIVATE; return true; } return false;
        default: return false;
        }
        at_ = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }; Enter(); wrl::ComPtr<PointerSource> keep(this);
        if (down) {
            bool first = !buttons_; buttons_ |= button;
            if (first) { SetCapture(window_); if (behavior_ == keys::InputPointerActivationBehavior_Activate && GetFocus() != window_) SetFocus(window_); Raise(PointerPressed_, kind); } else Raise(PointerMoved_, kind);
        } else if (buttons_ & button) {
            buttons_ &= ~button; if (buttons_) { Raise(PointerMoved_, kind); return true; }
            Raise(PointerReleased_, kind); if (!window_) return true; if (GetCapture() == window_) { letting_ = true; ReleaseCapture(); letting_ = false; }
            RECT r; GetClientRect(window_, &r); if (!PtInRect(&r, at_) && inside_) { inside_ = false; Raise(PointerExited_, keys::PointerUpdateKind_Other, 0, false, false); }
        }
        return true;
    }

    IFACEMETHODIMP get_Cursor(keys::IInputCursor **value) override { return cursor_.CopyTo(value); }
    IFACEMETHODIMP put_Cursor(keys::IInputCursor *value) override
    {
        cursor_ = value; POINT p; if (window_ && inside_ && GetCursorPos(&p) && (GetCapture() == window_ || WindowFromPoint(p) == window_)) SetCursor(Picture(value)); return S_OK;
    }
    IFACEMETHODIMP get_DeviceKinds(keys::InputPointerSourceDeviceKinds *value) override { *value = kinds_; return S_OK; }
    IFACEMETHODIMP get_ActivationBehavior(keys::InputPointerActivationBehavior *value) override { *value = behavior_; return S_OK; }
    IFACEMETHODIMP put_ActivationBehavior(keys::InputPointerActivationBehavior value) override { behavior_ = value; return S_OK; }
    IFACEMETHODIMP TrySetDeviceKinds(keys::InputPointerSourceDeviceKinds kinds, boolean *result) override { kinds_ = kinds; *result = TRUE; return S_OK; }
#define POINTER(Name) NISSE_EVENT(Name, keys::InputPointerSource, keys::PointerEventArgs)
    POINTER(PointerCaptureLost) POINTER(PointerEntered) POINTER(PointerExited) POINTER(PointerMoved) POINTER(PointerPressed) POINTER(PointerReleased) POINTER(PointerRoutedAway) POINTER(PointerRoutedReleased) POINTER(PointerRoutedTo)
    POINTER(PointerWheelChanged) POINTER(DirectManipulationHitTest)
#undef POINTER
    NISSE_EVENT(TouchHitTesting, keys::InputPointerSource, keys::TouchHitTestingEventArgs)
private:
    void Enter() noexcept
    {
        if (inside_) return; inside_ = true; TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, window_, 0 }; TrackMouseEvent(&t); Raise(PointerEntered_, keys::PointerUpdateKind_Other);
    }
    template <typename E> bool Raise(E &event, keys::PointerUpdateKind kind, int wheel = 0, bool sideways = false, bool inRange = true, bool canceled = false) noexcept
    {
        Facts f = {}; f.at = f.raw = { at_.x / scale_, at_.y / scale_ }; f.buttons = buttons_; f.wheel = wheel; f.sideways = sideways; f.inRange = inRange; f.canceled = canceled; f.kind = kind; f.frame = NextFrame();
        f.time = static_cast<UINT64>(static_cast<DWORD>(GetMessageTime())) * 1000; auto point = wrl::Make<Point>(f); if (!point) return false; auto args = wrl::Make<PointerArgs>(point.Get()); if (!args) return false;
        newest = point.Get(); wrl::ComPtr<PointerSource> keep(this); event.InvokeAll(static_cast<keys::IInputPointerSource *>(this), static_cast<keys::IPointerEventArgs *>(args.Get())); boolean handled = FALSE; args->get_Handled(&handled); return handled;
    }
    HWND window_ = nullptr; float scale_ = 1; UINT buttons_ = 0; bool inside_ = false, letting_ = false; POINT at_ = {}; wrl::ComPtr<keys::IInputCursor> cursor_; keys::InputPointerActivationBehavior behavior_ = keys::InputPointerActivationBehavior_Activate;
    keys::InputPointerSourceDeviceKinds kinds_ = static_cast<keys::InputPointerSourceDeviceKinds>(keys::InputPointerSourceDeviceKinds_Mouse | keys::InputPointerSourceDeviceKinds_Touch | keys::InputPointerSourceDeviceKinds_Pen);
};

keys::PhysicalKeyStatus StatusOf(LPARAM l) noexcept
{
    keys::PhysicalKeyStatus s = {}; s.RepeatCount = LOWORD(l); s.ScanCode = (l >> 16) & 0xff; s.IsExtendedKey = (l >> 24) & 1; s.IsMenuKeyDown = (l >> 29) & 1; s.WasKeyDown = (l >> 30) & 1; s.IsKeyReleased = (l >> 31) & 1; return s;
}
#define NISSE_HANDLED IFACEMETHODIMP get_Handled(boolean *value) override { *value = handled_; return S_OK; } IFACEMETHODIMP put_Handled(boolean value) override { handled_ = value; return S_OK; } boolean handled_ = FALSE;
class KeyArgs : public wrl::RuntimeClass<keys::IKeyEventArgs> {
    InspectableClass(L"Windows.UI.Input.KeyEventArgs", BaseTrust);
public:
    KeyArgs(WPARAM w, LPARAM l) : key_(static_cast<sys::VirtualKey>(w)), status_(StatusOf(l)), time_(static_cast<UINT64>(static_cast<DWORD>(GetMessageTime())) * 1000) {}
    NISSE_HANDLED
    IFACEMETHODIMP get_KeyStatus(keys::PhysicalKeyStatus *value) override { *value = status_; return S_OK; }
    IFACEMETHODIMP get_Timestamp(UINT64 *value) override { *value = time_; return S_OK; }
    IFACEMETHODIMP get_VirtualKey(sys::VirtualKey *value) override { *value = key_; return S_OK; }
private:
    sys::VirtualKey key_; keys::PhysicalKeyStatus status_; UINT64 time_;
};
class LetterArgs : public wrl::RuntimeClass<keys::ICharacterReceivedEventArgs> {
    InspectableClass(L"Windows.UI.Input.CharacterReceivedEventArgs", BaseTrust);
public:
    LetterArgs(WPARAM w, LPARAM l) : code_(static_cast<UINT32>(w)), status_(StatusOf(l)) {}
    NISSE_HANDLED
    IFACEMETHODIMP get_KeyCode(UINT32 *value) override { *value = code_; return S_OK; }
    IFACEMETHODIMP get_KeyStatus(keys::PhysicalKeyStatus *value) override { *value = status_; return S_OK; }
private:
    UINT32 code_; keys::PhysicalKeyStatus status_;
};
class MenuKeyArgs : public wrl::RuntimeClass<keys::IContextMenuKeyEventArgs> { InspectableClass(L"Windows.UI.Input.ContextMenuKeyEventArgs", BaseTrust); public: NISSE_HANDLED };

keys::VirtualKeyStates StateOf(SHORT state) noexcept { return static_cast<keys::VirtualKeyStates>((state & 0x8000 ? keys::VirtualKeyStates_Down : 0) | (state & 1 ? keys::VirtualKeyStates_Locked : 0)); }
class KeyboardSource : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>, keys::IInputKeyboardSource, keys::IInputKeyboardSource2, keys::IInputObject, wrl::CloakedIid<INisseKeyboardSink>> {
    InspectableClass(L"Windows.UI.Input.InputKeyboardSource", BaseTrust);
public:
    NISSE_QUEUE
    bool Message(UINT message, WPARAM w, LPARAM l) noexcept
    {
        switch (message) {
        case WM_KEYDOWN: return Raise<KeyArgs, keys::IKeyEventArgs>(KeyDown_, w, l);
        case WM_KEYUP: return Raise<KeyArgs, keys::IKeyEventArgs>(KeyUp_, w, l);
        case WM_SYSKEYDOWN: return Raise<KeyArgs, keys::IKeyEventArgs>(SystemKeyDown_, w, l);
        case WM_SYSKEYUP: return Raise<KeyArgs, keys::IKeyEventArgs>(SystemKeyUp_, w, l);
        case WM_CHAR: return Raise<LetterArgs, keys::ICharacterReceivedEventArgs>(CharacterReceived_, w, l);
        case WM_CONTEXTMENU: return l == -1 && Raise<MenuKeyArgs, keys::IContextMenuKeyEventArgs>(ContextMenuKey_);
        }
        return false;
    }
    IFACEMETHODIMP HandleMessage(const MSG *m, boolean *handled) override { *handled = Message(m->message, m->wParam, m->lParam); return S_OK; }
    IFACEMETHODIMP GetCurrentKeyState(sys::VirtualKey key, keys::VirtualKeyStates *result) override { *result = StateOf(GetAsyncKeyState(key) & 0x8000); return S_OK; }
    IFACEMETHODIMP GetKeyState(sys::VirtualKey key, keys::VirtualKeyStates *result) override { *result = StateOf(::GetKeyState(key)); return S_OK; }
    NISSE_EVENT(CharacterReceived, keys::InputKeyboardSource, keys::CharacterReceivedEventArgs)
    NISSE_EVENT(ContextMenuKey, keys::InputKeyboardSource, keys::ContextMenuKeyEventArgs)
    NISSE_EVENT(KeyDown, keys::InputKeyboardSource, keys::KeyEventArgs)
    NISSE_EVENT(KeyUp, keys::InputKeyboardSource, keys::KeyEventArgs)
    NISSE_EVENT(SystemKeyDown, keys::InputKeyboardSource, keys::KeyEventArgs)
    NISSE_EVENT(SystemKeyUp, keys::InputKeyboardSource, keys::KeyEventArgs)
private:
    template <typename Args, typename I, typename E, typename... From> bool Raise(E &event, From... from) noexcept
    {
        auto args = wrl::Make<Args>(from...); if (!args) return false; wrl::ComPtr<KeyboardSource> keep(this); event.InvokeAll(static_cast<keys::IInputKeyboardSource *>(this), static_cast<I *>(args.Get())); return args->handled_;
    }
};

class FirstKeys : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>, keys::IInputPreTranslateKeyboardSource, keys::IInputObject, wrl::CloakedIid<keys::IInputPreTranslateKeyboardSourceInterop>> {
    InspectableClass(L"Windows.UI.Input.InputPreTranslateKeyboardSource", BaseTrust);
public:
    NISSE_QUEUE
    IFACEMETHODIMP SetPreTranslateHandler(keys::IInputPreTranslateKeyboardSourceHandler *handler) override { handler_ = handler; return S_OK; }
    bool See(const MSG *m) noexcept
    {
        if (!handler_ || m->message < WM_KEYFIRST || m->message > WM_KEYLAST) return false; UINT with = (Held(VK_CONTROL) ? FCONTROL : 0) | (Held(VK_MENU) ? FALT : 0) | (Held(VK_SHIFT) ? FSHIFT : 0);
        bool handled = false; auto keep = handler_; return SUCCEEDED(keep->OnDirectMessage(this, m, with, &handled)) && handled;
    }
private:
    wrl::ComPtr<keys::IInputPreTranslateKeyboardSourceHandler> handler_;
};

class FocusArgs : public wrl::RuntimeClass<keys::IFocusChangedEventArgs> { InspectableClass(L"Windows.UI.Input.FocusChangedEventArgs", BaseTrust); public: NISSE_HANDLED };
class FocusSource : public wrl::RuntimeClass<keys::IInputFocusController, keys::IInputFocusController2, keys::IInputFocusController3, keys::IInputObject> {
    InspectableClass(L"Windows.UI.Input.InputFocusController", BaseTrust);
public:
    NISSE_QUEUE
    HWND window = nullptr;
    void Changed(bool got) noexcept
    {
        auto args = wrl::Make<FocusArgs>(); if (!args) return; wrl::ComPtr<FocusSource> keep(this); auto *me = static_cast<keys::IInputFocusController *>(this); auto *what = static_cast<keys::IFocusChangedEventArgs *>(args.Get());
        if (got) GotFocus_.InvokeAll(me, what); else LostFocus_.InvokeAll(me, what);
    }
    IFACEMETHODIMP get_HasFocus(boolean *value) override { *value = window && GetFocus() == window; return S_OK; }
    IFACEMETHODIMP TrySetFocus(boolean *result) override { if (window) SetFocus(window); return get_HasFocus(result); }
    IFACEMETHODIMP DepartFocus(keys::IFocusNavigationRequest *, keys::FocusNavigationResult *result) override { *result = keys::FocusNavigationResult_NotMoved; return S_OK; } // the program around the island hears it from the toolkit
    IFACEMETHODIMP get_ShouldShowKeyboardCues(boolean *value) override { *value = window && !(SendMessageW(window, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS); return S_OK; }
    NISSE_EVENT(GotFocus, keys::InputFocusController, keys::FocusChangedEventArgs)
    NISSE_EVENT(LostFocus, keys::InputFocusController, keys::FocusChangedEventArgs)
    NISSE_EVENT(NavigateFocusRequested, keys::InputFocusController, keys::FocusNavigationRequestEventArgs)
};

class ActivationArgs : public wrl::RuntimeClass<keys::IInputActivationListenerActivationChangedEventArgs> { InspectableClass(L"Windows.UI.Input.InputActivationListenerActivationChangedEventArgs", BaseTrust); };
class ActivationSource : public wrl::RuntimeClass<keys::IInputActivationListener, keys::IInputObject> {
    InspectableClass(L"Windows.UI.Input.InputActivationListener", BaseTrust);
public:
    NISSE_QUEUE
    void Look(HWND window) noexcept
    {
        HWND root = window ? GetAncestor(window, GA_ROOT) : nullptr; auto now = root && GetForegroundWindow() == root ? keys::InputActivationState_Activated : window ? keys::InputActivationState_Deactivated : keys::InputActivationState_None; if (now == state_) return;
        state_ = now; auto args = wrl::Make<ActivationArgs>(); wrl::ComPtr<ActivationSource> keep(this); if (args) InputActivationChanged_.InvokeAll(static_cast<keys::IInputActivationListener *>(this), static_cast<keys::IInputActivationListenerActivationChangedEventArgs *>(args.Get()));
    }
    IFACEMETHODIMP get_State(keys::InputActivationState *value) override { *value = state_; return S_OK; }
    NISSE_EVENT(InputActivationChanged, keys::InputActivationListener, keys::InputActivationListenerActivationChangedEventArgs)
private:
    keys::InputActivationState state_ = keys::InputActivationState_None;
};

// things dragged in from outside are not offered yet
class DragManager : public wrl::RuntimeClass<keys::DragDrop::IDragDropManager> {
    InspectableClass(L"Windows.UI.Input.DragDrop.DragDropManager", BaseTrust);
public:
    IFACEMETHODIMP get_AreConcurrentOperationsEnabled(boolean *value) override { *value = several_; return S_OK; }
    IFACEMETHODIMP put_AreConcurrentOperationsEnabled(boolean value) override { several_ = value; return S_OK; }
    NISSE_EVENT(TargetRequested, keys::DragDrop::DragDropManager, keys::DragDrop::DropOperationTargetRequestedEventArgs)
private:
    boolean several_ = FALSE;
};

// the edge and the title of a window: the system's own, so nothing of it is ever told
class EdgeSource : public wrl::RuntimeClass<keys::IInputNonClientPointerSource> {
    InspectableClass(L"Windows.UI.Input.InputNonClientPointerSource", BaseTrust);
public:
    IFACEMETHODIMP ClearAllRegionRects() override { for (auto &r : parts_) r.clear(); return S_OK; }
    IFACEMETHODIMP ClearRegionRects(keys::NonClientRegionKind kind) override { if (static_cast<UINT>(kind) >= ARRAYSIZE(parts_)) return E_INVALIDARG; parts_[kind].clear(); return S_OK; }
    IFACEMETHODIMP GetRegionRects(keys::NonClientRegionKind kind, UINT32 *count, ABI::Windows::Graphics::RectInt32 **rects) override
    {
        *count = 0; *rects = nullptr; if (static_cast<UINT>(kind) >= ARRAYSIZE(parts_)) return E_INVALIDARG; auto &from = parts_[kind]; if (from.empty()) return S_OK;
        *rects = static_cast<ABI::Windows::Graphics::RectInt32 *>(CoTaskMemAlloc(from.size() * sizeof(from[0]))); if (!*rects) return E_OUTOFMEMORY; memcpy(*rects, from.data(), from.size() * sizeof(from[0])); *count = static_cast<UINT32>(from.size()); return S_OK;
    }
    IFACEMETHODIMP SetRegionRects(keys::NonClientRegionKind kind, UINT32 count, ABI::Windows::Graphics::RectInt32 *rects) override { if (static_cast<UINT>(kind) >= ARRAYSIZE(parts_)) return E_INVALIDARG; parts_[kind].assign(rects, rects + count); return S_OK; }
    NISSE_EVENT(CaptionTapped, keys::InputNonClientPointerSource, keys::NonClientCaptionTappedEventArgs)
#define EDGE(Name) NISSE_EVENT(Name, keys::InputNonClientPointerSource, keys::NonClientPointerEventArgs)
    EDGE(PointerEntered) EDGE(PointerExited) EDGE(PointerMoved) EDGE(PointerPressed) EDGE(PointerReleased)
#undef EDGE
private:
    std::vector<ABI::Windows::Graphics::RectInt32> parts_[10];
};

class Request : public wrl::RuntimeClass<keys::IFocusNavigationRequest> {
    InspectableClass(L"Windows.UI.Input.FocusNavigationRequest", BaseTrust);
public:
    HRESULT RuntimeClassInitialize(keys::FocusNavigationReason reason, const found::Rect *hint, GUID id) noexcept
    {
        reason_ = reason; id_ = id; if (!hint) return S_OK; static const wchar_t name[] = L"Windows.Foundation.PropertyValue"; HSTRING_HEADER room; HSTRING text; wrl::ComPtr<found::IPropertyValueStatics> values; wrl::ComPtr<IInspectable> boxed;
        HRESULT hr = WindowsCreateStringReference(name, ARRAYSIZE(name) - 1, &room, &text); if (SUCCEEDED(hr)) hr = RoGetActivationFactory(text, __uuidof(found::IPropertyValueStatics), reinterpret_cast<void **>(values.GetAddressOf()));
        if (SUCCEEDED(hr)) hr = values->CreateRect(*hint, &boxed); if (SUCCEEDED(hr)) hr = boxed.As(&hint_); return hr;
    }
    IFACEMETHODIMP get_CorrelationId(GUID *value) override { *value = id_; return S_OK; }
    IFACEMETHODIMP get_HintRect(found::IReference<found::Rect> **value) override { return hint_.CopyTo(value); }
    IFACEMETHODIMP get_Reason(keys::FocusNavigationReason *value) override { *value = reason_; return S_OK; }
private:
    keys::FocusNavigationReason reason_ = keys::FocusNavigationReason_Programmatic; GUID id_ = {}; wrl::ComPtr<found::IReference<found::Rect>> hint_;
};

class All;
thread_local std::vector<All *> active; thread_local HWINEVENTHOOK watch;
void CALLBACK Foreground(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
class All : public Input {
public:
    bool Made() noexcept
    {
        pointer_ = wrl::Make<PointerSource>(); keyboard_ = wrl::Make<KeyboardSource>(); first_ = wrl::Make<FirstKeys>(); focus_ = wrl::Make<FocusSource>(); activation_ = wrl::Make<ActivationSource>(); drag_ = wrl::Make<DragManager>();
        return pointer_ && keyboard_ && first_ && focus_ && activation_ && drag_;
    }
    ~All() override { Disconnect(); }
    void Connect(HWND window, float scale) noexcept override
    {
        bool isNew = !window_; window_ = window; focus_->window = window; pointer_->Connect(window, scale); if (!isNew) return;
        active.push_back(this); if (!watch) watch = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, Foreground, 0, 0, WINEVENT_OUTOFCONTEXT); activation_->Look(window);
    }
    void Disconnect() noexcept override
    {
        if (!window_) return; window_ = nullptr; focus_->window = nullptr; pointer_->Disconnect(); for (size_t i = 0; i < active.size(); i++) if (active[i] == this) { active.erase(active.begin() + i); break; }
        if (active.empty() && watch) { UnhookWinEvent(watch); watch = nullptr; } activation_->Look(nullptr);
    }
    bool Message(HWND, UINT message, WPARAM w, LPARAM l, LRESULT *result) noexcept override
    {
        if (message == WM_SETFOCUS || message == WM_KILLFOCUS) { auto activation = activation_; auto focus = focus_; HWND window = window_; activation->Look(window); focus->Changed(message == WM_SETFOCUS); return true; }
        *result = 0; if (auto keyboard = keyboard_; keyboard->Message(message, w, l)) return true;
        auto pointer = pointer_; return window_ && pointer->Message(message, w, l, result);
    }
    HRESULT Get(REFIID iid, void **out) noexcept override
    {
        if (iid == __uuidof(keys::IInputPointerSource)) return pointer_->QueryInterface(iid, out);
        if (iid == __uuidof(keys::IInputKeyboardSource)) return keyboard_->QueryInterface(iid, out);
        if (iid == __uuidof(keys::IInputPreTranslateKeyboardSource)) return first_->QueryInterface(iid, out);
        if (iid == __uuidof(keys::IInputFocusController)) return focus_->QueryInterface(iid, out);
        if (iid == __uuidof(keys::IInputActivationListener)) return activation_->QueryInterface(iid, out);
        if (iid == __uuidof(keys::DragDrop::IDragDropManager)) return drag_->QueryInterface(iid, out);
        *out = nullptr; return E_NOINTERFACE;
    }
    void ShowActivation() noexcept override { auto keep = activation_; keep->Look(window_); }
    bool PreTranslate(const MSG *message) noexcept override { auto keep = first_; return keep->See(message); }
private:
    HWND window_ = nullptr; wrl::ComPtr<PointerSource> pointer_; wrl::ComPtr<KeyboardSource> keyboard_; wrl::ComPtr<FirstKeys> first_; wrl::ComPtr<FocusSource> focus_; wrl::ComPtr<ActivationSource> activation_; wrl::ComPtr<DragManager> drag_;
};
void CALLBACK Foreground(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD)
{
    auto now = active; for (All *one : now) for (All *still : active) if (still == one) { one->ShowActivation(); break; } // one may end another
}

template <typename T> HRESULT OfIsland(isle::IContentIsland *island, T **out) noexcept { *out = nullptr; Input *input = InputOfIsland(island); return input ? input->Get(__uuidof(T), reinterpret_cast<void **>(out)) : E_INVALIDARG; }
struct PointerMaker : wrl::ActivationFactory<keys::IInputPointerSourceStatics, keys::IInputPointerSourceStatics2> {
    IFACEMETHODIMP GetForIsland(isle::IContentIsland *island, keys::IInputPointerSource **out) override { return OfIsland(island, out); }
    IFACEMETHODIMP GetForVisual(pics::IVisual *, keys::IInputPointerSource **out) override { *out = nullptr; auto one = wrl::Make<PointerSource>(); if (!one) return E_OUTOFMEMORY; *out = one.Detach(); return S_OK; } // one that stays silent
    IFACEMETHODIMP RemoveForVisual(pics::IVisual *) override { return S_OK; }
};
struct KeyboardMaker : wrl::ActivationFactory<keys::IInputKeyboardSourceStatics, keys::IInputKeyboardSourceStatics2> {
    IFACEMETHODIMP GetKeyStateForCurrentThread(sys::VirtualKey key, keys::VirtualKeyStates *result) override { *result = StateOf(::GetKeyState(key)); return S_OK; }
    IFACEMETHODIMP GetForIsland(isle::IContentIsland *island, keys::IInputKeyboardSource **out) override { return OfIsland(island, out); }
};
struct FirstMaker : wrl::ActivationFactory<keys::IInputPreTranslateKeyboardSourceStatics> { IFACEMETHODIMP GetForIsland(isle::IContentIsland *island, keys::IInputPreTranslateKeyboardSource **out) override { return OfIsland(island, out); } };
struct FocusMaker : wrl::ActivationFactory<keys::IInputFocusControllerStatics> { IFACEMETHODIMP GetForIsland(isle::IContentIsland *island, keys::IInputFocusController **out) override { return OfIsland(island, out); } };
struct ActivationMaker : wrl::ActivationFactory<keys::IInputActivationListenerStatics, keys::IInputActivationListenerStatics2> { IFACEMETHODIMP GetForIsland(isle::IContentIsland *island, keys::IInputActivationListener **out) override { return OfIsland(island, out); } };
struct DragMaker : wrl::ActivationFactory<keys::DragDrop::IDragDropManagerStatics> { IFACEMETHODIMP GetForIsland(isle::IContentIsland *island, keys::DragDrop::IDragDropManager **out) override { return OfIsland(island, out); } };
struct EdgeMaker : wrl::ActivationFactory<keys::IInputNonClientPointerSourceStatics> { IFACEMETHODIMP GetForWindowId(WindowId, keys::IInputNonClientPointerSource **out) override { *out = nullptr; auto one = wrl::Make<EdgeSource>(); if (!one) return E_OUTOFMEMORY; *out = one.Detach(); return S_OK; } };
struct CursorMaker : wrl::ActivationFactory<keys::IInputSystemCursorStatics> { IFACEMETHODIMP Create(keys::InputSystemCursorShape shape, keys::IInputSystemCursor **out) override { *out = nullptr; auto one = wrl::Make<Cursor>(shape); if (!one) return E_OUTOFMEMORY; *out = one.Detach(); return S_OK; } };
struct RequestMaker : wrl::ActivationFactory<keys::IFocusNavigationRequestStatics> {
    IFACEMETHODIMP Create(keys::FocusNavigationReason reason, keys::IFocusNavigationRequest **out) override { GUID id = {}; CoCreateGuid(&id); return wrl::MakeAndInitialize<Request>(out, reason, nullptr, id); }
    IFACEMETHODIMP CreateWithHintRect(keys::FocusNavigationReason reason, found::Rect hint, keys::IFocusNavigationRequest **out) override { GUID id = {}; CoCreateGuid(&id); return wrl::MakeAndInitialize<Request>(out, reason, &hint, id); }
    IFACEMETHODIMP CreateWithHintRectAndId(keys::FocusNavigationReason reason, found::Rect hint, GUID id, keys::IFocusNavigationRequest **out) override { return wrl::MakeAndInitialize<Request>(out, reason, &hint, id); }
};
struct PointMaker : wrl::ActivationFactory<keys::IPointerPointStatics, wrl::CloakedIid<INissePointerPointMaker>> {
    IFACEMETHODIMP GetCurrentPoint(UINT32, keys::IPointerPoint **out) override { *out = nullptr; return newest ? newest.CopyTo(out) : E_INVALIDARG; }
    IFACEMETHODIMP GetCurrentPointTransformed(UINT32, keys::IPointerPointTransform *by, keys::IPointerPoint **out) override { *out = nullptr; wrl::ComPtr<INissePoint> one; if (!newest) return E_INVALIDARG; HRESULT hr = newest->QueryInterface(pointId, reinterpret_cast<void **>(one.GetAddressOf())); return FAILED(hr) ? hr : one->Transformed(by, out); }
    IFACEMETHODIMP GetIntermediatePoints(UINT32 id, found::Collections::IVector<keys::PointerPoint *> **out) override { return GetIntermediatePointsTransformed(id, nullptr, out); }
    IFACEMETHODIMP GetIntermediatePointsTransformed(UINT32 id, keys::IPointerPointTransform *by, found::Collections::IVector<keys::PointerPoint *> **out) override
    {
        *out = nullptr; wrl::ComPtr<keys::IPointerPoint> one; HRESULT hr = GetCurrentPointTransformed(id, by, &one); if (FAILED(hr)) return hr; auto list = wrl::Make<Points>(); if (!list) return E_OUTOFMEMORY; list->Append(one.Get()); *out = list.Detach(); return S_OK;
    }
    IFACEMETHODIMP MakeNonClientPoint(found::Point at, boolean contact, boolean before, WindowId, keys::IPointerPoint **made) override
    {
        *made = nullptr; Facts f = {}; f.at = f.raw = at; f.buttons = contact ? Left : 0; f.inRange = true; f.kind = contact && !before ? keys::PointerUpdateKind_LeftButtonPressed : !contact && before ? keys::PointerUpdateKind_LeftButtonReleased : keys::PointerUpdateKind_Other;
        f.frame = NextFrame(); f.time = static_cast<UINT64>(GetTickCount64()) * 1000; auto one = wrl::Make<Point>(f); if (!one) return E_OUTOFMEMORY; *made = one.Detach(); return S_OK;
    }
};
}

std::unique_ptr<Input> MakeInput() noexcept { std::unique_ptr<All> one(new (std::nothrow) All); if (one && !one->Made()) one.reset(); return one; }
HRESULT InputFactory(const wchar_t *name, IActivationFactory **out) noexcept
{
    if (!wcscmp(name, L"InputPointerSource")) return Give<PointerMaker>(out);
    if (!wcscmp(name, L"InputKeyboardSource")) return Give<KeyboardMaker>(out);
    if (!wcscmp(name, L"InputPreTranslateKeyboardSource")) return Give<FirstMaker>(out);
    if (!wcscmp(name, L"InputFocusController")) return Give<FocusMaker>(out);
    if (!wcscmp(name, L"InputActivationListener")) return Give<ActivationMaker>(out);
    if (!wcscmp(name, L"DragDrop.DragDropManager")) return Give<DragMaker>(out);
    if (!wcscmp(name, L"InputNonClientPointerSource")) return Give<EdgeMaker>(out);
    if (!wcscmp(name, L"InputSystemCursor")) return Give<CursorMaker>(out);
    if (!wcscmp(name, L"FocusNavigationRequest")) return Give<RequestMaker>(out);
    if (!wcscmp(name, L"PointerPoint")) return Give<PointMaker>(out);
    return GestureFactory(name, out);
}
}

// a point of an island as another element sees it; points that did not come from here have no such way of their own
extern "C" HRESULT WINAPI NisseTransformedPoint(ABI::Windows::UI::Input::IPointerPoint *from, ABI::Windows::UI::Input::IPointerPointTransform *by, ABI::Windows::UI::Input::IPointerPoint **out)
{
    Microsoft::WRL::ComPtr<nisse::INissePoint> one; *out = nullptr; HRESULT hr = from->QueryInterface(nisse::pointId, reinterpret_cast<void **>(one.GetAddressOf())); return FAILED(hr) ? hr : one->Transformed(by, out);
}
