/* netcard.c: is a network card found as a device of the computer, with its driver's key and its connection (N-927p; Adobe's installer looks for one)? nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc netcard.c -o netcard.exe -lsetupapi -ladvapi32 -liphlpapi -lole32
 * It says no numbers and names of the computer, only whether they are there and fit together. */
#define _WIN32_WINNT 0x0a00
#include <winsock2.h>
#include <windows.h>
#include <setupapi.h>
#include <iphlpapi.h>
#include <stdio.h>
static const GUID net = {0x4d36e972, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};
static const char *yes(int b) { return b ? "yes" : "no"; }
static int text(HDEVINFO s, SP_DEVINFO_DATA *d, DWORD what, char *b) { DWORD t = 0, n = 0; b[0] = 0; return SetupDiGetDeviceRegistryPropertyA(s, d, what, &t, (BYTE *)b, 512, &n) ? (int)t : 0; }
int main(void)
{
    SP_DEVINFO_DATA d = {sizeof(d)}; char b[512], id[512], key[700], guid[64] = "", name[256], other[512]; int cards = 0; DWORD n; HKEY k; IP_ADAPTER_ADDRESSES *a, *all; ULONG z = 200000;
    HDEVINFO s = SetupDiGetClassDevsA(NULL, "PCI", NULL, DIGCF_ALLCLASSES | DIGCF_PRESENT);
    for (DWORD i = 0; SetupDiEnumDeviceInfo(s, i, &d); i++)
    {
        text(s, &d, SPDRP_CLASS, b); if (strcmp(b, "Net") || cards++) continue;
        printf("a network card on the PCI bus: yes, its class: %s\n", yes(!memcmp(&d.ClassGuid, &net, sizeof(net))));
        SetupDiGetDeviceInstanceIdA(s, &d, id, sizeof(id), NULL); printf("  its name says maker and model: %s\n", yes(!strncmp(id, "PCI\\VEN_", 8) && strstr(id, "&DEV_") && strstr(id, "&SUBSYS_") && strstr(id, "&REV_")));
        n = text(s, &d, SPDRP_HARDWAREID, b); printf("  its numbers: type %lu, the first is its name's: %s\n", n, yes(!strncmp(b, id, strlen(b))));
        printf("  a description: %s, a maker: %s, a service: %s, a place: %s\n", yes(text(s, &d, SPDRP_DEVICEDESC, b)), yes(text(s, &d, SPDRP_MFG, b)), yes(text(s, &d, SPDRP_SERVICE, b)), yes(text(s, &d, SPDRP_LOCATION_INFORMATION, b)));
        text(s, &d, SPDRP_DRIVER, b); sprintf(key, "SYSTEM\\CurrentControlSet\\Control\\Class\\%s", b); printf("  the key of its driver: %s\n", yes(!RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &k)));
        n = sizeof(guid); RegQueryValueExA(k, "NetCfgInstanceId", 0, 0, (BYTE *)guid, &n); n = sizeof(other); other[0] = 0; RegQueryValueExA(k, "DeviceInstanceID", 0, 0, (BYTE *)other, &n); printf("  names its connection: %s, and the card: %s\n", yes(guid[0] == '{'), yes(!lstrcmpiA(other, id)));
        sprintf(key, "SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}\\%s\\Connection", guid); n = sizeof(other); other[0] = 0; printf("  its connection: %s", yes(!RegGetValueA(HKEY_LOCAL_MACHINE, key, "PnPInstanceId", RRF_RT_REG_SZ, 0, other, &n))); n = sizeof(name); printf(", of this card: %s, with a name: %s\n", yes(!lstrcmpiA(other, id)), yes(!RegGetValueA(HKEY_LOCAL_MACHINE, key, "Name", RRF_RT_REG_SZ, 0, name, &n)));
        all = malloc(z); GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_ALL_INTERFACES, NULL, all, &z); for (a = all; a && lstrcmpiA(a->AdapterName, guid); a = a->Next) ; printf("  known to the network by it: %s, with an address of 6 bytes: %s\n", yes(!!a), yes(a && a->PhysicalAddressLength == 6));
    }
    if (!cards) printf("a network card on the PCI bus: no\n"); return 0;
}
