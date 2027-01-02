/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <string.h>

/* Rows print: function, case, input, result code, outputs. */

static WCHAR sys_drive = L'C';
static WCHAR long_dir[MAX_PATH];   /* our own folder, removed at the end */
static IShellFolder *desk;
static IShellFolder *sub_sf;
static BYTE empty_buf[8];
static LPCITEMIDLIST empty_pidl = (LPCITEMIDLIST)empty_buf;

/* Wide path from an ASCII template: '@' is the system drive, a leading '$' is our own folder. */
static void mk(const char *tpl, WCHAR *out)
{
    int i, n = 0;

    if (tpl[0] == '$') {
        lstrcpyW(out, long_dir);
        n = lstrlenW(long_dir);
        tpl++;
    }
    for (i = 0; tpl[i]; i++, n++)
        out[n] = tpl[i] == '@' ? sys_drive : (WCHAR)tpl[i];
    out[n] = 0;
}

/* Name of an item id list: its file path class, without any path text. */
static const char *classify(LPCITEMIDLIST pidl)
{
    WCHAR path[MAX_PATH], cmp[MAX_PATH], win[MAX_PATH], root[4];

    if (!SHGetPathFromIDListW(pidl, path))
        return "not a file path";
    GetWindowsDirectoryW(win, MAX_PATH);
    root[0] = sys_drive;
    root[1] = ':';
    root[2] = '\\';
    root[3] = 0;
    if (!lstrcmpiW(path, win)) return "system folder";
    if (!lstrcmpiW(path, root)) return "drive root";
    if (!lstrcmpiW(path, long_dir)) return "temp folder";
    lstrcpyW(cmp, long_dir);
    lstrcatW(cmp, L"\\r8sub");
    if (!lstrcmpiW(path, cmp)) return "temp subfolder";
    lstrcatW(cmp, L"\\file.txt");
    if (!lstrcmpiW(path, cmp)) return "temp file";
    lstrcpyW(cmp, long_dir);
    lstrcatW(cmp, L"\\r8sub\\subdir");
    if (!lstrcmpiW(path, cmp)) return "temp subdir";
    return "other";
}

/* One ParseDisplayName call with a wide path. */
static void parse_wide(const char *id, IShellFolder *sf, const WCHAR *path, int use_attr, DWORD mask)
{
    LPITEMIDLIST pidl = NULL;
    DWORD attr = mask;
    HRESULT hr;
    const char *where;

    hr = IShellFolder_ParseDisplayName(sf, NULL, NULL, (LPWSTR)path, NULL, &pidl,
                                       use_attr ? &attr : NULL);
    if (!pidl) where = "NULL";
    else where = classify(pidl);
    if (use_attr)
        printf("ParseDisplayName: %s: attrin=%08lx: hr=%08lx: pidl=%s: attr=%08lx\n", id,
               (unsigned long)mask, (unsigned long)hr, where, (unsigned long)attr);
    else
        printf("ParseDisplayName: %s: hr=%08lx: pidl=%s\n", id, (unsigned long)hr, where);
    if (pidl)
        CoTaskMemFree(pidl);
}

/* The same, with a template path. */
static void parse_row(const char *id, IShellFolder *sf, const char *tpl, int use_attr, DWORD mask)
{
    WCHAR path[MAX_PATH * 2];

    mk(tpl, path);
    parse_wide(id, sf, path, use_attr, mask);
}

/* GetAttributesOf with one mask; prints the flags it returns. */
static void attrs_row(const char *id, IShellFolder *sf, UINT count, LPCITEMIDLIST *items, DWORD mask)
{
    DWORD flags = mask;
    HRESULT hr;

    hr = IShellFolder_GetAttributesOf(sf, count, items, &flags);
    printf("GetAttributesOf: %s: mask=%08lx: hr=%08lx: flags=%08lx\n", id,
           (unsigned long)mask, (unsigned long)hr, (unsigned long)flags);
}

int main(void)
{
    WCHAR buf[MAX_PATH], tmp[MAX_PATH], path[MAX_PATH * 2], longp[400];
    HANDLE h;
    HRESULT hr;
    LPITEMIDLIST sub_pidl = NULL, my_pidl = NULL, dir_child = NULL;
    LPITEMIDLIST file_child = NULL, hid_child = NULL, dir2_child = NULL;
    IShellFolder *mycomp = NULL;
    LPCITEMIDLIST ee[2], em[2], me[2], dd[2], hf[2], df[2];
    int j;

    setvbuf(stdout, NULL, _IONBF, 0);

    CoInitialize(NULL);
    GetWindowsDirectoryW(buf, MAX_PATH);
    sys_drive = buf[0];
    GetTempPathW(MAX_PATH, buf);
    wsprintfW(tmp, L"%sr8shlb_%u", buf, (UINT)GetCurrentProcessId());
    if (!CreateDirectoryW(tmp, NULL)) {
        printf("setup: own folder not created\n");
        CoUninitialize();
        return 1;
    }
    GetLongPathNameW(tmp, long_dir, MAX_PATH);

    wsprintfW(path, L"%s\\r8sub", long_dir);
    CreateDirectoryW(path, NULL);
    wsprintfW(path, L"%s\\r8sub\\subdir", long_dir);
    CreateDirectoryW(path, NULL);
    wsprintfW(path, L"%s\\r8sub\\subdir2", long_dir);
    CreateDirectoryW(path, NULL);
    wsprintfW(path, L"%s\\r8sub\\file.txt", long_dir);
    h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    wsprintfW(path, L"%s\\r8sub\\hid.txt", long_dir);
    h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_HIDDEN, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);

    hr = SHGetDesktopFolder(&desk);
    if (FAILED(hr)) {
        printf("setup: no desktop folder: %08lx\n", (unsigned long)hr);
        goto cleanup;
    }
    IShellFolder_ParseDisplayName(desk, NULL, NULL, L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}",
                                  NULL, &my_pidl, NULL);
    wsprintfW(path, L"%s\\r8sub", long_dir);
    IShellFolder_ParseDisplayName(desk, NULL, NULL, path, NULL, &sub_pidl, NULL);
    hr = IShellFolder_BindToObject(desk, sub_pidl, NULL, &IID_IShellFolder, (void **)&sub_sf);
    if (FAILED(hr)) {
        printf("setup: no subfolder object: %08lx\n", (unsigned long)hr);
        goto cleanup;
    }
    IShellFolder_ParseDisplayName(sub_sf, NULL, NULL, L"subdir", NULL, &dir_child, NULL);
    IShellFolder_ParseDisplayName(sub_sf, NULL, NULL, L"subdir2", NULL, &dir2_child, NULL);
    IShellFolder_ParseDisplayName(sub_sf, NULL, NULL, L"file.txt", NULL, &file_child, NULL);
    IShellFolder_ParseDisplayName(sub_sf, NULL, NULL, L"hid.txt", NULL, &hid_child, NULL);

    ee[0] = empty_pidl; ee[1] = empty_pidl;
    em[0] = empty_pidl; em[1] = my_pidl;
    me[0] = my_pidl;    me[1] = empty_pidl;
    dd[0] = dir_child;  dd[1] = dir2_child;
    hf[0] = hid_child;  hf[1] = file_child;
    df[0] = dir_child;  df[1] = file_child;

    /* Desktop ParseDisplayName: drive, dot and relative names. */
    parse_row("B01 drive dotdot after missing folder", desk, "@:\\nofile_b\\..", 0, 0);
    parse_row("B02 drive root dotdot", desk, "@:\\..", 0, 0);
    parse_row("B03 drive dotdot in the middle", desk, "@:\\windows\\..\\windows", 0, 0);
    parse_row("B04 drive trailing double backslash", desk, "@:\\windows\\\\", 0, 0);
    parse_row("B05 relative climbs above start", desk, "r8sub\\..\\..\\r8sub", 0, 0);
    parse_row("B06 relative leading backslash", desk, "\\r8sub", 0, 0);
    parse_row("B07 relative double backslash", desk, "r8sub\\\\file.txt", 0, 0);
    parse_row("B08 relative middle dot", desk, "r8sub\\.\\file.txt", 0, 0);
    parse_row("B09 relative file then dotdot", desk, "r8sub\\file.txt\\..", 0, 0);
    parse_row("B10 own folder file then dot", desk, "$\\r8sub\\file.txt\\.", 0, 0);
    parse_row("B11 relative hidden file mask hidden", desk, "r8sub\\hid.txt", 1, 0x00080000);
    parse_row("B12 relative hidden file mask all", desk, "r8sub\\hid.txt", 1, ~0u);

    /* Long drive path with a dot segment: 270 letters in one name. */
    longp[0] = sys_drive;
    longp[1] = ':';
    longp[2] = '\\';
    for (j = 3; j < 273; j++)
        longp[j] = 'a';
    longp[273] = '\\';
    longp[274] = '.';
    longp[275] = 0;
    parse_wide("B13 drive long name then dot", desk, longp, 0, 0);

    /* File-system items: one file with the hidden bit, and pairs of items. */
    attrs_row("G01 hidden file mask hidden", sub_sf, 1, (LPCITEMIDLIST *)&hid_child, 0x00080000);
    attrs_row("G02 hidden file mask all", sub_sf, 1, (LPCITEMIDLIST *)&hid_child, ~0u);
    attrs_row("M01 two folders mask folder", sub_sf, 2, dd, 0x20000000);
    attrs_row("M02 two folders mask all", sub_sf, 2, dd, ~0u);
    attrs_row("M03 hidden file and file mask hidden", sub_sf, 2, hf, 0x00080000);
    attrs_row("M04 hidden file and file mask all", sub_sf, 2, hf, ~0u);
    attrs_row("M05 folder and file mask stream", sub_sf, 2, df, 0x00400000);

    /* Desktop and MyComputer: pairs with empty and MyComputer id lists. */
    attrs_row("E01 desktop two empty mask filesystem", desk, 2, ee, 0x40000000);
    attrs_row("E02 desktop two empty mask stream", desk, 2, ee, 0x00400000);
    attrs_row("E03 desktop empty and mycomputer mask all", desk, 2, em, ~0u);
    attrs_row("E04 desktop mycomputer and empty mask all", desk, 2, me, ~0u);
    hr = IShellFolder_BindToObject(desk, my_pidl, NULL, &IID_IShellFolder, (void **)&mycomp);
    if (SUCCEEDED(hr) && mycomp)
        attrs_row("E05 mycomputer two empty mask all", mycomp, 2, ee, ~0u);

cleanup:
    if (mycomp)
        IShellFolder_Release(mycomp);
    CoTaskMemFree(my_pidl);
    CoTaskMemFree(sub_pidl);
    CoTaskMemFree(dir_child);
    CoTaskMemFree(dir2_child);
    CoTaskMemFree(file_child);
    CoTaskMemFree(hid_child);
    if (sub_sf)
        IShellFolder_Release(sub_sf);
    if (desk)
        IShellFolder_Release(desk);
    wsprintfW(path, L"%s\\r8sub\\file.txt", long_dir);
    DeleteFileW(path);
    wsprintfW(path, L"%s\\r8sub\\hid.txt", long_dir);
    DeleteFileW(path);
    wsprintfW(path, L"%s\\r8sub\\subdir", long_dir);
    RemoveDirectoryW(path);
    wsprintfW(path, L"%s\\r8sub\\subdir2", long_dir);
    RemoveDirectoryW(path);
    wsprintfW(path, L"%s\\r8sub", long_dir);
    RemoveDirectoryW(path);
    RemoveDirectoryW(long_dir);
    CoUninitialize();
    return 0;
}
