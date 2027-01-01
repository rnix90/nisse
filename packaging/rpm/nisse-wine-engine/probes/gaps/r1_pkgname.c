/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Test of the appmodel helpers for package family names, full names,
 * publisher ids, application user model ids and their verify functions.
 * One line per case: case | return value | details. A last error value is
 * printed only when it changed from 0xdeadbeef.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <appmodel.h>
#include <bcrypt.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define SENTINEL 0xdeadbeefUL

typedef LONG (WINAPI *fam_from_full_fn)(const WCHAR *, UINT32 *, WCHAR *);
typedef LONG (WINAPI *fam_from_id_fn)(const PACKAGE_ID *, UINT32 *, WCHAR *);
typedef LONG (WINAPI *name_pub_fn)(const WCHAR *, UINT32 *, WCHAR *, UINT32 *, WCHAR *);
typedef LONG (WINAPI *format_fn)(const WCHAR *, const WCHAR *, UINT32 *, WCHAR *);
typedef LONG (WINAPI *parse_fn)(const WCHAR *, UINT32 *, WCHAR *, UINT32 *, WCHAR *);
typedef LONG (WINAPI *verify_str_fn)(const WCHAR *);
typedef LONG (WINAPI *verify_id_fn)(const PACKAGE_ID *);

static fam_from_full_fn p_fam_from_full;
static fam_from_id_fn p_fam_from_id, p_full_from_id;
static name_pub_fn p_name_pub;
static format_fn p_format;
static parse_fn p_parse;
static verify_str_fn p_verify_fam, p_verify_full, p_verify_praid, p_verify_aumid;
static verify_id_fn p_verify_id;

static const char b32[] = "0123456789abcdefghjkmnpqrstvwxyz";
static int g_rule;            /* publisher id rule that matches Windows */
static WCHAR g_pub[3][14];    /* publisher ids of the three test publishers */
static WCHAR g_fam1[64];      /* family name of publisher 1 */
static WCHAR g_full1[96];     /* full name of publisher 1, no resource id */
static WCHAR g_aum1[96];      /* family of publisher 1 + "!App" */
static WCHAR g_name50[64];
static WCHAR g_name51[64];
static WCHAR g_fam50[96];
static WCHAR g_praid64[80];
static WCHAR g_praid65[80];
static WCHAR g_res31[40];
static WCHAR g_res34[40];

/* Concatenate the NULL-terminated list of wide strings into dst. */
static void cat(WCHAR *dst, ...)
{
    va_list ap;
    const WCHAR *s;

    dst[0] = 0;
    va_start(ap, dst);
    while ((s = va_arg(ap, const WCHAR *)) != NULL)
        wcscat(dst, s);
    va_end(ap);
}

/* Fill dst with n copies of ch. */
static WCHAR *rep(WCHAR *dst, WCHAR ch, int n)
{
    int i;

    for (i = 0; i < n; ++i)
        dst[i] = ch;
    dst[n] = 0;
    return dst;
}

/* Copy the first n characters of src. */
static void first_n(WCHAR *dst, const WCHAR *src, int n)
{
    wcsncpy(dst, src, n);
    dst[n] = 0;
}

/* dst = prefix + the first n characters of publisher 1's id + tail. */
static void with_pub_cut(WCHAR *dst, const WCHAR *prefix, int n, const WCHAR *tail)
{
    WCHAR p[16];

    first_n(p, g_pub[0], n);
    cat(dst, prefix, p, tail, NULL);
}

static FARPROC load_fn(const char *name)
{
    HMODULE mod = LoadLibraryA("kernelbase.dll");
    FARPROC fn = mod ? GetProcAddress(mod, name) : NULL;

    if (!fn)
    {
        mod = LoadLibraryA("kernel32.dll");
        fn = mod ? GetProcAddress(mod, name) : NULL;
    }
    if (!fn)
        printf("%s: missing\n", name);
    return fn;
}

static const char *rc_name(LONG rc)
{
    switch (rc)
    {
    case ERROR_SUCCESS:
        return "OK";
    case ERROR_INVALID_PARAMETER:
        return "INVALID";
    case ERROR_INSUFFICIENT_BUFFER:
        return "SHORT";
    }
    return "other";
}

/* Convert a wide string to ASCII in dst; reads at most cap characters. */
static const char *sw(char *dst, const WCHAR *s, UINT32 cap)
{
    UINT32 i = 0;

    if (!s)
        return "(null)";
    if (!cap)
        return "(none)";
    while (i < cap && s[i])
    {
        dst[i] = s[i] < 128 ? (char)s[i] : '?';
        ++i;
    }
    dst[i] = 0;
    if (i == cap)
        strcat(dst, "...");
    return dst;
}

static void header(const char *fn)
{
    printf("[%s]\n", fn);
}

static void show(const char *what, LONG rc, DWORD le, const char *detail)
{
    printf("%s | %ld %s", what, (long)rc, rc_name(rc));
    if (detail[0])
        printf(" | %s", detail);
    if (le != SENTINEL)
        printf(" | le %lu", (unsigned long)le);
    printf("\n");
}

static void make_id(PACKAGE_ID *id, const WCHAR *name, UINT32 arch, USHORT a, USHORT b,
                    USHORT c, USHORT d, const WCHAR *resid, const WCHAR *publisher,
                    const WCHAR *pubid)
{
    memset(id, 0, sizeof(*id));
    id->processorArchitecture = arch;
    id->version.Major = a;
    id->version.Minor = b;
    id->version.Build = c;
    id->version.Revision = d;
    id->name = (WCHAR *)name;
    id->resourceId = (WCHAR *)resid;
    id->publisher = (WCHAR *)publisher;
    id->publisherId = (WCHAR *)pubid;
}

/* Publisher id: first 64 bits of SHA-256 of the UTF-16 publisher, 13 base-32 characters.
 * Rule bit 0: 1 = pad bit at the end, 0 = pad bit in front.
 * Rule bit 1: 1 = little-endian bytes, 0 = big-endian bytes. */
static void make_pubid(const WCHAR *pub, int rule, WCHAR out[14])
{
    BCRYPT_ALG_HANDLE alg = NULL;
    UCHAR hash[32], v[8], bits[65];
    int i, j, c;

    BCryptOpenAlgorithmProvider(&alg, L"SHA256", NULL, 0);
    BCryptHash(alg, NULL, 0, (UCHAR *)(void *)pub, (ULONG)(wcslen(pub) * sizeof(WCHAR)),
               hash, sizeof(hash));
    BCryptCloseAlgorithmProvider(alg, 0);

    for (i = 0; i < 8; ++i)
        v[i] = (rule & 2) ? hash[7 - i] : hash[i];
    for (i = 0; i < 64; ++i)
        bits[(rule & 1) ? i : i + 1] = (v[i / 8] >> (7 - i % 8)) & 1;
    bits[(rule & 1) ? 64 : 0] = 0;
    for (i = 0; i < 13; ++i)
    {
        for (c = 0, j = 0; j < 5; ++j)
            c = (c << 1) | bits[5 * i + j];
        out[i] = b32[c];
    }
    out[13] = 0;
}

/* Publisher ids: find the rule that Windows uses for the publisher string, then fix it. */
static void publisher_section(void)
{
    static const WCHAR *pubs[3] = { L"CN=Contoso Ltd", L"CN=Fabrikam Inc",
                                    L"CN=Test Publisher, O=Example, C=US" };
    int i, r, matched[3], found = 0;
    LONG rcs[3];
    DWORD les[3];
    WCHAR fam[128], expect[128], cand[14];
    char t1[300], d[300];

    g_rule = 0;
    for (i = 0; i < 3; ++i)
    {
        PACKAGE_ID id;
        UINT32 len = 128;

        matched[i] = -1;
        if (!p_fam_from_id)
            continue;
        make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4,
                NULL, pubs[i], NULL);
        wmemset(fam, 0, 128);
        SetLastError(SENTINEL);
        rcs[i] = p_fam_from_id(&id, &len, fam);
        les[i] = GetLastError();
        if (rcs[i] == ERROR_SUCCESS)
        {
            for (r = 0; r < 4 && matched[i] < 0; ++r)
            {
                make_pubid(pubs[i], r, cand);
                cat(expect, L"Contoso.App_", cand, NULL);
                if (!wcscmp(fam, expect))
                    matched[i] = r;
            }
        }
        if (matched[i] >= 0 && !found)
        {
            g_rule = matched[i];
            found = 1;
        }
    }
    for (i = 0; i < 3; ++i)
    {
        make_pubid(pubs[i], g_rule, g_pub[i]);
        if (!p_fam_from_id)
            continue;
        sprintf(d, "publisher %d id %s, rule %d %s", i + 1, sw(t1, g_pub[i], 14), g_rule,
                matched[i] >= 0 ? "matches" : "does not match");
        show("publisher string only", rcs[i], les[i], d);
    }
    if (!p_fam_from_id)
        for (i = 0; i < 3; ++i)
            printf("publisher %d id %s\n", i + 1, sw(t1, g_pub[i], 14));
}

static void build_fixtures(void)
{
    rep(g_name50, 'A', 50);
    rep(g_name51, 'A', 51);
    rep(g_praid64, 'p', 64);
    rep(g_praid65, 'p', 65);
    rep(g_res31, 'r', 31);
    rep(g_res34, 'r', 34);
    cat(g_fam1, L"Contoso.App_", g_pub[0], NULL);
    cat(g_full1, L"Contoso.App_1.2.3.4_x64__", g_pub[0], NULL);
    cat(g_aum1, g_fam1, L"!App", NULL);
    cat(g_fam50, g_name50, L"_", g_pub[0], NULL);
}

static void t_fam_from_full(const char *what, const WCHAR *full, UINT32 cap, int give)
{
    WCHAR buf[300];
    UINT32 len = cap;
    LONG rc;
    DWORD le;
    char d[300], t1[300];

    wmemset(buf, 0, 300);
    SetLastError(SENTINEL);
    rc = p_fam_from_full(full, &len, give ? buf : NULL);
    le = GetLastError();
    sprintf(d, "len %lu out \"%s\"", (unsigned long)len, sw(t1, buf, give ? cap : 0));
    show(what, rc, le, d);
}

static void t_fam_from_id(const char *what, const PACKAGE_ID *id, UINT32 cap, int give)
{
    WCHAR buf[300];
    UINT32 len = cap;
    LONG rc;
    DWORD le;
    char d[300], t1[300];

    wmemset(buf, 0, 300);
    SetLastError(SENTINEL);
    rc = p_fam_from_id(id, &len, give ? buf : NULL);
    le = GetLastError();
    sprintf(d, "len %lu out \"%s\"", (unsigned long)len, sw(t1, buf, give ? cap : 0));
    show(what, rc, le, d);
}

static void t_full_from_id(const char *what, const PACKAGE_ID *id, UINT32 cap, int give)
{
    WCHAR buf[300];
    UINT32 len = cap;
    LONG rc;
    DWORD le;
    char d[300], t1[300];

    wmemset(buf, 0, 300);
    SetLastError(SENTINEL);
    rc = p_full_from_id(id, &len, give ? buf : NULL);
    le = GetLastError();
    sprintf(d, "len %lu out \"%s\"", (unsigned long)len, sw(t1, buf, give ? cap : 0));
    show(what, rc, le, d);
}

static void t_name_pub(const char *what, const WCHAR *fam, UINT32 ncap, int gn,
                       UINT32 pcap, int gp)
{
    WCHAR nb[300], pb[300];
    UINT32 nl = ncap, pl = pcap;
    LONG rc;
    DWORD le;
    char d[400], t1[300], t2[300];

    wmemset(nb, 0, 300);
    wmemset(pb, 0, 300);
    SetLastError(SENTINEL);
    rc = p_name_pub(fam, &nl, gn ? nb : NULL, &pl, gp ? pb : NULL);
    le = GetLastError();
    sprintf(d, "name %lu \"%s\" pub %lu \"%s\"", (unsigned long)nl,
            sw(t1, nb, gn ? ncap : 0), (unsigned long)pl, sw(t2, pb, gp ? pcap : 0));
    show(what, rc, le, d);
}

static void t_format(const char *what, const WCHAR *fam, const WCHAR *praid, UINT32 cap)
{
    WCHAR buf[300];
    UINT32 len = cap;
    LONG rc;
    DWORD le;
    char d[400], t1[300];

    wmemset(buf, 0, 300);
    SetLastError(SENTINEL);
    rc = p_format(fam, praid, &len, cap ? buf : NULL);
    le = GetLastError();
    sprintf(d, "len %lu out \"%s\"", (unsigned long)len, sw(t1, buf, cap));
    show(what, rc, le, d);
}

static void t_parse(const char *what, const WCHAR *aumid, UINT32 fcap, UINT32 pcap)
{
    WCHAR fb[300], pb[300];
    UINT32 fl = fcap, pl = pcap;
    LONG rc;
    DWORD le;
    char d[500], t1[300], t2[300];

    wmemset(fb, 0, 300);
    wmemset(pb, 0, 300);
    SetLastError(SENTINEL);
    rc = p_parse(aumid, &fl, fcap ? fb : NULL, &pl, pcap ? pb : NULL);
    le = GetLastError();
    sprintf(d, "family %lu \"%s\" praid %lu \"%s\"", (unsigned long)fl,
            sw(t1, fb, fcap), (unsigned long)pl, sw(t2, pb, pcap));
    show(what, rc, le, d);
}

static void t_verify(verify_str_fn f, const char *what, const WCHAR *s)
{
    LONG rc;
    DWORD le;

    SetLastError(SENTINEL);
    rc = f(s);
    le = GetLastError();
    show(what, rc, le, "");
}

static void t_verify_id(const char *what, const PACKAGE_ID *id)
{
    LONG rc;
    DWORD le;

    SetLastError(SENTINEL);
    rc = p_verify_id(id);
    le = GetLastError();
    show(what, rc, le, "");
}

static void sec_fam_from_full(void)
{
    WCHAR s[300];

    header("PackageFamilyNameFromFullName");
    t_fam_from_full("full 1, query length", g_full1, 0, 0);
    t_fam_from_full("full 1, exact 26", g_full1, 26, 1);
    t_fam_from_full("full 1, one short 25", g_full1, 25, 1);
    cat(s, L"Contoso.App_1.0.0.0_x86_en-us_", g_pub[0], NULL);
    t_fam_from_full("resource id en-us", s, 200, 1);
    t_fam_from_full("no publisher id", L"Contoso.App_1.2.3.4_x64__", 200, 1);
    with_pub_cut(s, L"Contoso.App_1.2.3.4_x64__", 12, L"");
    t_fam_from_full("publisher id 12 chars", s, 200, 1);
    with_pub_cut(s, L"Co_1.2.3.4_x64__", 13, L"");
    t_fam_from_full("name 2 chars", s, 200, 1);
    cat(s, g_name51, L"_1.2.3.4_x64__", g_pub[0], NULL);
    t_fam_from_full("name 51 chars", s, 200, 1);
    cat(s, L"My_App_1.2.3.4_x64__", g_pub[0], NULL);
    t_fam_from_full("underscore in name", s, 200, 1);
    t_fam_from_full("empty string", L"", 200, 1);
}

static void sec_fam_from_id(void)
{
    PACKAGE_ID id;
    WCHAR a[128], b[128], p12[16];
    UINT32 la = 128, lb = 128;
    LONG r1, r2;

    header("PackageFamilyNameFromId");
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_fam_from_id("id, query length", &id, 0, 0);
    t_fam_from_id("id, exact 26", &id, 26, 1);
    t_fam_from_id("id, one short 25", &id, 25, 1);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, L"en-us", NULL, g_pub[0]);
    t_fam_from_id("resource id en-us", &id, 200, 1);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, L"CN=Contoso Ltd", NULL);
    t_fam_from_id("publisher string only", &id, 200, 1);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, NULL, NULL);
    t_fam_from_id("no publisher, no id", &id, 200, 1);
    first_n(p12, g_pub[0], 12);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, NULL, p12);
    t_fam_from_id("publisher id 12 chars", &id, 200, 1);
    make_id(&id, L"Co", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_fam_from_id("name 2 chars", &id, 200, 1);
    make_id(&id, L"Contoso.App", 0xffff, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_fam_from_id("arch unknown 0xffff", &id, 200, 1);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 65535, 65535, 65535, 65535, NULL, NULL, g_pub[0]);
    t_fam_from_id("version max", &id, 200, 1);
    make_id(&id, L"Contoso!App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_fam_from_id("name with !", &id, 200, 1);

    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    r1 = p_fam_from_id(&id, &la, a);
    r2 = p_fam_from_full(g_full1, &lb, b);
    printf("id vs full name | %ld and %ld | same family: %s\n", (long)r1, (long)r2,
           (r1 == ERROR_SUCCESS && r2 == ERROR_SUCCESS && !wcscmp(a, b)) ? "yes" : "no");
}

static void sec_full_from_id(void)
{
    PACKAGE_ID id;
    WCHAR p12[16], n51[64];

    header("PackageFullNameFromId");
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_full_from_id("id, query length", &id, 0, 0);
    t_full_from_id("id, exact 39", &id, 39, 1);
    t_full_from_id("id, one short 38", &id, 38, 1);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, L"en-us", NULL, g_pub[0]);
    t_full_from_id("resource id en-us", &id, 200, 1);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 0, 0, 0, 0, NULL, NULL, g_pub[0]);
    t_full_from_id("version 0.0.0.0", &id, 200, 1);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_INTEL, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_full_from_id("arch intel", &id, 200, 1);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_ARM64, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_full_from_id("arch arm64", &id, 200, 1);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_NEUTRAL, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_full_from_id("arch neutral", &id, 200, 1);
    make_id(&id, L"Contoso.App", 0xffff, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_full_from_id("arch unknown 0xffff", &id, 200, 1);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, L"CN=Contoso Ltd", NULL);
    t_full_from_id("publisher string only", &id, 200, 1);
    first_n(p12, g_pub[0], 12);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, NULL, p12);
    t_full_from_id("publisher id 12 chars", &id, 200, 1);
    cat(n51, g_name51, NULL);
    make_id(&id, n51, PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_full_from_id("name 51 chars", &id, 200, 1);
}

static void sec_name_pub(void)
{
    WCHAR s[128];

    header("PackageNameAndPublisherIdFromFamilyName");
    t_name_pub("query lengths", g_fam1, 0, 0, 0, 0);
    t_name_pub("exact 12 and 14", g_fam1, 12, 1, 14, 1);
    t_name_pub("name one short 11", g_fam1, 11, 1, 14, 1);
    t_name_pub("pub one short 13", g_fam1, 12, 1, 13, 1);
    t_name_pub("name buffer NULL", g_fam1, 0, 0, 14, 1);
    t_name_pub("pub buffer NULL", g_fam1, 12, 1, 0, 0);
    cat(s, L"My_App_", g_pub[0], NULL);
    t_name_pub("underscore in name", s, 200, 1, 200, 1);
    with_pub_cut(s, L"Contoso.App_", 12, L"");
    t_name_pub("publisher id 12 chars", s, 200, 1, 200, 1);
    t_name_pub("empty string", L"", 200, 1, 200, 1);
}

static void sec_format(void)
{
    WCHAR s[128];

    header("FormatApplicationUserModelId");
    t_format("query length", g_fam1, L"App", 0);
    t_format("exact 30", g_fam1, L"App", 30);
    t_format("one short 29", g_fam1, L"App", 29);
    t_format("praid one char", g_fam1, L"A", 200);
    t_format("praid empty", g_fam1, L"", 200);
    t_format("name 50, praid 64", g_fam50, g_praid64, 200);
    t_format("name 50, praid 65", g_fam50, g_praid65, 200);
    t_format("praid with !", g_fam1, L"A!B", 200);
    with_pub_cut(s, L"Contoso.App_", 12, L"");
    t_format("publisher id 12 chars", s, L"App", 200);
}

static void sec_parse(void)
{
    WCHAR s[300], t[300];

    header("ParseApplicationUserModelId");
    t_parse("query lengths", g_aum1, 0, 0);
    t_parse("exact 26 and 4", g_aum1, 26, 4);
    t_parse("family one short 25", g_aum1, 25, 4);
    t_parse("praid one short 3", g_aum1, 26, 3);
    cat(s, L"Contoso.App_", g_pub[0], L"App", NULL);
    t_parse("no !", s, 200, 200);
    cat(s, g_fam1, L"!App!X", NULL);
    t_parse("two !", s, 200, 200);
    cat(s, g_fam1, L"!", NULL);
    t_parse("empty praid", s, 200, 200);
    cat(t, g_fam50, L"!", g_praid65, NULL);
    t_parse("name 50, praid 65", t, 200, 200);
    cat(t, g_fam50, L"!", g_praid64, NULL);
    t_parse("name 50, praid 64", t, 200, 200);
}

static void sec_verify_family(void)
{
    WCHAR s[200];

    header("VerifyPackageFamilyName");
    t_verify(p_verify_fam, "valid", g_fam1);
    cat(s, L"Abc_", g_pub[0], NULL);
    t_verify(p_verify_fam, "name 3 chars", s);
    cat(s, L"Ab_", g_pub[0], NULL);
    t_verify(p_verify_fam, "name 2 chars", s);
    t_verify(p_verify_fam, "name 50 chars", g_fam50);
    cat(s, g_name51, L"_", g_pub[0], NULL);
    t_verify(p_verify_fam, "name 51 chars", s);
    t_verify(p_verify_fam, "no underscore", L"Contoso.AppPub");
    with_pub_cut(s, L"Contoso.App_", 12, L"");
    t_verify(p_verify_fam, "publisher id 12 chars", s);
    t_verify(p_verify_fam, "publisher id with i", L"Contoso.App_0123456789abci");
    t_verify(p_verify_fam, "space in name", L"Contoso App_0123456789abc");
    t_verify(p_verify_fam, "empty string", L"");
}

static void sec_verify_full(void)
{
    WCHAR s[300];

    header("VerifyPackageFullName");
    t_verify(p_verify_full, "valid", g_full1);
    cat(s, L"Contoso.App_1.2.3.4_x64_en-us_", g_pub[0], NULL);
    t_verify(p_verify_full, "resource id en-us", s);
    cat(s, L"Contoso.App_1.2.3_x64__", g_pub[0], NULL);
    t_verify(p_verify_full, "version 3 parts", s);
    cat(s, L"Contoso.App_65535.65535.65535.65535_x64__", g_pub[0], NULL);
    t_verify(p_verify_full, "version max", s);
    cat(s, L"Contoso.App_65536.0.0.0_x64__", g_pub[0], NULL);
    t_verify(p_verify_full, "version part 65536", s);
    cat(s, L"Contoso.App_1.2.3.4_bogus__", g_pub[0], NULL);
    t_verify(p_verify_full, "unknown arch", s);
    t_verify(p_verify_full, "no publisher id", L"Contoso.App_1.2.3.4_x64__");
    cat(s, g_name50, L"_65535.65535.65535.65535_x86_", g_res34, L"_", g_pub[0], NULL);
    t_verify(p_verify_full, "127 chars", s);
    cat(s, g_name50, L"_65535.65535.65535.65535_x86_", g_res34, L"r_", g_pub[0], NULL);
    t_verify(p_verify_full, "128 chars", s);
    cat(s, g_name51, L"_1.2.3.4_x64__", g_pub[0], NULL);
    t_verify(p_verify_full, "name 51 chars", s);
}

static void sec_verify_id(void)
{
    PACKAGE_ID id;
    WCHAR p12[16], n51[64];

    header("VerifyPackageId");
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, L"CN=Contoso Ltd", g_pub[0]);
    t_verify_id("valid", &id);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, L"CN=Contoso Ltd", NULL);
    t_verify_id("publisher id NULL", &id);
    first_n(p12, g_pub[0], 12);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, L"CN=Contoso Ltd", p12);
    t_verify_id("publisher id 12 chars", &id);
    make_id(&id, L"Co", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, L"CN=Contoso Ltd", g_pub[0]);
    t_verify_id("name 2 chars", &id);
    make_id(&id, g_name50, PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, L"CN=Contoso Ltd", g_pub[0]);
    t_verify_id("name 50 chars", &id);
    cat(n51, g_name51, NULL);
    make_id(&id, n51, PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, L"CN=Contoso Ltd", g_pub[0]);
    t_verify_id("name 51 chars", &id);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 0, 0, 0, 0, NULL, L"CN=Contoso Ltd", g_pub[0]);
    t_verify_id("version 0.0.0.0", &id);
    make_id(&id, L"Contoso.App", 0xffff, 1, 2, 3, 4, NULL, L"CN=Contoso Ltd", g_pub[0]);
    t_verify_id("arch unknown 0xffff", &id);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, NULL, NULL, g_pub[0]);
    t_verify_id("publisher NULL", &id);
    make_id(&id, L"Contoso.App", PROCESSOR_ARCHITECTURE_AMD64, 1, 2, 3, 4, g_res31, L"CN=Contoso Ltd", g_pub[0]);
    t_verify_id("resource id 31 chars", &id);
}

static void sec_verify_praid(void)
{
    header("VerifyPackageRelativeApplicationId");
    t_verify(p_verify_praid, "App", L"App");
    t_verify(p_verify_praid, "one char", L"A");
    t_verify(p_verify_praid, "empty string", L"");
    t_verify(p_verify_praid, "64 chars", g_praid64);
    t_verify(p_verify_praid, "65 chars", g_praid65);
    t_verify(p_verify_praid, "App!X", L"App!X");
    t_verify(p_verify_praid, "App X", L"App X");
    t_verify(p_verify_praid, "1App", L"1App");
}

static void sec_verify_aumid(void)
{
    WCHAR s[200], t[200];

    header("VerifyApplicationUserModelId");
    t_verify(p_verify_aumid, "valid", g_aum1);
    cat(s, L"Abc_", g_pub[0], L"!AB", NULL);
    t_verify(p_verify_aumid, "20 chars", s);
    cat(s, L"Abc_", g_pub[0], L"!A", NULL);
    t_verify(p_verify_aumid, "19 chars", s);
    cat(t, g_fam50, L"!", g_praid64, NULL);
    t_verify(p_verify_aumid, "name 50, praid 64", t);
    cat(t, g_fam50, L"!", g_praid65, NULL);
    t_verify(p_verify_aumid, "name 50, praid 65", t);
    cat(s, L"Contoso.App_", g_pub[0], NULL);
    t_verify(p_verify_aumid, "no !", s);
    t_verify(p_verify_aumid, "empty family", L"!App");
    cat(s, g_aum1, L"!X", NULL);
    t_verify(p_verify_aumid, "two !", s);
    with_pub_cut(s, L"Contoso.App_", 12, L"!App");
    t_verify(p_verify_aumid, "publisher id 12 chars", s);
}

int main(void)
{
    p_fam_from_full = (fam_from_full_fn)load_fn("PackageFamilyNameFromFullName");
    p_fam_from_id = (fam_from_id_fn)load_fn("PackageFamilyNameFromId");
    p_full_from_id = (fam_from_id_fn)load_fn("PackageFullNameFromId");
    p_name_pub = (name_pub_fn)load_fn("PackageNameAndPublisherIdFromFamilyName");
    p_format = (format_fn)load_fn("FormatApplicationUserModelId");
    p_parse = (parse_fn)load_fn("ParseApplicationUserModelId");
    p_verify_fam = (verify_str_fn)load_fn("VerifyPackageFamilyName");
    p_verify_full = (verify_str_fn)load_fn("VerifyPackageFullName");
    p_verify_praid = (verify_str_fn)load_fn("VerifyPackageRelativeApplicationId");
    p_verify_aumid = (verify_str_fn)load_fn("VerifyApplicationUserModelId");
    p_verify_id = (verify_id_fn)load_fn("VerifyPackageId");

    publisher_section();
    build_fixtures();

    if (p_fam_from_full)
        sec_fam_from_full();
    if (p_fam_from_id)
        sec_fam_from_id();
    if (p_full_from_id)
        sec_full_from_id();
    if (p_name_pub)
        sec_name_pub();
    if (p_format)
        sec_format();
    if (p_parse)
        sec_parse();
    if (p_verify_fam)
        sec_verify_family();
    if (p_verify_full)
        sec_verify_full();
    if (p_verify_id)
        sec_verify_id();
    if (p_verify_praid)
        sec_verify_praid();
    if (p_verify_aumid)
        sec_verify_aumid();

    return 0;
}
