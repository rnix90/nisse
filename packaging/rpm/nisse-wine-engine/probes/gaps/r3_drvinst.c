/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <setupapi.h>
#include <devpropdef.h>
#include <wchar.h>

/* Each bitness has its own names: both runs may share one machine */
#ifdef _WIN64
#define CLASS_GUID_TEXT "{6f1e2a10-3b7c-4d2e-9a51-3c7e210b8d44}"
#define CLASS_LAST_BYTE 0x44
#define HW1 "Root\\R3DRVINST64"
#define HW2 "Root\\R3DRVINST64B"
#define HWCOMPAT "Root\\R3DRVCOMPAT64"
#define HW1_W L"Root\\R3DRVINST64"
#define HW2_W L"Root\\R3DRVINST64B"
#define DEV1_W L"Root\\R3DRVINST64\\0000"
#define DEV2_W L"Root\\R3DRVINST64B\\0000"
#define ENUM1 "SYSTEM\\CurrentControlSet\\Enum\\ROOT\\R3DRVINST64"
#define ENUM2 "SYSTEM\\CurrentControlSet\\Enum\\ROOT\\R3DRVINST64B"
#define ENUM3 "SYSTEM\\CurrentControlSet\\Enum\\ROOT\\R3DRVINSTNOTREG"
#define DEV3_W L"Root\\R3DRVINSTNOTREG\\0000"
#define INF_NAME "r3drvinst64_gap.inf"
#else
#define CLASS_GUID_TEXT "{6f1e2a10-3b7c-4d2e-9a51-3c7e210b8d45}"
#define CLASS_LAST_BYTE 0x45
#define HW1 "Root\\R3DRVINST32"
#define HW2 "Root\\R3DRVINST32B"
#define HWCOMPAT "Root\\R3DRVCOMPAT32"
#define HW1_W L"Root\\R3DRVINST32"
#define HW2_W L"Root\\R3DRVINST32B"
#define DEV1_W L"Root\\R3DRVINST32\\0000"
#define DEV2_W L"Root\\R3DRVINST32B\\0000"
#define ENUM1 "SYSTEM\\CurrentControlSet\\Enum\\ROOT\\R3DRVINST32"
#define ENUM2 "SYSTEM\\CurrentControlSet\\Enum\\ROOT\\R3DRVINST32B"
#define ENUM3 "SYSTEM\\CurrentControlSet\\Enum\\ROOT\\R3DRVINSTNOTREG"
#define DEV3_W L"Root\\R3DRVINSTNOTREG\\0000"
#define INF_NAME "r3drvinst32_gap.inf"
#endif

#define DRV_ONE      "Gap test driver one"
#define DRV_TWO      "Gap test driver two"
#define DRV_PROVIDER "Gap test provider"
#define DRV_MFG      "Gap test manufacturer"

#define PBUF 256
#define DBUF (sizeof(SP_DRVINFO_DATA_W) + 256)
#define SENT_RANK  0x11111111
#define SENT_FLAGS 0x22222222
#define SENT_PRIV  0x33333333
#define SENT_RES   0x44444444

static const GUID test_class = {0x6f1e2a10, 0x3b7c, 0x4d2e, {0x9a, 0x51, 0x3c, 0x7e, 0x21, 0x0b, 0x8d, CLASS_LAST_BYTE}};
static const GUID zero_guid = {0, 0, 0, {0, 0, 0, 0, 0, 0, 0, 0}};
static const GUID test_class_unknown = {0x6f1e2a11, 0x3b7c, 0x4d2e, {0x9a, 0x51, 0x3c, 0x7e, 0x21, 0x0b, 0x8d, 0x77}};

static const char inf_text[] =
    "[Version]\r\n"
    "Signature=\"$Chicago$\"\r\n"
    "ClassGuid=" CLASS_GUID_TEXT "\r\n"
    "Provider=%Prov%\r\n"
    "DriverVer=01/01/2000,1.0.0.1\r\n"
    "[Manufacturer]\r\n"
    "%Mfg%=Models,NTx86,NTamd64\r\n"
    "[Models.NTx86]\r\n"
    "%Desc1%=Inst1," HW1 "\r\n"
    "%Desc2%=Inst2," HW1 "," HWCOMPAT "\r\n"
    "[Models.NTamd64]\r\n"
    "%Desc1%=Inst1," HW1 "\r\n"
    "%Desc2%=Inst2," HW1 "," HWCOMPAT "\r\n"
    "[Inst1.NTx86]\r\n"
    "[Inst2.NTx86]\r\n"
    "[Inst1.NTamd64]\r\n"
    "[Inst2.NTamd64]\r\n"
    "[Strings]\r\n"
    "Prov=\"" DRV_PROVIDER "\"\r\n"
    "Mfg=\"" DRV_MFG "\"\r\n"
    "Desc1=\"" DRV_ONE "\"\r\n"
    "Desc2=\"" DRV_TWO "\"\r\n";

typedef BOOL (WINAPI *pSetupDiGetDriverInstallParamsW)(HDEVINFO, PSP_DEVINFO_DATA, PSP_DRVINFO_DATA_W, PSP_DRVINSTALL_PARAMS);
typedef BOOL (WINAPI *pSetupDiGetDriverInstallParamsA)(HDEVINFO, PSP_DEVINFO_DATA, PSP_DRVINFO_DATA_A, PSP_DRVINSTALL_PARAMS);
typedef BOOL (WINAPI *pSetupDiSetDriverInstallParamsW)(HDEVINFO, PSP_DEVINFO_DATA, PSP_DRVINFO_DATA_W, PSP_DRVINSTALL_PARAMS);
typedef BOOL (WINAPI *pSetupDiSetDriverInstallParamsA)(HDEVINFO, PSP_DEVINFO_DATA, PSP_DRVINFO_DATA_A, PSP_DRVINSTALL_PARAMS);
typedef BOOL (WINAPI *pSetupDiSetSelectedDriverW)(HDEVINFO, PSP_DEVINFO_DATA, PSP_DRVINFO_DATA_W);
typedef BOOL (WINAPI *pSetupDiSetSelectedDriverA)(HDEVINFO, PSP_DEVINFO_DATA, PSP_DRVINFO_DATA_A);
typedef BOOL (WINAPI *pSetupDiGetSelectedDriverW)(HDEVINFO, PSP_DEVINFO_DATA, PSP_DRVINFO_DATA_W);
typedef BOOL (WINAPI *pSetupDiGetSelectedDriverA)(HDEVINFO, PSP_DEVINFO_DATA, PSP_DRVINFO_DATA_A);
typedef BOOL (WINAPI *pSetupDiSetClassRegistryPropertyW)(const GUID *, DWORD, const BYTE *, DWORD, PCWSTR, PVOID);
typedef BOOL (WINAPI *pSetupDiSetClassRegistryPropertyA)(const GUID *, DWORD, const BYTE *, DWORD, PCSTR, PVOID);
typedef BOOL (WINAPI *pSetupDiGetClassRegistryPropertyW)(const GUID *, DWORD, PDWORD, PBYTE, DWORD, PDWORD, PCWSTR, PVOID);
typedef BOOL (WINAPI *pSetupDiGetClassRegistryPropertyA)(const GUID *, DWORD, PDWORD, PBYTE, DWORD, PDWORD, PCSTR, PVOID);
typedef BOOL (WINAPI *pSetupDiChangeState)(HDEVINFO, PSP_DEVINFO_DATA);
typedef BOOL (WINAPI *pSetupDiGetDeviceInterfacePropertyKeys)(HDEVINFO, PSP_DEVICE_INTERFACE_DATA, DEVPROPKEY *, DWORD, DWORD *, DWORD);

static pSetupDiGetDriverInstallParamsW p_get_dip_w;
static pSetupDiGetDriverInstallParamsA p_get_dip_a;
static pSetupDiSetDriverInstallParamsW p_set_dip_w;
static pSetupDiSetDriverInstallParamsA p_set_dip_a;
static pSetupDiSetSelectedDriverW p_set_sel_w;
static pSetupDiSetSelectedDriverA p_set_sel_a;
static pSetupDiGetSelectedDriverW p_get_sel_w;
static pSetupDiGetSelectedDriverA p_get_sel_a;
static pSetupDiSetClassRegistryPropertyW p_set_crp_w;
static pSetupDiSetClassRegistryPropertyA p_set_crp_a;
static pSetupDiGetClassRegistryPropertyW p_get_crp_w;
static pSetupDiGetClassRegistryPropertyA p_get_crp_a;
static pSetupDiChangeState p_change_state;
static pSetupDiGetDeviceInterfacePropertyKeys p_get_dipk;

static HDEVINFO set = INVALID_HANDLE_VALUE;
static SP_DEVINFO_DATA dev1, dev2;
static SP_DEVICE_INTERFACE_DATA iface;
static BOOL have_iface, have_class_key, have_setup;
static char inf_path[MAX_PATH + 64];
static const char class_key_name[] = "SYSTEM\\CurrentControlSet\\Control\\Class\\" CLASS_GUID_TEXT;

static SP_DRVINFO_DATA_W w_two, w_one, w_cls;
static SP_DRVINFO_DATA_A a_two, a_cls;
static BOOL have_two, have_one, have_cls, have_a_two, have_a_cls;

/* Return TRUE if the test list leaves this function out */
static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

static void to_ascii(const WCHAR *w, char *out, size_t n)
{
    WideCharToMultiByte(CP_ACP, 0, w, -1, out, (int)n, NULL, NULL);
}

static void load_functions(void)
{
    HMODULE m = LoadLibraryA("setupapi.dll");
    if (!m)
    {
        printf("setupapi.dll: not loaded\n");
        exit(0);
    }
#define LOAD(var, name) do { *(FARPROC *)&(var) = GetProcAddress(m, name); \
    if (!(var)) printf("%s: missing\n", name); } while (0)
    LOAD(p_get_dip_w, "SetupDiGetDriverInstallParamsW");
    LOAD(p_get_dip_a, "SetupDiGetDriverInstallParamsA");
    LOAD(p_set_dip_w, "SetupDiSetDriverInstallParamsW");
    LOAD(p_set_dip_a, "SetupDiSetDriverInstallParamsA");
    LOAD(p_set_sel_w, "SetupDiSetSelectedDriverW");
    LOAD(p_set_sel_a, "SetupDiSetSelectedDriverA");
    LOAD(p_get_sel_w, "SetupDiGetSelectedDriverW");
    LOAD(p_get_sel_a, "SetupDiGetSelectedDriverA");
    LOAD(p_set_crp_w, "SetupDiSetClassRegistryPropertyW");
    LOAD(p_set_crp_a, "SetupDiSetClassRegistryPropertyA");
    LOAD(p_get_crp_w, "SetupDiGetClassRegistryPropertyW");
    LOAD(p_get_crp_a, "SetupDiGetClassRegistryPropertyA");
    LOAD(p_change_state, "SetupDiChangeState");
    LOAD(p_get_dipk, "SetupDiGetDeviceInterfacePropertyKeys");
#undef LOAD
}

static BOOL write_inf(void)
{
    char dir[MAX_PATH];
    HANDLE file;
    DWORD written = 0;
    BOOL ok;

    if (!GetTempPathA(sizeof(dir), dir)) return FALSE;
    sprintf(inf_path, "%s%s", dir, INF_NAME);
    file = CreateFileA(inf_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    ok = WriteFile(file, inf_text, strlen(inf_text), &written, NULL);
    CloseHandle(file);
    return ok && written == strlen(inf_text);
}

/* Create the class key the way an installed class has one */
static BOOL create_class_key(void)
{
    HKEY key;
    LONG ret = RegCreateKeyExA(HKEY_LOCAL_MACHINE, class_key_name, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &key, NULL);
    if (ret != ERROR_SUCCESS) return FALSE;
    RegSetValueExA(key, NULL, 0, REG_SZ, (const BYTE *)"R3DrvInstTest", 14);
    RegSetValueExA(key, "Class", 0, REG_SZ, (const BYTE *)"R3DrvInstTest", 14);
    RegCloseKey(key);
    have_class_key = TRUE;
    return TRUE;
}

static BOOL set_driver_path(HDEVINFO s, SP_DEVINFO_DATA *d)
{
    SP_DEVINSTALL_PARAMS_W params;
    memset(&params, 0, sizeof(params));
    params.cbSize = sizeof(params);
    if (!SetupDiGetDeviceInstallParamsW(s, d, &params)) return FALSE;
    MultiByteToWideChar(CP_ACP, 0, inf_path, -1, params.DriverPath, MAX_PATH);
    params.Flags |= DI_ENUMSINGLEINF;
    return SetupDiSetDeviceInstallParamsW(s, d, &params);
}

static void set_hardware_id(HDEVINFO s, SP_DEVINFO_DATA *d, const WCHAR *id)
{
    WCHAR buf[128];
    memset(buf, 0, sizeof(buf));
    wcscpy(buf, id);
    SetupDiSetDeviceRegistryPropertyW(s, d, SPDRP_HARDWAREID, (const BYTE *)buf, (DWORD)((wcslen(id) + 2) * sizeof(WCHAR)));
}

/* Remove a device by instance id, if the registry has it */
static void remove_known(const WCHAR *id)
{
    SP_DEVINFO_DATA d;
    HDEVINFO s = SetupDiCreateDeviceInfoList(NULL, NULL);
    if (s == INVALID_HANDLE_VALUE) return;
    d.cbSize = sizeof(d);
    if (SetupDiOpenDeviceInfoW(s, id, NULL, 0, &d)) SetupDiRemoveDevice(s, &d);
    SetupDiDestroyDeviceInfoList(s);
}

/* Remove the test devices and keys, including ones left by earlier runs */
static void remove_leftovers(void)
{
    SP_DEVINFO_DATA d;
    HDEVINFO s;
    int i;
    remove_known(DEV1_W);
    remove_known(DEV2_W);
    remove_known(DEV3_W);
    for (i = 0; i < 10; i++)
    {
        s = SetupDiGetClassDevsW(&test_class, NULL, NULL, 0);
        if (s == INVALID_HANDLE_VALUE) break;
        d.cbSize = sizeof(d);
        if (!SetupDiEnumDeviceInfo(s, 0, &d))
        {
            SetupDiDestroyDeviceInfoList(s);
            break;
        }
        SetupDiRemoveDevice(s, &d);
        SetupDiDestroyDeviceInfoList(s);
    }
    RegDeleteTreeA(HKEY_LOCAL_MACHINE, ENUM1);
    RegDeleteTreeA(HKEY_LOCAL_MACHINE, ENUM2);
    RegDeleteTreeA(HKEY_LOCAL_MACHINE, ENUM3);
    RegDeleteTreeA(HKEY_LOCAL_MACHINE, class_key_name);
}

/* Find a driver by description in a list, copy it out */
static BOOL find_drv_w(HDEVINFO s, SP_DEVINFO_DATA *d, DWORD type, const char *want, SP_DRVINFO_DATA_W *out)
{
    SP_DRVINFO_DATA_W drv;
    char desc[LINE_LEN];
    DWORD i;
    for (i = 0; ; i++)
    {
        memset(&drv, 0, sizeof(drv));
        drv.cbSize = sizeof(drv);
        if (!SetupDiEnumDriverInfoW(s, d, type, i, &drv)) return FALSE;
        to_ascii(drv.Description, desc, sizeof(desc));
        if (!strcmp(desc, want))
        {
            *out = drv;
            return TRUE;
        }
    }
}

static BOOL find_drv_a(HDEVINFO s, SP_DEVINFO_DATA *d, DWORD type, const char *want, SP_DRVINFO_DATA_A *out)
{
    SP_DRVINFO_DATA_A drv;
    DWORD i;
    for (i = 0; ; i++)
    {
        memset(&drv, 0, sizeof(drv));
        drv.cbSize = sizeof(drv);
        if (!SetupDiEnumDriverInfoA(s, d, type, i, &drv)) return FALSE;
        if (!strcmp(drv.Description, want))
        {
            *out = drv;
            return TRUE;
        }
    }
}

static BOOL setup_all(void)
{
    remove_leftovers();
    if (!create_class_key() || !write_inf()) return FALSE;

    set = SetupDiCreateDeviceInfoList(&test_class, NULL);
    if (set == INVALID_HANDLE_VALUE) return FALSE;
    dev1.cbSize = sizeof(dev1);
    dev2.cbSize = sizeof(dev2);
    if (!SetupDiCreateDeviceInfoW(set, DEV1_W, &test_class, NULL, NULL, 0, &dev1)) return FALSE;
    if (!SetupDiCreateDeviceInfoW(set, DEV2_W, &test_class, NULL, NULL, 0, &dev2)) return FALSE;
    set_hardware_id(set, &dev1, HW1_W);
    set_hardware_id(set, &dev2, HW2_W);
    if (!SetupDiRegisterDeviceInfo(set, &dev1, 0, NULL, NULL, NULL)) return FALSE;
    if (!SetupDiRegisterDeviceInfo(set, &dev2, 0, NULL, NULL, NULL)) return FALSE;

    set_driver_path(set, &dev1);
    SetupDiBuildDriverInfoList(set, &dev1, SPDIT_COMPATDRIVER);
    set_driver_path(set, &dev2);
    SetupDiBuildDriverInfoList(set, &dev2, SPDIT_COMPATDRIVER);
    set_driver_path(set, NULL);
    SetupDiBuildDriverInfoList(set, NULL, SPDIT_CLASSDRIVER);

    have_two = find_drv_w(set, &dev1, SPDIT_COMPATDRIVER, DRV_TWO, &w_two);
    have_one = find_drv_w(set, &dev1, SPDIT_COMPATDRIVER, DRV_ONE, &w_one);
    have_cls = find_drv_w(set, NULL, SPDIT_CLASSDRIVER, DRV_TWO, &w_cls);
    have_a_two = find_drv_a(set, &dev1, SPDIT_COMPATDRIVER, DRV_TWO, &a_two);
    have_a_cls = find_drv_a(set, NULL, SPDIT_CLASSDRIVER, DRV_TWO, &a_cls);

    iface.cbSize = sizeof(iface);
    if (!SetupDiCreateDeviceInterfaceW(set, &dev1, &test_class, NULL, 0, &iface)) return FALSE;
    have_iface = TRUE;
    return TRUE;
}

static void cleanup_all(void)
{
    HKEY k;
    BOOL left;
    if (have_iface) SetupDiRemoveDeviceInterface(set, &iface);
    if (set != INVALID_HANDLE_VALUE)
    {
        SetupDiRemoveDevice(set, &dev1);
        SetupDiRemoveDevice(set, &dev2);
        SetupDiDestroyDeviceInfoList(set);
    }
    remove_leftovers();
    if (inf_path[0]) DeleteFileA(inf_path);
    left = RegOpenKeyExA(HKEY_LOCAL_MACHINE, class_key_name, 0, KEY_READ, &k) == ERROR_SUCCESS;
    if (left) RegCloseKey(k);
}

/* ---- driver install parameters ---- */

#define WDRV_TWO  L"Gap test driver two"
#define WDRV_THREE L"Gap test driver three"
#define WPROV     L"Gap test provider"
#define WMFG      L"Gap test manufacturer"

static void show_set(const char *fn, const char *what, BOOL ret, DWORD err)
{
    if (ret) printf("%s: %s: TRUE\n", fn, what);
    else printf("%s: %s: FALSE err=%lu\n", fn, what, err);
}

static void prep_params(unsigned char *pbuf, DWORD cb)
{
    SP_DRVINSTALL_PARAMS *p = (SP_DRVINSTALL_PARAMS *)pbuf;
    memset(pbuf, 0, PBUF);
    p->cbSize = cb;
    p->Rank = SENT_RANK;
    p->Flags = SENT_FLAGS;
    p->PrivateData = SENT_PRIV;
    p->Reserved = SENT_RES;
}

static int params_unchanged(const unsigned char *pbuf)
{
    const SP_DRVINSTALL_PARAMS *p = (const SP_DRVINSTALL_PARAMS *)pbuf;
    return p->Rank == SENT_RANK && p->Flags == SENT_FLAGS && p->PrivateData == SENT_PRIV && p->Reserved == SENT_RES;
}

static void show_params(const char *fn, const char *what, BOOL ret, DWORD err, const unsigned char *pbuf)
{
    const SP_DRVINSTALL_PARAMS *p = (const SP_DRVINSTALL_PARAMS *)pbuf;
    if (ret)
        printf("%s: %s: TRUE rank=%08lx flags=%08lx priv=%llu res=%08lx\n", fn, what, p->Rank, p->Flags,
               (unsigned long long)p->PrivateData, p->Reserved);
    else if (params_unchanged(pbuf))
        printf("%s: %s: FALSE err=%lu, output unchanged\n", fn, what, err);
    else
        printf("%s: %s: FALSE err=%lu, output rank=%08lx flags=%08lx priv=%llu res=%08lx\n", fn, what, err,
               p->Rank, p->Flags, (unsigned long long)p->PrivateData, p->Reserved);
}

static void drv_set_w(unsigned char *dbuf, const SP_DRVINFO_DATA_W *src, DWORD cb)
{
    SP_DRVINFO_DATA_W *drv = (SP_DRVINFO_DATA_W *)dbuf;
    memset(dbuf, 0, DBUF);
    if (src) memcpy(dbuf, src, sizeof(*src));
    drv->cbSize = cb;
}

static void drv_set_a(unsigned char *dbuf, const SP_DRVINFO_DATA_A *src, DWORD cb)
{
    SP_DRVINFO_DATA_A *drv = (SP_DRVINFO_DATA_A *)dbuf;
    memset(dbuf, 0, DBUF);
    if (src) memcpy(dbuf, src, sizeof(*src));
    drv->cbSize = cb;
}

static void show_drv_w(const char *fn, const char *what, BOOL ret, DWORD err, const unsigned char *dbuf)
{
    const SP_DRVINFO_DATA_W *drv = (const SP_DRVINFO_DATA_W *)dbuf;
    char desc[LINE_LEN], mfg[LINE_LEN], prov[LINE_LEN];
    to_ascii(drv->Description, desc, sizeof(desc));
    to_ascii(drv->MfgName, mfg, sizeof(mfg));
    to_ascii(drv->ProviderName, prov, sizeof(prov));
    if (ret)
        printf("%s: %s: TRUE type=%lu desc=%s mfg=%s prov=%s\n", fn, what, drv->DriverType, desc, mfg, prov);
    else
        printf("%s: %s: FALSE err=%lu desc=%s\n", fn, what, err, desc);
}

static void show_drv_a(const char *fn, const char *what, BOOL ret, DWORD err, const unsigned char *dbuf)
{
    const SP_DRVINFO_DATA_A *drv = (const SP_DRVINFO_DATA_A *)dbuf;
    if (ret)
        printf("%s: %s: TRUE type=%lu desc=%s mfg=%s prov=%s\n", fn, what, drv->DriverType,
               drv->Description, drv->MfgName, drv->ProviderName);
    else
        printf("%s: %s: FALSE err=%lu desc=%s\n", fn, what, err, drv->Description);
}

/* Get the install parameters without printing */
static BOOL get_dip_w(HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_W *src, DWORD drv_cb, DWORD par_cb,
                      unsigned char *pbuf, DWORD *err)
{
    unsigned char dbuf[DBUF];
    BOOL ret;
    drv_set_w(dbuf, src, drv_cb);
    prep_params(pbuf, par_cb);
    SetLastError(0xdeadbeef);
    ret = p_get_dip_w(s, d, (SP_DRVINFO_DATA_W *)dbuf, (SP_DRVINSTALL_PARAMS *)pbuf);
    *err = GetLastError();
    return ret;
}

static BOOL get_dip_a(HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_A *src, DWORD drv_cb, DWORD par_cb,
                      unsigned char *pbuf, DWORD *err)
{
    unsigned char dbuf[DBUF];
    BOOL ret;
    drv_set_a(dbuf, src, drv_cb);
    prep_params(pbuf, par_cb);
    SetLastError(0xdeadbeef);
    ret = p_get_dip_a(s, d, (SP_DRVINFO_DATA_A *)dbuf, (SP_DRVINSTALL_PARAMS *)pbuf);
    *err = GetLastError();
    return ret;
}

static BOOL set_dip_w(HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_W *src, DWORD drv_cb, DWORD par_cb,
                      DWORD rank, DWORD flags, DWORD_PTR priv, DWORD res, DWORD *err)
{
    unsigned char dbuf[DBUF], pbuf[PBUF];
    SP_DRVINSTALL_PARAMS *p = (SP_DRVINSTALL_PARAMS *)pbuf;
    BOOL ret;
    drv_set_w(dbuf, src, drv_cb);
    memset(pbuf, 0, PBUF);
    p->cbSize = par_cb;
    p->Rank = rank;
    p->Flags = flags;
    p->PrivateData = priv;
    p->Reserved = res;
    SetLastError(0xdeadbeef);
    ret = p_set_dip_w(s, d, (SP_DRVINFO_DATA_W *)dbuf, p);
    *err = GetLastError();
    return ret;
}

static BOOL set_dip_a(HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_A *src, DWORD drv_cb, DWORD par_cb,
                      DWORD rank, DWORD flags, DWORD_PTR priv, DWORD res, DWORD *err)
{
    unsigned char dbuf[DBUF], pbuf[PBUF];
    SP_DRVINSTALL_PARAMS *p = (SP_DRVINSTALL_PARAMS *)pbuf;
    BOOL ret;
    drv_set_a(dbuf, src, drv_cb);
    memset(pbuf, 0, PBUF);
    p->cbSize = par_cb;
    p->Rank = rank;
    p->Flags = flags;
    p->PrivateData = priv;
    p->Reserved = res;
    SetLastError(0xdeadbeef);
    ret = p_set_dip_a(s, d, (SP_DRVINFO_DATA_A *)dbuf, p);
    *err = GetLastError();
    return ret;
}

/* Read back the install parameters and print them under the setter's name */
static void readback_w(const char *setfn, const char *what, HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_W *src)
{
    unsigned char pbuf[PBUF];
    DWORD err;
    BOOL ret;
    if (!p_get_dip_w) return;
    ret = get_dip_w(s, d, src, sizeof(SP_DRVINFO_DATA_W), sizeof(SP_DRVINSTALL_PARAMS), pbuf, &err);
    show_params(setfn, what, ret, err, pbuf);
}

static void readback_a(const char *setfn, const char *what, HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_A *src)
{
    unsigned char pbuf[PBUF];
    DWORD err;
    BOOL ret;
    if (!p_get_dip_a) return;
    ret = get_dip_a(s, d, src, sizeof(SP_DRVINFO_DATA_A), sizeof(SP_DRVINSTALL_PARAMS), pbuf, &err);
    show_params(setfn, what, ret, err, pbuf);
}

static void call_get_dip_w(const char *what, HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_W *src, DWORD drv_cb, DWORD par_cb)
{
    static const char fn[] = "SetupDiGetDriverInstallParamsW";
    unsigned char pbuf[PBUF];
    DWORD err;
    BOOL ret = get_dip_w(s, d, src, drv_cb, par_cb, pbuf, &err);
    show_params(fn, what, ret, err, pbuf);
}

static void call_get_dip_a(const char *what, HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_A *src, DWORD drv_cb, DWORD par_cb)
{
    static const char fn[] = "SetupDiGetDriverInstallParamsA";
    unsigned char pbuf[PBUF];
    DWORD err;
    BOOL ret = get_dip_a(s, d, src, drv_cb, par_cb, pbuf, &err);
    show_params(fn, what, ret, err, pbuf);
}

static void test_get_dip_w(void)
{
    static const char fn[] = "SetupDiGetDriverInstallParamsW";
    static const DWORD drv_sizes[] = {0, 1, sizeof(SP_DRVINFO_DATA_V1_W) - 1, sizeof(SP_DRVINFO_DATA_V1_W),
                                      sizeof(SP_DRVINFO_DATA_V1_W) + 1, sizeof(SP_DRVINFO_DATA_W) - 1,
                                      sizeof(SP_DRVINFO_DATA_W) + 1, sizeof(SP_DRVINFO_DATA_W) + 64};
    static const DWORD par_sizes[] = {0, 1, sizeof(SP_DRVINSTALL_PARAMS) - 1, sizeof(SP_DRVINSTALL_PARAMS) + 1, 64};
    SP_DEVINFO_DATA bad;
    SP_DRVINFO_DATA_W tmp;
    char what[160];
    DWORD i;

    if (!have_two)
    {
        printf("%s: no compatible driver, not tested\n", fn);
        return;
    }
    call_get_dip_w("driver two, device one", set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS));
    call_get_dip_w("driver one, device one", set, &dev1, &w_one, sizeof(w_one), sizeof(SP_DRVINSTALL_PARAMS));
    call_get_dip_w("driver two, device two", set, &dev2, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS));
    call_get_dip_w("driver two, no device", set, NULL, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS));
    if (have_cls)
    {
        call_get_dip_w("class driver two, no device", set, NULL, &w_cls, sizeof(w_cls), sizeof(SP_DRVINSTALL_PARAMS));
        call_get_dip_w("class driver two, device one", set, &dev1, &w_cls, sizeof(w_cls), sizeof(SP_DRVINSTALL_PARAMS));
    }
    call_get_dip_w("invalid set, driver two", INVALID_HANDLE_VALUE, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS));
    bad = dev1;
    bad.cbSize = 0;
    call_get_dip_w("device one with cbSize 0", set, &bad, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS));
    tmp = w_two;
    tmp.Reserved = 0;
    call_get_dip_w("driver two with Reserved 0", set, &dev1, &tmp, sizeof(tmp), sizeof(SP_DRVINSTALL_PARAMS));
    for (i = 0; i < sizeof(drv_sizes) / sizeof(drv_sizes[0]); i++)
    {
        sprintf(what, "driver cbSize %lu", drv_sizes[i]);
        call_get_dip_w(what, set, &dev1, &w_two, drv_sizes[i], sizeof(SP_DRVINSTALL_PARAMS));
    }
    for (i = 0; i < sizeof(par_sizes) / sizeof(par_sizes[0]); i++)
    {
        sprintf(what, "params cbSize %lu", par_sizes[i]);
        call_get_dip_w(what, set, &dev1, &w_two, sizeof(w_two), par_sizes[i]);
    }
}

static void test_get_dip_a(void)
{
    static const char fn[] = "SetupDiGetDriverInstallParamsA";
    static const DWORD drv_sizes[] = {0, 1, sizeof(SP_DRVINFO_DATA_A) - 1, sizeof(SP_DRVINFO_DATA_A),
                                      sizeof(SP_DRVINFO_DATA_A) + 1};
    char what[160];
    DWORD i;

    if (!have_a_two)
    {
        printf("%s: no compatible driver, not tested\n", fn);
        return;
    }
    call_get_dip_a("driver two, device one", set, &dev1, &a_two, sizeof(a_two), sizeof(SP_DRVINSTALL_PARAMS));
    call_get_dip_a("driver two, device two", set, &dev2, &a_two, sizeof(a_two), sizeof(SP_DRVINSTALL_PARAMS));
    if (have_a_cls)
        call_get_dip_a("class driver two, no device", set, NULL, &a_cls, sizeof(a_cls), sizeof(SP_DRVINSTALL_PARAMS));
    call_get_dip_a("driver two, no device", set, NULL, &a_two, sizeof(a_two), sizeof(SP_DRVINSTALL_PARAMS));
    for (i = 0; i < sizeof(drv_sizes) / sizeof(drv_sizes[0]); i++)
    {
        sprintf(what, "driver cbSize %lu", drv_sizes[i]);
        call_get_dip_a(what, set, &dev1, &a_two, drv_sizes[i], sizeof(SP_DRVINSTALL_PARAMS));
    }
}

static void test_set_dip_w(void)
{
    static const char fn[] = "SetupDiSetDriverInstallParamsW";
    static const DWORD ranks[] = {0, 1, 0xfff, 0x1000, 0x3fff, 0x4000, 0x8000, 0xbfff, 0xc000, 0xffffffff};
    static const DWORD drv_sizes[] = {0, 1, sizeof(SP_DRVINFO_DATA_V1_W) - 1, sizeof(SP_DRVINFO_DATA_V1_W),
                                      sizeof(SP_DRVINFO_DATA_W) + 1};
    static const DWORD par_sizes[] = {0, 1, sizeof(SP_DRVINSTALL_PARAMS) - 1, sizeof(SP_DRVINSTALL_PARAMS) + 1, 64};
    unsigned char orig[PBUF], rb[PBUF];
    const SP_DRVINSTALL_PARAMS *o = (const SP_DRVINSTALL_PARAMS *)orig;
    const SP_DRVINSTALL_PARAMS *r = (const SP_DRVINSTALL_PARAMS *)rb;
    SP_DRVINFO_DATA_W tmp;
    SP_DEVINFO_DATA bad;
    BOOL ok, got;
    DWORD err, err2, i, bit;
    char what[160];
    int have_orig;

    if (!have_two)
    {
        printf("%s: no compatible driver, not tested\n", fn);
        return;
    }
    have_orig = get_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), orig, &err);

    ok = set_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0x12345678, 0, &err);
    show_set(fn, "driver two, device one, rank 1234 flags 0 priv 0x12345678", ok, err);
    readback_w(fn, "readback after that", set, &dev1, &w_two);

    for (bit = 0; bit < 32; bit++)
    {
        DWORD flags = 1u << bit;
        ok = set_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, flags, 0, 0, &err);
        got = get_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), rb, &err2);
        if (!ok || !got || r->Flags != flags)
            printf("%s: flag bit %lu: set %s, read back %s flags=%08lx\n", fn, bit, ok ? "TRUE" : "FALSE",
                   got ? "TRUE" : "FALSE", r->Flags);
    }
    for (i = 0; i < sizeof(ranks) / sizeof(ranks[0]); i++)
    {
        ok = set_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), ranks[i], 0, 0, 0, &err);
        got = get_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), rb, &err2);
        if (!ok || !got || r->Rank != ranks[i])
            printf("%s: rank %08lx: set %s, read back %s rank=%08lx\n", fn, ranks[i], ok ? "TRUE" : "FALSE",
                   got ? "TRUE" : "FALSE", r->Rank);
    }

    set_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0x12345678, 0, &err);
    for (i = 0; i < sizeof(drv_sizes) / sizeof(drv_sizes[0]); i++)
    {
        ok = set_dip_w(set, &dev1, &w_two, drv_sizes[i], sizeof(SP_DRVINSTALL_PARAMS), 999, 0, 0, 0, &err);
        sprintf(what, "driver cbSize %lu", drv_sizes[i]);
        show_set(fn, what, ok, err);
        readback_w(fn, "readback", set, &dev1, &w_two);
        set_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0x12345678, 0, &err);
    }
    for (i = 0; i < sizeof(par_sizes) / sizeof(par_sizes[0]); i++)
    {
        ok = set_dip_w(set, &dev1, &w_two, sizeof(w_two), par_sizes[i], 999, 0, 0, 0, &err);
        sprintf(what, "params cbSize %lu", par_sizes[i]);
        show_set(fn, what, ok, err);
        readback_w(fn, "readback", set, &dev1, &w_two);
        set_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0x12345678, 0, &err);
    }

    if (have_cls)
    {
        ok = set_dip_w(set, NULL, &w_cls, sizeof(w_cls), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0x12345678, 0, &err);
        show_set(fn, "class driver two, no device", ok, err);
        readback_w(fn, "class driver two readback", set, NULL, &w_cls);
    }
    ok = set_dip_w(set, &dev2, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0, 0, &err);
    show_set(fn, "driver two, device two", ok, err);
    ok = set_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0, 0x55, &err);
    show_set(fn, "driver two, device one, Reserved 0x55", ok, err);
    readback_w(fn, "readback", set, &dev1, &w_two);
    tmp = w_two;
    tmp.Reserved = 0;
    ok = set_dip_w(set, &dev1, &tmp, sizeof(tmp), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0, 0, &err);
    show_set(fn, "driver two with Reserved 0, device one", ok, err);
    ok = set_dip_w(INVALID_HANDLE_VALUE, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0, 0, &err);
    show_set(fn, "invalid set", ok, err);
    bad = dev1;
    bad.cbSize = 0;
    ok = set_dip_w(set, &bad, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0, 0, &err);
    show_set(fn, "device one with cbSize 0", ok, err);

    if (have_orig)
        set_dip_w(set, &dev1, &w_two, sizeof(w_two), sizeof(SP_DRVINSTALL_PARAMS), o->Rank, o->Flags, o->PrivateData, o->Reserved, &err);
}

static void test_set_dip_a(void)
{
    static const char fn[] = "SetupDiSetDriverInstallParamsA";
    DWORD err;
    BOOL ok;
    if (!have_a_two)
    {
        printf("%s: no compatible driver, not tested\n", fn);
        return;
    }
    ok = set_dip_a(set, &dev1, &a_two, sizeof(a_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0x12345678, 0, &err);
    show_set(fn, "driver two, device one, rank 1234 priv 0x12345678", ok, err);
    readback_a(fn, "readback after that", set, &dev1, &a_two);
    ok = set_dip_a(set, &dev1, &a_two, sizeof(a_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0x00000002, 0, 0, &err);
    show_set(fn, "driver two, device one, flags DNF_OLDDRIVER", ok, err);
    readback_a(fn, "readback", set, &dev1, &a_two);
    ok = set_dip_a(set, &dev1, &a_two, sizeof(a_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0, 0, &err);
    show_set(fn, "driver two, device one, flags 0", ok, err);
    if (have_a_cls)
    {
        ok = set_dip_a(set, NULL, &a_cls, sizeof(a_cls), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0, 0, &err);
        show_set(fn, "class driver two, no device", ok, err);
    }
    ok = set_dip_a(set, &dev2, &a_two, sizeof(a_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0, 0, &err);
    show_set(fn, "driver two, device two", ok, err);
    ok = set_dip_a(set, &dev1, &a_two, sizeof(a_two), 0, 1234, 0, 0, 0, &err);
    show_set(fn, "params cbSize 0", ok, err);
    ok = set_dip_a(set, &dev1, &a_two, sizeof(a_two), sizeof(SP_DRVINSTALL_PARAMS), 1234, 0, 0, 0, &err);
    show_set(fn, "driver two, device one, restore", ok, err);
}
/* ---- selected driver ---- */

static BOOL set_sel_w(HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_W *src, DWORD drv_cb, DWORD *err)
{
    unsigned char dbuf[DBUF];
    BOOL ret;
    if (src) drv_set_w(dbuf, src, drv_cb);
    SetLastError(0xdeadbeef);
    ret = p_set_sel_w(s, d, src ? (SP_DRVINFO_DATA_W *)dbuf : NULL);
    *err = GetLastError();
    return ret;
}

static BOOL set_sel_a(HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_A *src, DWORD drv_cb, DWORD *err)
{
    unsigned char dbuf[DBUF];
    BOOL ret;
    if (src) drv_set_a(dbuf, src, drv_cb);
    SetLastError(0xdeadbeef);
    ret = p_set_sel_a(s, d, src ? (SP_DRVINFO_DATA_A *)dbuf : NULL);
    *err = GetLastError();
    return ret;
}

static void call_set_sel_w(const char *what, HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_W *src, DWORD drv_cb)
{
    static const char fn[] = "SetupDiSetSelectedDriverW";
    DWORD err;
    BOOL ret = set_sel_w(s, d, src, drv_cb, &err);
    show_set(fn, what, ret, err);
}

static void call_set_sel_a(const char *what, HDEVINFO s, SP_DEVINFO_DATA *d, const SP_DRVINFO_DATA_A *src, DWORD drv_cb)
{
    static const char fn[] = "SetupDiSetSelectedDriverA";
    DWORD err;
    BOOL ret = set_sel_a(s, d, src, drv_cb, &err);
    show_set(fn, what, ret, err);
}

/* Search by fields: Reserved 0 asks the driver list for the node */
static BOOL search_w(HDEVINFO s, SP_DEVINFO_DATA *d, DWORD type, const WCHAR *desc, const WCHAR *prov,
                     const WCHAR *mfg, DWORD *err, int *reserved_set)
{
    unsigned char dbuf[DBUF];
    SP_DRVINFO_DATA_W *drv = (SP_DRVINFO_DATA_W *)dbuf;
    BOOL ret;
    drv_set_w(dbuf, NULL, sizeof(SP_DRVINFO_DATA_W));
    drv->DriverType = type;
    wcscpy(drv->Description, desc);
    wcscpy(drv->ProviderName, prov);
    wcscpy(drv->MfgName, mfg);
    drv->Reserved = 0;
    SetLastError(0xdeadbeef);
    ret = p_set_sel_w(s, d, drv);
    *err = GetLastError();
    *reserved_set = drv->Reserved != 0;
    return ret;
}

static void test_set_sel_w(void)
{
    static const char fn[] = "SetupDiSetSelectedDriverW";
    static const DWORD drv_sizes[] = {0, 1, sizeof(SP_DRVINFO_DATA_V1_W) - 1, sizeof(SP_DRVINFO_DATA_V1_W),
                                      sizeof(SP_DRVINFO_DATA_W) + 1};
    SP_DRVINFO_DATA_W tmp;
    SP_DEVINFO_DATA bad;
    char what[160];
    DWORD err, t, i;
    int reserved;
    BOOL ret;

    if (!have_two)
    {
        printf("%s: no compatible driver, not tested\n", fn);
        return;
    }
    call_set_sel_w("reset, device one", set, &dev1, NULL, 0);
    call_set_sel_w("driver two, device one", set, &dev1, &w_two, sizeof(w_two));
    call_set_sel_w("driver one, device one", set, &dev1, &w_one, sizeof(w_one));
    call_set_sel_w("reset, device one", set, &dev1, NULL, 0);
    call_set_sel_w("driver two, device two", set, &dev2, &w_two, sizeof(w_two));
    call_set_sel_w("driver two, no device", set, NULL, &w_two, sizeof(w_two));
    if (have_cls)
    {
        call_set_sel_w("class driver two, no device", set, NULL, &w_cls, sizeof(w_cls));
        call_set_sel_w("reset, no device", set, NULL, NULL, 0);
        call_set_sel_w("class driver two, device one", set, &dev1, &w_cls, sizeof(w_cls));
    }
    call_set_sel_w("invalid set", INVALID_HANDLE_VALUE, &dev1, &w_two, sizeof(w_two));
    bad = dev1;
    bad.cbSize = 0;
    call_set_sel_w("device one with cbSize 0", set, &bad, &w_two, sizeof(w_two));
    for (i = 0; i < sizeof(drv_sizes) / sizeof(drv_sizes[0]); i++)
    {
        sprintf(what, "driver cbSize %lu", drv_sizes[i]);
        call_set_sel_w(what, set, &dev1, &w_two, drv_sizes[i]);
    }
    call_set_sel_w("reset, device one", set, &dev1, NULL, 0);

    /* search: every driver type value, with the names of driver two */
    for (t = 0; t < 256; t++)
    {
        ret = search_w(set, &dev1, t, WDRV_TWO, WPROV, WMFG, &err, &reserved);
        if (ret || err != ERROR_INVALID_PARAMETER)
            printf("%s: search type %lu: %s err=%lu reserved %s\n", fn, t, ret ? "TRUE" : "FALSE", err,
                   reserved ? "set" : "zero");
    }
    ret = search_w(set, &dev1, 2, WDRV_THREE, WPROV, WMFG, &err, &reserved);
    printf("%s: search wrong description: %s err=%lu\n", fn, ret ? "TRUE" : "FALSE", err);
    ret = search_w(set, &dev1, 2, WDRV_TWO, L"Other provider", WMFG, &err, &reserved);
    printf("%s: search wrong provider: %s err=%lu\n", fn, ret ? "TRUE" : "FALSE", err);
    ret = search_w(set, &dev1, 2, WDRV_TWO, WPROV, L"Other manufacturer", &err, &reserved);
    printf("%s: search wrong manufacturer: %s err=%lu\n", fn, ret ? "TRUE" : "FALSE", err);
    ret = search_w(set, &dev1, 2, L"gap test driver two", WPROV, WMFG, &err, &reserved);
    printf("%s: search lower-case description: %s err=%lu\n", fn, ret ? "TRUE" : "FALSE", err);
    ret = search_w(set, &dev1, 2, WDRV_TWO, L"", WMFG, &err, &reserved);
    printf("%s: search empty provider: %s err=%lu\n", fn, ret ? "TRUE" : "FALSE", err);
    ret = search_w(set, &dev1, 2, WDRV_TWO, WPROV, WMFG, &err, &reserved);
    printf("%s: search full match: %s err=%lu reserved %s\n", fn, ret ? "TRUE" : "FALSE", err, reserved ? "set" : "zero");
    call_set_sel_w("reset, device one", set, &dev1, NULL, 0);

    tmp = w_two;
    tmp.Reserved = 0;
    call_set_sel_w("driver two, Reserved 0, device one", set, &dev1, &tmp, sizeof(tmp));
    call_set_sel_w("reset, device one", set, &dev1, NULL, 0);
}

static void test_set_sel_a(void)
{
    static const char fn[] = "SetupDiSetSelectedDriverA";
    if (!have_a_two)
    {
        printf("%s: no compatible driver, not tested\n", fn);
        return;
    }
    call_set_sel_a("driver two, device one", set, &dev1, &a_two, sizeof(a_two));
    call_set_sel_a("reset, device one", set, &dev1, NULL, 0);
    if (have_a_cls)
        call_set_sel_a("class driver two, no device", set, NULL, &a_cls, sizeof(a_cls));
    call_set_sel_a("driver two, device two", set, &dev2, &a_two, sizeof(a_two));
    call_set_sel_a("driver two, device one cbSize 1", set, &dev1, &a_two, 1);
    call_set_sel_a("reset, no device", set, NULL, NULL, 0);
}

static void call_get_sel_w(const char *what, HDEVINFO s, SP_DEVINFO_DATA *d, DWORD drv_cb)
{
    static const char fn[] = "SetupDiGetSelectedDriverW";
    unsigned char dbuf[DBUF];
    SP_DRVINFO_DATA_W *drv = (SP_DRVINFO_DATA_W *)dbuf;
    DWORD err;
    BOOL ret;
    drv_set_w(dbuf, NULL, drv_cb);
    wcscpy(drv->Description, L"sentinel");
    SetLastError(0xdeadbeef);
    ret = p_get_sel_w(s, d, drv);
    err = GetLastError();
    show_drv_w(fn, what, ret, err, dbuf);
}

static void call_get_sel_a(const char *what, HDEVINFO s, SP_DEVINFO_DATA *d, DWORD drv_cb)
{
    static const char fn[] = "SetupDiGetSelectedDriverA";
    unsigned char dbuf[DBUF];
    SP_DRVINFO_DATA_A *drv = (SP_DRVINFO_DATA_A *)dbuf;
    DWORD err;
    BOOL ret;
    drv_set_a(dbuf, NULL, drv_cb);
    strcpy(drv->Description, "sentinel");
    SetLastError(0xdeadbeef);
    ret = p_get_sel_a(s, d, drv);
    err = GetLastError();
    show_drv_a(fn, what, ret, err, dbuf);
}

static void test_get_sel_w(void)
{
    static const char fn[] = "SetupDiGetSelectedDriverW";
    static const DWORD drv_sizes[] = {0, 1, sizeof(SP_DRVINFO_DATA_V1_W) - 1, sizeof(SP_DRVINFO_DATA_V1_W),
                                      sizeof(SP_DRVINFO_DATA_W) + 1};
    char what[160];
    DWORD err, i;

    if (!have_two)
    {
        printf("%s: no compatible driver, not tested\n", fn);
        return;
    }
    set_sel_w(set, &dev1, NULL, 0, &err);
    set_sel_w(set, &dev2, NULL, 0, &err);
    call_get_sel_w("device one, nothing selected", set, &dev1, sizeof(SP_DRVINFO_DATA_W));
    set_sel_w(set, &dev1, &w_two, sizeof(w_two), &err);
    call_get_sel_w("device one, driver two selected", set, &dev1, sizeof(SP_DRVINFO_DATA_W));
    call_get_sel_w("device two, nothing selected", set, &dev2, sizeof(SP_DRVINFO_DATA_W));
    if (have_cls)
    {
        set_sel_w(set, NULL, &w_cls, sizeof(w_cls), &err);
        call_get_sel_w("no device, class driver two selected", set, NULL, sizeof(SP_DRVINFO_DATA_W));
    }
    call_get_sel_w("device one, selection kept", set, &dev1, sizeof(SP_DRVINFO_DATA_W));
    call_get_sel_w("invalid set", INVALID_HANDLE_VALUE, &dev1, sizeof(SP_DRVINFO_DATA_W));
    for (i = 0; i < sizeof(drv_sizes) / sizeof(drv_sizes[0]); i++)
    {
        sprintf(what, "driver cbSize %lu", drv_sizes[i]);
        call_get_sel_w(what, set, &dev1, drv_sizes[i]);
    }
    set_sel_w(set, &dev1, NULL, 0, &err);
    set_sel_w(set, NULL, NULL, 0, &err);
}

static void test_get_sel_a(void)
{
    static const char fn[] = "SetupDiGetSelectedDriverA";
    DWORD err;
    if (!have_a_two)
    {
        printf("%s: no compatible driver, not tested\n", fn);
        return;
    }
    set_sel_a(set, &dev2, NULL, 0, &err);
    set_sel_a(set, &dev1, &a_two, sizeof(a_two), &err);
    call_get_sel_a("device one, driver two selected", set, &dev1, sizeof(SP_DRVINFO_DATA_A));
    call_get_sel_a("device two, nothing selected", set, &dev2, sizeof(SP_DRVINFO_DATA_A));
    call_get_sel_a("device one, cbSize 1", set, &dev1, 1);
    set_sel_a(set, &dev1, NULL, 0, &err);
}
/* ---- class registry properties ---- */

static BOOL set_crp_w(DWORD prop, const BYTE *buf, DWORD size, DWORD *err)
{
    BOOL ret;
    SetLastError(0xdeadbeef);
    ret = p_set_crp_w(&test_class, prop, buf, size, NULL, NULL);
    *err = GetLastError();
    return ret;
}

static void res_text(BOOL r, DWORD e, char *buf)
{
    if (r) strcpy(buf, "ok");
    else sprintf(buf, "err %lu", e);
}

static void test_set_crp_w(void)
{
    static const char fn[] = "SetupDiSetClassRegistryPropertyW";
    WCHAR ms[64], sdds[32];
    DWORD dw = 1, prop, e0, e1, e2, usual, err;
    DWORD ms_size, sdds_size, dword_val = 0x23;
    BOOL r0, r1, r2, ok;
    char t0[32], t1[32], t2[32];
    DWORD reserved_dummy = 0;

    if (!p_set_crp_w) return;
    memset(ms, 0, sizeof(ms));
    memset(sdds, 0, sizeof(sdds));
    wcscpy(ms, L"NisseGapFilter");
    ms_size = (DWORD)((wcslen(ms) + 2) * sizeof(WCHAR));
    wcscpy(sdds, L"D:(A;;GA;;;WD)");
    sdds_size = (DWORD)((wcslen(sdds) + 1) * sizeof(WCHAR));

    /* every property value, with three kinds of data; print the unusual answers */
    for (prop = 0; prop <= 0x40; prop++)
    {
        r0 = set_crp_w(prop, (const BYTE *)&dw, sizeof(dw), &e0);
        r1 = set_crp_w(prop, (const BYTE *)ms, ms_size, &e1);
        r2 = set_crp_w(prop, (const BYTE *)sdds, sdds_size, &e2);
        if (prop == 0) usual = e0;
        if (r0 || r1 || r2 || e0 != usual || e1 != usual || e2 != usual)
        {
            res_text(r0, e0, t0);
            res_text(r1, e1, t1);
            res_text(r2, e2, t2);
            printf("%s: property %lu: dword %s, multi-sz %s, text %s\n", fn, prop, t0, t1, t2);
        }
    }

    ok = set_crp_w(0x19, NULL, 0, &err);
    show_set(fn, "DEVTYPE, NULL buffer, size 0", ok, err);
    ok = set_crp_w(0x19, NULL, 4, &err);
    show_set(fn, "DEVTYPE, NULL buffer, size 4", ok, err);
    ok = set_crp_w(0x19, (const BYTE *)&dword_val, 0, &err);
    show_set(fn, "DEVTYPE, buffer, size 0", ok, err);
    ok = set_crp_w(0x19, (const BYTE *)&dword_val, 2, &err);
    show_set(fn, "DEVTYPE, buffer, size 2", ok, err);
    ok = set_crp_w(0x19, (const BYTE *)&dword_val, 5, &err);
    show_set(fn, "DEVTYPE, buffer, size 5", ok, err);
    ok = set_crp_w(0x19, (const BYTE *)&dword_val, 4, &err);
    show_set(fn, "DEVTYPE, buffer, size 4", ok, err);
    SetLastError(0xdeadbeef);
    ok = p_set_crp_w(&test_class, 0x19, (const BYTE *)&dword_val, 4, L".", NULL);
    show_set(fn, "DEVTYPE, machine name dot", ok, GetLastError());
    SetLastError(0xdeadbeef);
    ok = p_set_crp_w(&test_class, 0x19, (const BYTE *)&dword_val, 4, NULL, &reserved_dummy);
    show_set(fn, "DEVTYPE, Reserved not NULL", ok, GetLastError());
    SetLastError(0xdeadbeef);
    ok = p_set_crp_w(&zero_guid, 0x19, (const BYTE *)&dword_val, 4, NULL, NULL);
    show_set(fn, "zero_guid, DEVTYPE", ok, GetLastError());
}

static void format_value(DWORD type, const BYTE *buf, DWORD size, char *out, size_t n)
{
    char text[LINE_LEN];
    if (type == REG_DWORD && size >= 4)
        sprintf(out, "dword=%08lx", *(const DWORD *)buf);
    else if ((type == REG_SZ || type == REG_EXPAND_SZ || type == REG_MULTI_SZ) && size >= 2)
    {
        to_ascii((const WCHAR *)buf, text, sizeof(text));
        sprintf(out, "text=%s", text);
    }
    else
        sprintf(out, "binary size %lu", size);
    (void)n;
}

static void call_get_crp_w(const char *what, const GUID *cls, DWORD prop, DWORD *type_p, BYTE *buf, DWORD size,
                           DWORD *req_p, const WCHAR *machine, void *reserved)
{
    static const char fn[] = "SetupDiGetClassRegistryPropertyW";
    BOOL ret;
    DWORD err;
    char value[LINE_LEN + 32];
    SetLastError(0xdeadbeef);
    ret = p_get_crp_w(cls, prop, type_p, buf, size, req_p, machine, reserved);
    err = GetLastError();
    if (ret)
    {
        format_value(type_p ? *type_p : 0, buf, size, value, sizeof(value));
        printf("%s: %s: TRUE type=%lu required=%lu %s\n", fn, what, type_p ? *type_p : 0,
               req_p ? *req_p : 0, value);
    }
    else
        printf("%s: %s: FALSE err=%lu required=%lu\n", fn, what, err, req_p ? *req_p : 0);
}

static void test_get_crp_w(void)
{
    static const char fn[] = "SetupDiGetClassRegistryPropertyW";
    BYTE buf[256];
    DWORD type, req, prop, err, usual = 0;
    BOOL ret;
    DWORD reserved_dummy = 0;

    if (!p_get_crp_w) return;
    /* every property value: print the stored ones and the unusual answers */
    for (prop = 0; prop <= 0x40; prop++)
    {
        memset(buf, 0, sizeof(buf));
        type = 0xdeadbeef;
        req = 0xdeadbeef;
        SetLastError(0xdeadbeef);
        ret = p_get_crp_w(&test_class, prop, &type, buf, sizeof(buf), &req, NULL, NULL);
        err = GetLastError();
        if (prop == 0) usual = err;
        if (ret)
        {
            char value[LINE_LEN + 32];
            format_value(type, buf, req, value, sizeof(value));
            printf("%s: property %lu: TRUE type=%lu required=%lu %s\n", fn, prop, type, req, value);
        }
        else if (err != usual)
            printf("%s: property %lu: FALSE err=%lu\n", fn, prop, err);
    }

    type = 0;
    req = 0;
    memset(buf, 0, sizeof(buf));
    call_get_crp_w("DEVTYPE, buffer 4, type and size", &test_class, 0x19, &type, buf, 4, &req, NULL, NULL);
    call_get_crp_w("DEVTYPE, buffer 4, no type, no size", &test_class, 0x19, NULL, buf, 4, NULL, NULL, NULL);
    call_get_crp_w("DEVTYPE, buffer 0", &test_class, 0x19, &type, buf, 0, &req, NULL, NULL);
    call_get_crp_w("DEVTYPE, buffer 2", &test_class, 0x19, &type, buf, 2, &req, NULL, NULL);
    call_get_crp_w("DEVTYPE, buffer 3", &test_class, 0x19, &type, buf, 3, &req, NULL, NULL);
    call_get_crp_w("DEVTYPE, buffer 8", &test_class, 0x19, &type, buf, 8, &req, NULL, NULL);
    call_get_crp_w("DEVTYPE, machine name dot", &test_class, 0x19, &type, buf, 4, &req, L".", NULL);
    call_get_crp_w("DEVTYPE, Reserved not NULL", &test_class, 0x19, &type, buf, 4, &req, NULL, &reserved_dummy);
    call_get_crp_w("CHARACTERISTICS, buffer 4", &test_class, 0x1B, &type, buf, 4, &req, NULL, NULL);
    call_get_crp_w("class not installed", &test_class_unknown, 0x19, &type, buf, 4, &req, NULL, NULL);
    call_get_crp_w("zero_guid", &zero_guid, 0x19, &type, buf, 4, &req, NULL, NULL);
    /* filter text with an environment variable: does the read expand it? */
    {
        static const WCHAR env_text[] = L"%SystemRoot%\\nisse";
        BOOL set_ok, get_ok;
        DWORD set_err;
        SetLastError(0xdeadbeef);
        set_ok = p_set_crp_w(&test_class, 0x11, (const BYTE *)env_text, sizeof(env_text), NULL, NULL);
        set_err = GetLastError();
        memset(buf, 0, sizeof(buf));
        type = 0;
        req = 0;
        SetLastError(0xdeadbeef);
        get_ok = p_get_crp_w(&test_class, 0x11, &type, buf, sizeof(buf), &req, NULL, NULL);
        err = GetLastError();
        if (get_ok)
            printf("%s: expand text: set %s, read TRUE type=%lu expanded=%d\n", fn, set_ok ? "TRUE" : "FALSE",
                   type, wcsncmp((const WCHAR *)buf, L"%SystemRoot%", 12) != 0);
        else
            printf("%s: expand text: set %s err=%lu, read FALSE err=%lu\n", fn, set_ok ? "TRUE" : "FALSE",
                   set_err, err);
    }
    (void)ret;
}

/* ---- change state and device interface property keys ---- */

static void set_propchange(HDEVINFO s, SP_DEVINFO_DATA *d, DWORD state, DWORD scope, DWORD profile)
{
    SP_PROPCHANGE_PARAMS pc;
    memset(&pc, 0, sizeof(pc));
    pc.ClassInstallHeader.cbSize = sizeof(SP_CLASSINSTALL_HEADER);
    pc.ClassInstallHeader.InstallFunction = DIF_PROPERTYCHANGE;
    pc.StateChange = state;
    pc.Scope = scope;
    pc.HwProfile = profile;
    SetupDiSetClassInstallParamsW(s, d, &pc.ClassInstallHeader, sizeof(pc));
}

/* Print the config flags, or "absent" when the registry has none */
static void show_config_flags(HDEVINFO s, SP_DEVINFO_DATA *d)
{
    DWORD type = 0, req = 0, val = 0;
    BYTE buf[4];
    memset(buf, 0, sizeof(buf));
    if (!SetupDiGetDeviceRegistryPropertyW(s, d, SPDRP_CONFIGFLAGS, &type, buf, sizeof(buf), &req))
    {
        printf(" configflags=absent");
        return;
    }
    memcpy(&val, buf, sizeof(val));
    printf(" configflags=%08lx", val);
}

static void call_change(const char *what, HDEVINFO s, SP_DEVINFO_DATA *d)
{
    static const char fn[] = "SetupDiChangeState";
    DWORD err;
    BOOL ret;
    SetLastError(0xdeadbeef);
    ret = p_change_state(s, d);
    err = GetLastError();
    printf("%s: %s: %s", fn, what, ret ? "TRUE" : "FALSE");
    if (!ret) printf(" err=%lu", err);
    show_config_flags(s, d);
    printf("\n");
}

static void test_change_state(void)
{
    SP_DEVINFO_DATA fresh;
    HDEVINFO tmp;
    char what[160];
    DWORD state, scope, profile;

    if (!p_change_state) return;
    SetupDiSetClassInstallParamsW(set, &dev1, NULL, 0);
    call_change("no class install parameters, device one", set, &dev1);
    call_change("invalid set", INVALID_HANDLE_VALUE, &dev1);

    tmp = SetupDiCreateDeviceInfoList(&test_class, NULL);
    fresh.cbSize = sizeof(fresh);
    if (tmp != INVALID_HANDLE_VALUE && SetupDiCreateDeviceInfoW(tmp, L"Root\\R3DRVINSTNOTREG\\0000", &test_class, NULL, NULL, 0, &fresh))
    {
        set_propchange(tmp, &fresh, DICS_DISABLE, DICS_FLAG_GLOBAL, 0);
        call_change("device not registered", tmp, &fresh);
        SetupDiDestroyDeviceInfoList(tmp);
    }
    else if (tmp != INVALID_HANDLE_VALUE)
        SetupDiDestroyDeviceInfoList(tmp);

    /* each state with the global scope */
    for (state = 0; state <= 8; state++)
    {
        set_propchange(set, &dev1, state, DICS_FLAG_GLOBAL, 0);
        sprintf(what, "state %lu, global, device one", state);
        call_change(what, set, &dev1);
    }
    /* each scope value with disable, then enable again */
    for (scope = 0; scope <= 7; scope++)
    {
        set_propchange(set, &dev1, DICS_DISABLE, scope, 0);
        sprintf(what, "disable, scope %lu, device one", scope);
        call_change(what, set, &dev1);
        set_propchange(set, &dev1, DICS_ENABLE, DICS_FLAG_GLOBAL, 0);
        call_change("enable, global, device one", set, &dev1);
    }
    for (profile = 0; profile <= 2; profile += 1)
    {
        set_propchange(set, &dev1, DICS_DISABLE, DICS_FLAG_CONFIGSPECIFIC, profile);
        sprintf(what, "disable, configspecific, profile %lu", profile);
        call_change(what, set, &dev1);
        set_propchange(set, &dev1, DICS_ENABLE, DICS_FLAG_CONFIGSPECIFIC, profile);
        call_change("enable, configspecific", set, &dev1);
    }
    set_propchange(set, &dev2, DICS_DISABLE, DICS_FLAG_GLOBAL, 0);
    call_change("disable, global, device two", set, &dev2);
    set_propchange(set, &dev2, DICS_ENABLE, DICS_FLAG_GLOBAL, 0);
    call_change("enable, global, device two", set, &dev2);
    set_propchange(set, &dev1, DICS_ENABLE, DICS_FLAG_GLOBAL, 0);
    call_change("enable, global, device one, end", set, &dev1);
}

static void show_key(const char *fn, const char *what, const DEVPROPKEY *k)
{
    printf("%s: %s: key {%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x} pid %lu\n", fn, what,
           k->fmtid.Data1, k->fmtid.Data2, k->fmtid.Data3, k->fmtid.Data4[0], k->fmtid.Data4[1], k->fmtid.Data4[2],
           k->fmtid.Data4[3], k->fmtid.Data4[4], k->fmtid.Data4[5], k->fmtid.Data4[6], k->fmtid.Data4[7], k->pid);
}

/* Call the function and print the keys it returns */
static void call_keys(const char *what, HDEVINFO s, SP_DEVICE_INTERFACE_DATA *ifc, DEVPROPKEY *buf, DWORD count,
                      DWORD *req_p, DWORD flags, BOOL quiet_ok)
{
    static const char fn[] = "SetupDiGetDeviceInterfacePropertyKeys";
    DWORD err, i;
    BOOL ret;
    if (req_p) *req_p = 0xdeadbeef;
    SetLastError(0xdeadbeef);
    ret = p_get_dipk(s, ifc, buf, count, req_p, flags);
    err = GetLastError();
    if (ret)
    {
        DWORD n = 0, shown;
        if (req_p)
            n = *req_p;
        else
            p_get_dipk(s, ifc, NULL, 0, &n, flags);
        printf("%s: %s: TRUE required=%lu\n", fn, what, req_p ? *req_p : 0);
        shown = n < count ? n : count;
        if (buf)
            for (i = 0; i < shown; i++)
            {
                char tmp[160];
                sprintf(tmp, "%s key %lu", what, i);
                show_key(fn, tmp, &buf[i]);
            }
    }
    else if (!quiet_ok || err != ERROR_INVALID_FLAGS)
        printf("%s: %s: FALSE err=%lu required=%lu\n", fn, what, err, req_p ? *req_p : 0);
}

BOOL WINAPI SetupDiSetDeviceInterfacePropertyW(HDEVINFO, PSP_DEVICE_INTERFACE_DATA, const DEVPROPKEY *, DEVPROPTYPE, const BYTE *, DWORD, DWORD);

static void test_keys(void)
{
    SP_DEVICE_INTERFACE_DATA bad;
    DEVPROPKEY keys[32];
    DEVPROPKEY custom;
    DWORD req, i, bit, value = 42;
    DWORD sizes[] = {0, 1, sizeof(SP_DEVICE_INTERFACE_DATA) - 1, sizeof(SP_DEVICE_INTERFACE_DATA) + 1};
    char what[160];

    if (!p_get_dipk || !have_iface) return;
    memset(keys, 0, sizeof(keys));
    call_keys("invalid set", INVALID_HANDLE_VALUE, &iface, keys, 32, &req, 0, FALSE);

    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
    {
        bad = iface;
        bad.cbSize = sizes[i];
        sprintf(what, "interface cbSize %lu", sizes[i]);
        call_keys(what, set, &bad, keys, 32, &req, 0, FALSE);
    }
    bad = iface;
    bad.InterfaceClassGuid = zero_guid;
    call_keys("interface with zero_guid class", set, &bad, keys, 32, &req, 0, FALSE);

    req = 0xdeadbeef;
    call_keys("count 0, NULL keys, required", set, &iface, NULL, 0, &req, 0, FALSE);
    req = 0xdeadbeef;
    call_keys("count 1, NULL keys, required", set, &iface, NULL, 1, &req, 0, FALSE);
    req = 0xdeadbeef;
    call_keys("count 1, keys, required", set, &iface, keys, 1, &req, 0, FALSE);
    req = 0xdeadbeef;
    call_keys("count 32, keys, required", set, &iface, keys, 32, &req, 0, FALSE);
    call_keys("count 32, keys, no required", set, &iface, keys, 32, NULL, 0, FALSE);
    req = 0xdeadbeef;
    call_keys("count 0, keys, required", set, &iface, keys, 0, &req, 0, FALSE);

    for (bit = 0; bit < 32; bit++)
    {
        req = 0xdeadbeef;
        sprintf(what, "flags bit %lu", bit);
        call_keys(what, set, &iface, keys, 32, &req, 1u << bit, TRUE);
    }
    call_keys("flags 0 again", set, &iface, keys, 32, &req, 0, FALSE);

    /* a custom device interface property shows up in the keys */
    memset(&custom, 0, sizeof(custom));
    custom.fmtid.Data1 = 0x5a1c2b3d;
    custom.fmtid.Data2 = 0x1111;
    custom.fmtid.Data3 = 0x2222;
    for (i = 0; i < 8; i++) custom.fmtid.Data4[i] = (BYTE)(0x30 + i);
    custom.pid = 7;
    SetupDiSetDeviceInterfacePropertyW(set, &iface, &custom, DEVPROP_TYPE_UINT32, (const BYTE *)&value, sizeof(value), 0);
    req = 0xdeadbeef;
    call_keys("after custom property set", set, &iface, keys, 32, &req, 0, FALSE);
    call_keys("after custom property, no required", set, &iface, keys, 32, NULL, 0, FALSE);

    SetupDiRemoveDeviceInterface(set, &iface);
    have_iface = FALSE;
    req = 0xdeadbeef;
    call_keys("removed interface", set, &iface, keys, 32, &req, 0, FALSE);
}

/* ---- ANSI class registry properties ---- */

static void test_set_crp_a(void)
{
    static const char fn[] = "SetupDiSetClassRegistryPropertyA";
    DWORD dw = 1, prop, err, usual = 0, val = 0x23;
    BOOL r;
    BOOL ok;

    for (prop = 0; prop <= 0x40; prop++)
    {
        SetLastError(0xdeadbeef);
        r = p_set_crp_a(&test_class, prop, (const BYTE *)&dw, sizeof(dw), NULL, NULL);
        err = GetLastError();
        if (prop == 0) usual = err;
        if (!r && err != usual)
            printf("%s: property %lu: FALSE err=%lu\n", fn, prop, err);
        else if (r)
            printf("%s: property %lu: TRUE\n", fn, prop);
    }
    SetLastError(0xdeadbeef);
    ok = p_set_crp_a(&test_class, 0x19, NULL, 0, NULL, NULL);
    show_set(fn, "DEVTYPE, NULL buffer, size 0", ok, GetLastError());
    SetLastError(0xdeadbeef);
    ok = p_set_crp_a(&test_class, 0x19, (const BYTE *)&val, 4, NULL, NULL);
    show_set(fn, "DEVTYPE, buffer, size 4", ok, GetLastError());
    SetLastError(0xdeadbeef);
    ok = p_set_crp_a(&test_class, 0x19, (const BYTE *)&val, 2, NULL, NULL);
    show_set(fn, "DEVTYPE, buffer, size 2", ok, GetLastError());
}

static void test_get_crp_a(void)
{
    static const char fn[] = "SetupDiGetClassRegistryPropertyA";
    BYTE buf[256];
    DWORD type = 0, req = 0, err;
    BOOL ret;

    SetLastError(0xdeadbeef);
    ret = p_get_crp_a(&test_class, 0x19, &type, buf, 4, &req, NULL, NULL);
    err = GetLastError();
    if (ret)
        printf("%s: DEVTYPE, buffer 4: TRUE type=%lu required=%lu dword=%08lx\n", fn, type, req, *(DWORD *)buf);
    else
        printf("%s: DEVTYPE, buffer 4: FALSE err=%lu required=%lu\n", fn, err, req);
    req = 0;
    SetLastError(0xdeadbeef);
    ret = p_get_crp_a(&test_class, 0x19, &type, buf, 0, &req, NULL, NULL);
    err = GetLastError();
    printf("%s: DEVTYPE, buffer 0: %s err=%lu required=%lu\n", fn, ret ? "TRUE" : "FALSE", err, req);
}

static void run_tests(void)
{
    if (p_get_dip_w && !skip("SetupDiGetDriverInstallParamsW")) test_get_dip_w();
    if (p_get_dip_a && !skip("SetupDiGetDriverInstallParamsA")) test_get_dip_a();
    if (p_set_dip_w && p_get_dip_w && !skip("SetupDiSetDriverInstallParamsW") && !skip("SetupDiGetDriverInstallParamsW"))
        test_set_dip_w();
    if (p_set_dip_a && p_get_dip_a && !skip("SetupDiSetDriverInstallParamsA") && !skip("SetupDiGetDriverInstallParamsA"))
        test_set_dip_a();
    if (p_set_sel_w && !skip("SetupDiSetSelectedDriverW")) test_set_sel_w();
    if (p_set_sel_a && !skip("SetupDiSetSelectedDriverA")) test_set_sel_a();
    if (p_get_sel_w && p_set_sel_w && !skip("SetupDiGetSelectedDriverW") && !skip("SetupDiSetSelectedDriverW"))
        test_get_sel_w();
    if (p_get_sel_a && p_set_sel_a && !skip("SetupDiGetSelectedDriverA") && !skip("SetupDiSetSelectedDriverA"))
        test_get_sel_a();
    if (p_set_crp_w && !skip("SetupDiSetClassRegistryPropertyW")) test_set_crp_w();
    if (p_set_crp_a && !skip("SetupDiSetClassRegistryPropertyA")) test_set_crp_a();
    if (p_get_crp_w && p_set_crp_w && !skip("SetupDiGetClassRegistryPropertyW") && !skip("SetupDiSetClassRegistryPropertyW"))
        test_get_crp_w();
    if (p_get_crp_a && p_set_crp_a && !skip("SetupDiGetClassRegistryPropertyA") && !skip("SetupDiSetClassRegistryPropertyA"))
        test_get_crp_a();
    if (p_change_state && !skip("SetupDiChangeState")) test_change_state();
    if (p_get_dipk && !skip("SetupDiGetDeviceInterfacePropertyKeys")) test_keys();
}

static void report_setup_failure(void)
{
    static const char *names[] = {
        "SetupDiGetDriverInstallParamsW", "SetupDiGetDriverInstallParamsA",
        "SetupDiSetDriverInstallParamsW", "SetupDiSetDriverInstallParamsA",
        "SetupDiSetSelectedDriverW", "SetupDiSetSelectedDriverA",
        "SetupDiGetSelectedDriverW", "SetupDiGetSelectedDriverA",
        "SetupDiSetClassRegistryPropertyW", "SetupDiSetClassRegistryPropertyA",
        "SetupDiGetClassRegistryPropertyW", "SetupDiGetClassRegistryPropertyA",
        "SetupDiChangeState", "SetupDiGetDeviceInterfacePropertyKeys",
    };
    size_t i;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        printf("%s: setup failed, not tested\n", names[i]);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    load_functions();
    have_setup = setup_all();
    if (have_setup) run_tests();
    else report_setup_failure();
    cleanup_all();
    return 0;
}
