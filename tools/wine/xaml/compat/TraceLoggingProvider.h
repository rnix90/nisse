// SPDX-License-Identifier: MIT
// TraceLoggingProvider.h: the names of Microsoft's trace events; in this build they write nothing (N-927t)
#pragma once
#include <windows.h>
struct _tlgProvider_t { ULONGLONG RegHandle; };
typedef const struct _tlgProvider_t *TraceLoggingHProvider;
#define TRACELOGGING_DECLARE_PROVIDER(h) extern "C" const TraceLoggingHProvider h
#define TRACELOGGING_DEFINE_PROVIDER(h, ...) extern "C" const TraceLoggingHProvider h = nullptr
#define TRACELOGGING_DEFINE_PROVIDER_STORAGE(h, ...) static const TraceLoggingHProvider h = nullptr
#define TraceLoggingRegister(h) ((HRESULT)S_OK)
#define TraceLoggingRegisterEx(h, ...) ((HRESULT)S_OK)
#define TraceLoggingUnregister(h) ((void)0)
#define TraceLoggingProviderEnabled(...) (FALSE)
#define TraceLoggingWrite(...) ((void)0)
#define TraceLoggingWriteActivity(...) ((void)0)
#define TraceLoggingWriteStart(...) ((void)0)
#define TraceLoggingWriteStop(...) ((void)0)
#define TraceLoggingWriteTagged(...) ((void)0)
#define TraceLoggingOptionGroup(...)
