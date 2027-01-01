/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* Test of the powrprof power value functions and the effective power mode
 * notifications. Prints one line per case with what the function returns. */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

typedef DWORD (WINAPI *read_value_fn)(HKEY, const GUID *, const GUID *, const GUID *, PULONG, PUCHAR, LPDWORD);
typedef DWORD (WINAPI *read_index_fn)(HKEY, const GUID *, const GUID *, const GUID *, LPDWORD);
typedef DWORD (WINAPI *write_index_fn)(HKEY, const GUID *, const GUID *, const GUID *, DWORD);
typedef HRESULT (WINAPI *register_fn)(ULONG, void (WINAPI *)(int, PVOID), PVOID, PVOID *);
typedef HRESULT (WINAPI *unregister_fn)(PVOID);
typedef DWORD (WINAPI *get_scheme_fn)(HKEY, GUID **);

/* GUID_VIDEO_SUBGROUP and GUID_VIDEO_POWERDOWN_TIMEOUT (display turn-off timeout) */
static const GUID subgroup_video = {0x7516b95f, 0xf776, 0x4464, {0x8c, 0x53, 0x06, 0x16, 0x7f, 0x40, 0xcc, 0x99}};
static const GUID setting_timeout = {0x3c0bc021, 0xc8a8, 0x4e07, {0xa9, 0x73, 0x6b, 0x14, 0xcb, 0xcb, 0x2b, 0x7e}};
/* a GUID that no power scheme, subgroup or setting has */
static const GUID guid_unknown = {0x0badc0de, 0x1234, 0x5678, {0x9a, 0xbc, 0xde, 0xf0, 0x11, 0x22, 0x33, 0x44}};

static HANDLE cb_event;
static volatile LONG cb_calls;
static PVOID cb_context_seen;

/* Effective power mode callback: records the context and wakes the test */
static void WINAPI mode_callback(int mode, PVOID context)
{
    (void)mode;
    cb_context_seen = context;
    InterlockedIncrement(&cb_calls);
    SetEvent(cb_event);
}

/* One size query or read of a value, with a GUID combination */
static void size_case(const char *name, const char *what, read_value_fn fn,
                      const GUID *scheme, const GUID *sub, const GUID *setting)
{
    DWORD size = 0;
    DWORD rc = fn(NULL, scheme, sub, setting, NULL, NULL, &size);

    printf("%s: %s: rc=%lu size=%lu\n", name, what, rc, size);
}

/* One read of an index, with a GUID combination */
static void index_case(const char *name, const char *what, read_index_fn fn,
                       const GUID *scheme, const GUID *sub, const GUID *setting)
{
    DWORD index = 0xdeadbeef;
    DWORD rc = fn(NULL, scheme, sub, setting, &index);

    printf("%s: %s: rc=%lu index %s\n", name, what, rc,
           rc == 0 ? "read" : (index == 0xdeadbeef ? "unchanged" : "changed"));
}

static void test_read_value(const char *name, read_value_fn fn, const GUID *scheme)
{
    BYTE buf[64], filled[64];
    DWORD size, rc;
    ULONG type;

    if (!fn)
        return;

    size_case(name, "size query, active scheme, NULL buffer", fn, scheme, &subgroup_video, &setting_timeout);

    size = 0;
    type = 0xdeadbeef;
    rc = fn(NULL, scheme, &subgroup_video, &setting_timeout, &type, NULL, &size);
    printf("%s: size query with type: rc=%lu size=%lu type=%lu\n", name, rc, size, (unsigned long)type);

    memset(buf, 0, sizeof(buf));
    size = sizeof(buf);
    type = 0xdeadbeef;
    rc = fn(NULL, scheme, &subgroup_video, &setting_timeout, &type, buf, &size);
    printf("%s: read, 64-byte buffer: rc=%lu size=%lu type=%lu\n", name, rc, size, (unsigned long)type);

    size = 4;
    rc = fn(NULL, scheme, &subgroup_video, &setting_timeout, NULL, buf, &size);
    printf("%s: read, 4-byte buffer, type NULL: rc=%lu size=%lu\n", name, rc, size);

    size = 3;
    rc = fn(NULL, scheme, &subgroup_video, &setting_timeout, NULL, buf, &size);
    printf("%s: read, 3-byte buffer: rc=%lu size=%lu\n", name, rc, size);

    size = 0;
    rc = fn(NULL, scheme, &subgroup_video, &setting_timeout, NULL, buf, &size);
    printf("%s: read, 0-byte buffer: rc=%lu size=%lu\n", name, rc, size);

    /* failure with a buffer: size and buffer must stay as they were */
    memset(filled, 0xAA, sizeof(filled));
    memcpy(buf, filled, sizeof(buf));
    size = 64;
    rc = fn(NULL, &guid_unknown, &subgroup_video, &setting_timeout, NULL, buf, &size);
    printf("%s: unknown scheme, 64-byte buffer: rc=%lu size %s, buffer %s\n", name, rc,
           size == 64 ? "unchanged" : "changed",
           memcmp(buf, filled, sizeof(buf)) == 0 ? "unchanged" : "changed");

    size_case(name, "unknown scheme", fn, &guid_unknown, &subgroup_video, &setting_timeout);
    size_case(name, "unknown subgroup", fn, scheme, &guid_unknown, &setting_timeout);
    size_case(name, "unknown setting", fn, scheme, &subgroup_video, &guid_unknown);
    size_case(name, "NULL scheme", fn, NULL, &subgroup_video, &setting_timeout);
    size_case(name, "NULL subgroup", fn, scheme, NULL, &setting_timeout);
    size_case(name, "NULL setting", fn, scheme, &subgroup_video, NULL);
}

static void test_read_index(const char *name, read_index_fn fn, const GUID *scheme)
{
    if (!fn)
        return;

    index_case(name, "active scheme, timeout setting", fn, scheme, &subgroup_video, &setting_timeout);
    index_case(name, "unknown scheme", fn, &guid_unknown, &subgroup_video, &setting_timeout);
    index_case(name, "unknown subgroup", fn, scheme, &guid_unknown, &setting_timeout);
    index_case(name, "unknown setting", fn, scheme, &subgroup_video, &guid_unknown);
    index_case(name, "NULL scheme", fn, NULL, &subgroup_video, &setting_timeout);
    index_case(name, "NULL subgroup", fn, scheme, NULL, &setting_timeout);
    index_case(name, "NULL setting", fn, scheme, &subgroup_video, NULL);
}

static void test_write_index(const char *name, write_index_fn wfn, read_index_fn rfn, const GUID *scheme)
{
    DWORD orig = 0, cur = 0, before = 0, after = 0, rc;

    if (!wfn || !rfn)
        return;

    rc = rfn(NULL, scheme, &subgroup_video, &setting_timeout, &orig);
    if (rc) {
        printf("%s: original index not readable (rc=%lu), write tests skipped\n", name, rc);
        return;
    }

    rc = wfn(NULL, scheme, &subgroup_video, &setting_timeout, 1);
    printf("%s: write index 1: rc=%lu\n", name, rc);
    if (rc == 0) {
        cur = 0xdeadbeef;
        rc = rfn(NULL, scheme, &subgroup_video, &setting_timeout, &cur);
        printf("%s: read back index 1: rc=%lu equal=%s\n", name, rc, (rc == 0 && cur == 1) ? "yes" : "no");
    }

    rc = wfn(NULL, scheme, &subgroup_video, &setting_timeout, 0xFFFFFFFF);
    printf("%s: write index 0xFFFFFFFF: rc=%lu\n", name, rc);
    cur = 0xdeadbeef;
    rc = rfn(NULL, scheme, &subgroup_video, &setting_timeout, &cur);
    printf("%s: read back index 0xFFFFFFFF: rc=%lu equal=%s\n", name, rc,
           (rc == 0 && cur == 0xFFFFFFFF) ? "yes" : "no");

    /* failed writes must not change the stored index */
    rfn(NULL, scheme, &subgroup_video, &setting_timeout, &before);
    rc = wfn(NULL, &guid_unknown, &subgroup_video, &setting_timeout, 0);
    printf("%s: write unknown scheme: rc=%lu\n", name, rc);
    rc = wfn(NULL, scheme, &guid_unknown, &setting_timeout, 0);
    printf("%s: write unknown subgroup: rc=%lu\n", name, rc);
    rc = wfn(NULL, scheme, &subgroup_video, &guid_unknown, 0);
    printf("%s: write unknown setting: rc=%lu\n", name, rc);
    rfn(NULL, scheme, &subgroup_video, &setting_timeout, &after);
    printf("%s: index after failed writes: %s\n", name, before == after ? "unchanged" : "changed");

    /* put the user's value back */
    rc = wfn(NULL, scheme, &subgroup_video, &setting_timeout, orig);
    cur = 0xdeadbeef;
    rc = rfn(NULL, scheme, &subgroup_video, &setting_timeout, &cur);
    printf("%s: restore original index: rc=%lu equal=%s\n", name, rc, (rc == 0 && cur == orig) ? "yes" : "no");
}

static void try_register(const char *label, register_fn reg, unregister_fn unreg,
                         ULONG version, void (WINAPI *cb)(int, PVOID))
{
    PVOID sentinel = (PVOID)(ULONG_PTR)0xdeadbeef;
    PVOID handle = sentinel;
    PVOID ctx = (PVOID)(ULONG_PTR)0x1234;
    HRESULT hr;
    HRESULT hr2;

    ResetEvent(cb_event);
    cb_calls = 0;
    cb_context_seen = NULL;
    hr = reg(version, cb, ctx, &handle);
    printf("%s: hr=0x%08lx handle %s\n", label, (unsigned long)hr,
           handle == sentinel ? "unchanged" : (handle ? "valid" : "NULL"));

    if (handle != sentinel && handle) {
        if (cb) {
            DWORD w = WaitForSingleObject(cb_event, 5000);
            printf("%s: callback %s\n", label, w == WAIT_OBJECT_0 ? "called" : "not called");
            printf("%s: context %s\n", label, cb_context_seen == ctx ? "same" : "different");
        }
        hr2 = unreg(handle);
        printf("%s: unregister valid handle: hr=0x%08lx\n", label, (unsigned long)hr2);
    }
}

static void test_register(register_fn reg, unregister_fn unreg)
{
    HRESULT hr;

    if (!reg || !unreg)
        return;

    try_register("register version 1", reg, unreg, 1, mode_callback);
    try_register("register version 2", reg, unreg, 2, mode_callback);
    try_register("register version 0", reg, unreg, 0, mode_callback);
    try_register("register version 99", reg, unreg, 99, mode_callback);
    try_register("register NULL callback", reg, unreg, 1, NULL);

    hr = unreg(NULL);
    printf("unregister NULL handle: hr=0x%08lx\n", (unsigned long)hr);
}

int main(void)
{
    static const char *names[] = {
        "PowerReadACValue", "PowerReadDCValue",
        "PowerReadACValueIndex", "PowerReadDCValueIndex",
        "PowerWriteACValueIndex", "PowerWriteDCValueIndex",
        "PowerRegisterForEffectivePowerModeNotifications",
        "PowerUnregisterFromEffectivePowerModeNotifications",
    };
    HMODULE pw, apiset;
    read_value_fn pReadAC = NULL, pReadDC = NULL;
    read_index_fn pReadACIdx = NULL, pReadDCIdx = NULL;
    write_index_fn pWriteACIdx = NULL, pWriteDCIdx = NULL;
    register_fn pRegister = NULL;
    unregister_fn pUnregister = NULL;
    get_scheme_fn pGetScheme = NULL;
    GUID *active = NULL;
    DWORD rc, i;

    pw = LoadLibraryA("powrprof.dll");
    if (!pw) {
        printf("powrprof.dll: load failed\n");
        return 1;
    }

#define LOAD(var, type, name) do { \
        var = (type)GetProcAddress(pw, name); \
        if (!var) printf("%s: missing\n", name); \
    } while (0)
    LOAD(pReadAC, read_value_fn, "PowerReadACValue");
    LOAD(pReadDC, read_value_fn, "PowerReadDCValue");
    LOAD(pReadACIdx, read_index_fn, "PowerReadACValueIndex");
    LOAD(pReadDCIdx, read_index_fn, "PowerReadDCValueIndex");
    LOAD(pWriteACIdx, write_index_fn, "PowerWriteACValueIndex");
    LOAD(pWriteDCIdx, write_index_fn, "PowerWriteDCValueIndex");
    LOAD(pRegister, register_fn, "PowerRegisterForEffectivePowerModeNotifications");
    LOAD(pUnregister, unregister_fn, "PowerUnregisterFromEffectivePowerModeNotifications");
    LOAD(pGetScheme, get_scheme_fn, "PowerGetActiveScheme");
#undef LOAD

    /* the same functions through the power setting api set */
    apiset = LoadLibraryA("api-ms-win-power-setting-l1-1-0.dll");
    if (!apiset) {
        printf("api-ms-win-power-setting-l1-1-0.dll: load failed\n");
    } else {
        for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
            printf("apiset power-setting: %s %s\n", names[i],
                   GetProcAddress(apiset, names[i]) ? "exported" : "missing");
    }

    if (pGetScheme) {
        rc = pGetScheme(NULL, &active);
        printf("PowerGetActiveScheme: rc=%lu scheme %s\n", rc, active ? "found" : "not found");
    }

    if (!active) {
        printf("no active scheme: scheme tests skipped\n");
    } else {
        test_read_value("PowerReadACValue", pReadAC, active);
        test_read_value("PowerReadDCValue", pReadDC, active);
        test_read_index("PowerReadACValueIndex", pReadACIdx, active);
        test_read_index("PowerReadDCValueIndex", pReadDCIdx, active);
        test_write_index("PowerWriteACValueIndex", pWriteACIdx, pReadACIdx, active);
        test_write_index("PowerWriteDCValueIndex", pWriteDCIdx, pReadDCIdx, active);
        LocalFree(active);
    }

    cb_event = CreateEventA(NULL, TRUE, FALSE, NULL);
    if (!cb_event) {
        printf("notification event: create failed\n");
    } else {
        test_register(pRegister, pUnregister);
        CloseHandle(cb_event);
    }

    printf("done\n");
    FreeLibrary(pw);
    if (apiset)
        FreeLibrary(apiset);
    return 0;
}
