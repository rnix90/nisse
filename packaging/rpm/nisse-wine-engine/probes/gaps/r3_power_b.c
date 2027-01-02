/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Second test of the powrprof power scheme functions: friendly names of
 * settings without a subgroup, names of copied plans, and deleting the
 * plan that is active. Every output line starts with the function name.
 */

#include <stdio.h>
#include <string.h>
#include <windows.h>

typedef DWORD (WINAPI *get_active_fn)(HKEY, GUID **);
typedef DWORD (WINAPI *set_active_fn)(HKEY, const GUID *);
typedef DWORD (WINAPI *friendly_fn)(HKEY, const GUID *, const GUID *, const GUID *, UCHAR *, DWORD *);
typedef DWORD (WINAPI *duplicate_fn)(HKEY, const GUID *, GUID **);
typedef DWORD (WINAPI *delete_fn)(HKEY, const GUID *);

typedef DWORD (WINAPI *read_index_fn)(HKEY, const GUID *, const GUID *, const GUID *, DWORD *);

static const char *ec(DWORD r);

static get_active_fn pGet;
static set_active_fn pSet;
static friendly_fn pFriendly;
static duplicate_fn pDup;
static delete_fn pDel;
static read_index_fn pReadAC, pReadDC;

/* Public GUIDs from the Windows headers */
static const GUID g_bal = {0x381b4222, 0xf694, 0x41f0, {0x96, 0x85, 0xff, 0x5b, 0xb2, 0x60, 0xdf, 0x2e}};
static const GUID g_sleep = {0x238c9fa8, 0x0aad, 0x41ed, {0x83, 0xf4, 0x97, 0xbe, 0x24, 0x2c, 0x8f, 0x20}};
static const GUID g_standby = {0x29f6c1db, 0x86da, 0x48c5, {0x9f, 0xdb, 0xf2, 0xb6, 0x7b, 0x1f, 0x44, 0xda}};
static const GUID g_hibernate = {0x9d7815a6, 0x7ee4, 0x497e, {0x88, 0x88, 0x51, 0x5a, 0x05, 0xf0, 0x23, 0x64}};
static const GUID g_video = {0x7516b95f, 0xf776, 0x4464, {0x8c, 0x53, 0x06, 0x16, 0x7f, 0x40, 0xcc, 0x99}};
static const GUID g_vtimeout = {0x3c0bc021, 0xc8a8, 0x4e07, {0xa9, 0x73, 0x6b, 0x14, 0xcb, 0xcb, 0x2b, 0x7e}};
static const GUID g_button = {0x4f971e89, 0xeebd, 0x4455, {0xa8, 0xde, 0x9e, 0x59, 0x04, 0x0e, 0x73, 0x47}};
static const GUID g_lid = {0x5ca83367, 0x6e45, 0x459f, {0xa2, 0x7b, 0x47, 0x6b, 0x1d, 0x01, 0xc9, 0x36}};
static const GUID g_pbutton = {0x7648efa3, 0xdd9c, 0x4e3e, {0xb5, 0x66, 0x50, 0xf9, 0x29, 0x38, 0x62, 0x80}};
static const GUID g_sbutton = {0x96996bc0, 0xad50, 0x47ec, {0x92, 0x3b, 0x6f, 0x41, 0x87, 0x4d, 0xd9, 0xeb}};
static const GUID g_proc = {0x54533251, 0x82be, 0x4824, {0x96, 0xc1, 0x47, 0xb6, 0x0b, 0x74, 0x0d, 0x00}};
static const GUID g_procmin = {0x893dee8e, 0x2bef, 0x41e0, {0x89, 0xc6, 0xb5, 0x5d, 0x09, 0x29, 0x96, 0x4c}};
static const GUID g_procmax = {0xbc5038f7, 0x23e0, 0x4960, {0x96, 0xda, 0x33, 0xab, 0xaf, 0x59, 0x35, 0xec}};

/* Starting index values of the standard settings, AC and DC */
static void test_default_values(void)
{
    const char *n = "PowerReadACValueIndex";
    const GUID *subs[8] = {&g_sleep, &g_sleep, &g_video, &g_button, &g_button, &g_button, &g_proc, &g_proc};
    const GUID *sets[8] = {&g_standby, &g_hibernate, &g_vtimeout, &g_lid, &g_pbutton, &g_sbutton, &g_procmin, &g_procmax};
    const char *labels[8] = {"standby", "hibernate", "video timeout", "lid", "power button",
                             "sleep button", "min processor", "max processor"};
    DWORD v, r;
    int i;

    for (i = 0; i < 8; i++) {
        v = 0xdeadbeef;
        r = pReadAC(NULL, &g_bal, subs[i], sets[i], &v);
        printf("%s: AC %s: %s, value %lu\n", n, labels[i], ec(r), (unsigned long)v);
    }
    for (i = 0; i < 8; i++) {
        v = 0xdeadbeef;
        r = pReadDC(NULL, &g_bal, subs[i], sets[i], &v);
        printf("PowerReadDCValueIndex: DC %s: %s, value %lu\n", labels[i], ec(r), (unsigned long)v);
    }
}

/* Short text for a result code, the same on every Windows */
static const char *ec(DWORD r)
{
    static char buf[32];
    switch (r) {
    case 0: return "ERROR_SUCCESS";
    case 2: return "ERROR_FILE_NOT_FOUND";
    case 5: return "ERROR_ACCESS_DENIED";
    case 50: return "ERROR_NOT_SUPPORTED";
    case 87: return "ERROR_INVALID_PARAMETER";
    case 234: return "ERROR_MORE_DATA";
    case 1168: return "ERROR_NOT_FOUND";
    }
    sprintf(buf, "code %lu", (unsigned long)r);
    return buf;
}

/* Read the active scheme into out; 1 when it worked */
static int get_active(GUID *out)
{
    GUID *p = NULL;
    if (pGet(NULL, &p) != 0 || !p) return 0;
    *out = *p;
    LocalFree(p);
    return 1;
}

/* Wait up to three seconds until the active scheme reads as want */
static int wait_active(const GUID *want)
{
    GUID cur;
    int i;
    for (i = 0; i < 30; i++) {
        if (get_active(&cur) && !memcmp(&cur, want, sizeof(GUID))) return 1;
        Sleep(100);
    }
    return 0;
}

/* Friendly name of a setting that is given without its subgroup */
static void test_friendly_no_subgroup(void)
{
    const char *n = "PowerReadFriendlyName";
    UCHAR buf[512];
    DWORD size, r;

    memset(buf, 0, sizeof(buf));
    size = sizeof(buf);
    r = pFriendly(NULL, &g_bal, NULL, &g_standby, buf, &size);
    printf("%s: setting without subgroup: %s", n, ec(r));
    if (r == 0) printf(", name non-empty: %s", (buf[0] || buf[1]) ? "yes" : "no");
    printf("\n");

    memset(buf, 0, sizeof(buf));
    size = sizeof(buf);
    r = pFriendly(NULL, &g_bal, &g_sleep, NULL, buf, &size);
    printf("%s: subgroup only: %s", n, ec(r));
    if (r == 0) printf(", name non-empty: %s", (buf[0] || buf[1]) ? "yes" : "no");
    printf("\n");
}

/* Deleting a plan while it is the active one */
static void test_delete_active(void)
{
    const char *n = "PowerDeleteScheme";
    GUID orig, *copy = NULL;
    DWORD r, rs;
    int have;

    have = get_active(&orig);
    r = pDup(NULL, &g_bal, &copy);
    if (r || !copy) {
        printf("%s: no copy of balanced, not tested: %s\n", n, ec(r));
        return;
    }

    rs = pSet(NULL, copy);
    printf("%s: set the copy active: %s\n", n, ec(rs));
    if (rs == 0) {
        wait_active(copy);
        r = pDel(NULL, copy);
        printf("%s: delete the active copy: %s\n", n, ec(r));
    }

    if (have) {
        rs = pSet(NULL, &orig);
        printf("%s: restore original active: %s\n", n, ec(rs));
    }
    /* remove the copy if the delete above did not */
    r = pDel(NULL, copy);
    if (r != 0 && r != ERROR_FILE_NOT_FOUND)
        printf("%s: remove copy: %s\n", n, ec(r));
    LocalFree(copy);
}

/* Name of a copied plan, compared with the name of its source */
static void test_duplicate_name(void)
{
    const char *n = "PowerDuplicateScheme";
    UCHAR a[512], b[512];
    DWORD sa, sb, ra, rb, r;
    GUID *copy = NULL;

    r = pDup(NULL, &g_bal, &copy);
    if (r || !copy) {
        printf("%s: copy of balanced, not tested: %s\n", n, ec(r));
        return;
    }
    sa = sizeof(a);
    ra = pFriendly(NULL, &g_bal, NULL, NULL, a, &sa);
    sb = sizeof(b);
    rb = pFriendly(NULL, copy, NULL, NULL, b, &sb);
    printf("%s: friendly names read: %s, %s\n", n, ec(ra), ec(rb));
    if (ra == 0 && rb == 0)
        printf("%s: copy name equals source name: %s\n", n,
               (sa == sb && !memcmp(a, b, sa)) ? "yes" : "no");
    r = pDel(NULL, copy);
    printf("%s: remove copy: %s\n", n, ec(r));
    LocalFree(copy);
}

int main(void)
{
    HMODULE dll;

    setvbuf(stdout, NULL, _IONBF, 0);
    dll = LoadLibraryA("powrprof.dll");
    if (!dll) {
        printf("powrprof.dll: not loaded\n");
        return 1;
    }

#define LOAD(p, t, name) do { p = (t)GetProcAddress(dll, name); if (!p) printf("%s: missing\n", name); } while (0)
    LOAD(pGet, get_active_fn, "PowerGetActiveScheme");
    LOAD(pSet, set_active_fn, "PowerSetActiveScheme");
    LOAD(pFriendly, friendly_fn, "PowerReadFriendlyName");
    LOAD(pDup, duplicate_fn, "PowerDuplicateScheme");
    LOAD(pDel, delete_fn, "PowerDeleteScheme");
    LOAD(pReadAC, read_index_fn, "PowerReadACValueIndex");
    LOAD(pReadDC, read_index_fn, "PowerReadDCValueIndex");
#undef LOAD

    if (pReadAC && pReadDC) test_default_values();
    if (pFriendly) test_friendly_no_subgroup();
    if (pGet && pSet && pDup && pDel) test_delete_active();
    if (pDup && pDel && pFriendly) test_duplicate_name();

    printf("done\n");
    return 0;
}
