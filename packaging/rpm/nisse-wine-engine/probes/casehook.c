/* SPDX-License-Identifier: GPL-2.0-or-later
 * When the C runtime asks LCMapString for the other case of a character (N-927l). Office watches the registry functions of its process and compares names with
 * _wcsicmp while it does. Wine's asked LCMapString for every character, which looks in the registry for a language that is new to it, and the two called each other
 * until the stack was full. Runs on Windows and on Wine; the answers of Windows 11 are what the patch is written to. 64-bit only: it puts a jump over the function.
 * One line differs on purpose: msvcrt of Windows makes a blank of 0xe4 under code page 932, its newer ucrtbase does not, and neither does the patch. */
#include <locale.h>
#include <stdio.h>
#include <windows.h>
#include <wchar.h>
typedef int (*CMP)(const wchar_t *, const wchar_t *); typedef wint_t (*TO)(wint_t); typedef char *(*SET)(int, const char *);
typedef _locale_t (*NEWL)(int, const char *); typedef wint_t (*TOL)(wint_t, _locale_t); typedef int (*CMPL)(const wchar_t *, const wchar_t *, _locale_t);
static LONG asked; static int WINAPI count(void) { asked++; return 0; }
static void watch(BOOL on)
{
    static const char *names[] = { "LCMapStringEx", "LCMapStringW" }; static BYTE *where[2], old[2][12]; DWORD was; int i; BYTE jump[12] = { 0x48, 0xb8, 0,0,0,0,0,0,0,0, 0xff, 0xe0 };
    void *to = count; memcpy(jump + 2, &to, 8);
    for (i = 0; i < 2; i++) {
        if (!where[i]) { where[i] = (BYTE *)GetProcAddress(GetModuleHandleA("kernelbase"), names[i]); memcpy(old[i], where[i], 12); }
        VirtualProtect(where[i], 12, PAGE_EXECUTE_READWRITE, &was); memcpy(where[i], on ? jump : old[i], 12); VirtualProtect(where[i], 12, was, &was); FlushInstructionCache(GetCurrentProcess(), where[i], 12);
    }
}
int main(void)
{
    static const char *dlls[] = { "ucrtbase", "msvcrt" }, *langs[] = { "C", "en-US", "English_United States.1252", "German_Germany.1252", ".UTF-8", "Russian_Russia.1251", "Japanese_Japan.932" };
    static const wchar_t chars[] = { 'A', 'i', '\\', 0x80, 0xb5, 0xc4, 0xe4, 0xff, 0x130, 0x141, 0x142, 0x410 }; int d, l, c;
    for (d = 0; d < 2; d++) {
        HMODULE m = LoadLibraryA(dlls[d]); SET set = (SET)GetProcAddress(m, "setlocale"); CMP cmp = (CMP)GetProcAddress(m, "_wcsicmp"); TO lower = (TO)GetProcAddress(m, "towlower"), upper = (TO)GetProcAddress(m, "towupper");
        NEWL make = (NEWL)GetProcAddress(m, "_create_locale"); CMPL cmpl = (CMPL)GetProcAddress(m, "_wcsicmp_l"); 
        for (l = 0; l < 7; l++) {
            char *is = set(LC_ALL, langs[l]); _locale_t own = make ? make(LC_ALL, langs[l]) : NULL; LONG a1, a2; int r1, r2;
            printf("%s, %s: %s\n", dlls[d], langs[l], is ? "set" : "not known"); if (!is) continue;
            asked = 0; watch(TRUE); r1 = cmp(L"\\Registry\\Machine", L"\\REGISTRY\\MACHINE"); a1 = asked; asked = 0; r2 = own && cmpl ? cmpl(L"\\Registry\\Machine", L"\\REGISTRY\\MACHINE", own) : 9; a2 = asked; watch(FALSE);
            printf("  _wcsicmp of plain letters %d, asked %ld; with a locale of its own %d, asked %ld\n", r1, a1, r2, a2);
            for (c = 0; c < 12; c++) {
                LONG lo, up; asked = 0; watch(TRUE); lower(chars[c]); lo = asked; asked = 0; upper(chars[c]); up = asked; watch(FALSE);
                printf("  %04x: lower %04x asked %ld, upper %04x asked %ld\n", chars[c], lower(chars[c]), lo, upper(chars[c]), up);
            }
            set(LC_ALL, "C");
        }
    }
    return 0;
}
