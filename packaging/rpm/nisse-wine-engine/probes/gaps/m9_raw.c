/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* Attributes a folder gives for hidden and read-only files, as they come back, without a mask over them. */
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
int main(void)
{
    static const WCHAR *name[] = { L"plain.txt", L"hidden.txt", L"ro.txt", L"both.txt" };
    static const DWORD attr[] = { 0x80, 2, 1, 3 }, mask[] = { 0x10000, 0x40000, 0x80000, 0xc0000, 0x8000, 0x100000, 0x400000, 0x20, 0x40000000, 0x20400020, 1, 0x20000000 };
    WCHAR dir[MAX_PATH], path[MAX_PATH]; IShellFolder *desk, *f; ITEMIDLIST *p, *c; int i, j; HRESULT hr;
    setvbuf(stdout, NULL, _IONBF, 0); CoInitialize(NULL);
    GetTempPathW(MAX_PATH, path); GetLongPathNameW(path, dir, MAX_PATH); lstrcatW(dir, sizeof(void *) == 8 ? L"m9raw64" : L"m9raw32"); CreateDirectoryW(dir, NULL);
    SHGetDesktopFolder(&desk); hr = IShellFolder_ParseDisplayName(desk, NULL, NULL, dir, NULL, &p, NULL);
    if (hr || (hr = IShellFolder_BindToObject(desk, p, NULL, &IID_IShellFolder, (void **)&f))) { printf("setup %08lx\n", hr); return 1; }
    for (i = 0; i < 4; i++)
    {
        wsprintfW(path, L"%s\\%s", dir, name[i]); CloseHandle(CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0x80, NULL)); SetFileAttributesW(path, attr[i]);
        hr = IShellFolder_ParseDisplayName(f, NULL, NULL, (WCHAR *)name[i], NULL, &c, NULL);
        for (j = 0; j < 12; j++) { DWORD a = mask[j]; hr = IShellFolder_GetAttributesOf(f, 1, (const ITEMIDLIST **)&c, &a); printf("GetAttributesOf: %ls asked %lx: %08lx %lx\n", name[i], mask[j], hr, a); }
        SetFileAttributesW(path, 0x80); DeleteFileW(path);
    }
    RemoveDirectoryW(dir); printf("end\n"); return 0;
}
