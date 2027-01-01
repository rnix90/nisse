// SPDX-License-Identifier: MIT
// tip/tip.h: the core's notes to Microsoft on how well it does in the field (N-927t). Not open; here every test is there, runs nowhere and tells nobody.
#pragma once
#include <windows.h>
#include <string>
#include <utility>
namespace tip {
    struct nisse_state { template <typename R> bool is_flag_set(R) const noexcept { return false; } };
    struct nisse_test { nisse_state state() const noexcept { return {}; } };
    template <typename T> class handle {
    public:
        explicit operator bool() const noexcept { return false; }
        T *operator->() noexcept { return &data_; }
        T *data() noexcept { return &data_; }
        GUID test_id() const noexcept { return GUID{}; }
        template <typename R> void set_flag(R) noexcept {}
        template <typename R> void clear_flag(R) noexcept {}
        void complete() noexcept {}
        template <typename R> void complete_and_ignore(R) noexcept {}
        void cancel() noexcept {}
        operator T() const { return data_; }
    private:
        T data_{};
    };
    template <typename T> handle<T> open() { return {}; }
    template <typename T> handle<T> open(const GUID &) { return {}; }
    template <typename T> handle<T> start() { return {}; }
    template <typename T> handle<T> start_and_watch_errors() { return {}; }
}
#define TIP_declare_test(name, number) struct name : tip::nisse_test
#define TIP_NOTHING static_assert(true, "")
#define TIP_set_process_scope() TIP_NOTHING
#define TIP_set_data_version(n) TIP_NOTHING
#define TIP_set_metrics_enabled() TIP_NOTHING
#define TIP_set_extended_lifetime() TIP_NOTHING
#define TIP_require_any_flag_set(...) TIP_NOTHING
#define TIP_require_all_flags_set(...) TIP_NOTHING
#define TIP_require_flag_clear(...) TIP_NOTHING
#define TIP_fail_if_complete_not_called() ((void)0)
#define TIP_fail_if(...) ((void)0)
#define TIP_succeed(...) ((void)0)
#define TIP_value(x) x
#define TIP_reason(x) x
