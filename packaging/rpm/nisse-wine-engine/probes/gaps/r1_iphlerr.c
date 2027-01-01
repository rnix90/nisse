/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <windows.h>
#include <stdio.h>
int main(void)
{
    DWORD (WINAPI *f)(ULONG, WCHAR *, DWORD *) = (void *)GetProcAddress(LoadLibraryA("iphlpapi.dll"), "GetIpErrorString");
    ULONG i;
    if (!f) { printf("GetIpErrorString: missing\n"); return 0; }
    for (i = 0; i < 11300; i++)
    {
        WCHAR b[300] = {0}; DWORD n = 299, r = f(i, b, &n);
        if (i && i < 10995) { if (r || wcscmp(b, L"General failure. ")) printf("GetIpErrorString(%lu): %lu \"%ls\"\n", i, r, b); continue; }
        if (wcscmp(b, L"General failure. ") || r) printf("GetIpErrorString(%lu): %lu \"%ls\"\n", i, r, b);
    }
    return 0;
}
