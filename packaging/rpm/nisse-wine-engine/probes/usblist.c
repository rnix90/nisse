/* usblist.c: are the USB devices of a computer found the way in which programs of their makers look for them (N-927t; iCUE)? Needs a computer with a USB device. It says nothing of which ones there are.
 * x86_64-w64-mingw32-gcc usblist.c -o usblist.exe -lsetupapi ; SPDX-License-Identifier: LGPL-2.1-or-later */
#include <windows.h>
#include <setupapi.h>
#include <stdio.h>
static const GUID device = {0xa5dcbf10, 0x6530, 0x11d2, {0x90, 0x1f, 0x00, 0xc0, 0x4f, 0xb9, 0x51, 0xed}};
static const char *yes( int b ) { return b ? "yes" : "no"; }
int main(void)
{
    HDEVINFO set = SetupDiGetClassDevsA( &device, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE );
    SP_DEVICE_INTERFACE_DATA i = { sizeof(i) };
    int n = 0, path = 1, id = 1, same = 1, part = 0;
    char buf[1024], hw[1024], inst[512];

    setvbuf( stdout, NULL, _IONBF, 0 );
    for (DWORD k = 0; SetupDiEnumDeviceInterfaces( set, NULL, &device, k, &i ); k++, n++)
    {
        SP_DEVICE_INTERFACE_DETAIL_DATA_A *d = (void *)buf;
        SP_DEVINFO_DATA info = { sizeof(info) };
        d->cbSize = sizeof(*d);
        if (!SetupDiGetDeviceInterfaceDetailA( set, &i, d, sizeof(buf), NULL, &info )) { path = 0; continue; }
        CharLowerA( d->DevicePath );
        if (strncmp( d->DevicePath, "\\\\?\\usb#vid_", 12 ) || !strstr( d->DevicePath, "&pid_" ) || !strstr( d->DevicePath, "#{a5dcbf10-6530-11d2-901f-00c04fb951ed}" )) path = 0;
        if (strstr( d->DevicePath, "&mi_" )) part++;
        if (!SetupDiGetDeviceRegistryPropertyA( set, &info, SPDRP_HARDWAREID, NULL, (BYTE *)hw, sizeof(hw), NULL ) || strncmp( hw, "USB\\VID_", 8 )) id = 0;
        if (!SetupDiGetDeviceInstanceIdA( set, &info, inst, sizeof(inst), NULL ) || strncmp( inst, hw, 21 )) same = 0;
    }
    printf( "the last answer: %lu\n", GetLastError() );
    printf( "there are USB devices: %s\n", yes( n > 0 ) );
    printf( "their paths say maker and model: %s, their hardware numbers too: %s, and both are the same: %s\n", yes( n && path ), yes( n && id ), yes( n && same ) );
    printf( "parts of devices among them: %s\n", yes( part ) );
    return 0;
}
