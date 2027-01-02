/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <msi.h>
#include <msiquery.h>

#define BUFSZ 256

static MSIHANDLE pkg;
static char msifile[64];
static char outbuf[BUFSZ];

/* Create an empty installation database and open it as a package, as Wine's test does. */
static MSIHANDLE make_package(void)
{
    MSIHANDLE hdb = 0, suminfo = 0, hpkg = 0;
    char szpkg[16];
    UINT res;

    sprintf(msifile, "r8_msifmt_%lu.msi", (unsigned long)GetCurrentProcessId());
    DeleteFileA(msifile);

    res = MsiOpenDatabaseA(msifile, MSIDBOPEN_CREATEDIRECT, &hdb);
    if (res != ERROR_SUCCESS) { printf("setup: MsiOpenDatabaseA: rc=%u\n", res); return 0; }
    MsiDatabaseCommit(hdb);

    res = MsiGetSummaryInformationA(hdb, NULL, 7, &suminfo);
    if (res != ERROR_SUCCESS) printf("setup: MsiGetSummaryInformationA: rc=%u\n", res);
    MsiSummaryInfoSetPropertyA(suminfo, 2, VT_LPSTR, 0, NULL, "Installation Database");
    MsiSummaryInfoSetPropertyA(suminfo, 3, VT_LPSTR, 0, NULL, "Installation Database");
    MsiSummaryInfoSetPropertyA(suminfo, 4, VT_LPSTR, 0, NULL, "Wine Hackers");
    MsiSummaryInfoSetPropertyA(suminfo, 7, VT_LPSTR, 0, NULL, ";1033");
    MsiSummaryInfoSetPropertyA(suminfo, 9, VT_LPSTR, 0, NULL, "{913B8D18-FBB6-4CAC-A239-C74C11E3FA74}");
    MsiSummaryInfoSetPropertyA(suminfo, 14, VT_I4, 100, NULL, NULL);
    MsiSummaryInfoSetPropertyA(suminfo, 15, VT_I4, 0, NULL, NULL);
    res = MsiSummaryInfoPersist(suminfo);
    if (res != ERROR_SUCCESS) printf("setup: MsiSummaryInfoPersist: rc=%u\n", res);
    MsiCloseHandle(suminfo);

    sprintf(szpkg, "#%lu", (unsigned long)hdb);
    res = MsiOpenPackageA(szpkg, &hpkg);
    if (res != ERROR_SUCCESS) { printf("setup: MsiOpenPackageA: rc=%u\n", res); MsiCloseHandle(hdb); return 0; }
    MsiCloseHandle(hdb);
    return hpkg;
}

static void prop_set(const char *name, const char *value)
{
    UINT rc = MsiSetPropertyA(pkg, name, value);
    printf("MsiSetPropertyA: \"%s\"=\"%s\": rc=%u\n", name, value, rc);
}

static void prop_get(const char *name)
{
    DWORD sz = BUFSZ;
    UINT rc;

    memset(outbuf, 0, sizeof(outbuf));
    rc = MsiGetPropertyA(pkg, name, outbuf, &sz);
    printf("MsiGetPropertyA: \"%s\": rc=%u sz=%lu out=\"%s\"\n", name, rc, (unsigned long)sz, outbuf);
}

/* One row: a new record with the format in field 0 and fields 1 and 2.
   A NULL field is left unset; an empty string is set to "". */
static void fmt_row(MSIHANDLE inst, const char *fmt, const char *f1, const char *f2, DWORD sz_in)
{
    MSIHANDLE rec;
    DWORD sz = sz_in;
    UINT rc;
    char t1[80], t2[80];

    rec = MsiCreateRecord(12);
    MsiRecordSetStringA(rec, 0, fmt);
    if (f1) MsiRecordSetStringA(rec, 1, f1);
    if (f2) MsiRecordSetStringA(rec, 2, f2);

    memset(outbuf, 0, sizeof(outbuf));
    rc = MsiFormatRecordA(inst, rec, outbuf, &sz);
    if (f1) sprintf(t1, "\"%s\"", f1); else strcpy(t1, "unset");
    if (f2) sprintf(t2, "\"%s\"", f2); else strcpy(t2, "unset");
    printf("MsiFormatRecordA: inst=%s fmt=\"%s\" f1=%s f2=%s sz_in=%lu: rc=%u sz=%lu out=\"%s\"\n",
           inst ? "package" : "none", fmt, t1, t2, (unsigned long)sz_in,
           rc, (unsigned long)sz, outbuf);
    MsiCloseHandle(rec);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    pkg = make_package();
    if (!pkg)
    {
        printf("setup: no package\n");
        return 0;
    }

    prop_set("one", "mercury");
    prop_set("empty", "");
    prop_get("one");
    prop_get("empty");
    prop_get("nosuch");

    /* cause A: curly braces */
    fmt_row(0, "{x}", NULL, NULL, BUFSZ);
    fmt_row(0, "{}", NULL, NULL, BUFSZ);
    fmt_row(0, "{}{x}", NULL, NULL, BUFSZ);
    fmt_row(0, "{{x}}y", NULL, NULL, BUFSZ);
    fmt_row(0, "{{}}", NULL, NULL, BUFSZ);
    fmt_row(0, "{{x}", NULL, NULL, BUFSZ);
    fmt_row(0, "{{}", NULL, NULL, BUFSZ);
    fmt_row(pkg, "{{x}}", NULL, NULL, BUFSZ);
    fmt_row(0, "{{[1]}}", "hoo", NULL, BUFSZ);
    fmt_row(0, "{x{y}z}", NULL, NULL, BUFSZ);
    fmt_row(0, "{ {x}}", NULL, NULL, BUFSZ);
    fmt_row(0, "{a{b}}", NULL, NULL, BUFSZ);
    fmt_row(0, "{[1]}", "hoo", NULL, BUFSZ);
    fmt_row(0, "{[1]}", NULL, NULL, BUFSZ);
    fmt_row(0, "{[1][2]}", "hoo", "yo", BUFSZ);
    fmt_row(0, "{[1][2]}", "hoo", NULL, BUFSZ);
    fmt_row(0, "{[1]", "hoo", NULL, BUFSZ);
    fmt_row(0, "{[1]}}", "hoo", NULL, BUFSZ);
    fmt_row(0, "{x{[1]}}", "hoo", NULL, BUFSZ);
    fmt_row(0, "{x{[1]}}", NULL, NULL, BUFSZ);
    fmt_row(0, "{[1]{x}}", "hoo", NULL, BUFSZ);
    fmt_row(0, "{[one]}", NULL, NULL, BUFSZ);
    fmt_row(pkg, "{[one]}", NULL, NULL, BUFSZ);
    fmt_row(pkg, "{[empty]}", NULL, NULL, BUFSZ);
    fmt_row(pkg, "{x[one]y[nosuch]z}", NULL, NULL, BUFSZ);

    /* cause B: square brackets, backslash escape, hInstall */
    fmt_row(0, "[1]", "hoo", NULL, BUFSZ);
    fmt_row(0, "[1]", NULL, NULL, BUFSZ);
    fmt_row(0, "[0]", "hoo", NULL, BUFSZ);
    fmt_row(0, "[1][1]", "hoo", NULL, BUFSZ);
    fmt_row(0, "[[1]]", "2", "hoo", BUFSZ);
    fmt_row(0, "[1]", "[2]", "hoo", BUFSZ);
    fmt_row(0, "[nosuch]", NULL, NULL, BUFSZ);
    fmt_row(0, "[one]", NULL, NULL, BUFSZ);
    fmt_row(pkg, "[one]", NULL, NULL, BUFSZ);
    fmt_row(pkg, "[nosuch]", NULL, NULL, BUFSZ);
    fmt_row(pkg, "[ONE]", NULL, NULL, BUFSZ);
    fmt_row(pkg, "[empty]", NULL, NULL, BUFSZ);
    fmt_row(0, "[~]", NULL, NULL, BUFSZ);
    fmt_row(pkg, "[~]", NULL, NULL, BUFSZ);
    fmt_row(0, "[\\a]", NULL, NULL, BUFSZ);
    fmt_row(pkg, "[\\a]", NULL, NULL, BUFSZ);
    fmt_row(0, "[\\[]", NULL, NULL, BUFSZ);
    fmt_row(pkg, "[\\[]", NULL, NULL, BUFSZ);
    fmt_row(pkg, "[\\ab]", NULL, NULL, BUFSZ);
    fmt_row(pkg, "[\\1]", "hoo", NULL, BUFSZ);
    fmt_row(pkg, "[\\]]", NULL, NULL, BUFSZ);
    fmt_row(0, "[1", "hoo", NULL, BUFSZ);
    fmt_row(pkg, "[[one]]", NULL, NULL, BUFSZ);
    fmt_row(pkg, "[1]", "hoo", NULL, BUFSZ);

    MsiCloseHandle(pkg);
    DeleteFileA(msifile);
    return 0;
}
