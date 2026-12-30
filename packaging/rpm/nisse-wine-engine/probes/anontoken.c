/* anontoken.c: as whom a thread acts after ImpersonateAnonymousToken.
 * nisse's own probe; SPDX-License-Identifier: LGPL-2.1-or-later
 * x86_64-w64-mingw32-gcc anontoken.c -o anontoken.exe -ladvapi32
 * The answers of Windows are in anontoken.windows. The analysis engine of Power BI Desktop does this at its start and ends when it cannot. */
#include <windows.h>
#include <sddl.h>
#include <stdio.h>

static void sid(const char *what, PSID s, DWORD attr) { char *t = NULL; ConvertSidToStringSidA(s, &t); printf("%s %s %lx\n", what, t ? t : "?", attr); LocalFree(t); }

int main(void)
{
    HANDLE t; char buf[4096]; DWORD n, i, v; BOOL ok;

    ok = OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &t); printf("before: token %d error %lu\n", ok, ok ? 0 : GetLastError());
    SetLastError(0xdead); ok = ImpersonateAnonymousToken((HANDLE)0x1234); printf("bad handle %d error %lu\n", ok, GetLastError());
    SetLastError(0xdead); ok = ImpersonateAnonymousToken(GetCurrentThread()); printf("impersonate %d\n", ok);
    if (!ok) { printf("error %lu\n", GetLastError()); return 1; }
    SetLastError(0xdead); ok = OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, FALSE, &t); printf("open as itself %d error %lu\n", ok, ok ? 0 : GetLastError());
    if (ok) CloseHandle(t);
    ok = OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &t); printf("open as the process %d error %lu\n", ok, ok ? 0 : GetLastError());
    if (ok)
    {
        if (GetTokenInformation(t, TokenUser, buf, sizeof(buf), &n)) sid("user", ((TOKEN_USER *)buf)->User.Sid, ((TOKEN_USER *)buf)->User.Attributes);
        if (GetTokenInformation(t, TokenGroups, buf, sizeof(buf), &n)) for (i = 0; i < ((TOKEN_GROUPS *)buf)->GroupCount; i++) sid("group", ((TOKEN_GROUPS *)buf)->Groups[i].Sid, ((TOKEN_GROUPS *)buf)->Groups[i].Attributes);
        if (GetTokenInformation(t, TokenOwner, buf, sizeof(buf), &n)) sid("owner", ((TOKEN_OWNER *)buf)->Owner, 0);
        if (GetTokenInformation(t, TokenPrimaryGroup, buf, sizeof(buf), &n)) sid("primary group", ((TOKEN_PRIMARY_GROUP *)buf)->PrimaryGroup, 0);
        if (GetTokenInformation(t, TokenPrivileges, buf, sizeof(buf), &n)) { printf("privileges %lu:", ((TOKEN_PRIVILEGES *)buf)->PrivilegeCount); for (i = 0; i < ((TOKEN_PRIVILEGES *)buf)->PrivilegeCount; i++) printf(" %lu/%lx", ((TOKEN_PRIVILEGES *)buf)->Privileges[i].Luid.LowPart, ((TOKEN_PRIVILEGES *)buf)->Privileges[i].Attributes); printf("\n"); }
        if (GetTokenInformation(t, TokenType, &v, sizeof(v), &n)) printf("type %lu\n", v);
        if (GetTokenInformation(t, TokenImpersonationLevel, &v, sizeof(v), &n)) printf("level %lu\n", v);
        if (GetTokenInformation(t, TokenElevation, &v, sizeof(v), &n)) printf("elevated %lu\n", v);
        if (GetTokenInformation(t, TokenIntegrityLevel, buf, sizeof(buf), &n)) sid("integrity", ((TOKEN_MANDATORY_LABEL *)buf)->Label.Sid, ((TOKEN_MANDATORY_LABEL *)buf)->Label.Attributes);
        if (GetTokenInformation(t, TokenStatistics, buf, sizeof(buf), &n)) printf("logon %lx\n", ((TOKEN_STATISTICS *)buf)->AuthenticationId.LowPart);
        CloseHandle(t);
    }
    ok = RevertToSelf(); printf("revert %d\n", ok);
    ok = OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &t); printf("after: token %d error %lu\n", ok, ok ? 0 : GetLastError());
    return 0;
}
