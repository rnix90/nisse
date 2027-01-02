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
    static const WCHAR *n[] = {L"%windir%\\system32\\cmd.exe", L"%windir%\\system32\\cmd", L"%windir%\\r5.txt", L"%windir%", L"%windir%/r5.txt", L"%r5nope%\\x", L"%r5nope%", L"%r5rel%", L"%r5rel%\\x", L"%windir%\\%r5nope%", L"%windir%\\*.txt", L"%windir%r5", L"r5dir/no.txt", L"/r5.txt", L"r5/", L"r5/x\\y", L"c:/r5dir/x", L"c:r5/x", L"\\r5/x", L"//srv/share/x",
        L"c:\\r5\"x", L"\"c:\\r5", L"r5?.txt", L"r5*.txt", L"c:\\r5dir\\*.txt", L"c:\\r5<.txt", L"c:\\r5>.txt", L"c:\\r5|.txt", L"r5|.txt", L"c:\\r5:x", L"r5:x", L"c:\\%windir%\\x", L"c:\\r5%windir%", L"c:\\%r5nope%\\x", L"r5dir\\%windir%", L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}", L"http://r5.example/x", L"https://r5.example", L"file:///c:/r5.txt", L"mailto:r5", L"r5x:abc", L"."};
    WCHAR cwd[MAX_PATH], desk[MAX_PATH], sys[MAX_PATH], win[MAX_PATH], b[600]; int i; IShellLinkW *sl; HRESULT hr;
    setvbuf(stdout, NULL, _IONBF, 0); CoInitialize(NULL);
    GetTempPathW(MAX_PATH, cwd); wcscat(cwd, L"r5cwd"); CreateDirectoryW(cwd, NULL); SetCurrentDirectoryW(cwd); GetCurrentDirectoryW(MAX_PATH, cwd); CreateDirectoryW(L"sub", NULL); (DefineDosDeviceW(0, L"Q:", cwd)); (SetCurrentDirectoryW(L"Q:\\sub"));
    CloseHandle(CreateFileW(L"here.txt", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0)); CloseHandle(CreateFileW(L"sub\\there.txt", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0)); CloseHandle(CreateFileW(L"sub\\run.exe", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk); GetSystemDirectoryW(sys, MAX_PATH); GetWindowsDirectoryW(win, MAX_PATH);
    SetEnvironmentVariableW(L"r5rel", L"r5 rel");
    for (i = 0; i < ARRAYSIZE(n); i++)
    {
        ITEMIDLIST *pidl = NULL; HRESULT h2, h3; int f;
        CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl);
        IShellLinkW_SetPath(sl, L"c:\\r5old.txt");
        hr = IShellLinkW_SetPath(sl, n[i]); printf("IShellLinkW: [%ls] %08lx", n[i], hr);
        for (f = 0; f < 2; f++) { wcscpy(b, L"-"); h2 = IShellLinkW_GetPath(sl, b, MAX_PATH, NULL, f ? SLGP_RAWPATH : 0); rep(b, cwd, L"CWD"); rep(b, desk, L"DESK"); rep(b, sys, L"SYS"); rep(b, win, L"WIN"); printf(" | %s %lx %ls", f ? "raw" : "0", h2, b); }
        if (h2 != S_OK) { IShellLinkW_Release(sl); printf("\n"); continue; }
        h3 = IShellLinkW_GetIDList(sl, &pidl); printf(" | pidl %lx %d", h3, pidl != NULL);
        if (pidl) { b[0] = 0; SHGetPathFromIDListW(pidl, b); rep(b, desk, L"DESK"); rep(b, sys, L"SYS"); rep(b, win, L"WIN"); printf(" %ls", b); ILFree(pidl); }
        IShellLinkW_Release(sl); printf("\n");
    }
    SetCurrentDirectoryW(cwd); DefineDosDeviceW(DDD_REMOVE_DEFINITION, L"Q:", cwd); DeleteFileW(L"here.txt"); DeleteFileW(L"sub\\there.txt"); DeleteFileW(L"sub\\run.exe"); RemoveDirectoryW(L"sub");
    return 0;
}
