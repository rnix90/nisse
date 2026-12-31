/* msireg.c: where an installer package writes a key whose name has Wow6432Node in it (N-927p: LabVIEW did not find its license manager). nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc msireg.c -o msireg.exe -lmsi -lole32 -ladvapi32
 * It installs a package and takes it away again, so it is for Wine only, never for a Windows computer that somebody uses. msireg.expected follows from what Windows does with such paths in all views (2026-12-31). */
#include <windows.h>
#include <msi.h>
#include <msiquery.h>
#include <stdio.h>
#define CODE "{7DF88A49-996F-4EC8-A022-BF956F9B2CBB}"
static void sql(MSIHANDLE db, const char *q) { MSIHANDLE v; UINT r = MsiDatabaseOpenViewA(db, q, &v); if (!r) r = MsiViewExecute(v, 0); if (r) printf("  %u: %s\n", r, q); MsiViewClose(v); MsiCloseHandle(v); }
static void look(const char *what)
{
    static const char *p[] = {"Software\\nisse probe", "Software\\Wow6432Node\\nisse probe", "Software\\Wow6432Node\\Wow6432Node\\nisse probe"}; printf("%s\n", what);
    for (int i = 0; i < 3; i++) { char b[200] = "nothing"; DWORD n = sizeof(b); HKEY k; if (!RegOpenKeyExA(HKEY_LOCAL_MACHINE, p[i], 0, KEY_READ | KEY_WOW64_64KEY, &k)) { b[0] = 0; for (const char *v = "abc"; *v; v++) { char s[2] = {*v}, c[40]; n = sizeof(c); if (!RegQueryValueExA(k, s, 0, 0, (BYTE *)c, &n)) { strcat(b, c); strcat(b, " "); } } RegCloseKey(k); } printf("  %-52s %s\n", p[i], b); }
}
int main(void)
{
    char dir[MAX_PATH], f[MAX_PATH]; MSIHANDLE db, si; UINT r; setvbuf(stdout, NULL, _IONBF, 0); if (!GetProcAddress(GetModuleHandleA("ntdll"), "wine_get_version")) { printf("only for Wine\n"); return 1; }
    MsiSetInternalUI(INSTALLUILEVEL_NONE, NULL); GetTempPathA(MAX_PATH, dir); sprintf(f, "%snisse-probe-%lx.msi", dir, GetCurrentProcessId()); if (MsiOpenDatabaseA(f, (const char *)MSIDBOPEN_CREATEDIRECT, &db)) { printf("not made\n"); return 1; }
    sql(db, "CREATE TABLE `Property` (`Property` CHAR(72) NOT NULL, `Value` CHAR(0) NOT NULL LOCALIZABLE PRIMARY KEY `Property`)"); sql(db, "CREATE TABLE `Directory` (`Directory` CHAR(72) NOT NULL, `Directory_Parent` CHAR(72), `DefaultDir` CHAR(255) NOT NULL LOCALIZABLE PRIMARY KEY `Directory`)");
    sql(db, "CREATE TABLE `Feature` (`Feature` CHAR(38) NOT NULL, `Feature_Parent` CHAR(38), `Title` CHAR(64) LOCALIZABLE, `Description` CHAR(255) LOCALIZABLE, `Display` SHORT, `Level` SHORT NOT NULL, `Directory_` CHAR(72), `Attributes` SHORT NOT NULL PRIMARY KEY `Feature`)"); sql(db, "CREATE TABLE `Component` (`Component` CHAR(72) NOT NULL, `ComponentId` CHAR(38), `Directory_` CHAR(72) NOT NULL, `Attributes` SHORT NOT NULL, `Condition` CHAR(255), `KeyPath` CHAR(72) PRIMARY KEY `Component`)");
    sql(db, "CREATE TABLE `FeatureComponents` (`Feature_` CHAR(38) NOT NULL, `Component_` CHAR(72) NOT NULL PRIMARY KEY `Feature_`, `Component_`)"); sql(db, "CREATE TABLE `Registry` (`Registry` CHAR(72) NOT NULL, `Root` SHORT NOT NULL, `Key` CHAR(255) NOT NULL LOCALIZABLE, `Name` CHAR(255) LOCALIZABLE, `Value` CHAR(0) LOCALIZABLE, `Component_` CHAR(72) NOT NULL PRIMARY KEY `Registry`)");
    sql(db, "CREATE TABLE `InstallExecuteSequence` (`Action` CHAR(72) NOT NULL, `Condition` CHAR(255), `Sequence` SHORT PRIMARY KEY `Action`)");
    static const char *prop[][2] = {{"ProductCode", CODE}, {"ProductName", "nisse probe"}, {"ProductVersion", "1.0.0"}, {"ProductLanguage", "1033"}, {"Manufacturer", "nisse"}, {"ALLUSERS", "1"}}; static const char *act[][2] = {{"CostInitialize", "800"}, {"FileCost", "900"}, {"CostFinalize", "1000"}, {"InstallValidate", "1400"}, {"InstallInitialize", "1500"}, {"ProcessComponents", "1600"}, {"UnpublishFeatures", "1800"}, {"RemoveRegistryValues", "2600"}, {"WriteRegistryValues", "5000"}, {"RegisterProduct", "6100"}, {"PublishFeatures", "6300"}, {"PublishProduct", "6400"}, {"InstallFinalize", "6600"}}; char q[600];
    for (int i = 0; i < 6; i++) { sprintf(q, "INSERT INTO `Property` (`Property`, `Value`) VALUES ('%s', '%s')", prop[i][0], prop[i][1]); sql(db, q); } for (int i = 0; i < 13; i++) { sprintf(q, "INSERT INTO `InstallExecuteSequence` (`Action`, `Sequence`) VALUES ('%s', %s)", act[i][0], act[i][1]); sql(db, q); }
    sql(db, "INSERT INTO `Directory` (`Directory`, `Directory_Parent`, `DefaultDir`) VALUES ('TARGETDIR', '', 'SourceDir')"); sql(db, "INSERT INTO `Feature` (`Feature`, `Feature_Parent`, `Display`, `Level`, `Attributes`) VALUES ('F', '', 1, 1, 0)");
    /* 4: the key path is in the registry; 256: a component of 64 bits */
    static const struct { const char *name, *id; int attr; const char *key; } c[] = {{"a", "{0D2E5A01-1111-4222-8333-94B1D7D3A001}", 4, "SOFTWARE\\Wow6432Node\\nisse probe"}, {"b", "{0D2E5A02-1111-4222-8333-94B1D7D3A002}", 4, "Software\\nisse probe"}, {"c", "{0D2E5A03-1111-4222-8333-94B1D7D3A003}", 260, "Software\\Wow6432Node\\nisse probe"}};
    for (int i = 0; i < 3; i++) { sprintf(q, "INSERT INTO `Component` (`Component`, `ComponentId`, `Directory_`, `Attributes`, `KeyPath`) VALUES ('%s', '%s', 'TARGETDIR', %d, '%s')", c[i].name, c[i].id, c[i].attr, c[i].name); sql(db, q); sprintf(q, "INSERT INTO `FeatureComponents` (`Feature_`, `Component_`) VALUES ('F', '%s')", c[i].name); sql(db, q); sprintf(q, "INSERT INTO `Registry` (`Registry`, `Root`, `Key`, `Name`, `Value`, `Component_`) VALUES ('%s', 2, '%s', '%s', '%s', '%s')", c[i].name, c[i].key, c[i].name, c[i].attr & 256 ? "64-bit,spelled-out" : i ? "32-bit" : "32-bit,spelled-out", c[i].name); sql(db, q); }
    MsiGetSummaryInformationA(db, NULL, 5, &si); MsiSummaryInfoSetPropertyA(si, 7, VT_LPSTR, 0, NULL, "x64;1033"); MsiSummaryInfoSetPropertyA(si, 9, VT_LPSTR, 0, NULL, "{913B8D19-B369-4D5E-9A02-AB2D7F3E7F2D}"); MsiSummaryInfoSetPropertyA(si, 14, VT_I4, 200, NULL, NULL); MsiSummaryInfoSetPropertyA(si, 15, VT_I4, 0, NULL, NULL); MsiSummaryInfoPersist(si); MsiCloseHandle(si); MsiDatabaseCommit(db); MsiCloseHandle(db);
    r = MsiInstallProductA(f, NULL); printf("installed: %u\n", r); look("where the values are"); r = MsiConfigureProductA(CODE, INSTALLLEVEL_DEFAULT, INSTALLSTATE_ABSENT); printf("taken away: %u\n", r); look("what is left"); DeleteFileA(f); return 0;
}
