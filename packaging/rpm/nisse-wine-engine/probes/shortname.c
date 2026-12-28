/* SPDX-License-Identifier: GPL-2.0-or-later
 * SetFileShortName() (N-927l): Outlook calls it while it starts, and ended because Wine had no such function.
 * Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. */
#include <stdio.h>
#include <windows.h>
typedef BOOL (WINAPI *SETW)(HANDLE, const WCHAR *); typedef BOOL (WINAPI *SETA)(HANDLE, const char *);
static SETW setw; static SETA seta; static WCHAR file[MAX_PATH];
static void one(const char *what, HANDLE h, const WCHAR *name) { BOOL r; SetLastError(0xdeadbeef); r = setw(h, name); printf("%-24s %d %lu\n", what, r, r ? 0 : GetLastError()); }
static HANDLE open(DWORD access) { return CreateFileW(file, access, 7, NULL, OPEN_ALWAYS, FILE_FLAG_BACKUP_SEMANTICS, NULL); }
int main(void)
{
    HANDLE h; BOOL r;
    setw = (SETW)GetProcAddress(GetModuleHandleA("kernel32"), "SetFileShortNameW"); seta = (SETA)GetProcAddress(GetModuleHandleA("kernel32"), "SetFileShortNameA");
    GetTempPathW(MAX_PATH, file); wcscat(file, L"nisse short name.txt");
    h = open(GENERIC_ALL); one("all access", h, L"NISSE~7.TXT"); one("an empty name", h, L""); one("a long name", h, L"much too long.text");
    SetLastError(0xdeadbeef); r = seta(h, "NISSE~7.TXT"); printf("%-24s %d %lu\n", "the A function", r, r ? 0 : GetLastError()); CloseHandle(h);
    h = open(GENERIC_READ); one("only to read", h, L"NISSE~7.TXT"); CloseHandle(h);
    h = open(GENERIC_WRITE | DELETE); one("write and delete", h, L"NISSE~7.TXT"); CloseHandle(h);
    one("no file", NULL, L"NISSE~7.TXT"); one("a bad handle", INVALID_HANDLE_VALUE, L"NISSE~7.TXT"); DeleteFileW(file); return 0;
}
