/* SPDX-License-Identifier: LGPL-2.1-or-later */

/*
 * Parameter checks and local lookups of iphlpapi: GetIpErrorString,
 * InitializeIpInterfaceEntry, GetIpNetEntry2, ResolveIpNetEntry2,
 * CreateIpForwardEntry2 and DeleteIpForwardEntry2. The test uses no network
 * and changes no route: the forward functions only get inputs that are
 * refused before anything is written.
 */

#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <ipexport.h>

typedef DWORD (WINAPI *fn_GetIpErrorString)(IP_STATUS, PWSTR, PDWORD);
typedef VOID (WINAPI *fn_InitializeIpInterfaceEntry)(PMIB_IPINTERFACE_ROW);
typedef DWORD (WINAPI *fn_GetIpNetEntry2)(PMIB_IPNET_ROW2);
typedef DWORD (WINAPI *fn_ResolveIpNetEntry2)(PMIB_IPNET_ROW2, const SOCKADDR_INET *);
typedef DWORD (WINAPI *fn_ForwardEntry2)(const MIB_IPFORWARD_ROW2 *);
typedef DWORD (WINAPI *fn_GetBestInterface)(DWORD, PDWORD);

/* Prints a return code with its name; unknown codes show the number only. */
static void put_ret(DWORD r)
{
    const char *name = "other";

    switch (r)
    {
    case 0: name = "NO_ERROR"; break;
    case 2: name = "ERROR_FILE_NOT_FOUND"; break;
    case 5: name = "ERROR_ACCESS_DENIED"; break;
    case 50: name = "ERROR_NOT_SUPPORTED"; break;
    case 67: name = "ERROR_BAD_NET_NAME"; break;
    case 87: name = "ERROR_INVALID_PARAMETER"; break;
    case 122: name = "ERROR_INSUFFICIENT_BUFFER"; break;
    case 1168: name = "ERROR_NOT_FOUND"; break;
    case 1231: name = "ERROR_NETWORK_UNREACHABLE"; break;
    case 5010: name = "ERROR_OBJECT_ALREADY_EXISTS"; break;
    }
    printf("%lu (%s)", (unsigned long)r, name);
}

/* Prints a wide string as ASCII, stopping at the terminating null. */
static void print_wide(const WCHAR *s)
{
    DWORD i;

    for (i = 0; i < 256 && s[i]; i++)
        putchar(s[i] < 128 ? (int)s[i] : '?');
}

/* Fills an IPv4 socket address. */
static void set_v4(SOCKADDR_INET *sa, unsigned char a, unsigned char b,
                   unsigned char c, unsigned char d)
{
    unsigned char *p;

    memset(sa, 0, sizeof(*sa));
    sa->si_family = AF_INET;
    sa->Ipv4.sin_family = AF_INET;
    p = (unsigned char *)&sa->Ipv4.sin_addr;
    p[0] = a;
    p[1] = b;
    p[2] = c;
    p[3] = d;
}

/* Fills the IPv6 loopback address ::1. */
static void set_v6_loopback(SOCKADDR_INET *sa)
{
    memset(sa, 0, sizeof(*sa));
    sa->Ipv6.sin6_family = AF_INET6;
    sa->Ipv6.sin6_addr.u.Byte[15] = 1;
}

/* Sets a LUID that no interface of this machine has. */
static void set_missing_luid(NET_LUID *luid)
{
    luid->Value = (ULONG64)0xABCDE << 24;
}

/* Returns the index of the interface that reaches 127.0.0.1, or 0. */
static DWORD get_loopback_index(fn_GetBestInterface gbi)
{
    DWORD idx = 0, dst;
    unsigned char a[4] = {127, 0, 0, 1};

    if (!gbi)
        return 0;
    memcpy(&dst, a, sizeof(dst));
    if (gbi(dst, &idx) != NO_ERROR)
        return 0;
    return idx;
}

/* Calls GetIpErrorString; returns the text length when it succeeds, else 0. */
static DWORD errstr_case(fn_GetIpErrorString f, const char *label,
                         IP_STATUS code, DWORD size_in)
{
    WCHAR buf[256];
    DWORD size = size_in, ret, i, past = 0, len = 0;

    for (i = 0; i < 256; i++)
        buf[i] = L'#';
    SetLastError(0xdeadbeef);
    ret = f(code, buf, &size);
    for (i = size_in + 1; i < 256; i++)
        if (buf[i] != L'#')
            past = 1;

    printf("GetIpErrorString: %s: code=%lu size_in=%lu -> ret=",
           label, (unsigned long)code, (unsigned long)size_in);
    put_ret(ret);
    printf(" size_out=%lu GetLastError=%lu",
           (unsigned long)size, (unsigned long)GetLastError());
    if (ret == NO_ERROR)
    {
        while (len < 256 && buf[len])
            len++;
        printf(" text=\"");
        print_wide(buf);
        printf("\"");
    }
    else
        printf(" buf_written=%s", buf[0] != L'#' ? "yes" : "no");
    printf(" past_capacity=%s\n", past ? "yes" : "no");

    return ret == NO_ERROR ? len : 0;
}

/* Prints the bytes of a member as hex, most significant byte of each group first. */
static void put_hex(const void *p, size_t n)
{
    const unsigned char *b = (const unsigned char *)p;
    size_t i;

    for (i = 0; i < n; i++)
        printf("%02x", (unsigned)b[n - 1 - i]);
}

/* Fills a MIB_IPINTERFACE_ROW with fill, calls the function, prints every named field. */
static void init_case(fn_InitializeIpInterfaceEntry f, unsigned char fill)
{
    MIB_IPINTERFACE_ROW row;
    size_t i;

    memset(&row, fill, sizeof(row));
    f(&row);
    printf("InitializeIpInterfaceEntry: fill=0x%02x -> Family=%u", fill, (unsigned)row.Family);
    printf(" MaxReassemblySize=%lu InterfaceIdentifier=%lu",
           (unsigned long)row.MaxReassemblySize, (unsigned long)row.InterfaceIdentifier);
    printf(" MinRtrAdvInterval=%lu MaxRtrAdvInterval=%lu",
           (unsigned long)row.MinRouterAdvertisementInterval,
           (unsigned long)row.MaxRouterAdvertisementInterval);
    printf(" AdvertisingEnabled=%u ForwardingEnabled=%u WeakHostSend=%u WeakHostReceive=%u",
           row.AdvertisingEnabled, row.ForwardingEnabled, row.WeakHostSend, row.WeakHostReceive);
    printf(" UseAutomaticMetric=%u UseNeighborUnreachabilityDetection=%u",
           row.UseAutomaticMetric, row.UseNeighborUnreachabilityDetection);
    printf(" ManagedAddressConfigurationSupported=%u OtherStatefulConfigurationSupported=%u",
           row.ManagedAddressConfigurationSupported, row.OtherStatefulConfigurationSupported);
    printf(" AdvertiseDefaultRoute=%u RouterDiscoveryBehavior=%ld",
           row.AdvertiseDefaultRoute, (long)row.RouterDiscoveryBehavior);
    printf(" DadTransmits=%lu BaseReachableTime=%lu RetransmitTime=%lu PathMtuDiscoveryTimeout=%lu",
           (unsigned long)row.DadTransmits, (unsigned long)row.BaseReachableTime,
           (unsigned long)row.RetransmitTime, (unsigned long)row.PathMtuDiscoveryTimeout);
    printf(" LinkLocalAddressBehavior=%ld LinkLocalAddressTimeout=%lu",
           (long)row.LinkLocalAddressBehavior, (unsigned long)row.LinkLocalAddressTimeout);
    printf(" ZoneIndices=");
    for (i = 0; i < sizeof(row.ZoneIndices) / sizeof(row.ZoneIndices[0]); i++)
        printf("%lu,", (unsigned long)row.ZoneIndices[i]);
    printf(" SitePrefixLength=%lu Metric=%lu NlMtu=%lu",
           (unsigned long)row.SitePrefixLength, (unsigned long)row.Metric,
           (unsigned long)row.NlMtu);
    printf(" Connected=%u SupportsWakeUpPatterns=%u SupportsNeighborDiscovery=%u SupportsRouterDiscovery=%u",
           row.Connected, row.SupportsWakeUpPatterns, row.SupportsNeighborDiscovery,
           row.SupportsRouterDiscovery);
    printf(" ReachableTime=%lu", (unsigned long)row.ReachableTime);
    printf(" TransmitOffload=0x");
    put_hex(&row.TransmitOffload, sizeof(row.TransmitOffload));
    printf(" ReceiveOffload=0x");
    put_hex(&row.ReceiveOffload, sizeof(row.ReceiveOffload));
    printf(" DisableDefaultRoutes=%u\n", row.DisableDefaultRoutes);
}

/* Calls GetIpNetEntry2 with row (NULL allowed) and reports the result. */
static void ipnet_get_case(fn_GetIpNetEntry2 f, const char *label,
                           MIB_IPNET_ROW2 *row)
{
    MIB_IPNET_ROW2 before;
    DWORD ret;

    if (row)
        memcpy(&before, row, sizeof(before));
    SetLastError(0xdeadbeef);
    ret = f(row);
    printf("GetIpNetEntry2: %s -> ret=", label);
    put_ret(ret);
    printf(" GetLastError=%lu", (unsigned long)GetLastError());
    if (row)
        printf(" row_changed=%s",
               memcmp(&before, row, sizeof(before)) ? "yes" : "no");
    printf("\n");
}

/* Calls ResolveIpNetEntry2 with row and optional source, and reports the result. */
static void ipres_case(fn_ResolveIpNetEntry2 f, const char *label,
                       MIB_IPNET_ROW2 *row, const SOCKADDR_INET *src)
{
    MIB_IPNET_ROW2 before;
    DWORD ret;

    if (row)
        memcpy(&before, row, sizeof(before));
    SetLastError(0xdeadbeef);
    ret = f(row, src);
    printf("ResolveIpNetEntry2: %s -> ret=", label);
    put_ret(ret);
    printf(" GetLastError=%lu", (unsigned long)GetLastError());
    if (row)
        printf(" row_changed=%s",
               memcmp(&before, row, sizeof(before)) ? "yes" : "no");
    if (row && ret == NO_ERROR)
        printf(" state=%d physical_address_length=%lu",
               (int)row->State, (unsigned long)row->PhysicalAddressLength);
    printf("\n");
}

/* Calls CreateIpForwardEntry2 or DeleteIpForwardEntry2 and reports the result. */
static void fwd_case(fn_ForwardEntry2 f, const char *name, const char *label,
                     const MIB_IPFORWARD_ROW2 *row)
{
    DWORD ret;

    SetLastError(0xdeadbeef);
    ret = f(row);
    printf("%s: %s -> ret=", name, label);
    put_ret(ret);
    printf(" GetLastError=%lu\n", (unsigned long)GetLastError());
}

/* Fills a forward row for 203.0.113.0/24 via 0.0.0.0 on the given interface index. */
static void fwd_make(MIB_IPFORWARD_ROW2 *r, DWORD index)
{
    memset(r, 0, sizeof(*r));
    set_v4(&r->DestinationPrefix.Prefix, 203, 0, 113, 0);
    r->DestinationPrefix.PrefixLength = 24;
    set_v4(&r->NextHop, 0, 0, 0, 0);
    r->InterfaceIndex = index;
}

/* The same list of forward-row cases for both route functions. */
static void fwd_cases(fn_ForwardEntry2 f, const char *name)
{
    MIB_IPFORWARD_ROW2 r;

    fwd_case(f, name, "NULL row", NULL);

    memset(&r, 0, sizeof(r));
    fwd_case(f, name, "all-zero row", &r);

    fwd_make(&r, 0);
    fwd_case(f, name, "valid prefix, interface index 0 and LUID 0", &r);

    fwd_make(&r, 99999);
    fwd_case(f, name, "valid prefix, interface index 99999", &r);

    fwd_make(&r, 99999);
    r.SitePrefixLength = 25;
    fwd_case(f, name, "SitePrefixLength 25 longer than prefix 24", &r);

    fwd_make(&r, 99999);
    r.PreferredLifetime = 20;
    r.ValidLifetime = 10;
    fwd_case(f, name, "PreferredLifetime 20 above ValidLifetime 10", &r);

    fwd_make(&r, 99999);
    r.DestinationPrefix.Prefix.si_family = AF_UNSPEC;
    fwd_case(f, name, "destination family unspecified", &r);

    fwd_make(&r, 99999);
    r.NextHop.si_family = AF_UNSPEC;
    fwd_case(f, name, "next hop family unspecified", &r);

    fwd_make(&r, 0);
    set_missing_luid(&r.InterfaceLuid);
    fwd_case(f, name, "valid prefix, missing LUID, index 0", &r);
}

int main(void)
{
    HMODULE mod;
    fn_GetIpErrorString gie;
    fn_InitializeIpInterfaceEntry iie;
    fn_GetIpNetEntry2 gin;
    fn_ResolveIpNetEntry2 rin;
    fn_ForwardEntry2 cfe, dfe;
    fn_GetBestInterface gbi;
    DWORD lo;

    mod = LoadLibraryA("iphlpapi.dll");
    if (!mod)
    {
        printf("iphlpapi.dll: missing\n");
        return 0;
    }

    gie = (fn_GetIpErrorString)GetProcAddress(mod, "GetIpErrorString");
    if (!gie) printf("GetIpErrorString: missing\n");
    iie = (fn_InitializeIpInterfaceEntry)GetProcAddress(mod, "InitializeIpInterfaceEntry");
    if (!iie) printf("InitializeIpInterfaceEntry: missing\n");
    gin = (fn_GetIpNetEntry2)GetProcAddress(mod, "GetIpNetEntry2");
    if (!gin) printf("GetIpNetEntry2: missing\n");
    rin = (fn_ResolveIpNetEntry2)GetProcAddress(mod, "ResolveIpNetEntry2");
    if (!rin) printf("ResolveIpNetEntry2: missing\n");
    cfe = (fn_ForwardEntry2)GetProcAddress(mod, "CreateIpForwardEntry2");
    if (!cfe) printf("CreateIpForwardEntry2: missing\n");
    dfe = (fn_ForwardEntry2)GetProcAddress(mod, "DeleteIpForwardEntry2");
    if (!dfe) printf("DeleteIpForwardEntry2: missing\n");
    gbi = (fn_GetBestInterface)GetProcAddress(mod, "GetBestInterface");

    lo = get_loopback_index(gbi);
    if (!lo)
        lo = 1;

    if (gie)
    {
        DWORD len;

        errstr_case(gie, "success, big buffer", IP_SUCCESS, 254);
        len = errstr_case(gie, "buf too small code, big buffer", IP_BUF_TOO_SMALL, 254);
        if (len)
        {
            errstr_case(gie, "exact fit", IP_BUF_TOO_SMALL, len);
            errstr_case(gie, "one character short", IP_BUF_TOO_SMALL, len - 1);
        }
        errstr_case(gie, "general failure, big buffer", IP_GENERAL_FAILURE, 254);
        errstr_case(gie, "dest net unreachable, big buffer", IP_DEST_NET_UNREACHABLE, 254);
        errstr_case(gie, "request timed out, big buffer", IP_REQ_TIMED_OUT, 254);
        errstr_case(gie, "unknown code 12345, big buffer", 12345, 254);
        errstr_case(gie, "general failure, size 0", IP_GENERAL_FAILURE, 0);
        errstr_case(gie, "general failure, size 1", IP_GENERAL_FAILURE, 1);
        errstr_case(gie, "success, size 0", IP_SUCCESS, 0);
    }

    if (iie)
    {
        init_case(iie, 0xAA);
        init_case(iie, 0x00);
        init_case(iie, 0xFF);
        init_case(iie, 0x01);
        init_case(iie, 0x7F);
    }

    if (gin)
    {
        MIB_IPNET_ROW2 r;

        ipnet_get_case(gin, "NULL row", NULL);

        memset(&r, 0, sizeof(r));
        ipnet_get_case(gin, "all-zero row", &r);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 10, 0, 0, 1);
        ipnet_get_case(gin, "10.0.0.1, index 0 and LUID 0", &r);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 127, 0, 0, 1);
        r.InterfaceIndex = lo;
        ipnet_get_case(gin, "127.0.0.1 on loopback index", &r);

        memset(&r, 0, sizeof(r));
        set_v6_loopback(&r.Address);
        r.InterfaceIndex = lo;
        ipnet_get_case(gin, "::1 on loopback index", &r);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 127, 0, 0, 1);
        r.InterfaceIndex = 99999;
        ipnet_get_case(gin, "127.0.0.1, interface index 99999", &r);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 10, 0, 0, 1);
        r.InterfaceIndex = 99999;
        ipnet_get_case(gin, "10.0.0.1, interface index 99999", &r);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 10, 0, 0, 1);
        r.InterfaceIndex = lo;
        ipnet_get_case(gin, "10.0.0.1 on loopback index", &r);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 127, 0, 0, 1);
        set_missing_luid(&r.InterfaceLuid);
        ipnet_get_case(gin, "127.0.0.1, missing LUID, index 0", &r);

        memset(&r, 0, sizeof(r));
        r.InterfaceIndex = lo;
        ipnet_get_case(gin, "family unspecified, zero address, loopback index", &r);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 0, 0, 0, 0);
        r.InterfaceIndex = lo;
        ipnet_get_case(gin, "0.0.0.0 on loopback index", &r);
    }

    if (rin)
    {
        MIB_IPNET_ROW2 r;
        SOCKADDR_INET src;

        ipres_case(rin, "NULL row, NULL source", NULL, NULL);

        memset(&r, 0, sizeof(r));
        r.InterfaceIndex = lo;
        ipres_case(rin, "family unspecified, zero address, loopback index", &r, NULL);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 127, 0, 0, 1);
        r.InterfaceIndex = lo;
        ipres_case(rin, "127.0.0.1 on loopback index", &r, NULL);

        memset(&r, 0, sizeof(r));
        set_v6_loopback(&r.Address);
        r.InterfaceIndex = lo;
        ipres_case(rin, "::1 on loopback index", &r, NULL);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 0, 0, 0, 0);
        r.InterfaceIndex = lo;
        ipres_case(rin, "0.0.0.0 on loopback index", &r, NULL);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 10, 0, 0, 1);
        ipres_case(rin, "10.0.0.1, index 0 and LUID 0", &r, NULL);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 10, 0, 0, 1);
        r.InterfaceIndex = 99999;
        ipres_case(rin, "10.0.0.1, interface index 99999", &r, NULL);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 127, 0, 0, 1);
        r.InterfaceIndex = 99999;
        ipres_case(rin, "127.0.0.1, interface index 99999", &r, NULL);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 10, 0, 0, 1);
        set_missing_luid(&r.InterfaceLuid);
        ipres_case(rin, "10.0.0.1, missing LUID, index 0", &r, NULL);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 127, 0, 0, 1);
        r.InterfaceIndex = lo;
        set_v4(&src, 127, 0, 0, 1);
        ipres_case(rin, "127.0.0.1 on loopback index, source 127.0.0.1", &r, &src);

        memset(&r, 0, sizeof(r));
        set_v4(&r.Address, 10, 0, 0, 1);
        r.InterfaceIndex = 99999;
        set_v4(&src, 10, 0, 0, 2);
        ipres_case(rin, "10.0.0.1, index 99999, source 10.0.0.2", &r, &src);
    }

    if (cfe)
        fwd_cases(cfe, "CreateIpForwardEntry2");
    if (dfe)
        fwd_cases(dfe, "DeleteIpForwardEntry2");

    return 0;
}
