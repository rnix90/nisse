/* SPDX-License-Identifier: GPL-2.0-or-later
 * A service may take its time, and finds the services of Windows running (N-927t): Corsair's needs more than 10 seconds. Wine only: it installs services of its own, and takes
 * them away again. Microsoft's documentation has the 30 seconds a service gets (ServicesPipeTimeout), and that a service which another one depends on is started first; that
 * SamSs and RpcSs start with the system, and in which groups, was read from the registry of Windows 11. A dependency that Wine does not have is no reason to fail, other than there.
 * A service may start another one while it starts itself: the lock that forbade it has had no effect since Windows Vista (LockServiceDatabase).
 * Without patch 0071: start 0 (1053).
 * "slowservice set" and, after a restart of Wine, "slowservice look": services start in the order of their groups. */
#define SECURITY_WIN32
#include <stdio.h>
#include <windows.h>
#include <security.h>
#include <shellapi.h>
#define KEY L"Software\\nisseprobe"
static SERVICE_STATUS_HANDLE handle; static WCHAR *me;
static void put(const WCHAR *name, DWORD v) { RegSetKeyValueW(HKEY_LOCAL_MACHINE, KEY, name, REG_DWORD, &v, sizeof(v)); }
static DWORD get(const WCHAR *name) { DWORD v = ~0u, n = sizeof(v); RegGetValueW(HKEY_LOCAL_MACHINE, KEY, name, RRF_RT_REG_DWORD, NULL, &v, &n); return v; }
static void say(DWORD state) { SERVICE_STATUS s = { SERVICE_WIN32_OWN_PROCESS, state, SERVICE_ACCEPT_STOP }; SetServiceStatus(handle, &s); }
static DWORD WINAPI control(DWORD c, DWORD t, void *d, void *x) { if (c == SERVICE_CONTROL_STOP) say(SERVICE_STOPPED); return NO_ERROR; }
static void WINAPI service(DWORD argc, WCHAR **argv) { handle = RegisterServiceCtrlHandlerExW(me, control, NULL); say(SERVICE_RUNNING); }
static DWORD state(const WCHAR *name)
{
    SERVICE_STATUS s = { 0 }; SC_HANDLE scm = OpenSCManagerW(NULL, NULL, 0), svc = OpenServiceW(scm, name, SERVICE_QUERY_STATUS);
    QueryServiceStatus(svc, &s); CloseServiceHandle(svc); CloseServiceHandle(scm); return s.dwCurrentState;
}
/* what starting a service of Windows says, and whether it says so at once */
static DWORD ask(const WCHAR *name)
{
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, 0), svc = OpenServiceW(scm, name, SERVICE_START); DWORD t = GetTickCount(), e = StartServiceW(svc, 0, NULL) ? 0 : GetLastError();
    CloseServiceHandle(svc); CloseServiceHandle(scm); return GetTickCount() - t < 1000 ? e : 100000 + e;
}
static SC_HANDLE make(const WCHAR *name, DWORD start, const WCHAR *group, const WCHAR *needs)
{
    WCHAR path[MAX_PATH], call[MAX_PATH + 64]; SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_ALL_ACCESS), svc = OpenServiceW(scm, name, SERVICE_ALL_ACCESS);
    if (svc) { DeleteService(svc); CloseServiceHandle(svc); }
    GetModuleFileNameW(NULL, path, MAX_PATH); swprintf(call, MAX_PATH + 64, L"\"%ls\" %ls", path, name);
    return CreateServiceW(scm, name, NULL, SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, start, SERVICE_ERROR_NORMAL, call, group, NULL, needs, NULL, NULL);
}
static void away(SC_HANDLE svc) { SERVICE_STATUS s; ControlService(svc, SERVICE_CONTROL_STOP, &s); DeleteService(svc); CloseServiceHandle(svc); }
static SC_HANDLE old(const WCHAR *name) { return OpenServiceW(OpenSCManagerW(NULL, NULL, SC_MANAGER_ALL_ACCESS), name, SERVICE_ALL_ACCESS); }
int main(void)
{
    int argc; WCHAR **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    SERVICE_TABLE_ENTRYW table[] = { { argc > 1 ? argv[1] : NULL, service }, { NULL, NULL } }; SC_HANDLE first, slow, circle, other; DWORD e, t; PSecPkgInfoW list; ULONG n = 0;
    me = table[0].lpServiceName;
    if (argc > 1 && !wcscmp(argv[1], L"set")) { put(L"count", 0); make(L"nisseplain", SERVICE_AUTO_START, NULL, NULL); make(L"nissegroup", SERVICE_AUTO_START, L"PlugPlay", NULL); return 0; }
    if (argc > 1 && !wcscmp(argv[1], L"look")) {
        for (t = 0; t < 40 && get(L"count") != 2; t++) Sleep(250);
        printf("the one of a group first %d\n", get(L"nissegroup") == 1 && get(L"nisseplain") == 2); away(old(L"nisseplain")); away(old(L"nissegroup")); RegDeleteTreeW(HKEY_LOCAL_MACHINE, KEY); return 0;
    }
    if (argc > 1) {
        if (!wcscmp(me, L"nisseslow")) {
            put(L"first", state(L"nissefirst")); put(L"SamSs", ask(L"SamSs")); put(L"RpcSs", ask(L"RpcSs")); put(L"other", ask(L"nisseother"));
            EnumerateSecurityPackagesW(&n, &list); put(L"packages", n); Sleep(15000);
        } else if (wcscmp(me, L"nissefirst") && wcscmp(me, L"nisseother")) { DWORD c = get(L"count") + 1; put(L"count", c); put(me, c); }
        return !StartServiceCtrlDispatcherW(table);
    }
    first = make(L"nissefirst", SERVICE_DEMAND_START, NULL, NULL); other = make(L"nisseother", SERVICE_DEMAND_START, NULL, NULL); slow = make(L"nisseslow", SERVICE_DEMAND_START, NULL, L"nissefirst\0nissenone\0");
    e = StartServiceW(slow, 0, NULL) ? 0 : GetLastError(); for (t = 0; t < 40 && state(L"nisseslow") == SERVICE_START_PENDING; t++) Sleep(250);
    printf("start         %d (%lu)\nrunning       %d\n", !e, e, state(L"nisseslow") == SERVICE_RUNNING);
    printf("needed before %d\nSamSs         %lu\nRpcSs         %lu\nsign-in       %d\nanother one   %lu\n", get(L"first") == SERVICE_RUNNING, get(L"SamSs"), get(L"RpcSs"), get(L"packages") && get(L"packages") != ~0u, get(L"other"));
    away(slow); away(first); away(other);
    circle = make(L"nisseone", SERVICE_DEMAND_START, NULL, L"nissetwo\0"); first = make(L"nissetwo", SERVICE_DEMAND_START, NULL, L"nisseone\0");
    e = StartServiceW(circle, 0, NULL) ? 0 : GetLastError(); printf("a circle      %lu\n", e); away(circle); away(first);
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, KEY); return 0;
}
