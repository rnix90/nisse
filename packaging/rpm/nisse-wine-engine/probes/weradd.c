/* SPDX-License-Identifier: GPL-2.0-or-later
 * WerRegisterAdditionalProcess() and its opposite (N-927m): Teams calls it for every process it starts, and ended because Wine had no such function.
 * Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. */
#include <stdio.h>
#include <windows.h>
typedef HRESULT (WINAPI *ADD)(DWORD, DWORD); typedef HRESULT (WINAPI *DEL)(DWORD); typedef HRESULT (WINAPI *GET)(HANDLE, DWORD *);
int main(void)
{
    HMODULE m = GetModuleHandleA("kernel32"); ADD add = (ADD)GetProcAddress(m, "WerRegisterAdditionalProcess"); DEL del = (DEL)GetProcAddress(m, "WerUnregisterAdditionalProcess"); GET get = (GET)GetProcAddress(m, "WerGetFlags");
    DWORD me = GetCurrentProcessId(), f = 0xdead; int i, n = 0; HRESULT hr = 0;
    printf("take away before       %08lx\n", del(me)); printf("no process             %08lx\n", add(0, 0)); printf("a number nobody has    %08lx\n", add(0x7ffffffc, 0)); printf("this one               %08lx\n", add(me, 0));
    printf("again                  %08lx\n", add(me, 0)); printf("with a thread          %08lx\n", add(me, GetCurrentThreadId())); hr = get(GetCurrentProcess(), &f); printf("flags then             %08lx %lx\n", hr, f);
    printf("take away              %08lx\n", del(me)); printf("take away once more    %08lx\n", del(me));
    for (i = 0; i < 600; i++) if (FAILED(hr = add(0x1000 + 4 * i, 0))) break; else n++;
    printf("how many               %d then %08lx\n", n, hr); return 0;
}
