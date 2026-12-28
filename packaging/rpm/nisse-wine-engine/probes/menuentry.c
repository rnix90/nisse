/* SPDX-License-Identifier: GPL-2.0-or-later
 * A shortcut in the start menu becomes a menu entry of the desktop (N-927l). Wine only: winemenubuilder notes what it made under HKCU\Software\Wine\MenuFiles.
 * Without patch 0012 there was none, because a message that arrived was taken for a failure. Needs a desktop session (XDG_CURRENT_DESKTOP). */
#define COBJMACROS
#define INITGUID
#include <stdio.h>
#include <windows.h>
#include <shlobj.h>
static int noted(const WCHAR *lnk)
{
    static WCHAR name[4096], data[4096]; DWORD i, n, d; HKEY key; int found = 0;
    if (RegOpenKeyW(HKEY_CURRENT_USER, L"Software\\Wine\\MenuFiles", &key)) return 0;
    for (i = 0; n = 4096, d = sizeof(data), !RegEnumValueW(key, i, name, &n, NULL, NULL, (BYTE *)data, &d); i++) if (!lstrcmpiW(data, lnk)) found = 1;
    RegCloseKey(key); return found;
}
int main(void)
{
    static const WCHAR *names[] = { L"nisse one", L"nisse two", L"nisse three" };
    WCHAR menu[MAX_PATH], lnk[3][MAX_PATH]; IShellLinkW *link; IPersistFile *file; HRESULT hr; int i, t, made = 0;
    CoInitialize(NULL); SHGetFolderPathW(NULL, CSIDL_PROGRAMS, NULL, 0, menu);
    for (i = 0; i < 3; i++) {
        swprintf(lnk[i], MAX_PATH, L"%ls\\%ls.lnk", menu, names[i]);
        hr = CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link); if (FAILED(hr)) return 1;
        IShellLinkW_SetPath(link, L"C:\\windows\\notepad.exe"); IShellLinkW_SetIconLocation(link, L"C:\\windows\\notepad.exe", 0);
        IShellLinkW_QueryInterface(link, &IID_IPersistFile, (void **)&file); hr = IPersistFile_Save(file, lnk[i], TRUE); printf("shortcut %d    %08lx\n", i + 1, hr);
        IPersistFile_Release(file); IShellLinkW_Release(link);
    }
    for (t = 0; t < 60 && made < 3; t++) { Sleep(500); for (made = i = 0; i < 3; i++) made += noted(lnk[i]); }
    printf("menu entries  %d\n", made);
    for (i = 0; i < 3; i++) DeleteFileW(lnk[i]);
    return 0;
}
