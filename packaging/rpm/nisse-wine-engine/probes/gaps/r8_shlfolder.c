/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <string.h>

/* Rows print: label, function, input, result code, outputs. */

#define MYCOMP_NAME "::{20D04FE0-3AEA-1069-A2D8-08002B30309D}"
#define SENTINEL ((LPITEMIDLIST)(ULONG_PTR)1)

static char sys_drive = 'C';
static WCHAR tmp_dir[MAX_PATH];   /* our own folder, removed at the end */
static WCHAR long_dir[MAX_PATH];  /* the same folder with long names */
static WCHAR old_dir[MAX_PATH];
static IShellFolder *desk;
static IShellFolder *mycomp;
static LPITEMIDLIST mycomp_pidl;
static LPITEMIDLIST sub_pidl;
static IShellFolder *sub_sf;
static LPITEMIDLIST dir_child;
static LPITEMIDLIST file_child;
static WCHAR sdir[] = L"subdir";
static WCHAR sfile[] = L"file.txt";
static BYTE empty_buf[8];
static LPCITEMIDLIST empty_pidl = (LPCITEMIDLIST)empty_buf;

/* Template text to path: '@' stands for the system drive letter. */
static void fill_path(const char *tpl, WCHAR *out)
{
    int i;

    for (i = 0; tpl[i]; i++)
        out[i] = tpl[i] == '@' ? (WCHAR)sys_drive : (WCHAR)tpl[i];
    if (tpl[0] == '$') { /* '$' stands for our own folder */
        lstrcpyW(out, long_dir);
        for (i = 0; tpl[i + 1]; i++)
            out[lstrlenW(long_dir) + i] = (WCHAR)tpl[i + 1];
        out[lstrlenW(long_dir) + i] = 0;
        return;
    }
    out[i] = 0;
}

/* Name of an item id list: its file path class, without any path text. */
static const char *classify(LPCITEMIDLIST pidl)
{
    WCHAR path[MAX_PATH], cmp[MAX_PATH], win[MAX_PATH], root[4];

    if (!SHGetPathFromIDListW(pidl, path))
        return "not a file path";
    GetWindowsDirectoryW(win, MAX_PATH);
    root[0] = (WCHAR)sys_drive;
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

static void free_pidl(LPITEMIDLIST pidl)
{
    if (pidl && pidl != SENTINEL)
        CoTaskMemFree(pidl);
}

static HRESULT parse_quiet(const char *tpl, LPITEMIDLIST *out)
{
    WCHAR path[MAX_PATH];

    fill_path(tpl, path);
    return IShellFolder_ParseDisplayName(desk, NULL, NULL, path, NULL, out, NULL);
}

/* Parse a full wide path on the desktop folder, quietly. */
static HRESULT parse_wide(const WCHAR *dir, const WCHAR *tail, LPITEMIDLIST *out)
{
    WCHAR path[MAX_PATH];

    lstrcpyW(path, dir);
    lstrcatW(path, tail);
    return IShellFolder_ParseDisplayName(desk, NULL, NULL, path, NULL, out, NULL);
}

/* One ParseDisplayName call on the desktop folder. Returns the id list it gave. */
static LPITEMIDLIST parse_row(IShellFolder *sf, const char *who, const char *label, const char *tpl, int use_attr, DWORD attr_in)
{
    WCHAR path[MAX_PATH];
    LPITEMIDLIST pidl = SENTINEL;
    DWORD attr = attr_in;
    HRESULT hr;
    const char *where;
    char inbuf[16], outbuf[16];

    fill_path(tpl, path);
    hr = IShellFolder_ParseDisplayName(sf, NULL, NULL, path, NULL, &pidl,
                                       use_attr ? &attr : NULL);
    if (use_attr) {
        sprintf(inbuf, "%08lx", (unsigned long)attr_in);
        sprintf(outbuf, "%08lx", (unsigned long)attr);
    } else {
        strcpy(inbuf, "none");
        strcpy(outbuf, "none");
    }
    if (pidl == SENTINEL) where = "unchanged";
    else if (!pidl) where = "NULL";
    else where = classify(pidl);
    printf("%s %s.ParseDisplayName: %s: attrin=%s: hr=%08lx: pidl=%s: attr=%s\n",
           label, who, tpl, inbuf, (unsigned long)hr, where, outbuf);
    if (FAILED(hr)) {
        free_pidl(pidl);
        return NULL;
    }
    return pidl;
}

static void attrs_row(const char *label, const char *who, IShellFolder *sf,
                      const char *items_name, UINT count, LPCITEMIDLIST *items, DWORD mask)
{
    DWORD flags = mask;
    HRESULT hr;

    hr = IShellFolder_GetAttributesOf(sf, count, items, &flags);
    printf("%s %s.GetAttributesOf: items=%s: mask=%08lx: hr=%08lx: flags=%08lx\n",
           label, who, items_name, (unsigned long)mask, (unsigned long)hr, (unsigned long)flags);
}

int main(void)
{
    WCHAR buf[MAX_PATH], path[MAX_PATH];
    HANDLE h;
    HRESULT hr;
    LPCITEMIDLIST e1[1], e2[2], dc1[1], fc1[1], dfc[2], fdc[2], my1[1];
    LPITEMIDLIST pidl;

    setvbuf(stdout, NULL, _IONBF, 0);

    CoInitialize(NULL);
    GetWindowsDirectoryW(buf, MAX_PATH);
    sys_drive = (char)buf[0];
    GetCurrentDirectoryW(MAX_PATH, old_dir);
    GetTempPathW(MAX_PATH, buf);
    wsprintfW(tmp_dir, L"%sr8shl_%u", buf, (UINT)GetCurrentProcessId());
    if (!CreateDirectoryW(tmp_dir, NULL)) {
        printf("setup: own folder not created\n");
        CoUninitialize();
        return 1;
    }
    SetCurrentDirectoryW(tmp_dir);
    GetLongPathNameW(tmp_dir, long_dir, MAX_PATH);
    CreateDirectoryW(L"r8sub", NULL);
    CreateDirectoryW(L"r8sub\\subdir", NULL);
    h = CreateFileW(L"r8sub\\file.txt", GENERIC_WRITE, 0, NULL, CREATE_NEW,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
    hr = SHGetDesktopFolder(&desk);
    if (FAILED(hr)) {
        printf("setup: no desktop folder: %08lx\n", (unsigned long)hr);
        goto cleanup;
    }
    parse_quiet(MYCOMP_NAME, &mycomp_pidl);
    parse_wide(long_dir, L"\\r8sub", &sub_pidl);
    hr = IShellFolder_BindToObject(desk, sub_pidl, NULL, &IID_IShellFolder, (void **)&sub_sf);
    if (FAILED(hr)) {
        printf("setup: no subfolder object: %08lx\n", (unsigned long)hr);
        goto cleanup;
    }
    IShellFolder_ParseDisplayName(sub_sf, NULL, NULL, sdir, NULL, &dir_child, NULL);
    IShellFolder_ParseDisplayName(sub_sf, NULL, NULL, sfile, NULL, &file_child, NULL);

    e1[0] = empty_pidl;
    e2[0] = empty_pidl;
    e2[1] = empty_pidl;
    my1[0] = mycomp_pidl;
    dc1[0] = dir_child;
    fc1[0] = file_child;
    dfc[0] = dir_child;
    dfc[1] = file_child;
    fdc[0] = file_child;
    fdc[1] = dir_child;

    /* Cause 1: ParseDisplayName path strings on the desktop folder. */
    pidl = parse_row(desk, "Desktop", "P01", "@:\\", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P02", "@:\\\\", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P03", "@:\\windows", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P04", "@:\\windows\\", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P05", "@:\\windows\\\\", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P06", "@:\\windows\\.", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P07", "@:\\windows\\..", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P08", "@:\\windows\\\\x", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P09", ".", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P10", "..", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P11", "@:", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P12", "@:/", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P13", "@:fake", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P14", "@:\\windows\\nofile", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P15", "r8sub", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P16", "r8sub\\", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P17", "r8sub\\file.txt", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P18", "r8sub\\nofile.txt", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P19", "r8sub/file.txt", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P20", "r8sub\\.", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P21", "sub/dir", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P22", "r8sub\\..", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P23", "http:", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P24", "xx:", 0, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "P25", "@:\\windows/x", 0, 0); free_pidl(pidl);

    /* Cause 2: file-system folder children, ParseDisplayName and GetAttributesOf. */
    pidl = parse_row(sub_sf, "SubFolder", "F01", "subdir", 0, 0); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F02", "subdir", 1, ~0u); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F03", "subdir", 1, 0); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F04", "subdir", 1, 0x1); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F05", "subdir", 1, 0x2); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F06", "subdir", 1, 0x4); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F07", "subdir", 1, 0x20); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F08", "subdir", 1, 0x40); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F09", "subdir", 1, SFGAO_FOLDER); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F10", "subdir", 1, 0x80000000u); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F11", "subdir", 1, 0x10); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F12", "subdir", 1, 0x8); free_pidl(pidl);
    pidl = parse_row(sub_sf, "SubFolder", "F13", "subdir", 1, 0x100); free_pidl(pidl);
    attrs_row("G01", "SubFolder", sub_sf, "subdir", 1, dc1, ~0u);
    attrs_row("G02", "SubFolder", sub_sf, "subdir", 1, dc1, 0);
    attrs_row("G03", "SubFolder", sub_sf, "subdir", 1, dc1, 0x1);
    attrs_row("G04", "SubFolder", sub_sf, "subdir", 1, dc1, 0x2);
    attrs_row("G05", "SubFolder", sub_sf, "subdir", 1, dc1, 0x4);
    attrs_row("G06", "SubFolder", sub_sf, "subdir", 1, dc1, 0x20);
    attrs_row("G07", "SubFolder", sub_sf, "subdir", 1, dc1, 0x40);
    attrs_row("G08", "SubFolder", sub_sf, "subdir", 1, dc1, SFGAO_FOLDER);
    attrs_row("G09", "SubFolder", sub_sf, "subdir", 1, dc1, 0x80000000u);
    attrs_row("G10", "SubFolder", sub_sf, "subdir", 1, dc1, 0x10);
    attrs_row("G11", "SubFolder", sub_sf, "subdir", 1, dc1, 0x8);
    attrs_row("H01", "SubFolder", sub_sf, "file.txt", 1, fc1, ~0u);
    attrs_row("H02", "SubFolder", sub_sf, "file.txt", 1, fc1, 0);
    attrs_row("H03", "SubFolder", sub_sf, "file.txt", 1, fc1, SFGAO_FOLDER);
    attrs_row("H04", "SubFolder", sub_sf, "file.txt", 1, fc1, 0x2);
    attrs_row("H05", "SubFolder", sub_sf, "file.txt", 1, fc1, 0x10);
    attrs_row("M01", "SubFolder", sub_sf, "subdir+file.txt", 2, dfc, ~0u);
    attrs_row("M02", "SubFolder", sub_sf, "subdir+file.txt", 2, dfc, 0);
    attrs_row("M03", "SubFolder", sub_sf, "subdir+file.txt", 2, dfc, 0x2);
    attrs_row("M04", "SubFolder", sub_sf, "subdir+file.txt", 2, dfc, 0x20);
    attrs_row("M05", "SubFolder", sub_sf, "file.txt+subdir", 2, fdc, 0x2);
    attrs_row("M06", "SubFolder", sub_sf, "subdir+file.txt", 2, dfc, 0x10);
    attrs_row("M07", "SubFolder", sub_sf, "subdir+file.txt", 2, dfc, 0x4);

    /* Cause 3: GetAttributesOf and ParseDisplayName on the desktop and MyComputer: masks. */
    attrs_row("D01", "Desktop", desk, "none", 0, NULL, ~0u);
    attrs_row("D02", "Desktop", desk, "none", 0, NULL, 0);
    attrs_row("D03", "Desktop", desk, "none", 0, NULL, SFGAO_FOLDER);
    attrs_row("D04", "Desktop", desk, "none", 0, NULL, 0x1);
    attrs_row("D05", "Desktop", desk, "none", 0, NULL, 0x4);
    attrs_row("D06", "Desktop", desk, "none", 0, NULL, 0x40000000);
    attrs_row("D07", "Desktop", desk, "none", 0, NULL, 0x80000000u);
    attrs_row("D08", "Desktop", desk, "none", 0, NULL, 0x20);
    attrs_row("D09", "Desktop", desk, "empty", 1, e1, ~0u);
    attrs_row("D10", "Desktop", desk, "empty", 1, e1, 0);
    attrs_row("D11", "Desktop", desk, "empty", 1, e1, SFGAO_FOLDER);
    attrs_row("D12", "Desktop", desk, "empty", 1, e1, 0x4);
    attrs_row("D13", "Desktop", desk, "empty x2", 2, e2, ~0u);
    attrs_row("D14", "Desktop", desk, "empty x2", 2, e2, 0);
    attrs_row("D15", "Desktop", desk, "empty x2", 2, e2, 0x4);
    attrs_row("D16", "Desktop", desk, "mycomputer", 1, my1, ~0u);
    attrs_row("D17", "Desktop", desk, "mycomputer", 1, my1, 0x4);
    attrs_row("D18", "Desktop", desk, "mycomputer", 1, my1, SFGAO_FOLDER);
    pidl = parse_row(desk, "Desktop", "C02", MYCOMP_NAME, 1, ~0u); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "C03", MYCOMP_NAME, 1, 0); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "C04", MYCOMP_NAME, 1, SFGAO_FOLDER); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "C05", MYCOMP_NAME, 1, 0x1); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "C06", MYCOMP_NAME, 1, 0x4); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "C07", MYCOMP_NAME, 1, 0x20); free_pidl(pidl);
    pidl = parse_row(desk, "Desktop", "C08", MYCOMP_NAME, 1, 0x80000000u); free_pidl(pidl);
    hr = IShellFolder_BindToObject(desk, mycomp_pidl, NULL, &IID_IShellFolder, (void **)&mycomp);
    printf("C09 Desktop.BindToObject: MYCOMP: hr=%08lx: object=%s\n",
           (unsigned long)hr, mycomp ? "yes" : "NULL");
    if (SUCCEEDED(hr) && mycomp) {
        attrs_row("C10", "MyComputer", mycomp, "empty", 1, e1, ~0u);
        attrs_row("C11", "MyComputer", mycomp, "empty", 1, e1, 0);
        attrs_row("C12", "MyComputer", mycomp, "empty", 1, e1, 0x4);
        attrs_row("C13", "MyComputer", mycomp, "empty", 1, e1, SFGAO_FOLDER);
        attrs_row("C14", "MyComputer", mycomp, "none", 0, NULL, ~0u);
        attrs_row("C15", "MyComputer", mycomp, "none", 0, NULL, 0);
        attrs_row("C16", "MyComputer", mycomp, "none", 0, NULL, 0x4);
        IShellFolder_Release(mycomp);
    }

cleanup:
    free_pidl(mycomp_pidl);
    free_pidl(sub_pidl);
    free_pidl(dir_child);
    free_pidl(file_child);
    if (sub_sf)
        IShellFolder_Release(sub_sf);
    if (desk)
        IShellFolder_Release(desk);
    SetCurrentDirectoryW(old_dir);
    wsprintfW(path, L"%s\\r8sub\\file.txt", long_dir);
    DeleteFileW(path);
    wsprintfW(path, L"%s\\r8sub\\subdir", long_dir);
    RemoveDirectoryW(path);
    wsprintfW(path, L"%s\\r8sub", long_dir);
    RemoveDirectoryW(path);
    RemoveDirectoryW(long_dir);
    CoUninitialize();
    return 0;
}
