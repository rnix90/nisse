/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define COBJMACROS
#include <initguid.h>
#include <stdio.h>
#include <windows.h>
#include <shlobj.h>
static void rep(WCHAR *s, const WCHAR *what, const WCHAR *by)
{
    size_t n = wcslen(what); WCHAR t[600];
    if (n && !_wcsnicmp(s, what, n)) { wcscpy(t, by); wcscat(t, s + n); wcscpy(s, t); }
}
int main(void)
{
    static const WCHAR *n[] = {L"r5dir\\no.txt", L"r5.txt", L"r5", L".\\r5.txt", L"\\r5.txt", L"..\\..\\r5.txt", L"c:/r5dir/x", L"c:r5dir\\x.txt", L"r5\\", L"r5dir\\sub\\", L"q:r5.txt", L"%windir%\\system32\\cmd.exe", L"%r5nope%\\x", L"r5%x.txt", L"r5dir\\%x%", L"%windir%",
        L"cmd", L"cmd.exe", L"c:\\windows\\system32\\cmd", L"windows\\system32\\cmd", L"c:\\r5dir\\..\\x", L"C:", L"c:\\", L"r5.lnk", L"\\\\srv\\share\\x", L"\"cmd.exe\"", L"\"r5 a\\b.txt\"", L"here.txt", L"sub\\there.txt"};
    WCHAR cwd[MAX_PATH], desk[MAX_PATH], sys[MAX_PATH], win[MAX_PATH], b[600]; int i; IShellLinkW *sl; HRESULT hr;
    setvbuf(stdout, NULL, _IONBF, 0); CoInitialize(NULL);
    GetTempPathW(MAX_PATH, cwd); wcscat(cwd, L"r5cwd"); CreateDirectoryW(cwd, NULL); SetCurrentDirectoryW(cwd); GetCurrentDirectoryW(MAX_PATH, cwd); CreateDirectoryW(L"sub", NULL); (DefineDosDeviceW(0, L"Q:", cwd)); (SetCurrentDirectoryW(L"Q:\\sub"));
    CloseHandle(CreateFileW(L"here.txt", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0)); CloseHandle(CreateFileW(L"sub\\there.txt", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0)); CloseHandle(CreateFileW(L"sub\\run.exe", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk); GetSystemDirectoryW(sys, MAX_PATH); GetWindowsDirectoryW(win, MAX_PATH);
    for (i = 0; i < ARRAYSIZE(n); i++)
    {
        CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl);
        hr = IShellLinkW_SetPath(sl, n[i]); wcscpy(b, L"-"); IShellLinkW_GetPath(sl, b, MAX_PATH, NULL, SLGP_RAWPATH);
        rep(b, cwd, L"CWD"); rep(b, desk, L"DESK"); rep(b, sys, L"SYS"); rep(b, win, L"WIN"); printf("IShellLinkW: %ls -> %08lx %ls\n", n[i], hr, b); IShellLinkW_Release(sl);
    }
    SetCurrentDirectoryW(cwd); DefineDosDeviceW(DDD_REMOVE_DEFINITION, L"Q:", cwd); DeleteFileW(L"here.txt"); DeleteFileW(L"sub\\there.txt"); DeleteFileW(L"sub\\run.exe"); RemoveDirectoryW(L"sub");
    return 0;
}
