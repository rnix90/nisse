// SPDX-License-Identifier: MIT
// wil/TraceLogging.h: the trace classes of WIL; in this build they write nothing (N-927t). Made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <evntprov.h>
#include <evntrace.h>
#include <TraceLoggingProvider.h>
#include <wil/result.h>
namespace wil {
class TraceLoggingProvider {
public:
    virtual ~TraceLoggingProvider() {}
    static bool IsEnabled(UCHAR = 0, ULONGLONG = 0) noexcept { return false; }
    static TraceLoggingHProvider Provider() noexcept { return nullptr; }
};
}
class TelemetryBase : public wil::TraceLoggingProvider {};
#define TraceLoggingProviderWrite(...) ((void)0)
#define DECLARE_TRACELOGGING_CLASS(name, ...) class name : public wil::TraceLoggingProvider {}
#define IMPLEMENT_TELEMETRY_CLASS(name, writer) public: static name *Instance() noexcept { static name one; return &one; } private: friend class nisse_none
#define IMPLEMENT_TRACELOGGING_CLASS_WITH_MICROSOFT_TELEMETRY_AND_CALLBACK(name, ...) public: static void NTAPI Callback(const GUID *, ULONG, UCHAR, ULONGLONG, ULONGLONG, struct _EVENT_FILTER_DESCRIPTOR *, void *); static name *Instance() noexcept { static name one; return &one; } private: friend class nisse_none
#define DEFINE_TRACELOGGING_EVENT(id, ...) static void id() noexcept {}
#define DEFINE_TRACELOGGING_EVENT_PARAM1(id, T1, n1, ...) static void id(T1) noexcept {}
#define DEFINE_TRACELOGGING_EVENT_PARAM2(id, T1, n1, T2, n2, ...) static void id(T1, T2) noexcept {}
#define DEFINE_TRACELOGGING_EVENT_PARAM3(id, T1, n1, T2, n2, T3, n3, ...) static void id(T1, T2, T3) noexcept {}
#define DEFINE_TRACELOGGING_EVENT_PARAM4(id, T1, n1, T2, n2, T3, n3, T4, n4, ...) static void id(T1, T2, T3, T4) noexcept {}
#define DEFINE_TRACELOGGING_EVENT_PARAM5(id, T1, n1, T2, n2, T3, n3, T4, n4, T5, n5, ...) static void id(T1, T2, T3, T4, T5) noexcept {}
#define DEFINE_TRACELOGGING_EVENT_PARAM6(id, T1, n1, T2, n2, T3, n3, T4, n4, T5, n5, T6, n6, ...) static void id(T1, T2, T3, T4, T5, T6) noexcept {}
#define DEFINE_TRACELOGGING_EVENT_PARAM7(id, T1, n1, T2, n2, T3, n3, T4, n4, T5, n5, T6, n6, T7, n7, ...) static void id(T1, T2, T3, T4, T5, T6, T7) noexcept {}
#define DEFINE_TRACELOGGING_EVENT_PARAM8(id, T1, n1, T2, n2, T3, n3, T4, n4, T5, n5, T6, n6, T7, n7, T8, n8, ...) static void id(T1, T2, T3, T4, T5, T6, T7, T8) noexcept {}
#define DEFINE_TRACELOGGING_EVENT_PARAM9(id, T1, n1, T2, n2, T3, n3, T4, n4, T5, n5, T6, n6, T7, n7, T8, n8, T9, n9, ...) static void id(T1, T2, T3, T4, T5, T6, T7, T8, T9) noexcept {}
#define DEFINE_TRACELOGGING_EVENT_PARAM10(id, T1, n1, T2, n2, T3, n3, T4, n4, T5, n5, T6, n6, T7, n7, T8, n8, T9, n9, T10, n10, ...) static void id(T1, T2, T3, T4, T5, T6, T7, T8, T9, T10) noexcept {}
