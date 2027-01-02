/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <stdio.h>
#include <windows.h>

int main(void)
{
    char buf[256];
    DWORD read = 0, needed = 0;
    HANDLE h;
    BOOL ret;

    setvbuf(stdout, NULL, _IONBF, 0);

    /* Read handle that was closed: must not be accepted as open */
    h = OpenEventLogA(NULL, "Application");
    if (!h)
    {
        printf("OpenEventLogA: open failed, error %lu\n", GetLastError());
        return 0;
    }
    CloseEventLog(h);
    SetLastError(0xdeadbeef);
    ret = ReadEventLogA(h, EVENTLOG_SEQUENTIAL_READ | EVENTLOG_FORWARDS_READ, 0,
                        buf, sizeof(buf), &read, &needed);
    printf("ReadEventLogA: closed handle succeeds %d, error %lu\n", ret != 0, GetLastError());

    /* Deregister twice: the second call is on a handle that is gone */
    h = RegisterEventSourceA(NULL, "r5_eventlog_b");
    if (!h)
    {
        printf("RegisterEventSourceA: failed, error %lu\n", GetLastError());
        return 0;
    }
    ret = DeregisterEventSource(h);
    printf("DeregisterEventSource: first call succeeds %d\n", ret != 0);
    SetLastError(0xdeadbeef);
    ret = DeregisterEventSource(h);
    printf("DeregisterEventSource: second call succeeds %d, error %lu\n", ret != 0, GetLastError());

    /* Source handle given to CloseEventLog */
    h = RegisterEventSourceA(NULL, "r5_eventlog_b");
    SetLastError(0xdeadbeef);
    ret = CloseEventLog(h);
    printf("CloseEventLog: source handle succeeds %d\n", ret != 0);

    /* Read handle given to DeregisterEventSource */
    h = OpenEventLogA(NULL, "Application");
    SetLastError(0xdeadbeef);
    ret = DeregisterEventSource(h);
    printf("DeregisterEventSource: log handle succeeds %d\n", ret != 0);

    /* Source handle given to ReadEventLog */
    h = RegisterEventSourceA(NULL, "r5_eventlog_b");
    SetLastError(0xdeadbeef);
    ret = ReadEventLogA(h, EVENTLOG_SEQUENTIAL_READ | EVENTLOG_FORWARDS_READ, 0,
                        buf, sizeof(buf), &read, &needed);
    DeregisterEventSource(h);

    /* Null buffer on an open read handle */
    h = OpenEventLogA(NULL, "Application");
    SetLastError(0xdeadbeef);
    ret = ReadEventLogA(h, EVENTLOG_SEQUENTIAL_READ | EVENTLOG_FORWARDS_READ, 0,
                        NULL, sizeof(buf), &read, &needed);
    printf("ReadEventLogA: null buffer succeeds %d, error %lu\n", ret != 0, GetLastError());
    CloseEventLog(h);

    /* Null source name */
    h = RegisterEventSourceA(NULL, NULL);
    printf("RegisterEventSourceA: null source name gives handle %d\n", h != NULL);
    if (h) DeregisterEventSource(h);

    return 0;
}
