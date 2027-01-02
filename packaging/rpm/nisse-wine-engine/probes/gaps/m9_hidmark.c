/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* What a file says of itself after its attributes were set, hidden and read-only together above all. The archive and normal bits are left out: Wine always gives the first. */
#include <windows.h>
#include <stdio.h>
int main(void)
{
    static const DWORD seq[][3] = { {1,0x80,0}, {2,0x80,0}, {3,0x80,0}, {4,0x80,0}, {7,0x80,0}, {1,3,0x80}, {3,1,0x80}, {3,2,0x80}, {2,3,1}, {1,2,3}, {0x23,0x80,0}, {5,4,6}, {3,3,0x80} };
    WCHAR dir[MAX_PATH], path[MAX_PATH]; int i, j, k; HANDLE h;
    setvbuf(stdout, NULL, _IONBF, 0);
    GetTempPathW(MAX_PATH, dir); lstrcatW(dir, sizeof(void *) == 8 ? L"m9fattr64" : L"m9fattr32"); CreateDirectoryW(dir, NULL); wsprintfW(path, L"%s\\x", dir);
    for (k = 0; k < 1; k++) for (i = 0; i < 13; i++)
    {
        if (k) CreateDirectoryW(path, NULL); else CloseHandle(CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0x80, NULL));
        printf("SetFileAttributes: %s", k ? "dir" : "file");
        for (j = 0; j < 3 && seq[i][j]; j++) { BOOL r = SetFileAttributesW(path, seq[i][j]); printf(" %lx:%d %lx", seq[i][j], r, (GetFileAttributesW(path) & ~0xa0)); }
        printf("\n"); SetFileAttributesW(path, 0x80); if (k) RemoveDirectoryW(path); else DeleteFileW(path);
    }
    for (i = 0; i < 4; i++)
    {
        static const DWORD at[] = { 1, 2, 3, 7 };
        h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, at[i], NULL); printf("CreateFile: new with %lx: %d %lx\n", at[i], h != INVALID_HANDLE_VALUE, (GetFileAttributesW(path) & ~0xa0)); CloseHandle(h);
        SetFileAttributesW(path, 0x80); DeleteFileW(path);
    }
    for (i = 0; i < 2; i++)
    {
        FILE_BASIC_INFO b = {0}; BOOL r; h = CreateFileW(path, i ? FILE_WRITE_ATTRIBUTES : GENERIC_READ | GENERIC_WRITE, 7, NULL, OPEN_ALWAYS, 0x80, NULL); b.FileAttributes = 3;
        r = SetFileInformationByHandle(h, FileBasicInfo, &b, sizeof(b)); printf("SetFileInformationByHandle: 3, access %d: %d %lx\n", i, r, (GetFileAttributesW(path) & ~0xa0)); CloseHandle(h);
        SetFileAttributesW(path, 0x80); DeleteFileW(path);
    }
    RemoveDirectoryW(dir); printf("end\n"); return 0;
}
