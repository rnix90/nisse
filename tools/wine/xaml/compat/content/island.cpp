// SPDX-License-Identifier: MIT
// island.cpp: nisse's own content islands, and the windows they lie in (N-927t, step 4). Not open at Microsoft's; made from what WinUI's core calls and from the public reference.
// A bridge is a window in the program's window, with one more window inside that hears the mouse and the keys. The island's picture hangs in a box that is as much enlarged as the screen is,
// so that everything inside of an island counts in points of 1/96 inch. What changes at the window is told by a message, never inside of the call that changed it.
#include "parts.h"
#include <uiautomationcoreapi.h>
#include <corewindow.h>

namespace nisse {
class Island;
namespace {
const UINT tell = WM_APP + 1; // to the inner window: say what has changed
const wchar_t bridgeClass[] = L"Windows.UI.Composition.DesktopWindowContentBridge", popupClass[] = L"Windows.UI.Content.PopupWindowSiteBridge", inputClass[] = L"Windows.UI.Input.InputSite.WindowClass", earClass[] = L"nisse.Xaml.Environment";
enum { Size = 1, Scale = 2, Visible = 4, Enabled = 8 };
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a06") INisseIsland : public IUnknown { virtual Island *Self() noexcept = 0; };
const IID islandId = {0x6a5d2f0e, 0x7f0c, 0x4a55, {0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x06}};
LRESULT CALLBACK BridgeProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK InputProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK EarProc(HWND, UINT, WPARAM, LPARAM);

HINSTANCE Here() noexcept { HMODULE dll = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&Here), &dll); return dll; }
void Classes() noexcept
{
    static const bool done = [] {
        WNDCLASSEXW c = { sizeof(c) }; c.hInstance = Here(); c.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        c.lpfnWndProc = BridgeProc; c.lpszClassName = bridgeClass; RegisterClassExW(&c); c.lpszClassName = popupClass; RegisterClassExW(&c);
        c.lpfnWndProc = InputProc; c.lpszClassName = inputClass; RegisterClassExW(&c); c.lpfnWndProc = EarProc; c.lpszClassName = earClass; RegisterClassExW(&c); return true;
    }(); (void)done;
}

// where a window is and how it is scaled
class Converter : public wrl::RuntimeClass<isle::IContentCoordinateConverter> {
    InspectableClass(L"Windows.UI.Content.ContentCoordinateConverter", BaseTrust);
public:
    explicit Converter(HWND window) : window_(window) {}
    IFACEMETHODIMP ConvertScreenToLocalWithPoint(ABI::Windows::Graphics::PointInt32 from, found::Point *to) override
    {
        POINT p = { from.X, from.Y }; float s = ScaleOf(window_); if (window_) ScreenToClient(window_, &p); *to = { p.x / s, p.y / s }; return S_OK;
    }
    IFACEMETHODIMP ConvertScreenToLocalWithRect(ABI::Windows::Graphics::RectInt32 from, found::Rect *to) override
    {
        found::Point p; ConvertScreenToLocalWithPoint({ from.X, from.Y }, &p); float s = ScaleOf(window_); *to = { p.X, p.Y, from.Width / s, from.Height / s }; return S_OK;
    }
    IFACEMETHODIMP ConvertLocalToScreenWithPoint(found::Point from, ABI::Windows::Graphics::PointInt32 *to) override
    {
        float s = ScaleOf(window_); POINT p = { lroundf(from.X * s), lroundf(from.Y * s) }; if (window_) ClientToScreen(window_, &p); *to = { p.x, p.y }; return S_OK;
    }
    IFACEMETHODIMP ConvertLocalToScreenWithRect(found::Rect from, ABI::Windows::Graphics::RectInt32 *to) override
    {
        ABI::Windows::Graphics::PointInt32 p; ConvertLocalToScreenWithPoint({ from.X, from.Y }, &p); float s = ScaleOf(window_); *to = { p.X, p.Y, static_cast<INT32>(lroundf(from.Width * s)), static_cast<INT32>(lroundf(from.Height * s)) }; return S_OK;
    }
private:
    HWND window_;
};

class SettingArgs : public wrl::RuntimeClass<isle::IContentEnvironmentSettingChangedEventArgs> {
    InspectableClass(L"Windows.UI.Content.ContentEnvironmentSettingChangedEventArgs", BaseTrust);
public:
    explicit SettingArgs(const wchar_t *name) { WindowsCreateString(name, static_cast<UINT32>(wcslen(name)), &name_); }
    ~SettingArgs() { WindowsDeleteString(name_); }
    IFACEMETHODIMP get_SettingName(HSTRING *value) override { return WindowsDuplicateString(name_, value); }
private:
    HSTRING name_ = nullptr;
};
class EnvironmentArgs : public wrl::RuntimeClass<isle::IContentEnvironmentStateChangedEventArgs> {
    InspectableClass(L"Windows.UI.Content.ContentEnvironmentStateChangedEventArgs", BaseTrust);
public:
    EnvironmentArgs(bool window, bool display, bool scale) : window_(window), display_(display), scale_(scale) {}
    IFACEMETHODIMP get_DidAppWindowIdChange(boolean *value) override { *value = window_; return S_OK; }
    IFACEMETHODIMP get_DidDisplayIdChange(boolean *value) override { *value = display_; return S_OK; }
    IFACEMETHODIMP get_DidDisplayScaleChange(boolean *value) override { *value = scale_; return S_OK; }
private:
    bool window_, display_, scale_;
};

// the window and the screen around an island. Only windows that stand alone hear of settings, so there is one of those, never shown, that listens.
class Environment : public wrl::RuntimeClass<isle::IContentIslandEnvironment, isle::IContentIslandEnvironmentExperimental> {
    InspectableClass(L"Windows.UI.Content.ContentIslandEnvironment", BaseTrust);
public:
    ~Environment() { Attach(nullptr); }
    void Attach(HWND site) noexcept
    {
        site_ = site;
        if (site && !ear_) { Classes(); ear_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, earClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, Here(), nullptr); if (ear_) SetWindowLongPtrW(ear_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this)); }
        if (!site && ear_) { HWND gone = ear_; ear_ = nullptr; SetWindowLongPtrW(gone, GWLP_USERDATA, 0); DestroyWindow(gone); }
    }
    void Setting(const wchar_t *name) noexcept { auto args = wrl::Make<SettingArgs>(name); if (args) SettingChanged_.InvokeAll(static_cast<isle::IContentIslandEnvironment *>(this), static_cast<isle::IContentEnvironmentSettingChangedEventArgs *>(args.Get())); }
    void Theme() noexcept { ThemeChanged_.InvokeAll(static_cast<isle::IContentIslandEnvironment *>(this), static_cast<IInspectable *>(nullptr)); }
    void State(bool window, bool display, bool scale) noexcept { auto args = wrl::Make<EnvironmentArgs>(window, display, scale); if (args) StateChanged_.InvokeAll(static_cast<isle::IContentIslandEnvironment *>(this), static_cast<isle::IContentEnvironmentStateChangedEventArgs *>(args.Get())); }

    IFACEMETHODIMP get_AppWindowId(WindowId *value) override { *value = IdOf(site_ ? GetAncestor(site_, GA_ROOT) : nullptr); return S_OK; }
    IFACEMETHODIMP get_DisplayId(ABI::Windows::Graphics::DisplayId *value) override { value->Value = reinterpret_cast<UINT_PTR>(MonitorFromWindow(site_, MONITOR_DEFAULTTOPRIMARY)); return S_OK; }
    IFACEMETHODIMP get_DisplayScale(FLOAT *value) override { *value = ScaleOf(site_); return S_OK; }
    IFACEMETHODIMP get_CurrentOrientation(isle::ContentDisplayOrientations *value) override
    {
        MONITORINFO m = { sizeof(m) }; GetMonitorInfoW(MonitorFromWindow(site_, MONITOR_DEFAULTTOPRIMARY), &m);
        *value = m.rcMonitor.bottom - m.rcMonitor.top > m.rcMonitor.right - m.rcMonitor.left ? isle::ContentDisplayOrientations_Portrait : isle::ContentDisplayOrientations_Landscape; return S_OK;
    }
    NISSE_EVENT(SettingChanged, isle::ContentIslandEnvironment, isle::ContentEnvironmentSettingChangedEventArgs)
    NISSE_EVENT(StateChanged, isle::ContentIslandEnvironment, isle::ContentEnvironmentStateChangedEventArgs)
    NISSE_EVENT(ThemeChanged, isle::ContentIslandEnvironment, IInspectable)
private:
    HWND site_ = nullptr, ear_ = nullptr;
};

class IslandArgs : public wrl::RuntimeClass<isle::IContentIslandStateChangedEventArgs> {
    InspectableClass(L"Windows.UI.Content.ContentIslandStateChangedEventArgs", BaseTrust);
public:
    explicit IslandArgs(UINT what) : what_(what) {}
    IFACEMETHODIMP get_DidActualSizeChange(boolean *value) override { *value = (what_ & Size) != 0; return S_OK; }
    IFACEMETHODIMP get_DidLayoutDirectionChange(boolean *value) override { *value = FALSE; return S_OK; }
    IFACEMETHODIMP get_DidRasterizationScaleChange(boolean *value) override { *value = (what_ & Scale) != 0; return S_OK; }
    IFACEMETHODIMP get_DidSiteEnabledChange(boolean *value) override { *value = (what_ & Enabled) != 0; return S_OK; }
    IFACEMETHODIMP get_DidSiteVisibleChange(boolean *value) override { *value = (what_ & Visible) != 0; return S_OK; }
private:
    UINT what_;
};
class AutomationArgs : public wrl::RuntimeClass<isle::IContentIslandAutomationProviderRequestedEventArgs> {
    InspectableClass(L"Windows.UI.Content.ContentIslandAutomationProviderRequestedEventArgs", BaseTrust);
public:
    IFACEMETHODIMP get_AutomationProvider(IInspectable **value) override { return provider_.CopyTo(value); }
    IFACEMETHODIMP put_AutomationProvider(IInspectable *value) override { provider_ = value; return S_OK; }
    IFACEMETHODIMP get_Handled(boolean *value) override { *value = handled_; return S_OK; }
    IFACEMETHODIMP put_Handled(boolean value) override { handled_ = value; return S_OK; }
private:
    wrl::ComPtr<IInspectable> provider_; boolean handled_ = FALSE;
};

// an IInspectable around something that is only an IUnknown, such as a provider of automation
class Wrapped : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::WinRt>, IInspectable> {
public:
    explicit Wrapped(IUnknown *inner) : inner_(inner) {}
    IFACEMETHODIMP QueryInterface(REFIID iid, void **out) override { if (iid == __uuidof(IInspectable) || iid == __uuidof(IUnknown)) return RuntimeClassT::QueryInterface(iid, out); return inner_->QueryInterface(iid, out); }
private:
    wrl::ComPtr<IUnknown> inner_;
};
}

class Island : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>, isle::IContentIsland, isle::IContentIslandAutomation, isle::IContentIslandExperimental, ABI::Windows::UI::IClosableNotifier,
    pics::ICompositionSupportsSystemBackdrop, found::IClosable, wrl::CloakedIid<InputSiteHelper::IIslandInputSite>, wrl::CloakedIid<INisseIsland>> {
    InspectableClass(L"Windows.UI.Content.ContentIsland", BaseTrust);
public:
    HRESULT RuntimeClassInitialize(pics::IVisual *root) noexcept
    {
        if (!root) return E_INVALIDARG; static LONG64 last; id_ = static_cast<UINT64>(InterlockedIncrement64(&last)); root_ = root;
        wrl::ComPtr<pics::ICompositionObject> object; HRESULT hr = root_.As(&object); if (SUCCEEDED(hr)) hr = object->get_Compositor(&compositor_);
        if (SUCCEEDED(hr)) { environment_ = wrl::Make<Environment>(); input_ = MakeInput(); if (!environment_ || !input_) hr = E_OUTOFMEMORY; }
        return hr;
    }
    ~Island() { if (input_) input_->Disconnect(); if (environment_) environment_->Attach(nullptr); }
    Island *Self() noexcept override { return this; }

    // from the bridge
    HRESULT Connect(HWND window, HWND inner, pics::IVisual *box) noexcept
    {
        if (closed_) return RO_E_CLOSED; if (connected_) return E_ILLEGAL_METHOD_CALL;
        window_ = inner; box_ = box; connected_ = true; environment_->Attach(window); HRESULT hr = Hang(); if (FAILED(hr)) { connected_ = false; return hr; }
        input_->Connect(inner, scale_); wrl::ComPtr<Island> keep(this); Connected_.InvokeAll(static_cast<isle::IContentIsland *>(this), static_cast<IInspectable *>(nullptr)); return S_OK;
    }
    void Disconnect() noexcept
    {
        if (!connected_) return; wrl::ComPtr<Island> keep(this); connected_ = false; input_->Disconnect(); environment_->Attach(nullptr); Unhang(); window_ = nullptr; box_.Reset();
        Disconnected_.InvokeAll(static_cast<isle::IContentIsland *>(this), static_cast<IInspectable *>(nullptr));
    }
    void Site(float width, float height, float scale, bool visible, bool enabled) noexcept
    {
        UINT what = (width != size_.X || height != size_.Y ? Size : 0) | (scale != scale_ ? Scale : 0) | (visible != visible_ ? Visible : 0) | (enabled != enabled_ ? Enabled : 0); if (!what) return;
        size_ = { width, height }; scale_ = scale; visible_ = visible; enabled_ = enabled; SizeBack();
        if (what & Scale && connected_) input_->Connect(window_, scale_);
        if (!untold_ && window_) PostMessageW(window_, tell, 0, 0); untold_ |= what;
    }
    void Tell() noexcept
    {
        UINT what = untold_; untold_ = 0; if (!what || closed_) return; wrl::ComPtr<Island> keep(this);
        if (what & Scale) environment_->State(false, false, true);
        auto args = wrl::Make<IslandArgs>(what); if (args) StateChanged_.InvokeAll(static_cast<isle::IContentIsland *>(this), static_cast<isle::IContentIslandStateChangedEventArgs *>(args.Get()));
    }
    Input *GetInput() noexcept { return input_.get(); }
    HRESULT Automation(IInspectable **provider) noexcept
    {
        *provider = nullptr; auto args = wrl::Make<AutomationArgs>(); if (!args) return E_OUTOFMEMORY; wrl::ComPtr<Island> keep(this);
        AutomationProviderRequested_.InvokeAll(static_cast<isle::IContentIsland *>(this), static_cast<isle::IContentIslandAutomationProviderRequestedEventArgs *>(args.Get())); return args->get_AutomationProvider(provider);
    }

    IFACEMETHODIMP get_ActualSize(found::Numerics::Vector2 *value) override { *value = size_; return S_OK; }
    IFACEMETHODIMP get_Compositor(pics::ICompositor **value) override { return compositor_.CopyTo(value); }
    IFACEMETHODIMP get_CoordinateConverter(isle::IContentCoordinateConverter **value) override { *value = nullptr; auto one = wrl::Make<Converter>(window_); if (!one) return E_OUTOFMEMORY; *value = one.Detach(); return S_OK; }
    IFACEMETHODIMP get_DispatcherQueue(sys::IDispatcherQueue **value) override { return QueueOfThread(value); }
    IFACEMETHODIMP get_Environment(isle::IContentIslandEnvironment **value) override { environment_->AddRef(); *value = environment_.Get(); return S_OK; }
    IFACEMETHODIMP get_IsConnected(boolean *value) override { *value = connected_; return S_OK; }
    IFACEMETHODIMP get_Id(UINT64 *value) override { *value = id_; return S_OK; }
    IFACEMETHODIMP get_IsSiteVisible(boolean *value) override { *value = visible_; return S_OK; }
    IFACEMETHODIMP get_LayoutDirection(isle::ContentLayoutDirection *value) override { *value = isle::ContentLayoutDirection_LeftToRight; return S_OK; }
    IFACEMETHODIMP get_RasterizationScale(FLOAT *value) override { *value = scale_; return S_OK; }
    IFACEMETHODIMP RequestSize(found::Numerics::Vector2 size) override { wanted_ = size; return S_OK; }
    IFACEMETHODIMP GetAutomationHostProvider(IInspectable **value) override
    {
        *value = nullptr; if (!window_) return S_OK; wrl::ComPtr<IRawElementProviderSimple> host; HRESULT hr = UiaHostProviderFromHwnd(window_, &host); if (FAILED(hr)) return hr;
        auto one = wrl::Make<Wrapped>(host.Get()); if (!one) return E_OUTOFMEMORY; *value = one.Detach(); return S_OK;
    }
    NISSE_EVENT(AutomationProviderRequested, isle::ContentIsland, isle::ContentIslandAutomationProviderRequestedEventArgs)
    NISSE_EVENT(StateChanged, isle::ContentIsland, isle::ContentIslandStateChangedEventArgs)

    IFACEMETHODIMP get_AutomationOption(isle::ContentAutomationOptions *value) override { *value = automation_; return S_OK; }
    IFACEMETHODIMP put_AutomationOption(isle::ContentAutomationOptions value) override { automation_ = value; return S_OK; }
    IFACEMETHODIMP get_FragmentRootAutomationProvider(IInspectable **value) override { *value = nullptr; return S_OK; }
    IFACEMETHODIMP get_NextSiblingAutomationProvider(IInspectable **value) override { *value = nullptr; return S_OK; }
    IFACEMETHODIMP get_ParentAutomationProvider(IInspectable **value) override { *value = nullptr; return S_OK; }
    IFACEMETHODIMP get_PreviousSiblingAutomationProvider(IInspectable **value) override { *value = nullptr; return S_OK; }

    IFACEMETHODIMP get_Root(pics::IVisual **value) override { return root_.CopyTo(value); }
    IFACEMETHODIMP put_Root(pics::IVisual *value) override { Unhang(); root_ = value; return connected_ ? Hang() : S_OK; }
    NISSE_EVENT(Connected, isle::ContentIsland, IInspectable)
    NISSE_EVENT(Disconnected, isle::ContentIsland, IInspectable)

    IFACEMETHODIMP get_IsClosed(boolean *value) override { *value = closed_; return S_OK; }
    NISSE_CLOSE_EVENT(Closed)
    NISSE_CLOSE_EVENT(FrameworkClosed)
    IFACEMETHODIMP Close() override
    {
        if (closed_) return S_OK; wrl::ComPtr<Island> keep(this); closed_ = true; Disconnect(); FrameworkClosed_.InvokeAll(); Closed_.InvokeAll(); return S_OK;
    }

    IFACEMETHODIMP get_SystemBackdrop(pics::ICompositionBrush **value) override { return brush_.CopyTo(value); }
    IFACEMETHODIMP put_SystemBackdrop(pics::ICompositionBrush *value) override
    {
        brush_ = value; HRESULT hr = S_OK;
        if (!back_ && value) { hr = compositor_->CreateSpriteVisual(&back_); if (SUCCEEDED(hr) && connected_) { Unhang(); hr = Hang(); } SizeBack(); }
        return SUCCEEDED(hr) && back_ ? back_->put_Brush(value) : hr;
    }
    IFACEMETHODIMP get_InputHwnd(HWND *window) override { *window = window_; return window_ ? S_OK : S_FALSE; }
private:
    HRESULT Hang() noexcept
    {
        wrl::ComPtr<pics::IContainerVisual> box; wrl::ComPtr<pics::IVisualCollection> inside; HRESULT hr = box_.As(&box); if (SUCCEEDED(hr)) hr = box->get_Children(&inside);
        if (SUCCEEDED(hr) && root_) hr = inside->InsertAtTop(root_.Get());
        if (SUCCEEDED(hr) && back_) { wrl::ComPtr<pics::IVisual> back; back_.As(&back); hr = inside->InsertAtBottom(back.Get()); }
        return hr;
    }
    void Unhang() noexcept { wrl::ComPtr<pics::IContainerVisual> box; wrl::ComPtr<pics::IVisualCollection> inside; if (box_ && SUCCEEDED(box_.As(&box)) && SUCCEEDED(box->get_Children(&inside))) inside->RemoveAll(); }
    void SizeBack() noexcept { wrl::ComPtr<pics::IVisual> back; if (back_ && SUCCEEDED(back_.As(&back))) back->put_Size(size_); }

    wrl::ComPtr<pics::IVisual> root_, box_; wrl::ComPtr<pics::ICompositor> compositor_; wrl::ComPtr<Environment> environment_; std::unique_ptr<Input> input_; wrl::ComPtr<pics::ICompositionBrush> brush_; wrl::ComPtr<pics::ISpriteVisual> back_;
    HWND window_ = nullptr; UINT64 id_ = 0; found::Numerics::Vector2 size_ = {}, wanted_ = {}; float scale_ = 1; bool visible_ = false, enabled_ = true, connected_ = false, closed_ = false; UINT untold_ = 0;
    isle::ContentAutomationOptions automation_ = isle::ContentAutomationOptions_None;
};

static Island *SelfOf(isle::IContentIsland *island) noexcept { wrl::ComPtr<INisseIsland> mine; return island && SUCCEEDED(island->QueryInterface(islandId, reinterpret_cast<void **>(mine.GetAddressOf()))) ? mine->Self() : nullptr; }
Input *InputOfIsland(isle::IContentIsland *island) noexcept { Island *one = SelfOf(island); return one ? one->GetInput() : nullptr; }

namespace {
// what every kind of bridge has: the two windows, the target of the pictures, and the island. Whoever owns it hears when the window goes away by itself.
class Place {
public:
    explicit Place(IInspectable *owner) noexcept : owner_(owner) {}
    ~Place() { End(); }
    HRESULT Open(pics::ICompositor *compositor, HWND parent, bool popup) noexcept
    {
        Classes(); if (!compositor || (!popup && !IsWindow(parent))) return E_INVALIDARG; compositor_ = compositor;
        outer_ = popup ? CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, popupClass, L"", WS_POPUP, 0, 0, 0, 0, parent, nullptr, Here(), nullptr)
                       : CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, bridgeClass, L"", WS_CHILD, 0, 0, 0, 0, parent, nullptr, Here(), nullptr);
        if (!outer_) return HRESULT_FROM_WIN32(GetLastError());
        inner_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, inputClass, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, outer_, nullptr, Here(), nullptr); if (!inner_) return HRESULT_FROM_WIN32(GetLastError());
        SetWindowLongPtrW(outer_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this)); SetWindowLongPtrW(inner_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        wrl::ComPtr<pics::ICompositorDesktopInterop> desktop; wrl::ComPtr<pics::IContainerVisual> box; HRESULT hr = compositor->CreateContainerVisual(&box); if (SUCCEEDED(hr)) hr = box.As(&box_);
        if (SUCCEEDED(hr)) hr = compositor->QueryInterface(__uuidof(pics::ICompositorDesktopInterop), reinterpret_cast<void **>(desktop.GetAddressOf()));
        if (SUCCEEDED(hr)) hr = desktop->CreateDesktopWindowTarget(inner_, TRUE, &desk_); if (SUCCEEDED(hr)) hr = desk_.As(&target_); if (SUCCEEDED(hr)) hr = target_->put_Root(box_.Get());
        return hr;
    }
    HRESULT Connect(isle::IContentIsland *island) noexcept
    {
        Island *one = SelfOf(island); if (!one) return E_INVALIDARG; if (!outer_) return RO_E_CLOSED; if (island_.Get() == one) return S_OK;
        if (island_) { wrl::ComPtr<Island> old = std::move(island_); old->Disconnect(); }
        island_ = one; Look(); return one->Connect(outer_, inner_, box_.Get());
    }
    void Look() noexcept // at the window, and tell the island
    {
        if (!outer_ || !inner_) return; RECT r = {}; GetClientRect(outer_, &r); float s = ScaleOf(outer_);
        RECT was = {}; GetClientRect(inner_, &was); if (was.right != r.right || was.bottom != r.bottom) SetWindowPos(inner_, nullptr, 0, 0, r.right, r.bottom, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOMOVE);
        if (s != scale_ && box_) { scale_ = s; box_->put_Scale({ s, s, 1 }); }
        if (island_) island_->Site(r.right / s, r.bottom / s, s, (GetWindowLongW(outer_, GWL_STYLE) & WS_VISIBLE) != 0, IsWindowEnabled(outer_) != 0);
    }
    void End() noexcept
    {
        HWND outer = outer_, inner = inner_; outer_ = inner_ = nullptr; wrl::ComPtr<Island> island = std::move(island_); if (island) island->Disconnect();
        if (target_) target_->put_Root(nullptr); wrl::ComPtr<found::IClosable> shut; if (desk_ && SUCCEEDED(desk_.As(&shut))) shut->Close(); target_.Reset(); desk_.Reset(); box_.Reset();
        if (inner) SetWindowLongPtrW(inner, GWLP_USERDATA, 0); if (outer) { SetWindowLongPtrW(outer, GWLP_USERDATA, 0); DestroyWindow(outer); }
    }
    void Gone() noexcept { wrl::ComPtr<IInspectable> keep(owner_); HWND outer = outer_; outer_ = nullptr; if (outer) SetWindowLongPtrW(outer, GWLP_USERDATA, 0); if (gone) gone(); End(); }
    HWND Outer() const noexcept { return outer_; }
    HWND Inner() const noexcept { return inner_; }
    Island *Inside() const noexcept { return island_.Get(); }
    std::function<void()> gone;
private:
    IInspectable *owner_; HWND outer_ = nullptr, inner_ = nullptr; float scale_ = 1; wrl::ComPtr<Island> island_; wrl::ComPtr<pics::ICompositor> compositor_;
    wrl::ComPtr<pics::Desktop::IDesktopWindowTarget> desk_; wrl::ComPtr<pics::ICompositionTarget> target_; wrl::ComPtr<pics::IVisual> box_;
};

LRESULT CALLBACK BridgeProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    Place *place = reinterpret_cast<Place *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_WINDOWPOSCHANGED: case WM_ENABLE: case WM_DPICHANGED_AFTERPARENT: if (place) place->Look(); return 0;
    case WM_STYLECHANGED: case WM_DPICHANGED: if (place) place->Look(); break;
    case WM_SETFOCUS: if (place && place->Inner()) SetFocus(place->Inner()); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: if (GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_NOACTIVATE) return MA_NOACTIVATE; break;
    case WM_DESTROY: if (place) place->Gone(); break;
    }
    return DefWindowProcW(window, message, w, l);
}
LRESULT CALLBACK InputProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    Place *place = reinterpret_cast<Place *>(GetWindowLongPtrW(window, GWLP_USERDATA)); wrl::ComPtr<Island> island = place ? place->Inside() : nullptr; LRESULT result = 0;
    if (message == tell) { if (island) island->Tell(); return 0; }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_GETOBJECT && static_cast<LONG>(l) == UiaRootObjectId && island) {
        wrl::ComPtr<IInspectable> made; wrl::ComPtr<IRawElementProviderSimple> provider; if (SUCCEEDED(island->Automation(&made)) && made && SUCCEEDED(made.As(&provider))) return UiaReturnRawElementProvider(window, w, l, provider.Get());
    }
    if (island && island->GetInput()->Message(window, message, w, l, &result)) return result;
    return DefWindowProcW(window, message, w, l);
}
LRESULT CALLBACK EarProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    Environment *around = reinterpret_cast<Environment *>(GetWindowLongPtrW(window, GWLP_USERDATA)); wrl::ComPtr<Environment> keep(around);
    if (around) switch (message) {
    case WM_SETTINGCHANGE: around->Setting(l ? reinterpret_cast<const wchar_t *>(l) : L""); break;
    case WM_THEMECHANGED: case WM_SYSCOLORCHANGE: around->Theme(); break;
    case WM_DISPLAYCHANGE: around->State(false, true, false); break;
    }
    return DefWindowProcW(window, message, w, l);
}

template <typename... Kinds> class BridgeOf : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>, Kinds..., isle::IContentSiteBridge, ABI::Windows::UI::IClosableNotifier, found::IClosable> {
public:
    BridgeOf() : place_(static_cast<IInspectable *>(static_cast<isle::IContentSiteBridge *>(this))) { place_.gone = [this] { closed_ = true; FrameworkClosed_.InvokeAll(); Closed_.InvokeAll(); }; }
    IFACEMETHODIMP get_LayoutDirectionOverride(found::IReference<isle::ContentLayoutDirection> **value) override { return direction_.CopyTo(value); }
    IFACEMETHODIMP put_LayoutDirectionOverride(found::IReference<isle::ContentLayoutDirection> *value) override { direction_ = value; return S_OK; }
    IFACEMETHODIMP get_IsClosed(boolean *value) override { *value = closed_; return S_OK; }
    NISSE_CLOSE_EVENT(Closed)
    NISSE_CLOSE_EVENT(FrameworkClosed)
    IFACEMETHODIMP Close() override { if (closed_) return S_OK; closed_ = true; place_.End(); Closed_.InvokeAll(); return S_OK; }
protected:
    HRESULT Showing(int how) noexcept { if (!place_.Outer()) return RO_E_CLOSED; ShowWindow(place_.Outer(), how); return S_OK; }
    HRESULT Moving(ABI::Windows::Graphics::RectInt32 r) noexcept { return !place_.Outer() ? RO_E_CLOSED : SetWindowPos(place_.Outer(), nullptr, r.X, r.Y, r.Width, r.Height, SWP_NOACTIVATE | SWP_NOZORDER) ? S_OK : HRESULT_FROM_WIN32(GetLastError()); }
    Place place_; bool closed_ = false; wrl::ComPtr<found::IReference<isle::ContentLayoutDirection>> direction_;
};

class PopupBridge : public BridgeOf<isle::IDesktopPopupSiteBridge, isle::IDesktopPopupSiteBridge2, isle::IPopupWindowSiteBridge> {
    InspectableClass(L"Windows.UI.Content.DesktopPopupSiteBridge", BaseTrust);
public:
    HRESULT RuntimeClassInitialize(pics::ICompositor *compositor, HWND owner) noexcept { return place_.Open(compositor, owner, true); }
    IFACEMETHODIMP get_WindowId(WindowId *value) override { *value = IdOf(place_.Outer()); return S_OK; }
    IFACEMETHODIMP Connect(isle::IContentIsland *island) override { return place_.Connect(island); }
    IFACEMETHODIMP Show() override { if (!place_.Outer()) return RO_E_CLOSED; SetWindowPos(place_.Outer(), HWND_TOP, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW); return S_OK; }
    IFACEMETHODIMP Hide() override { return Showing(SW_HIDE); }
    IFACEMETHODIMP MoveAndResize(ABI::Windows::Graphics::RectInt32 rect) override { return Moving(rect); }
    IFACEMETHODIMP get_AnchoringBehavior(isle::PopupAnchor *value) override { *value = anchor_; return S_OK; }
    IFACEMETHODIMP put_AnchoringBehavior(isle::PopupAnchor value) override { anchor_ = value; return S_OK; }
private:
    isle::PopupAnchor anchor_ = isle::PopupAnchor_None;
};

class ChildBridge : public BridgeOf<isle::IDesktopChildSiteBridge, isle::IDesktopSiteBridge, isle::IDesktopSiteBridge2> {
    InspectableClass(L"Windows.UI.Content.DesktopChildSiteBridge", BaseTrust);
public:
    HRESULT RuntimeClassInitialize(pics::ICompositor *compositor, HWND parent) noexcept { compositor_ = compositor; return place_.Open(compositor, parent, false); }
    IFACEMETHODIMP get_ResizePolicy(isle::ContentSizePolicy *value) override { *value = policy_; return S_OK; }
    IFACEMETHODIMP put_ResizePolicy(isle::ContentSizePolicy value) override { policy_ = value; return S_OK; }
    IFACEMETHODIMP get_WindowId(WindowId *value) override { *value = IdOf(place_.Outer()); return S_OK; }
    IFACEMETHODIMP Connect(isle::IContentIsland *island) override { return place_.Connect(island); }
    IFACEMETHODIMP Show() override { return Showing(SW_SHOWNA); }
    IFACEMETHODIMP Hide() override { return Showing(SW_HIDE); }
    IFACEMETHODIMP Enable() override { EnableWindow(place_.Outer(), TRUE); return S_OK; }
    IFACEMETHODIMP Disable() override { EnableWindow(place_.Outer(), FALSE); return S_OK; }
    IFACEMETHODIMP MoveAndResize(ABI::Windows::Graphics::RectInt32 rect) override { return Moving(rect); }
    IFACEMETHODIMP TryCreatePopupSiteBridge(isle::IPopupWindowSiteBridge **result) override { return wrl::MakeAndInitialize<PopupBridge>(result, compositor_.Get(), GetAncestor(place_.Outer(), GA_ROOT)); }
private:
    wrl::ComPtr<pics::ICompositor> compositor_; isle::ContentSizePolicy policy_ = isle::ContentSizePolicy_None;
};
class CoreBridge : public BridgeOf<isle::ICoreWindowSiteBridge> {
    InspectableClass(L"Windows.UI.Content.CoreWindowSiteBridge", BaseTrust);
public:
    HRESULT RuntimeClassInitialize(pics::ICompositor *compositor, ABI::Windows::UI::Core::ICoreWindow *window) noexcept
    {
        wrl::ComPtr<ICoreWindowInterop> interop; HWND parent = nullptr; HRESULT hr = window ? window->QueryInterface(__uuidof(ICoreWindowInterop), reinterpret_cast<void **>(interop.GetAddressOf())) : E_INVALIDARG;
        if (SUCCEEDED(hr)) hr = interop->get_WindowHandle(&parent); if (SUCCEEDED(hr)) hr = place_.Open(compositor, parent, false); if (FAILED(hr)) return hr;
        RECT r = {}; GetClientRect(parent, &r); SetWindowPos(place_.Outer(), nullptr, 0, 0, r.right, r.bottom, SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW); return S_OK;
    }
    IFACEMETHODIMP Connect(isle::IContentIsland *island) override { return place_.Connect(island); }
};

struct IslandMaker : wrl::ActivationFactory<isle::IContentIslandStatics> { IFACEMETHODIMP Create(pics::IVisual *root, isle::IContentIsland **out) override { return wrl::MakeAndInitialize<Island>(out, root); } };
struct ConverterMaker : wrl::ActivationFactory<isle::IContentCoordinateConverterStatics> {
    IFACEMETHODIMP CreateForWindowId(WindowId id, isle::IContentCoordinateConverter **out) override { *out = nullptr; if (!IsWindow(WindowOf(id))) return E_INVALIDARG; auto one = wrl::Make<Converter>(WindowOf(id)); if (!one) return E_OUTOFMEMORY; *out = one.Detach(); return S_OK; }
};
struct ChildMaker : wrl::ActivationFactory<isle::IDesktopChildSiteBridgeStatics> { IFACEMETHODIMP Create(pics::ICompositor *compositor, WindowId parent, isle::IDesktopChildSiteBridge **out) override { return wrl::MakeAndInitialize<ChildBridge>(out, compositor, WindowOf(parent)); } };
struct CoreMaker : wrl::ActivationFactory<isle::ICoreWindowSiteBridgeStatics> { IFACEMETHODIMP Create(pics::ICompositor *compositor, ABI::Windows::UI::Core::ICoreWindow *window, isle::ICoreWindowSiteBridge **out) override { return wrl::MakeAndInitialize<CoreBridge>(out, compositor, window); } };
struct PopupMaker : wrl::ActivationFactory<isle::IDesktopPopupSiteBridgeStatics> {
    IFACEMETHODIMP Create(isle::IContentIsland *parent, isle::IDesktopPopupSiteBridge **out) override
    {
        *out = nullptr; Island *one = SelfOf(parent); if (!one) return E_INVALIDARG; wrl::ComPtr<pics::ICompositor> compositor; HWND inner = nullptr; one->get_Compositor(&compositor); one->get_InputHwnd(&inner);
        return wrl::MakeAndInitialize<PopupBridge>(out, compositor.Get(), inner ? GetAncestor(inner, GA_ROOT) : nullptr);
    }
};
}

Input *InputOfWindow(HWND window) noexcept
{
    wchar_t name[64] = L""; for (; window; window = GetParent(window)) {
        GetClassNameW(window, name, ARRAYSIZE(name)); DWORD process = 0; GetWindowThreadProcessId(window, &process); if (process != GetCurrentProcessId()) return nullptr;
        if (!wcscmp(name, inputClass)) { Place *place = reinterpret_cast<Place *>(GetWindowLongPtrW(window, GWLP_USERDATA)); return place && place->Inside() ? place->Inside()->GetInput() : nullptr; }
        if (!(GetWindowLongW(window, GWL_STYLE) & WS_CHILD)) break;
    }
    return nullptr;
}
HRESULT QueueOfThread(sys::IDispatcherQueue **queue) noexcept
{
    static const wchar_t name[] = L"Windows.System.DispatcherQueue"; HSTRING_HEADER room; HSTRING text; wrl::ComPtr<sys::IDispatcherQueueStatics> all; *queue = nullptr;
    HRESULT hr = WindowsCreateStringReference(name, ARRAYSIZE(name) - 1, &room, &text); if (SUCCEEDED(hr)) hr = RoGetActivationFactory(text, __uuidof(sys::IDispatcherQueueStatics), reinterpret_cast<void **>(all.GetAddressOf())); return SUCCEEDED(hr) ? all->GetForCurrentThread(queue) : hr;
}
HRESULT IslandFactory(const wchar_t *name, IActivationFactory **out) noexcept
{
    if (!wcscmp(name, L"ContentIsland")) return Give<IslandMaker>(out);
    if (!wcscmp(name, L"ContentCoordinateConverter")) return Give<ConverterMaker>(out);
    if (!wcscmp(name, L"DesktopChildSiteBridge")) return Give<ChildMaker>(out);
    if (!wcscmp(name, L"CoreWindowSiteBridge")) return Give<CoreMaker>(out);
    if (!wcscmp(name, L"DesktopPopupSiteBridge")) return Give<PopupMaker>(out);
    return REGDB_E_CLASSNOTREG;
}
}

// the toolkit asks here first; only what nisse makes itself is answered, everything else is Windows' to answer
extern "C" HRESULT WINAPI NisseSeamFactory(HSTRING name, IActivationFactory **out)
{
    static const wchar_t content[] = L"Windows.UI.Content.", input[] = L"Windows.UI.Input."; *out = nullptr; const wchar_t *text = WindowsGetStringRawBuffer(name, nullptr);
    if (!wcsncmp(text, content, ARRAYSIZE(content) - 1)) return nisse::IslandFactory(text + ARRAYSIZE(content) - 1, out);
    if (!wcsncmp(text, input, ARRAYSIZE(input) - 1)) return nisse::InputFactory(text + ARRAYSIZE(input) - 1, out);
    return REGDB_E_CLASSNOTREG;
}
extern "C" HRESULT WINAPI NisseGetActivationFactory(HSTRING name, REFIID iid, void **out)
{
    Microsoft::WRL::ComPtr<IActivationFactory> own; *out = nullptr; if (SUCCEEDED(NisseSeamFactory(name, &own))) return own->QueryInterface(iid, out); return RoGetActivationFactory(name, iid, out);
}
extern "C" BOOL WINAPI NisseSeesFirst(const MSG *message)
{
    if (!message || message->message < WM_KEYFIRST || message->message > WM_KEYLAST) return FALSE; nisse::Input *input = nisse::InputOfWindow(message->hwnd); return input && input->PreTranslate(message);
}
