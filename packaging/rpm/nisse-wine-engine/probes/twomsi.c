/* twomsi.c: one program with several installer packages open, each with an action in a DLL (N-927p: after one package of LabVIEW had failed, no other could be installed). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc twomsi.c -o twomsi.exe -lmsi -lole32
 * Nothing is installed: the packages are made in the folder for temporary files, opened, asked to do their action, and deleted. This program is the DLL itself. */
#define COBJMACROS
#include <windows.h>
#include <msi.h>
#include <msiquery.h>
#include <stdio.h>
__declspec(dllexport) UINT __stdcall Fine(MSIHANDLE h) { return ERROR_SUCCESS; }
__declspec(dllexport) UINT __stdcall Fails(MSIHANDLE h) { return ERROR_INSTALL_FAILURE; }
static void sql(MSIHANDLE db, const char *q, MSIHANDLE rec) { MSIHANDLE v; UINT r = MsiDatabaseOpenViewA(db, q, &v); if (!r) r = MsiViewExecute(v, rec); if (r) printf("  %u: %s\n", r, q); MsiViewClose(v); MsiCloseHandle(v); }
static void make(const char *file, int n)
{
    MSIHANDLE db, si, rec; char self[MAX_PATH], b[300]; if (MsiOpenDatabaseA(file, (const char *)MSIDBOPEN_CREATEDIRECT, &db)) { printf("not made\n"); return; }
    sql(db, "CREATE TABLE `Property` (`Property` CHAR(72) NOT NULL, `Value` CHAR(0) NOT NULL LOCALIZABLE PRIMARY KEY `Property`)", 0); sql(db, "CREATE TABLE `CustomAction` (`Action` CHAR(72) NOT NULL, `Type` SHORT NOT NULL, `Source` CHAR(72), `Target` CHAR(255) PRIMARY KEY `Action`)", 0);
    sql(db, "CREATE TABLE `Binary` (`Name` CHAR(72) NOT NULL, `Data` OBJECT NOT NULL PRIMARY KEY `Name`)", 0); sql(db, "CREATE TABLE `Directory` (`Directory` CHAR(72) NOT NULL, `Directory_Parent` CHAR(72), `DefaultDir` CHAR(255) NOT NULL LOCALIZABLE PRIMARY KEY `Directory`)", 0);
    sprintf(b, "INSERT INTO `Property` (`Property`, `Value`) VALUES ('ProductCode', '{7DF88A4%d-996F-4EC8-A022-BF956F9B2CBB}')", n); sql(db, b, 0); sql(db, "INSERT INTO `Property` (`Property`, `Value`) VALUES ('ProductName', 'nisse probe')", 0); sql(db, "INSERT INTO `Property` (`Property`, `Value`) VALUES ('ProductVersion', '1.0.0')", 0); sql(db, "INSERT INTO `Property` (`Property`, `Value`) VALUES ('ProductLanguage', '1033')", 0); sql(db, "INSERT INTO `Property` (`Property`, `Value`) VALUES ('Manufacturer', 'nisse')", 0);
    sql(db, "INSERT INTO `Directory` (`Directory`, `Directory_Parent`, `DefaultDir`) VALUES ('TARGETDIR', '', 'SourceDir')", 0); sql(db, "INSERT INTO `CustomAction` (`Action`, `Type`, `Source`, `Target`) VALUES ('Fine', 1, 'Me', 'Fine')", 0); sql(db, "INSERT INTO `CustomAction` (`Action`, `Type`, `Source`, `Target`) VALUES ('Fails', 1, 'Me', 'Fails')", 0);
    rec = MsiCreateRecord(1); GetModuleFileNameA(NULL, self, MAX_PATH); MsiRecordSetStreamA(rec, 1, self); sql(db, "INSERT INTO `Binary` (`Name`, `Data`) VALUES ('Me', ?)", rec); MsiCloseHandle(rec);
    MsiGetSummaryInformationA(db, NULL, 5, &si); MsiSummaryInfoSetPropertyA(si, 7, VT_LPSTR, 0, NULL, "x64;1033"); sprintf(b, "{913B8D1%d-B369-4D5E-9A02-AB2D7F3E7F2D}", n); MsiSummaryInfoSetPropertyA(si, 9, VT_LPSTR, 0, NULL, b); MsiSummaryInfoSetPropertyA(si, 14, VT_I4, 200, NULL, NULL); MsiSummaryInfoSetPropertyA(si, 15, VT_I4, 0, NULL, NULL); MsiSummaryInfoPersist(si); MsiCloseHandle(si);
    MsiDatabaseCommit(db); MsiCloseHandle(db);
}
int main(void)
{
    char dir[MAX_PATH], f[2][MAX_PATH]; MSIHANDLE p[2] = {0}; UINT r; int i; setvbuf(stdout, NULL, _IONBF, 0); MsiSetInternalUI(INSTALLUILEVEL_NONE, NULL); GetTempPathA(MAX_PATH, dir);
    for (i = 0; i < 2; i++) { sprintf(f[i], "%snisse-probe-%lx-%d.msi", dir, GetCurrentProcessId(), i); make(f[i], i); r = MsiOpenPackageExA(f[i], MSIOPENPACKAGEFLAGS_IGNOREMACHINESTATE, &p[i]); printf("package %d opened: %u\n", i + 1, r); if (p[i]) printf("  its action: %u\n", MsiDoActionA(p[i], "Fine")); }
    if (p[0]) { printf("the first again: %u, one that fails: %u, and again: %u\n", MsiDoActionA(p[0], "Fine"), MsiDoActionA(p[0], "Fails"), MsiDoActionA(p[0], "Fine")); MsiCloseHandle(p[0]); }
    if (p[1]) { printf("the second, with the first closed: %u\n", MsiDoActionA(p[1], "Fine")); MsiCloseHandle(p[1]); }
    p[0] = 0; r = MsiOpenPackageExA(f[0], MSIOPENPACKAGEFLAGS_IGNOREMACHINESTATE, &p[0]); printf("the first opened once more: %u\n", r); if (p[0]) { printf("  its action: %u\n", MsiDoActionA(p[0], "Fine")); MsiCloseHandle(p[0]); }
    for (i = 0; i < 2; i++) DeleteFileA(f[i]); return 0;
}
