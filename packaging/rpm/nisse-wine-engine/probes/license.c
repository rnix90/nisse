/* SPDX-License-Identifier: GPL-2.0-or-later
 * SLInstallLicense (N-927l): Office's installer hands over its license files and stops when one is not taken.
 * For Wine only. On Windows it would add to the computer's own license store, so there it only checks the arguments.
 * What must hold: the file is kept as it was, the same file has the same id, and no product becomes licensed by it. */
#include <stdio.h>
#include <windows.h>
typedef HRESULT (WINAPI *OPEN)(void **);
typedef HRESULT (WINAPI *INSTALL)(void *, UINT, const BYTE *, GUID *);
typedef HRESULT (WINAPI *STATUS)(void *, const GUID *, const GUID *, const WCHAR *, UINT *, void **);
int main(void)
{
    HMODULE m = LoadLibraryA("sppc.dll"); void *h = NULL, *st = NULL; GUID a, b, c; UINT n = 0; HRESULT hr;
    INSTALL install = (INSTALL)GetProcAddress(m, "SLInstallLicense"); STATUS status = (STATUS)GetProcAddress(m, "SLGetLicensingStatusInformation");
    BYTE one[] = "<license>one</license>", two[] = "<license>two</license>", back[100]; char dir[MAX_PATH], path[MAX_PATH]; WIN32_FIND_DATAA fd; HANDLE f; DWORD got; int found = 0;
    if (!GetProcAddress(GetModuleHandleA("ntdll"), "wine_get_version")) { puts("this is Windows: nothing done"); return 0; }
    ((OPEN)GetProcAddress(m, "SLOpen"))(&h);
    printf("no license    %08lx\n", install(h, 10, NULL, &a));
    printf("no size       %08lx\n", install(h, 0, one, &a));
    printf("no id         %08lx\n", install(h, sizeof(one), one, NULL));
    printf("one           %08lx\n", install(h, sizeof(one), one, &a));
    hr = install(h, sizeof(one), one, &b); printf("one again     %08lx same id %d\n", hr, !memcmp(&a, &b, sizeof(a)));
    hr = install(h, sizeof(two), two, &c); printf("two           %08lx other id %d\n", hr, !!memcmp(&a, &c, sizeof(a)));
    GetSystemDirectoryA(dir, MAX_PATH); strcat(dir, "\\spp\\store\\licenses\\"); snprintf(path, MAX_PATH, "%s*", dir);
    f = FindFirstFileA(path, &fd);
    if (f != INVALID_HANDLE_VALUE) do
    {
        HANDLE r; snprintf(path, MAX_PATH, "%s%s", dir, fd.cFileName);
        if (fd.nFileSizeLow != sizeof(one)) continue;
        r = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); ReadFile(r, back, sizeof(back), &got, NULL); CloseHandle(r);
        if (!memcmp(back, one, sizeof(one)) || !memcmp(back, two, sizeof(two))) { found++; DeleteFileA(path); }
    } while (FindNextFileA(f, &fd));
    printf("kept as it was %d\n", found);
    hr = status(h, &a, NULL, NULL, &n, &st); printf("licensed      %d\n", hr == S_OK && n && st && ((int *)st)[4] == 1);
    return 0;
}
