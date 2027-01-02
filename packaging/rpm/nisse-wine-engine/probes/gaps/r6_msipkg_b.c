/* SPDX-License-Identifier: LGPL-2.1-or-later */

/*
 * MsiEnumComponentCosts: install states, the cost action sequence that
 * leads to the call, and the index. Every row uses its own package file.
 */

#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <msidefs.h>
#include <msi.h>
#include <msiquery.h>

#define MAX_MADE 32

static int file_seq;
static char made[MAX_MADE][32];
static int made_count;

static const char *const seq_full[] =
{
    "CostInitialize", "FileCost", "CostFinalize", "InstallValidate"
};

static const char *const seq_validate[] =
{
    "CostInitialize", "InstallValidate"
};

static const char *const seq_nofinal[] =
{
    "CostInitialize", "FileCost", "InstallValidate"
};

/* Name of a package file that this run has not used before */
static const char *new_msi_name(void)
{
    file_seq++;
    sprintf(made[made_count], "r6_msipkg_b_%02d.msi", file_seq);
    return made[made_count++];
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

/* Package with two components, 'one' with a file as key path and 'two' without one */
static MSIHANDLE make_package(void)
{
    MSIHANDLE hdb = 0, hpkg = 0, summary = 0;
    char name[32];

    if (MsiOpenDatabaseA(new_msi_name(), MSIDBOPEN_CREATE, &hdb) != ERROR_SUCCESS)
        return 0;
    MsiDatabaseCommit(hdb);
    if (MsiGetSummaryInformationA(hdb, NULL, 7, &summary) != ERROR_SUCCESS)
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

    run_query(hdb, "CREATE TABLE `Directory` ( `Directory` CHAR(255) NOT NULL, "
                   "`Directory_Parent` CHAR(255), `DefaultDir` CHAR(255) NOT NULL "
                   "PRIMARY KEY `Directory`)");
    run_query(hdb, "INSERT INTO `Directory` (`Directory`,`Directory_Parent`,`DefaultDir`) "
                   "VALUES( 'TARGETDIR', '', 'SourceDir' )");
    run_query(hdb, "CREATE TABLE `Property` ( `Property` CHAR(72) NOT NULL, `Value` CHAR(0) "
                   "PRIMARY KEY `Property`)");
    run_query(hdb, "INSERT INTO `Property` (`Property`, `Value`) VALUES( "
                   "'ProductCode', '{379B1C47-40C1-42FA-A9BB-BEBB6F1B0172}' )");
    run_query(hdb, "INSERT INTO `Property` (`Property`, `Value`) VALUES( 'MSIFASTINSTALL', '1' )");
    run_query(hdb, "CREATE TABLE `Media` ( `DiskId` SHORT NOT NULL, `LastSequence` SHORT NOT NULL, "
                   "`DiskPrompt` CHAR(64), `Cabinet` CHAR(255), `VolumeLabel` CHAR(32), "
                   "`Source` CHAR(72) PRIMARY KEY `DiskId`)");
    run_query(hdb, "INSERT INTO `Media` (`DiskId`, `LastSequence`, `DiskPrompt`, "
                   "`Cabinet`, `VolumeLabel`, `Source`) VALUES( '1', '2', 'cabinet', '', '', '' )");
    run_query(hdb, "CREATE TABLE `File` ( `File` CHAR(72) NOT NULL, `Component_` CHAR(72) NOT NULL, "
                   "`FileName` CHAR(255) NOT NULL, `FileSize` LONG NOT NULL, `Version` CHAR(72), "
                   "`Language` CHAR(20), `Attributes` SHORT, `Sequence` SHORT NOT NULL "
                   "PRIMARY KEY `File`)");
    run_query(hdb, "INSERT INTO `File` (`File`, `Component_`, `FileName`, `FileSize`, "
                   "`Version`, `Language`, `Attributes`, `Sequence`) VALUES( "
                   "'a.txt', 'one', 'a.txt', 2048, '', '', 8192, 1 )");
    run_query(hdb, "CREATE TABLE `Component` ( `Component` CHAR(72) NOT NULL, "
                   "`ComponentId` CHAR(38), `Directory_` CHAR(72) NOT NULL, `Attributes` SHORT NOT NULL, "
                   "`Condition` CHAR(255), `KeyPath` CHAR(72) PRIMARY KEY `Component`)");
    run_query(hdb, "INSERT INTO `Component` (`Component`, `ComponentId`, `Directory_`, "
                   "`Attributes`, `Condition`, `KeyPath`) VALUES( 'one', "
                   "'{B2F86B9D-8447-4BC5-8883-750C45AA31CA}', 'TARGETDIR', 0, '', 'a.txt' )");
    run_query(hdb, "INSERT INTO `Component` (`Component`, `ComponentId`, `Directory_`, "
                   "`Attributes`, `Condition`, `KeyPath`) VALUES( 'two', "
                   "'{62A09F6E-0B74-4829-BDB7-CAB66F42CCE8}', 'TARGETDIR', 0, '', '' )");
    run_query(hdb, "CREATE TABLE `Feature` ( `Feature` CHAR(38) NOT NULL, `Feature_Parent` CHAR(38), "
                   "`Title` CHAR(64), `Description` CHAR(255), `Display` SHORT NOT NULL, "
                   "`Level` SHORT NOT NULL, `Directory_` CHAR(72), `Attributes` SHORT NOT NULL "
                   "PRIMARY KEY `Feature`)");
    run_query(hdb, "INSERT INTO `Feature` (`Feature`, `Feature_Parent`, `Title`, `Description`, "
                   "`Display`, `Level`, `Directory_`, `Attributes`) VALUES( "
                   "'one', '', '', '', 0, 1, '', 0 )");
    run_query(hdb, "CREATE TABLE `FeatureComponents` ( `Feature_` CHAR(38) NOT NULL, "
                   "`Component_` CHAR(72) NOT NULL PRIMARY KEY `Feature_`, `Component_` )");
    run_query(hdb, "INSERT INTO `FeatureComponents` (`Feature_`, `Component_`) VALUES( 'one', 'one' )");
    run_query(hdb, "CREATE TABLE `InstallExecuteSequence` ( `Action` CHAR(72) NOT NULL, "
                   "`Condition` CHAR(255), `Sequence` SHORT PRIMARY KEY `Action`)");
    run_query(hdb, "INSERT INTO `InstallExecuteSequence` (`Action`, `Condition`, `Sequence`) "
                   "VALUES( 'CostInitialize', '', '800' )");
    run_query(hdb, "INSERT INTO `InstallExecuteSequence` (`Action`, `Condition`, `Sequence`) "
                   "VALUES( 'FileCost', '', '900' )");
    run_query(hdb, "INSERT INTO `InstallExecuteSequence` (`Action`, `Condition`, `Sequence`) "
                   "VALUES( 'CostFinalize', '', '1000' )");
    run_query(hdb, "INSERT INTO `InstallExecuteSequence` (`Action`, `Condition`, `Sequence`) "
                   "VALUES( 'InstallValidate', '', '1100' )");
    MsiDatabaseCommit(hdb);

    sprintf(name, "#%lu", (unsigned long)hdb);
    if (MsiOpenPackageA(name, &hpkg) != ERROR_SUCCESS)
        hpkg = 0;
    MsiCloseHandle(hdb);
    return hpkg;
}

/* Runs the actions in order; returns the first failing result */
static UINT run_sequence(MSIHANDLE hpkg, const char *const *acts, int n)
{
    UINT r = ERROR_SUCCESS;
    int i;

    for (i = 0; i < n && r == ERROR_SUCCESS; i++)
        r = MsiDoActionA(hpkg, acts[i]);
    return r;
}

/* One case: a fresh package, the actions, then one MsiEnumComponentCostsA call */
static void case_line(const char *seq_name, const char *comp, DWORD index, INSTALLSTATE state,
                      const char *const *acts, int n)
{
    MSIHANDLE hpkg;
    char drive[3] = {0, 0, 0};
    DWORD len = 3;
    int cost = 0xdead, temp = 0xdead;
    UINT do_r, r;

    hpkg = make_package();
    if (!hpkg)
    {
        printf("MsiEnumComponentCostsA: setup failed\n");
        return;
    }
    do_r = run_sequence(hpkg, acts, n);
    r = MsiEnumComponentCostsA(hpkg, comp, index, state, drive, &len, &cost, &temp);
    printf("MsiEnumComponentCostsA: \"%s\", index %lu, state %d, %s, do %u: result %u, "
           "drive %s, len out %lu, cost %d, temp %d\n",
           comp, (unsigned long)index, (int)state, seq_name, do_r, r,
           drive[0] ? "present" : "empty", (unsigned long)len, cost, temp);
    MsiCloseHandle(hpkg);
}

int main(void)
{
    int i;

    setvbuf(stdout, NULL, _IONBF, 0);
    MsiSetInternalUI(INSTALLUILEVEL_NONE, NULL);

    /* a state that Windows may refuse, before and after the cost actions */
    case_line("no actions", "one", 0, INSTALLSTATE_ADVERTISED, NULL, 0);
    case_line("full", "one", 0, INSTALLSTATE_BROKEN, seq_full, 4);
    case_line("full", "one", 0, INSTALLSTATE_INVALIDARG, seq_full, 4);
    case_line("full", "one", 0, INSTALLSTATE_DEFAULT, seq_full, 4);
    case_line("full", "", 0, INSTALLSTATE_ADVERTISED, seq_full, 4);
    case_line("full", "", 0, INSTALLSTATE_INVALIDARG, seq_full, 4);

    /* an index other than 0 before the cost actions */
    case_line("no actions", "one", 1, INSTALLSTATE_LOCAL, NULL, 0);

    /* InstallValidate without FileCost, and without CostFinalize */
    case_line("init, validate", "one", 0, INSTALLSTATE_LOCAL, seq_validate, 2);
    case_line("init, validate", "", 0, INSTALLSTATE_LOCAL, seq_validate, 2);
    case_line("no finalize", "one", 0, INSTALLSTATE_LOCAL, seq_nofinal, 3);

    for (i = 0; i < made_count; i++)
        DeleteFileA(made[i]);
    return 0;
}
