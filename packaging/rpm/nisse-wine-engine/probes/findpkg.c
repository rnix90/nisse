/* SPDX-License-Identifier: GPL-2.0-or-later
 * FindPackagesByPackageFamily() (N-927m): Teams looks for packages while it starts, and ended because Wine had no such function.
 * Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. It asks for a family that nobody has. */
#include <stdio.h>
#include <windows.h>
typedef LONG (WINAPI *FIND)(const WCHAR *, UINT32, UINT32 *, WCHAR **, UINT32 *, WCHAR *, UINT32 *);
int main(void)
{
    static const WCHAR *none = L"nisse.nobody_8wekyb3d8bbwe"; static WCHAR buf[4096], *names[64]; UINT32 props[64], n, len; int i; LONG r; char t[40];
    FIND f = (FIND)GetProcAddress(GetModuleHandleA("kernel32"), "FindPackagesByPackageFamily");
#define SHOW(what, call) n = 64; len = 4096; r = call; printf("%-24s %ld count %u length %u\n", what, r, n, len)
    for (i = 0; i < 14; i++) { static const UINT32 fl[] = { 0, 1, 2, 8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x20000, 0x40000, 0x10000, 0x30, 0x80000000 }; sprintf(t, "filter %x", fl[i]); SHOW(t, f(none, fl[i], &n, names, &len, buf, props)); }
    SHOW("no family", f(NULL, 0x10, &n, names, &len, buf, props)); SHOW("no real family", f(L"just words", 0x10, &n, names, &len, buf, props));
    SHOW("no count", f(none, 0x10, NULL, names, &len, buf, props)); SHOW("no length", f(none, 0x10, &n, names, NULL, buf, props)); SHOW("no names", f(none, 0x10, &n, NULL, &len, buf, props)); SHOW("no buffer", f(none, 0x10, &n, names, &len, NULL, props));
    SHOW("no properties", f(none, 0x10, &n, names, &len, buf, NULL)); n = len = 0; r = f(none, 0x10, &n, NULL, &len, NULL, NULL); printf("%-24s %ld count %u length %u\n", "only asking how many", r, n, len);
    return 0;
}
