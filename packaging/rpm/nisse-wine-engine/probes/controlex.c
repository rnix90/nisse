/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* ControlServiceEx: which questions it answers and which it refuses. No handle here may stop a service: it only looks.
   Link with -ladvapi32. */
#include <windows.h>
#include <stdio.h>

static SERVICE_STATUS_PROCESS room;

static void ask(const char *what, SC_HANDLE service, DWORD control, DWORD level, SERVICE_CONTROL_STATUS_REASON_PARAMSW *how)
{
    BOOL ok;

    memset(&room, 0xcc, sizeof(room));
    if (how) how->ServiceStatus = room;
    SetLastError(0xdeadbeef);
    ok = ControlServiceExW(service, control, level, how);
    printf("%s: %d %lu", what, ok, ok ? 0 : GetLastError());
    if (how) printf(" state %lx process %s", how->ServiceStatus.dwCurrentState, how->ServiceStatus.dwProcessId == 0xcccccccc ? "untouched" : how->ServiceStatus.dwProcessId ? "given" : "0");
    printf("\n");
}

static void reason(SC_HANDLE service, DWORD code, const WCHAR *comment)
{
    SERVICE_CONTROL_STATUS_REASON_PARAMSW how = {code, (WCHAR *)comment};
    char what[80];

    sprintf(what, "stop %08lx comment %d", code, comment ? lstrlenW(comment) : -1);
    ask(what, service, SERVICE_CONTROL_STOP, 1, &how);
}

int main(void)
{
    static const WCHAR *names[] = {L"RpcSs", L"PlugPlay"};
    SERVICE_CONTROL_STATUS_REASON_PARAMSW how = {0};
    SERVICE_CONTROL_STATUS_REASON_PARAMSA howa = {0};
    SC_HANDLE manager = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT), look;
    WCHAR text[200];
    BOOL ok;
    int i;

    for (i = 0; i < 2; i++) {
        if (!(look = OpenServiceW(manager, names[i], SERVICE_QUERY_STATUS | SERVICE_INTERROGATE))) { printf("%ls not opened %lu\n", names[i], GetLastError()); continue; }
        printf("%ls\n", names[i]);
        ask("interrogate", look, SERVICE_CONTROL_INTERROGATE, 1, &how);
        CloseServiceHandle(look);
    }
    look = OpenServiceW(manager, L"RpcSs", SERVICE_QUERY_STATUS | SERVICE_INTERROGATE);
    SetLastError(0xdeadbeef); ok = ControlServiceExA(look, SERVICE_CONTROL_INTERROGATE, 1, &howa); printf("narrow: %d %lu state %lu\n", ok, ok ? 0 : GetLastError(), howa.ServiceStatus.dwCurrentState);
    ask("level 0", look, SERVICE_CONTROL_INTERROGATE, 0, &how);
    ask("level 2", look, SERVICE_CONTROL_INTERROGATE, 2, &how);
    ask("no room", look, SERVICE_CONTROL_INTERROGATE, 1, NULL);
    ask("no handle", NULL, SERVICE_CONTROL_INTERROGATE, 1, &how);
    ask("no handle, level 0", NULL, SERVICE_CONTROL_INTERROGATE, 0, &how);
    ask("manager", manager, SERVICE_CONTROL_INTERROGATE, 1, &how);
    ask("control 0", look, 0, 1, &how);
    ask("control 99", look, 99, 1, &how);
    ask("control 200", look, 200, 1, &how);
    how.dwReason = 0x12345678; ask("interrogate with a reason", look, SERVICE_CONTROL_INTERROGATE, 1, &how); how.dwReason = 0;
    /* 5 (no right) means that the reason was good enough to get that far */
    reason(look, 0, NULL);
    reason(look, 1, NULL);
    reason(look, SERVICE_STOP_REASON_FLAG_PLANNED, NULL);
    reason(look, SERVICE_STOP_REASON_FLAG_PLANNED | SERVICE_STOP_REASON_MAJOR_NONE | SERVICE_STOP_REASON_MINOR_NONE, NULL);
    reason(look, SERVICE_STOP_REASON_FLAG_UNPLANNED | SERVICE_STOP_REASON_MAJOR_NONE | SERVICE_STOP_REASON_MINOR_NONE, NULL);
    reason(look, SERVICE_STOP_REASON_FLAG_CUSTOM | SERVICE_STOP_REASON_MAJOR_NONE | SERVICE_STOP_REASON_MINOR_NONE, NULL);
    reason(look, 0x70000000 | SERVICE_STOP_REASON_MAJOR_NONE | SERVICE_STOP_REASON_MINOR_NONE, NULL);
    reason(look, 0x80000000 | SERVICE_STOP_REASON_MAJOR_NONE | SERVICE_STOP_REASON_MINOR_NONE, NULL);
    reason(look, SERVICE_STOP_REASON_FLAG_PLANNED | SERVICE_STOP_REASON_MAJOR_SOFTWARE | SERVICE_STOP_REASON_MINOR_MAINTENANCE, L"because");
    reason(look, SERVICE_STOP_REASON_FLAG_PLANNED | 0x00070000 | 1, NULL);
    reason(look, SERVICE_STOP_REASON_FLAG_PLANNED | 0x00200000 | 1, NULL);
    reason(look, SERVICE_STOP_REASON_FLAG_PLANNED | 0x00400000 | 0x100, NULL);
    reason(look, SERVICE_STOP_REASON_FLAG_PLANNED | 0x00060000 | 0x1a, NULL);
    reason(look, SERVICE_STOP_REASON_FLAG_PLANNED | 0x00060000 | 0x200, NULL);
    for (i = 0; i < 16; i++) { static const DWORD codes[] = {0x20400100, 0x60400100, 0x30400100, 0x50400100, 0x70400100, 0xa0400100, 0x60400001, 0x60060100, 0x60ff0100, 0x6040ffff, 0x60ffffff, 0x603f0100,
        0x40010001, 0x40060001, 0x40060018, 0x40060019}; reason(look, codes[i], NULL); }
    for (i = 0; i < 199; i++) text[i] = 'x';
    for (i = 126; i < 130; i++) { text[i] = 0; reason(look, SERVICE_STOP_REASON_FLAG_PLANNED | SERVICE_STOP_REASON_MAJOR_NONE | SERVICE_STOP_REASON_MINOR_NONE, text); text[i] = 'x'; }
    return 0;
}
