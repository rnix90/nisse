/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <setupapi.h>
#include <sddl.h>
#include <devpropdef.h>

/* Each bitness has its own class and device names: both runs may share one machine */
#ifdef _WIN64
#define CLASS_GUID_TEXT "{6f1e2a10-3b7c-4d2e-9a51-3c7e210b8d60}"
#define CLASS_LAST_BYTE 0x60
#define DEV_W L"Root\\R3DRVB64\\0000"
#else
#define CLASS_GUID_TEXT "{6f1e2a10-3b7c-4d2e-9a51-3c7e210b8d61}"
#define CLASS_LAST_BYTE 0x61
#define DEV_W L"Root\\R3DRVB32\\0000"
#endif

#define CLASS_KEY "SYSTEM\\CurrentControlSet\\Control\\Class\\" CLASS_GUID_TEXT

static const GUID cls = {0x6f1e2a10, 0x3b7c, 0x4d2e, {0x9a, 0x51, 0x3c, 0x7e, 0x21, 0x0b, 0x8d, CLASS_LAST_BYTE}};

typedef BOOL (WINAPI *set_crp_w_fn)(const GUID *, DWORD, const BYTE *, DWORD, PCWSTR, PVOID);
typedef BOOL (WINAPI *set_crp_a_fn)(const GUID *, DWORD, const BYTE *, DWORD, PCSTR, PVOID);
typedef BOOL (WINAPI *get_crp_w_fn)(const GUID *, DWORD, PDWORD, PBYTE, DWORD, PDWORD, PCWSTR, PVOID);
typedef BOOL (WINAPI *get_crp_a_fn)(const GUID *, DWORD, PDWORD, PBYTE, DWORD, PDWORD, PCSTR, PVOID);
typedef BOOL (WINAPI *get_dipk_fn)(HDEVINFO, PSP_DEVICE_INTERFACE_DATA, DEVPROPKEY *, DWORD, DWORD *, DWORD);
typedef BOOL (WINAPI *set_dipi_fn)(HDEVINFO, PSP_DEVICE_INTERFACE_DATA, const DEVPROPKEY *, DEVPROPTYPE,
                                   const BYTE *, DWORD, DWORD);

static set_crp_w_fn p_set_w;
static set_crp_a_fn p_set_a;
static get_crp_w_fn p_get_w;
static get_crp_a_fn p_get_a;
static get_dipk_fn p_get_dipk;
static set_dipi_fn p_set_dipi;

static BOOL load_functions(void)
{
    HMODULE lib = LoadLibraryA("setupapi.dll");

    if (!lib) return FALSE;
    p_set_w = (set_crp_w_fn)GetProcAddress(lib, "SetupDiSetClassRegistryPropertyW");
    p_set_a = (set_crp_a_fn)GetProcAddress(lib, "SetupDiSetClassRegistryPropertyA");
    p_get_w = (get_crp_w_fn)GetProcAddress(lib, "SetupDiGetClassRegistryPropertyW");
    p_get_a = (get_crp_a_fn)GetProcAddress(lib, "SetupDiGetClassRegistryPropertyA");
    p_get_dipk = (get_dipk_fn)GetProcAddress(lib, "SetupDiGetDeviceInterfacePropertyKeys");
    p_set_dipi = (set_dipi_fn)GetProcAddress(lib, "SetupDiSetDeviceInterfacePropertyW");
    return p_set_w && p_set_a && p_get_w && p_get_a && p_get_dipk && p_set_dipi;
}

/* Print the strings of a multi-string value, then how the data ends */
static void show_strings_w(const WCHAR *data, DWORD bytes)
{
    DWORD units = bytes / sizeof(WCHAR), pos = 0;

    printf("  strings:");
    while (pos < units && data[pos])
    {
        printf(" [%ls]", data + pos);
        pos += (DWORD)wcslen(data + pos) + 1;
    }
    if (pos >= units) printf(" tail=none");
    else printf(" tail=%s", data[pos] ? "text" : "nul");
    printf(" bytes=%lu\n", bytes);
}

static void show_strings_a(const char *data, DWORD bytes)
{
    DWORD pos = 0;

    printf("  strings:");
    while (pos < bytes && data[pos])
    {
        printf(" [%s]", data + pos);
        pos += (DWORD)strlen(data + pos) + 1;
    }
    if (pos >= bytes) printf(" tail=none");
    else printf(" tail=%s", data[pos] ? "text" : "nul");
    printf(" bytes=%lu\n", bytes);
}

static void set_w(DWORD prop, const char *label, const void *data, DWORD size)
{
    BOOL ok;
    DWORD err;

    SetLastError(0xdeadbeef);
    ok = p_set_w(&cls, prop, (const BYTE *)data, size, NULL, NULL);
    err = GetLastError();
    if (ok) printf("%s: set W TRUE\n", label);
    else printf("%s: set W FALSE err=%lu\n", label, err);
}

static void set_a(DWORD prop, const char *label, const void *data, DWORD size)
{
    BOOL ok;
    DWORD err;

    SetLastError(0xdeadbeef);
    ok = p_set_a(&cls, prop, (const BYTE *)data, size, NULL, NULL);
    err = GetLastError();
    if (ok) printf("%s: set A TRUE\n", label);
    else printf("%s: set A FALSE err=%lu\n", label, err);
}

/* Read a text value through the W function and print its strings */
static void get_w_text(DWORD prop, const char *label, DWORD size, BOOL no_buffer)
{
    WCHAR buf[128];
    DWORD type = 0, req = 0xdeadbeef, err;
    BOOL ok;

    memset(buf, 0, sizeof(buf));
    SetLastError(0xdeadbeef);
    ok = p_get_w(&cls, prop, &type, no_buffer ? NULL : (BYTE *)buf, size, &req, NULL, NULL);
    err = GetLastError();
    if (ok)
    {
        printf("%s: get W TRUE type=%lu required=%lu\n", label, type, req);
        show_strings_w(buf, req);
    }
    else printf("%s: get W FALSE err=%lu required=%lu\n", label, err, req);
}

/* Read a text value through the A function and print its strings */
static void get_a_text(DWORD prop, const char *label, DWORD size)
{
    char buf[256];
    DWORD type = 0, req = 0xdeadbeef, err;
    BOOL ok;

    memset(buf, 0, sizeof(buf));
    SetLastError(0xdeadbeef);
    ok = p_get_a(&cls, prop, &type, (BYTE *)buf, size, &req, NULL, NULL);
    err = GetLastError();
    if (ok)
    {
        printf("%s: get A TRUE type=%lu required=%lu\n", label, type, req);
        show_strings_a(buf, req);
    }
    else printf("%s: get A FALSE err=%lu required=%lu\n", label, err, req);
}

static void get_w_binary(DWORD prop, const char *label)
{
    BYTE buf[256];
    DWORD type = 0, req = 0xdeadbeef, err;
    BOOL ok;

    memset(buf, 0, sizeof(buf));
    SetLastError(0xdeadbeef);
    ok = p_get_w(&cls, prop, &type, buf, sizeof(buf), &req, NULL, NULL);
    err = GetLastError();
    if (ok) printf("%s: get W TRUE type=%lu required=%lu\n", label, type, req);
    else printf("%s: get W FALSE err=%lu required=%lu\n", label, err, req);
}

static void show_key(const DEVPROPKEY *k)
{
    printf("{%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x} pid %lu",
           k->fmtid.Data1, k->fmtid.Data2, k->fmtid.Data3, k->fmtid.Data4[0], k->fmtid.Data4[1],
           k->fmtid.Data4[2], k->fmtid.Data4[3], k->fmtid.Data4[4], k->fmtid.Data4[5],
           k->fmtid.Data4[6], k->fmtid.Data4[7], k->pid);
}

static void test_multi_a(void)
{
    /* ANSI multi-string: two strings and the final NUL */
    static const char ansi[7] = {'a', 'b', 0, 'c', 'd', 0, 0};

    set_a(17, "A multi-sz ab,cd", ansi, sizeof(ansi));
    get_w_text(17, "A multi-sz ab,cd", 256, FALSE);
    get_a_text(17, "A multi-sz ab,cd", 256);
    set_w(17, "delete UpperFilters", NULL, 0);
}

static void test_multi_w_short(void)
{
    static const WCHAR one[] = L"a";
    static const WCHAR empty[] = L"";
    static const WCHAR x_nul[] = L"x";

    /* Length without the terminators, as a caller may pass it */
    set_w(17, "W multi-sz a, size 2", one, 2);
    get_w_text(17, "W multi-sz a, size 2", 256, FALSE);
    set_w(17, "delete UpperFilters", NULL, 0);

    set_w(17, "W multi-sz empty string, size 2", empty, 2);
    get_w_text(17, "W multi-sz empty string, size 2", 256, FALSE);
    set_w(17, "delete UpperFilters", NULL, 0);

    /* One string and its NUL, no second NUL */
    set_w(17, "W multi-sz x, size 4", x_nul, sizeof(x_nul));
    get_w_text(17, "W multi-sz x, size 4", 256, FALSE);
    set_w(17, "delete UpperFilters", NULL, 0);

    {
        static const char two_nul[2] = {0, 0};
        set_a(17, "A multi-sz two NULs, size 2", two_nul, 2);
        get_w_text(17, "A multi-sz two NULs, size 2", 256, FALSE);
        set_w(17, "delete UpperFilters", NULL, 0);
    }
}

static void test_security(void)
{
    PSECURITY_DESCRIPTOR sd = NULL;
    ULONG sd_len = 0;
    static const WCHAR empty[] = L"";
    DWORD dword_zero[1] = {0};

    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:(A;;GA;;;WD)", SDDL_REVISION_1, &sd, &sd_len))
    {
        printf("SDDL conversion failed in the test, err=%lu\n", GetLastError());
        return;
    }
    set_w(23, "Security, valid binary SD", sd, sd_len);
    get_w_binary(23, "Security, valid binary SD");
    set_w(23, "Security, NULL buffer", NULL, 0);
    LocalFree(sd);

    set_w(24, "SecuritySDS, empty string", empty, sizeof(WCHAR));
    get_w_text(24, "SecuritySDS after empty string", 256, FALSE);
    get_w_binary(23, "Security after empty SecuritySDS");

    set_w(24, "SecuritySDS, DWORD zero", dword_zero, sizeof(dword_zero));
    get_w_text(24, "SecuritySDS after DWORD zero", 256, FALSE);
    set_w(24, "SecuritySDS, NULL buffer", NULL, 0);
}

static void test_missing(void)
{
    set_w(17, "delete UpperFilters", NULL, 0);
    get_w_text(17, "UpperFilters missing, buffer 256", 256, FALSE);
    get_w_text(17, "UpperFilters missing, no buffer", 0, TRUE);
    get_a_text(17, "UpperFilters missing, buffer 256", 256);
}

static void show_keys(const char *label, HDEVINFO set, SP_DEVICE_INTERFACE_DATA *iface, DWORD count)
{
    DEVPROPKEY keys[8];
    DWORD req = 0xdeadbeef, i, err;
    BOOL ok;

    memset(keys, 0, sizeof(keys));
    SetLastError(0xdeadbeef);
    ok = p_get_dipk(set, iface, keys, count, &req, 0);
    err = GetLastError();
    if (!ok)
    {
        printf("%s, count %lu: FALSE err=%lu required=%lu\n", label, count, err, req);
        return;
    }
    printf("%s, count %lu: TRUE required=%lu\n", label, count, req);
    for (i = 0; i < req && i < count; i++)
    {
        printf("  key %lu: ", i);
        show_key(&keys[i]);
        printf("\n");
    }
}

static void test_keys(void)
{
    HDEVINFO set;
    SP_DEVINFO_DATA dev;
    SP_DEVICE_INTERFACE_DATA iface;
    DEVPROPKEY custom;
    DWORD value = 42;

    set = SetupDiCreateDeviceInfoList(&cls, NULL);
    if (set == INVALID_HANDLE_VALUE)
    {
        printf("SetupDiCreateDeviceInfoList failed, err=%lu\n", GetLastError());
        return;
    }
    memset(&dev, 0, sizeof(dev));
    dev.cbSize = sizeof(dev);
    if (!SetupDiCreateDeviceInfoW(set, DEV_W, &cls, NULL, NULL, 0, &dev))
    {
        printf("SetupDiCreateDeviceInfoW failed, err=%lu\n", GetLastError());
        SetupDiDestroyDeviceInfoList(set);
        return;
    }
    memset(&iface, 0, sizeof(iface));
    iface.cbSize = sizeof(iface);
    if (!SetupDiCreateDeviceInterfaceW(set, &dev, &cls, NULL, 0, &iface))
    {
        printf("SetupDiCreateDeviceInterfaceW failed, err=%lu\n", GetLastError());
        SetupDiDestroyDeviceInfoList(set);
        return;
    }

    show_keys("defaults", set, &iface, 3);
    show_keys("defaults", set, &iface, 4);
    show_keys("defaults", set, &iface, 5);

    memset(&custom, 0, sizeof(custom));
    custom.fmtid.Data1 = 0x5a1c2b3d;
    custom.fmtid.Data2 = 0x1111;
    custom.fmtid.Data3 = 0x2222;
    custom.pid = 7;
    {
        BOOL ok;
        SetLastError(0xdeadbeef);
        ok = p_set_dipi(set, &iface, &custom, DEVPROP_TYPE_UINT32, (const BYTE *)&value, sizeof(value), 0);
        printf("custom property set: %s err=%lu\n", ok ? "TRUE" : "FALSE", GetLastError());
    }

    show_keys("custom", set, &iface, 4);
    show_keys("custom", set, &iface, 5);
    show_keys("custom", set, &iface, 6);
    show_keys("custom", set, &iface, 7);

    SetupDiRemoveDevice(set, &dev);
    SetupDiDestroyDeviceInfoList(set);
}

/* Remove the test class key with its values; it has no subkeys */
static void clean_class_key(void)
{
    RegDeleteKeyA(HKEY_LOCAL_MACHINE, CLASS_KEY);
}

int main(void)
{
    HKEY key;
    LONG ret;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (!load_functions())
    {
        printf("setupapi functions not found\n");
        return 0;
    }
    /* Start from a class key with no values left by an earlier run */
    clean_class_key();
    ret = RegCreateKeyExA(HKEY_LOCAL_MACHINE, CLASS_KEY, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &key, NULL);
    if (ret)
    {
        printf("class key create failed, err=%ld\n", ret);
        return 0;
    }
    RegCloseKey(key);

    test_multi_a();
    test_multi_w_short();
    test_security();
    test_missing();
    test_keys();

    clean_class_key();
    ret = RegDeleteKeyA(HKEY_LOCAL_MACHINE, CLASS_KEY);
    printf("class key delete: %s\n", ret ? "failed" : "done");
    return 0;
}
