/* SPDX-License-Identifier: GPL-2.0-or-later
 * The shell counters known by a number (N-927m): SHLWAPI ordinals 632 to 634, SHGLOBALCOUNTER in shlwapi.h. Teams increments one while it starts, and crashed
 * because Wine had PathIsUNCServerW under that ordinal. Counts up and down again, so nothing is changed for the other programs. Runs on Windows and on Wine. */
#include <stdio.h>
#include <windows.h>
typedef LONG (WINAPI *F)(int);
int main(int argc, char **argv)
{
    HMODULE m = LoadLibraryA("shlwapi"); F get = (F)GetProcAddress(m, (char *)632), inc = (F)GetProcAddress(m, (char *)633), dec = (F)GetProcAddress(m, (char *)634);
    char me[MAX_PATH], call[MAX_PATH + 8]; STARTUPINFOA s = { sizeof(s) }; PROCESS_INFORMATION p; int id = 17, i, right = 0; LONG was;
    if (argc > 1) { inc(id); inc(id); return 0; }
    for (i = 0; i < 59; i++) { was = get(i); right += inc(i) == was + 1 && get(i) == was + 1 && dec(i) == was && get(i) == was; }
    printf("counters that count    %d\n", right); was = get(id);
    GetModuleFileNameA(NULL, me, MAX_PATH); sprintf(call, "\"%s\" x", me); CreateProcessA(NULL, call, NULL, NULL, FALSE, 0, NULL, NULL, &s, &p); WaitForSingleObject(p.hProcess, 20000);
    printf("another program added  %ld\n", get(id) - was); dec(id); dec(id); printf("below where it began   %ld\n", dec(id) - was); inc(id); printf("back                   %ld\n", get(id) - was); return 0;
}
