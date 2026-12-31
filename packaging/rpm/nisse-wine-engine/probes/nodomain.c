/* nodomain.c: what a computer that belongs to no company network answers when it is asked for that network (N-927p). Only for such a computer. Link: netapi32 advapi32
 * SPDX-License-Identifier: GPL-2.0-or-later */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <lm.h>
#include <dsgetdc.h>
#include <dsrole.h>
#include <ntsecapi.h>
#include <stdio.h>

static const char *set( const void *p ) { return p == (void *)0xdead ? "left alone" : p ? "set" : "null"; }

int main(void)
{
    static const struct { const WCHAR *domain; ULONG flags; const char *name; } dc[] =
    {
        { NULL, 0, "of this computer" }, { NULL, DS_RETURN_DNS_NAME, "of this computer, by its DNS name" }, { NULL, DS_DIRECTORY_SERVICE_REQUIRED | DS_RETURN_DNS_NAME, "of this computer, with a directory" },
        { L"", 0, "of an empty name" }, { L"example.invalid", DS_RETURN_DNS_NAME, "of a name that does not exist" }, { NULL, DS_RETURN_DNS_NAME | DS_RETURN_FLAT_NAME, "with two flags that do not go together" }, { NULL, DS_FORCE_REDISCOVERY, "asked anew" },
    };
    DSROLE_PRIMARY_DOMAIN_INFO_BASIC *role = NULL;
    LSA_OBJECT_ATTRIBUTES attr = { sizeof(attr) };
    POLICY_DNS_DOMAIN_INFO *dns = NULL;
    NETSETUP_JOIN_STATUS join = 99;
    WCHAR *name = NULL;
    LSA_HANDLE lsa;
    DWORD ret, i;

    setvbuf( stdout, NULL, _IONBF, 0 );
    for (i = 0; i < ARRAYSIZE(dc); i++)
    {
        DOMAIN_CONTROLLER_INFOW *info = (void *)0xdead;
        ret = DsGetDcNameW( NULL, dc[i].domain, NULL, NULL, dc[i].flags, &info );
        printf( "the controller %s: %lu, answer %s\n", dc[i].name, ret, set( info ) );
    }
    {
        DOMAIN_CONTROLLER_INFOA *info = (void *)0xdead;
        ret = DsGetDcNameA( NULL, NULL, NULL, NULL, 0, &info );
        printf( "the controller, asked in ANSI: %lu, answer %s\n", ret, set( info ) );
    }
    {
        WCHAR *site = (void *)0xdead; char *siteA = (void *)0xdead;
        ret = DsGetSiteNameW( NULL, &site );
        printf( "the site: %lu, answer %s\n", ret, set( site ) );
        ret = DsGetSiteNameA( NULL, &siteA );
        printf( "the site, asked in ANSI: %lu, answer %s\n", ret, set( siteA ) );
    }
    ret = DsRoleGetPrimaryDomainInformation( NULL, DsRolePrimaryDomainInfoBasic, (BYTE **)&role );
    printf( "the role: %lu, %d, flags %lx, dns name %s, forest %s\n", ret, role ? role->MachineRole : -1, role ? role->Flags : 0, role ? set( role->DomainNameDns ) : "", role ? set( role->DomainForestName ) : "" );
    ret = NetGetJoinInformation( NULL, &name, &join );
    printf( "joined: %lu, %d, name %s\n", ret, join, set( name ) );
    ret = LsaOpenPolicy( NULL, &attr, POLICY_VIEW_LOCAL_INFORMATION, &lsa );
    if (!ret) ret = LsaQueryInformationPolicy( lsa, PolicyDnsDomainInformation, (void **)&dns );
    printf( "the policy: %lx, dns name %s of %u, forest %s of %u, sid %s\n", ret, dns ? set( dns->DnsDomainName.Buffer ) : "", dns ? dns->DnsDomainName.Length : 0, dns ? set( dns->DnsForestName.Buffer ) : "", dns ? dns->DnsForestName.Length : 0, dns ? set( dns->Sid ) : "" );
    return 0;
}
