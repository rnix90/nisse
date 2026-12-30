/* waitrace.c: a signal is never lost and never given twice when a wait completion packet is taken back at the moment of the signal.
 * nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc waitrace.c -o waitrace.exe -lntdll
 * Eight threads, each with another one that sets its event a random moment later. How often it was too late goes to the error output: it depends on the computer. */
#include <windows.h>
#include <winternl.h>
#include <stdio.h>
static NTSTATUS (WINAPI *create)(HANDLE *, ACCESS_MASK, void *); static NTSTATUS (WINAPI *associate)(HANDLE, HANDLE, HANDLE, void *, void *, NTSTATUS, ULONG_PTR, BOOLEAN *); static NTSTATUS (WINAPI *cancel)(HANDLE, BOOLEAN);
static volatile LONG bad, n_ok, n_pending, n_already, other; static int rounds;
struct duo { HANDLE go, done, e; int spin; volatile int stop; };
static DWORD WINAPI setter(void *a) { struct duo *d = a; for (;;) { WaitForSingleObject(d->go, INFINITE); if (d->stop) return 0; for (volatile int i = 0; i < d->spin; i++); SetEvent(d->e); SetEvent(d->done); } }
static DWORD WINAPI one(void *arg)
{
    struct duo d = { CreateEventA(0,0,0,0), CreateEventA(0,0,0,0), CreateEventA(0,0,0,0) }; HANDLE port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, 0, 0, 0), p, t = CreateThread(0, 0, setter, &d, 0, 0); unsigned r = (unsigned)(ULONG_PTR)arg * 7919 + 1; int i; create(&p, GENERIC_ALL, 0);
    for (i = 0; i < rounds; i++)
    {
        BOOLEAN already = 0, too = 0; NTSTATUS st; DWORD b; ULONG_PTR k = 0; OVERLAPPED *o; int msg, left;
        r = r * 1103515245 + 12345; d.spin = (r >> 16) % 6000; too = (r >> 30) & 1;
        if (associate(p, port, d.e, (void *)(ULONG_PTR)(i + 1), 0, 0, 0, &already) || already) { InterlockedIncrement(&bad); printf("associate %d\n", already); }
        SetEvent(d.go); r = r * 1103515245 + 12345; for (volatile int j = 0; j < (int)((r >> 16) % 6000); j++);
        st = cancel(p, too); WaitForSingleObject(d.done, INFINITE);
        msg = GetQueuedCompletionStatus(port, &b, &k, &o, st == STATUS_PENDING ? 2000 : 0) || k; left = WaitForSingleObject(d.e, 0) == 0;
        if (st == 0 && !too) { InterlockedIncrement(&n_ok); if (msg || !left) { InterlockedIncrement(&bad); printf("taken back, but message %d event %d\n", msg, left); } }
        else if (st == 0) { InterlockedIncrement(left ? &n_ok : &n_already); if (msg) { InterlockedIncrement(&bad); printf("taken out of the port, but there\n"); } }
        else if (st == STATUS_PENDING) { InterlockedIncrement(&n_pending); if (!msg || left || k != i + 1) { InterlockedIncrement(&bad); printf("pending, but message %d event %d\n", msg, left); } }
        else { InterlockedIncrement(&other); printf("status %lx\n", st); }
        if (WaitForSingleObject(port, 0) == 0) { InterlockedIncrement(&bad); printf("the empty port is signaled\n"); }
        if (bad > 10) return 1;
    }
    d.stop = 1; SetEvent(d.go); WaitForSingleObject(t, 5000); return 0;
}
int main(int argc, char **argv)
{
    HMODULE nt = GetModuleHandleA("ntdll"); HANDLE t[8]; int i; DWORD s = GetTickCount(); rounds = argc > 1 ? atoi(argv[1]) : 1500; setvbuf(stdout, 0, _IONBF, 0);
    create = (void *)GetProcAddress(nt, "NtCreateWaitCompletionPacket"); associate = (void *)GetProcAddress(nt, "NtAssociateWaitCompletionPacket"); cancel = (void *)GetProcAddress(nt, "NtCancelWaitCompletionPacket");
    for (i = 0; i < 8; i++) t[i] = CreateThread(0, 0, one, (void *)(ULONG_PTR)(i + 1), 0, 0); WaitForMultipleObjects(8, t, TRUE, INFINITE);
    printf("%ld bad\n", bad);
    fprintf(stderr, "before the signal %ld, too late %ld, out of the port %ld, other %ld; %lu ms\n", n_ok, n_pending, n_already, other, GetTickCount() - s); return bad != 0;
}
