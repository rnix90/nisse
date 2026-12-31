/* enumend.c: what the lists of devices say at their end, also to a program that asks with a structure without its size (N-927t; the installer of Corsair iCUE does, and went on without end)
 * x86_64-w64-mingw32-gcc enumend.c -o enumend.exe -lsetupapi -luser32 ; SPDX-License-Identifier: LGPL-2.1-or-later */
#include <windows.h>
#include <setupapi.h>
#include <stdio.h>
static const GUID none = {0x7e1d3a52, 0x0b1c, 0x4b52, {0x9a, 0x51, 0x0e, 0x6b, 0x7d, 0x0b, 0x1c, 0x44}};
static const GUID display = {0x5b45201d, 0xf2f2, 0x4f3b, {0x85, 0xbb, 0x30, 0xff, 0x1f, 0x95, 0x35, 0x99}}; /* every computer has an adapter; it is only looked at */

static void iface( const char *what, HDEVINFO set, SP_DEVINFO_DATA *dev, const GUID *class, DWORD index, DWORD size, BOOL null )
{
    SP_DEVICE_INTERFACE_DATA i;
    BOOL ret;
    DWORD err;

    memset( &i, 0xcc, sizeof(i) );
    i.cbSize = size;
    SetLastError( 0xdead );
    ret = SetupDiEnumDeviceInterfaces( set, dev, class, index, null ? NULL : &i );
    err = GetLastError();
    printf( "  %s: %d, error %lx, size %s, flags %s\n", what, ret, ret ? 0 : err, i.cbSize == size ? "as it was" : "changed", i.Flags == 0xcccccccc ? "as they were" : "changed" );
}

static void info( const char *what, HDEVINFO set, DWORD index, DWORD size, BOOL null )
{
    SP_DEVINFO_DATA d;
    BOOL ret;
    DWORD err;

    memset( &d, 0xcc, sizeof(d) );
    d.cbSize = size;
    SetLastError( 0xdead );
    ret = SetupDiEnumDeviceInfo( set, index, null ? NULL : &d );
    err = GetLastError();
    printf( "  %s: %d, error %lx, size %s, number %s\n", what, ret, ret ? 0 : err, d.cbSize == size ? "as it was" : "changed", d.DevInst == 0xcccccccc ? "as it was" : "changed" );
}

int main(void)
{
    static const DWORD good = sizeof(SP_DEVICE_INTERFACE_DATA), gooddev = sizeof(SP_DEVINFO_DATA);
    HDEVINFO set = SetupDiGetClassDevsA( &none, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE ), own;
    SP_DEVINFO_DATA dev = { sizeof(dev) };
    SP_DEVICE_INTERFACE_DATA i = { sizeof(i) };
    DWORD n = 0, m = 0;

    setvbuf( stdout, NULL, _IONBF, 0 );
    printf( "interfaces, a list with nothing in it\n" );
    iface( "asked well", set, NULL, &none, 0, good, FALSE ); iface( "without a size", set, NULL, &none, 0, 0, FALSE ); iface( "with a wrong size", set, NULL, &none, 5, 0xcccccccc, FALSE );
    iface( "without a structure", set, NULL, &none, 0, good, TRUE ); iface( "without a class", set, NULL, NULL, 0, good, FALSE ); iface( "no list", INVALID_HANDLE_VALUE, NULL, &none, 0, good, FALSE ); iface( "no list, without a size", INVALID_HANDLE_VALUE, NULL, &none, 0, 0, FALSE );

    { DISPLAY_DEVICEA dd = { sizeof(dd) }; EnumDisplayDevicesA( NULL, 0, &dd, 0 ); } /* Wine lists the adapters when somebody looks at the screen */
    own = SetupDiGetClassDevsA( &display, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE );
    while (SetupDiEnumDeviceInterfaces( own, NULL, &display, n, &i )) n++;
    while (SetupDiEnumDeviceInfo( own, m, &dev )) m++;
    SetupDiEnumDeviceInfo( own, 0, &dev );
    printf( "there are adapters: %s\n", n && m ? "yes" : "no" );
    printf( "interfaces, a list with some\n" );
    iface( "the first", own, NULL, &display, 0, good, FALSE ); iface( "the first, without a size", own, NULL, &display, 0, 0, FALSE ); iface( "the first, without a structure", own, NULL, &display, 0, good, TRUE ); iface( "after the last", own, NULL, &display, n, good, FALSE ); iface( "after the last, without a size", own, NULL, &display, n, 0, FALSE ); iface( "after the last, without a structure", own, NULL, &display, n, good, TRUE );
    iface( "of the device, the first", own, &dev, &display, 0, good, FALSE ); iface( "of the device, the first, without a size", own, &dev, &display, 0, 0, FALSE ); iface( "of the device, after the last, without a size", own, &dev, &display, 1, 0, FALSE );
    printf( "devices, a list with some\n" );
    info( "the first", own, 0, gooddev, FALSE ); info( "the first, without a size", own, 0, 0, FALSE ); info( "after the last", own, m, gooddev, FALSE ); info( "after the last, without a size", own, m, 0, FALSE ); info( "after the last, without a structure", own, m, gooddev, TRUE ); info( "no list, without a size", INVALID_HANDLE_VALUE, 0, 0, FALSE );
    SetupDiDestroyDeviceInfoList( own ); SetupDiDestroyDeviceInfoList( set );
    return 0;
}
