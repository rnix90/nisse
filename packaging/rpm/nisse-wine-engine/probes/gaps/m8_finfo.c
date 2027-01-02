/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* What SHGetFileInfo returns, clears and leaves, the place of an icon, and FO_DELETE of paths that cannot be */
#include <stdio.h>
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
static WCHAR dir[MAX_PATH];
static WCHAR *in(const WCHAR *n) { static WCHAR b[4][MAX_PATH * 2]; static int k; k = (k + 1) & 3; lstrcpyW(b[k], dir); lstrcatW(b[k], L"\\"); lstrcatW(b[k], n); return b[k]; }
static void file(const WCHAR *n) { HANDLE h = CreateFileW(in(n), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); CloseHandle(h); }
static const char *ptr(HICON h) { return h == (HICON)(ULONG_PTR)0xcfcfcfcfcfcfcfcfull ? "kept" : h ? "set" : "0"; }
static const char *num(DWORD v) { return v == 0xcfcfcfcf ? "kept" : v ? "set" : "0"; }
static void reg(const char *k, const char *v) { HKEY h; char p[200]; sprintf(p, "Software\\Classes\\%s", k); RegCreateKeyExA(HKEY_CURRENT_USER, p, 0, 0, 0, KEY_ALL_ACCESS, 0, &h, 0); RegSetValueExA(h, 0, 0, REG_SZ, (const BYTE *)v, strlen(v) + 1); RegCloseKey(h); }
int main(void)
{
    static const struct { const char *n; UINT f; } fl[] = { {"icon",SHGFI_ICON}, {"attr",SHGFI_ATTRIBUTES}, {"name",SHGFI_DISPLAYNAME}, {"type",SHGFI_TYPENAME}, {"index",SHGFI_SYSICONINDEX}, {"none",0}, {"exetype",SHGFI_EXETYPE}, {"icon+name",SHGFI_ICON|SHGFI_DISPLAYNAME} };
    static const WCHAR *what[] = { L"plain.txt", L"sub", L"missing.txt" }; static const char *wn[] = { "file", "folder", "missing" };
    static const WCHAR *loc[] = { L"sub", L"self.exe", L"x.m8one", L"x.m8two", L"x.m8nothing", L"missing.m8one" }; int i, j, m; WCHAR self[MAX_PATH];
    setvbuf(stdout, NULL, _IONBF, 0); CoInitialize(0);
    GetTempPathW(MAX_PATH, self); GetLongPathNameW(self, dir, MAX_PATH); wsprintfW(dir + lstrlenW(dir), L"m8f%u", GetCurrentProcessId()); CreateDirectoryW(dir, 0);
    reg(".m8one", "m8one"); reg("m8one\\DefaultIcon", "C:\\windows\\system32\\shell32.dll,3"); reg(".m8two", "m8two"); reg("m8two\\DefaultIcon", "%1");
    file(L"plain.txt"); file(L"x.m8one"); file(L"x.m8two"); file(L"x.m8nothing"); CreateDirectoryW(in(L"sub"), 0); GetModuleFileNameW(0, self, MAX_PATH); CopyFileW(self, in(L"self.exe"), 0);
    for (i = 0; i < 3; i++) for (j = 0; j < 8; j++) for (m = 0; m < 4; m++)
    {
        UINT fg = fl[j].f | (m & 1 ? SHGFI_USEFILEATTRIBUTES : 0); DWORD_PTR r; char path[MAX_PATH]; SHFILEINFOW w; SHFILEINFOA s; memset(&w, 0xcf, sizeof(w)); memset(&s, 0xcf, sizeof(s));
        printf("SHGetFileInfo: %c %s %s%s:", m & 2 ? 'A' : 'W', wn[i], fl[j].n, m & 1 ? " use" : "");
        if (!(m & 2)) { r = SHGetFileInfoW(in(what[i]), 0, &w, sizeof(w), fg); printf(" %s i:%s x:%s a:%s n:%s t:%s\n", r ? "yes" : "no", ptr(w.hIcon), w.iIcon == 0xcfcfcfcf ? "kept" : "set", num(w.dwAttributes), w.szDisplayName[0] == 0xcfcf ? "kept" : w.szDisplayName[0] ? "set" : "empty", w.szTypeName[0] == 0xcfcf ? "kept" : w.szTypeName[0] ? "set" : "empty"); }
        else { WideCharToMultiByte(CP_ACP, 0, in(what[i]), -1, path, MAX_PATH, 0, 0); r = SHGetFileInfoA(path, 0, &s, sizeof(s), fg); printf(" %s i:%s x:%s a:%s n:%s t:%s\n", r ? "yes" : "no", ptr(s.hIcon), s.iIcon == 0xcfcfcfcf ? "kept" : "set", num(s.dwAttributes), (BYTE)s.szDisplayName[0] == 0xcf ? "kept" : s.szDisplayName[0] ? "set" : "empty", (BYTE)s.szTypeName[0] == 0xcf ? "kept" : s.szTypeName[0] ? "set" : "empty"); }
    }
    for (i = 0; i < 6; i++) for (m = 0; m < 4; m++)
    {
        SHFILEINFOW w; WCHAR *p; DWORD_PTR r; memset(&w, 0xcf, sizeof(w)); r = SHGetFileInfoW(in(loc[i]), i ? 0 : 0x10, &w, sizeof(w), SHGFI_ICONLOCATION | (m & 1 ? SHGFI_USEFILEATTRIBUTES : 0) | (m & 2 ? SHGFI_DISPLAYNAME : 0));
        CharLowerW(w.szDisplayName); p = wcsrchr(w.szDisplayName, '\\'); printf("SHGetFileInfo: icon place %ls%s%s: %s", loc[i], m & 1 ? " use" : "", m & 2 ? " name" : "", r ? "yes" : "no"); if (w.szDisplayName[0] == 0xcfcf) printf(" kept"); else printf(" %s%ls", p ? "path " : "", p ? p + 1 : w.szDisplayName); if (i == 2 || i == 5) printf(" %d", w.iIcon); printf("\n");
    }
    for (i = 0; i < 4; i++) { SHFILEINFOW w; static const WCHAR *bare[] = { L"nonexist.exe", L"nonexist.txt", L"", L"c:\\" }; for (m = 0; m < 4; m++) printf("SHGetFileInfo: exetype use bare %d attributes %x%s: %lu\n", i, m & 1 ? 0x10 : 0, m & 2 ? " small" : "", (DWORD)SHGetFileInfoW(bare[i], m & 1 ? 0x10 : 0, &w, sizeof(w), SHGFI_EXETYPE | SHGFI_USEFILEATTRIBUTES | (m & 2 ? SHGFI_SMALLICON : 0))); }
    for (i = 0; i < 6; i++)
    {
        static const WCHAR *del[] = { L"plain.txt\\x.txt", L"nodir\\x.txt", L"missing.txt", L"*.nix", L"nodir\\*.txt", L"sub" }; SHFILEOPSTRUCTW op = { 0 }; WCHAR from[MAX_PATH * 2]; int r;
        memset(from, 0, sizeof(from)); lstrcpyW(from, in(L"other.txt")); lstrcpyW(from + lstrlenW(from) + 1, in(del[i])); file(L"other.txt");
        op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_NO_UI; r = SHFileOperationW(&op); printf("SHFileOperation: delete other.txt and %ls: %x aborted %d, other.txt %s, sub %s\n", del[i], r, op.fAnyOperationsAborted, GetFileAttributesW(in(L"other.txt")) == ~0u ? "gone" : "there", GetFileAttributesW(in(L"sub")) == ~0u ? "gone" : "there");
    }
    RegDeleteTreeA(HKEY_CURRENT_USER, "Software\\Classes\\.m8one"); RegDeleteTreeA(HKEY_CURRENT_USER, "Software\\Classes\\m8one"); RegDeleteTreeA(HKEY_CURRENT_USER, "Software\\Classes\\.m8two"); RegDeleteTreeA(HKEY_CURRENT_USER, "Software\\Classes\\m8two");
    return 0;
}
