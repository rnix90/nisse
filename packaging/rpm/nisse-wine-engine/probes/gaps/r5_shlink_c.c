/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <objbase.h>

static const char *yn(int v)
{
    return v ? "yes" : "no";
}

/* case-insensitive check that path ends with tail */
static int same_tail(const WCHAR *path, const WCHAR *tail)
{
    size_t n = wcslen(path), m = wcslen(tail);
    size_t i;

    if (n < m)
        return 0;
    for (i = 0; i < m; i++)
        if (towlower(path[n - m + i]) != towlower(tail[i]))
            return 0;
    return 1;
}

static int is_absolute(const WCHAR *path)
{
    return (path[0] && path[1] == ':') || (path[0] == '\\' && path[1] == '\\');
}

static void set_case(IShellLinkW *sl, const WCHAR *input, WCHAR *out, size_t count, HRESULT *hr)
{
    out[0] = 0;
    *hr = IShellLinkW_SetPath(sl, input);
    if (*hr == S_OK)
        IShellLinkW_GetPath(sl, out, (int)count, NULL, SLGP_RAWPATH);
}

int main(void)
{
    IShellLinkW *sl = NULL;
    WCHAR buf[MAX_PATH], sysdir[MAX_PATH], input[MAX_PATH];
    HRESULT hr;
    SHSTOCKICONINFO sii;
    UINT i;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);

    hr = CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                          &IID_IShellLinkW, (void **)&sl);
    if (FAILED(hr) || !sl)
    {
        printf("IShellLinkW: create failed\n");
        CoUninitialize();
        return 1;
    }

    /* bare program name that is on the search path */
    set_case(sl, L"cmd.exe", buf, MAX_PATH, &hr);
    printf("IShellLinkW: SetPath(cmd.exe) returns S_OK: %s\n", yn(hr == S_OK));
    printf("IShellLinkW: SetPath(cmd.exe) gives an absolute path: %s\n", yn(is_absolute(buf)));
    printf("IShellLinkW: SetPath(cmd.exe) gives a path in system32: %s\n",
           yn(same_tail(buf, L"\\system32\\cmd.exe")));

    /* bare name with no extension that is on the search path */
    set_case(sl, L"cmd", buf, MAX_PATH, &hr);
    printf("IShellLinkW: SetPath(cmd) gives a path in system32: %s\n",
           yn(same_tail(buf, L"\\system32\\cmd.exe")));

    /* relative names that do not exist: the path becomes absolute */
    set_case(sl, L"r5_no_such_dir\\no_such_file.txt", buf, MAX_PATH, &hr);
    printf("IShellLinkW: SetPath(r5_no_such_dir\\no_such_file.txt) gives an absolute path: %s\n",
           yn(is_absolute(buf)));
    printf("IShellLinkW: SetPath(r5_no_such_dir\\no_such_file.txt) keeps the tail: %s\n",
           yn(same_tail(buf, L"\\r5_no_such_dir\\no_such_file.txt")));

    set_case(sl, L"r5_no_such_file.txt", buf, MAX_PATH, &hr);
    printf("IShellLinkW: SetPath(r5_no_such_file.txt) gives an absolute path: %s\n",
           yn(is_absolute(buf)));

    /* drive letter and case of the rest of a missing path */
    set_case(sl, L"c:\\r5_no_such_dir\\Mixed.Txt", buf, MAX_PATH, &hr);
    printf("IShellLinkW: SetPath(c:\\r5_no_such_dir\\Mixed.Txt) returns S_OK: %s\n", yn(hr == S_OK));
    printf("IShellLinkW: SetPath(c:\\r5_no_such_dir\\Mixed.Txt) gives C:\\r5_no_such_dir\\Mixed.Txt: %s\n",
           yn(wcscmp(buf, L"C:\\r5_no_such_dir\\Mixed.Txt") == 0));

    /* an existing file given with a lower case drive letter */
    GetSystemDirectoryW(sysdir, MAX_PATH);
    wcscpy(input, sysdir);
    wcscat(input, L"\\notepad.exe");
    if (input[0] >= 'A' && input[0] <= 'Z')
        input[0] += 'a' - 'A';
    set_case(sl, input, buf, MAX_PATH, &hr);
    printf("IShellLinkW: SetPath(existing file, lower case drive) returns S_OK: %s\n", yn(hr == S_OK));
    printf("IShellLinkW: SetPath(existing file, lower case drive) gives an upper case drive: %s\n",
           yn(buf[0] >= 'A' && buf[0] <= 'Z'));

    /* SHGetStockIconInfo with an id past the last one */
    for (i = 1; i < 2; i++)
    {
        SHSTOCKICONID id = i == 0 ? (SHSTOCKICONID)SIID_MAX_ICONS : (SHSTOCKICONID)-1;
        int j;

        memset(&sii, 0, sizeof(sii));
        for (j = 0; j < MAX_PATH; j++)
            sii.szPath[j] = L'#';
        sii.cbSize = sizeof(sii);
        hr = SHGetStockIconInfo(id, SHGSI_ICONLOCATION, &sii);
        printf("SHGetStockIconInfo: bad id %s returns E_INVALIDARG: %s\n",
               i == 0 ? "SIID_MAX_ICONS" : "-1", yn(hr == E_INVALIDARG));
        printf("SHGetStockIconInfo: bad id %s gives iSysImageIndex -1: %s\n",
               i == 0 ? "SIID_MAX_ICONS" : "-1", yn(sii.iSysImageIndex == -1));
        printf("SHGetStockIconInfo: bad id %s gives iIcon -1: %s\n",
               i == 0 ? "SIID_MAX_ICONS" : "-1", yn(sii.iIcon == -1));
        printf("SHGetStockIconInfo: bad id %s leaves szPath empty: %s\n",
               i == 0 ? "SIID_MAX_ICONS" : "-1", yn(sii.szPath[0] == 0));
    }

    IShellLinkW_Release(sl);
    CoUninitialize();
    return 0;
}
