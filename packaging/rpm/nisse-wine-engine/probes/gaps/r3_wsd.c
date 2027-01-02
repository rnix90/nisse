/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests wsdapi address, message parameter, configuration, fault, URI and XML context functions. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#define SENT ((void *)1)

/* Returns 1 when the function is left out of this run. */
static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

static const GUID IID_Unk = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID IID_WSDAddress = {0xb9574c6c, 0x12a6, 0x4f74, {0x93, 0xa1, 0x33, 0x18, 0xff, 0x60, 0x57, 0x59}};
static const GUID IID_WSDTransportAddress = {0x70d23498, 0x4ee6, 0x4340, {0xa3, 0xdf, 0xd8, 0x45, 0xd2, 0x23, 0x54, 0x67}};
static const GUID IID_WSDUdpAddress = {0x74d6124a, 0xa441, 0x4f78, {0xa1, 0xeb, 0x97, 0xa8, 0xd1, 0x99, 0x68, 0x93}};
static const GUID IID_WSDMessageParameters = {0x1fafe8a2, 0xe6fc, 0x4b80, {0xb6, 0xcf, 0xb7, 0xd4, 0x5c, 0x41, 0x6d, 0x7c}};
static const GUID IID_WSDUdpMessageParameters = {0x9934149f, 0x8f0c, 0x447b, {0xaa, 0x0b, 0x73, 0x12, 0x4b, 0x0c, 0xa7, 0xf0}};
static const GUID IID_WSDXMLContext = {0x75d8f3ee, 0x3e5a, 0x43b4, {0xa1, 0x5a, 0xbc, 0xf6, 0x88, 0x74, 0x60, 0xc0}};
static const GUID IID_Bogus = {0x12345678, 0x1234, 0x1234, {0x12, 0x34, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc}};
static const GUID Guid_test = {0x11111111, 0x2222, 0x3333, {0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb}};

typedef HRESULT (WINAPI *create_fn)(void **);
typedef HRESULT (WINAPI *cfg_set_fn)(DWORD, LPVOID, DWORD);
typedef HRESULT (WINAPI *cfg_get_fn)(DWORD, LPVOID, DWORD);
typedef HRESULT (WINAPI *fault_fn)(LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, void *, void **);
typedef HRESULT (WINAPI *fault_ex_fn)(void *, void *, void *, LPCWSTR, void **);
typedef HRESULT (WINAPI *uri_fn)(LPCWSTR, DWORD, LPWSTR *, DWORD *);
typedef void (WINAPI *free_fn)(void *);

/* Vtable method shapes used below. */
typedef HRESULT (WINAPI *m_none)(void *);
typedef HRESULT (WINAPI *m_ptr)(void *, void *);
typedef HRESULT (WINAPI *m_dw)(void *, DWORD);
typedef HRESULT (WINAPI *m_wstr)(void *, LPCWSTR);
typedef HRESULT (WINAPI *m_ser)(void *, LPWSTR, DWORD, BOOL);
typedef HRESULT (WINAPI *m_getstr)(void *, LPCWSTR *);
typedef HRESULT (WINAPI *m_getstrx)(void *, BOOL, LPCWSTR *);
typedef HRESULT (WINAPI *m_qi)(void *, const GUID *, void **);
typedef HRESULT (WINAPI *m_xns)(void *, LPCWSTR, LPCWSTR, void **);
typedef HRESULT (WINAPI *m_xnm)(void *, LPCWSTR, LPCWSTR, void **);
typedef HRESULT (WINAPI *m_xsetns)(void *, const void **, WORD, BYTE);
typedef HRESULT (WINAPI *m_xsettypes)(void *, const void **, DWORD, BYTE);
typedef HRESULT (WINAPI *m_ret)(void *, void *);
typedef ULONG (WINAPI *m_ref)(void *);

/* Same layout as WSDUdpRetransmitParams: five ULONG fields. */
typedef struct { ULONG f[5]; } RetParams;

/* Same layout as WSD_LOCALIZED_STRING and WSD_LOCALIZED_STRING_LIST. */
typedef struct { const WCHAR *lang; const WCHAR *str; } LocString;
typedef struct LocList { struct LocList *next; LocString *elem; } LocList;

static HMODULE hm;
static create_fn p_UdpAddr, p_HttpAddr, p_UdpMsg, p_HttpMsg, p_UdpTrans, p_HttpTrans, p_XmlCtx;
static cfg_set_fn p_CfgSet;
static cfg_get_fn p_CfgGet;
static fault_fn p_Fault;
static fault_ex_fn p_FaultEx;
static uri_fn p_UriEnc, p_UriDec;
static free_fn p_Free;

static void *vslot(void *o, int i) { return (*(void ***)o)[i]; }
#define VT(type, o, i) ((type)vslot((o), (i)))

/* HRESULT name for the codes this test meets; other codes in hex. */
static const char *hrs(HRESULT h)
{
    static char buf[16];
    unsigned long v = (unsigned long)h;
    if (v == 0) return "S_OK";
    if (v == 1) return "S_FALSE";
    if (v == 0x80004003UL) return "E_POINTER";
    if (v == 0x80070057UL) return "E_INVALIDARG";
    if (v == 0x8007000EUL) return "E_OUTOFMEMORY";
    if (v == 0x80004005UL) return "E_FAIL";
    if (v == 0x80004002UL) return "E_NOINTERFACE";
    if (v == 0x80004001UL) return "E_NOTIMPL";
    if (v == 0x8000FFFFUL) return "E_UNEXPECTED";
    sprintf(buf, "0x%08lX", v);
    return buf;
}

/* Output pointer state after a call: it was never written, NULL or set. */
static const char *outs(void *p)
{
    if (p == SENT) return "untouched";
    return p ? "set" : "NULL";
}

/* Print a wide string as ASCII text, escaping anything else. */
static void pw(const WCHAR *s)
{
    if (!s) { printf("NULL"); return; }
    printf("\"");
    for (; *s; s++) {
        if (*s >= 0x20 && *s < 0x7f) putchar((int)*s);
        else printf("\\x%04x", (unsigned)*s);
    }
    printf("\"");
}

static int wlen(const WCHAR *s)
{
    int n = 0;
    while (s[n]) n++;
    return n;
}

static int guid_zero(const GUID *g)
{
    const unsigned char *p = (const unsigned char *)g;
    unsigned i;
    for (i = 0; i < sizeof(GUID); i++) if (p[i]) return 0;
    return 1;
}

static ULONG obj_addref(void *o) { return VT(m_ref, o, 1)(o); }
static ULONG obj_release(void *o) { return VT(m_ref, o, 2)(o); }

static void qi_line(const char *fn, void *o, const GUID *iid, const char *name)
{
    void *out = SENT;
    HRESULT hr = VT(m_qi, o, 0)(o, iid, &out);
    printf("%s: QueryInterface %s -> %s, out %s\n", fn, name, hrs(hr), outs(out));
    if (hr == S_OK && out && out != SENT) obj_release(out);
}

static void *mk_udp(void)
{
    void *u = SENT;
    if (!p_UdpAddr) return NULL;
    if (p_UdpAddr(&u) != S_OK || !u || u == SENT) return NULL;
    return u;
}

/* ---------- IWSDXMLContext ---------- */

static void test_xml_context(void)
{
    const char *F = "WSDXMLCreateContext";
    void *ctx = SENT, *ns = SENT, *nm = SENT;
    HRESULT hr;
    static const WCHAR uri[] = L"urn:test";
    static const WCHAR uri2[] = L"urn:test2";
    static const WCHAR pre[] = L"t";
    static const WCHAR name1[] = L"Name1";
    static const WCHAR empty[] = L"";
    const void *dummy[2] = {NULL, NULL};

    if (!p_XmlCtx || skip(F)) return;
    hr = p_XmlCtx(NULL);
    printf("%s: NULL out -> %s\n", F, hrs(hr));
    hr = p_XmlCtx(&ctx);
    printf("%s: -> %s, out %s\n", F, hrs(hr), outs(ctx));
    if (hr != S_OK || !ctx || ctx == SENT) return;

    qi_line(F, ctx, &IID_Unk, "IUnknown");
    qi_line(F, ctx, &IID_WSDXMLContext, "IWSDXMLContext");
    qi_line(F, ctx, &IID_WSDAddress, "IWSDAddress");
    qi_line(F, ctx, &IID_Bogus, "bogus IID");
    printf("%s: AddRef -> %lu\n", F, (unsigned long)obj_addref(ctx));
    printf("%s: Release -> %lu\n", F, (unsigned long)obj_release(ctx));

    ns = SENT;
    hr = VT(m_xns, ctx, 3)(ctx, uri, pre, &ns);
    printf("%s: AddNamespace urn:test prefix t -> %s, out %s\n", F, hrs(hr), outs(ns));
    ns = SENT;
    hr = VT(m_xns, ctx, 3)(ctx, uri, pre, &ns);
    printf("%s: AddNamespace same uri again -> %s, out %s\n", F, hrs(hr), outs(ns));
    ns = SENT;
    hr = VT(m_xns, ctx, 3)(ctx, uri2, NULL, &ns);
    printf("%s: AddNamespace urn:test2 prefix NULL -> %s, out %s\n", F, hrs(hr), outs(ns));
    ns = SENT;
    hr = VT(m_xns, ctx, 3)(ctx, empty, pre, &ns);
    printf("%s: AddNamespace empty uri -> %s, out %s\n", F, hrs(hr), outs(ns));
    ns = SENT;
    hr = VT(m_xns, ctx, 3)(ctx, NULL, pre, &ns);
    printf("%s: AddNamespace NULL uri -> %s, out %s\n", F, hrs(hr), outs(ns));

    nm = SENT;
    hr = VT(m_xnm, ctx, 4)(ctx, uri, name1, &nm);
    printf("%s: AddNameToNamespace urn:test Name1 -> %s, out %s\n", F, hrs(hr), outs(nm));
    nm = SENT;
    hr = VT(m_xnm, ctx, 4)(ctx, uri, name1, &nm);
    printf("%s: AddNameToNamespace same name again -> %s, out %s\n", F, hrs(hr), outs(nm));
    nm = SENT;
    hr = VT(m_xnm, ctx, 4)(ctx, uri2, empty, &nm);
    printf("%s: AddNameToNamespace empty name -> %s, out %s\n", F, hrs(hr), outs(nm));
    nm = SENT;
    hr = VT(m_xnm, ctx, 4)(ctx, NULL, name1, &nm);
    printf("%s: AddNameToNamespace NULL uri -> %s, out %s\n", F, hrs(hr), outs(nm));
    nm = SENT;
    hr = VT(m_xnm, ctx, 4)(ctx, uri, NULL, &nm);
    printf("%s: AddNameToNamespace NULL name -> %s, out %s\n", F, hrs(hr), outs(nm));

    hr = VT(m_xsetns, ctx, 5)(ctx, NULL, 0, 0);
    printf("%s: SetNamespaces NULL list count 0 -> %s\n", F, hrs(hr));
    hr = VT(m_xsetns, ctx, 5)(ctx, dummy, 0, 0);
    printf("%s: SetNamespaces list count 0 -> %s\n", F, hrs(hr));
    hr = VT(m_xsettypes, ctx, 6)(ctx, NULL, 0, 0);
    printf("%s: SetTypes NULL list count 0 -> %s\n", F, hrs(hr));
    hr = VT(m_xsettypes, ctx, 6)(ctx, dummy, 0, 1);
    printf("%s: SetTypes list count 0 layer 1 -> %s\n", F, hrs(hr));

    printf("%s: final Release -> %lu\n", F, (unsigned long)obj_release(ctx));
}

/* ---------- IWSDUdpAddress ---------- */

static void test_udp_address(void)
{
    const char *F = "WSDCreateUdpAddress";
    void *u = SENT;
    HRESULT hr;
    WORD port = 0;
    LPCWSTR ts = NULL;
    DWORD ttl = 0;
    GUID al;
    SOCKADDR_STORAGE ss;
    struct sockaddr_in *sin;
    WORD pv[6] = {0, 1, 80, 3702, 5357, 65535};
    static const WCHAR *strs[] = {L"", L"192.168.1.10", L"fe80::1", L"host name", L"[::1]"};
    DWORD tv[7] = {0, 1, 2, 64, 255, 256, 0xFFFFFFFFu};
    DWORD mt;
    int i;
    WCHAR sbuf[64];

    if (!p_UdpAddr || skip(F)) return;
    hr = p_UdpAddr(NULL);
    printf("%s: NULL out -> %s\n", F, hrs(hr));
    hr = p_UdpAddr(&u);
    printf("%s: -> %s, out %s\n", F, hrs(hr), outs(u));
    if (hr != S_OK || !u || u == SENT) return;

    qi_line(F, u, &IID_Unk, "IUnknown");
    qi_line(F, u, &IID_WSDAddress, "IWSDAddress");
    qi_line(F, u, &IID_WSDTransportAddress, "IWSDTransportAddress");
    qi_line(F, u, &IID_WSDUdpAddress, "IWSDUdpAddress");
    qi_line(F, u, &IID_WSDMessageParameters, "IWSDMessageParameters");
    qi_line(F, u, &IID_WSDXMLContext, "IWSDXMLContext");
    qi_line(F, u, &IID_Bogus, "bogus IID");
    printf("%s: AddRef -> %lu\n", F, (unsigned long)obj_addref(u));
    printf("%s: Release -> %lu\n", F, (unsigned long)obj_release(u));

    /* Defaults */
    hr = VT(m_ptr, u, 5)(u, &port);
    printf("%s: GetPort default -> %s, port %u\n", F, hrs(hr), (unsigned)port);
    hr = VT(m_getstr, u, 7)(u, &ts);
    printf("%s: GetTransportAddress default -> %s, ", F, hrs(hr)); pw(ts); printf("\n");
    hr = VT(m_getstrx, u, 8)(u, TRUE, &ts);
    printf("%s: GetTransportAddressEx safe default -> %s, ", F, hrs(hr)); pw(ts); printf("\n");
    hr = VT(m_getstrx, u, 8)(u, FALSE, &ts);
    printf("%s: GetTransportAddressEx unsafe default -> %s, ", F, hrs(hr)); pw(ts); printf("\n");
    memset(&ss, 0, sizeof(ss));
    hr = VT(m_ptr, u, 11)(u, &ss);
    printf("%s: GetSockaddr default -> %s, family %d\n", F, hrs(hr), (int)ss.ss_family);
    hr = VT(m_none, u, 13)(u);
    printf("%s: GetExclusive default -> %s\n", F, hrs(hr));
    mt = 0xDEADu;
    hr = VT(m_ptr, u, 15)(u, &mt);
    printf("%s: GetMessageType default -> %s, value %lu\n", F, hrs(hr), (unsigned long)mt);
    hr = VT(m_ptr, u, 17)(u, &ttl);
    printf("%s: GetTTL default -> %s, ttl %lu\n", F, hrs(hr), (unsigned long)ttl);
    memset(&al, 0x5a, sizeof(al));
    hr = VT(m_ptr, u, 19)(u, &al);
    printf("%s: GetAlias default -> %s, alias %s\n", F, hrs(hr), guid_zero(&al) ? "zero" : "nonzero");

    /* Port: each value set and read back */
    for (i = 0; i < 6; i++) {
        printf("%s: SetPort %u -> ", F, (unsigned)pv[i]);
        hr = VT(m_dw, u, 6)(u, pv[i]);
        printf("%s", hrs(hr));
        hr = VT(m_ptr, u, 5)(u, &port);
        printf(", GetPort -> %s, port %u\n", hrs(hr), (unsigned)port);
    }

    /* Transport address strings */
    printf("%s: SetTransportAddress NULL -> ", F);
    hr = VT(m_wstr, u, 9)(u, NULL);
    printf("%s\n", hrs(hr));
    for (i = 0; i < 5; i++) {
        hr = VT(m_wstr, u, 9)(u, strs[i]);
        printf("%s: SetTransportAddress ", F);
        pw(strs[i]);
        printf(" -> %s", hrs(hr));
        hr = VT(m_getstr, u, 7)(u, &ts);
        printf(", GetTransportAddress -> %s, ", hrs(hr));
        pw(ts);
        printf("\n");
    }
    hr = VT(m_wstr, u, 9)(u, L"10.0.0.5%zz");
    hr = VT(m_getstrx, u, 8)(u, TRUE, &ts);
    printf("%s: GetTransportAddressEx safe after percent -> %s, ", F, hrs(hr)); pw(ts); printf("\n");
    hr = VT(m_getstrx, u, 8)(u, FALSE, &ts);
    printf("%s: GetTransportAddressEx unsafe after percent -> %s, ", F, hrs(hr)); pw(ts); printf("\n");

    /* Exclusive flag */
    hr = VT(m_dw, u, 12)(u, TRUE);
    printf("%s: SetExclusive TRUE -> %s", F, hrs(hr));
    hr = VT(m_none, u, 13)(u);
    printf(", GetExclusive -> %s\n", hrs(hr));
    hr = VT(m_dw, u, 12)(u, FALSE);
    printf("%s: SetExclusive FALSE -> %s", F, hrs(hr));
    hr = VT(m_none, u, 13)(u);
    printf(", GetExclusive -> %s\n", hrs(hr));

    /* Message type: every small value and an all-ones value */
    for (i = 0; i < 4; i++) {
        hr = VT(m_dw, u, 14)(u, (DWORD)i);
        printf("%s: SetMessageType %d -> %s", F, i, hrs(hr));
        mt = 0xDEADu;
        hr = VT(m_ptr, u, 15)(u, &mt);
        printf(", GetMessageType -> %s, value %lu\n", hrs(hr), (unsigned long)mt);
    }
    hr = VT(m_dw, u, 14)(u, 0xFFFFFFFFu);
    printf("%s: SetMessageType 0xFFFFFFFF -> %s\n", F, hrs(hr));

    /* TTL values */
    for (i = 0; i < 7; i++) {
        hr = VT(m_dw, u, 16)(u, tv[i]);
        printf("%s: SetTTL %lu -> %s", F, (unsigned long)tv[i], hrs(hr));
        ttl = 0xDEADu;
        hr = VT(m_ptr, u, 17)(u, &ttl);
        printf(", GetTTL -> %s, ttl %lu\n", hrs(hr), (unsigned long)ttl);
    }

    /* Alias */
    hr = VT(m_ptr, u, 18)(u, NULL);
    printf("%s: SetAlias NULL -> %s\n", F, hrs(hr));
    hr = VT(m_ptr, u, 18)(u, (void *)&Guid_test);
    printf("%s: SetAlias test guid -> %s", F, hrs(hr));
    memset(&al, 0, sizeof(al));
    hr = VT(m_ptr, u, 19)(u, &al);
    printf(", GetAlias -> %s, %s\n", hrs(hr), memcmp(&al, &Guid_test, sizeof(al)) ? "different" : "same as set");

    /* Sockaddr: IPv4 and IPv6 */
    hr = VT(m_ptr, u, 10)(u, NULL);
    printf("%s: SetSockaddr NULL -> %s\n", F, hrs(hr));
    memset(&ss, 0, sizeof(ss));
    sin = (struct sockaddr_in *)&ss;
    sin->sin_family = AF_INET;
    sin->sin_port = (USHORT)((3702 >> 8) | ((3702 & 0xff) << 8));
    sin->sin_addr.s_addr = 0x0100007Fu;
    hr = VT(m_ptr, u, 10)(u, &ss);
    printf("%s: SetSockaddr IPv4 127.0.0.1:3702 -> %s\n", F, hrs(hr));
    memset(&ss, 0, sizeof(ss));
    hr = VT(m_ptr, u, 11)(u, &ss);
    printf("%s: GetSockaddr -> %s, family %d", F, hrs(hr), (int)ss.ss_family);
    if (ss.ss_family == AF_INET) {
        unsigned char *a = (unsigned char *)&((struct sockaddr_in *)&ss)->sin_addr;
        unsigned char *pp = (unsigned char *)&((struct sockaddr_in *)&ss)->sin_port;
        printf(", port %u, address %u.%u.%u.%u", (unsigned)((pp[0] << 8) | pp[1]), a[0], a[1], a[2], a[3]);
    }
    printf("\n");
    memset(&ss, 0, sizeof(ss));
    ((struct sockaddr_in6 *)&ss)->sin6_family = AF_INET6;
    hr = VT(m_ptr, u, 10)(u, &ss);
    printf("%s: SetSockaddr IPv6 family only -> %s\n", F, hrs(hr));
    memset(&ss, 0, sizeof(ss));
    hr = VT(m_ptr, u, 11)(u, &ss);
    printf("%s: GetSockaddr after IPv6 -> %s, family %d\n", F, hrs(hr), (int)ss.ss_family);

    /* Serialize and Deserialize */
    memset(sbuf, 0, sizeof(sbuf));
    hr = VT(m_ser, u, 3)(u, sbuf, 64, FALSE);
    printf("%s: Serialize 64 unsafe -> %s, ", F, hrs(hr)); pw(sbuf); printf("\n");
    memset(sbuf, 0, sizeof(sbuf));
    hr = VT(m_ser, u, 3)(u, sbuf, 64, TRUE);
    printf("%s: Serialize 64 safe -> %s, ", F, hrs(hr)); pw(sbuf); printf("\n");
    memset(sbuf, 0, sizeof(sbuf));
    hr = VT(m_ser, u, 3)(u, sbuf, 1, FALSE);
    printf("%s: Serialize size 1 -> %s, ", F, hrs(hr)); pw(sbuf); printf("\n");
    memset(sbuf, 0, sizeof(sbuf));
    hr = VT(m_ser, u, 3)(u, sbuf, 0, FALSE);
    printf("%s: Serialize size 0 -> %s, ", F, hrs(hr)); pw(sbuf); printf("\n");
    hr = VT(m_ser, u, 3)(u, NULL, 0, FALSE);
    printf("%s: Serialize NULL buffer size 0 -> %s\n", F, hrs(hr));
    hr = VT(m_ptr, u, 4)(u, NULL);
    printf("%s: Deserialize NULL -> %s\n", F, hrs(hr));
    hr = VT(m_wstr, u, 4)(u, L"");
    printf("%s: Deserialize empty -> %s\n", F, hrs(hr));
    hr = VT(m_wstr, u, 4)(u, L"10.0.0.7");
    printf("%s: Deserialize 10.0.0.7 -> %s", F, hrs(hr));
    hr = VT(m_getstr, u, 7)(u, &ts);
    printf(", transport "); pw(ts);
    hr = VT(m_ptr, u, 5)(u, &port);
    printf(", port %u\n", (unsigned)port);

    printf("%s: final Release -> %lu\n", F, (unsigned long)obj_release(u));
}

/* ---------- IWSDHttpAddress (only the IWSDTransportAddress part, its IID is not used) ---------- */

static void test_http_address(void)
{
    const char *F = "WSDCreateHttpAddress";
    void *h = SENT;
    HRESULT hr;
    WORD port = 0;
    LPCWSTR ts = NULL;
    WCHAR sbuf[128];
    WORD pv[5] = {0, 80, 443, 5357, 65535};
    static const WCHAR *hv[] = {L"example.local", L"127.0.0.1", L"[fe80::1]"};
    static const WCHAR *dv[] = {L"http://127.0.0.1:5357/device", L"", L"10.0.0.9"};
    int i;

    if (!p_HttpAddr || skip(F)) return;
    hr = p_HttpAddr(NULL);
    printf("%s: NULL out -> %s\n", F, hrs(hr));
    hr = p_HttpAddr(&h);
    printf("%s: -> %s, out %s\n", F, hrs(hr), outs(h));
    if (hr != S_OK || !h || h == SENT) return;

    qi_line(F, h, &IID_Unk, "IUnknown");
    qi_line(F, h, &IID_WSDAddress, "IWSDAddress");
    qi_line(F, h, &IID_WSDTransportAddress, "IWSDTransportAddress");
    qi_line(F, h, &IID_WSDUdpAddress, "IWSDUdpAddress");
    qi_line(F, h, &IID_WSDMessageParameters, "IWSDMessageParameters");
    qi_line(F, h, &IID_Bogus, "bogus IID");
    printf("%s: AddRef -> %lu\n", F, (unsigned long)obj_addref(h));
    printf("%s: Release -> %lu\n", F, (unsigned long)obj_release(h));

    hr = VT(m_ptr, h, 5)(h, &port);
    printf("%s: GetPort default -> %s, port %u\n", F, hrs(hr), (unsigned)port);
    hr = VT(m_getstr, h, 7)(h, &ts);
    printf("%s: GetTransportAddress default -> %s, ", F, hrs(hr)); pw(ts); printf("\n");
    for (i = 0; i < 5; i++) {
        hr = VT(m_dw, h, 6)(h, pv[i]);
        printf("%s: SetPort %u -> %s", F, (unsigned)pv[i], hrs(hr));
        hr = VT(m_ptr, h, 5)(h, &port);
        printf(", GetPort -> %s, port %u\n", hrs(hr), (unsigned)port);
    }
    hr = VT(m_wstr, h, 9)(h, NULL);
    printf("%s: SetTransportAddress NULL -> %s\n", F, hrs(hr));
    for (i = 0; i < 3; i++) {
        hr = VT(m_wstr, h, 9)(h, hv[i]);
        printf("%s: SetTransportAddress ", F); pw(hv[i]);
        printf(" -> %s", hrs(hr));
        hr = VT(m_getstr, h, 7)(h, &ts);
        printf(", GetTransportAddress -> %s, ", hrs(hr)); pw(ts); printf("\n");
    }
    memset(sbuf, 0, sizeof(sbuf));
    hr = VT(m_ser, h, 3)(h, sbuf, 128, FALSE);
    printf("%s: Serialize 128 unsafe -> %s, ", F, hrs(hr)); pw(sbuf); printf("\n");
    memset(sbuf, 0, sizeof(sbuf));
    hr = VT(m_ser, h, 3)(h, sbuf, 128, TRUE);
    printf("%s: Serialize 128 safe -> %s, ", F, hrs(hr)); pw(sbuf); printf("\n");
    memset(sbuf, 0, sizeof(sbuf));
    hr = VT(m_ser, h, 3)(h, sbuf, 4, FALSE);
    printf("%s: Serialize size 4 -> %s, ", F, hrs(hr)); pw(sbuf); printf("\n");
    hr = VT(m_ptr, h, 4)(h, NULL);
    printf("%s: Deserialize NULL -> %s\n", F, hrs(hr));
    for (i = 0; i < 3; i++) {
        hr = VT(m_wstr, h, 4)(h, dv[i]);
        printf("%s: Deserialize ", F); pw(dv[i]);
        printf(" -> %s", hrs(hr));
        hr = VT(m_ptr, h, 5)(h, &port);
        printf(", GetPort -> %s, port %u", hrs(hr), (unsigned)port);
        hr = VT(m_getstr, h, 7)(h, &ts);
        printf(", GetTransportAddress -> %s, ", hrs(hr)); pw(ts); printf("\n");
    }

    printf("%s: final Release -> %lu\n", F, (unsigned long)obj_release(h));
}

/* ---------- IWSDUdpMessageParameters ---------- */

static void rp_roundtrip(void *m, const char *F, const char *label, const ULONG *vals)
{
    RetParams q, g;
    HRESULT hr, hr2;
    memcpy(q.f, vals, sizeof(q.f));
    hr = VT(m_ptr, m, 8)(m, &q);
    memset(&g, 0x77, sizeof(g));
    hr2 = VT(m_ptr, m, 9)(m, &g);
    printf("%s: %s -> set %s", F, label, hrs(hr));
    printf(", get %s, fields %lu %lu %lu %lu %lu\n", hrs(hr2),
           (unsigned long)g.f[0], (unsigned long)g.f[1], (unsigned long)g.f[2],
           (unsigned long)g.f[3], (unsigned long)g.f[4]);
}

static void test_udp_msg(void)
{
    const char *F = "WSDCreateUdpMessageParameters";
    void *m = SENT, *u = NULL, *u2 = NULL, *a = SENT;
    HRESULT hr, hr2;
    RetParams p;
    ULONG c;
    static const ULONG base[5] = {0, 1, 50, 250, 450};
    static const ULONG zeros[5] = {0, 0, 0, 0, 0};
    static const ULONG fives[5] = {5, 5, 5, 5, 5};
    static const ULONG minmax[5] = {0, 1, 500, 100, 50};
    static const ULONG maxed[5] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
    char label[64];
    ULONG v[5];
    int i;

    if (!p_UdpMsg || skip(F)) return;
    hr = p_UdpMsg(NULL);
    printf("%s: NULL out -> %s\n", F, hrs(hr));
    hr = p_UdpMsg(&m);
    printf("%s: -> %s, out %s\n", F, hrs(hr), outs(m));
    if (hr != S_OK || !m || m == SENT) return;

    qi_line(F, m, &IID_Unk, "IUnknown");
    qi_line(F, m, &IID_WSDMessageParameters, "IWSDMessageParameters");
    qi_line(F, m, &IID_WSDUdpMessageParameters, "IWSDUdpMessageParameters");
    qi_line(F, m, &IID_WSDUdpAddress, "IWSDUdpAddress");
    qi_line(F, m, &IID_WSDXMLContext, "IWSDXMLContext");
    qi_line(F, m, &IID_Bogus, "bogus IID");
    printf("%s: AddRef -> %lu\n", F, (unsigned long)obj_addref(m));
    printf("%s: Release -> %lu\n", F, (unsigned long)obj_release(m));

    memset(&p, 0, sizeof(p));
    hr = VT(m_ptr, m, 9)(m, &p);
    printf("%s: GetRetransmitParams default -> %s, fields %lu %lu %lu %lu %lu\n", F, hrs(hr),
           (unsigned long)p.f[0], (unsigned long)p.f[1], (unsigned long)p.f[2],
           (unsigned long)p.f[3], (unsigned long)p.f[4]);
    hr = VT(m_ptr, m, 8)(m, NULL);
    printf("%s: SetRetransmitParams NULL -> %s\n", F, hrs(hr));
    rp_roundtrip(m, F, "base 0 1 50 250 450", base);
    for (i = 0; i < 5; i++) {
        memcpy(v, base, sizeof(v));
        v[i] = 7777;
        sprintf(label, "base with field %d = 7777", i);
        rp_roundtrip(m, F, label, v);
    }
    rp_roundtrip(m, F, "all zero", zeros);
    rp_roundtrip(m, F, "all five", fives);
    rp_roundtrip(m, F, "min above max", minmax);
    rp_roundtrip(m, F, "all ones", maxed);

    a = SENT;
    hr = VT(m_ptr, m, 3)(m, &a);
    printf("%s: GetLocalAddress default -> %s, out %s\n", F, hrs(hr), outs(a));
    if (hr == S_OK && a && a != SENT) obj_release(a);
    a = SENT;
    hr = VT(m_ptr, m, 5)(m, &a);
    printf("%s: GetRemoteAddress default -> %s, out %s\n", F, hrs(hr), outs(a));
    if (hr == S_OK && a && a != SENT) obj_release(a);
    a = SENT;
    hr = VT(m_ptr, m, 7)(m, &a);
    printf("%s: GetLowerParameters default -> %s, out %s\n", F, hrs(hr), outs(a));
    if (hr == S_OK && a && a != SENT) obj_release(a);
    hr = VT(m_ptr, m, 4)(m, NULL);
    printf("%s: SetLocalAddress NULL -> %s\n", F, hrs(hr));
    hr = VT(m_ptr, m, 6)(m, NULL);
    printf("%s: SetRemoteAddress NULL -> %s\n", F, hrs(hr));

    u = mk_udp();
    u2 = mk_udp();
    if (u && u2) {
        hr = VT(m_ptr, m, 4)(m, u);
        printf("%s: SetLocalAddress udp -> %s", F, hrs(hr));
        a = SENT;
        hr2 = VT(m_ptr, m, 3)(m, &a);
        printf(", GetLocalAddress -> %s, out %s", hrs(hr2), outs(a));
        if (hr2 == S_OK && a && a != SENT) {
            printf(", same object %s", a == u ? "yes" : "no");
            obj_release(a);
        }
        printf("\n");
        c = obj_addref(u);
        printf("%s: local address refcount after set and AddRef -> %lu\n", F, (unsigned long)c);
        obj_release(u);
        c = obj_release(u);
        printf("%s: local address refcount after our two Releases -> %lu\n", F, (unsigned long)c);

        hr = VT(m_ptr, m, 6)(m, u2);
        printf("%s: SetRemoteAddress udp -> %s", F, hrs(hr));
        a = SENT;
        hr2 = VT(m_ptr, m, 5)(m, &a);
        printf(", GetRemoteAddress -> %s, out %s", hrs(hr2), outs(a));
        if (hr2 == S_OK && a && a != SENT) {
            printf(", same object %s", a == u2 ? "yes" : "no");
            obj_release(a);
        }
        printf("\n");
        c = obj_addref(u2);
        printf("%s: remote address refcount after set and AddRef -> %lu\n", F, (unsigned long)c);
        obj_release(u2);
        c = obj_release(u2);
        printf("%s: remote address refcount after our two Releases -> %lu\n", F, (unsigned long)c);
    }

    printf("%s: final Release -> %lu\n", F, (unsigned long)obj_release(m));
}

/* ---------- IWSDHttpMessageParameters (base IWSDMessageParameters part only) ---------- */

static void test_http_msg(void)
{
    const char *F = "WSDCreateHttpMessageParameters";
    void *m = SENT, *a = SENT, *u = NULL;
    HRESULT hr;

    if (!p_HttpMsg || skip(F)) return;
    hr = p_HttpMsg(NULL);
    printf("%s: NULL out -> %s\n", F, hrs(hr));
    hr = p_HttpMsg(&m);
    printf("%s: -> %s, out %s\n", F, hrs(hr), outs(m));
    if (hr != S_OK || !m || m == SENT) return;

    qi_line(F, m, &IID_Unk, "IUnknown");
    qi_line(F, m, &IID_WSDMessageParameters, "IWSDMessageParameters");
    qi_line(F, m, &IID_WSDUdpMessageParameters, "IWSDUdpMessageParameters");
    qi_line(F, m, &IID_WSDUdpAddress, "IWSDUdpAddress");
    qi_line(F, m, &IID_Bogus, "bogus IID");

    a = SENT;
    hr = VT(m_ptr, m, 3)(m, &a);
    printf("%s: GetLocalAddress default -> %s, out %s\n", F, hrs(hr), outs(a));
    if (hr == S_OK && a && a != SENT) obj_release(a);
    a = SENT;
    hr = VT(m_ptr, m, 5)(m, &a);
    printf("%s: GetRemoteAddress default -> %s, out %s\n", F, hrs(hr), outs(a));
    if (hr == S_OK && a && a != SENT) obj_release(a);
    a = SENT;
    hr = VT(m_ptr, m, 7)(m, &a);
    printf("%s: GetLowerParameters default -> %s, out %s\n", F, hrs(hr), outs(a));
    if (hr == S_OK && a && a != SENT) obj_release(a);
    hr = VT(m_ptr, m, 4)(m, NULL);
    printf("%s: SetLocalAddress NULL -> %s\n", F, hrs(hr));

    u = mk_udp();
    if (u) {
        hr = VT(m_ptr, m, 4)(m, u);
        printf("%s: SetLocalAddress udp -> %s", F, hrs(hr));
        a = SENT;
        hr = VT(m_ptr, m, 3)(m, &a);
        printf(", GetLocalAddress -> %s, out %s", hrs(hr), outs(a));
        if (hr == S_OK && a && a != SENT) {
            printf(", same object %s", a == u ? "yes" : "no");
            obj_release(a);
        }
        printf("\n");
        obj_release(u);
    }
    printf("%s: final Release -> %lu\n", F, (unsigned long)obj_release(m));
}

/* ---------- Transports: prototype not confirmed, output pointer only ---------- */

static void test_transport(const char *F, create_fn fn)
{
    void *t = SENT;
    HRESULT hr;
    if (!fn || skip(F)) return;
    hr = fn(NULL);
    printf("%s: NULL out -> %s\n", F, hrs(hr));
    hr = fn(&t);
    printf("%s: -> %s, out %s\n", F, hrs(hr), outs(t));
    if (hr == S_OK && t && t != SENT) {
        qi_line(F, t, &IID_Unk, "IUnknown");
        qi_line(F, t, &IID_Bogus, "bogus IID");
        printf("%s: Release -> %lu\n", F, (unsigned long)obj_release(t));
    }
}

/* ---------- Configuration options ---------- */

static void test_config(void)
{
    const char *F1 = "WSDSetConfigurationOption";
    const char *F2 = "WSDGetConfigurationOption";
    DWORD opt, v, out, cb;
    HRESULT hr;
    static const DWORD vals[] = {0, 1, 32767, 32768, 32769, 65536, 1048575, 1048576, 1048577, 0xFFFFFFFFu};
    static const DWORD cbs[] = {0, 1, 2, 3, 4, 5, 8};
    int i;

    if (p_CfgSet && !skip(F1)) {
        for (opt = 0; opt <= 0xFFFF; opt++) {
            v = 65536;
            hr = p_CfgSet(opt, &v, 4);
            if (hr != E_INVALIDARG)
                printf("%s: option %lu, value 65536, size 4 -> %s\n", F1, (unsigned long)opt, hrs(hr));
        }
        for (i = 0; i < (int)(sizeof(vals) / sizeof(vals[0])); i++) {
            v = vals[i];
            hr = p_CfgSet(1, &v, 4);
            printf("%s: option 1, value %lu, size 4 -> %s", F1, (unsigned long)vals[i], hrs(hr));
            if (p_CfgGet) {
                out = 0xAAAAAAAAu;
                hr = p_CfgGet(1, &out, 4);
                printf(", Get -> %s, value %lu\n", hrs(hr), (unsigned long)out);
            } else printf("\n");
        }
        for (i = 0; i < (int)(sizeof(cbs) / sizeof(cbs[0])); i++) {
            v = 40000;
            cb = cbs[i];
            hr = p_CfgSet(1, &v, cb);
            printf("%s: option 1, value 40000, size %lu -> %s\n", F1, (unsigned long)cb, hrs(hr));
        }
        v = 40000;
        hr = p_CfgSet(1, &v, 4);
        printf("%s: option 1, value 40000, size 4 (reset) -> %s\n", F1, hrs(hr));
        hr = p_CfgSet(1, NULL, 4);
        printf("%s: option 1, NULL value, size 4 -> %s\n", F1, hrs(hr));
        hr = p_CfgSet(1, &v, 0);
        printf("%s: option 1, value 40000, size 0 -> %s\n", F1, hrs(hr));
    }

    if (p_CfgGet && !skip(F2)) {
        for (opt = 0; opt <= 0xFFFF; opt++) {
            out = 0xAAAAAAAAu;
            hr = p_CfgGet(opt, &out, 4);
            if (hr == E_INVALIDARG) continue;
            /* Option 3 holds a value that differs between runs, so only its result is printed. */
            if (opt == 3) printf("%s: option 3, size 4 -> %s, value not shown\n", F2, hrs(hr));
            else printf("%s: option %lu, size 4 -> %s, value %lu\n", F2, (unsigned long)opt, hrs(hr), (unsigned long)out);
        }
        for (i = 0; i < (int)(sizeof(cbs) / sizeof(cbs[0])); i++) {
            out = 0xAAAAAAAAu;
            cb = cbs[i];
            hr = p_CfgGet(1, &out, cb);
            printf("%s: option 1, size %lu -> %s, out %s", F2, (unsigned long)cb, hrs(hr),
                   out == 0xAAAAAAAAu ? "untouched" : "written");
            if (out != 0xAAAAAAAAu) printf(", value %lu", (unsigned long)out);
            printf("\n");
        }
        hr = p_CfgGet(1, NULL, 4);
        printf("%s: option 1, NULL buffer, size 4 -> %s\n", F2, hrs(hr));
        hr = p_CfgGet(1, NULL, 0);
        printf("%s: option 1, NULL buffer, size 0 -> %s\n", F2, hrs(hr));
        hr = p_CfgGet(0x12345, &out, 4);
        printf("%s: option 0x12345, size 4 -> %s\n", F2, hrs(hr));
    }
}

/* ---------- SOAP faults ---------- */

static void fault_pattern(const char *F, void *f)
{
    void **fa = (void **)f;
    printf("%s: fields code %s, reason %s, node %s, role %s, detail %s\n", F,
           fa[0] ? "set" : "NULL", fa[1] ? "set" : "NULL", fa[2] ? "set" : "NULL",
           fa[3] ? "set" : "NULL", fa[4] ? "set" : "NULL");
}

static void test_fault(void)
{
    const char *F = "WSDGenerateFault";
    void *ctx = NULL, *f;
    HRESULT hr;
    static const WCHAR *codes[] = {L"VersionMismatch", L"MustUnderstand", L"DataEncodingUnknown",
                                   L"Sender", L"Receiver", L"NotAKnownCode", L""};
    int i;

    if (!p_Fault || skip(F)) return;
    if (p_XmlCtx && p_XmlCtx(&ctx) != S_OK) ctx = NULL;

    f = SENT;
    hr = p_Fault(L"Sender", L"Sub1", L"reason text", L"detail", ctx, &f);
    printf("%s: Sender/Sub1 -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) { fault_pattern(F, f); p_Free(f); }

    for (i = 0; i < (int)(sizeof(codes) / sizeof(codes[0])); i++) {
        f = SENT;
        hr = p_Fault(codes[i], L"", L"reason text", L"detail", ctx, &f);
        printf("%s: code ", F); pw(codes[i]);
        printf(" -> %s, out %s\n", hrs(hr), outs(f));
        if (hr == S_OK && f && f != SENT) p_Free(f);
    }

    f = SENT;
    hr = p_Fault(NULL, L"", L"reason text", L"detail", ctx, &f);
    printf("%s: code NULL -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) p_Free(f);
    f = SENT;
    hr = p_Fault(L"Sender", L"", NULL, L"detail", ctx, &f);
    printf("%s: reason NULL -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) p_Free(f);
    f = SENT;
    hr = p_Fault(L"Sender", L"", L"", L"detail", ctx, &f);
    printf("%s: reason empty -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) { fault_pattern(F, f); p_Free(f); }
    f = SENT;
    hr = p_Fault(L"Sender", L"", L"reason text", NULL, ctx, &f);
    printf("%s: detail NULL -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) { fault_pattern(F, f); p_Free(f); }
    f = SENT;
    hr = p_Fault(L"Sender", L"", L"reason text", L"", ctx, &f);
    printf("%s: detail empty -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) { p_Free(f); }
    f = SENT;
    hr = p_Fault(L"Sender", L"", L"reason text", L"detail", NULL, &f);
    printf("%s: context NULL -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) p_Free(f);
    hr = p_Fault(L"Sender", L"", L"reason text", L"detail", ctx, NULL);
    printf("%s: out pointer NULL -> %s\n", F, hrs(hr));

    if (ctx) obj_release(ctx);
}

static void test_fault_ex(void)
{
    const char *F = "WSDGenerateFaultEx";
    void *ctx = NULL, *nsp = NULL, *sender = NULL, *receiver = NULL, *vm = NULL, *mu = NULL, *due = NULL, *sub = NULL;
    void *names[6], *f;
    const char *labels[6] = {"VersionMismatch", "MustUnderstand", "DataEncodingUnknown", "Sender", "Receiver", "Sub1"};
    HRESULT hr;
    LocString ls = {L"en-US", L"reason text"};
    LocString ls2 = {L"fr-FR", L"raison"};
    LocList l1, l2;
    static const WCHAR soapns[] = L"http://www.w3.org/2003/05/soap-envelope";
    int i;

    if (!p_FaultEx || skip(F)) return;
    if (p_XmlCtx && p_XmlCtx(&ctx) != S_OK) ctx = NULL;
    if (!ctx) { printf("%s: no XML context\n", F); return; }

    VT(m_xns, ctx, 3)(ctx, soapns, L"s", &nsp);
    VT(m_xnm, ctx, 4)(ctx, soapns, L"Sender", &sender);
    VT(m_xnm, ctx, 4)(ctx, soapns, L"Receiver", &receiver);
    VT(m_xnm, ctx, 4)(ctx, soapns, L"VersionMismatch", &vm);
    VT(m_xnm, ctx, 4)(ctx, soapns, L"MustUnderstand", &mu);
    VT(m_xnm, ctx, 4)(ctx, soapns, L"DataEncodingUnknown", &due);
    VT(m_xnm, ctx, 4)(ctx, soapns, L"Sub1", &sub);
    names[0] = vm; names[1] = mu; names[2] = due; names[3] = sender; names[4] = receiver; names[5] = sub;

    l1.next = NULL; l1.elem = &ls;
    l2.next = NULL; l2.elem = &ls2;

    f = SENT;
    hr = p_FaultEx(sender, sub, &l1, L"detail", &f);
    printf("%s: Sender/Sub1 reason en-US -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) { fault_pattern(F, f); p_Free(f); }

    l1.next = &l2;
    f = SENT;
    hr = p_FaultEx(sender, sub, &l1, L"detail", &f);
    printf("%s: Sender/Sub1 two reasons -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) { fault_pattern(F, f); p_Free(f); }
    l1.next = NULL;

    for (i = 0; i < 6; i++) {
        f = SENT;
        hr = p_FaultEx(names[i], sub, &l1, L"detail", &f);
        printf("%s: code %s -> %s, out %s\n", F, labels[i], hrs(hr), outs(f));
        if (hr == S_OK && f && f != SENT) p_Free(f);
    }

    f = SENT;
    hr = p_FaultEx(sender, sub, &l1, NULL, &f);
    printf("%s: detail NULL -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) { fault_pattern(F, f); p_Free(f); }
    f = SENT;
    hr = p_FaultEx(sender, sub, &l1, L"", &f);
    printf("%s: detail empty -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) p_Free(f);
    f = SENT;
    hr = p_FaultEx(sender, sub, NULL, L"detail", &f);
    printf("%s: reasons NULL -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) p_Free(f);
    f = SENT;
    hr = p_FaultEx(NULL, sub, &l1, L"detail", &f);
    printf("%s: code NULL -> %s, out %s\n", F, hrs(hr), outs(f));
    if (hr == S_OK && f && f != SENT) p_Free(f);
    hr = p_FaultEx(sender, sub, &l1, L"detail", NULL);
    printf("%s: out pointer NULL -> %s\n", F, hrs(hr));

    if (ctx) obj_release(ctx);
}

/* ---------- URI encode and decode ---------- */

static void uri_case(uri_fn fn, const char *name, const char *label, const WCHAR *src, DWORD cch, int want_cch)
{
    WCHAR *out = (WCHAR *)SENT;
    DWORD cc = 0xAAAAAAAAu;
    HRESULT hr = fn(src, cch, &out, want_cch ? &cc : NULL);
    printf("%s: %s -> %s", name, label, hrs(hr));
    if (hr == S_OK && out && out != (WCHAR *)SENT) {
        printf(", out "); pw(out);
        if (want_cch) printf(", cchOut %lu", (unsigned long)cc);
        p_Free(out);
    } else {
        printf(", out %s", outs(out));
        if (want_cch) printf(", cchOut %s", cc == 0xAAAAAAAAu ? "untouched" : "written");
    }
    printf("\n");
}

/* Writes the RFC 2396 %XX form of a code point in UTF-8 (uppercase hex). */
static void exp_utf8(unsigned c, char *out)
{
    unsigned char b[3];
    int n, i;
    char *p = out;
    if (c < 0x800) { b[0] = (unsigned char)(0xC0 | (c >> 6)); b[1] = (unsigned char)(0x80 | (c & 0x3F)); n = 2; }
    else { b[0] = (unsigned char)(0xE0 | (c >> 12)); b[1] = (unsigned char)(0x80 | ((c >> 6) & 0x3F)); b[2] = (unsigned char)(0x80 | (c & 0x3F)); n = 3; }
    for (i = 0; i < n; i++) { sprintf(p, "%%%02X", b[i]); p += 3; }
    *p = 0;
}

static void test_uri_encode(void)
{
    const char *F = "WSDUriEncode";
    static const WCHAR a3[] = L"abc";
    static const WCHAR sp[] = L" ";
    static const WCHAR ab[] = L"a b";
    static const WCHAR pct[] = L"%";
    static const WCHAR reserved[] = L"a/b?c=d&e#f;g:h@i+j,k$l";
    static const WCHAR eacute[] = L"\x00e9";
    static const WCHAR euro[] = L"\x20ac";
    static const WCHAR lone[] = L"\xd800";
    static const WCHAR pair[] = L"\xd83d\xde00";
    WCHAR *big;
    WCHAR *out;
    DWORD cc;
    HRESULT hr;
    unsigned c;
    int i, matches = 0, mismatches = 0;
    unsigned long surr_s_ok = 0, surr_other = 0;
    char exp[16];

    if (!p_UriEnc || skip(F)) return;
    uri_case(p_UriEnc, F, "abc cch 3", a3, 3, 1);
    uri_case(p_UriEnc, F, "abc cch 2", a3, 2, 1);
    uri_case(p_UriEnc, F, "abc cch 0", a3, 0, 1);
    uri_case(p_UriEnc, F, "NULL source cch 3", NULL, 3, 1);
    uri_case(p_UriEnc, F, "abc cch 3 without cchOut", a3, 3, 0);
    uri_case(p_UriEnc, F, "space cch 1", sp, 1, 1);
    uri_case(p_UriEnc, F, "a b cch 3", ab, 3, 1);
    uri_case(p_UriEnc, F, "a b cch 1", ab, 1, 1);
    uri_case(p_UriEnc, F, "percent cch 1", pct, 1, 1);
    uri_case(p_UriEnc, F, "reserved set", reserved, (DWORD)wlen(reserved), 1);
    uri_case(p_UriEnc, F, "e-acute U+00E9", eacute, 1, 1);
    uri_case(p_UriEnc, F, "euro U+20AC", euro, 1, 1);
    uri_case(p_UriEnc, F, "lone surrogate U+D800", lone, 1, 1);
    uri_case(p_UriEnc, F, "surrogate pair U+1F600", pair, 2, 1);

    big = malloc(8200 * sizeof(WCHAR));
    for (i = 0; i < 8200; i++) big[i] = L'a';
    big[8200 - 1] = 0;
    uri_case(p_UriEnc, F, "8192 chars", big, 8192, 1);
    uri_case(p_UriEnc, F, "8193 chars", big, 8193, 1);
    free(big);

    hr = p_UriEnc(a3, 3, NULL, NULL);
    printf("%s: destOut NULL -> %s\n", F, hrs(hr));

    /* ASCII: print only characters whose output is not the character itself */
    for (c = 1; c < 128; c++) {
        WCHAR s[2];
        s[0] = (WCHAR)c;
        s[1] = 0;
        out = (WCHAR *)SENT;
        cc = 0;
        hr = p_UriEnc(s, 1, &out, &cc);
        if (hr != S_OK || !out || out == (WCHAR *)SENT || wlen(out) != 1 || out[0] != (WCHAR)c) {
            printf("%s: char 0x%02X -> %s, out ", F, c, hrs(hr));
            if (hr == S_OK && out && out != (WCHAR *)SENT) pw(out);
            else printf("%s", outs(out));
            printf(", cchOut %lu\n", (unsigned long)cc);
        }
        if (hr == S_OK && out && out != (WCHAR *)SENT) p_Free(out);
    }

    /* Non-ASCII: compare each code point with its UTF-8 %XX form */
    for (c = 0x80; c <= 0xFFFF; c++) {
        WCHAR s[2];
        if (c >= 0xD800 && c <= 0xDFFF) {
            WCHAR t[2];
            t[0] = (WCHAR)c; t[1] = 0;
            out = (WCHAR *)SENT; cc = 0;
            hr = p_UriEnc(t, 1, &out, &cc);
            if (hr == S_OK) surr_s_ok++; else surr_other++;
            if (hr == S_OK && out && out != (WCHAR *)SENT) p_Free(out);
            continue;
        }
        s[0] = (WCHAR)c; s[1] = 0;
        out = (WCHAR *)SENT; cc = 0;
        hr = p_UriEnc(s, 1, &out, &cc);
        exp_utf8(c, exp);
        {
            int ok = 0;
            if (hr == S_OK && out && out != (WCHAR *)SENT && (int)wlen(out) == (int)strlen(exp)) {
                int k;
                ok = 1;
                for (k = 0; exp[k]; k++) if (out[k] != (WCHAR)exp[k]) { ok = 0; break; }
            }
            if (ok) matches++;
            else {
                mismatches++;
                if (mismatches <= 40) {
                    printf("%s: U+%04X -> %s, out ", F, c, hrs(hr));
                    if (hr == S_OK && out && out != (WCHAR *)SENT) pw(out);
                    else printf("%s", outs(out));
                    printf(", expected UTF-8 %s\n", exp);
                }
            }
        }
        if (hr == S_OK && out && out != (WCHAR *)SENT) p_Free(out);
    }
    printf("%s: U+0080..U+FFFF (not surrogates) matching UTF-8 %%XX: %d, other: %d\n", F, matches, mismatches);
    printf("%s: U+D800..U+DFFF single surrogates: S_OK %lu, other codes %lu\n", F, surr_s_ok, surr_other);
}

static void test_uri_decode(void)
{
    const char *F = "WSDUriDecode";
    static const WCHAR s20[] = L"%20";
    static const WCHAR s4142[] = L"%41%42";
    static const WCHAR abc[] = L"abc";
    static const WCHAR bad[] = L"%zz";
    static const WCHAR lone[] = L"%";
    static const WCHAR short2[] = L"%4";
    static const WCHAR c3a9[] = L"%C3%A9";
    static const WCHAR c3a9l[] = L"%c3%a9";
    static const WCHAR e282ac[] = L"%E2%82%AC";
    static const WCHAR f09f9880[] = L"%F0%9F%98%80";
    static const WCHAR ff[] = L"%FF";
    static const WCHAR c3[] = L"%C3";
    static const WCHAR empty[] = L"";
    WCHAR *out;
    DWORD cc;
    HRESULT hr;
    int b, k;
    char tmp[8];
    WCHAR src[4];

    if (!p_UriDec || skip(F)) return;
    uri_case(p_UriDec, F, "%20 cch 3", s20, 3, 1);
    uri_case(p_UriDec, F, "%41%42 cch 6", s4142, 6, 1);
    uri_case(p_UriDec, F, "abc cch 3", abc, 3, 1);
    uri_case(p_UriDec, F, "abc cch 2", abc, 2, 1);
    uri_case(p_UriDec, F, "%zz cch 3", bad, 3, 1);
    uri_case(p_UriDec, F, "% cch 1", lone, 1, 1);
    uri_case(p_UriDec, F, "%4 cch 2", short2, 2, 1);
    uri_case(p_UriDec, F, "%C3%A9 cch 6", c3a9, 6, 1);
    uri_case(p_UriDec, F, "%c3%a9 lowercase cch 6", c3a9l, 6, 1);
    uri_case(p_UriDec, F, "%E2%82%AC cch 9", e282ac, 9, 1);
    uri_case(p_UriDec, F, "%F0%9F%98%80 cch 12", f09f9880, 12, 1);
    uri_case(p_UriDec, F, "%FF cch 3", ff, 3, 1);
    uri_case(p_UriDec, F, "%C3 cch 3", c3, 3, 1);
    uri_case(p_UriDec, F, "empty cch 1", empty, 1, 1);
    uri_case(p_UriDec, F, "abc cch 0", abc, 0, 1);
    uri_case(p_UriDec, F, "NULL source cch 3", NULL, 3, 1);
    uri_case(p_UriDec, F, "%41 without cchOut", s4142, 3, 0);

    hr = p_UriDec(s20, 3, NULL, NULL);
    printf("%s: destOut NULL -> %s\n", F, hrs(hr));

    /* Every %XX byte: print unless ASCII decodes to itself */
    for (b = 0; b < 256; b++) {
        sprintf(tmp, "%%%02X", b);
        for (k = 0; k < 3; k++) src[k] = (WCHAR)tmp[k];
        src[3] = 0;
        out = (WCHAR *)SENT;
        cc = 0;
        hr = p_UriDec(src, 3, &out, &cc);
        if (b >= 0x80 || hr != S_OK || !out || out == (WCHAR *)SENT || wlen(out) != 1 || out[0] != (WCHAR)b) {
            printf("%s: %s -> %s, out ", F, tmp, hrs(hr));
            if (hr == S_OK && out && out != (WCHAR *)SENT) pw(out);
            else printf("%s", outs(out));
            printf(", cchOut %lu\n", (unsigned long)cc);
        }
        if (hr == S_OK && out && out != (WCHAR *)SENT) p_Free(out);
    }
}

/* ---------- Entry ---------- */

static void load_functions(void)
{
    hm = LoadLibraryA("wsdapi.dll");
    if (!hm) { printf("wsdapi.dll: missing\n"); return; }
#define LOADFN(var, type, name) do { var = (type)GetProcAddress(hm, name); if (!var) printf("%s: missing\n", name); } while (0)
    LOADFN(p_UdpAddr, create_fn, "WSDCreateUdpAddress");
    LOADFN(p_HttpAddr, create_fn, "WSDCreateHttpAddress");
    LOADFN(p_UdpMsg, create_fn, "WSDCreateUdpMessageParameters");
    LOADFN(p_HttpMsg, create_fn, "WSDCreateHttpMessageParameters");
    LOADFN(p_UdpTrans, create_fn, "WSDCreateUdpTransport");
    LOADFN(p_HttpTrans, create_fn, "WSDCreateHttpTransport");
    LOADFN(p_XmlCtx, create_fn, "WSDXMLCreateContext");
    LOADFN(p_CfgSet, cfg_set_fn, "WSDSetConfigurationOption");
    LOADFN(p_CfgGet, cfg_get_fn, "WSDGetConfigurationOption");
    LOADFN(p_Fault, fault_fn, "WSDGenerateFault");
    LOADFN(p_FaultEx, fault_ex_fn, "WSDGenerateFaultEx");
    LOADFN(p_UriEnc, uri_fn, "WSDUriEncode");
    LOADFN(p_UriDec, uri_fn, "WSDUriDecode");
    LOADFN(p_Free, free_fn, "WSDFreeLinkedMemory");
#undef LOADFN
}

int main(void)
{
    WSADATA wsa;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) { printf("WSAStartup: failed\n"); return 1; }
    load_functions();
    test_xml_context();
    test_udp_address();
    test_http_address();
    test_udp_msg();
    test_http_msg();
    test_transport("WSDCreateUdpTransport", p_UdpTrans);
    test_config();
    test_fault();
    test_fault_ex();
    test_uri_encode();
    test_uri_decode();
    WSACleanup();
    return 0;
}
