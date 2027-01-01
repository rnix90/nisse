// SPDX-License-Identifier: MIT
// device.cpp: a compositor that answers as a device of DirectComposition too, out of public parts (N-927t); see nisse_compositor.h.
#include <nisse_compositor.h>
#include <windows.ui.composition.interop.h>
#include <windows.system.h>
#include <roapi.h>
#include <winstring.h>
#include <new>
#include <vector>
namespace wrl = Microsoft::WRL;
namespace pics = ABI::Windows::UI::Composition;
namespace nisse {
namespace {
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a40") INisseSurface : public IUnknown { virtual pics::ICompositionDrawingSurface *Shown() noexcept = 0; };
const IID surfaceId = {0x6a5d2f0e, 0x7f0c, 0x4a55, {0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x40}};

template <typename T> HRESULT Made(const wchar_t *name, T **out)
{
    HSTRING_HEADER room; HSTRING text = nullptr; wrl::ComPtr<IInspectable> one; *out = nullptr; HRESULT hr = WindowsCreateStringReference(name, static_cast<UINT32>(wcslen(name)), &room, &text);
    if (SUCCEEDED(hr)) hr = RoActivateInstance(text, &one); return SUCCEEDED(hr) ? one->QueryInterface(__uuidof(T), reinterpret_cast<void **>(out)) : hr;
}

// a surface to draw on; the virtual one is the same with two calls more
class Surface final : public IDCompositionVirtualSurface, public INisseSurface {
public:
    static HRESULT Make(pics::ICompositionDrawingSurface *shown, bool isVirtual, REFIID iid, void **out)
    {
        wrl::ComPtr<Surface> one; one.Attach(new (std::nothrow) Surface); if (!one) return E_OUTOFMEMORY;
        one->shown_ = shown; one->virtual_ = isVirtual; HRESULT hr = one->shown_.As(&one->draw_); return FAILED(hr) ? hr : one->QueryInterface(iid, out);
    }
    STDMETHOD(QueryInterface)(REFIID iid, void **out) override
    {
        if (!out) return E_POINTER; *out = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IDCompositionSurface) || (virtual_ && iid == __uuidof(IDCompositionVirtualSurface))) *out = static_cast<IDCompositionVirtualSurface *>(this);
        else if (iid == surfaceId) *out = static_cast<INisseSurface *>(this);
        else return E_NOINTERFACE;
        AddRef(); return S_OK;
    }
    STDMETHOD_(ULONG, AddRef)() override { return InterlockedIncrement(&count_); }
    STDMETHOD_(ULONG, Release)() override { ULONG left = InterlockedDecrement(&count_); if (!left) delete this; return left; }
    STDMETHOD(BeginDraw)(const RECT *part, REFIID iid, void **out, POINT *offset) override { return draw_->BeginDraw(part, iid, out, offset); }
    STDMETHOD(EndDraw)() override { return draw_->EndDraw(); }
    STDMETHOD(SuspendDraw)() override { return draw_->SuspendDraw(); }
    STDMETHOD(ResumeDraw)() override { return draw_->ResumeDraw(); }
    STDMETHOD(Scroll)(const RECT *part, const RECT *clip, int x, int y) override { return draw_->Scroll(part, clip, x, y); }
    STDMETHOD(Resize)(UINT width, UINT height) override { return draw_->Resize({static_cast<LONG>(width), static_cast<LONG>(height)}); }
    STDMETHOD(Trim)(const RECT *parts, UINT count) override
    {
        wrl::ComPtr<pics::ICompositionVirtualDrawingSurface> sized; HRESULT hr = shown_.As(&sized); if (FAILED(hr)) return hr;
        std::vector<ABI::Windows::Graphics::RectInt32> keep(count); for (UINT i = 0; i < count; i++) keep[i] = {parts[i].left, parts[i].top, parts[i].right - parts[i].left, parts[i].bottom - parts[i].top};
        return sized->Trim(count, keep.data());
    }
    pics::ICompositionDrawingSurface *Shown() noexcept override { return shown_.Get(); }
private:
    LONG count_ = 1; bool virtual_ = false; wrl::ComPtr<pics::ICompositionDrawingSurface> shown_; wrl::ComPtr<pics::ICompositionDrawingSurfaceInterop> draw_;
};

class Factory final : public IDCompositionSurfaceFactory {
public:
    static HRESULT Make(pics::ICompositor *by, IUnknown *rendering, IDCompositionSurfaceFactory **out)
    {
        *out = nullptr; if (!rendering) return E_INVALIDARG; wrl::ComPtr<pics::ICompositorInterop> inner; HRESULT hr = by->QueryInterface(__uuidof(pics::ICompositorInterop), reinterpret_cast<void **>(inner.GetAddressOf())); if (FAILED(hr)) return hr;
        wrl::ComPtr<Factory> one; one.Attach(new (std::nothrow) Factory); if (!one) return E_OUTOFMEMORY;
        hr = inner->CreateGraphicsDevice(rendering, &one->device_); if (FAILED(hr)) return hr; *out = one.Detach(); return S_OK;
    }
    STDMETHOD(QueryInterface)(REFIID iid, void **out) override { if (iid != __uuidof(IUnknown) && iid != __uuidof(IDCompositionSurfaceFactory)) { *out = nullptr; return E_NOINTERFACE; } AddRef(); *out = this; return S_OK; }
    STDMETHOD_(ULONG, AddRef)() override { return InterlockedIncrement(&count_); }
    STDMETHOD_(ULONG, Release)() override { ULONG left = InterlockedDecrement(&count_); if (!left) delete this; return left; }
    // the numbers of the formats and of the ways of transparency are the same in both worlds
    STDMETHOD(CreateSurface)(UINT width, UINT height, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha, IDCompositionSurface **out) override
    {
        *out = nullptr; wrl::ComPtr<pics::ICompositionDrawingSurface> made;
        HRESULT hr = device_->CreateDrawingSurface({static_cast<float>(width), static_cast<float>(height)}, static_cast<ABI::Windows::Graphics::DirectX::DirectXPixelFormat>(format), static_cast<ABI::Windows::Graphics::DirectX::DirectXAlphaMode>(alpha), &made);
        return FAILED(hr) ? hr : Surface::Make(made.Get(), false, __uuidof(IDCompositionSurface), reinterpret_cast<void **>(out));
    }
    STDMETHOD(CreateVirtualSurface)(UINT width, UINT height, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha, IDCompositionVirtualSurface **out) override
    {
        *out = nullptr; wrl::ComPtr<pics::ICompositionGraphicsDevice2> more; wrl::ComPtr<pics::ICompositionVirtualDrawingSurface> made; wrl::ComPtr<pics::ICompositionDrawingSurface> plain; HRESULT hr = device_.As(&more);
        if (SUCCEEDED(hr)) hr = more->CreateVirtualDrawingSurface({static_cast<INT32>(width), static_cast<INT32>(height)}, static_cast<ABI::Windows::Graphics::DirectX::DirectXPixelFormat>(format), static_cast<ABI::Windows::Graphics::DirectX::DirectXAlphaMode>(alpha), &made);
        if (SUCCEEDED(hr)) hr = made.As(&plain); return FAILED(hr) ? hr : Surface::Make(plain.Get(), true, __uuidof(IDCompositionVirtualSurface), reinterpret_cast<void **>(out));
    }
private:
    LONG count_ = 1; wrl::ComPtr<pics::ICompositionGraphicsDevice> device_;
};

// the toolkit keeps one thing and asks it for both sides; asked for anything of the compositor, this hands the compositor out
class Device final : public IDCompositionDevice2, public IDCompositionDevice {
public:
    HRESULT Start() noexcept
    {
        HRESULT hr = Made(L"Windows.UI.Composition.Compositor", compositor_.GetAddressOf()); if (hr != RPC_E_WRONG_THREAD && hr != E_ACCESSDENIED) return hr;
        // a compositor needs a queue on its thread, which a program may not have made
        struct Options { DWORD size; int thread, apartment; } options = {sizeof(Options), 2 /* this one */, 0}; HMODULE dll = LoadLibraryExW(L"coremessaging.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto make = dll ? reinterpret_cast<HRESULT(WINAPI *)(Options, IUnknown **)>(GetProcAddress(dll, "CreateDispatcherQueueController")) : nullptr; static thread_local IUnknown *queue;
        if (!make || queue || FAILED(make(options, &queue))) return hr; return Made(L"Windows.UI.Composition.Compositor", compositor_.GetAddressOf());
    }
    STDMETHOD(QueryInterface)(REFIID iid, void **out) override
    {
        if (!out) return E_POINTER; *out = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IDCompositionDevice2)) *out = static_cast<IDCompositionDevice2 *>(this);
        else if (iid == __uuidof(IDCompositionDevice)) *out = static_cast<IDCompositionDevice *>(this);
        else return compositor_.CopyTo(iid, out);
        AddRef(); return S_OK;
    }
    STDMETHOD_(ULONG, AddRef)() override { return InterlockedIncrement(&count_); }
    STDMETHOD_(ULONG, Release)() override { ULONG left = InterlockedDecrement(&count_); if (!left) delete this; return left; }
    STDMETHOD(Commit)() override { return S_OK; }    // the compositor commits whenever its thread has gone through what it had to do
    STDMETHOD(WaitForCommitCompletion)() override { return S_OK; }
    STDMETHOD(GetFrameStatistics)(DCOMPOSITION_FRAME_STATISTICS *out) override
    {
        if (!out) return E_POINTER; *out = {}; DEVMODEW mode = {}; mode.dmSize = sizeof(mode); DWORD rate = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1 ? mode.dmDisplayFrequency : 60;
        QueryPerformanceCounter(&out->currentTime); QueryPerformanceFrequency(&out->timeFrequency); out->currentCompositionRate = {rate, 1}; out->lastFrameTime = out->currentTime; out->nextEstimatedFrameTime.QuadPart = out->currentTime.QuadPart + out->timeFrequency.QuadPart / rate; return S_OK;
    }
    STDMETHOD(CreateSurfaceFactory)(IUnknown *rendering, IDCompositionSurfaceFactory **out) override { return Factory::Make(compositor_.Get(), rendering, out); }
    // nobody asks for the rest: what is shown is made by the compositor
#define NOT(name, ...) STDMETHOD(name)(__VA_ARGS__) override { return E_NOTIMPL; }
    NOT(CreateVisual, IDCompositionVisual2 **) NOT(CreateVisual, IDCompositionVisual **) NOT(CreateTargetForHwnd, HWND, BOOL, IDCompositionTarget **) NOT(CreateSurfaceFromHandle, HANDLE, IUnknown **) NOT(CreateSurfaceFromHwnd, HWND, IUnknown **) NOT(CheckDeviceState, BOOL *)
    NOT(CreateSurface, UINT, UINT, DXGI_FORMAT, DXGI_ALPHA_MODE, IDCompositionSurface **) NOT(CreateVirtualSurface, UINT, UINT, DXGI_FORMAT, DXGI_ALPHA_MODE, IDCompositionVirtualSurface **)
    NOT(CreateTranslateTransform, IDCompositionTranslateTransform **) NOT(CreateScaleTransform, IDCompositionScaleTransform **) NOT(CreateRotateTransform, IDCompositionRotateTransform **) NOT(CreateSkewTransform, IDCompositionSkewTransform **)
    NOT(CreateMatrixTransform, IDCompositionMatrixTransform **) NOT(CreateTransformGroup, IDCompositionTransform **, UINT, IDCompositionTransform **) NOT(CreateTranslateTransform3D, IDCompositionTranslateTransform3D **) NOT(CreateScaleTransform3D, IDCompositionScaleTransform3D **)
    NOT(CreateRotateTransform3D, IDCompositionRotateTransform3D **) NOT(CreateMatrixTransform3D, IDCompositionMatrixTransform3D **) NOT(CreateTransform3DGroup, IDCompositionTransform3D **, UINT, IDCompositionTransform3D **) NOT(CreateEffectGroup, IDCompositionEffectGroup **)
    NOT(CreateRectangleClip, IDCompositionRectangleClip **) NOT(CreateAnimation, IDCompositionAnimation **)
#undef NOT
private:
    LONG count_ = 1; wrl::ComPtr<pics::ICompositor> compositor_;
};

HRESULT CompositorOf(IUnknown *object, pics::ICompositor **by)
{
    *by = nullptr; wrl::ComPtr<pics::ICompositionObject> one; HRESULT hr = object->QueryInterface(__uuidof(pics::ICompositionObject), reinterpret_cast<void **>(one.GetAddressOf())); return FAILED(hr) ? hr : one->get_Compositor(by);
}
}

HRESULT MakeDevice(IDCompositionDevice2 **out) noexcept
{
    *out = nullptr; wrl::ComPtr<Device> one; one.Attach(new (std::nothrow) Device); if (!one) return E_OUTOFMEMORY; HRESULT hr = one->Start(); if (SUCCEEDED(hr)) *out = one.Detach(); return hr;
}
HRESULT WrapSurface(IDCompositionDevice2 *device, IDCompositionSurface *inner, pics::ICompositionSurface **surface) noexcept
{
    *surface = nullptr; if (inner) { wrl::ComPtr<INisseSurface> own; HRESULT hr = inner->QueryInterface(surfaceId, reinterpret_cast<void **>(own.GetAddressOf())); return FAILED(hr) ? hr : own->Shown()->QueryInterface(__uuidof(pics::ICompositionSurface), reinterpret_cast<void **>(surface)); }
    wrl::ComPtr<pics::ICompositorWithVisualSurface> by; wrl::ComPtr<pics::ICompositionVisualSurface> later; HRESULT hr = device->QueryInterface(__uuidof(pics::ICompositorWithVisualSurface), reinterpret_cast<void **>(by.GetAddressOf()));
    if (SUCCEEDED(hr)) hr = by->CreateVisualSurface(&later); return FAILED(hr) ? hr : later.CopyTo(__uuidof(pics::ICompositionSurface), reinterpret_cast<void **>(surface));
}
// the later picture is the picture of a rectangle that is painted with it
HRESULT SetWrappedSurface(pics::ICompositionSurface *surface, IDCompositionSurface *inner) noexcept
{
    wrl::ComPtr<pics::ICompositionVisualSurface> later; HRESULT hr = surface->QueryInterface(__uuidof(pics::ICompositionVisualSurface), reinterpret_cast<void **>(later.GetAddressOf())); if (FAILED(hr)) return hr;
    if (!inner) return later->put_SourceVisual(nullptr);
    wrl::ComPtr<pics::ICompositor> by; wrl::ComPtr<INisseSurface> own; ABI::Windows::Foundation::Size size = {}; wrl::ComPtr<pics::ICompositionSurface> picture; wrl::ComPtr<pics::ICompositionSurfaceBrush> brush; wrl::ComPtr<pics::ICompositionBrush> paint; wrl::ComPtr<pics::ISpriteVisual> sprite; wrl::ComPtr<pics::IVisual> visual;
    hr = CompositorOf(surface, &by); if (SUCCEEDED(hr)) hr = inner->QueryInterface(surfaceId, reinterpret_cast<void **>(own.GetAddressOf())); if (SUCCEEDED(hr)) hr = own->Shown()->get_Size(&size);
    if (SUCCEEDED(hr)) hr = own->Shown()->QueryInterface(__uuidof(pics::ICompositionSurface), reinterpret_cast<void **>(picture.GetAddressOf())); if (SUCCEEDED(hr)) hr = by->CreateSurfaceBrushWithSurface(picture.Get(), &brush);
    if (SUCCEEDED(hr)) hr = brush.As(&paint); if (SUCCEEDED(hr)) hr = by->CreateSpriteVisual(&sprite); if (SUCCEEDED(hr)) hr = sprite->put_Brush(paint.Get()); if (SUCCEEDED(hr)) hr = sprite.As(&visual);
    if (SUCCEEDED(hr)) hr = visual->put_Size({size.Width, size.Height}); if (SUCCEEDED(hr)) hr = later->put_SourceSize({size.Width, size.Height}); return FAILED(hr) ? hr : later->put_SourceVisual(visual.Get());
}
HRESULT ResizeSurface(IDCompositionSurface *surface, UINT width, UINT height) noexcept
{
    wrl::ComPtr<INisseSurface> own; wrl::ComPtr<pics::ICompositionDrawingSurfaceInterop> draw; HRESULT hr = surface->QueryInterface(surfaceId, reinterpret_cast<void **>(own.GetAddressOf()));
    if (SUCCEEDED(hr)) hr = own->Shown()->QueryInterface(__uuidof(pics::ICompositionDrawingSurfaceInterop), reinterpret_cast<void **>(draw.GetAddressOf())); return FAILED(hr) ? hr : draw->Resize({static_cast<LONG>(width), static_cast<LONG>(height)});
}
HRESULT EnableImplicitAnimations(pics::ICompositionObject *object, bool on) noexcept
{
    struct Held { wrl::ComPtr<pics::ICompositionObject2> object; wrl::ComPtr<pics::IImplicitAnimationCollection> animations; }; static thread_local std::vector<Held> held;
    wrl::ComPtr<pics::ICompositionObject2> one; HRESULT hr = object->QueryInterface(__uuidof(pics::ICompositionObject2), reinterpret_cast<void **>(one.GetAddressOf())); if (FAILED(hr)) return hr;
    for (auto it = held.begin(); it != held.end(); ++it) if (it->object.Get() == one.Get()) { if (!on) return S_OK; hr = one->put_ImplicitAnimations(it->animations.Get()); held.erase(it); return hr; }
    wrl::ComPtr<pics::IImplicitAnimationCollection> has; if (on || FAILED(hr = one->get_ImplicitAnimations(&has)) || !has) return hr;
    hr = one->put_ImplicitAnimations(nullptr); if (SUCCEEDED(hr)) held.push_back({one, has}); return hr;
}
}
