/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* HKEY_CLASSES_ROOT as one view of the classes of the user and of the machine: parts that come and go, the two views of 64 bits, a replaced root */
#include <stdio.h>
#include <windows.h>
#include <ole2.h>

static char rpath[64], name[64], upath[128], mpath[128];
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
        put(U, "", "both", "user"); put(U, "", "onlyu", "user"); put(U, "", "D", "user"); put(U, "Sboth", "v", "user"); put(U, "Sb", "v", "user"); put(U, "Sd", "v", "user"); put(U, "Sboth\\deepu", "v", "user"); }
    if (where & 2) { RegCreateKeyExA(HKEY_LOCAL_MACHINE, mpath, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &M, NULL);
        put(M, "", "both", "machine"); put(M, "", "A", "machine"); put(M, "", "onlym", "machine"); put(M, "Sboth", "v", "machine"); put(M, "Sboth", "w", "machine"); put(M, "Sa", "v", "machine"); put(M, "Sc", "v", "machine"); put(M, "Sboth\\deepm", "v", "machine"); }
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

static HKEY open_view(REGSAM access) { HKEY k = 0; LONG r = RegOpenKeyExA(HKEY_CLASSES_ROOT, name, 0, access, &k); if (r) printf(" open %ld", r); return k; }

int main(void)
{
    static const char *const W[] = { "nobody", "user", "machine", "both" };
    int w, i; HKEY v, s, t; LONG r; DWORD d; char b[300];
    setvbuf(stdout, NULL, _IONBF, 0);
    sprintf(name, "nisse.view.%lu", GetCurrentProcessId()); sprintf(upath, "Software\\Classes\\%s", name); strcpy(mpath, upath); sprintf(rpath, "Software\\nisse.view.root.%lu", GetCurrentProcessId());

    /* a key that is made from the root */
    wipe(); r = RegCreateKeyExA(HKEY_CLASSES_ROOT, name, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &v, &d); RegSetValueExA(v, "v", 0, REG_SZ, (const BYTE *)"made", 5);
    printf("RegCreateKeyExA: root: %ld, %lu, handle %s: user %s, machine %s\n", r, d, kind(v), get(HKEY_CURRENT_USER, upath, "v"), get(HKEY_LOCAL_MACHINE, mpath, "v"));
    /* the other part comes and goes while the handle is open */
    put(HKEY_CURRENT_USER, upath, "v", "user"); printf("RegQueryValueExA: user part came: %s\n", get(v, "", "v"));
    { DWORD n = 64; b[0] = 0; r = RegQueryValueExA(v, "v", NULL, NULL, (BYTE *)b, &n); printf("RegQueryValueExA: user part came, same handle: %ld %s\n", r, b); }
    r = RegSetValueExA(v, "v", 0, REG_SZ, (const BYTE *)"again", 6); printf("RegSetValueExA: user part came: %ld: user %s, machine %s\n", r, get(HKEY_CURRENT_USER, upath, "v"), get(HKEY_LOCAL_MACHINE, mpath, "v"));
    RegCloseKey(v); v = open_view(KEY_ALL_ACCESS); RegDeleteTreeA(HKEY_CURRENT_USER, upath);
    { DWORD n = 64; b[0] = 0; r = RegQueryValueExA(v, "v", NULL, NULL, (BYTE *)b, &n); printf("RegQueryValueExA: user part went: %ld %s\n", r, b); }
    r = RegSetValueExA(v, "v", 0, REG_SZ, (const BYTE *)"third", 6); printf("RegSetValueExA: user part went: %ld: machine %s\n", r, get(HKEY_LOCAL_MACHINE, mpath, "v"));
    r = RegOpenKeyExA(v, "", 0, KEY_READ, &s); printf("RegOpenKeyExA: user part went: %ld\n", r);
    r = RegCreateKeyExA(v, "late", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &s, &d); printf("RegCreateKeyExA: user part went: %ld\n", r);
    RegCloseKey(v);
    /* the two views of a 64-bit Windows: a class id */
    for (w = 1; w < 4; w++) for (i = 0; i < 3; i++)
    {
        static const REGSAM V[] = { 0, KEY_WOW64_64KEY, KEY_WOW64_32KEY }; char id[100]; HKEY c; int j;
        sprintf(id, "Software\\Classes\\CLSID\\%s", name);
        if (w & 1) { RegCreateKeyExA(HKEY_CURRENT_USER, id, 0, NULL, 0, KEY_ALL_ACCESS | V[i], NULL, &c, NULL); put(c, "", "v", "user"); RegCloseKey(c); }
        if (w & 2) { RegCreateKeyExA(HKEY_LOCAL_MACHINE, id, 0, NULL, 0, KEY_ALL_ACCESS | V[i], NULL, &c, NULL); put(c, "", "v", "machine"); RegCloseKey(c); }
        printf("KEY_WOW64: %s: made with %d, read with:", W[w], i);
        for (j = 0; j < 3; j++) { DWORD n = 64; strcpy(b, "-"); if (!RegOpenKeyExA(HKEY_CLASSES_ROOT, id + 17, 0, KEY_READ | V[j], &c)) { RegQueryValueExA(c, "v", NULL, NULL, (BYTE *)b, &n); printf(" %s/%s", b, kind(c)); RegCloseKey(c); } else printf(" none"); }
        { DWORD n = 64; sprintf(b, "Wow6432Node\\%s", id + 17); if (!RegOpenKeyExA(HKEY_CLASSES_ROOT, b, 0, KEY_READ | KEY_WOW64_64KEY, &c)) { strcpy(b, "-"); RegQueryValueExA(c, "v", NULL, NULL, (BYTE *)b, &n); printf(", below Wow6432Node %s", b); RegCloseKey(c); } else printf(", below Wow6432Node none"); }
        printf("\n");
        for (j = 1; j < 3; j++) { RegDeleteKeyExA(HKEY_CURRENT_USER, id, V[j], 0); RegDeleteKeyExA(HKEY_LOCAL_MACHINE, id, V[j], 0); }
    }
    /* handles */
    r = RegOpenKeyExA(HKEY_CLASSES_ROOT, NULL, 0, KEY_READ, &v); printf("RegOpenKeyExA: root, no name: %ld, predefined %d\n", r, v == HKEY_CLASSES_ROOT);
    r = RegOpenKeyExA(HKEY_CLASSES_ROOT, "", 0, KEY_READ, &v); printf("RegOpenKeyExA: root, empty name: %ld, %s, predefined %d\n", r, kind(v), v == HKEY_CLASSES_ROOT); 
    r = RegOpenUserClassesRoot(GetCurrentProcessToken(), 0, KEY_READ, &t); printf("RegOpenUserClassesRoot: %ld, handle %s\n", r, r ? "" : kind(t));
    if (!r) { make(1); r = RegOpenKeyExA(t, name, 0, KEY_READ, &s); printf("RegOpenUserClassesRoot: key of the user: %ld %s\n", r, r ? "" : kind(s)); make(2); r = RegOpenKeyExA(t, name, 0, KEY_READ, &s); printf("RegOpenUserClassesRoot: key of the machine: %ld %s\n", r, r ? "" : kind(s)); RegCloseKey(t); }
    /* a program that puts another key in the place of the root */
    wipe(); make(1); RegCreateKeyExA(HKEY_CURRENT_USER, rpath, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &t, NULL); put(t, "inside", "v", "there");
    r = RegOverridePredefKey(HKEY_CLASSES_ROOT, t); printf("RegOverridePredefKey: %ld: inside %s, user's %s", r, get(HKEY_CLASSES_ROOT, "inside", "v"), get(HKEY_CLASSES_ROOT, name, "both"));
    r = RegOpenKeyExA(HKEY_CLASSES_ROOT, "inside", 0, KEY_READ, &s); printf(", handle %s\n", r ? "none" : kind(s)); 
    { static const WCHAR prog[] = L"nisse.view.prog"; CLSID id; HRESULT hr; WCHAR wp[64]; HKEY c; char pp[400];
      swprintf(wp, 64, L"%ls.%lu", prog, GetCurrentProcessId()); sprintf(pp, "Software\\Classes\\%ls\\CLSID", wp);
      RegCreateKeyExA(HKEY_CURRENT_USER, pp, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &c, NULL); RegSetValueExA(c, NULL, 0, REG_SZ, (const BYTE *)"{11111111-2222-3333-4444-555555555555}", 39); RegCloseKey(c);
      hr = CLSIDFromProgID(wp, &id); printf("CLSIDFromProgID: user's id while the root is replaced: %#lx\n", hr);
      sprintf(pp, "%ls.x\\CLSID", wp); RegCreateKeyExA(t, pp, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &c, NULL); RegSetValueExA(c, NULL, 0, REG_SZ, (const BYTE *)"{11111111-2222-3333-4444-555555555555}", 39); RegCloseKey(c);
      wcscat(wp, L".x"); hr = CLSIDFromProgID(wp, &id); printf("CLSIDFromProgID: id only in the replaced root: %#lx\n", hr);
      sprintf(pp, "Software\\Classes\\%ls.%lu", prog, GetCurrentProcessId()); RegDeleteTreeA(HKEY_CURRENT_USER, pp); }
    RegOverridePredefKey(HKEY_CLASSES_ROOT, NULL); printf("RegOverridePredefKey: back: user's %s\n", get(HKEY_CLASSES_ROOT, name, "both"));
    RegCloseKey(t); RegDeleteTreeA(HKEY_CURRENT_USER, rpath); wipe(); return 0;
}
