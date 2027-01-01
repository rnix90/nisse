/* SPDX-License-Identifier: GPL-2.0-or-later
 * The devices in WMI have all the fields that Microsoft's documentation of Win32_PnPEntity lists (N-927t): Corsair's service asks ten times, a second each, when one is missing.
 * It prints only what holds for the devices of every computer, and no device. Without patch 0072 "Description" and most others: missing. */
#define COBJMACROS
#define INITGUID
#include <stdio.h>
#include <windows.h>
#include <wbemidl.h>
static IWbemClassObject *dev[4096]; static int count;
static VARIANT val(int i, const WCHAR *name) { VARIANT v; VariantInit(&v); if (IWbemClassObject_Get(dev[i], name, 0, &v, NULL, NULL)) { VariantClear(&v); V_VT(&v) = VT_ERROR; } return v; }
static const WCHAR *str(VARIANT *v) { return V_VT(v) == VT_BSTR ? V_BSTR(v) : L"(none)"; }
/* on how many devices a field is other than it should be */
static int other(const WCHAR *name, const WCHAR *right) { int i, n = 0; for (i = 0; i < count; i++) { VARIANT v = val(i, name); n += wcscmp(str(&v), right) != 0; VariantClear(&v); } return n; }
static int differ(const WCHAR *a, const WCHAR *b) { int i, n = 0; for (i = 0; i < count; i++) { VARIANT v = val(i, a), w = val(i, b); n += wcscmp(str(&v), str(&w)) != 0; VariantClear(&v); VariantClear(&w); } return n; }
int main(void)
{
    static const WCHAR *names[] = { L"Availability", L"Caption", L"ClassGuid", L"CompatibleID", L"ConfigManagerErrorCode", L"ConfigManagerUserConfig", L"CreationClassName", L"Description", L"DeviceID",
        L"ErrorCleared", L"ErrorDescription", L"HardwareID", L"InstallDate", L"LastErrorCode", L"Manufacturer", L"Name", L"PNPClass", L"PNPDeviceID", L"PowerManagementCapabilities",
        L"PowerManagementSupported", L"Present", L"Service", L"Status", L"StatusInfo", L"SystemCreationClassName", L"SystemName" };
    IWbemLocator *loc; IWbemServices *svc; IEnumWbemClassObject *all; ULONG got; int i, n; unsigned int k; WCHAR me[64]; DWORD size = 64;
    CoInitializeEx(NULL, COINIT_MULTITHREADED); CoInitializeSecurity(NULL, -1, NULL, NULL, 0, 3, NULL, 0, NULL);
    CoCreateInstance(&CLSID_WbemLocator, NULL, CLSCTX_INPROC_SERVER, &IID_IWbemLocator, (void **)&loc);
    if (IWbemLocator_ConnectServer(loc, SysAllocString(L"ROOT\\CIMV2"), NULL, NULL, NULL, 0, NULL, NULL, &svc)) return 1;
    CoSetProxyBlanket((IUnknown *)svc, 10, 0, NULL, 3, 3, NULL, 0);
    if (IWbemServices_ExecQuery(svc, SysAllocString(L"WQL"), SysAllocString(L"SELECT * FROM Win32_PnPEntity"), 0x10, NULL, &all)) return 2;
    while (count < 4096 && !IEnumWbemClassObject_Next(all, WBEM_INFINITE, 1, &dev[count], &got) && got) count++;
    printf("there are devices %d\n", count > 0); if (!count) return 3;
    for (k = 0; k < ARRAYSIZE(names); k++) {
        CIMTYPE type; int set = 0; HRESULT hr = IWbemClassObject_Get(dev[0], names[k], 0, NULL, &type, NULL);
        for (i = 0; i < count; i++) { VARIANT v = val(i, names[k]); set += V_VT(&v) != VT_NULL && V_VT(&v) != VT_ERROR; VariantClear(&v); }
        if (hr) printf("%ls missing\n", names[k]); else printf("%ls type %lx, %s\n", names[k], type, !set ? "never set" : "set");
    }
    GetComputerNameW(me, &size);
    printf("name is not caption %d\nids that differ %d\nanother state than OK %d\nanother computer %d\nanother class %d, of the system %d\n", differ(L"Name", L"Caption"), differ(L"DeviceID", L"PNPDeviceID"),
           other(L"Status", L"OK"), other(L"SystemName", me), other(L"CreationClassName", L"Win32_PnPEntity"), other(L"SystemCreationClassName", L"Win32_ComputerSystem"));
    for (i = n = 0; i < count; i++) {
        VARIANT c = val(i, L"ConfigManagerErrorCode"), p = val(i, L"Present"), u = val(i, L"ConfigManagerUserConfig");
        n += V_VT(&c) != VT_I4 || V_I4(&c) || V_VT(&p) != VT_BOOL || V_BOOL(&p) != VARIANT_TRUE || V_VT(&u) != VT_BOOL || V_BOOL(&u);
    }
    printf("without an error code of 0 or presence %d\n", n);
    for (i = n = 0; i < count; i++) {
        VARIANT h = val(i, L"HardwareID"); BSTR s; LONG at = 0;
        if (V_VT(&h) != VT_NULL && (V_VT(&h) != (VT_ARRAY | VT_BSTR) || SafeArrayGetElement(V_ARRAY(&h), &at, &s) || !s[0])) n++;
        VariantClear(&h);
    }
    printf("hardware ids that are no list %d\n", n); return 0;
}
