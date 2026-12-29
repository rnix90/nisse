/* SPDX-License-Identifier: GPL-2.0-or-later
 * WerGetFlags() and WerSetFlags() (N-927m): Teams asks for them while it starts, and gave up because Wine said "not implemented".
 * Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. It changes only its own process.
 * One line differs on purpose: "at first" Windows says "not found", but only until anything in the process has registered with error reporting, as the graphics
 * drivers do. Nothing does in Wine, so it says 0 from the start. What registers in Teams on Windows is not known. */
#include <stdio.h>
#include <windows.h>
typedef HRESULT (WINAPI *GET)(HANDLE, DWORD *); typedef HRESULT (WINAPI *SET)(DWORD);
static GET get; static SET set;
static void show(const char *what, HANDLE p) { DWORD f = 0xdead; HRESULT hr = get(p, &f); printf("%-28s %08lx %lx\n", what, hr, f); }
int main(int argc, char **argv)
{
    static const DWORD tries[] = { 1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x1000, 0x80000000, 5, 0 };
    HMODULE m = GetModuleHandleA("kernel32"); char me[MAX_PATH], call[MAX_PATH + 8], t[40]; STARTUPINFOA s = { sizeof(s) }; PROCESS_INFORMATION p; HANDLE h; int i;
    get = (GET)GetProcAddress(m, "WerGetFlags"); set = (SET)GetProcAddress(m, "WerSetFlags");
    if (argc > 1) { set(4); Sleep(3000); return 0; }
    show("at first", GetCurrentProcess());
    for (i = 0; i < 14; i++) { sprintf(t, "set %lx: %08lx", tries[i], set(tries[i])); show(t, GetCurrentProcess()); }
    show("no process", NULL); show("a bad handle", (HANDLE)0x1234);
    h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, GetCurrentProcessId()); show("limited information", h);
    h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, GetCurrentProcessId()); set(2); show("information and reading", h); set(0);
    GetModuleFileNameA(NULL, me, MAX_PATH); sprintf(call, "\"%s\" x", me); CreateProcessA(NULL, call, NULL, NULL, FALSE, 0, NULL, NULL, &s, &p); Sleep(1000); show("another one that set 4", p.hProcess);
    return 0;
}
