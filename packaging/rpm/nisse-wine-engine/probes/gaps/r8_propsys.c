/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>
#include <propvarutil.h>

static BSTR sentinel;
static GUID test_guid = {0x12345678, 0x1234, 0x5678, {0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0}};
static WCHAR *wstrs[2] = {L"ab", L"cd"};
static unsigned char bytes4[] = {1, 20, 30, 4};

static ULONGLONG bits_f(float f)
{
    ULONGLONG u = 0;
    memcpy(&u, &f, sizeof f);
    return u;
}

static ULONGLONG bits_d(double d)
{
    ULONGLONG u;
    memcpy(&u, &d, sizeof d);
    return u;
}

/* The value union starts at byte 8 in both VARIANT and PROPVARIANT. */
static void print_out(VARTYPE vt, const void *v)
{
    const char *base = v;
    ULONGLONG bits = 0;

    memcpy(&bits, base + 8, 8);
    printf(" vt=%u", vt);
    switch (vt)
    {
    case VT_BSTR:
    case VT_LPWSTR:
    {
        const WCHAR *s = *(WCHAR **)(base + 8);

        if (s)
            printf(" s=\"%ls\"", s);
        else
            printf(" s=NULL");
        break;
    }
    case VT_EMPTY: case VT_NULL: case VT_I1: case VT_UI1: case VT_I2: case VT_UI2: case VT_I4: case VT_UI4:
    case VT_I8: case VT_UI8: case VT_R4: case VT_R8: case VT_BOOL: case VT_ERROR:
    case VT_DATE: case VT_CY:
        printf(" v=%I64x", bits);
        break;
    default:
        break;
    }
}

static void mkv(VARIANT *v, VARTYPE vt, ULONGLONG bits)
{
    memset(v, 0, sizeof *v);
    V_VT(v) = vt;
    memcpy((char *)v + 8, &bits, 8);
}

static void mkp(PROPVARIANT *p, VARTYPE vt, ULONGLONG bits)
{
    memset(p, 0, sizeof *p);
    p->vt = vt;
    memcpy((char *)p + 8, &bits, 8);
}

static void mk_lpwstr(PROPVARIANT *p, const WCHAR *s)
{
    memset(p, 0, sizeof *p);
    p->vt = VT_LPWSTR;
    p->pwszVal = (WCHAR *)s;
}

static void mk_lpstr(PROPVARIANT *p, const char *s)
{
    memset(p, 0, sizeof *p);
    p->vt = VT_LPSTR;
    p->pszVal = (char *)s;
}

static void v2pv(const char *in, VARIANT *v)
{
    PROPVARIANT out;
    HRESULT hr;

    memset(&out, 0, sizeof out);
    out.vt = VT_I4;          /* preset: a failure may leave this behind */
    out.lVal = 0x4242;
    hr = VariantToPropVariant(v, &out);
    printf("VariantToPropVariant %s: %08lx:", in, hr);
    print_out(out.vt, &out);
    printf("\n");
    if (hr == S_OK)
        PropVariantClear(&out);
}

static void pv2v(const char *in, PROPVARIANT *p)
{
    VARIANT out;
    HRESULT hr;

    memset(&out, 0, sizeof out);
    V_VT(&out) = VT_I4;      /* preset: a failure may leave this behind */
    V_I4(&out) = 0x4242;
    hr = PropVariantToVariant(p, &out);
    printf("PropVariantToVariant %s: %08lx:", in, hr);
    print_out(V_VT(&out), &out);
    printf("\n");
    if (hr == S_OK)
        VariantClear(&out);
}

static void bstr_row(const char *in, PROPVARIANT *p)
{
    BSTR b = sentinel;
    HRESULT hr = PropVariantToBSTR(p, &b);

    printf("PropVariantToBSTR %s: %08lx: ", in, hr);
    if (b == sentinel)
        printf("unchanged");
    else if (!b)
        printf("NULL");
    else if (hr == S_OK)
        printf("\"%ls\" len=%u", b, SysStringLen(b));
    else
        printf("other");
    printf("\n");
    if (hr == S_OK && b && b != sentinel)
        SysFreeString(b);
}

static void chg(const char *in, PROPVARIANT *src, const char *target, VARTYPE vt, ULONG flags,
        const char *preset, VARTYPE pvt, ULONGLONG pbits)
{
    PROPVARIANT dst;
    HRESULT hr;

    mkp(&dst, pvt, pbits);
    hr = PropVariantChangeType(&dst, src, flags, vt);
    printf("ChangeType %s to %s preset %s flags %lu: %08lx:", in, target, preset, flags, hr);
    print_out(dst.vt, &dst);
    printf("\n");
    if (hr == S_OK)
        PropVariantClear(&dst);
}

/* Table 1: PropVariantToBSTR by source type. */
static void table_bstr(void)
{
    PROPVARIANT p;
    volatile double zero = 0.0;
    double nan = zero / zero;
    double negzero = -zero;

    mkp(&p, VT_EMPTY, 0);                      bstr_row("EMPTY", &p);
    mkp(&p, VT_NULL, 0);                       bstr_row("NULL", &p);
    mkp(&p, VT_I4, (ULONGLONG)(LONGLONG)-789); bstr_row("I4 -789", &p);
    mkp(&p, VT_BOOL, 0xffff);                  bstr_row("BOOL -1", &p);
    mkp(&p, VT_BOOL, 2);                       bstr_row("BOOL 2", &p);
    mkp(&p, VT_R4, bits_f(0.1f));              bstr_row("R4 0.1", &p);
    mkp(&p, VT_R4, bits_f(0.125f));            bstr_row("R4 0.125", &p);
    mkp(&p, VT_R8, bits_d(0.456));             bstr_row("R8 0.456", &p);
    mkp(&p, VT_R8, bits_d(0.1));               bstr_row("R8 0.1", &p);
    mkp(&p, VT_R8, bits_d(1.0 / 3.0));         bstr_row("R8 1/3", &p);
    mkp(&p, VT_R8, bits_d(1e-5));              bstr_row("R8 1e-5", &p);
    mkp(&p, VT_R8, bits_d(123456789.123));     bstr_row("R8 123456789.123", &p);
    mkp(&p, VT_R8, bits_d(1e20));              bstr_row("R8 1e20", &p);
    mkp(&p, VT_R8, bits_d(2.0 / 3.0));         bstr_row("R8 2/3", &p);
    mkp(&p, VT_R8, bits_d(100.0 / 7.0));       bstr_row("R8 100/7", &p);
    mkp(&p, VT_R8, bits_d(nan));               bstr_row("R8 NaN", &p);
    mkp(&p, VT_DATE, bits_d(123.123));         bstr_row("DATE 123.123", &p);
    mkp(&p, VT_DATE, bits_d(-1.5));            bstr_row("DATE -1.5", &p);
    mkp(&p, VT_DATE, bits_d(-0.5));            bstr_row("DATE -0.5", &p);
    mkp(&p, VT_DATE, bits_d(-1.0));            bstr_row("DATE -1.0", &p);
    mkp(&p, VT_FILETIME, 0xdead | ((ULONGLONG)0xbeef << 32)); bstr_row("FILETIME dead/beef", &p);
    mkp(&p, VT_CLSID, (ULONGLONG)(ULONG_PTR)&test_guid);     bstr_row("CLSID test_guid", &p);
    p.vt = VT_LPWSTR;
    p.pwszVal = L"topic";                      bstr_row("LPWSTR topic", &p);
    mkp(&p, VT_BSTR, (ULONGLONG)(ULONG_PTR)SysAllocString(L"test"));
    bstr_row("BSTR test", &p);
    SysFreeString(p.bstrVal);
    memset(&p, 0, sizeof p);
    p.vt = VT_VECTOR | VT_I1;
    p.caub.cElems = 4;
    p.caub.pElems = bytes4;                    bstr_row("VECTOR|I1 4 items", &p);
    p.caub.cElems = 0;                         bstr_row("VECTOR|I1 0 items", &p);
    memset(&p, 0, sizeof p);
    p.vt = VT_VECTOR | VT_LPWSTR;
    p.calpwstr.cElems = 2;
    p.calpwstr.pElems = wstrs;                 bstr_row("VECTOR|LPWSTR 2 items", &p);
    mkp(&p, VT_ERROR, 5);                      bstr_row("ERROR 5", &p);
    mkp(&p, 0xdead, 0);                        bstr_row("vt 0xdead", &p);
}

/* Table 2a: VariantToPropVariant by VARIANT type. */
static void table_v2pv(void)
{
    VARIANT v;
    char buf[64] = {0};

    mkv(&v, VT_EMPTY, 0);                      v2pv("EMPTY", &v);
    mkv(&v, VT_NULL, 0);                       v2pv("NULL", &v);
    mkv(&v, VT_I1, 'X');                       v2pv("I1 X", &v);
    mkv(&v, VT_UI1, 0xcd);                     v2pv("UI1 cd", &v);
    mkv(&v, VT_I2, (ULONGLONG)(LONGLONG)-456); v2pv("I2 -456", &v);
    mkv(&v, VT_I4, (ULONGLONG)(LONGLONG)-789); v2pv("I4 -789", &v);
    mkv(&v, VT_UI4, 0xdeadbeef);               v2pv("UI4 deadbeef", &v);
    mkv(&v, VT_R8, bits_d(0.456));             v2pv("R8 0.456", &v);
    mkv(&v, VT_DATE, bits_d(123.5));           v2pv("DATE 123.5", &v);
    mkv(&v, VT_BOOL, 0xffff);                  v2pv("BOOL -1", &v);
    mkv(&v, VT_ERROR, 5);                      v2pv("ERROR 5", &v);
    mkv(&v, VT_BSTR, (ULONGLONG)(ULONG_PTR)SysAllocString(L"test"));
    v2pv("BSTR test", &v);
    VariantClear(&v);
    mkv(&v, VT_CLSID, (ULONGLONG)(ULONG_PTR)&test_guid); v2pv("CLSID", &v);
    mkv(&v, VT_FILETIME, 0);                   v2pv("FILETIME 0", &v);
    mkv(&v, VT_LPSTR, (ULONGLONG)(ULONG_PTR)"topic"); v2pv("LPSTR topic", &v);
    mkv(&v, VT_ILLEGAL, 0);                    v2pv("ILLEGAL", &v);
    mkv(&v, 0xdead, 0);                        v2pv("vt 0xdead", &v);
    mkv(&v, VT_BYREF | VT_I4, (ULONGLONG)(ULONG_PTR)&buf[0]);
    v2pv("BYREF|I4 zero buf", &v);
    mkv(&v, VT_ARRAY | VT_I4, 0);              v2pv("ARRAY|I4 null", &v);
    mkv(&v, 0x27, 0);                          v2pv("vt 0x27", &v);
    mkv(&v, 0x55, 0);                          v2pv("vt 0x55", &v);
    mkv(&v, VT_VECTOR | VT_I4, 0);             v2pv("VECTOR|I4 0 items", &v);
    mkv(&v, VT_DECIMAL, 0);                    v2pv("DECIMAL 0", &v);
    mkv(&v, 0x1027, 0);                        v2pv("vt 0x1027", &v);
    mkv(&v, 0x4027, 0);                        v2pv("vt 0x4027", &v);
}

/* Table 2b: PropVariantToVariant by PROPVARIANT type. */
static void table_pv2v(void)
{
    PROPVARIANT p;

    mkp(&p, VT_EMPTY, 0);                      pv2v("EMPTY", &p);
    mkp(&p, VT_NULL, 0);                       pv2v("NULL", &p);
    mkp(&p, VT_I2, (ULONGLONG)(LONGLONG)-456); pv2v("I2 -456", &p);
    mkp(&p, VT_I4, (ULONGLONG)(LONGLONG)-789); pv2v("I4 -789", &p);
    mkp(&p, VT_UI1, 0xcd);                     pv2v("UI1 cd", &p);
    mkp(&p, VT_UI8, 0xdeadbeefdeadbeefULL);    pv2v("UI8 deadbeef", &p);
    mkp(&p, VT_BOOL, 0xffff);                  pv2v("BOOL -1", &p);
    mkp(&p, VT_R4, bits_f(0.125f));            pv2v("R4 0.125", &p);
    mkp(&p, VT_R8, bits_d(0.456));             pv2v("R8 0.456", &p);
    mkp(&p, VT_DATE, bits_d(123.5));           pv2v("DATE 123.5", &p);
    mkp(&p, VT_BSTR, (ULONGLONG)(ULONG_PTR)SysAllocString(L"test"));
    pv2v("BSTR test", &p);
    PropVariantClear(&p);
    mk_lpwstr(&p, L"topic");                   pv2v("LPWSTR topic", &p);
    mk_lpstr(&p, "topic");                     pv2v("LPSTR topic", &p);
    mkp(&p, VT_CLSID, (ULONGLONG)(ULONG_PTR)&test_guid); pv2v("CLSID", &p);
    mkp(&p, VT_FILETIME, 0xdead | ((ULONGLONG)0xbeef << 32)); pv2v("FILETIME dead/beef", &p);
    mkp(&p, VT_BLOB, 0);                       pv2v("BLOB 0", &p);
    mkp(&p, VT_ILLEGAL, 0xffff);              pv2v("ILLEGAL", &p);
    mkp(&p, 0xdead, 0);                        pv2v("vt 0xdead", &p);
    mkp(&p, VT_VECTOR | VT_I4, 0);             pv2v("VECTOR|I4 0 items", &p);
    mkp(&p, 0x27, 0);                          pv2v("vt 0x27", &p);
    mkp(&p, 0x55, 0);                          pv2v("vt 0x55", &p);
    mkp(&p, VT_DECIMAL, 0);                    pv2v("DECIMAL 0", &p);
    mkp(&p, VT_ARRAY | VT_I4, 0);              pv2v("ARRAY|I4 null", &p);
    mkp(&p, 0x1027, 0);                        pv2v("vt 0x1027", &p);
    mkp(&p, 0x2027, 0);                        pv2v("vt 0x2027", &p);
    mkp(&p, 0x8027, 0);                        pv2v("vt 0x8027", &p);
    mkp(&p, 0x4027, 0);                        pv2v("vt 0x4027", &p);
}

/* Table 3a: PropVariantChangeType failures and what dest holds after them. */
static void table_chg(void)
{
    PROPVARIANT s;

    mk_lpwstr(&s, L"abc");
    chg("LPWSTR abc", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mk_lpwstr(&s, L"");
    chg("LPWSTR empty", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mk_lpwstr(&s, L" 12");
    chg("LPWSTR sp12", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mk_lpwstr(&s, L"12 ");
    chg("LPWSTR 12sp", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mk_lpwstr(&s, L"12");
    chg("LPWSTR 12", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mk_lpwstr(&s, L"-1");
    chg("LPWSTR -1", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mk_lpwstr(&s, L"4294967296");
    chg("LPWSTR 2^32", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mkp(&s, VT_I4, (ULONGLONG)(LONGLONG)-1);
    chg("I4 -1", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mkp(&s, VT_R8, bits_d(1e30));
    chg("R8 1e30", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mkp(&s, VT_BOOL, 0xffff);
    chg("BOOL -1", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mkp(&s, VT_CLSID, (ULONGLONG)(ULONG_PTR)&test_guid);
    chg("CLSID", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mk_lpwstr(&s, L"abc");
    chg("LPWSTR abc", &s, "UI4", VT_UI4, 0, "EMPTY", VT_EMPTY, 0);
    chg("LPWSTR abc", &s, "UI4", VT_UI4, 0, "I4 7777", VT_I4, 0x7777);
    chg("LPWSTR abc", &s, "UI4", VT_UI4, 0, "R8 2.5", VT_R8, bits_d(2.5));
    mk_lpwstr(&s, L"70000");
    chg("LPWSTR 70000", &s, "UI2", VT_UI2, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mk_lpwstr(&s, L"true");
    chg("LPWSTR true", &s, "BOOL", VT_BOOL, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    chg("LPWSTR true", &s, "BOOL", VT_BOOL, PVCHF_ALPHABOOL, "UI2 ffbb", VT_UI2, 0xffbb);
    mk_lpwstr(&s, L"0x10");
    chg("LPWSTR 0x10", &s, "UI4", VT_UI4, PVCHF_NOHEXSTRING, "UI2 ffbb", VT_UI2, 0xffbb);
    chg("LPWSTR 0x10", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mk_lpwstr(&s, L"4294967295");
    chg("LPWSTR 2^32-1", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mkp(&s, VT_R8, bits_d(2.5));
    chg("R8 2.5", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mkp(&s, VT_R8, bits_d(3.9));
    chg("R8 3.9", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mkp(&s, VT_R8, bits_d(1.5));
    chg("R8 1.5", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
    mkp(&s, VT_R8, bits_d(0.5));
    chg("R8 0.5", &s, "UI4", VT_UI4, 0, "UI2 ffbb", VT_UI2, 0xffbb);
}

/* Table 3b: the sister functions on the same failing inputs. */
static void sister_row(const char *fn, const char *in, PROPVARIANT *p, int which)
{
    HRESULT hr = S_OK;
    ULONG u32 = 0x5555;
    LONG i32 = 0x5555;
    USHORT u16 = 0x5555;
    BOOL bo = 0x5555;

    switch (which)
    {
    case 0: hr = PropVariantToUInt32(p, &u32); break;
    case 1: hr = PropVariantToInt32(p, &i32); break;
    case 2: hr = PropVariantToUInt16(p, &u16); break;
    default: hr = PropVariantToBoolean(p, &bo); break;
    }
    printf("%s %s: %08lx: out=", fn, in, hr);
    switch (which)
    {
    case 0: printf("%lu\n", u32); break;
    case 1: printf("%ld\n", i32); break;
    case 2: printf("%u\n", u16); break;
    default: printf("%d\n", bo); break;
    }
}

static void table_sisters(void)
{
    PROPVARIANT s;

    mk_lpwstr(&s, L"abc");   sister_row("UInt32", "LPWSTR abc", &s, 0);
    mk_lpwstr(&s, L"12");    sister_row("UInt32", "LPWSTR 12", &s, 0);
    mk_lpwstr(&s, L"-1");    sister_row("UInt32", "LPWSTR -1", &s, 0);
    mk_lpwstr(&s, L"4294967296"); sister_row("UInt32", "LPWSTR 2^32", &s, 0);
    mkp(&s, VT_R8, bits_d(1e30)); sister_row("UInt32", "R8 1e30", &s, 0);
    mk_lpwstr(&s, L"abc");   sister_row("Int32", "LPWSTR abc", &s, 1);
    mk_lpwstr(&s, L"4294967296"); sister_row("Int32", "LPWSTR 2^32", &s, 1);
    mk_lpwstr(&s, L"70000"); sister_row("UInt16", "LPWSTR 70000", &s, 2);
    mk_lpwstr(&s, L"abc");   sister_row("UInt16", "LPWSTR abc", &s, 2);
    mkp(&s, VT_I4, 70000);   sister_row("UInt16", "I4 70000", &s, 2);
    mk_lpwstr(&s, L"abc");   sister_row("Boolean", "LPWSTR abc", &s, 3);
    mk_lpwstr(&s, L"2");     sister_row("Boolean", "LPWSTR 2", &s, 3);
    mkp(&s, VT_I4, 2);       sister_row("Boolean", "I4 2", &s, 3);
    mk_lpwstr(&s, L"abc");
    printf("UInt32WithDefault LPWSTR abc default 99: out=%lu\n",
            (unsigned long)PropVariantToUInt32WithDefault(&s, 99));
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    sentinel = SysAllocString(L"sentinel");
    printf("T1 PropVariantToBSTR\n");
    table_bstr();
    printf("T2a VariantToPropVariant\n");
    table_v2pv();
    printf("T2b PropVariantToVariant\n");
    table_pv2v();
    printf("T3a PropVariantChangeType\n");
    table_chg();
    printf("T3b sisters\n");
    table_sisters();
    SysFreeString(sentinel);
    return 0;
}
