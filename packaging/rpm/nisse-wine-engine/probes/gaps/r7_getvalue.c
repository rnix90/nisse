/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* RegGetValue and SHRegGetValue: which types may be asked for together with expanding.
 * (The size alone of a REG_SZ has room for one more terminator on Windows; Wine's tests call that broken.) */
#include <stdio.h>
#include <windows.h>
#include <shlwapi.h>
int main(void)
{
    static const struct { const char *name; DWORD type; const char *data; DWORD size; } V[] = {
        { "sz", REG_SZ, "plain", 6 }, { "expand", REG_EXPAND_SZ, "%r7var%x", 9 }, { "dword", REG_DWORD, "\1\2\3\4", 4 }, { "multi", REG_MULTI_SZ, "a\0b\0", 5 } };
    static const struct { const char *name; DWORD flags; } F[] = {
        { "SZ", RRF_RT_REG_SZ }, { "EXPAND", RRF_RT_REG_EXPAND_SZ }, { "EXPAND|NOEXPAND", RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND }, { "SZ|EXPAND", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ },
        { "SZ|EXPAND|NOEXPAND", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND }, { "DWORD|EXPAND", RRF_RT_REG_DWORD | RRF_RT_REG_EXPAND_SZ }, { "ANY", RRF_RT_ANY }, { "DWORD", RRF_RT_REG_DWORD }, { "none", 0 } };
    char path[80]; HKEY k; int i, j; setvbuf(stdout, NULL, _IONBF, 0); SetEnvironmentVariableA("r7var", "val");
    sprintf(path, "Software\\nisse.r7.%lu", GetCurrentProcessId());
    RegCreateKeyExA(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &k, NULL);
    for (i = 0; i < 4; i++) RegSetValueExA(k, V[i].name, 0, V[i].type, (const BYTE *)V[i].data, V[i].size);
    for (i = 0; i < 5; i++) for (j = 0; j < 9; j++)
    {
        const char *n = i < 4 ? V[i].name : "missing"; char b[64]; WCHAR w[64], wn[16]; DWORD s, t; LONG r; MultiByteToWideChar(CP_ACP, 0, n, -1, wn, 16);
        memset(b, 0, 64); s = 64; t = 99; r = RegGetValueA(k, NULL, n, F[j].flags, &t, b, &s); printf("RegGetValueA: %s as %s: %ld type %ld size %ld %s\n", n, F[j].name, r, r ? -1 : (long)t, r ? -1 : (long)s, r || t == REG_DWORD ? "" : b);
        memset(w, 0, 128); s = 128; t = 99; r = RegGetValueW(k, NULL, wn, F[j].flags, &t, w, &s); printf("RegGetValueW: %s as %s: %ld type %ld size %ld %ls\n", n, F[j].name, r, r ? -1 : (long)t, r ? -1 : (long)s, r || t == REG_DWORD ? L"" : w);
        if (i && i != 3) { s = 64; r = RegGetValueA(HKEY_CURRENT_USER, path, n, F[j].flags, NULL, NULL, &s); printf("RegGetValueA: size only: %s as %s: %ld size %ld\n", n, F[j].name, r, r ? -1 : (long)s); }
        if (i && i != 3) { s = 64; r = RegGetValueW(k, NULL, wn, F[j].flags, NULL, NULL, &s); printf("RegGetValueW: size only: %s as %s: %ld size %ld\n", n, F[j].name, r, r ? -1 : (long)s); }
        memset(b, 0, 64); s = 64; t = 99; r = SHRegGetValueA(HKEY_CURRENT_USER, path, n, F[j].flags, &t, b, &s); printf("SHRegGetValueA: %s as %s: %ld type %ld\n", n, F[j].name, r, r ? -1 : (long)t);
    }
    RegCloseKey(k); RegDeleteTreeA(HKEY_CURRENT_USER, path); return 0;
}
