/* SPDX-License-Identifier: GPL-2.0-or-later
 * A shortcut that a service puts into the start menu becomes a menu entry of the desktop too (N-927l): Office's installer works from its service. Wine only.
 * Without patch 0013 there was none: a service was not told which desktop is running. Needs a desktop session (XDG_CURRENT_DESKTOP). It installs a service of its
 * own, "nisseprobe", and takes it away again. */
#define COBJMACROS
#define INITGUID
#include <stdio.h>
#include <windows.h>
#include <shlobj.h>
static WCHAR lnk[MAX_PATH]; static SERVICE_STATUS_HANDLE handle;
static int noted(void)
{
    static WCHAR name[4096], data[4096]; DWORD i, n, d; HKEY key; int found = 0;
    if (RegOpenKeyW(HKEY_CURRENT_USER, L"Software\\Wine\\MenuFiles", &key)) return 0;
    for (i = 0; n = 4096, d = sizeof(data), !RegEnumValueW(key, i, name, &n, NULL, NULL, (BYTE *)data, &d); i++) if (!lstrcmpiW(data, lnk)) found = 1;
    RegCloseKey(key); return found;
}
static void say(DWORD state) { SERVICE_STATUS s = { SERVICE_WIN32_OWN_PROCESS, state }; SetServiceStatus(handle, &s); }
static DWORD WINAPI control(DWORD c, DWORD t, void *d, void *x) { return NO_ERROR; }
static void WINAPI service(DWORD argc, WCHAR **argv)
{
    IShellLinkW *link; IPersistFile *file;
    handle = RegisterServiceCtrlHandlerExW(L"nisseprobe", control, NULL); say(SERVICE_RUNNING); CoInitialize(NULL);
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link))) {
        IShellLinkW_SetPath(link, L"C:\\windows\\notepad.exe"); IShellLinkW_SetIconLocation(link, L"C:\\windows\\notepad.exe", 0);
        IShellLinkW_QueryInterface(link, &IID_IPersistFile, (void **)&file); IPersistFile_Save(file, lnk, TRUE);
    }
    Sleep(20000); say(SERVICE_STOPPED);
}
int main(int argc, char **argv)
{
    static const SERVICE_TABLE_ENTRYW table[] = { { (WCHAR *)L"nisseprobe", service }, { NULL, NULL } };
    WCHAR me[MAX_PATH], call[MAX_PATH + 16]; SC_HANDLE scm, svc; SERVICE_STATUS s; int t, there = 0;
    SHGetFolderPathW(NULL, CSIDL_COMMON_PROGRAMS, NULL, 0, lnk); wcscat(lnk, L"\\nisse service.lnk");
    if (argc > 1) return !StartServiceCtrlDispatcherW(table);
    GetModuleFileNameW(NULL, me, MAX_PATH); swprintf(call, MAX_PATH + 16, L"\"%ls\" service", me); DeleteFileW(lnk);
    scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_ALL_ACCESS);
    svc = CreateServiceW(scm, L"nisseprobe", NULL, SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL, call, NULL, NULL, NULL, NULL, NULL);
    printf("service       %d\n", svc && StartServiceW(svc, 0, NULL));
    for (t = 0; t < 40 && !there; t++) { Sleep(500); there = noted(); }
    printf("shortcut      %d\nmenu entry    %d\n", GetFileAttributesW(lnk) != INVALID_FILE_ATTRIBUTES, there);
    for (t = 0; t < 60 && QueryServiceStatus(svc, &s) && s.dwCurrentState != SERVICE_STOPPED; t++) Sleep(500);
    DeleteService(svc); DeleteFileW(lnk); return 0;
}
