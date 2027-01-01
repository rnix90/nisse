/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Second test of the appmodel helpers: upper case publisher ids and
 * architecture names. One line per case: case | return value | output.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <appmodel.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

typedef LONG (WINAPI *fam_from_full_fn)(const WCHAR *, UINT32 *, WCHAR *);
typedef LONG (WINAPI *fam_from_id_fn)(const PACKAGE_ID *, UINT32 *, WCHAR *);
typedef LONG (WINAPI *format_fn)(const WCHAR *, const WCHAR *, UINT32 *, WCHAR *);
typedef LONG (WINAPI *parse_fn)(const WCHAR *, UINT32 *, WCHAR *, UINT32 *, WCHAR *);
typedef LONG (WINAPI *verify_str_fn)(const WCHAR *);
typedef LONG (WINAPI *verify_id_fn)(const PACKAGE_ID *);

static fam_from_full_fn p_fam_from_full;
static fam_from_id_fn p_fam_from_id, p_full_from_id;
static format_fn p_format;
static parse_fn p_parse;
static verify_str_fn p_verify_fam, p_verify_full, p_verify_aumid;
static verify_id_fn p_verify_id;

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

/* Convert a wide string to ASCII in dst, at most 200 characters. */
static const char *sw(char *dst, const WCHAR *s)
{
    size_t i;

    for (i = 0; s[i] && i < 200; ++i)
        dst[i] = s[i] < 128 ? (char)s[i] : '?';
    dst[i] = 0;
    return dst;
}

static void make_id(PACKAGE_ID *id, const WCHAR *name, UINT32 arch, const WCHAR *pubid)
{
    memset(id, 0, sizeof(*id));
    id->processorArchitecture = arch;
    id->version.Major = 10;
    id->version.Minor = 2;
    id->version.Build = 0;
    id->version.Revision = 0;
    id->name = (WCHAR *)name;
    id->publisherId = (WCHAR *)pubid;
}

static void check_verify(const char *what, verify_str_fn f, const WCHAR *s)
{
    printf("%s | %ld\n", what, (long)f(s));
}

static void check_verify_id(const char *what, const PACKAGE_ID *id)
{
    printf("%s | %ld\n", what, (long)p_verify_id(id));
}

static void check_fam_from_full(const char *what, const WCHAR *full)
{
    WCHAR buf[128];
    char t[256];
    UINT32 len = 128;
    LONG rc;

    memset(buf, 0, sizeof(buf));
    rc = p_fam_from_full(full, &len, buf);
    printf("%s | %ld | %s\n", what, (long)rc, rc == ERROR_SUCCESS ? sw(t, buf) : "-");
}

static void check_fam_from_id(const char *what, const PACKAGE_ID *id)
{
    WCHAR buf[128];
    char t[256];
    UINT32 len = 128;
    LONG rc;

    memset(buf, 0, sizeof(buf));
    rc = p_fam_from_id(id, &len, buf);
    printf("%s | %ld | %s\n", what, (long)rc, rc == ERROR_SUCCESS ? sw(t, buf) : "-");
}

static void check_full_from_id(const char *what, const PACKAGE_ID *id)
{
    WCHAR buf[128];
    char t[256];
    UINT32 len = 128;
    LONG rc;

    memset(buf, 0, sizeof(buf));
    rc = p_full_from_id(id, &len, buf);
    printf("%s | %ld | %s\n", what, (long)rc, rc == ERROR_SUCCESS ? sw(t, buf) : "-");
}

static void check_format(const char *what, const WCHAR *family, const WCHAR *praid)
{
    WCHAR buf[128];
    char t[256];
    UINT32 len = 128;
    LONG rc;

    memset(buf, 0, sizeof(buf));
    rc = p_format(family, praid, &len, buf);
    printf("%s | %ld | %s\n", what, (long)rc, rc == ERROR_SUCCESS ? sw(t, buf) : "-");
}

static void check_parse(const char *what, const WCHAR *aumid)
{
    WCHAR fam[128], praid[128];
    char t1[256], t2[256];
    UINT32 fl = 128, pl = 128;
    LONG rc;

    memset(fam, 0, sizeof(fam));
    memset(praid, 0, sizeof(praid));
    rc = p_parse(aumid, &fl, fam, &pl, praid);
    if (rc == ERROR_SUCCESS)
        printf("%s | %ld | %s | %s\n", what, (long)rc, sw(t1, fam), sw(t2, praid));
    else
        printf("%s | %ld\n", what, (long)rc);
}

int main(void)
{
    static const WCHAR fam_lo[] = L"Microsoft.WindowsCalculator_8wekyb3d8bbwe";
    static const WCHAR fam_up[] = L"Microsoft.WindowsCalculator_8WEKYB3D8BBWE";
    static const WCHAR fam_mix[] = L"Microsoft.WindowsCalculator_8wekyB3D8bbwe";
    static const WCHAR full_lo[] = L"Microsoft.WindowsCalculator_10.2.0.0_x64__8wekyb3d8bbwe";
    static const WCHAR full_up[] = L"Microsoft.WindowsCalculator_10.2.0.0_x64__8WEKYB3D8BBWE";
    static const WCHAR full_arch[] = L"Microsoft.WindowsCalculator_10.2.0.0_X64__8wekyb3d8bbwe";
    static const WCHAR aumid_lo[] = L"Microsoft.WindowsCalculator_8wekyb3d8bbwe!App";
    static const WCHAR aumid_up[] = L"Microsoft.WindowsCalculator_8WEKYB3D8BBWE!App";
    PACKAGE_ID id;

    p_fam_from_full = (fam_from_full_fn)load_fn("PackageFamilyNameFromFullName");
    p_fam_from_id = (fam_from_id_fn)load_fn("PackageFamilyNameFromId");
    p_full_from_id = (fam_from_id_fn)load_fn("PackageFullNameFromId");
    p_format = (format_fn)load_fn("FormatApplicationUserModelId");
    p_parse = (parse_fn)load_fn("ParseApplicationUserModelId");
    p_verify_fam = (verify_str_fn)load_fn("VerifyPackageFamilyName");
    p_verify_full = (verify_str_fn)load_fn("VerifyPackageFullName");
    p_verify_aumid = (verify_str_fn)load_fn("VerifyApplicationUserModelId");
    p_verify_id = (verify_id_fn)load_fn("VerifyPackageId");
    if (!p_fam_from_full || !p_fam_from_id || !p_full_from_id || !p_format || !p_parse
            || !p_verify_fam || !p_verify_full || !p_verify_aumid || !p_verify_id)
        return 1;

    printf("[VerifyPackageFamilyName]\n");
    check_verify("lower publisher id", p_verify_fam, fam_lo);
    check_verify("upper publisher id", p_verify_fam, fam_up);
    check_verify("mixed publisher id", p_verify_fam, fam_mix);

    printf("[VerifyPackageFullName]\n");
    check_verify("lower publisher id", p_verify_full, full_lo);
    check_verify("upper publisher id", p_verify_full, full_up);
    check_verify("upper architecture", p_verify_full, full_arch);

    printf("[VerifyApplicationUserModelId]\n");
    check_verify("lower publisher id", p_verify_aumid, aumid_lo);
    check_verify("upper publisher id", p_verify_aumid, aumid_up);

    printf("[FormatApplicationUserModelId]\n");
    check_format("upper publisher id", fam_up, L"App");

    printf("[ParseApplicationUserModelId]\n");
    check_parse("upper publisher id", aumid_up);

    printf("[PackageFamilyNameFromFullName]\n");
    check_fam_from_full("lower publisher id", full_lo);
    check_fam_from_full("upper publisher id", full_up);
    check_fam_from_full("upper architecture", full_arch);

    printf("[PackageFamilyNameFromId]\n");
    make_id(&id, L"Microsoft.WindowsCalculator", PROCESSOR_ARCHITECTURE_AMD64, L"8WEKYB3D8BBWE");
    check_fam_from_id("upper publisher id", &id);

    printf("[PackageFullNameFromId]\n");
    check_full_from_id("upper publisher id", &id);

    printf("[VerifyPackageId]\n");
    check_verify_id("upper publisher id", &id);
    make_id(&id, L"Microsoft.WindowsCalculator", PROCESSOR_ARCHITECTURE_AMD64, L"8wekyb3d8bbwe");
    check_verify_id("lower publisher id", &id);
    return 0;
}
