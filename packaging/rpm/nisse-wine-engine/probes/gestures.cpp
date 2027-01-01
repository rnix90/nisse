// SPDX-License-Identifier: LGPL-2.1-or-later
// gestures.exe: what the interaction context of ninput.dll makes of pointers: taps, holding, dragging, moving, turning, growing, and how things run on when let go (patch 0078).
// The pointers are made up here, so no mouse is moved. gestures.windows is what Windows answers. Build: g++ -static gestures.cpp
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <interactioncontext.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
typedef HINTERACTIONCONTEXT Context;
struct Library {
    HMODULE dll = LoadLibraryW(L"ninput.dll");
    template <typename F> F *get(const char *name) { return reinterpret_cast<F *>(GetProcAddress(dll, name)); }
} library;
#define TAKE(name, ...) static auto *name = library.get<HRESULT WINAPI(__VA_ARGS__)>(#name "InteractionContext")
TAKE(Create, Context *); TAKE(Destroy, Context); TAKE(RegisterOutputCallback, Context, INTERACTION_CONTEXT_OUTPUT_CALLBACK, void *); TAKE(SetInteractionConfiguration, Context, UINT32, const INTERACTION_CONTEXT_CONFIGURATION *);
TAKE(GetProperty, Context, int, UINT32 *); TAKE(SetProperty, Context, int, UINT32); TAKE(SetInertiaParameter, Context, int, float); TAKE(GetInertiaParameter, Context, int, float *); TAKE(SetPivot, Context, float, float, float);
TAKE(SetMouseWheelParameter, Context, int, float); TAKE(GetMouseWheelParameter, Context, int, float *); TAKE(AddPointer, Context, UINT32); TAKE(RemovePointer, Context, UINT32);
TAKE(ProcessPointerFrames, Context, UINT32, UINT32, const POINTER_INFO *); TAKE(BufferPointerPackets, Context, UINT32, const POINTER_INFO *); TAKE(ProcessBufferedPackets, Context); TAKE(ProcessInertia, Context); TAKE(Stop, Context); TAKE(Reset, Context); TAKE(GetState, Context, const POINTER_INFO *, INTERACTION_STATE *);

static HANDLE device; // Windows wants one that is there; which one it is does not matter
static Context made; static bool quiet; static UINT32 frame = 100; static LARGE_INTEGER per, now; static DWORD ticks; static int heard; static INTERACTION_CONTEXT_OUTPUT last;
static double f = 1; // how many of its pixels are one of ours: millimeters go in, and the screen here may have smaller ones
static double rough; // not 0: fingers that go slowly are smoothed and led by Windows, so only about where they are is compared
static double whole(double v, double to = 100) { if (rough && to < 100) to = rough; v = floor(v * to + 0.52) / to; return v == 0 ? 0 : v; }
static void say(const MANIPULATION_TRANSFORM &m) { printf(" (%g %g x%g grow %g turn %g)", whole(m.translationX / f, 1), whole(m.translationY / f, 1), whole(m.scale), whole(m.expansion / f, 1), whole(m.rotation)); }
static void CALLBACK ear(void *, const INTERACTION_CONTEXT_OUTPUT *o)
{
    static const char *names[] = { "none", "manipulation", "tap", "second tap", "hold", "drag", "cross slide" }, *kinds[] = { "", "pointer", "touch", "pen", "mouse", "touchpad" };
    ++heard; last = *o; if (quiet) return;
    printf("   %s by %s at %g %g%s%s%s%s", names[o->interactionId], kinds[o->inputType], whole(o->x / f, 2), whole(o->y / f, 2), o->interactionFlags & 1 ? " begin" : "", o->interactionFlags & 2 ? " end" : "", o->interactionFlags & 4 ? " cancel" : "", o->interactionFlags & 8 ? " inertia" : "");
    if (o->interactionId == INTERACTION_ID_TAP) printf(" %u", o->arguments.tap.count);
    if (o->interactionId == INTERACTION_ID_MANIPULATION) { const auto &m = o->arguments.manipulation; say(m.delta); printf(" of"); say(m.cumulative); printf(" rails %d", m.railsState); }
    printf("\n");
}
static const char *what(HRESULT hr) { static char text[20]; if (hr == S_OK) return ""; sprintf(text, " %08lx", hr); return text; }
enum { Tap = 1, Double = 2, Hold = 4, HoldMouse = 8, Right = 16, Drag = 32, MoveX = 64, MoveY = 128, RailsX = 256, RailsY = 512, Turn = 1024, Scale = 2048, MoveInertia = 4096, TurnInertia = 8192, ScaleInertia = 16384, Exact = 32768, Move = MoveX | MoveY };
static HRESULT configure(UINT32 s)
{
    UINT32 m = 0; if (s & MoveX) m |= 2; if (s & MoveY) m |= 4; if (s & Turn) m |= 8; if (s & Scale) m |= 16; if (s & MoveInertia) m |= 32; if (s & TurnInertia) m |= 64; if (s & ScaleInertia) m |= 128; if (s & RailsX) m |= 256; if (s & RailsY) m |= 512; if (s & Exact) m |= 1024; if (m) m |= 1;
    INTERACTION_CONTEXT_CONFIGURATION c[5] = { { INTERACTION_ID_MANIPULATION }, { INTERACTION_ID_TAP }, { INTERACTION_ID_SECONDARY_TAP }, { INTERACTION_ID_HOLD }, { INTERACTION_ID_DRAG } };
    UINT32 with[5] = { m, (s & Tap ? 1u : 0) | (s & Double ? 3u : 0), s & Right ? 1u : 0, (s & Hold ? 1u : 0) | (s & HoldMouse ? 3u : 0), s & Drag ? 1u : 0 }; for (int i = 0; i < 5; i++) c[i].enable = static_cast<INTERACTION_CONFIGURATION_FLAGS>(with[i]); return SetInteractionConfiguration(made, 5, c);
}
static void fresh(const std::string &title, UINT32 settings)
{
    quiet = true; if (made) { Stop(made); Destroy(made); } quiet = false; printf("%s\n", title.c_str());
    Create(&made); SetProperty(made, 1, 1); SetProperty(made, 3, FALSE); HRESULT hr = configure(settings); if (FAILED(hr)) printf("  settings%s\n", what(hr)); RegisterOutputCallback(made, ear, nullptr); QueryPerformanceCounter(&now); ticks = GetTickCount();
}
enum Kind { Touch = PT_TOUCH, Pen = PT_PEN, Mouse = PT_MOUSE };
static const char *kind_names[] = { "", "", "touch", "pen", "mouse" };
struct Spot { Kind kind; double ms; float x, y; UINT32 id = 1; bool right = false; };
static int wheel; static DWORD keys;
static POINTER_INFO pointer(const Spot &s, int stage) // 0 down, 1 on, 2 up, 3 only there, 4 wheel
{
    POINTER_INFO p = {}; p.pointerType = s.kind; p.pointerId = s.id; p.frameId = frame; UINT32 button = s.right ? POINTER_FLAG_SECONDBUTTON : POINTER_FLAG_FIRSTBUTTON;
    p.pointerFlags = POINTER_FLAG_PRIMARY | POINTER_FLAG_CONFIDENCE | (stage == 0 ? POINTER_FLAG_DOWN | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT | button : stage == 1 ? POINTER_FLAG_UPDATE | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT | button : stage == 2 ? POINTER_FLAG_UP | (s.kind == Mouse ? POINTER_FLAG_INRANGE : 0) : POINTER_FLAG_UPDATE | POINTER_FLAG_INRANGE);
    if (s.id != 1) p.pointerFlags &= ~POINTER_FLAG_PRIMARY;
    p.ButtonChangeType = stage == 0 ? s.right ? POINTER_CHANGE_SECONDBUTTON_DOWN : POINTER_CHANGE_FIRSTBUTTON_DOWN : stage == 2 ? s.right ? POINTER_CHANGE_SECONDBUTTON_UP : POINTER_CHANGE_FIRSTBUTTON_UP : POINTER_CHANGE_NONE;
    p.ptPixelLocation = p.ptPixelLocationRaw = { lround(s.x), lround(s.y) }; p.ptHimetricLocation = p.ptHimetricLocationRaw = { lround(s.x * 2540 / 96), lround(s.y * 2540 / 96) };
    if (stage == 4) { p.pointerFlags |= POINTER_FLAG_WHEEL; p.InputData = wheel; p.dwKeyStates = keys; }
    p.dwTime = ticks + static_cast<DWORD>(s.ms); p.historyCount = 1; p.sourceDevice = device; p.PerformanceCount = now.QuadPart + static_cast<LONGLONG>(s.ms * per.QuadPart / 1000); return p;
}
static void state(HRESULT hr) { INTERACTION_STATE s = INTERACTION_STATE_IDLE; GetState(made, nullptr, &s); printf("%s%s\n", what(hr), s == INTERACTION_STATE_IN_INTERACTION ? " busy" : s == INTERACTION_STATE_POSSIBLE_DOUBLE_TAP ? " maybe twice" : ""); }
static void send(const char *word, const Spot &s, int stage) { ++frame; POINTER_INFO p = pointer(s, stage); HRESULT hr = ProcessPointerFrames(made, 1, 1, &p); if (quiet) return; printf("  %s", word); state(hr); }
static void down(const Spot &s) { send("down", s, 0); }
static void up(const Spot &s) { send("up", s, 2); }
static void move(const Spot &s) { send("move", s, 1); }
static void both(const Spot &a, const Spot &b, int as = 1, int bs = 1) { ++frame; POINTER_INFO p[2] = { pointer(a, as), pointer(b, bs) }; HRESULT hr = ProcessPointerFrames(made, 1, 2, p); if (quiet) return; printf("  both"); state(hr); }
[[maybe_unused]] static void wait(DWORD ms) { printf("  wait\n"); DWORD end = GetTickCount() + ms; MSG m; do { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT); } while (static_cast<LONG>(end - GetTickCount()) > 0); }
static std::string number(float f) { char t[20]; sprintf(t, "%g", f); return t; }

// how things run on: what a finger that went at a speed does afterwards, by the formula v*t - a*t*t/2
static void flight(const char *title, UINT32 settings, float step, int parameter, float value, bool two = false)
{
    fresh(title, settings); if (parameter) { HRESULT hr = SetInertiaParameter(made, parameter, value * f); if (FAILED(hr)) printf("  parameter%s\n", what(hr)); }
    quiet = true; down({ Touch, 0, 300, 300 }); if (two) down({ Touch, 2, 400, 300, 2 });
    for (int i = 1; i <= 10; i++) { if (two) both({ Touch, 2.0 + i * 10, 300 - i * step, 300 }, { Touch, 2.0 + i * 10, 400 + i * step, 300, 2 }); else move({ Touch, i * 10.0, 300 + i * step, 300 }); }
    INTERACTION_CONTEXT_OUTPUT before = last; if (two) { ++frame; POINTER_INFO p[2] = { pointer({ Touch, 103, 300 - 10 * step, 300 }, 2), pointer({ Touch, 103, 400 + 10 * step, 300, 2 }, 2) }; ProcessPointerFrames(made, 1, 2, p); } else up({ Touch, 101, 300 + 10 * step, 300 });
    const MANIPULATION_VELOCITY v0 = *reinterpret_cast<const MANIPULATION_VELOCITY *>(&last.arguments.manipulation.cumulative + 1); printf("  let go:%s%s speed %.1f %.1f %.1f", last.interactionFlags & INTERACTION_FLAG_INERTIA ? " inertia" : "", last.interactionFlags & INTERACTION_FLAG_END ? " end" : "", v0.velocityX / f, v0.velocityY / f, v0.velocityExpansion / f);
    LARGE_INTEGER from, to; QueryPerformanceCounter(&from); int steps = 0; while (!(last.interactionFlags & INTERACTION_FLAG_END) && steps < 800) { Sleep(5); HRESULT hr = ProcessInertia(made); if (FAILED(hr)) { printf(" %08lx", hr); break; } steps++; } QueryPerformanceCounter(&to);
    double took = (to.QuadPart - from.QuadPart) * 1000.0 / per.QuadPart, speed = (two ? v0.velocityExpansion : v0.velocityX) / f, brake = parameter == 1 || parameter == 5 ? value : parameter ? speed * speed / (2 * value) : 0.00264, want = speed / brake;
    const auto &c = last.arguments.manipulation.cumulative; double gone = (two ? c.expansion : c.translationX) / f - (two ? 10 * step : 10 * step - 8.2); bool runs = took > 1;
    printf(", then %s", !runs ? "nothing" : fabs(took - want) < 20 + want / 8 ? "for as long" : "for another time"); if (runs) printf(" and %s as it should", fabs(gone - speed * want / 2) < 8 + speed * want / 16 ? "as far" : "not as far"); if (getenv("PROBE_TELL")) printf(" (%.0f ms, %.1f, thought of %.0f, %.1f)", took, gone, want, speed * want / 2); printf("\n"); quiet = false; (void)before;
}
int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0); QueryPerformanceFrequency(&per); if (!Create || !ProcessPointerFrames) { printf("no interaction context\n"); return 1; } CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); (void)argc; (void)argv;
    { UINT n = 0; GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)); if (n) { RAWINPUTDEVICELIST *all = new RAWINPUTDEVICELIST[n]; GetRawInputDeviceList(all, &n, sizeof(*all)); for (UINT i = 0; i < n; i++) if (all[i].dwType == RIM_TYPEMOUSE) { device = all[i].hDevice; break; } } }
    fresh("first", Tap); quiet = true; down({ Touch, 0, 1000, 60 }); up({ Touch, 50, 1000, 60 }); f = last.x / 1000;
    fresh("as made", 0); Destroy(made); Create(&made); for (int i = 1; i <= 3; i++) { UINT32 v = 77; HRESULT hr = GetProperty(made, i, &v); printf("  property %d: %u%s\n", i, v, what(hr)); }
    for (int i = 1; i <= 5; i++) { float v = 77; HRESULT hr = GetMouseWheelParameter(made, i, &v); printf("  wheel %d: %g%s\n", i, v, what(hr)); }
    for (Kind by : { Touch, Mouse, Pen }) {
        std::string k = std::string(", ") + kind_names[by]; rough = by == Touch ? 0.05 : 0;
        fresh("a tap" + k, Tap); down({ by, 0, 50, 60 }); up({ by, 90, 50, 60 });
        fresh("two taps, only single ones asked for" + k, Tap); down({ by, 0, 50, 60 }); up({ by, 60, 50, 60 }); down({ by, 160, 51, 60 }); up({ by, 220, 51, 60 });
        fresh("three taps" + k, Double); for (int i = 0; i < 3; i++) { down({ by, i * 160.0, 50, 60 }); up({ by, i * 160.0 + 60, 50, 60 }); }
        for (float pause : { 300.f, 450.f, 490.f, 520.f, 900.f }) { fresh("two taps, from down to down " + number(pause) + k, Double); down({ by, 0, 50, 60 }); up({ by, 60, 50, 60 }); down({ by, pause, 50, 60 }); up({ by, pause + 60, 50, 60 }); }
        for (float far_ : { 2.f, 4.f, 8.f, 12.f, 20.f, 50.f }) { fresh("two taps " + number(far_) + " apart" + k, Double); down({ by, 0, 50, 60 }); up({ by, 60, 50, 60 }); down({ by, 160, 50 + far_, 60 }); up({ by, 220, 50 + far_, 60 }); }
        fresh("a tap of the second button" + k, Tap | Right); down({ by, 0, 50, 60, 1, true }); up({ by, 90, 50, 60, 1, true });
        fresh("a tap of the second button that is not asked for" + k, Tap); down({ by, 0, 50, 60, 1, true }); up({ by, 90, 50, 60, 1, true });
        for (float far_ : { 1.f, 2.f, 3.f, 4.f, 5.f, 6.f, 8.f, 10.f, 12.f, 20.f, 40.f }) { fresh("a tap that goes " + number(far_) + k, Tap | Right | Hold); down({ by, 0, 50, 60 }); move({ by, 40, 50 + far_, 60 }); up({ by, 90, 50 + far_, 60 }); }
        for (UINT32 s : { Tap | HoldMouse | Right, Tap | Right, +Tap, Tap | HoldMouse, Tap | Hold }) { fresh("a long press, " + number(s) + k, s); down({ by, 0, 50, 60 }); quiet = true; for (int i = 1; i < 60; i++) { ++frame; POINTER_INFO p = pointer({ by, i * 20.0, 50, 60 }, 1); int before = heard; ProcessPointerFrames(made, 1, 1, &p); if (heard != before) { printf("  after %s\n", i < 20 ? "a moment" : i < 30 ? "half a second" : i < 45 ? "more than half a second" : "a second"); quiet = false; ear(nullptr, &last); quiet = true; } } quiet = false; up({ by, 1210, 50, 60 }); }
        if (by != Pen) { fresh("a long press that moves away" + k, Tap | HoldMouse | Right | Move); down({ by, 0, 50, 60 }); move({ by, 1100, 50, 60 }); move({ by, 1120, 80, 60 }); move({ by, 1130, 100, 60 }); up({ by, 1150, 100, 60 }); }
        fresh("moved" + k, Move | Tap); down({ by, 0, 50, 60 }); for (int i = 1; i <= 6; i++) move({ by, i * 10.0, 50.f + i * 20, 60.f + i * 10 }); up({ by, 300, 170, 120 });
        fresh("moved exactly" + k, Move | Tap | Exact); down({ by, 0, 50, 60 }); for (int i = 1; i <= 6; i++) move({ by, i * 10.0, 50.f + i * 20, 60.f + i * 10 }); up({ by, 300, 170, 120 });
        fresh("moved, only across counts" + k, MoveX); down({ by, 0, 50, 60 }); for (int i = 1; i <= 3; i++) move({ by, i * 10.0, 50.f + i * 12, 60.f + i * 12 }); up({ by, 300, 86, 96 });
        fresh("moved the way that does not count" + k, MoveX | Tap); down({ by, 0, 50, 60 }); for (int i = 1; i <= 3; i++) move({ by, i * 10.0, 50, 60.f + i * 10 }); move({ by, 50, 90, 90 }); up({ by, 300, 90, 90 });
        for (UINT32 s : { Drag | Tap, Drag | Move }) { fresh("dragged, " + number(s) + k, s); down({ by, 0, 50, 60 }); move({ by, 10, 80, 60 }); move({ by, 20, 100, 65 }); up({ by, 30, 100, 65 }); }
        fresh("the second button moves" + k, Move | Right | Drag); down({ by, 0, 50, 60, 1, true }); move({ by, 10, 80, 60, 1, true }); up({ by, 30, 80, 60, 1, true });
        fresh("let go elsewhere" + k, Move | Tap); down({ by, 0, 50, 60 }); up({ by, 30, 100, 60 });
        for (float held : { 60.f, 120.f }) for (float pause : { 340.f, 400.f, 440.f }) { fresh("two taps, held " + number(held) + ", from down to down " + number(pause) + k, Double); down({ by, 0, 50, 60 }); up({ by, held, 50, 60 }); down({ by, pause, 50, 60 }); up({ by, pause + 60, 50, 60 }); }
    }
    rough = 0; for (int a = 0; a <= 90; a += 10) { fresh("at an angle of " + number(a), Move | RailsX | RailsY); quiet = true; down({ Touch, 0, 300, 300 }); move({ Touch, 10, 300 + 60 * cosf(a * .0174533f), 300 + 60 * sinf(a * .0174533f) }); const auto &m = last.arguments.manipulation; printf("  rails %d\n", m.railsState); }
    quiet = false; fresh("the wheel", Move | Turn | Scale); SetMouseWheelParameter(made, 1, 16 * f); SetMouseWheelParameter(made, 2, 16 * f); for (DWORD k : { 0, MK_SHIFT, MK_CONTROL, MK_SHIFT | MK_CONTROL }) for (int way : { 120, -120 }) { keys = k; wheel = way; send("wheel", { Mouse, k * 100.0, 50, 60 }, 4); }
    fresh("the wheel, only across", MoveX | Scale); SetMouseWheelParameter(made, 1, 16 * f); keys = 0; send("wheel", { Mouse, 0, 50, 60 }, 4);
    fresh("on rails", Move | RailsX | RailsY); down({ Touch, 0, 50, 60 }); for (int i = 1; i <= 3; i++) move({ Touch, i * 10.0, 50.f + i * 20, 60.f + i * 2 }); up({ Touch, 300, 110, 66 });
    fresh("off the rails", Move | RailsX | RailsY); down({ Touch, 0, 50, 60 }); for (int i = 1; i <= 3; i++) move({ Touch, i * 10.0, 50.f + i * 20, 60.f + i * 18 }); up({ Touch, 300, 110, 114 });
    for (UINT32 s : { Move | Turn | Scale, +Turn, +Scale, +Move }) { fresh("two fingers, " + number(s), s); down({ Touch, 0, 100, 100, 1 }); down({ Touch, 5, 200, 100, 2 }); for (int i = 1; i <= 5; i++) both({ Touch, 5 + i * 10.0, 100, 100, 1 }, { Touch, 5 + i * 10.0, 200.f + i * 20, 100.f + i * 10, 2 }); up({ Touch, 300, 300, 150, 2 }); move({ Touch, 310, 100, 120, 1 }); up({ Touch, 600, 100, 120, 1 }); }
    fresh("two fingers tap", Tap | Right | Hold); down({ Touch, 0, 100, 100, 1 }); down({ Touch, 5, 200, 100, 2 }); up({ Touch, 60, 200, 100, 2 }); up({ Touch, 65, 100, 100, 1 });
    fresh("one finger that may only turn", Turn | Scale); down({ Touch, 0, 100, 100 }); for (int i = 1; i <= 3; i++) move({ Touch, i * 10.0, 100.f + i * 20, 100 }); up({ Touch, 300, 160, 100 });
    fresh("one finger turns about a point", Turn | Move); SetPivot(made, 100 * f, 100 * f, 50 * f); down({ Touch, 0, 200, 100 }); for (int i = 1; i <= 3; i++) move({ Touch, i * 10.0, 200, 100.f + i * 20 }); up({ Touch, 300, 200, 160 });
    fresh("told to stop", Move); down({ Touch, 0, 50, 60 }); for (int i = 1; i <= 2; i++) move({ Touch, i * 10.0, 50.f + i * 20, 60 }); HRESULT hr = Stop(made); printf("  stop"); state(hr); up({ Touch, 300, 90, 60 });
    fresh("begun anew", Move); down({ Touch, 0, 50, 60 }); for (int i = 1; i <= 2; i++) move({ Touch, i * 10.0, 50.f + i * 20, 60 }); hr = Reset(made); printf("  reset"); state(hr); up({ Touch, 300, 90, 60 });
    fresh("out of order", Tap); up({ Touch, 0, 50, 60 }); move({ Touch, 10, 50, 60 }); up({ Touch, 15, 50, 60 }); down({ Touch, 20, 50, 60 }); down({ Touch, 30, 50, 60 }); up({ Touch, 60, 50, 60 }); up({ Touch, 70, 50, 60 });
    fresh("changed while down", Tap); down({ Touch, 0, 50, 60 }); hr = configure(Tap | Hold); printf("  settings"); state(hr); up({ Touch, 60, 50, 60 });
    fresh("a pointer that was not named", Tap); SetProperty(made, 3, TRUE); down({ Touch, 0, 50, 60 }); up({ Touch, 60, 50, 60 }); hr = AddPointer(made, 1); printf("  named%s\n", what(hr)); down({ Touch, 100, 50, 60 }); up({ Touch, 160, 50, 60 }); hr = RemovePointer(made, 1); printf("  gone%s\n", what(hr));
    fresh("kept for later", Move); ++frame; { POINTER_INFO p = pointer({ Touch, 0, 50, 60 }, 0); hr = BufferPointerPackets(made, 1, &p); printf("  kept"); state(hr); for (int i = 1; i <= 2; i++) { ++frame; p = pointer({ Touch, i * 10.0, 50.f + i * 20, 60 }, 1); BufferPointerPackets(made, 1, &p); } hr = ProcessBufferedPackets(made); printf("  worked on"); state(hr); up({ Touch, 300, 90, 60 }); }
    {
        for (float s : { 4.f, 10.f, 20.f, 40.f }) flight(("let go at " + number(s) + " each 10 ms").c_str(), Move | MoveInertia, s, 0, 0);
        flight("slower by a number", Move | MoveInertia, 20, 1, 0.004f); flight("as far as a number", Move | MoveInertia, 20, 2, 500); flight("two let go", Scale | Move | ScaleInertia | MoveInertia, 5, 0, 0, true); flight("two let go, slower by", Scale | ScaleInertia, 5, 5, 0.002f, true); flight("two let go, as far as", Scale | ScaleInertia, 5, 6, 200, true); flight("no inertia", Move, 20, 0, 0);
    }
    printf("done\n"); return 0;
}
