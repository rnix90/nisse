/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* HKEY_CLASSES_ROOT as one view of the classes of the user and of the machine: where each call reads and writes */
#include <stdio.h>
#include <windows.h>

static char name[64], upath[128], mpath[128];
static HKEY U, M; /* the key in the two places, or 0 */
static const char *kind(HKEY k) { return !k ? "none" : ((ULONG_PTR)k & 3) == 2 ? "view" : ((ULONG_PTR)k & 3) ? "odd" : "plain"; }

static void wipe(void)
{
    if (U) RegCloseKey(U);
    if (M) RegCloseKey(M);
    U = M = 0;
    RegDeleteTreeA(HKEY_CURRENT_USER, upath); RegDeleteTreeA(HKEY_LOCAL_MACHINE, mpath);
}

static void put(HKEY k, const char *sub, const char *val, const char *data)
{
    HKEY s; RegCreateKeyExA(k, sub, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &s, NULL);
    if (data) RegSetValueExA(s, val, 0, REG_SZ, (const BYTE *)data, strlen(data) + 1);
    RegCloseKey(s);
}

/* where: 1 the user has the key, 2 the machine, 3 both */
static void make(int where)
{
    wipe();
    if (where & 1) { RegCreateKeyExA(HKEY_CURRENT_USER, upath, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &U, NULL);
        put(U, "", "both", "user"); put(U, "", "D", "user"); put(U, "", "onlyu", "user"); put(U, "Sboth", "v", "user"); put(U, "Sb", "v", "user"); put(U, "Sd", "v", "user"); put(U, "Sboth\\deepu", "v", "user"); }
    if (where & 2) { RegCreateKeyExA(HKEY_LOCAL_MACHINE, mpath, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &M, NULL);
        put(M, "", "A", "machine"); put(M, "", "both", "machine"); put(M, "", "onlym", "machine"); put(M, "Sboth", "v", "machine"); put(M, "Sboth", "w", "machine"); put(M, "Sa", "v", "machine"); put(M, "Sc", "v", "machine"); put(M, "Sboth\\deepm", "v", "machine"); }
}

static const char *get(HKEY k, const char *sub, const char *val)
{
    static char b[4][64]; static int i; DWORD n = 64, type; LONG r; HKEY s; i = (i + 1) & 3;
    if (!k) return "-";
    if ((r = RegOpenKeyExA(k, sub, 0, KEY_READ, &s))) { sprintf(b[i], "key %ld", r); return b[i]; }
    b[i][0] = 0; r = RegQueryValueExA(s, val, NULL, &type, (BYTE *)b[i], &n); RegCloseKey(s);
    if (r) sprintf(b[i], "error %ld", r);
    return b[i];
}

/* read by path, so that a part that was not there at the start is seen when it comes */
static const char *at(HKEY root, const char *sub, const char *val)
{
    char path[256]; sprintf(path, "%s%s%s", upath, *sub ? "\\" : "", sub); return get(root, path, val);
}

static HKEY open_view(REGSAM access) { HKEY k = 0; LONG r = RegOpenKeyExA(HKEY_CLASSES_ROOT, name, 0, access, &k); if (r) printf(" open %ld", r); return k; }

static void list(const char *what, HKEY k)
{
    char n[64]; WCHAR w[64]; DWORD i, l, keys = 99, vals = 99, maxk = 99, maxv = 99, maxd = 99; LONG r;
    printf("RegEnumKeyExA: %s:", what);
    for (i = 0; l = 64, !(r = RegEnumKeyExA(k, i, n, &l, NULL, NULL, NULL, NULL)); i++) printf(" %s", n);
    printf(": end %ld\n", r);
    printf("RegEnumKeyExW: %s:", what);
    for (i = 0; l = 64, !(r = RegEnumKeyExW(k, i, w, &l, NULL, NULL, NULL, NULL)); i++) printf(" %ls", w);
    printf(": end %ld\n", r);
    printf("RegEnumValueA: %s:", what);
    for (i = 0; l = 64, !(r = RegEnumValueA(k, i, n, &l, NULL, NULL, NULL, NULL)); i++) printf(" %s=%s", n, get(k, "", n));
    printf(": end %ld\n", r);
    printf("RegEnumValueW: %s:", what);
    for (i = 0; !(r = (l = 64, RegEnumValueW(k, i, w, &l, NULL, NULL, NULL, NULL))); i++) printf(" %ls", w);
    printf(": end %ld\n", r);
    r = RegQueryInfoKeyA(k, NULL, NULL, NULL, &keys, &maxk, NULL, &vals, &maxv, &maxd, NULL, NULL);
    printf("RegQueryInfoKeyA: %s: %ld: keys %lu, longest %lu, values %lu, longest %lu, data %lu\n", what, r, keys, maxk, vals, maxv, maxd);
    r = RegQueryInfoKeyW(k, NULL, NULL, NULL, &keys, &maxk, NULL, &vals, &maxv, &maxd, NULL, NULL);
    printf("RegQueryInfoKeyW: %s: %ld: keys %lu, longest %lu, values %lu, longest %lu, data %lu\n", what, r, keys, maxk, vals, maxv, maxd);
}

int main(void)
{
    static const char *const W[] = { "nobody", "user", "machine", "both" };
    int w, i; HKEY v, s, t; LONG r; DWORD d; char b[300];
    setvbuf(stdout, NULL, _IONBF, 0);
    sprintf(name, "nisse.view.%lu", GetCurrentProcessId()); sprintf(upath, "Software\\Classes\\%s", name); strcpy(mpath, upath);

    for (w = 0; w < 4; w++)
    {
        make(w); printf("RegOpenKeyExA: %s:", W[w]); v = open_view(KEY_ALL_ACCESS); printf(" handle %s\n", kind(v)); if (!v) continue;
        printf("RegQueryValueExA: %s: both %s, onlyu %s, onlym %s, neither %s\n", W[w], get(v, "", "both"), get(v, "", "onlyu"), get(v, "", "onlym"), get(v, "", "neither"));
        printf("RegOpenKeyExA: %s: below: Sboth v %s, w %s, Sa %s, Sb %s, Sx %s\n", W[w], get(v, "Sboth", "v"), get(v, "Sboth", "w"), get(v, "Sa", "v"), get(v, "Sb", "v"), get(v, "Sx", "v"));
        printf("RegOpenKeyExA: %s: two below: deepu %s, deepm %s\n", W[w], get(v, "Sboth\\deepu", "v"), get(v, "Sboth\\deepm", "v"));
        r = RegOpenKeyExA(v, "Sboth", 0, KEY_READ, &s); printf("RegOpenKeyExA: %s: handle below: %ld %s\n", W[w], r, r ? "" : kind(s)); if (!r) RegCloseKey(s);
        r = RegOpenKeyExA(v, NULL, 0, KEY_READ, &s); printf("RegOpenKeyExA: %s: same key: %ld %s, same handle %d\n", W[w], r, kind(s), s == v); if (!r && s != v) RegCloseKey(s);
        r = RegOpenKeyExW(v, L"", 0, KEY_READ, &s); printf("RegOpenKeyExW: %s: same key: %ld %s, same handle %d\n", W[w], r, kind(s), s == v); if (!r && s != v) RegCloseKey(s);
        list(W[w], v);
        d = 64; b[0] = 0; r = RegGetValueA(v, "Sboth", "w", RRF_RT_ANY, NULL, b, &d); printf("RegGetValueA: %s: Sboth w: %ld %s\n", W[w], r, b);
        { LONG l = 64; put(v, "", "", NULL); b[0] = 0; r = RegQueryValueA(v, "Sboth", b, &l); printf("RegQueryValueA: %s: %ld %s\n", W[w], r, b); }

        /* writing values */
        for (i = 0; i < 4; i++)
        {
            static const char *const N[] = { "both", "onlyu", "onlym", "new" };
            make(w); RegCloseKey(v); v = open_view(KEY_ALL_ACCESS); r = RegSetValueExA(v, N[i], 0, REG_SZ, (const BYTE *)"set", 4);
            printf("RegSetValueExA: %s: %s: %ld: user %s, machine %s, view %s\n", W[w], N[i], r, at(HKEY_CURRENT_USER, "", N[i]), at(HKEY_LOCAL_MACHINE, "", N[i]), get(v, "", N[i]));
            make(w); RegCloseKey(v); v = open_view(KEY_ALL_ACCESS); r = RegDeleteValueA(v, N[i]);
            printf("RegDeleteValueA: %s: %s: %ld: user %s, machine %s, view %s", W[w], N[i], r, at(HKEY_CURRENT_USER, "", N[i]), at(HKEY_LOCAL_MACHINE, "", N[i]), get(v, "", N[i]));
            r = RegDeleteValueW(v, i == 0 ? L"both" : i == 1 ? L"onlyu" : i == 2 ? L"onlym" : L"new"); printf("; again %ld: user %s, machine %s\n", r, at(HKEY_CURRENT_USER, "", N[i]), at(HKEY_LOCAL_MACHINE, "", N[i]));
        }
        /* making keys */
        for (i = 0; i < 5; i++)
        {
            static const char *const N[] = { "Snew", "Snew\\two", "Sboth", "Sb\\three", "Sa\\four" };
            make(w); RegCloseKey(v); v = open_view(KEY_ALL_ACCESS); s = 0; d = 9; r = RegCreateKeyExA(v, N[i], 0, NULL, 0, KEY_ALL_ACCESS, NULL, &s, &d);
            RegSetValueExA(s, "v", 0, REG_SZ, (const BYTE *)"made", 5);
            printf("RegCreateKeyExA: %s: %s: %ld, %lu, handle %s: user %s, machine %s\n", W[w], N[i], r, d, kind(s), at(HKEY_CURRENT_USER, N[i], "v"), at(HKEY_LOCAL_MACHINE, N[i], "v")); if (s) RegCloseKey(s);
        }
        /* taking keys away */
        for (i = 0; i < 4; i++)
        {
            static const char *const N[] = { "Sb", "Sa", "Sboth\\deepm", "Sboth" };
            make(w); RegCloseKey(v); v = open_view(KEY_ALL_ACCESS); r = RegDeleteKeyA(v, N[i]);
            printf("RegDeleteKeyA: %s: %s: %ld: user %s, machine %s", W[w], N[i], r, at(HKEY_CURRENT_USER, N[i], "v"), at(HKEY_LOCAL_MACHINE, N[i], "v"));
            r = RegDeleteKeyA(v, N[i]); printf("; again %ld: user %s, machine %s\n", r, at(HKEY_CURRENT_USER, N[i], "v"), at(HKEY_LOCAL_MACHINE, N[i], "v"));
        }
        make(w); RegCloseKey(v); v = open_view(KEY_ALL_ACCESS); r = RegDeleteTreeA(v, "Sboth");
        printf("RegDeleteTreeA: %s: Sboth: %ld: user %s, machine %s\n", W[w], r, at(HKEY_CURRENT_USER, "Sboth", "v"), at(HKEY_LOCAL_MACHINE, "Sboth", "v"));
        printf("RegDeleteTreeA: %s: Sboth: two below: user %s, machine %s\n", W[w], at(HKEY_CURRENT_USER, "Sboth\\deepu", "v"), at(HKEY_LOCAL_MACHINE, "Sboth\\deepm", "v"));
        make(w); RegCloseKey(v); v = open_view(KEY_ALL_ACCESS); r = RegDeleteTreeA(v, NULL);
        printf("RegDeleteTreeA: %s: itself: %ld: user %s, machine %s; %s, %s\n", W[w], r, at(HKEY_CURRENT_USER, "Sboth", "v"), at(HKEY_LOCAL_MACHINE, "Sboth", "v"), at(HKEY_CURRENT_USER, "", "onlyu"), at(HKEY_LOCAL_MACHINE, "", "onlym"));
        make(w); RegCloseKey(v); v = open_view(KEY_ALL_ACCESS); r = RegDeleteKeyA(HKEY_CLASSES_ROOT, name); printf("RegDeleteKeyA: %s: with keys below: %ld\n", W[w], r);
        RegCloseKey(v);
    }
    wipe(); return 0;
}
