/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* RegEnumKeyEx and RegEnumValue below HKEY_CLASSES_ROOT, while keys and values are made and deleted between two calls */
#include <stdio.h>
#include <windows.h>
static char base[80]; static HKEY view, user, machine;
static void mk(HKEY p, const char *n){ HKEY k; if (!RegCreateKeyExA(p, n, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &k, NULL)) RegCloseKey(k); RegSetValueExA(p, n, 0, REG_SZ, (const BYTE *)n, 2); }
static void rm(HKEY p, const char *n){ RegDeleteKeyA(p, n); RegDeleteValueA(p, n); }
static void start(void)
{
    char s[120]; const char *c;
    RegCreateKeyExA(HKEY_CLASSES_ROOT, base, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &machine, NULL); RegCloseKey(machine);
    sprintf(s, "Software\\Classes\\%s", base);
    RegOpenKeyExA(HKEY_LOCAL_MACHINE, s, 0, KEY_ALL_ACCESS, &machine); RegCreateKeyExA(HKEY_CURRENT_USER, s, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &user, NULL);
    for (c = "acegi"; *c; c++) { char n[2] = { *c }; mk(machine, n); }
    for (c = "bcfgj"; *c; c++) { char n[2] = { *c }; mk(user, n); }
    RegOpenKeyExA(HKEY_CLASSES_ROOT, base, 0, KEY_ALL_ACCESS, &view);
}
static void stop(void)
{
    char s[120]; RegCloseKey(view); RegCloseKey(user); RegCloseKey(machine); sprintf(s, "Software\\Classes\\%s", base);
    RegDeleteTreeA(HKEY_CURRENT_USER, s); RegDeleteTreeA(HKEY_LOCAL_MACHINE, s);
}
static void at(BOOL v, DWORD i)
{
    char n[20] = ""; DWORD l = 20; LONG r = v ? RegEnumValueA(view, i, n, &l, NULL, NULL, NULL, NULL) : RegEnumKeyExA(view, i, n, &l, NULL, NULL, NULL, NULL);
    if (r) printf(" %lu:%ld", i, r); else printf(" %lu:%s", i, n);
}
static void row(const char *what, int step, HKEY *place, BOOL make, const char *name)
{
    int v; DWORD i;
    for (v = 0; v < 2; v++)
    {
        start(); printf("%s: %s after %d:", v ? "RegEnumValueA" : "RegEnumKeyExA", what, step);
        for (i = 0; i < 11; i++) { at(v, i); if ((int)i == step) { if (make) mk(*place, name); else rm(*place, name); printf(" |"); } }
        printf("\n"); stop();
    }
}
int main(void)
{
    int v, k; DWORD i; setvbuf(stdout, NULL, _IONBF, 0); sprintf(base, "nisse.r7e.%lu", GetCurrentProcessId());
    row("nothing", -1, &user, TRUE, "");
    row("delete a of the machine", 4, &machine, FALSE, "a"); row("delete b of the user", 4, &user, FALSE, "b");
    row("delete c of the user", 4, &user, FALSE, "c"); row("delete c of the machine", 4, &machine, FALSE, "c");
    row("delete c through the view", 4, &view, FALSE, "c"); row("delete g of the user", 4, &user, FALSE, "g");
    row("delete e through the view", 3, &view, FALSE, "e"); row("delete j of the user", 3, &user, FALSE, "j");
    row("make d of the user", 4, &user, TRUE, "d"); row("make d of the machine", 4, &machine, TRUE, "d"); row("make a of the user", 4, &user, TRUE, "a");
    row("make d through the view", 4, &view, TRUE, "d"); row("make h of the user", 2, &user, TRUE, "h"); row("make b of the machine", 4, &machine, TRUE, "b");
    for (v = 0; v < 2; v++)
    {
        const char *f = v ? "RegEnumValueA" : "RegEnumKeyExA"; char n[20]; DWORD l;
        start(); printf("%s: backward:", f); for (i = 9; i != ~0u; i--) at(v, i); printf("\n"); stop();
        start(); printf("%s: out of order:", f); at(v, 5); at(v, 2); at(v, 7); at(v, 3); at(v, 4); at(v, 20); at(v, 1); printf("\n"); stop();
        for (k = 0; k < 2; k++)
        {
            start(); printf("%s: delete what index %d shows:", f, k);
            for (i = 0; i < 12; i++) { l = 20; if ((v ? RegEnumValueA(view, k, n, &l, NULL, NULL, NULL, NULL) : RegEnumKeyExA(view, k, n, &l, NULL, NULL, NULL, NULL))) break; printf(" %s", n); if (v) RegDeleteValueA(view, n); else RegDeleteKeyA(view, n); }
            printf("\n"); stop();
        }
    }
    return 0;
}
