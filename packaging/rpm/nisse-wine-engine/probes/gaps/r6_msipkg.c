/* SPDX-License-Identifier: LGPL-2.1-or-later */

/*
 * Rules of the installer API: source folder properties (SourceDir,
 * SOURCEDIR) and MsiGetSourcePath, and the cost enumeration
 * MsiEnumComponentCosts. Every row uses its own package file.
 */

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <msidefs.h>
#include <msi.h>
#include <msiquery.h>

#define MAX_MADE 256
#define SHOWN_SLOTS 6

static char cwd[MAX_PATH];              /* this run's folder, no trailing backslash */
static char made[MAX_MADE][32];         /* package files made by this run */
static int made_count;
static int file_seq;
static char shown_buf[SHOWN_SLOTS][2 * MAX_PATH];
static int shown_next;

static const char *stage_name[3] =
{
    "S0",
    "S1",
    "S2"
};

static const char *cost_stage_name[5] =
{
    "C0",
    "C1",
    "C2",
    "C3",
    "C4"
};

static const char *target_default = "SourceDir";

static const char *cost_actions[4] =
{
    "CostInitialize", "FileCost", "CostFinalize", "InstallValidate"
};

/* 1 when s starts with p, ignoring case */
static int starts_with_ci(const char *s, const char *p)
{
    while (*p)
    {
        if (tolower((unsigned char)*s) != tolower((unsigned char)*p))
            return 0;
        s++;
        p++;
    }
    return 1;
}

/* Shows a string value: this run's folder becomes <cwd>, the preset "kiwi" is unchanged */
static const char *shown(const char *s)
{
    char *out = shown_buf[shown_next];

    shown_next = (shown_next + 1) % SHOWN_SLOTS;
    if (!s)
        return "NULL";
    if (strcmp(s, "kiwi") == 0)
        return "unchanged";
    if (!s[0])
        return "empty";
    if (starts_with_ci(s, cwd))
    {
        strcpy(out, "<cwd>");
        strcat(out, s + strlen(cwd));
        return out;
    }
    strcpy(out, s);
    return out;
}

/* Shows a buffer size: sizes that follow from this run's folder name are named, not counted */
static const char *size_text(unsigned long v)
{
    static char ring[4][32];
    static int next;
    char *out = ring[next];

    next = (next + 1) % 4;
    if (v == MAX_PATH)
        strcpy(out, "MAX_PATH");
    else if (v == strlen(cwd) + 2)
        strcpy(out, "cwd length + 2");
    else if (v == strlen(cwd) + 1)
        strcpy(out, "cwd length + 1");
    else if (v == strlen(cwd))
        strcpy(out, "cwd length");
    else
        sprintf(out, "%lu", v);
    return out;
}

/* Name of a package file that this run has not used before */
static const char *new_msi_name(void)
{
    file_seq++;
    sprintf(made[made_count], "r6_msipkg_%03d.msi", file_seq);
    return made[made_count++];
}

static void remove_files(void)
{
    int i;

    for (i = 0; i < made_count; i++)
        DeleteFileA(made[i]);
}

static UINT run_query(MSIHANDLE hdb, const char *query)
{
    MSIHANDLE hview = 0;
    UINT r;

    r = MsiDatabaseOpenViewA(hdb, query, &hview);
    if (r != ERROR_SUCCESS)
        return r;
    r = MsiViewExecute(hview, 0);
    MsiViewClose(hview);
    MsiCloseHandle(hview);
    return r;
}

/* Makes an empty database with the summary information and a Directory table */
static MSIHANDLE create_db(void)
{
    MSIHANDLE hdb = 0, summary = 0;
    UINT r;

    r = MsiOpenDatabaseA(new_msi_name(), MSIDBOPEN_CREATE, &hdb);
    if (r != ERROR_SUCCESS)
        return 0;
    MsiDatabaseCommit(hdb);

    r = MsiGetSummaryInformationA(hdb, NULL, 7, &summary);
    if (r != ERROR_SUCCESS)
        return 0;
    MsiSummaryInfoSetPropertyA(summary, 2, VT_LPSTR, 0, NULL, "Installation Database");
    MsiSummaryInfoSetPropertyA(summary, 3, VT_LPSTR, 0, NULL, "Installation Database");
    MsiSummaryInfoSetPropertyA(summary, 4, VT_LPSTR, 0, NULL, "Wine Hackers");
    MsiSummaryInfoSetPropertyA(summary, 7, VT_LPSTR, 0, NULL, ";1033");
    MsiSummaryInfoSetPropertyA(summary, 9, VT_LPSTR, 0, NULL,
                               "{913B8D18-FBB6-4CAC-A239-C74C11E3FA74}");
    MsiSummaryInfoSetPropertyA(summary, 14, VT_I4, 100, NULL, NULL);
    MsiSummaryInfoSetPropertyA(summary, 15, VT_I4, 0, NULL, NULL);
    MsiSummaryInfoPersist(summary);
    MsiCloseHandle(summary);

    r = run_query(hdb,
            "CREATE TABLE `Directory` ( "
            "`Directory` CHAR(255) NOT NULL, "
            "`Directory_Parent` CHAR(255), "
            "`DefaultDir` CHAR(255) NOT NULL "
            "PRIMARY KEY `Directory`)");
    if (r != ERROR_SUCCESS)
        return 0;
    return hdb;
}

/* Opens the package made from a database handle; closes the database handle */
static UINT open_package(MSIHANDLE hdb, MSIHANDLE *hpkg)
{
    char name[32];
    UINT r;

    sprintf(name, "#%lu", (unsigned long)hdb);
    r = MsiOpenPackageA(name, hpkg);
    MsiCloseHandle(hdb);
    return r;
}

/* Package with TARGETDIR only, with the actions of stage run on it (0 to 2) */
static MSIHANDLE source_package(int stage, UINT *stage_do)
{
    MSIHANDLE hdb, hpkg = 0;
    char sql[256];

    *stage_do = ERROR_SUCCESS;
    hdb = create_db();
    if (!hdb)
    {
        printf("setup failed\n");
        return 0;
    }
    sprintf(sql, "INSERT INTO `Directory` (`Directory`,`Directory_Parent`,`DefaultDir`) "
                 "VALUES( 'TARGETDIR', '', '%s' )", target_default);
    if (run_query(hdb, sql) != ERROR_SUCCESS)
    {
        printf("setup failed\n");
        return 0;
    }
    MsiDatabaseCommit(hdb);
    if (open_package(hdb, &hpkg) != ERROR_SUCCESS)
    {
        printf("open failed\n");
        return 0;
    }
    if (stage >= 1)
        *stage_do = MsiDoActionA(hpkg, "CostInitialize");
    if (stage >= 2 && *stage_do == ERROR_SUCCESS)
        *stage_do = MsiDoActionA(hpkg, "ResolveSource");
    return hpkg;
}

static void row_property(const char *when, UINT do_r, MSIHANDLE hpkg, const char *prop,
                         DWORD pcch, int null_buf)
{
    char buf[MAX_PATH];
    DWORD size = pcch;
    UINT r;

    strcpy(buf, "kiwi");
    r = MsiGetPropertyA(hpkg, prop, null_buf ? NULL : buf, &size);
    printf("MsiGetProperty: \"%s\", %s, do %u, in %s%s: result %u, value %s, out %s\n",
           prop, when, do_r, size_text(pcch), null_buf ? " buffer NULL" : "", r,
           null_buf ? "not read" : shown(buf), size_text(size));
}

static void row_source(const char *when, UINT do_r, MSIHANDLE hpkg, const char *folder,
                       DWORD pcch, int null_buf)
{
    char buf[MAX_PATH];
    DWORD size = pcch;
    UINT r;

    strcpy(buf, "kiwi");
    r = MsiGetSourcePathA(hpkg, folder, null_buf ? NULL : buf, &size);
    printf("MsiGetSourcePath: \"%s\", %s, do %u, in %s%s: result %u, value %s, out %s\n",
           folder ? folder : "NULL", when, do_r, size_text(pcch),
           null_buf ? " buffer NULL" : "", r,
           null_buf ? "not read" : shown(buf), size_text(size));
}

/* Cost enumeration package: the test's two components, one of them with a file */
static MSIHANDLE cost_package(void)
{
    MSIHANDLE hdb, hpkg = 0;

    hdb = create_db();
    if (!hdb)
    {
        printf("setup failed\n");
        return 0;
    }
    run_query(hdb, "CREATE TABLE `Property` ("
                   "`Property` CHAR(72) NOT NULL, "
                   "`Value` CHAR(0) "
                   "PRIMARY KEY `Property`)");
    run_query(hdb, "INSERT INTO `Property` (`Property`, `Value`) VALUES( "
                   "'ProductCode', '{379B1C47-40C1-42FA-A9BB-BEBB6F1B0172}' )");
    run_query(hdb, "INSERT INTO `Property` (`Property`, `Value`) VALUES( 'MSIFASTINSTALL', '1' )");
    run_query(hdb, "INSERT INTO `Directory` (`Directory`,`Directory_Parent`,`DefaultDir`) "
                   "VALUES( 'TARGETDIR', '', 'SourceDir' )");

    run_query(hdb, "CREATE TABLE `Media` ("
                   "`DiskId` SHORT NOT NULL, "
                   "`LastSequence` SHORT NOT NULL, "
                   "`DiskPrompt` CHAR(64), "
                   "`Cabinet` CHAR(255), "
                   "`VolumeLabel` CHAR(32), "
                   "`Source` CHAR(72) "
                   "PRIMARY KEY `DiskId`)");
    run_query(hdb, "INSERT INTO `Media` (`DiskId`, `LastSequence`, `DiskPrompt`, "
                   "`Cabinet`, `VolumeLabel`, `Source`) VALUES( '1', '2', 'cabinet', '', '', '' )");

    run_query(hdb, "CREATE TABLE `File` ("
                   "`File` CHAR(72) NOT NULL, "
                   "`Component_` CHAR(72) NOT NULL, "
                   "`FileName` CHAR(255) NOT NULL, "
                   "`FileSize` LONG NOT NULL, "
                   "`Version` CHAR(72), "
                   "`Language` CHAR(20), "
                   "`Attributes` SHORT, "
                   "`Sequence` SHORT NOT NULL "
                   "PRIMARY KEY `File`)");
    run_query(hdb, "INSERT INTO `File` (`File`, `Component_`, `FileName`, `FileSize`, "
                   "`Version`, `Language`, `Attributes`, `Sequence`) VALUES( "
                   "'a.txt', 'one', 'a.txt', 2048000000, '', '', 8192, 1 )");
    run_query(hdb, "INSERT INTO `File` (`File`, `Component_`, `FileName`, `FileSize`, "
                   "`Version`, `Language`, `Attributes`, `Sequence`) VALUES( "
                   "'b.txt', 'one', 'b.txt', 2048000000, '', '', 8192, 1 )");
    run_query(hdb, "INSERT INTO `File` (`File`, `Component_`, `FileName`, `FileSize`, "
                   "`Version`, `Language`, `Attributes`, `Sequence`) VALUES( "
                   "'c.txt', 'one', 'c.txt', 2048000000, '', '', 8192, 1 )");
    run_query(hdb, "INSERT INTO `File` (`File`, `Component_`, `FileName`, `FileSize`, "
                   "`Version`, `Language`, `Attributes`, `Sequence`) VALUES( "
                   "'d.txt', 'one', 'd.txt', 4097, '', '', 8192, 1 )");
    run_query(hdb, "INSERT INTO `File` (`File`, `Component_`, `FileName`, `FileSize`, "
                   "`Version`, `Language`, `Attributes`, `Sequence`) VALUES( "
                   "'e.txt', 'one', 'e.txt', 1, '', '', 8192, 1 )");

    run_query(hdb, "CREATE TABLE `Component` ("
                   "`Component` CHAR(72) NOT NULL, "
                   "`ComponentId` CHAR(38), "
                   "`Directory_` CHAR(72) NOT NULL, "
                   "`Attributes` SHORT NOT NULL, "
                   "`Condition` CHAR(255), "
                   "`KeyPath` CHAR(72) "
                   "PRIMARY KEY `Component`)");
    run_query(hdb, "INSERT INTO `Component` (`Component`, `ComponentId`, `Directory_`, "
                   "`Attributes`, `Condition`, `KeyPath`) VALUES( 'one', "
                   "'{B2F86B9D-8447-4BC5-8883-750C45AA31CA}', 'TARGETDIR', 0, '', 'a.txt' )");
    run_query(hdb, "INSERT INTO `Component` (`Component`, `ComponentId`, `Directory_`, "
                   "`Attributes`, `Condition`, `KeyPath`) VALUES( 'two', "
                   "'{62A09F6E-0B74-4829-BDB7-CAB66F42CCE8}', 'TARGETDIR', 0, '', '' )");

    run_query(hdb, "CREATE TABLE `Feature` ("
                   "`Feature` CHAR(38) NOT NULL, "
                   "`Feature_Parent` CHAR(38), "
                   "`Title` CHAR(64), "
                   "`Description` CHAR(255), "
                   "`Display` SHORT NOT NULL, "
                   "`Level` SHORT NOT NULL, "
                   "`Directory_` CHAR(72), "
                   "`Attributes` SHORT NOT NULL "
                   "PRIMARY KEY `Feature`)");
    run_query(hdb, "INSERT INTO `Feature` (`Feature`, `Feature_Parent`, `Title`, `Description`, "
                   "`Display`, `Level`, `Directory_`, `Attributes`) VALUES( "
                   "'one', '', '', '', 0, 1, '', 0 )");
    run_query(hdb, "INSERT INTO `Feature` (`Feature`, `Feature_Parent`, `Title`, `Description`, "
                   "`Display`, `Level`, `Directory_`, `Attributes`) VALUES( "
                   "'two', '', '', '', 0, 1, '', 0 )");

    run_query(hdb, "CREATE TABLE `FeatureComponents` ("
                   "`Feature_` CHAR(38) NOT NULL, "
                   "`Component_` CHAR(72) NOT NULL "
                   "PRIMARY KEY `Feature_`, `Component_` )");
    run_query(hdb, "INSERT INTO `FeatureComponents` (`Feature_`, `Component_`) VALUES( 'one', 'one' )");
    run_query(hdb, "INSERT INTO `FeatureComponents` (`Feature_`, `Component_`) VALUES( 'two', 'two' )");

    run_query(hdb, "CREATE TABLE `InstallExecuteSequence` ("
                   "`Action` CHAR(72) NOT NULL, "
                   "`Condition` CHAR(255), "
                   "`Sequence` SHORT "
                   "PRIMARY KEY `Action`)");
    run_query(hdb, "INSERT INTO `InstallExecuteSequence` (`Action`, `Condition`, `Sequence`) "
                   "VALUES( 'CostInitialize', '', '800' )");
    run_query(hdb, "INSERT INTO `InstallExecuteSequence` (`Action`, `Condition`, `Sequence`) "
                   "VALUES( 'FileCost', '', '900' )");
    run_query(hdb, "INSERT INTO `InstallExecuteSequence` (`Action`, `Condition`, `Sequence`) "
                   "VALUES( 'CostFinalize', '', '1000' )");
    run_query(hdb, "INSERT INTO `InstallExecuteSequence` (`Action`, `Condition`, `Sequence`) "
                   "VALUES( 'InstallValidate', '', '1100' )");

    MsiDatabaseCommit(hdb);
    if (open_package(hdb, &hpkg) != ERROR_SUCCESS)
    {
        printf("open failed\n");
        return 0;
    }
    return hpkg;
}

/* Runs the cost actions up to stage (0 to 4); returns the first failing result */
static UINT run_cost_stage(MSIHANDLE hpkg, int stage)
{
    UINT r = ERROR_SUCCESS;
    int i;

    for (i = 0; i < stage && r == ERROR_SUCCESS; i++)
        r = MsiDoActionA(hpkg, cost_actions[i]);
    return r;
}

static void row_costs(int stage, UINT do_r, MSIHANDLE hpkg, const char *comp, DWORD index,
                      INSTALLSTATE state, int drive_null, DWORD len_in, int len_null,
                      int cost_null, int temp_null)
{
    char drive[3];
    DWORD len = len_in;
    int cost = 0xdead, temp = 0xdead;
    UINT r;
    char len_text[32], cost_text[32], temp_text[32];

    drive[0] = 0;
    drive[1] = 0;
    drive[2] = 0;
    r = MsiEnumComponentCostsA(hpkg, comp, index, state,
                               drive_null ? NULL : drive,
                               len_null ? NULL : &len,
                               cost_null ? NULL : &cost,
                               temp_null ? NULL : &temp);
    if (len_null)
        strcpy(len_text, "NULL");
    else
        sprintf(len_text, "%lu", (unsigned long)len);
    if (cost_null)
        strcpy(cost_text, "NULL");
    else
        sprintf(cost_text, "%d", cost);
    if (temp_null)
        strcpy(temp_text, "NULL");
    else
        sprintf(temp_text, "%d", temp);
    printf("MsiEnumComponentCosts: \"%s\", index %lu, state %d, %s, do %u, "
           "drive %s, len in %lu, out %s, cost %s, temp %s: result %u\n",
           comp, (unsigned long)index, (int)state, cost_stage_name[stage], do_r,
           drive_null ? "NULL" : (drive[0] ? "present" : "empty"),
           (unsigned long)len_in, len_text, cost_text, temp_text, r);
}

static MSIHANDLE cost_stage_package(int stage, UINT *stage_do)
{
    MSIHANDLE hpkg;

    hpkg = cost_package();
    *stage_do = ERROR_SUCCESS;
    if (hpkg)
        *stage_do = run_cost_stage(hpkg, stage);
    return hpkg;
}

/* One row of cause 1: a fresh package at stage, then one property read */
static void prop_row(int stage, const char *prop, DWORD pcch, int null_buf)
{
    MSIHANDLE hpkg;
    UINT do_r;

    hpkg = source_package(stage, &do_r);
    if (hpkg)
        row_property(stage_name[stage], do_r, hpkg, prop, pcch, null_buf);
    MsiCloseHandle(hpkg);
}

/* One row of cause 1: a fresh package at stage, then one MsiGetSourcePath call */
static void src_row(int stage, const char *folder, DWORD pcch, int null_buf)
{
    MSIHANDLE hpkg;
    UINT do_r;

    hpkg = source_package(stage, &do_r);
    if (hpkg)
        row_source(stage_name[stage], do_r, hpkg, folder, pcch, null_buf);
    MsiCloseHandle(hpkg);
}

/* One row of cause 2: a fresh package at stage, then one MsiEnumComponentCosts call */
static void cost_row(int stage, const char *comp, DWORD index, INSTALLSTATE state,
                     int drive_null, DWORD len_in, int len_null, int cost_null, int temp_null)
{
    MSIHANDLE hpkg;
    UINT do_r;

    hpkg = cost_stage_package(stage, &do_r);
    if (hpkg)
        row_costs(stage, do_r, hpkg, comp, index, state, drive_null, len_in, len_null,
                  cost_null, temp_null);
    MsiCloseHandle(hpkg);
}

int main(void)
{
    MSIHANDLE hpkg;
    UINT do_r, r;
    char when[128], buf[MAX_PATH];
    DWORD size;
    int stage;

    setvbuf(stdout, NULL, _IONBF, 0);

    GetCurrentDirectoryA(MAX_PATH, cwd);
    stage = (int)strlen(cwd);
    while (stage > 0 && cwd[stage - 1] == '\\')
        cwd[--stage] = 0;

    MsiSetInternalUI(INSTALLUILEVEL_NONE, NULL);

    /* Cause 1: SourceDir, SOURCEDIR and MsiGetSourcePath (40 rows) */
    printf("cause 1: SourceDir, SOURCEDIR and MsiGetSourcePath\n");
    printf("S0 fresh package; S1 after CostInitialize; S2 after CostInitialize and ResolveSource\n");
    prop_row(0, "SourceDir", MAX_PATH, 0);
    prop_row(0, "SOURCEDIR", MAX_PATH, 0);
    prop_row(1, "SourceDir", MAX_PATH, 0);
    prop_row(1, "SOURCEDIR", MAX_PATH, 0);
    prop_row(2, "SourceDir", MAX_PATH, 0);
    prop_row(2, "SOURCEDIR", MAX_PATH, 0);
    prop_row(2, "SoUrCeDiR", MAX_PATH, 0);

    src_row(0, "TARGETDIR", MAX_PATH, 0);
    src_row(0, "SourceDir", MAX_PATH, 0);
    src_row(0, "SOURCEDIR", MAX_PATH, 0);
    src_row(1, "TARGETDIR", MAX_PATH, 0);
    src_row(1, "SourceDir", MAX_PATH, 0);
    src_row(1, "SOURCEDIR", MAX_PATH, 0);
    src_row(2, "TARGETDIR", MAX_PATH, 0);
    src_row(2, "SourceDir", MAX_PATH, 0);
    src_row(2, "SOURCEDIR", MAX_PATH, 0);
    src_row(2, "SoUrCeDiR", MAX_PATH, 0);
    src_row(2, "", MAX_PATH, 0);
    src_row(0, NULL, MAX_PATH, 0);

    src_row(1, "TARGETDIR", 0, 0);
    src_row(1, "SOURCEDIR", 1, 0);
    prop_row(1, "SourceDir", 0, 0);
    prop_row(2, "SOURCEDIR", 0, 0);
    prop_row(1, "SourceDir", MAX_PATH, 1);
    src_row(1, "TARGETDIR", strlen(cwd) + 2, 0);
    src_row(1, "TARGETDIR", strlen(cwd) + 1, 0);
    src_row(1, "TARGETDIR", MAX_PATH, 1);
    prop_row(2, "SourceDir", strlen(cwd) + 1, 0);

    /* a failing call leaves no value behind: the property is read after a call that failed */
    hpkg = source_package(0, &do_r);
    if (hpkg)
    {
        size = MAX_PATH;
        strcpy(buf, "kiwi");
        r = MsiGetSourcePathA(hpkg, "SourceDir", buf, &size);
        sprintf(when, "S0 after MsiGetSourcePath SourceDir (result %u)", r);
        row_property(when, do_r, hpkg, "SOURCEDIR", MAX_PATH, 0);
    }
    MsiCloseHandle(hpkg);
    hpkg = source_package(0, &do_r);
    if (hpkg)
    {
        size = MAX_PATH;
        strcpy(buf, "kiwi");
        r = MsiGetSourcePathA(hpkg, "SOURCEDIR", buf, &size);
        sprintf(when, "S0 after MsiGetSourcePath SOURCEDIR (result %u)", r);
        row_property(when, do_r, hpkg, "SourceDir", MAX_PATH, 0);
    }
    MsiCloseHandle(hpkg);

    src_row(1, "targetdir", MAX_PATH, 0);
    src_row(1, "sourcedir", MAX_PATH, 0);

    /* the handle */
    size = MAX_PATH;
    strcpy(buf, "kiwi");
    r = MsiGetSourcePathA((MSIHANDLE)-1, "TARGETDIR", buf, &size);
    printf("MsiGetSourcePath: \"TARGETDIR\", handle -1: result %u, value %s, out %s\n",
           r, shown(buf), size_text(size));

    /* sequences that start after CostInitialize */
    hpkg = source_package(1, &do_r);
    if (hpkg)
    {
        row_source("sequence 1, step 1", do_r, hpkg, "TARGETDIR", MAX_PATH, 0);
        row_source("sequence 1, step 2", do_r, hpkg, "SOURCEDIR", MAX_PATH, 0);
        row_property("sequence 1, step 3", do_r, hpkg, "SOURCEDIR", MAX_PATH, 0);
        row_property("sequence 1, step 4", do_r, hpkg, "SourceDir", MAX_PATH, 0);
    }
    MsiCloseHandle(hpkg);
    hpkg = source_package(1, &do_r);
    if (hpkg)
    {
        row_source("sequence 2, step 1", do_r, hpkg, "SourceDir", MAX_PATH, 0);
        row_source("sequence 2, step 2", do_r, hpkg, "SOURCEDIR", MAX_PATH, 0);
        row_property("sequence 2, step 3", do_r, hpkg, "SOURCEDIR", MAX_PATH, 0);
    }
    MsiCloseHandle(hpkg);

    /* Cause 2: MsiEnumComponentCosts (35 rows) */
    printf("cause 2: MsiEnumComponentCosts\n");
    printf("C0 fresh package; C1 after CostInitialize; C2 after FileCost; C3 after CostFinalize; C4 after InstallValidate (all cumulative)\n");
    for (stage = 0; stage < 5; stage++)
        cost_row(stage, "one", 0, INSTALLSTATE_LOCAL, 0, 3, 0, 0, 0);
    for (stage = 0; stage < 5; stage++)
        cost_row(stage, "two", 0, INSTALLSTATE_LOCAL, 0, 3, 0, 0, 0);
    for (stage = 0; stage < 5; stage++)
        cost_row(stage, "", 0, INSTALLSTATE_UNKNOWN, 0, 3, 0, 0, 0);
    cost_row(4, "three", 0, INSTALLSTATE_LOCAL, 0, 3, 0, 0, 0);
    cost_row(4, "one", 0, INSTALLSTATE_UNKNOWN, 0, 3, 0, 0, 0);
    cost_row(4, "one", 0, INSTALLSTATE_ABSENT, 0, 3, 0, 0, 0);
    cost_row(4, "one", 0, INSTALLSTATE_SOURCE, 0, 3, 0, 0, 0);
    cost_row(4, "one", 0, INSTALLSTATE_LOCAL, 0, 2, 0, 0, 0);
    cost_row(4, "one", 0, INSTALLSTATE_LOCAL, 0, 0, 0, 0, 0);
    cost_row(3, "one", 0, INSTALLSTATE_LOCAL, 0, 2, 0, 0, 0);
    cost_row(4, "one", 0, INSTALLSTATE_LOCAL, 1, 3, 0, 0, 0);
    cost_row(4, "one", 0, INSTALLSTATE_LOCAL, 0, 3, 1, 0, 0);
    cost_row(4, "one", 0, INSTALLSTATE_LOCAL, 0, 3, 0, 1, 0);
    cost_row(4, "one", 0, INSTALLSTATE_LOCAL, 0, 3, 0, 0, 1);
    cost_row(0, "one", 0, INSTALLSTATE_LOCAL, 0, 3, 0, 0, 1);
    cost_row(0, "one", 0, INSTALLSTATE_LOCAL, 0, 3, 1, 1, 1);

    /* edges: the empty name, the other components, unknown index, sizes, pointers */
    cost_row(0, "", 0, INSTALLSTATE_UNKNOWN, 0, 3, 0, 0, 0);
    cost_row(3, "three", 0, INSTALLSTATE_LOCAL, 0, 3, 0, 0, 0);
    cost_row(0, "three", 0, INSTALLSTATE_LOCAL, 0, 3, 0, 0, 0);
    cost_row(4, "one", 1, INSTALLSTATE_LOCAL, 0, 3, 0, 0, 0);
    cost_row(4, "one", 2, INSTALLSTATE_LOCAL, 0, 3, 0, 0, 0);
    cost_row(4, "", 0, INSTALLSTATE_UNKNOWN, 0, 2, 0, 0, 0);
    cost_row(2, "", 0, INSTALLSTATE_UNKNOWN, 0, 3, 0, 0, 0);

    remove_files();
    return 0;
}
