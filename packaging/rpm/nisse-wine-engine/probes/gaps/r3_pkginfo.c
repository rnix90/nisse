/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests the package functions of kernelbase on a machine without packages. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>

#define PART_MASK 0xFFFFFFFFu

/* Parts to run: bit set in PART_MASK. */
static int part(unsigned bit)
{
    return (PART_MASK & bit) != 0;
}

typedef void *PKG_REF;

typedef struct
{
    UINT32 reserved;
    UINT32 processorArchitecture;
    ULONGLONG version;
    WCHAR *name;
    WCHAR *publisher;
    WCHAR *resourceId;
    WCHAR *publisherId;
} PKG_ID;

typedef LONG (WINAPI *open_fn)(const WCHAR *, UINT32, PKG_REF *);
typedef LONG (WINAPI *getpath_fn)(const PKG_ID *, UINT32, UINT32 *, WCHAR *);
typedef LONG (WINAPI *pathname_fn)(const WCHAR *, UINT32 *, WCHAR *);
typedef LONG (WINAPI *group_fn)(const WCHAR *, UINT32 *, WCHAR **, UINT32 *, WCHAR *);
typedef LONG (WINAPI *find_fn)(const WCHAR *, UINT32, UINT32 *, WCHAR **, UINT32 *, WCHAR *, UINT32 *);
typedef LONG (WINAPI *handle_fn)(HANDLE, UINT32 *, WCHAR *);

/* Probe values: 0 to 0xffff, then each single bit from 16 to 31. */
#define PROBE_COUNT 0x10010u

/* Reserved values: 0 to 0xfff, then each single bit from 12 to 31. */
#define PROBE_SMALL_COUNT 0x1014u

/* Filter values: 0 to 0x3fff, then each single bit from 14 to 31 (time limit of the test). */
#define PROBE_MID_COUNT 0x4012u

static UINT32 probe_mid(UINT32 i)
{
    return i <= 0x3fffu ? i : 1u << (14 + (i - 0x4000u));
}

static UINT32 probe_small(UINT32 i)
{
    return i <= 0xfffu ? i : 1u << (12 + (i - 0x1000u));
}

static UINT32 probe_value(UINT32 i)
{
    return i <= 0xffffu ? i : 1u << (16 + (i - 0x10000u));
}

/* Leave out a function named in GAP_LEFT (",NAME,NAME2,"). */
static int skip(const char *name)
{
    char a[4000], b[200];

    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

/* Name of a result code; the text is valid until the next call. */
static const char *errname(LONG r)
{
    static char buf[32];

    switch (r)
    {
    case 0: return "ERROR_SUCCESS";
    case 1: return "ERROR_INVALID_FUNCTION";
    case 2: return "ERROR_FILE_NOT_FOUND";
    case 3: return "ERROR_PATH_NOT_FOUND";
    case 5: return "ERROR_ACCESS_DENIED";
    case 6: return "ERROR_INVALID_HANDLE";
    case 50: return "ERROR_NOT_SUPPORTED";
    case 87: return "ERROR_INVALID_PARAMETER";
    case 122: return "ERROR_INSUFFICIENT_BUFFER";
    case 234: return "ERROR_MORE_DATA";
    case 1168: return "ERROR_NOT_FOUND";
    case 15700: return "APPMODEL_ERROR_NO_PACKAGE";
    case 15703: return "APPMODEL_ERROR_NO_APPLICATION";
    }
    sprintf(buf, "code %ld", (long)r);
    return buf;
}

/* Runs of probe values with the same answer, printed only when the answer differs from the usual one. */
typedef struct
{
    int on;
    UINT32 lo, hi;
    LONG res;
} run_t;

static void run_flush(const char *fn, const char *what, run_t *r)
{
    if (!r->on) return;
    if (r->lo == r->hi)
        printf("%s: %s %#x -> %s\n", fn, what, (unsigned)r->lo, errname(r->res));
    else
        printf("%s: %s %#x to %#x -> %s\n", fn, what, (unsigned)r->lo, (unsigned)r->hi, errname(r->res));
    r->on = 0;
}

static void run_feed(const char *fn, const char *what, run_t *r, UINT32 v, LONG res, LONG usual)
{
    if (res == usual)
    {
        run_flush(fn, what, r);
        return;
    }
    if (r->on && r->res == res && r->hi + 1 == v)
    {
        r->hi = v;
        return;
    }
    run_flush(fn, what, r);
    r->on = 1;
    r->lo = r->hi = v;
    r->res = res;
}

static void fmt_u(char *s, int has, UINT32 v)
{
    if (has) sprintf(s, "%u", (unsigned)v);
    else strcpy(s, "NULL");
}

static void make_rep(WCHAR *out, int n)
{
    int i;

    for (i = 0; i < n; i++) out[i] = L'A';
    out[n] = 0;
}

/* OpenPackageInfoByFullName */

static void try_open(open_fn f, const char *label, const WCHAR *name, UINT32 reserved)
{
    PKG_REF ref = (PKG_REF)(ULONG_PTR)1;
    const char *state;
    LONG r = f(name, reserved, &ref);

    if (ref == (PKG_REF)(ULONG_PTR)1) state = "unchanged";
    else if (!ref) state = "NULL";
    else state = "set";
    printf("OpenPackageInfoByFullName: %s, reserved %#x -> %s, reference %s\n",
           label, (unsigned)reserved, errname(r), state);
}

static void test_open(open_fn f)
{
    static WCHAR lname[80];
    const WCHAR *good = L"Fake_1.0.0.0_x64__8wekyb3d8bbwe";
    PKG_REF d = NULL;
    run_t rr;
    LONG base;
    UINT32 i;

    make_rep(lname, 50);
    wcscpy(lname + 50, L"_1.0.0.0_x64__8wekyb3d8bbwe");
    memset(&rr, 0, sizeof(rr));

    try_open(f, "NULL name", NULL, 0);
    try_open(f, "empty name", L"", 0);
    try_open(f, "name only", L"Fake", 0);
    try_open(f, "full name", good, 0);
    try_open(f, "full name, reserved 1", good, 1);
    try_open(f, "full name, reserved all ones", good, 0xffffffffu);
    try_open(f, "full name, publisher id 12 characters", L"Fake_1.0.0.0_x64__8wekyb3d8bbw", 0);
    try_open(f, "full name, publisher id 14 characters", L"Fake_1.0.0.0_x64__8wekyb3d8bbwex", 0);
    try_open(f, "full name, no version", L"Fake_x64__8wekyb3d8bbwe", 0);
    try_open(f, "full name, bad version", L"Fake_1_x64__8wekyb3d8bbwe", 0);
    try_open(f, "full name, no architecture", L"Fake_1.0.0.0__8wekyb3d8bbwe", 0);
    try_open(f, "full name, resource id", L"Fake_1.0.0.0_x64_en-us_8wekyb3d8bbwe", 0);
    try_open(f, "full name, upper case", L"FAKE_1.0.0.0_X64__8WEKYB3D8BBWE", 0);
    try_open(f, "family name instead of full name", L"Fake_8wekyb3d8bbwe", 0);
    try_open(f, "name of 50 characters", lname, 0);

    /* every value of reserved */
    base = f(good, 0, &d);
    for (i = 0; i < PROBE_SMALL_COUNT; i++)
    {
        UINT32 v = probe_small(i);
        PKG_REF x = NULL;
        LONG r = f(good, v, &x);

        run_feed("OpenPackageInfoByFullName", "reserved", &rr, v, r, base);
    }
    run_flush("OpenPackageInfoByFullName", "reserved", &rr);
}

/* GetPackagePath */

static void make_id(PKG_ID *id)
{
    id->reserved = 0;
    id->processorArchitecture = 9; /* PROCESSOR_ARCHITECTURE_AMD64 */
    id->version = 0x0001000000000000ULL; /* 1.0.0.0 */
    id->name = L"Fake";
    id->publisher = L"CN=Fake";
    id->resourceId = NULL;
    id->publisherId = L"8wekyb3d8bbwe";
}

static void try_getpath(getpath_fn f, const char *label, const PKG_ID *id, UINT32 reserved,
                        UINT32 len_in, int with_buf)
{
    WCHAR buf[300];
    UINT32 n = len_in;
    LONG r;

    memset(buf, 0, sizeof(buf));
    r = f(id, reserved, &n, with_buf ? buf : NULL);
    printf("GetPackagePath: %s, reserved %#x, length in %u, buffer %s -> %s, length out %u\n",
           label, (unsigned)reserved, (unsigned)len_in, with_buf ? "yes" : "no", errname(r), (unsigned)n);
}

static void test_getpath(getpath_fn f)
{
    static WCHAR n50[64], n51[64];
    PKG_ID good, tmp;
    WCHAR buf[300];
    UINT32 n;
    LONG base;
    run_t rr, ra;
    UINT32 i;

    make_rep(n50, 50);
    make_rep(n51, 51);
    make_id(&good);
    memset(&rr, 0, sizeof(rr));
    memset(&ra, 0, sizeof(ra));

    try_getpath(f, "full id, length 0, no buffer", &good, 0, 0, 0);
    try_getpath(f, "full id, length 1, buffer", &good, 0, 1, 1);
    try_getpath(f, "full id, length 300, buffer", &good, 0, 300, 1);
    try_getpath(f, "id NULL", NULL, 0, 300, 1);

    tmp = good; tmp.name = NULL;
    try_getpath(f, "name NULL", &tmp, 0, 300, 1);
    tmp = good; tmp.name = L"";
    try_getpath(f, "name empty", &tmp, 0, 300, 1);
    tmp = good; tmp.name = L"A";
    try_getpath(f, "name 1 character", &tmp, 0, 300, 1);
    tmp = good; tmp.name = L"Fa";
    try_getpath(f, "name 2 characters", &tmp, 0, 300, 1);
    tmp = good; tmp.name = n50;
    try_getpath(f, "name 50 characters", &tmp, 0, 300, 1);
    tmp = good; tmp.name = n51;
    try_getpath(f, "name 51 characters", &tmp, 0, 300, 1);
    tmp = good; tmp.publisher = NULL;
    try_getpath(f, "publisher NULL", &tmp, 0, 300, 1);
    tmp = good; tmp.publisherId = NULL;
    try_getpath(f, "publisher id NULL", &tmp, 0, 300, 1);
    tmp = good; tmp.publisherId = L"8wekyb3d8bbw";
    try_getpath(f, "publisher id 12 characters", &tmp, 0, 300, 1);
    tmp = good; tmp.publisherId = L"8wekyb3d8bbwex";
    try_getpath(f, "publisher id 14 characters", &tmp, 0, 300, 1);
    tmp = good; tmp.publisherId = L"";
    try_getpath(f, "publisher id empty", &tmp, 0, 300, 1);
    tmp = good; tmp.resourceId = L"en-us";
    try_getpath(f, "resource id en-us", &tmp, 0, 300, 1);
    tmp = good; tmp.version = 0;
    try_getpath(f, "version 0", &tmp, 0, 300, 1);
    tmp = good; tmp.version = ~0ULL;
    try_getpath(f, "version all ones", &tmp, 0, 300, 1);

    /* every value of reserved, with a valid id */
    n = 300;
    base = f(&good, 0, &n, buf);
    for (i = 0; i < PROBE_SMALL_COUNT; i++)
    {
        UINT32 v = probe_small(i);
        LONG r;

        n = 300;
        r = f(&good, v, &n, buf);
        run_feed("GetPackagePath", "reserved", &rr, v, r, base);
    }
    run_flush("GetPackagePath", "reserved", &rr);

    /* every value of the processor architecture */
    tmp = good;
    n = 300;
    base = f(&tmp, 0, &n, buf);
    for (i = 0; i < PROBE_COUNT; i++)
    {
        UINT32 v = probe_value(i);
        LONG r;

        tmp.processorArchitecture = v;
        n = 300;
        r = f(&tmp, 0, &n, buf);
        run_feed("GetPackagePath", "processor architecture", &ra, v, r, base);
    }
    run_flush("GetPackagePath", "processor architecture", &ra);
}

/* GetPackagePathByFullName and GetStagedPackagePathByFullName */

static void try_pathname(pathname_fn f, const char *fn, const char *label, const WCHAR *name,
                         int has_len, UINT32 len_in, int with_buf)
{
    WCHAR buf[300];
    UINT32 n = len_in;
    char li[16], lo[16];
    LONG r;

    memset(buf, 0, sizeof(buf));
    r = f(name, has_len ? &n : NULL, with_buf ? buf : NULL);
    fmt_u(li, has_len, len_in);
    fmt_u(lo, has_len, n);
    printf("%s: %s, length in %s, buffer %s -> %s, length out %s\n",
           fn, label, li, with_buf ? "yes" : "no", errname(r), lo);
}

static void test_pathname(pathname_fn f, const char *fn)
{
    static WCHAR lname[80];
    const WCHAR *good = L"Fake_1.0.0.0_x64__8wekyb3d8bbwe";

    make_rep(lname, 50);
    wcscpy(lname + 50, L"_1.0.0.0_x64__8wekyb3d8bbwe");

    try_pathname(f, fn, "name NULL, length 0", NULL, 1, 0, 0);
    try_pathname(f, fn, "name empty, length 0", L"", 1, 0, 0);
    try_pathname(f, fn, "name only, length 0", L"Fake", 1, 0, 0);
    try_pathname(f, fn, "full name, length 0, no buffer", good, 1, 0, 0);
    try_pathname(f, fn, "full name, length NULL, no buffer", good, 0, 0, 0);
    try_pathname(f, fn, "full name, length 0, buffer", good, 1, 0, 1);
    try_pathname(f, fn, "full name, length 1, buffer", good, 1, 1, 1);
    try_pathname(f, fn, "full name, length 300, buffer", good, 1, 300, 1);
    try_pathname(f, fn, "full name, length 300, no buffer", good, 1, 300, 0);
    try_pathname(f, fn, "full name, publisher id 12 characters", L"Fake_1.0.0.0_x64__8wekyb3d8bbw", 1, 300, 1);
    try_pathname(f, fn, "full name, publisher id 14 characters", L"Fake_1.0.0.0_x64__8wekyb3d8bbwex", 1, 300, 1);
    try_pathname(f, fn, "full name, no version", L"Fake_x64__8wekyb3d8bbwe", 1, 300, 1);
    try_pathname(f, fn, "full name, bad version", L"Fake_1_x64__8wekyb3d8bbwe", 1, 300, 1);
    try_pathname(f, fn, "full name, no architecture", L"Fake_1.0.0.0__8wekyb3d8bbwe", 1, 300, 1);
    try_pathname(f, fn, "full name, resource id", L"Fake_1.0.0.0_x64_en-us_8wekyb3d8bbwe", 1, 300, 1);
    try_pathname(f, fn, "full name, upper case", L"FAKE_1.0.0.0_X64__8WEKYB3D8BBWE", 1, 300, 1);
    try_pathname(f, fn, "family name instead of full name", L"Fake_8wekyb3d8bbwe", 1, 300, 1);
    try_pathname(f, fn, "name of 50 characters, full", lname, 1, 300, 1);
}

/* GetPackagesByPackageFamily */

static const struct
{
    const char *label;
    const WCHAR *name;
} fams[] =
{
    {"valid family", L"Fake_8wekyb3d8bbwe"},
    {"publisher id 12 characters", L"Fake_8wekyb3d8bbw"},
    {"publisher id 14 characters", L"Fake_8wekyb3d8bbwex"},
    {"no underscore", L"Fake8wekyb3d8bbwe"},
    {"empty name", L"_8wekyb3d8bbwe"},
    {"empty string", L""},
    {"empty publisher id", L"Fake_"},
    {"upper case publisher id", L"Fake_8WEKYB3D8BBWE"},
    {"two underscores", L"a_b_8wekyb3d8bbwe"},
    {"name of 2 characters", L"Fa_8wekyb3d8bbwe"},
    {"invalid character in publisher id", L"Fake_8wekyb3d8bbw!"},
    {"space in name", L"Fa ke_8wekyb3d8bbwe"},
    {"dot in name", L"Fake.Name_8wekyb3d8bbwe"},
    {"full name instead of family", L"Fake_1.0.0.0_x64__8wekyb3d8bbwe"},
};

static void try_group(group_fn f, const char *label, const WCHAR *family, int has_count, UINT32 count_in,
                      int has_names, int has_len, UINT32 len_in, int with_buf)
{
    UINT32 c = count_in, l = len_in;
    WCHAR *names[4] = {NULL, NULL, NULL, NULL};
    WCHAR buf[64];
    char ci[16], li[16], co[16], lo[16];
    LONG r;

    memset(buf, 0, sizeof(buf));
    r = f(family, has_count ? &c : NULL, has_names ? names : NULL, has_len ? &l : NULL, with_buf ? buf : NULL);
    fmt_u(ci, has_count, count_in);
    fmt_u(li, has_len, len_in);
    fmt_u(co, has_count, c);
    fmt_u(lo, has_len, l);
    printf("GetPackagesByPackageFamily: %s, count in %s, names %s, length in %s, buffer %s -> %s, count out %s, length out %s\n",
           label, ci, has_names ? "yes" : "no", li, with_buf ? "yes" : "no", errname(r), co, lo);
}

static void test_group(group_fn f)
{
    static WCHAR lfam[80];
    UINT32 i;

    make_rep(lfam, 50);
    wcscpy(lfam + 50, L"_8wekyb3d8bbwe");

    for (i = 0; i < sizeof(fams) / sizeof(fams[0]); i++)
        try_group(f, fams[i].label, fams[i].name, 1, 0, 0, 1, 0, 0);
    try_group(f, "family name of 50 characters", lfam, 1, 0, 0, 1, 0, 0);
    try_group(f, "family NULL", NULL, 1, 0, 0, 1, 0, 0);
    try_group(f, "valid family, count NULL", L"Fake_8wekyb3d8bbwe", 0, 0, 0, 1, 0, 0);
    try_group(f, "valid family, length NULL", L"Fake_8wekyb3d8bbwe", 1, 0, 0, 0, 0, 0);
    try_group(f, "valid family, count 4, length 10, buffer", L"Fake_8wekyb3d8bbwe", 1, 4, 1, 1, 10, 1);
    try_group(f, "valid family, count 4, names NULL, length 10, buffer", L"Fake_8wekyb3d8bbwe", 1, 4, 0, 1, 10, 1);
    try_group(f, "valid family, count 0, length 0, buffer", L"Fake_8wekyb3d8bbwe", 1, 0, 0, 1, 0, 1);
    try_group(f, "valid family, count 0, names NULL, length 10, buffer", L"Fake_8wekyb3d8bbwe", 1, 0, 0, 1, 10, 1);
    try_group(f, "valid family, count 4, length 0, no buffer", L"Fake_8wekyb3d8bbwe", 1, 4, 1, 1, 0, 0);
    try_group(f, "valid family, count 4, names NULL, length 0, no buffer", L"Fake_8wekyb3d8bbwe", 1, 4, 0, 1, 0, 0);
    try_group(f, "valid family, count 0, names yes, length 10, no buffer", L"Fake_8wekyb3d8bbwe", 1, 0, 1, 1, 10, 0);
    try_group(f, "valid family, count 4, names yes, length 10, no buffer", L"Fake_8wekyb3d8bbwe", 1, 4, 1, 1, 10, 0);
    try_group(f, "valid family, count 4, names NULL, length 0, buffer", L"Fake_8wekyb3d8bbwe", 1, 4, 0, 1, 0, 1);
}

/* FindPackagesByPackageFamily */

static void try_find(find_fn f, const char *label, const WCHAR *family, UINT32 filters,
                     int has_count, UINT32 count_in, int has_names, int has_len, UINT32 len_in,
                     int with_buf, int has_props)
{
    UINT32 c = count_in, l = len_in, p = 0xabcdu;
    WCHAR *names[4] = {NULL, NULL, NULL, NULL};
    WCHAR buf[64];
    char ci[16], li[16], co[16], lo[16], po[16];
    LONG r;

    memset(buf, 0, sizeof(buf));
    r = f(family, filters, has_count ? &c : NULL, has_names ? names : NULL, has_len ? &l : NULL,
          with_buf ? buf : NULL, has_props ? &p : NULL);
    fmt_u(ci, has_count, count_in);
    fmt_u(li, has_len, len_in);
    fmt_u(co, has_count, c);
    fmt_u(lo, has_len, l);
    fmt_u(po, has_props, p);
    printf("FindPackagesByPackageFamily: %s, filters %#x, count in %s, names %s, length in %s, buffer %s, properties %s -> %s, count out %s, length out %s, properties out %s\n",
           label, (unsigned)filters, ci, has_names ? "yes" : "no", li, with_buf ? "yes" : "no",
           has_props ? "yes" : "no", errname(r), co, lo, po);
}

static void test_find(find_fn f)
{
    static WCHAR lfam[80];
    UINT32 i, base_filter = 0x10u;
    LONG base;
    run_t rr;
    UINT32 c, l;

    make_rep(lfam, 50);
    wcscpy(lfam + 50, L"_8wekyb3d8bbwe");
    memset(&rr, 0, sizeof(rr));

    for (i = 0; i < sizeof(fams) / sizeof(fams[0]); i++)
        try_find(f, fams[i].label, fams[i].name, base_filter, 1, 0, 0, 1, 0, 0, 0);
    try_find(f, "family name of 50 characters", lfam, base_filter, 1, 0, 0, 1, 0, 0, 0);
    try_find(f, "family NULL", NULL, base_filter, 1, 0, 0, 1, 0, 0, 0);
    try_find(f, "valid family, filter 0x10, count NULL", L"Fake_8wekyb3d8bbwe", base_filter, 0, 0, 0, 1, 0, 0, 0);
    try_find(f, "valid family, filter 0x10, length NULL", L"Fake_8wekyb3d8bbwe", base_filter, 1, 0, 0, 0, 0, 0, 0);
    try_find(f, "valid family, filter 0x10, properties", L"Fake_8wekyb3d8bbwe", base_filter, 1, 0, 0, 1, 0, 0, 1);
    try_find(f, "valid family, count 4, names, length 10, buffer", L"Fake_8wekyb3d8bbwe", base_filter, 1, 4, 1, 1, 10, 1, 1);
    try_find(f, "valid family, filter 0x20", L"Fake_8wekyb3d8bbwe", 0x20u, 1, 0, 0, 1, 0, 0, 0);
    try_find(f, "valid family, filter 0x80", L"Fake_8wekyb3d8bbwe", 0x80u, 1, 0, 0, 1, 0, 0, 0);

    /* every filter value up to 0x3fff and every single bit, with a valid family; usual answer is 0x10 */
    c = 0; l = 0;
    base = f(L"Fake_8wekyb3d8bbwe", base_filter, &c, NULL, &l, NULL, NULL);
    for (i = 0; i < PROBE_MID_COUNT; i++)
    {
        UINT32 v = probe_mid(i);
        LONG r;

        c = 0; l = 0;
        r = f(L"Fake_8wekyb3d8bbwe", v, &c, NULL, &l, NULL, NULL);
        run_feed("FindPackagesByPackageFamily", "filters", &rr, v, r, base);
    }
    run_flush("FindPackagesByPackageFamily", "filters", &rr);
}

/* GetApplicationUserModelId, and the token functions */

static void try_handle(handle_fn f, const char *fn, const char *label, HANDLE h,
                       UINT32 len_in, int with_buf)
{
    WCHAR buf[300];
    UINT32 n = len_in;
    char lo[16];
    LONG r;

    memset(buf, 0, sizeof(buf));
    r = f(h, &n, with_buf ? buf : NULL);
    fmt_u(lo, 1, n);
    printf("%s: %s, length in %u, buffer %s -> %s, length out %s\n",
           fn, label, (unsigned)len_in, with_buf ? "yes" : "no", errname(r), lo);
}

static void test_proc(handle_fn f, const char *fn)
{
    HANDLE cur = GetCurrentProcess();
    HANDLE opened = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, GetCurrentProcessId());

    try_handle(f, fn, "current process, length 0, no buffer", cur, 0, 0);
    try_handle(f, fn, "current process, length 1, buffer", cur, 1, 1);
    try_handle(f, fn, "current process, length 300, buffer", cur, 300, 1);
    try_handle(f, fn, "current process, length 0, buffer", cur, 0, 1);
    try_handle(f, fn, "handle NULL, length 0, no buffer", NULL, 0, 0);
    try_handle(f, fn, "handle NULL, length 300, buffer", NULL, 300, 1);
    try_handle(f, fn, "handle not open, length 300, buffer", (HANDLE)(ULONG_PTR)0x1234, 300, 1);
    if (opened)
    {
        try_handle(f, fn, "opened process handle, length 0, no buffer", opened, 0, 0);
        try_handle(f, fn, "opened process handle, length 300, buffer", opened, 300, 1);
        CloseHandle(opened);
    }
    else
        printf("%s: no process handle\n", fn);
}

static void test_token(handle_fn f, const char *fn)
{
    HANDLE tok = NULL;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok))
    {
        printf("%s: no token\n", fn);
        return;
    }
    try_handle(f, fn, "token, length 0, no buffer", tok, 0, 0);
    try_handle(f, fn, "token, length 1, buffer", tok, 1, 1);
    try_handle(f, fn, "token, length 300, buffer", tok, 300, 1);
    try_handle(f, fn, "token NULL, length 0, no buffer", NULL, 0, 0);
    try_handle(f, fn, "token NULL, length 300, buffer", NULL, 300, 1);
    try_handle(f, fn, "token not open, length 300, buffer", (HANDLE)(ULONG_PTR)0x1234, 300, 1);
    try_handle(f, fn, "process handle as token, length 300, buffer", GetCurrentProcess(), 300, 1);
    CloseHandle(tok);
}

int main(void)
{
    HMODULE dll;

    setvbuf(stdout, NULL, _IONBF, 0);
    dll = LoadLibraryA("kernelbase.dll");
    if (!dll)
    {
        printf("kernelbase.dll: not loaded\n");
        return 1;
    }

    if (part(1) && !skip("OpenPackageInfoByFullName"))
    {
        FARPROC p = GetProcAddress(dll, "OpenPackageInfoByFullName");
        if (!p) printf("OpenPackageInfoByFullName: missing\n");
        else test_open((open_fn)p);
    }
    if (part(2) && !skip("GetPackagePath"))
    {
        FARPROC p = GetProcAddress(dll, "GetPackagePath");
        if (!p) printf("GetPackagePath: missing\n");
        else test_getpath((getpath_fn)p);
    }
    if (part(4) && !skip("GetPackagePathByFullName"))
    {
        FARPROC p = GetProcAddress(dll, "GetPackagePathByFullName");
        if (!p) printf("GetPackagePathByFullName: missing\n");
        else test_pathname((pathname_fn)p, "GetPackagePathByFullName");
    }
    if (part(8) && !skip("GetStagedPackagePathByFullName"))
    {
        FARPROC p = GetProcAddress(dll, "GetStagedPackagePathByFullName");
        if (!p) printf("GetStagedPackagePathByFullName: missing\n");
        else test_pathname((pathname_fn)p, "GetStagedPackagePathByFullName");
    }
    if (part(16) && !skip("GetPackagesByPackageFamily"))
    {
        FARPROC p = GetProcAddress(dll, "GetPackagesByPackageFamily");
        if (!p) printf("GetPackagesByPackageFamily: missing\n");
        else test_group((group_fn)p);
    }
    if (part(32) && !skip("FindPackagesByPackageFamily"))
    {
        FARPROC p = GetProcAddress(dll, "FindPackagesByPackageFamily");
        if (!p) printf("FindPackagesByPackageFamily: missing\n");
        else test_find((find_fn)p);
    }
    if (part(64) && !skip("GetApplicationUserModelId"))
    {
        FARPROC p = GetProcAddress(dll, "GetApplicationUserModelId");
        if (!p) printf("GetApplicationUserModelId: missing\n");
        else test_proc((handle_fn)p, "GetApplicationUserModelId");
    }
    if (part(128) && !skip("GetApplicationUserModelIdFromToken"))
    {
        FARPROC p = GetProcAddress(dll, "GetApplicationUserModelIdFromToken");
        if (!p) printf("GetApplicationUserModelIdFromToken: missing\n");
        else test_token((handle_fn)p, "GetApplicationUserModelIdFromToken");
    }
    if (part(128) && !skip("GetPackageFamilyNameFromToken"))
    {
        FARPROC p = GetProcAddress(dll, "GetPackageFamilyNameFromToken");
        if (!p) printf("GetPackageFamilyNameFromToken: missing\n");
        else test_token((handle_fn)p, "GetPackageFamilyNameFromToken");
    }
    if (part(128) && !skip("GetPackageFullNameFromToken"))
    {
        FARPROC p = GetProcAddress(dll, "GetPackageFullNameFromToken");
        if (!p) printf("GetPackageFullNameFromToken: missing\n");
        else test_token((handle_fn)p, "GetPackageFullNameFromToken");
    }

    return 0;
}
