/* SPDX-License-Identifier: LGPL-2.1-or-later */

#define _WIN32_WINNT 0x0A00
#include <stdio.h>
#include <windows.h>
#include <initguid.h>
#include <setupapi.h>
#include <devguid.h>
#include <devpkey.h>

#ifndef SPDRP_BASE_CONTAINERID
#define SPDRP_BASE_CONTAINERID 0x24
#endif
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif

/* A class GUID that is not installed on any computer. */
static const GUID missing_class = {0x8f3c1a2e, 0x5b7d, 0x4e91, {0x9a, 0x60, 0x2c, 0x4d, 0x6e, 0x8f, 0x1b, 0x03}};
static const WCHAR container_str[] = L"{8f3c1a2e-5b7d-4e91-9a60-2c4d6e8f1b03}";
typedef BOOL (WINAPI *set_device_property_func)(HDEVINFO, PSP_DEVINFO_DATA, const DEVPROPKEY *, DEVPROPTYPE,
                                                const BYTE *, DWORD, DWORD);
static set_device_property_func pSetupDiSetDevicePropertyW;

static const BYTE odd_buf[3] = {'a', 0, 'b'};

static void report(const char *name, const char *what, BOOL done, DWORD err)
{
    if (done)
        printf("%s: %s: succeeded\n", name, what);
    else
        printf("%s: %s: failed with error %lu\n", name, what, (unsigned long)err);
}

int main(void)
{
    HDEVINFO set1, set2;
    SP_DEVINFO_DATA dev1 = {sizeof(dev1)}, dev2 = {sizeof(dev2)};
    DEVPROPKEY key;
    DWORD type = 0, size = 0, value = 0x1234, err;
    BYTE buf[80];
    WCHAR class_buf[1];
    WCHAR desc_buf[200];
    BOOL ret;
    HKEY hkey;

    setvbuf(stdout, NULL, _IONBF, 0);

    pSetupDiSetDevicePropertyW = (set_device_property_func)GetProcAddress(LoadLibraryA("setupapi.dll"),
                                                                          "SetupDiSetDevicePropertyW");
    if (!pSetupDiSetDevicePropertyW)
    {
        printf("SetupDiSetDevicePropertyW: not exported\n");
        return 1;
    }

    set1 = SetupDiCreateDeviceInfoList(NULL, NULL);
    set2 = SetupDiCreateDeviceInfoList(NULL, NULL);
    if (set1 == INVALID_HANDLE_VALUE || set2 == INVALID_HANDLE_VALUE)
    {
        printf("SetupDiCreateDeviceInfoList: failed\n");
        return 1;
    }
    if (!SetupDiCreateDeviceInfoW(set1, L"display", &GUID_DEVCLASS_DISPLAY, NULL, NULL, DICD_GENERATE_ID, &dev1) ||
        !SetupDiCreateDeviceInfoW(set2, L"display", &GUID_DEVCLASS_DISPLAY, NULL, NULL, DICD_GENERATE_ID, &dev2))
    {
        printf("SetupDiCreateDeviceInfoW: failed\n");
        return 1;
    }

    /* Registry properties on the first device. */
    SetLastError(0xdeadbeef);
    ret = SetupDiGetDeviceRegistryPropertyW(set1, &dev1, SPDRP_DEVICEDESC, &type, buf, sizeof(buf), &size);
    err = GetLastError();
    report("SetupDiGetDeviceRegistryPropertyW", "DEVICEDESC on a new device", ret, err);

    SetLastError(0xdeadbeef);
    ret = SetupDiSetDeviceRegistryPropertyW(set1, &dev1, SPDRP_DEVICEDESC, NULL, 0);
    err = GetLastError();
    report("SetupDiSetDeviceRegistryPropertyW", "DEVICEDESC NULL size 0, value absent", ret, err);

    SetLastError(0xdeadbeef);
    ret = SetupDiSetDeviceRegistryPropertyW(set1, &dev1, SPDRP_CAPABILITIES, (BYTE *)&value, sizeof(value));
    err = GetLastError();
    report("SetupDiSetDeviceRegistryPropertyW", "CAPABILITIES REG_DWORD", ret, err);

    SetLastError(0xdeadbeef);
    ret = SetupDiSetDeviceRegistryPropertyW(set1, &dev1, SPDRP_UI_NUMBER, (BYTE *)&value, sizeof(value));
    err = GetLastError();
    report("SetupDiSetDeviceRegistryPropertyW", "UI_NUMBER REG_DWORD", ret, err);

    SetLastError(0xdeadbeef);
    ret = SetupDiSetDeviceRegistryPropertyW(set1, &dev1, SPDRP_BASE_CONTAINERID, (const BYTE *)container_str,
                                            sizeof(container_str));
    err = GetLastError();
    report("SetupDiSetDeviceRegistryPropertyW", "BASE_CONTAINERID REG_SZ", ret, err);

    SetLastError(0xdeadbeef);
    ret = SetupDiSetDeviceRegistryPropertyW(set1, &dev1, SPDRP_DEVICEDESC, odd_buf, sizeof(odd_buf));
    err = GetLastError();
    report("SetupDiSetDeviceRegistryPropertyW", "DEVICEDESC REG_SZ with odd size 3", ret, err);

    /* Device properties on the second device. */
    key.fmtid = DEVPKEY_Device_DeviceDesc.fmtid;
    key.pid = 2 + SPDRP_DEVICEDESC;
    SetLastError(0xdeadbeef);
    ret = pSetupDiSetDevicePropertyW(set2, &dev2, &key, DEVPROP_TYPE_STRING, odd_buf, sizeof(odd_buf), 0);
    err = GetLastError();
    report("SetupDiSetDevicePropertyW", "DeviceDesc STRING with odd size 3", ret, err);

    key.pid = 2 + SPDRP_CONFIGFLAGS;
    SetLastError(0xdeadbeef);
    ret = pSetupDiSetDevicePropertyW(set2, &dev2, &key, DEVPROP_TYPE_INT32, (BYTE *)&value, sizeof(value), 0);
    err = GetLastError();
    report("SetupDiSetDevicePropertyW", "ConfigFlags with type INT32", ret, err);

    SetLastError(0xdeadbeef);
    ret = pSetupDiSetDevicePropertyW(set2, &dev2, &key, DEVPROP_TYPE_UINT32, (BYTE *)&value, 2, 0);
    err = GetLastError();
    report("SetupDiSetDevicePropertyW", "ConfigFlags UINT32 with size 2", ret, err);
    if (ret)
    {
        SetLastError(0xdeadbeef);
        ret = SetupDiGetDeviceRegistryPropertyW(set2, &dev2, SPDRP_CONFIGFLAGS, &type, buf, sizeof(buf), &size);
        err = GetLastError();
        if (ret)
            printf("SetupDiGetDeviceRegistryPropertyW: ConfigFlags after size 2 set: type %lu, size %lu\n",
                   (unsigned long)type, (unsigned long)size);
        else
            report("SetupDiGetDeviceRegistryPropertyW", "ConfigFlags after size 2 set", ret, err);
    }

    key.pid = 2 + SPDRP_DEVICEDESC;
    SetLastError(0xdeadbeef);
    ret = pSetupDiSetDevicePropertyW(set2, &dev2, &key, DEVPROP_TYPE_EMPTY, NULL, 0, 0);
    err = GetLastError();
    report("SetupDiSetDevicePropertyW", "DeviceDesc EMPTY, value absent", ret, err);

    key.pid = 2 + SPDRP_LOCATION_INFORMATION;
    SetLastError(0xdeadbeef);
    ret = pSetupDiSetDevicePropertyW(set2, &dev2, &key, DEVPROP_TYPE_NULL, NULL, 0, 0);
    err = GetLastError();
    report("SetupDiSetDevicePropertyW", "LocationInformation NULL, value absent", ret, err);

    key.pid = 2 + SPDRP_CAPABILITIES;
    SetLastError(0xdeadbeef);
    ret = pSetupDiSetDevicePropertyW(set2, &dev2, &key, DEVPROP_TYPE_INT32, (BYTE *)&value, sizeof(value), 0);
    err = GetLastError();
    report("SetupDiSetDevicePropertyW", "Capabilities INT32", ret, err);

    key.pid = 2 + SPDRP_CLASSGUID;
    SetLastError(0xdeadbeef);
    ret = pSetupDiSetDevicePropertyW(set2, &dev2, &key, DEVPROP_TYPE_GUID, (const BYTE *)&missing_class, 8, 0);
    err = GetLastError();
    report("SetupDiSetDevicePropertyW", "ClassGUID GUID with size 8", ret, err);

    /* Class lookups, no device. */
    SetLastError(0xdeadbeef);
    hkey = SetupDiOpenClassRegKeyExW(&missing_class, KEY_READ, DIOCR_INTERFACE, NULL, NULL);
    err = GetLastError();
    report("SetupDiOpenClassRegKeyExW", "missing class, DIOCR_INTERFACE", hkey != INVALID_HANDLE_VALUE, err);

    SetLastError(0xdeadbeef);
    hkey = SetupDiOpenClassRegKeyExW(&missing_class, KEY_READ, DIOCR_INSTALLER, NULL, NULL);
    err = GetLastError();
    report("SetupDiOpenClassRegKeyExW", "missing class, DIOCR_INSTALLER", hkey != INVALID_HANDLE_VALUE, err);

    SetLastError(0xdeadbeef);
    hkey = SetupDiOpenClassRegKeyExW(&missing_class, KEY_READ, DIOCR_INSTALLER | DIOCR_INTERFACE, NULL, NULL);
    err = GetLastError();
    report("SetupDiOpenClassRegKeyExW", "missing class, DIOCR_INSTALLER | DIOCR_INTERFACE",
           hkey != INVALID_HANDLE_VALUE, err);

    SetLastError(0xdeadbeef);
    ret = SetupDiGetClassDescriptionExW(&GUID_DEVCLASS_DISPLAY, class_buf, ARRAY_SIZE(class_buf), NULL, NULL, NULL);
    err = GetLastError();
    report("SetupDiGetClassDescriptionExW", "DISPLAY class, buffer of one character", ret, err);

    SetLastError(0xdeadbeef);
    ret = SetupDiGetClassDescriptionExW(&missing_class, desc_buf, ARRAY_SIZE(desc_buf), NULL, NULL, NULL);
    err = GetLastError();
    report("SetupDiGetClassDescriptionExW", "missing class", ret, err);

    SetupDiDestroyDeviceInfoList(set1);
    SetupDiDestroyDeviceInfoList(set2);
    return 0;
}
