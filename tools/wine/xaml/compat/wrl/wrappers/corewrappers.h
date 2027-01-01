// SPDX-License-Identifier: MIT
// corewrappers.h: mingw-w64's, and the lock it lacks (N-927t)
#pragma once
#include_next <wrl/wrappers/corewrappers.h>
namespace Microsoft { namespace WRL { namespace Wrappers {
class CriticalSection {
public:
    class SyncLock {
    public:
        explicit SyncLock(CRITICAL_SECTION *section) noexcept : section_(section) {}
        SyncLock(SyncLock &&other) noexcept : section_(other.section_) { other.section_ = nullptr; }
        SyncLock(const SyncLock &) = delete;
        SyncLock &operator=(const SyncLock &) = delete;
        ~SyncLock() { Unlock(); }
        bool IsLocked() const noexcept { return section_ != nullptr; }
        void Unlock() noexcept { if (section_) { LeaveCriticalSection(section_); section_ = nullptr; } }
    private:
        CRITICAL_SECTION *section_;
    };
    explicit CriticalSection(ULONG spins = 0) noexcept { InitializeCriticalSectionEx(&section_, spins, 0); }
    ~CriticalSection() { DeleteCriticalSection(&section_); }
    CriticalSection(const CriticalSection &) = delete;
    CriticalSection &operator=(const CriticalSection &) = delete;
    SyncLock Lock() noexcept { EnterCriticalSection(&section_); return SyncLock(&section_); }
    SyncLock TryLock() noexcept { return SyncLock(TryEnterCriticalSection(&section_) ? &section_ : nullptr); }
private:
    CRITICAL_SECTION section_;
};
} } }
