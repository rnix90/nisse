// SPDX-License-Identifier: MIT
// TraceLoggingActivity.h: see TraceLoggingProvider.h (N-927t)
#pragma once
#include <TraceLoggingProvider.h>
template <const TraceLoggingHProvider &provider, UINT64 keyword = 0, UCHAR level = 5> class TraceLoggingActivity {
public:
    const GUID *Id() const noexcept { return &id_; }
    TraceLoggingHProvider Provider() const noexcept { return provider; }
    template <typename T> void SetRelatedActivity(const T &) noexcept {}
private:
    GUID id_ = {};
};
