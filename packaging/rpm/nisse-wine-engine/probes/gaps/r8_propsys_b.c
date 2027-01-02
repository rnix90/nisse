/* SPDX-License-Identifier: LGPL-2.1-or-later */

#pragma GCC diagnostic ignored "-Wformat"
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>
#include <propvarutil.h>

static WCHAR *wstrs[2] = {L"ab", L"cd"};
static WCHAR *wnull[2] = {L"x", NULL};
static BSTR bstrs[2];
static LONGLONG i8s[2] = {-5, 7000000000LL};
static VARIANT_BOOL bools[2] = {-1, 0};
static double r8s[2] = {1.5, 0.25};
static FILETIME fts[1];
static unsigned char nb[64];
static LONG iv = 42;

static ULONGLONG bits_d(double d)
{
    ULONGLONG u;
    memcpy(&u, &d, sizeof u);
    return u;
}

/* The value union starts at byte 8 in both VARIANT and PROPVARIANT. */
static ULONGLONG get8(const void *v)
{
    ULONGLONG u;

    memcpy(&u, (const char *)v + 8, sizeof u);
    return u;
}

static void set8(void *v, ULONGLONG u)
{
    memcpy((char *)v + 8, &u, sizeof u);
}

static void mkv(VARIANT *v, VARTYPE vt, ULONGLONG bits)
{
    memset(v, 0, sizeof *v);
    V_VT(v) = vt;
    set8(v, bits);
}

static void mkp(PROPVARIANT *p, VARTYPE vt, ULONGLONG bits)
{
    memset(p, 0, sizeof *p);
    p->vt = vt;
    set8(p, bits);
}

static void mk_lpwstr(PROPVARIANT *p, const WCHAR *s)
{
    memset(p, 0, sizeof *p);
    p->vt = VT_LPWSTR;
    p->pwszVal = (WCHAR *)s;
}

/* One ChangeType: the destination starts as VT_I4 with a known 8-byte pattern. */
static void chg_row(const char *name, PROPVARIANT *src, VARTYPE vt, ULONG flags)
{
    PROPVARIANT dst;
    HRESULT hr;

    memset(&dst, 0, sizeof dst);
    dst.vt = VT_I4;
    set8(&dst, 0x1122334455667788ULL);
    hr = PropVariantChangeType(&dst, src, flags, vt);
    printf("ChangeType %s to %u flags %lu: %08lx vt=%u bits=%I64x\n", name, (unsigned)vt, flags,
           hr, (unsigned)dst.vt, get8(&dst));
    if (SUCCEEDED(hr))
        PropVariantClear(&dst);
}

/* Part 1: overflow and sign rules of PropVariantChangeType. */
static void part_change(void)
{
    PROPVARIANT s;

    mkp(&s, VT_I4, 300);                        chg_row("I4 300", &s, VT_UI1, 0);
    mkp(&s, VT_I4, 300);                        chg_row("I4 300", &s, VT_I1, 0);
    mkp(&s, VT_I4, (ULONGLONG)(LONGLONG)-129);  chg_row("I4 -129", &s, VT_I1, 0);
    mkp(&s, VT_I4, 70000);                      chg_row("I4 70000", &s, VT_I2, 0);
    mkp(&s, VT_I4, (ULONGLONG)(LONGLONG)-1);    chg_row("I4 -1", &s, VT_UI8, 0);
    mkp(&s, VT_I8, (ULONGLONG)(LONGLONG)-1);    chg_row("I8 -1", &s, VT_UI2, 0);
    mkp(&s, VT_R8, bits_d(1e30));               chg_row("R8 1e30", &s, VT_I8, 0);
    mkp(&s, VT_R8, bits_d(-1e30));              chg_row("R8 -1e30", &s, VT_UI2, 0);
    mk_lpwstr(&s, L"300");                      chg_row("LPWSTR 300", &s, VT_I1, 0);
    mk_lpwstr(&s, L"-1");                       chg_row("LPWSTR -1", &s, VT_UI1, 0);
    mk_lpwstr(&s, L"-1");                       chg_row("LPWSTR -1", &s, VT_I1, 0);
    mkp(&s, VT_BOOL, 0xffff);                   chg_row("BOOL -1", &s, VT_UI1, 0);
    mkp(&s, VT_BOOL, 0xffff);                   chg_row("BOOL -1", &s, VT_I8, 0);
    mkp(&s, VT_BOOL, 0xffff);                   chg_row("BOOL -1", &s, VT_UI8, 0);
    mkp(&s, VT_BOOL, 0xffff);                   chg_row("BOOL -1", &s, VT_I2, 0);
    mkp(&s, VT_I4, 5);                          chg_row("I4 5", &s, VT_BOOL, 0);
    mk_lpwstr(&s, L"yes");                      chg_row("LPWSTR yes", &s, VT_BOOL, 0);
    mk_lpwstr(&s, L"yes");                      chg_row("LPWSTR yes", &s, VT_BOOL, PVCHF_LOCALBOOL);
    mk_lpwstr(&s, L"TRUE");                     chg_row("LPWSTR TRUE", &s, VT_BOOL, PVCHF_ALPHABOOL);
    mk_lpwstr(&s, L"on");                       chg_row("LPWSTR on", &s, VT_BOOL, 0);
    mk_lpwstr(&s, L"2");                        chg_row("LPWSTR 2", &s, VT_BOOL, 0);
    mk_lpwstr(&s, L"-1");                       chg_row("LPWSTR -1", &s, VT_BOOL, 0);
}

/* Part 2: what a failed integer getter leaves in its result. */
static void part_ret(void)
{
    PROPVARIANT p, q;
    SHORT s;
    LONG l;
    ULONG ul;
    LONGLONG ll;
    HRESULT hr;

    mk_lpwstr(&p, L"abc");
    s = 0x1234;
    hr = PropVariantToInt16(&p, &s);
    printf("PropVariantToInt16 abc: %08lx ret=%d\n", hr, (int)s);
    l = 0x1234;
    hr = PropVariantToInt32(&p, &l);
    printf("PropVariantToInt32 abc: %08lx ret=%ld\n", hr, l);

    mk_lpwstr(&q, L"1099511627776");
    s = 0x1234;
    hr = PropVariantToInt16(&q, &s);
    printf("PropVariantToInt16 2^40: %08lx ret=%d\n", hr, (int)s);
    l = 0x1234;
    hr = PropVariantToInt32(&q, &l);
    printf("PropVariantToInt32 2^40: %08lx ret=%ld\n", hr, l);
    ul = 0x1234;
    hr = PropVariantToUInt32(&q, &ul);
    printf("PropVariantToUInt32 2^40: %08lx ret=%lu\n", hr, ul);
    ll = 0x1234;
    hr = PropVariantToInt64(&q, &ll);
    printf("PropVariantToInt64 2^40: %08lx ret=%I64d\n", hr, ll);
}

/* Part 3: VariantToPropVariant by type and flag bits, with the result type. */
static void part_v2pv(void)
{
    static const VARTYPE bases[] = {VT_EMPTY, VT_NULL, VT_I4, VT_I8, VT_INT, VT_VOID, VT_HRESULT,
                                    VT_RECORD, VT_CLSID, VT_LPSTR, VT_ILLEGAL};
    static const VARTYPE flags[] = {0, VT_BYREF, VT_ARRAY, VT_VECTOR};
    size_t f, b;

    for (f = 0; f < sizeof flags / sizeof flags[0]; f++)
    {
        printf("VariantToPropVariant flags %x:", flags[f]);
        for (b = 0; b < sizeof bases / sizeof bases[0]; b++)
        {
            VARIANT v;
            PROPVARIANT out;
            HRESULT hr;

            mkv(&v, bases[b] | flags[f], 0);
            memset(&out, 0, sizeof out);
            out.vt = VT_I4;
            hr = VariantToPropVariant(&v, &out);
            printf(" %x:%08lx/%u", bases[b] | flags[f], hr, (unsigned)out.vt);
            if (SUCCEEDED(hr))
                PropVariantClear(&out);
        }
        printf("\n");
    }
}

/* One PropVariantToVariant of a vector: the type, the count and the first element. */
static void vec_row(const char *name, PROPVARIANT *p)
{
    VARIANT v;
    HRESULT hr;

    memset(&v, 0, sizeof v);
    hr = PropVariantToVariant(p, &v);
    printf("PropVariantToVariant %s: %08lx vt=%u", name, hr, (unsigned)V_VT(&v));
    if (hr == S_OK && (V_VT(&v) & VT_ARRAY) && V_ARRAY(&v))
    {
        SAFEARRAY *sa = V_ARRAY(&v);
        LONG lb = 0, ub = -1;
        void *data = NULL;
        UINT es;

        SafeArrayGetLBound(sa, 1, &lb);
        SafeArrayGetUBound(sa, 1, &ub);
        es = SafeArrayGetElemsize(sa);
        printf(" dims=%u n=%ld", SafeArrayGetDim(sa), ub - lb + 1);
        if (ub >= lb && SUCCEEDED(SafeArrayAccessData(sa, &data)))
        {
            if ((V_VT(&v) & VT_TYPEMASK) == VT_BSTR)
                printf(" e0=\"%ls\"", *(BSTR *)data);
            else
            {
                ULONGLONG e0 = 0;

                memcpy(&e0, data, es <= sizeof e0 ? es : sizeof e0);
                printf(" e0=%I64x", e0);
            }
            SafeArrayUnaccessData(sa);
        }
    }
    printf("\n");
    VariantClear(&v);
}

static void pv_vec(const char *name, VARTYPE et, void *elems, ULONG count)
{
    PROPVARIANT p;

    memset(&p, 0, sizeof p);
    p.vt = VT_VECTOR | et;
    p.caub.cElems = count;
    p.caub.pElems = elems;
    vec_row(name, &p);
}

/* Part 4: PropVariantToVariant of each vector element type. */
static void part_vec(void)
{
    PROPVARIANT p;

    pv_vec("I1", VT_I1, nb, 2);
    pv_vec("UI1", VT_UI1, nb, 2);
    pv_vec("I2", VT_I2, nb, 2);
    pv_vec("UI2", VT_UI2, nb, 2);
    pv_vec("BOOL", VT_BOOL, bools, 2);
    pv_vec("I4", VT_I4, nb, 2);
    pv_vec("UI4", VT_UI4, nb, 2);
    pv_vec("R4", VT_R4, nb, 2);
    pv_vec("I8", VT_I8, i8s, 2);
    pv_vec("UI8", VT_UI8, nb, 2);
    pv_vec("R8", VT_R8, r8s, 2);
    pv_vec("DATE", VT_DATE, r8s, 2);
    pv_vec("FILETIME", VT_FILETIME, fts, 1);
    pv_vec("I4 count 0", VT_I4, nb, 0);

    memset(&p, 0, sizeof p);
    p.vt = VT_VECTOR | VT_LPWSTR;
    p.calpwstr.cElems = 2;
    p.calpwstr.pElems = wstrs;
    vec_row("LPWSTR", &p);

    memset(&p, 0, sizeof p);
    p.vt = VT_VECTOR | VT_BSTR;
    p.cabstr.cElems = 2;
    p.cabstr.pElems = bstrs;
    vec_row("BSTR", &p);
}

/* One PropVariantToStringAlloc: the text, or NULL. */
static void str_row(const char *name, PROPVARIANT *p)
{
    WCHAR *s = NULL;
    HRESULT hr;

    hr = PropVariantToStringAlloc(p, &s);
    printf("PropVariantToStringAlloc %s: %08lx", name, hr);
    if (!s)
        printf(" NULL");
    else
        printf(" \"%ls\"", s);
    printf("\n");
    if (s)
        CoTaskMemFree(s);
}

/* Part 5: PropVariantToStringAlloc of NULL strings, references and vectors. */
static void part_str(void)
{
    PROPVARIANT p;

    memset(&p, 0, sizeof p);
    p.vt = VT_BYREF | VT_I4;
    p.plVal = &iv;
    str_row("BYREF I4 42", &p);

    memset(&p, 0, sizeof p);
    p.vt = VT_VECTOR | VT_I8;
    p.caub.cElems = 2;
    p.caub.pElems = (BYTE *)i8s;
    str_row("VECTOR I8 -5 7e9", &p);

    memset(&p, 0, sizeof p);
    p.vt = VT_VECTOR | VT_BOOL;
    p.caub.cElems = 2;
    p.caub.pElems = (BYTE *)bools;
    str_row("VECTOR BOOL", &p);

    memset(&p, 0, sizeof p);
    p.vt = VT_VECTOR | VT_R8;
    p.caub.cElems = 2;
    p.caub.pElems = (BYTE *)r8s;
    str_row("VECTOR R8", &p);

    memset(&p, 0, sizeof p);
    p.vt = VT_VECTOR | VT_UI4;
    p.caub.cElems = 0;
    str_row("VECTOR UI4 0 items", &p);

    memset(&p, 0, sizeof p);
    p.vt = VT_VECTOR | VT_FILETIME;
    p.caub.cElems = 1;
    p.caub.pElems = (BYTE *)fts;
    str_row("VECTOR FILETIME 0", &p);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    bstrs[0] = SysAllocString(L"ab");
    bstrs[1] = SysAllocString(L"cd");
    memset(fts, 0, sizeof fts);
    memset(nb, 0, sizeof nb);
    nb[0] = 1;
    nb[1] = 200;
    nb[8] = 3;
    nb[9] = 4;

    part_ret();
    part_v2pv();
    part_vec();
    part_str();

    SysFreeString(bstrs[0]);
    SysFreeString(bstrs[1]);
    return 0;
}
