/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
static DWORD (WINAPI *conv)(ULONG, UINT8 *);
int main(void)
{
    static const ULONG m[] = {0, 0xff, 0xffff, 0xffffffff, 0xff00ffff, 0x80, 1, 0xf0ff};
    int i;
    conv = (void *)GetProcAddress(LoadLibraryA("iphlpapi.dll"), "ConvertIpv4MaskToLength");
    if (!conv) { printf("missing\n"); return 0; }
    for (i = 0; i < 8; i++) { UINT8 l = 77; DWORD r = conv(m[i], &l); printf("%08lx: %lu, %u\n", m[i], r, l); }
    return 0;
}
