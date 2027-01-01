// SPDX-License-Identifier: MIT
// gestures.cpp: Windows.UI.Input.GestureRecognizer (N-927t step 4): taps, holding, dragging and moving out of pointer points. What they are is decided by the interaction context of ninput.dll;
// this only turns points into its packets and its answers into events. Lengths go in as if a pixel were 1/96 inch, so what comes out is in the units of the points.
#include "parts.h"
#include <interactioncontext.h>
#include <algorithm>

namespace nisse {
namespace dev = ABI::Windows::Devices::Input;
namespace {
constexpr float perUnit = 2540.0f / 96.0f;
keys::ManipulationDelta DeltaOf(const MANIPULATION_TRANSFORM &m) noexcept { keys::ManipulationDelta d = {}; d.Translation = { m.translationX / perUnit, m.translationY / perUnit }; d.Scale = m.scale; d.Rotation = m.rotation * 57.29578f; d.Expansion = m.expansion / perUnit; return d; }
keys::ManipulationVelocities SpeedOf(const INTERACTION_ARGUMENTS_MANIPULATION &a) noexcept { const auto &m = *reinterpret_cast<const MANIPULATION_VELOCITY *>(&a.cumulative + 1); keys::ManipulationVelocities v = {}; v.Linear = { m.velocityX / perUnit, m.velocityY / perUnit }; v.Angular = m.velocityAngular * 57.29578f; v.Expansion = m.velocityExpansion / perUnit; return v; }

struct Told { dev::PointerDeviceType kind; found::Point at; UINT32 taps; keys::HoldingState hold; keys::ManipulationDelta delta, sum; keys::ManipulationVelocities speed; UINT32 contacts, now; };
#define ONE(Name, Type, what) IFACEMETHODIMP get_##Name(Type *value) override { *value = what; return S_OK; }
#define ARGS(Name, ...) class Name##Args : public wrl::RuntimeClass<keys::I##Name##EventArgs, keys::I##Name##EventArgs2> { \
    InspectableClass(L"Windows.UI.Input." L## #Name L"EventArgs", BaseTrust); public: explicit Name##Args(const Told &t) : t_(t) {} \
    ONE(PointerDeviceType, dev::PointerDeviceType, t_.kind) ONE(Position, found::Point, t_.at) ONE(ContactCount, UINT32, t_.contacts) __VA_ARGS__ private: Told t_; };
ARGS(Tapped, ONE(TapCount, UINT32, t_.taps))
ARGS(RightTapped)
ARGS(Holding, ONE(HoldingState, keys::HoldingState, t_.hold) ONE(CurrentContactCount, UINT32, t_.now))
ARGS(ManipulationStarted, ONE(Cumulative, keys::ManipulationDelta, t_.sum))
ARGS(ManipulationUpdated, ONE(Delta, keys::ManipulationDelta, t_.delta) ONE(Cumulative, keys::ManipulationDelta, t_.sum) ONE(Velocities, keys::ManipulationVelocities, t_.speed) ONE(CurrentContactCount, UINT32, t_.now))
ARGS(ManipulationInertiaStarting, ONE(Delta, keys::ManipulationDelta, t_.delta) ONE(Cumulative, keys::ManipulationDelta, t_.sum) ONE(Velocities, keys::ManipulationVelocities, t_.speed))
ARGS(ManipulationCompleted, ONE(Cumulative, keys::ManipulationDelta, t_.sum) ONE(Velocities, keys::ManipulationVelocities, t_.speed) ONE(CurrentContactCount, UINT32, t_.now))

class Recognizer : public wrl::RuntimeClass<keys::IGestureRecognizer, keys::IGestureRecognizer2> {
    InspectableClass(L"Windows.UI.Input.GestureRecognizer", BaseTrust);
public:
    HRESULT RuntimeClassInitialize()
    {
        HRESULT hr = CreateInteractionContext(&context_); if (FAILED(hr)) return hr;
        SetPropertyInteractionContext(context_, INTERACTION_CONTEXT_PROPERTY_MEASUREMENT_UNITS, 0); SetPropertyInteractionContext(context_, INTERACTION_CONTEXT_PROPERTY_FILTER_POINTERS, FALSE);
        return RegisterOutputCallbackInteractionContext(context_, Hear, this);
    }
    ~Recognizer() { StopTimer(); if (context_) { RegisterOutputCallbackInteractionContext(context_, nullptr, nullptr); DestroyInteractionContext(context_); } }
#define BOTH(Name, Type, place) IFACEMETHODIMP get_##Name(Type *value) override { *value = place; return S_OK; } IFACEMETHODIMP put_##Name(Type value) override { place = value; return S_OK; }
    IFACEMETHODIMP get_GestureSettings(keys::GestureSettings *value) override { *value = settings_; return S_OK; }
    IFACEMETHODIMP put_GestureSettings(keys::GestureSettings value) override
    {
        const UINT32 s = value; UINT32 m = 0; static const struct { UINT32 from, to; } pairs[] = { { 0x40, 0x2 }, { 0x80, 0x4 }, { 0x100, 0x100 }, { 0x200, 0x200 }, { 0x400, 0x8 }, { 0x800, 0x10 }, { 0x1000, 0x20 }, { 0x2000, 0x40 }, { 0x4000, 0x80 } };
        for (const auto &p : pairs) if (s & p.from) m |= p.to; if (m) { m |= 1; if (exact_) m |= 0x400; }
        const UINT32 with[] = { m, (s & 1 ? 1u : 0u) | (s & 2 ? 3u : 0u), s & 0x10 ? 1u : 0u, (s & 4 ? 1u : 0u) | (s & 8 ? 3u : 0u), s & 0x20 ? 1u : 0u }; static const INTERACTION_ID ids[] = { INTERACTION_ID_MANIPULATION, INTERACTION_ID_TAP, INTERACTION_ID_SECONDARY_TAP, INTERACTION_ID_HOLD, INTERACTION_ID_DRAG };
        INTERACTION_CONTEXT_CONFIGURATION c[5]; for (int i = 0; i < 5; ++i) c[i] = { ids[i], static_cast<INTERACTION_CONFIGURATION_FLAGS>(with[i]) };
        HRESULT hr = SetInteractionConfigurationInteractionContext(context_, 5, c); if (SUCCEEDED(hr)) settings_ = value; return hr;
    }
    IFACEMETHODIMP get_IsInertial(boolean *value) override { *value = inertial_; return S_OK; }
    IFACEMETHODIMP get_IsActive(boolean *value) override { INTERACTION_STATE state = INTERACTION_STATE_IDLE; HRESULT hr = GetStateInteractionContext(context_, nullptr, &state); *value = state == INTERACTION_STATE_IN_INTERACTION; return hr; }
    BOTH(ShowGestureFeedback, boolean, feedback_)
    IFACEMETHODIMP get_PivotCenter(found::Point *value) override { *value = pivot_; return S_OK; }
    IFACEMETHODIMP put_PivotCenter(found::Point value) override { pivot_ = value; return SetPivot(); }
    IFACEMETHODIMP get_PivotRadius(FLOAT *value) override { *value = radius_; return S_OK; }
    IFACEMETHODIMP put_PivotRadius(FLOAT value) override { radius_ = value; return SetPivot(); }
#define RUNS(Name, number, unit) IFACEMETHODIMP get_##Name(FLOAT *value) override { *value = runs_[number - 1]; return S_OK; } \
    IFACEMETHODIMP put_##Name(FLOAT value) override { HRESULT hr = SetInertiaParameterInteractionContext(context_, static_cast<INERTIA_PARAMETER>(number), value * (unit)); if (SUCCEEDED(hr)) runs_[number - 1] = value; return hr; }
    RUNS(InertiaTranslationDeceleration, 1, perUnit) RUNS(InertiaRotationDeceleration, 3, 0.01745329f) RUNS(InertiaExpansionDeceleration, 5, perUnit) RUNS(InertiaTranslationDisplacement, 2, perUnit) RUNS(InertiaRotationAngle, 4, 0.01745329f) RUNS(InertiaExpansion, 6, perUnit)
    IFACEMETHODIMP get_ManipulationExact(boolean *value) override { *value = exact_; return S_OK; }
    IFACEMETHODIMP put_ManipulationExact(boolean value) override { const boolean was = exact_; exact_ = value; HRESULT hr = put_GestureSettings(settings_); if (FAILED(hr)) exact_ = was; return hr; }
    BOTH(CrossSlideThresholds, keys::CrossSlideThresholds, thresholds_) BOTH(CrossSlideHorizontally, boolean, across_) BOTH(CrossSlideExact, boolean, slideExact_) BOTH(AutoProcessInertia, boolean, byItself_)
    IFACEMETHODIMP get_MouseWheelParameters(IInspectable **value) override { *value = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP CanBeDoubleTap(keys::IPointerPoint *point, boolean *result) override
    {
        *result = FALSE; if (!point) return E_INVALIDARG; INTERACTION_STATE state = INTERACTION_STATE_IDLE; HRESULT hr = GetStateInteractionContext(context_, nullptr, &state); *result = state == INTERACTION_STATE_POSSIBLE_DOUBLE_TAP; return hr;
    }
    IFACEMETHODIMP ProcessDownEvent(keys::IPointerPoint *point) override { return Process(point, POINTER_FLAG_DOWN | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT); }
    IFACEMETHODIMP ProcessUpEvent(keys::IPointerPoint *point) override { return Process(point, POINTER_FLAG_UP); }
    IFACEMETHODIMP ProcessMoveEvents(found::Collections::IVector<keys::PointerPoint *> *points) override
    {
        // the newest is the first; those of one frame belong together
        if (!points) return E_INVALIDARG; unsigned count = 0; HRESULT hr = points->get_Size(&count); wrl::ComPtr<Recognizer> keep(this); std::vector<POINTER_INFO> all;
        for (unsigned i = count; SUCCEEDED(hr) && i--;)
        {
            wrl::ComPtr<keys::IPointerPoint> point; POINTER_INFO p; boolean touches = FALSE; hr = points->GetAt(i, &point); if (FAILED(hr)) break; point->get_IsInContact(&touches); hr = Packet(point.Get(), POINTER_FLAG_UPDATE | POINTER_FLAG_INRANGE | (touches ? POINTER_FLAG_INCONTACT : 0), &p); if (FAILED(hr)) break;
            if (!touches) continue; // only there
            if (!all.empty() && all[0].frameId != p.frameId) { hr = Frame(all); all.clear(); } all.push_back(p);
        }
        return SUCCEEDED(hr) && !all.empty() ? Frame(all) : hr;
    }
    IFACEMETHODIMP ProcessMouseWheelEvent(keys::IPointerPoint *point, boolean shift, boolean control) override
    {
        if (!point) return E_INVALIDARG; POINTER_INFO p; wrl::ComPtr<keys::IPointerPointProperties> facts; HRESULT hr = point->get_Properties(&facts); if (FAILED(hr)) return hr; boolean sideways = FALSE; INT32 wheel = 0; facts->get_IsHorizontalMouseWheel(&sideways); facts->get_MouseWheelDelta(&wheel);
        hr = Packet(point, POINTER_FLAG_INRANGE | (sideways ? POINTER_FLAG_HWHEEL : POINTER_FLAG_WHEEL), &p); if (FAILED(hr)) return hr; p.InputData = wheel; p.dwKeyStates = (shift ? MK_SHIFT : 0) | (control ? MK_CONTROL : 0); std::vector<POINTER_INFO> one(1, p); wrl::ComPtr<Recognizer> keep(this); return Frame(one);
    }
    IFACEMETHODIMP ProcessInertia() override { wrl::ComPtr<Recognizer> keep(this); return ProcessInertiaInteractionContext(context_); }
    IFACEMETHODIMP CompleteGesture() override { wrl::ComPtr<Recognizer> keep(this); StopTimer(); HRESULT hr = StopInteractionContext(context_); inertial_ = FALSE; contacts_ = 0; held_.clear(); return hr; }
    NISSE_EVENT(Tapped, keys::GestureRecognizer, keys::TappedEventArgs) NISSE_EVENT(RightTapped, keys::GestureRecognizer, keys::RightTappedEventArgs) NISSE_EVENT(Holding, keys::GestureRecognizer, keys::HoldingEventArgs)
    NISSE_EVENT(ManipulationStarted, keys::GestureRecognizer, keys::ManipulationStartedEventArgs) NISSE_EVENT(ManipulationUpdated, keys::GestureRecognizer, keys::ManipulationUpdatedEventArgs)
    NISSE_EVENT(ManipulationInertiaStarting, keys::GestureRecognizer, keys::ManipulationInertiaStartingEventArgs) NISSE_EVENT(ManipulationCompleted, keys::GestureRecognizer, keys::ManipulationCompletedEventArgs)
    // drags and cross slides are never reported by this one: WinUI has its own, and does not ask for them
    IFACEMETHODIMP add_Dragging(found::ITypedEventHandler<keys::GestureRecognizer *, IInspectable *> *, EventRegistrationToken *token) override { token->value = 1; return S_OK; }
    IFACEMETHODIMP remove_Dragging(EventRegistrationToken) override { return S_OK; }
    IFACEMETHODIMP add_CrossSliding(found::ITypedEventHandler<keys::GestureRecognizer *, IInspectable *> *, EventRegistrationToken *token) override { token->value = 1; return S_OK; }
    IFACEMETHODIMP remove_CrossSliding(EventRegistrationToken) override { return S_OK; }
    BOTH(TapMinContactCount, UINT32, limits_[0]) BOTH(TapMaxContactCount, UINT32, limits_[1]) BOTH(HoldMinContactCount, UINT32, limits_[2]) BOTH(HoldMaxContactCount, UINT32, limits_[3]) BOTH(TranslationMinContactCount, UINT32, limits_[4]) BOTH(TranslationMaxContactCount, UINT32, limits_[5])
    BOTH(HoldRadius, FLOAT, holdRadius_) BOTH(HoldStartDelay, found::TimeSpan, holdDelay_)
private:
    HRESULT SetPivot() { return SetPivotInteractionContext(context_, pivot_.X * perUnit, pivot_.Y * perUnit, radius_ * perUnit); }
    HRESULT Packet(keys::IPointerPoint *point, UINT32 flags, POINTER_INFO *p)
    {
        *p = {}; found::Point at = {}; UINT64 time = 0; wrl::ComPtr<dev::IPointerDevice> device; wrl::ComPtr<keys::IPointerPointProperties> facts; dev::PointerDeviceType kind = dev::PointerDeviceType_Mouse; boolean second = FALSE, canceled = FALSE;
        HRESULT hr = point->get_Position(&at); if (FAILED(hr)) return hr; point->get_PointerDevice(&device); if (device) device->get_PointerDeviceType(&kind); point->get_Properties(&facts); if (facts) { facts->get_IsRightButtonPressed(&second); facts->get_IsCanceled(&canceled); }
        point->get_PointerId(&p->pointerId); point->get_FrameId(&p->frameId); point->get_Timestamp(&time); p->pointerType = kind == dev::PointerDeviceType_Touch ? PT_TOUCH : kind == dev::PointerDeviceType_Pen ? PT_PEN : PT_MOUSE;
        p->pointerFlags = flags | (canceled ? POINTER_FLAG_CANCELED : 0) | (second ? POINTER_FLAG_SECONDBUTTON : POINTER_FLAG_FIRSTBUTTON); p->ptHimetricLocation = p->ptHimetricLocationRaw = { lroundf(at.X * perUnit), lroundf(at.Y * perUnit) }; if (!p->ptHimetricLocation.x && !p->ptHimetricLocation.y) p->ptHimetricLocation.x = 1;
        LARGE_INTEGER second_; QueryPerformanceFrequency(&second_); p->PerformanceCount = static_cast<UINT64>(time / 1000000.0 * second_.QuadPart); p->dwTime = static_cast<DWORD>(time / 1000); p->historyCount = 1; return S_OK;
    }
    HRESULT Process(keys::IPointerPoint *point, UINT32 flags)
    {
        if (!point) return E_INVALIDARG; std::vector<POINTER_INFO> one(1); HRESULT hr = Packet(point, flags, &one[0]); if (FAILED(hr)) return hr; wrl::ComPtr<Recognizer> keep(this);
        if (flags & POINTER_FLAG_DOWN) { if (held_.empty()) contacts_ = 0; held_.push_back(one[0]); contacts_ = (std::max)(contacts_, static_cast<UINT32>(held_.size())); }
        hr = Frame(one);
        if (flags & POINTER_FLAG_UP) { for (size_t i = 0; i < held_.size(); ++i) if (held_[i].pointerId == one[0].pointerId) { held_.erase(held_.begin() + i); break; } if (held_.empty() && !inertial_) StopTimer(); }
        else if (settings_ & (keys::GestureSettings_Hold | keys::GestureSettings_HoldWithMouse)) StartTimer(50);
        return hr;
    }
    HRESULT Frame(std::vector<POINTER_INFO> &frame)
    {
        for (const auto &p : frame) for (auto &h : held_) if (h.pointerId == p.pointerId) { h.ptHimetricLocation = h.ptHimetricLocationRaw = p.ptHimetricLocation; h.frameId = p.frameId; }
        return ProcessPointerFramesInteractionContext(context_, 1, static_cast<UINT32>(frame.size()), frame.data());
    }
    // a finger that rests sends nothing where nisse gets its input, so its being there is told again; and what runs on is moved on here if the program wants that
    void StartTimer(UINT every) { if (!timer_) { timer_ = SetTimer(nullptr, 0, every, Tick); if (timer_) Timers().push_back(this); } }
    void StopTimer() { if (!timer_) return; KillTimer(nullptr, timer_); timer_ = 0; auto &all = Timers(); for (size_t i = 0; i < all.size(); ++i) if (all[i] == this) { all.erase(all.begin() + i); break; } }
    static std::vector<Recognizer *> &Timers() { static thread_local std::vector<Recognizer *> all; return all; }
    static void CALLBACK Tick(HWND, UINT, UINT_PTR id, DWORD)
    {
        for (Recognizer *one : Timers()) if (one->timer_ == id)
        {
            wrl::ComPtr<Recognizer> keep(one); if (one->inertial_) { if (one->byItself_) one->ProcessInertia(); return; } if (one->held_.empty()) { one->StopTimer(); return; }
            LARGE_INTEGER now; QueryPerformanceCounter(&now); std::vector<POINTER_INFO> frame = one->held_; for (auto &p : frame) { p.pointerFlags = (p.pointerFlags & ~POINTER_FLAG_DOWN) | POINTER_FLAG_UPDATE; p.PerformanceCount = now.QuadPart; } ProcessPointerFramesInteractionContext(one->context_, 1, static_cast<UINT32>(frame.size()), frame.data()); return;
        }
    }
    template <typename A, typename S> void Tell(S &source, const Told &told) { auto args = wrl::Make<A>(told); if (args) source.InvokeAll(static_cast<keys::IGestureRecognizer *>(this), args.Get()); }
    static void CALLBACK Hear(void *self, const INTERACTION_CONTEXT_OUTPUT *o) { static_cast<Recognizer *>(self)->Heard(*o); }
    void Heard(const INTERACTION_CONTEXT_OUTPUT &o)
    {
        Told t = {}; t.kind = o.inputType == PT_TOUCH ? dev::PointerDeviceType_Touch : o.inputType == PT_PEN ? dev::PointerDeviceType_Pen : dev::PointerDeviceType_Mouse; t.at = { o.x / perUnit, o.y / perUnit }; t.contacts = contacts_ ? contacts_ : 1; t.now = static_cast<UINT32>(held_.size());
        switch (o.interactionId)
        {
        case INTERACTION_ID_TAP: t.taps = o.arguments.tap.count; Tell<TappedArgs>(Tapped_, t); break;
        case INTERACTION_ID_SECONDARY_TAP: Tell<RightTappedArgs>(RightTapped_, t); break;
        case INTERACTION_ID_HOLD: t.hold = o.interactionFlags & INTERACTION_FLAG_CANCEL ? keys::HoldingState_Canceled : o.interactionFlags & INTERACTION_FLAG_END ? keys::HoldingState_Completed : keys::HoldingState_Started; Tell<HoldingArgs>(Holding_, t); break;
        case INTERACTION_ID_MANIPULATION:
        {
            const auto &m = o.arguments.manipulation; t.delta = DeltaOf(m.delta); t.sum = DeltaOf(m.cumulative); t.speed = SpeedOf(m);
            if (o.interactionFlags & INTERACTION_FLAG_END) { const bool ran = inertial_ != FALSE; inertial_ = FALSE; if (ran) StopTimer(); Tell<ManipulationCompletedArgs>(ManipulationCompleted_, t); }
            else if (o.interactionFlags & INTERACTION_FLAG_BEGIN) Tell<ManipulationStartedArgs>(ManipulationStarted_, t);
            else if ((o.interactionFlags & INTERACTION_FLAG_INERTIA) && !inertial_) { inertial_ = TRUE; if (byItself_) { StopTimer(); StartTimer(15); } Tell<ManipulationInertiaStartingArgs>(ManipulationInertiaStarting_, t); }
            else Tell<ManipulationUpdatedArgs>(ManipulationUpdated_, t);
            break;
        }
        default: break;
        }
    }
    HINTERACTIONCONTEXT context_ = nullptr; keys::GestureSettings settings_ = keys::GestureSettings_None; boolean feedback_ = TRUE, exact_ = FALSE, across_ = FALSE, slideExact_ = FALSE, byItself_ = TRUE, inertial_ = FALSE; found::Point pivot_ = {}; float radius_ = 0, runs_[6] = {}, holdRadius_ = 0; found::TimeSpan holdDelay_ = {};
    UINT32 limits_[6] = { 1, 1, 1, 1, 1, 1 }, contacts_ = 0; keys::CrossSlideThresholds thresholds_ = {}; std::vector<POINTER_INFO> held_; UINT_PTR timer_ = 0;
};
class RecognizerFactory : public wrl::ActivationFactory<> {
    InspectableClassStatic(L"Windows.UI.Input.GestureRecognizer", BaseTrust);
public:
    IFACEMETHODIMP ActivateInstance(IInspectable **out) override { return wrl::MakeAndInitialize<Recognizer, IInspectable>(out); }
};
}
HRESULT GestureFactory(const wchar_t *name, IActivationFactory **out) noexcept { return wcscmp(name, L"GestureRecognizer") ? REGDB_E_CLASSNOTREG : Give<RecognizerFactory>(out); }
}
