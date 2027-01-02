/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* What a file folder says about hidden, read-only and mixed items */
#include <stdio.h>
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
static WCHAR dir[MAX_PATH];
static WCHAR *in(const WCHAR *n) { static WCHAR b[4][MAX_PATH * 2]; static int k; k = (k + 1) & 3; lstrcpyW(b[k], dir); lstrcatW(b[k], L"\\"); lstrcatW(b[k], n); return b[k]; }
static void file(const WCHAR *n, DWORD at) { HANDLE h = CreateFileW(in(n), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); CloseHandle(h); if (at) SetFileAttributesW(in(n), at); }
static const char *tail(const WCHAR *s) { static char b[300]; const WCHAR *p = wcsrchr(s, '\\'); WideCharToMultiByte(CP_ACP, 0, p ? p + 1 : s, -1, b, 300, 0, 0); CharLowerA(b); return b; }
int main(void)
{
    static const WCHAR *names[] = { L"plain.txt", L"hidden.txt", L"ro.txt", L"sub", L"hsub", L"other.txt", L"sub2", L"x.lnk" };
    static const DWORD masks[] = { SFGAO_HIDDEN, SFGAO_READONLY, SFGAO_STREAM, SFGAO_FOLDER, SFGAO_FILESYSTEM, SFGAO_CANDELETE, SFGAO_LINK, SFGAO_CANCOPY | SFGAO_CANMOVE, SFGAO_FOLDER | SFGAO_HIDDEN, SFGAO_CANCOPY | SFGAO_CANDELETE | SFGAO_FOLDER, SFGAO_GHOSTED, SFGAO_SYSTEM, 0xffffffff & ~SFGAO_VALIDATE };
    static const int sets[][3] = { {0,-1}, {1,-1}, {2,-1}, {3,-1}, {4,-1}, {7,-1}, {0,5,-1}, {0,3,-1}, {3,0,-1}, {3,6,-1}, {2,2,-1}, {1,1,-1}, {1,0,-1}, {3,4,-1} };
    IShellFolder *desk, *f; LPITEMIDLIST pd, id[8]; int i, k, m; WCHAR self[MAX_PATH];
    setvbuf(stdout, NULL, _IONBF, 0); CoInitialize(0);
    GetTempPathW(MAX_PATH, self); GetLongPathNameW(self, dir, MAX_PATH); wsprintfW(dir + lstrlenW(dir), L"m8a%u", GetCurrentProcessId()); CreateDirectoryW(dir, 0);
    file(L"plain.txt", 0); file(L"other.txt", 0); file(L"hidden.txt", FILE_ATTRIBUTE_HIDDEN); file(L"ro.txt", FILE_ATTRIBUTE_READONLY); file(L"x.lnk", 0);
    CreateDirectoryW(in(L"sub"), 0); CreateDirectoryW(in(L"sub2"), 0); CreateDirectoryW(in(L"sub\\deep"), 0); CreateDirectoryW(in(L"hsub"), 0); SetFileAttributesW(in(L"hsub"), FILE_ATTRIBUTE_HIDDEN);
    GetModuleFileNameW(0, self, MAX_PATH); CopyFileW(self, in(L"self.exe"), 0);
    SHGetDesktopFolder(&desk); pd = ILCreateFromPathW(dir); printf("bind %08lx\n", desk->lpVtbl->BindToObject(desk, pd, 0, &IID_IShellFolder, (void **)&f));
    for (i = 0; i < 8; i++) if (f->lpVtbl->ParseDisplayName(f, 0, 0, (WCHAR *)names[i], 0, &id[i], 0)) printf("parse %d fails\n", i);
    for (i = 0; i < 14; i++)
    {
        LPCITEMIDLIST l[2]; for (k = 0; k < 2 && sets[i][k] >= 0; k++) l[k] = id[sets[i][k]];
        printf("GetAttributesOf: %s", tail(names[sets[i][0]])); if (k == 2) printf(" and %s", tail(names[sets[i][1]])); printf(":");
        for (m = 0; m < 14; m++) { DWORD a = m < 13 ? masks[m] : 0, asked = a; HRESULT hr = f->lpVtbl->GetAttributesOf(f, k, l, &a); printf(" %lx:%lx", asked, a & (asked ? asked : ~0u)); if (hr) printf("(%08lx)", hr); } printf("\n");
    }
    for (i = 0; i < 6; i++)
    {
        static const WCHAR *p[] = { L"hidden.txt", L"ro.txt", L"plain.txt", L"sub", L"sub\\deep", L"x.lnk" }; printf("ParseDisplayName: %s:", tail(p[i]));
        for (m = 0; m < 13; m++) { LPITEMIDLIST q = 0; DWORD a = masks[m]; HRESULT hr = f->lpVtbl->ParseDisplayName(f, 0, 0, (WCHAR *)p[i], 0, &q, &a); printf(" %lx:%lx", masks[m], a & masks[m]); if (hr) printf("(%08lx)", hr); } printf("\n");
    }
    return 0;
}
