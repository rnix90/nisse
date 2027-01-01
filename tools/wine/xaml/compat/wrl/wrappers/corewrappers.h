// SPDX-License-Identifier: MIT
// corewrappers.h: mingw-w64's, and the lock it lacks (N-927t)
#pragma once
#include_next <wrl/wrappers/corewrappers.h>
#include <type_traits>
#include <winstring.h>
namespace Microsoft { namespace WRL { namespace Wrappers {
// strings are compared by what is in them
namespace Details {
    template <typename T> struct IsText { enum { value = 0 }; };
    template <> struct IsText<HString> { enum { value = 1 }; };
    template <> struct IsText<HStringReference> { enum { value = 1 }; };
    inline HSTRING Text(HSTRING s) noexcept { return s; }
    inline HSTRING Text(const HString &s) noexcept { return s.Get(); }
    inline HSTRING Text(const HStringReference &s) noexcept { return s.Get(); }
    template <typename A, typename B> using OneIsText = typename std::enable_if<(IsText<A>::value || IsText<B>::value) && (IsText<A>::value || std::is_same<A, HSTRING>::value) && (IsText<B>::value || std::is_same<B, HSTRING>::value), int>::type;
    template <typename A, typename B> int Compared(const A &a, const B &b) noexcept { INT32 r = 0; WindowsCompareStringOrdinal(Text(a), Text(b), &r); return r; }
}
template <typename A, typename B, Details::OneIsText<A, B> = 0> bool operator==(const A &a, const B &b) noexcept { return Details::Compared(a, b) == 0; }
template <typename A, typename B, Details::OneIsText<A, B> = 0> bool operator!=(const A &a, const B &b) noexcept { return Details::Compared(a, b) != 0; }
template <typename A, typename B, Details::OneIsText<A, B> = 0> bool operator<(const A &a, const B &b) noexcept { return Details::Compared(a, b) < 0; }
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
