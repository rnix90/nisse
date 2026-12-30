/* waitpacket.c: a completion port that hears of an event, a timer or the end of a process by itself (NtCreateWaitCompletionPacket and its two companions).
 * nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc waitpacket.c -o waitpacket.exe -lntdll
 * Logitech G Hub needs the functions, and every program made with Go uses them for its timers when they are there, so half of them would be worse than none.
 * The answers of Windows are in waitpacket.windows. A message gets half a second to come: how fast it does is not compared. */
#include <windows.h>
#include <winternl.h>
#include <stdio.h>

typedef NTSTATUS (WINAPI *CREATE)(HANDLE *, ACCESS_MASK, OBJECT_ATTRIBUTES *);
typedef NTSTATUS (WINAPI *ASSOCIATE)(HANDLE, HANDLE, HANDLE, void *, void *, NTSTATUS, ULONG_PTR, BOOLEAN *);
typedef NTSTATUS (WINAPI *CANCEL)(HANDLE, BOOLEAN);
typedef NTSTATUS (WINAPI *TAKE)(HANDLE, void **, void **, IO_STATUS_BLOCK *, LARGE_INTEGER *);
static CREATE create; static ASSOCIATE associate; static CANCEL cancel; static TAKE take;
static HANDLE port;

static HANDLE packet(void) { HANDLE h = NULL; create(&h, GENERIC_ALL, NULL); return h; }
static void heard(const char *what, int ms)
{
    void *key = NULL, *value = NULL; IO_STATUS_BLOCK io = { { 0 } }; LARGE_INTEGER t; NTSTATUS st; t.QuadPart = -10000ll * ms;
    st = take(port, &key, &value, &io, &t);
    if (st == STATUS_TIMEOUT) printf("  %s: nothing\n", what); else printf("  %s: %08lx key %p value %p status %08lx information %Ix\n", what, st, key, value, io.Status, io.Information);
}
#define YES 500
#define NO 60
static void put(const char *what, HANDLE p, HANDLE target, int n)
{
    BOOLEAN already = 7; NTSTATUS st = associate(p, port, target, (void *)(ULONG_PTR)(0x100 + n), (void *)(ULONG_PTR)(0x200 + n), 0x300 + n, 0x400 + n, &already);
    printf("  %s: %08lx already %d\n", what, st, st ? -1 : already);
}
static void drop(const char *what, HANDLE p, BOOLEAN too) { printf("  %s: %08lx\n", what, cancel(p, too)); }

static DWORD WINAPI waiter(void *arg) { return WaitForSingleObject(arg, 2000); }
static DWORD WINAPI port_waiter(void *arg) { DWORD n; ULONG_PTR k; OVERLAPPED *o; return GetQueuedCompletionStatus(arg, &n, &k, &o, 3000) ? (DWORD)k : 0; }

int main(int argc, char **argv)
{
    HMODULE nt = GetModuleHandleA("ntdll"); HANDLE p, q, e, a, h, th; HANDLE many[100], events[100]; int i, n; LARGE_INTEGER due; NTSTATUS st; char me[MAX_PATH]; STARTUPINFOA si = { sizeof(si) }; PROCESS_INFORMATION pi; DWORD code; BOOLEAN b;
    if (argc > 1) { Sleep(300); return 5; }
    setvbuf(stdout, NULL, _IONBF, 0);
    create = (CREATE)GetProcAddress(nt, "NtCreateWaitCompletionPacket"); associate = (ASSOCIATE)GetProcAddress(nt, "NtAssociateWaitCompletionPacket");
    cancel = (CANCEL)GetProcAddress(nt, "NtCancelWaitCompletionPacket"); take = (TAKE)GetProcAddress(nt, "NtRemoveIoCompletion");
    if (!create || !associate || !cancel) { printf("no such functions\n"); return 1; }
    port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 0);

    printf("an event that is set by hand:\n");
    p = packet(); e = CreateEventA(NULL, TRUE, FALSE, NULL); put("put", p, e, 1); put("put again", p, e, 2); heard("before", NO); SetEvent(e); heard("after", YES); heard("once only", NO);
    put("put while set", p, e, 3); heard("at once", YES); ResetEvent(e); put("the same packet", p, e, 4); PulseEvent(e); heard("a pulse", YES); CloseHandle(e);

    printf("an event that resets itself:\n");
    a = CreateEventA(NULL, FALSE, FALSE, NULL); q = packet(); put("one", p, a, 1); put("two", q, a, 2); SetEvent(a); heard("first", YES); heard("not both", NO); SetEvent(a); heard("second", YES);
    printf("  the event is %s\n", WaitForSingleObject(a, 0) ? "used up" : "still set"); SetEvent(a); put("put while set", p, a, 3); heard("at once", YES); printf("  the event is %s\n", WaitForSingleObject(a, 0) ? "used up" : "still set");

    printf("beside a thread that waits:\n");
    th = CreateThread(NULL, 0, waiter, a, 0, NULL); Sleep(150); put("put", p, a, 1); SetEvent(a); SetEvent(a); heard("one of the two", YES); WaitForSingleObject(th, 3000); GetExitCodeThread(th, &code); printf("  the thread got %lu\n", code); CloseHandle(th); ResetEvent(a);
    drop("clean", p, TRUE); if (WaitForSingleObject(port, 0) == 0) heard("left over", 0);

    printf("taken back:\n");
    drop("never put", p, FALSE); put("put", p, a, 1); drop("before", p, FALSE); drop("twice", p, FALSE); SetEvent(a); heard("after", NO); printf("  the event is %s\n", WaitForSingleObject(a, 0) ? "used up" : "still set");
    put("put", p, a, 2); SetEvent(a); Sleep(100); drop("too late", p, FALSE); heard("it comes", YES); drop("when it has come", p, TRUE);
    put("put", p, a, 3); SetEvent(a); Sleep(100); drop("out of the port", p, TRUE); printf("  the port is %s\n", WaitForSingleObject(port, 0) ? "empty" : "signaled"); heard("nothing comes", NO);

    printf("a semaphore:\n");
    h = CreateSemaphoreA(NULL, 0, 5, NULL); put("one", p, h, 1); put("two", q, h, 2); ReleaseSemaphore(h, 3, NULL); heard("first", YES); heard("second", YES); heard("no third", NO); printf("  one is %s\n", WaitForSingleObject(h, 0) ? "gone" : "left"); printf("  and then %s\n", WaitForSingleObject(h, 0) ? "none" : "more"); CloseHandle(h);

    printf("a timer:\n");
    h = CreateWaitableTimerA(NULL, FALSE, NULL); due.QuadPart = -500000; SetWaitableTimer(h, &due, 0, NULL, NULL, FALSE); put("put", p, h, 1); heard("50 ms later", YES);
    for (i = n = 0; i < 40; i++) { void *k, *v; IO_STATUS_BLOCK io; LARGE_INTEGER t; due.QuadPart = -10000; SetWaitableTimer(h, &due, 0, NULL, NULL, FALSE); associate(p, port, h, 0, 0, 0, 0, &b); t.QuadPart = -10000000; if (!take(port, &k, &v, &io, &t)) n++; } printf("  %d of 40 more\n", n); CloseHandle(h);

    printf("a process and a thread:\n");
    GetModuleFileNameA(NULL, me, MAX_PATH); strcat(me, ""); { char line[] = "waitpacket.exe child"; CreateProcessA(me, line, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi); } put("a process", p, pi.hProcess, 1); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); heard("its end, without a handle to it", 5000);
    th = CreateThread(NULL, 0, waiter, a, 0, NULL); put("a thread", p, th, 2); SetEvent(a); heard("its end", YES); put("a thread that has ended", p, th, 3); heard("at once", YES); CloseHandle(th);

    printf("handles closed:\n");
    e = CreateEventA(NULL, TRUE, FALSE, "nisse waitpacket"); h = CreateEventA(NULL, TRUE, FALSE, "nisse waitpacket"); put("put", p, e, 1); CloseHandle(e); SetEvent(h); heard("the event has another handle", YES); ResetEvent(h);
    put("put", p, h, 2); CloseHandle(p); SetEvent(h); heard("the packet is closed", NO); p = packet(); put("put while set", p, h, 3); Sleep(50); CloseHandle(p); printf("  a message whose packet is closed %s\n", WaitForSingleObject(port, 0) ? "is gone" : "stays"); heard("then", NO); CloseHandle(h); p = packet();

    printf("what cannot be:\n");
    h = CreateMutexA(NULL, FALSE, NULL); put("a mutex", p, h, 1); CloseHandle(h); put("the port itself", p, port, 2);
    h = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, NULL); put("shared memory", p, h, 3); CloseHandle(h); put("no object", p, NULL, 4); put("a wrong handle", p, (HANDLE)0x12344, 5); put("another packet", p, q, 6);
    h = CreateEventA(NULL, FALSE, FALSE, NULL); put("not a packet", h, a, 7); { HANDLE r; DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &r, EVENT_MODIFY_STATE, FALSE, 0); put("an event without the right to wait", p, r, 8); CloseHandle(r); }
    st = associate(p, h, a, 0, 0, 0, 0, NULL); printf("  not a port: %08lx\n", st); st = associate(p, port, a, 0, 0, 0, 0, NULL); printf("  nobody wants to know: %08lx\n", st); drop("clean", p, TRUE); CloseHandle(h); ResetEvent(a);
    st = create(NULL, GENERIC_ALL, NULL); printf("  no place for the handle: %08lx\n", st); st = WaitForSingleObject(p, 0); printf("  waiting for a packet: %lx %lu\n", st, st ? GetLastError() : 0);

    printf("a hundred at once:\n");
    for (i = 0; i < 100; i++) { many[i] = packet(); events[i] = CreateEventA(NULL, i & 1, FALSE, NULL); associate(many[i], port, events[i], (void *)(ULONG_PTR)(i + 1), 0, 0, 0, &b); }
    { ULONG_PTR sum = 0, k; OVERLAPPED *o; DWORD bytes; for (i = n = 0; i < 100; i++) SetEvent(events[(i * 37) % 100]); for (i = 0; i < 100; i++) if (GetQueuedCompletionStatus(port, &bytes, &k, &o, 1000) || k) { n++; sum += k; } printf("  %d came, keys add up to %Iu\n", n, sum); heard("no more", NO); }
    for (i = 0; i < 100; i++) associate(many[i], port, events[i], (void *)(ULONG_PTR)(i + 1), 0, 0, 0, &b);
    for (i = n = 0; i < 100; i++) if (events[i] && !(i & 1)) n += !cancel(many[i], TRUE); printf("  %d taken back\n", n); while (WaitForSingleObject(port, 0) == 0) { ULONG_PTR k; OVERLAPPED *o; DWORD bytes; GetQueuedCompletionStatus(port, &bytes, &k, &o, 0); }

    printf("a thread that waits for the port:\n");
    th = CreateThread(NULL, 0, port_waiter, port, 0, NULL); Sleep(100); ResetEvent(a); put("put", p, a, 9); SetEvent(a); WaitForSingleObject(th, 4000); GetExitCodeThread(th, &code); printf("  the thread got %lx\n", code); CloseHandle(th);

    printf("the port is closed first:\n");
    put("put", p, a, 1); CloseHandle(port); SetEvent(a); Sleep(100); printf("  the event is %s\n", WaitForSingleObject(a, 0) ? "used up" : "still set"); printf("  the packet: %08lx\n", cancel(p, TRUE));
    return 0;
}
