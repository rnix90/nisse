/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Test of the powrprof power scheme, setting and value functions.
 * Every output line starts with the name of the function it is about.
 */

#include <stdio.h>
#include <string.h>
#include <windows.h>

/* Skip a function the tested program leaves out (GAP_LEFT lists them) */
static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

/* Power changes are committed in the background; let them land before a read */
static void settle(void)
{
    Sleep(300);
}

typedef DWORD (WINAPI *get_active_fn)(HKEY, GUID **);
typedef DWORD (WINAPI *set_active_fn)(HKEY, const GUID *);
typedef DWORD (WINAPI *enumerate_fn)(HKEY, const GUID *, const GUID *, DWORD, ULONG, UCHAR *, DWORD *);
typedef DWORD (WINAPI *read_value_fn)(HKEY, const GUID *, const GUID *, const GUID *, ULONG *, UCHAR *, DWORD *);
typedef DWORD (WINAPI *read_index_fn)(HKEY, const GUID *, const GUID *, const GUID *, DWORD *);
typedef DWORD (WINAPI *write_index_fn)(HKEY, const GUID *, const GUID *, const GUID *, DWORD);
typedef DWORD (WINAPI *friendly_fn)(HKEY, const GUID *, const GUID *, const GUID *, UCHAR *, DWORD *);
typedef DWORD (WINAPI *duplicate_fn)(HKEY, const GUID *, GUID **);
typedef DWORD (WINAPI *delete_fn)(HKEY, const GUID *);

static get_active_fn pGet;
static set_active_fn pSet;
static enumerate_fn pEnum;
static read_value_fn pReadAC, pReadDC;
static read_index_fn pReadACIdx, pReadDCIdx;
static write_index_fn pWriteACIdx, pWriteDCIdx;
static friendly_fn pFriendly;
static duplicate_fn pDup;
static delete_fn pDel;

/* Public GUIDs from the Windows headers */
static const GUID g_bal = {0x381b4222, 0xf694, 0x41f0, {0x96, 0x85, 0xff, 0x5b, 0xb2, 0x60, 0xdf, 0x2e}};
static const GUID g_hp = {0x8c5e7fda, 0xe8bf, 0x4a96, {0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c}};
static const GUID g_ps = {0xa1841308, 0x3541, 0x4fab, {0xbc, 0x81, 0xf7, 0x15, 0x56, 0xf2, 0x0b, 0x4a}};
static const GUID g_nosub = {0xfea3413e, 0x7e05, 0x4911, {0x9a, 0x71, 0x70, 0x03, 0x31, 0xf1, 0xc2, 0x94}};
static const GUID g_sleep = {0x238c9fa8, 0x0aad, 0x41ed, {0x83, 0xf4, 0x97, 0xbe, 0x24, 0x2c, 0x8f, 0x20}};
static const GUID g_video = {0x7516b95f, 0xf776, 0x4464, {0x8c, 0x53, 0x06, 0x16, 0x7f, 0x40, 0xcc, 0x99}};
static const GUID g_button = {0x4f971e89, 0xeebd, 0x4455, {0xa8, 0xde, 0x9e, 0x59, 0x04, 0x0e, 0x73, 0x47}};
static const GUID g_proc = {0x54533251, 0x82be, 0x4824, {0x96, 0xc1, 0x47, 0xb6, 0x0b, 0x74, 0x0d, 0x00}};
static const GUID g_standby = {0x29f6c1db, 0x86da, 0x48c5, {0x9f, 0xdb, 0xf2, 0xb6, 0x7b, 0x1f, 0x44, 0xda}};
static const GUID g_vtimeout = {0x3c0bc021, 0xc8a8, 0x4e07, {0xa9, 0x73, 0x6b, 0x14, 0xcb, 0xcb, 0x2b, 0x7e}};
static const GUID g_lid = {0x5ca83367, 0x6e45, 0x459f, {0xa2, 0x7b, 0x47, 0x6b, 0x1d, 0x01, 0xc9, 0x36}};
static const GUID g_pbutton = {0x7648efa3, 0xdd9c, 0x4e3e, {0xb5, 0x66, 0x50, 0xf9, 0x29, 0x38, 0x62, 0x80}};
static const GUID g_procmax = {0xbc5038f7, 0x23e0, 0x4960, {0x96, 0xda, 0x33, 0xab, 0xaf, 0x59, 0x35, 0xec}};
static const GUID g_bogus = {0x11111111, 0x2222, 0x3333, {0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44}};

/* Short text for a result code, the same on every Windows */
static const char *ec(DWORD r)
{
    static char buf[32];
    switch (r) {
    case 0: return "ERROR_SUCCESS";
    case 2: return "ERROR_FILE_NOT_FOUND";
    case 5: return "ERROR_ACCESS_DENIED";
    case 87: return "ERROR_INVALID_PARAMETER";
    case 234: return "ERROR_MORE_DATA";
    case 259: return "ERROR_NO_MORE_ITEMS";
    case 1168: return "ERROR_NOT_FOUND";
    }
    sprintf(buf, "code %lu", (unsigned long)r);
    return buf;
}

/* Name of one of the three standard schemes, or other */
static const char *which(const GUID *g)
{
    if (!memcmp(g, &g_bal, sizeof(GUID))) return "balanced";
    if (!memcmp(g, &g_hp, sizeof(GUID))) return "high performance";
    if (!memcmp(g, &g_ps, sizeof(GUID))) return "power saver";
    return "other";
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

/* Wait up to one second until the active scheme reads as want */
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

static void test_get_active(void)
{
    const char *n = "PowerGetActiveScheme";
    GUID *p = NULL, *q = NULL;
    DWORD r;
    GUID g1, g2;
    if (!pGet || skip(n)) return;

    r = pGet(NULL, &p);
    printf("%s: null root: %s, scheme set: %s\n", n, ec(r), p ? "yes" : "no");
    if (r == 0 && p) {
        LocalFree(p);
    }
    p = NULL;
    r = pGet(NULL, &p);
    printf("%s: second call: %s\n", n, ec(r));
    if (r == 0 && p) {
        LocalFree(p);
    }
    r = pGet(HKEY_LOCAL_MACHINE, &p);
    printf("%s: root HKEY_LOCAL_MACHINE: %s, scheme set: %s\n", n, ec(r), p ? "yes" : "no");
    if (r == 0 && p) LocalFree(p);
    p = NULL;
    r = pGet(HKEY_CURRENT_USER, &p);
    printf("%s: root HKEY_CURRENT_USER: %s, scheme set: %s\n", n, ec(r), p ? "yes" : "no");
    if (r == 0 && p) LocalFree(p);

    /* two calls give the same scheme */
    if (get_active(&g1) && get_active(&g2))
        printf("%s: same scheme twice: %s\n", n, memcmp(&g1, &g2, sizeof(GUID)) ? "no" : "yes");
    (void)q;
}

static void test_set_active(void)
{
    const char *n = "PowerSetActiveScheme";
    GUID orig;
    DWORD r;
    int have, i;
    const GUID *list[3] = {&g_bal, &g_hp, &g_ps};

    if (!pSet || !pGet || skip(n)) return;
    have = get_active(&orig);

    for (i = 0; i < 3; i++) {
        r = pSet(NULL, list[i]);
        printf("%s: %s: %s\n", n, which(list[i]), ec(r));
        if (r == 0)
            printf("%s: after setting %s, active reads the same: %s\n", n, which(list[i]),
                   wait_active(list[i]) ? "yes" : "no");
    }

    /* unknown scheme: must fail and leave the active one alone */
    if (have) {
        r = pSet(NULL, &orig);
        printf("%s: restore original: %s\n", n, ec(r));
        printf("%s: original active after restore: %s\n", n, wait_active(&orig) ? "yes" : "no");
    }

    r = pSet(NULL, &g_bogus);
    printf("%s: unknown scheme: %s\n", n, ec(r));
    if (have)
        printf("%s: unknown scheme leaves active unchanged: %s\n", n, wait_active(&orig) ? "yes" : "no");

    r = pSet(HKEY_LOCAL_MACHINE, &g_bal);
    printf("%s: root HKEY_LOCAL_MACHINE: %s\n", n, ec(r));

    if (have) {
        r = pSet(NULL, &orig);
        printf("%s: restore original again: %s\n", n, ec(r));
    }
}

static void enumerate_loop(const char *what, const GUID *scheme, const GUID *sub, DWORD flags)
{
    UCHAR buf[512];
    DWORD size, r;
    ULONG i = 0;
    int found = 0;

    do {
        size = sizeof(buf);
        r = pEnum(NULL, scheme, sub, flags, i, buf, &size);
        if (r == 0) found++;
        i++;
    } while (r == 0 && i < 100);
    printf("PowerEnumerate: %s: entries found: %s, loop ends: %s\n", what, found ? "yes" : "no", ec(r));
}

static void test_enumerate(void)
{
    const char *n = "PowerEnumerate";
    UCHAR buf[512], small[1];
    DWORD size, need, r, f;
    const GUID *subs[4] = {&g_sleep, &g_nosub, &g_proc, &g_bogus};
    int i;
    if (!pEnum || skip(n)) return;

    /* schemes: size query, too small, then full */
    size = 0;
    r = pEnum(NULL, NULL, NULL, 16, 0, NULL, &size);
    printf("%s: schemes size query: %s, size given: %s\n", n, ec(r), size ? "yes" : "no");
    need = size;
    size = 1;
    r = pEnum(NULL, NULL, NULL, 16, 0, small, &size);
    printf("%s: schemes 1-byte buffer: %s, size matches query: %s\n", n, ec(r), size == need ? "yes" : "no");
    size = sizeof(buf);
    r = pEnum(NULL, NULL, NULL, 16, 0, buf, &size);
    printf("%s: schemes index 0 full buffer: %s\n", n, ec(r));
    size = sizeof(buf);
    r = pEnum(NULL, NULL, NULL, 16, 100000, buf, &size);
    printf("%s: schemes index 100000: %s\n", n, ec(r));
    enumerate_loop("schemes loop", NULL, NULL, 16);
    size = sizeof(buf);
    r = pEnum(NULL, &g_bogus, NULL, 16, 0, buf, &size);
    printf("%s: schemes with unknown scheme given (ignored): %s\n", n, ec(r));

    /* subgroups under balanced */
    size = 0;
    r = pEnum(NULL, &g_bal, NULL, 17, 0, NULL, &size);
    printf("%s: subgroups size query: %s, size given: %s\n", n, ec(r), size ? "yes" : "no");
    enumerate_loop("subgroups of balanced", &g_bal, NULL, 17);
    r = pEnum(NULL, &g_bogus, NULL, 17, 0, NULL, &size);
    printf("%s: subgroups of unknown scheme: %s\n", n, ec(r));
    r = pEnum(NULL, NULL, NULL, 17, 0, NULL, &size);
    printf("%s: subgroups with NULL scheme: %s\n", n, ec(r));

    /* settings under each subgroup */
    for (i = 0; i < 4; i++) {
        char what[64];
        sprintf(what, "settings of subgroup %d", i);
        size = 0;
        r = pEnum(NULL, &g_bal, subs[i], 18, 0, NULL, &size);
        printf("%s: %s size query: %s, size given: %s\n", n, what, ec(r), size ? "yes" : "no");
        enumerate_loop(what, &g_bal, subs[i], 18);
    }
    enumerate_loop("settings of high performance", &g_hp, &g_sleep, 18);
    enumerate_loop("settings with NULL subgroup", &g_bal, NULL, 18);
    enumerate_loop("settings with NULL scheme", NULL, &g_sleep, 18);

    /* every flag value, index 0, size query; only the ones that are not invalid */
    for (f = 0; f <= 64; f++) {
        size = 0;
        r = pEnum(NULL, &g_bal, NULL, f, 0, NULL, &size);
        if (r != ERROR_INVALID_PARAMETER)
            printf("%s: flags %lu, size query: %s\n", n, (unsigned long)f, ec(r));
    }
    size = 0;
    r = pEnum(NULL, &g_bal, NULL, 16, 0, NULL, &size);
    printf("%s: flags 16 repeated: %s\n", n, ec(r));
}

static void test_read_value(const char *n, read_value_fn rv)
{
    const GUID *sets[5] = {&g_standby, &g_vtimeout, &g_lid, &g_pbutton, &g_procmax};
    const GUID *subs[5] = {&g_sleep, &g_video, &g_button, &g_button, &g_proc};
    const char *names[5] = {"standby", "video timeout", "lid action", "power button", "max processor"};
    UCHAR buf[64];
    ULONG type = 0;
    DWORD size, need, r;
    int i;
    if (!rv || skip(n)) return;

    size = 0;
    r = rv(NULL, &g_bal, &g_sleep, &g_standby, &type, NULL, &size);
    printf("%s: balanced standby size query: %s, size given: %s\n", n, ec(r), size ? "yes" : "no");
    need = size;
    size = 1;
    memset(buf, 0xAA, sizeof(buf));
    r = rv(NULL, &g_bal, &g_sleep, &g_standby, &type, buf, &size);
    printf("%s: balanced standby 1-byte buffer: %s, size matches query: %s, buffer untouched: %s\n", n, ec(r),
           size == need ? "yes" : "no", buf[0] == 0xAA ? "yes" : "no");
    size = sizeof(buf);
    r = rv(NULL, &g_bal, &g_sleep, &g_standby, &type, buf, &size);
    if (r == 0)
        printf("%s: balanced standby full buffer: %s, type %lu, size %lu\n", n, ec(r), (unsigned long)type, (unsigned long)size);
    else
        printf("%s: balanced standby full buffer: %s\n", n, ec(r));

    for (i = 0; i < 5; i++) {
        size = sizeof(buf);
        type = 0;
        r = rv(NULL, &g_bal, subs[i], sets[i], &type, buf, &size);
        if (r == 0)
            printf("%s: balanced %s: %s, type %lu, size %lu\n", n, names[i], ec(r), (unsigned long)type, (unsigned long)size);
        else
            printf("%s: balanced %s: %s\n", n, names[i], ec(r));
    }

    size = sizeof(buf);
    r = rv(NULL, &g_bogus, &g_sleep, &g_standby, &type, buf, &size);
    printf("%s: unknown scheme: %s\n", n, ec(r));
    size = sizeof(buf);
    r = rv(NULL, &g_bal, &g_bogus, &g_standby, &type, buf, &size);
    printf("%s: unknown subgroup: %s\n", n, ec(r));
    size = sizeof(buf);
    r = rv(NULL, &g_bal, &g_sleep, &g_bogus, &type, buf, &size);
    printf("%s: unknown setting: %s\n", n, ec(r));
    size = sizeof(buf);
    r = rv(NULL, &g_bal, &g_sleep, &g_nosub, &type, buf, &size);
    printf("%s: setting is a subgroup GUID: %s\n", n, ec(r));
    size = sizeof(buf);
    r = rv(HKEY_LOCAL_MACHINE, &g_bal, &g_sleep, &g_standby, &type, buf, &size);
    printf("%s: root HKEY_LOCAL_MACHINE: %s\n", n, ec(r));
    size = sizeof(buf);
    r = rv(NULL, NULL, &g_sleep, &g_standby, &type, buf, &size);
    printf("%s: NULL scheme: %s\n", n, ec(r));
    size = sizeof(buf);
    r = rv(NULL, &g_bal, NULL, &g_standby, &type, buf, &size);
    printf("%s: NULL subgroup: %s\n", n, r ? "failure" : "ERROR_SUCCESS");
    size = sizeof(buf);
    r = rv(NULL, &g_bal, &g_sleep, NULL, &type, buf, &size);
    printf("%s: NULL setting: %s\n", n, ec(r));

    /* Written values are checked in test_write_index, on a copy scheme */
}

static void test_read_index(const char *n, read_index_fn rd)
{
    DWORD v, r;
    int i;
    const GUID *sets[5] = {&g_standby, &g_vtimeout, &g_lid, &g_pbutton, &g_procmax};
    const GUID *subs[5] = {&g_sleep, &g_video, &g_button, &g_button, &g_proc};
    const char *names[5] = {"standby", "video timeout", "lid action", "power button", "max processor"};
    if (!rd || skip(n)) return;

    v = 0xdeadbeef;
    r = rd(NULL, &g_bal, &g_sleep, &g_standby, &v);
    printf("%s: balanced standby: %s, value set: %s\n", n, ec(r), (r == 0 && v != 0xdeadbeef) ? "yes" : "no");
    for (i = 0; i < 5; i++) {
        v = 0xdeadbeef;
        r = rd(NULL, &g_bal, subs[i], sets[i], &v);
        printf("%s: balanced %s: %s, value set: %s\n", n, names[i], ec(r), (r == 0 && v != 0xdeadbeef) ? "yes" : "no");
    }
    v = 0xdeadbeef;
    r = rd(NULL, &g_bogus, &g_sleep, &g_standby, &v);
    printf("%s: unknown scheme: %s, value untouched: %s\n", n, ec(r), v == 0xdeadbeef ? "yes" : "no");
    v = 0xdeadbeef;
    r = rd(NULL, &g_bal, &g_bogus, &g_standby, &v);
    printf("%s: unknown subgroup: %s, value untouched: %s\n", n, ec(r), v == 0xdeadbeef ? "yes" : "no");
    v = 0xdeadbeef;
    r = rd(NULL, &g_bal, &g_sleep, &g_bogus, &v);
    printf("%s: unknown setting: %s, value untouched: %s\n", n, ec(r), v == 0xdeadbeef ? "yes" : "no");
    v = 0xdeadbeef;
    r = rd(HKEY_LOCAL_MACHINE, &g_bal, &g_sleep, &g_standby, &v);
    printf("%s: root HKEY_LOCAL_MACHINE: %s\n", n, ec(r));
    v = 0xdeadbeef;
    r = rd(NULL, &g_bal, NULL, &g_standby, &v);
    printf("%s: NULL subgroup: %s\n", n, r ? "failure" : "ERROR_SUCCESS");
    v = 0xdeadbeef;
    r = rd(NULL, &g_bal, &g_sleep, NULL, &v);
    printf("%s: NULL setting: %s\n", n, ec(r));
    v = 0xdeadbeef;
    r = rd(NULL, NULL, &g_sleep, &g_standby, &v);
    printf("%s: NULL scheme: %s\n", n, ec(r));
}

/* Writes go only to sch, a copy of Balanced that is not active, so the
   test never changes the standby timeout of the running power plan. */
static void test_write_index(const char *n, write_index_fn wr, read_index_fn rd, const GUID *sch)
{
    const DWORD vals[4] = {0, 60, 1234, 0xffffffff};
    DWORD w, r, back;
    int i;
    char rb[64];
    if (!wr || !sch || skip(n)) return;

    for (i = 0; i < 4; i++) {
        w = vals[i];
        r = wr(NULL, sch, &g_sleep, &g_standby, w);
        settle();
        if (r == 0 && rd) {
            DWORD r2 = 0;
            int k;
            back = 0xdeadbeef;
            for (k = 0; k < 15; k++) {
                r2 = rd(NULL, sch, &g_sleep, &g_standby, &back);
                if (r2 == 0 && back == w) break;
                Sleep(100);
            }
            if (r2 == 0) sprintf(rb, "%s", back == w ? "same" : "different");
            else sprintf(rb, "read %s", ec(r2));
        } else {
            sprintf(rb, "not read");
        }
        printf("%s: copy scheme standby value %lu: %s, reads back %s\n", n, (unsigned long)w, ec(r), rb);
    }

    w = 600;
    r = wr(NULL, &g_bogus, &g_sleep, &g_standby, w);
    printf("%s: unknown scheme: %s\n", n, ec(r));
    r = wr(NULL, sch, &g_bogus, &g_standby, w);
    printf("%s: unknown subgroup: %s\n", n, ec(r));
    r = wr(NULL, sch, &g_sleep, &g_bogus, w);
    printf("%s: unknown setting: %s\n", n, ec(r));
    r = wr(HKEY_LOCAL_MACHINE, sch, &g_sleep, &g_standby, w);
    printf("%s: root HKEY_LOCAL_MACHINE: %s\n", n, ec(r));
    r = wr(NULL, sch, NULL, &g_standby, w);
    printf("%s: NULL subgroup: %s\n", n, r ? "failure" : "ERROR_SUCCESS");
    r = wr(NULL, sch, &g_sleep, NULL, w);
    printf("%s: NULL setting: %s\n", n, ec(r));
}

static void test_friendly(void)
{
    const char *n = "PowerReadFriendlyName";
    UCHAR buf[512], small[4];
    DWORD size, need, r;
    if (!pFriendly || skip(n)) return;

    size = 0;
    r = pFriendly(NULL, &g_bal, NULL, NULL, NULL, &size);
    printf("%s: balanced scheme size query: %s, size given: %s\n", n, ec(r), size ? "yes" : "no");
    need = size;
    size = sizeof(buf);
    r = pFriendly(NULL, &g_bal, NULL, NULL, buf, &size);
    printf("%s: balanced scheme full buffer: %s, name non-empty: %s, size matches query: %s\n", n, ec(r),
           buf[0] || buf[1] ? "yes" : "no", size == need ? "yes" : "no");
    size = 4;
    memset(small, 0xAA, sizeof(small));
    r = pFriendly(NULL, &g_bal, NULL, NULL, small, &size);
    printf("%s: balanced scheme 4-byte buffer: %s, buffer untouched: %s\n", n, ec(r), small[0] == 0xAA ? "yes" : "no");
    size = need - 1;
    r = pFriendly(NULL, &g_bal, NULL, NULL, buf, &size);
    printf("%s: balanced scheme one byte short: %s\n", n, ec(r));


    size = sizeof(buf);
    r = pFriendly(NULL, &g_bal, &g_sleep, &g_standby, buf, &size);
    printf("%s: standby setting full buffer: %s\n", n, ec(r));
    size = sizeof(buf);
    r = pFriendly(NULL, &g_bal, &g_video, &g_vtimeout, buf, &size);
    printf("%s: video timeout full buffer: %s\n", n, ec(r));
    size = sizeof(buf);
    r = pFriendly(NULL, &g_bal, &g_button, &g_lid, buf, &size);
    printf("%s: lid action full buffer: %s\n", n, ec(r));
    size = sizeof(buf);
    r = pFriendly(NULL, &g_bal, &g_proc, &g_procmax, buf, &size);
    printf("%s: max processor full buffer: %s\n", n, ec(r));
    size = sizeof(buf);
    r = pFriendly(NULL, &g_bogus, NULL, NULL, buf, &size);
    printf("%s: unknown scheme: %s\n", n, ec(r));
    size = sizeof(buf);
    r = pFriendly(NULL, &g_bal, &g_bogus, NULL, buf, &size);
    printf("%s: unknown subgroup: %s\n", n, ec(r));
    size = sizeof(buf);
    r = pFriendly(NULL, &g_bal, &g_sleep, &g_bogus, buf, &size);
    printf("%s: unknown setting: %s\n", n, ec(r));
    size = sizeof(buf);
    r = pFriendly(NULL, NULL, NULL, NULL, buf, &size);
    printf("%s: NULL scheme: %s\n", n, ec(r));
    size = sizeof(buf);
    r = pFriendly(HKEY_LOCAL_MACHINE, &g_bal, NULL, NULL, buf, &size);
    printf("%s: root HKEY_LOCAL_MACHINE: %s\n", n, ec(r));
}

static void test_duplicate_delete(void)
{
    const char *n = "PowerDuplicateScheme";
    const char *d_n = "PowerDeleteScheme";
    const GUID *src[3] = {&g_bal, &g_hp, &g_ps};
    const char *srcname[3] = {"balanced", "high performance", "power saver"};
    GUID *d;
    DWORD r;
    int i;

    if (pDup && !skip(n)) {
        for (i = 0; i < 3; i++) {
            d = NULL;
            r = pDup(NULL, src[i], &d);
            printf("%s: %s: %s, new scheme set: %s\n", n, srcname[i], ec(r), d ? "yes" : "no");
            if (r == 0 && d) {
                printf("%s: %s: new scheme differs from source: %s\n", n, srcname[i],
                       memcmp(d, src[i], sizeof(GUID)) ? "yes" : "no");
                if (pDel && !skip(d_n)) {
                    r = pDel(NULL, d);
                    printf("%s: delete copy of %s: %s\n", d_n, srcname[i], ec(r));
                    r = pDel(NULL, d);
                    printf("%s: delete copy of %s again: %s\n", d_n, srcname[i], ec(r));
                }
                LocalFree(d);
            }
        }
        d = NULL;
        r = pDup(NULL, &g_bogus, &d);
        printf("%s: unknown scheme: %s, destination set: %s\n", n, ec(r), d ? "yes" : "no");
        if (d) LocalFree(d);
    }

    if (pDel && !skip(d_n)) {
        r = pDel(NULL, &g_bogus);
        printf("%s: unknown scheme: %s\n", d_n, ec(r));
        r = pDel(HKEY_LOCAL_MACHINE, &g_bogus);
        printf("%s: root HKEY_LOCAL_MACHINE, unknown scheme: %s\n", d_n, ec(r));
    }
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
    LOAD(pEnum, enumerate_fn, "PowerEnumerate");
    LOAD(pReadAC, read_value_fn, "PowerReadACValue");
    LOAD(pReadDC, read_value_fn, "PowerReadDCValue");
    LOAD(pReadACIdx, read_index_fn, "PowerReadACValueIndex");
    LOAD(pReadDCIdx, read_index_fn, "PowerReadDCValueIndex");
    LOAD(pWriteACIdx, write_index_fn, "PowerWriteACValueIndex");
    LOAD(pWriteDCIdx, write_index_fn, "PowerWriteDCValueIndex");
    LOAD(pFriendly, friendly_fn, "PowerReadFriendlyName");
    LOAD(pDup, duplicate_fn, "PowerDuplicateScheme");
    LOAD(pDel, delete_fn, "PowerDeleteScheme");
#undef LOAD

    test_get_active();
    test_set_active();
    test_enumerate();
    test_read_value("PowerReadACValue", pReadAC);
    test_read_value("PowerReadDCValue", pReadDC);
    test_read_index("PowerReadACValueIndex", pReadACIdx);
    test_read_index("PowerReadDCValueIndex", pReadDCIdx);
    /* One copy of Balanced serves both write tests; it is never active */
    {
        GUID *copy = NULL;
        DWORD cr = pDup ? pDup(NULL, &g_bal, &copy) : ERROR_INVALID_PARAMETER;
        if (cr == 0 && copy) {
            test_write_index("PowerWriteACValueIndex", pWriteACIdx, pReadACIdx, copy);
            test_write_index("PowerWriteDCValueIndex", pWriteDCIdx, pReadDCIdx, copy);
            if (pDel) pDel(NULL, copy);
            LocalFree(copy);
        } else {
            printf("PowerWriteACValueIndex: no copy scheme, writes not tested: %s\n", ec(cr));
            printf("PowerWriteDCValueIndex: no copy scheme, writes not tested: %s\n", ec(cr));
        }
    }
    test_friendly();
    test_duplicate_delete();

    settle();
    printf("done\n");
    return 0;
}
