/* A program in a job that ends with its last handle ends the process that holds this handle. That ends the program too, and nothing else.
 * SPDX-License-Identifier: LGPL-2.1-or-later */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static BOOL start(const char *role, DWORD number, DWORD flags, PROCESS_INFORMATION *info)
{
    STARTUPINFOA startup = { sizeof(startup) };
    char command[MAX_PATH + 40], path[MAX_PATH];

    GetModuleFileNameA(NULL, path, sizeof(path));
    sprintf(command, "\"%s\" %s %lu", path, role, number);
    return CreateProcessA(NULL, command, NULL, NULL, FALSE, flags, NULL, NULL, &startup, info);
}

int main(int argc, char **argv)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = { 0 };
    PROCESS_INFORMATION info;
    HANDLE job, event, process;
    DWORD code = 0;

    if (argc > 2 && !strcmp(argv[1], "member"))
    {
        event = OpenEventA(EVENT_MODIFY_STATE, FALSE, "nisse_jobkill_after");
        if (!(process = OpenProcess(PROCESS_TERMINATE, FALSE, atoi(argv[2])))) return 1;
        TerminateProcess(process, 7);
        Sleep(3000);
        SetEvent(event);
        return 0;
    }
    if (argc > 2)
    {
        job = CreateJobObjectA(NULL, NULL);
        limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof(limit))) return 2;
        if (!start("member", GetCurrentProcessId(), CREATE_SUSPENDED, &info)) return 3;
        if (!AssignProcessToJobObject(job, info.hProcess)) return 4;
        ResumeThread(info.hThread);
        Sleep(20000);
        return 5;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    event = CreateEventA(NULL, TRUE, FALSE, "nisse_jobkill_after");
    printf("TerminateProcess: started %d\n", start("holder", 0, 0, &info));
    printf("TerminateProcess: holder ended %lx\n", WaitForSingleObject(info.hProcess, 15000));
    GetExitCodeProcess(info.hProcess, &code);
    printf("TerminateProcess: its code %lu\n", code);
    printf("TerminateProcess: the member went on %d\n", WaitForSingleObject(event, 6000) == WAIT_OBJECT_0);
    return 0;
}
