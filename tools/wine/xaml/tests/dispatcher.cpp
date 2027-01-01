// SPDX-License-Identifier: GPL-2.0-or-later
// dispatcher.cpp: the dispatcher a control hands out (Windows.UI.Core.CoreDispatcher), used from this thread and from others (N-927t). Prints what each call gives; nothing is shown on the screen.
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <stdio.h>
#include <string>
#include <thread>
#include <mutex>
using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::UI::Xaml;
using P = CoreDispatcherPriority;

static std::mutex lock; static std::string order; static DWORD ui;
static void say(std::string const &s) { std::lock_guard g(lock); order += s + " "; }
static std::string taken() { std::lock_guard g(lock); std::string s = order; order.clear(); return s; }
static void pump(int ms = 300) { ULONGLONG end = GetTickCount64() + ms; MSG m; for (;;) { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } if (GetTickCount64() >= end) return; MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT); } }
static std::string n(hstring const &h) { return to_string(h); }
template <typename F> static void other(F f) { std::thread t([&] { init_apartment(); try { f(); } catch (hresult_error const &e) { printf("  error %08x\n", unsigned(e.code())); } uninit_apartment(); }); t.join(); }
#define TRY(what, ...) try { __VA_ARGS__; } catch (hresult_error const &e) { printf("%s: error %08x\n", what, unsigned(e.code())); }
static const char *me() { return GetCurrentThreadId() == ui ? "ui" : "other"; }

int wmain() {
    init_apartment(apartment_type::single_threaded); ui = GetCurrentThreadId(); setvbuf(stdout, nullptr, _IONBF, 0);
    TRY("window before", printf("window before: %d\n", CoreWindow::GetForCurrentThread() != nullptr));
    auto manager = Hosting::WindowsXamlManager::InitializeForCurrentThread();
    CoreWindow w{nullptr}; TRY("window after", w = CoreWindow::GetForCurrentThread(); printf("window after: %d\n", w != nullptr));
    Controls::Button b; CoreDispatcher d = b.Dispatcher(); printf("dispatcher %d\n", d != nullptr); if (!d) { fflush(stdout); TerminateProcess(GetCurrentProcess(), 1); }
    if (w) { TRY("same", printf("same as the window's %d, class %s %s, again %d\n", w.Dispatcher() == d, n(get_class_name(w)).c_str(), n(get_class_name(d)).c_str(), CoreWindow::GetForCurrentThread() == w)); }
    Controls::TextBlock t; printf("one for all controls %d\n", t.Dispatcher() == d);
    printf("agile %d, 2 %d, task %d, keys %d\n", !!d.try_as<impl::IAgileObject>(), !!d.try_as<ICoreDispatcher2>(), !!d.try_as<ICoreDispatcherWithTaskPriority>(), !!d.try_as<ICoreAcceleratorKeys>());
    printf("access here %d, priority %d\n", d.HasThreadAccess(), int(d.CurrentPriority())); other([&] { printf("access there %d\n", d.HasThreadAccess()); TRY("window there", printf("window there %d\n", CoreWindow::GetForCurrentThread() != nullptr)); TRY("button there", printf("dispatcher from there %d\n", b.Dispatcher() == d)); });
    pump(); taken();

    auto log = [&](const char *s) { return [&, s] { say(std::string(s) + "@" + me() + ":" + std::to_string(int(d.CurrentPriority()))); }; };
    auto q = Windows::System::DispatcherQueue::GetForCurrentThread(); printf("queue %d\n", q != nullptr);
    other([&] { d.RunAsync(P::Low, log("low")); d.RunAsync(P::Normal, log("normal1")); d.RunAsync(P::High, log("high")); d.RunAsync(P::Normal, log("normal2")); TRY("idle by RunAsync", d.RunAsync(P::Idle, log("idle"))); });
    printf("ran before pumping: %s\n", taken().c_str()); pump(); printf("order: %s\n", taken().c_str());
    if (q) { q.TryEnqueue(log("q1")); d.RunAsync(P::Normal, log("d1")); q.TryEnqueue(log("q2")); d.RunAsync(P::Normal, log("d2")); pump(); printf("with the queue: %s\n", taken().c_str()); }
    d.RunAsync(P::Normal, [&] { say("outer"); d.RunAsync(P::High, log("inner high")); d.RunAsync(P::Normal, log("inner normal")); say("end"); }); d.RunAsync(P::Normal, log("later")); pump(); printf("nested: %s\n", taken().c_str());
    // an empty callback crashes Windows
    for (int p : { -3, 2, 7 }) TRY(("priority " + std::to_string(p)).c_str(), d.RunAsync(P(p), log("odd")); pump(50); printf("priority %d: %s\n", p, taken().c_str()));

    auto a = d.RunAsync(P::Normal, [] {}); printf("status %d id %u class %s, agile %d\n", int(a.Status()), a.Id() != 0, n(get_class_name(a)).c_str(), !!a.try_as<impl::IAgileObject>());
    TRY("results early", a.GetResults(); printf("results early: fine\n"));
    a.Completed([](auto &&x, AsyncStatus s) { say(std::string("completed@") + me() + ":" + std::to_string(int(s)) + "," + std::to_string(int(x.Status()))); }); pump(); printf("status %d, %s\n", int(a.Status()), taken().c_str()); TRY("results", a.GetResults(); printf("results: fine\n"));
    // a callback that fails ends the program on Windows
    a = d.RunAsync(P::Normal, log("cancelled")); a.Completed([](auto &&x, AsyncStatus s) { say(std::string("completed@") + me() + ":" + std::to_string(int(s))); }); a.Cancel(); printf("cancelled: status %d, %s\n", int(a.Status()), taken().c_str()); pump(); printf("cancelled: status %d, %s\n", int(a.Status()), taken().c_str());
    TRY("try", auto r = d.TryRunAsync(P::Normal, log("try")); printf("try: status %d\n", int(r.Status())); pump(); printf("try: status %d result %d, %s, class %s\n", int(r.Status()), r.GetResults(), taken().c_str(), n(get_class_name(r)).c_str()));
    TRY("idle", auto r = d.RunIdleAsync([](IdleDispatchedHandlerArgs const &e) { say(std::string("idle:") + (e.IsDispatcherIdle() ? "1" : "0") + n(get_class_name(e))); }); d.RunAsync(P::Low, log("low")); pump(); printf("idle: status %d, %s\n", int(r.Status()), taken().c_str()));
    d.RunIdleAsync([](IdleDispatchedHandlerArgs const &e) { say(std::string("idle:") + (e.IsDispatcherIdle() ? "1" : "0")); }); d.RunAsync(P::Normal, log("normal")); d.RunAsync(P::Low, log("low")); d.RunIdleAsync([](auto &&) { say("idle2"); }); d.RunAsync(P::High, log("high")); pump(); printf("idle and others: %s\n", taken().c_str());
    d.RunIdleAsync([d, log](IdleDispatchedHandlerArgs const &e) { say(std::string("before:") + (e.IsDispatcherIdle() ? "1" : "0")); d.RunAsync(P::Normal, log("work")); say(std::string("after:") + (e.IsDispatcherIdle() ? "1" : "0")); }); pump(); printf("idle with work: %s\n", taken().c_str());
    TRY("try idle", auto r = d.TryRunIdleAsync([](IdleDispatchedHandlerArgs const &e) { say(std::string("idle:") + (e.IsDispatcherIdle() ? "1" : "0")); }); pump(); printf("try idle: result %d, %s\n", r.GetResults(), taken().c_str()));
    other([&] { auto r = d.RunAsync(P::Normal, log("waited")); r.Completed([](auto &&, AsyncStatus) { say(std::string("done@") + me()); }); }); pump(); printf("waited: %s\n", taken().c_str());

    if (q) { using Q = Windows::System::DispatcherQueuePriority; q.TryEnqueue(Q::Low, log("qlow")); d.RunAsync(P::Low, log("dlow")); q.TryEnqueue(Q::High, log("qhigh")); d.RunAsync(P::High, log("dhigh")); q.TryEnqueue(Q::Normal, log("qnormal")); pump(); printf("queue's priorities: %s\n", taken().c_str()); }
    d.RunAsync(P::Low, [] {}); TRY("yield", printf("yield with low work %d %d %d %d\n", d.ShouldYield(), d.ShouldYield(P::Idle), d.ShouldYield(P::Low), d.ShouldYield(P::Normal))); pump(); d.RunIdleAsync([](auto &&) {}); TRY("yield", printf("yield with idle work %d %d %d\n", d.ShouldYield(), d.ShouldYield(P::Idle), d.ShouldYield(P::Low))); pump();
    TRY("yield", printf("yield %d %d\n", d.ShouldYield(), d.ShouldYield(P::Low))); d.RunAsync(P::Normal, [] {}); TRY("yield", printf("yield with work %d %d %d %d\n", d.ShouldYield(), d.ShouldYield(P::Low), d.ShouldYield(P::Normal), d.ShouldYield(P::High))); pump();
    d.RunAsync(P::Normal, log("a")); d.RunAsync(P::Low, log("b")); d.RunIdleAsync([](auto &&) { say("c"); }); TRY("one", d.ProcessEvents(CoreProcessEventsOption::ProcessOneIfPresent); printf("one: %s\n", taken().c_str())); TRY("all", d.ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent); printf("all: %s\n", taken().c_str())); pump(); printf("left: %s\n", taken().c_str());
    other([&] { TRY("events there", d.ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent); printf("events there: fine\n")); });
    TRY("keys", auto k = d.AcceleratorKeyActivated([](auto &&...) {}); printf("keys token %d\n", k.value != 0); d.AcceleratorKeyActivated(k));
    if (w) {
        HWND h = nullptr; struct __declspec(uuid("45d64a29-a63e-4cb6-b498-5781d298cb4f")) Interop : ::IUnknown { virtual HRESULT __stdcall get_WindowHandle(HWND *) = 0; virtual HRESULT __stdcall put_MessageHandled(unsigned char) = 0; }; static const GUID id = { 0x45d64a29, 0xa63e, 0x4cb6, { 0xb4, 0x98, 0x57, 0x81, 0xd2, 0x98, 0xcb, 0x4f } };
        Interop *i = nullptr; if (SUCCEEDED(static_cast<::IUnknown *>(get_abi(w))->QueryInterface(id, (void **)&i))) { HRESULT hr = i->get_WindowHandle(&h); wchar_t c[80] = L""; GetClassNameW(h, c, 80); RECT r{}; GetWindowRect(h, &r); printf("handle %08x class %ls style %08lx %08lx visible %d parent %d rect %ldx%ld\n", unsigned(hr), c, GetWindowLongW(h, GWL_STYLE), GetWindowLongW(h, GWL_EXSTYLE), IsWindowVisible(h), GetParent(h) != nullptr, r.right - r.left, r.bottom - r.top); i->Release(); } else printf("no handle\n");
        TRY("bounds", auto r = w.Bounds(); printf("bounds %g %g %g %g\n", r.X, r.Y, r.Width, r.Height)); TRY("visible", printf("visible %d\n", w.Visible())); TRY("flow", printf("flow %d\n", int(w.FlowDirection()))); TRY("input", printf("input %d\n", w.IsInputEnabled())); TRY("cursor", printf("cursor %d\n", w.PointerCursor() != nullptr)); TRY("key", printf("key %d %d\n", int(w.GetKeyState(Windows::System::VirtualKey::F13)), int(w.GetAsyncKeyState(Windows::System::VirtualKey::F13)))); TRY("properties", printf("properties %d\n", w.CustomProperties() != nullptr)); TRY("host", printf("host %d\n", w.AutomationHostProvider() != nullptr)); TRY("mode", printf("mode %d\n", int(w.ActivationMode())));
    }
    manager.Close(); pump(); TRY("window closed", printf("window after closing %d\n", CoreWindow::GetForCurrentThread() != nullptr)); TRY("after closing", a = d.RunAsync(P::Normal, log("after")); pump(); printf("after closing: status %d, %s\n", int(a.Status()), taken().c_str()));
    TRY("put priority", d.CurrentPriority(P::High); printf("put priority %d\n", int(d.CurrentPriority())); d.CurrentPriority(P::Normal));
    printf("end\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 0);
}
