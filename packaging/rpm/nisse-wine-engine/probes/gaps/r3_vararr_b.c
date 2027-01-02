/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Second look at the propsys element, array, STRRET and FILETIME helpers: lower bounds, two dimensions,
 * element types the first test did not try, and edge inputs. */
#include <windows.h>
#include <stdio.h>
#include <string.h>

typedef unsigned short VARTYPE;
typedef short VARIANT_BOOL;
typedef WCHAR *BSTR;
typedef struct tagSAFEARRAY SAFEARRAY;

#define VT_EMPTY 0
#define VT_I2 2
#define VT_I4 3
#define VT_R4 4
#define VT_R8 5
#define VT_CY 6
#define VT_DATE 7
#define VT_BSTR 8
#define VT_ERROR 10
#define VT_BOOL 11
#define VT_I1 16
#define VT_UI1 17
#define VT_UI2 18
#define VT_UI4 19
#define VT_INT 22
#define VT_UINT 23
#define VT_LPWSTR 31
#define VT_VECTOR 0x1000
#define VT_ARRAY 0x2000

#ifdef _WIN64
#define VPAD 16
#else
#define VPAD 8
#endif

/* Same layout for VARIANT and PROPVARIANT: 8-byte header, then the union. */
typedef struct tagV {
    VARTYPE vt;
    WORD r1, r2, r3;
    union {
        VARIANT_BOOL boolVal;
        SHORT iVal;
        LONG lVal;
        ULONG ulVal;
        double dblVal;
        BSTR bstrVal;
        SAFEARRAY *parray;
        WCHAR *pwszVal;
        struct { ULONG cElems; void *pElems; } ca;
        unsigned char pad[VPAD];
    } u;
} V;

typedef struct {
    UINT uType;
    union { WCHAR *pOleStr; UINT uOffset; char cStr[260]; } u;
} STRRET_T;

/* Loaded at run time, with the signatures of the Windows headers. */
typedef HRESULT (WINAPI *ELEM_FN)(const V *, ULONG, V *);
typedef HRESULT (WINAPI *GET_FN)(const V *, ULONG, void *);
typedef HRESULT (WINAPI *TOARR_FN)(const V *, void *, ULONG, ULONG *);
typedef HRESULT (WINAPI *TOALLOC_FN)(const V *, void **, ULONG *);
typedef HRESULT (WINAPI *BARR_FN)(const BOOL *, ULONG, V *);
typedef HRESULT (WINAPI *FT1_FN)(const FILETIME *, V *);
typedef HRESULT (WINAPI *FTA_FN)(const FILETIME *, ULONG, V *);
typedef HRESULT (WINAPI *STRRET_FN)(STRRET_T *, const void *, V *);
typedef HRESULT (WINAPI *PVVEC_FN)(const V *, V *);

static const unsigned char pidl_buf[] = {2, 0, 'h', 'e', 'l', 'l', 'o', '.', 't', 'x', 't', 0};

/* Prints bytes as hex pairs. */
static void hexb(const unsigned char *p, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i++) printf("%02x", p[i]);
}

static void p64(unsigned long long v)
{
    printf("%08x%08x", (unsigned)(v >> 32), (unsigned)v);
}

static unsigned long long dbits(double d)
{
    unsigned long long u;
    memcpy(&u, &d, 8);
    return u;
}

/* Size in bytes of one element of type t. */
static unsigned esz(VARTYPE t)
{
    switch (t & 0xfff) {
    case VT_I1: case VT_UI1: return 1;
    case VT_BOOL: case VT_I2: case VT_UI2: return 2;
    case VT_I4: case VT_UI4: case VT_R4: case VT_ERROR: case VT_INT: case VT_UINT: return 4;
    case VT_BSTR: case VT_LPWSTR: return sizeof(void *);
    default: return 8;
    }
}

static void pstr(const WCHAR *s)
{
    if (!s) { printf("null"); return; }
    printf("\"");
    for (; *s; s++) printf("%c", (*s >= 32 && *s < 127) ? (char)*s : '?');
    printf("\"");
}

/* Prints a VARIANT or PROPVARIANT that is not a safe array: its type, then its value or vector elements. */
static void show(const V *v)
{
    unsigned i, n, es;

    printf(" vt=%04x", v->vt);
    if (!(v->vt & VT_VECTOR)) {
        if (v->vt == VT_BSTR || v->vt == VT_LPWSTR) {
            printf(" ");
            pstr(v->u.pwszVal);
        } else {
            printf(" val=");
            hexb(v->u.pad, esz(v->vt));
        }
        return;
    }
    n = v->u.ca.cElems;
    es = esz(v->vt);
    printf(" count=%u", n);
    for (i = 0; i < n; i++) {
        printf(" ");
        if (v->vt == (VT_VECTOR | VT_BSTR) || v->vt == (VT_VECTOR | VT_LPWSTR))
            pstr(((WCHAR * const *)v->u.ca.pElems)[i]);
        else
            hexb((const unsigned char *)v->u.ca.pElems + i * es, es);
    }
}

/* Creates a safe array of n elements of et, with lower bound lb, and copies vals into it. */
static SAFEARRAY *mk(VARTYPE et, ULONG n, LONG lb, const void *vals)
{
    SAFEARRAY *sa = SafeArrayCreateVector(et, lb, n);
    void *data = NULL;

    if (!sa)
        return NULL;
    if (SUCCEEDED(SafeArrayAccessData(sa, &data))) {
        memcpy(data, vals, n * esz(et));
        SafeArrayUnaccessData(sa);
    }
    return sa;
}

/* Element reads of a VT_ARRAY variant: the element, then Int32 and the To* readers with crg 4. */
static void run_shape(const char *label, SAFEARRAY *sa, VARTYPE et, ELEM_FN elem, GET_FN get,
                      TOARR_FN to, TOALLOC_FN toalloc)
{
    V in;
    unsigned j;

    memset(&in, 0, sizeof in);
    in.vt = VT_ARRAY | et;
    in.u.parray = sa;
    for (j = 0; j < 3; j++) {
        V out;
        unsigned char buf[8];
        HRESULT hr;

        memset(&out, 0xab, sizeof out);
        hr = elem(&in, j, &out);
        printf("elem %s idx=%u hr=%08x", label, j, (unsigned)hr);
        if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
        printf("\n");
        memset(buf, 0xab, sizeof buf);
        hr = get(&in, j, buf);
        printf("get %s idx=%u hr=%08x ret=", label, j, (unsigned)hr);
        hexb(buf, 4);
        printf("\n");
    }
    {
        LONG out[4];
        ULONG cnt = 0x55555555u;
        HRESULT hr;

        memset(out, 0x5a, sizeof out);
        hr = to(&in, out, 4, &cnt);
        printf("to %s hr=%08x cnt=%08x vals", label, (unsigned)hr, (unsigned)cnt);
        for (j = 0; j < 4; j++) printf(" %08x", (unsigned)out[j]);
        printf("\n");
    }
    {
        LONG *p = NULL;
        ULONG cnt = 0x55555555u;
        HRESULT hr = toalloc(&in, (void **)&p, &cnt);

        printf("alloc %s hr=%08x cnt=%08x p=%s", label, (unsigned)hr, (unsigned)cnt, p ? "set" : "null");
        if (SUCCEEDED(hr) && p)
            for (j = 0; j < cnt; j++) printf(" %08x", (unsigned)p[j]);
        printf("\n");
    }
}

/* Vector element reads: I1, UI1, R4, CY and ERROR vectors, which the first test did not try. */
static void run_vec_elem(ELEM_FN fn)
{
    static const unsigned char i1[2] = {0x81, 0x7f};
    static const float r4[2] = {1.5f, -2.25f};
    static const LONGLONG cy[2] = {10000, -20000};
    static const ULONG err[2] = {0x80004005u, 7};
    static const VARTYPE ets[] = {VT_I1, VT_UI1, VT_R4, VT_CY, VT_ERROR};
    const void *bufs[5] = {i1, i1, r4, cy, err};
    unsigned k, j;

    for (k = 0; k < 5; k++) {
        V in;

        memset(&in, 0, sizeof in);
        in.vt = VT_VECTOR | ets[k];
        in.u.ca.cElems = 2;
        in.u.ca.pElems = (void *)bufs[k];
        for (j = 0; j < 3; j++) {
            V out;
            HRESULT hr;

            memset(&out, 0xab, sizeof out);
            hr = fn(&in, j, &out);
            printf("InitPropVariantFromPropVariantVectorElem: et=%04x idx=%u hr=%08x", ets[k], j, (unsigned)hr);
            if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
            printf("\n");
        }
    }
}

/* Scalar VARIANTs of types the array readers skip: the element of a non-array. */
static void run_scalars(ELEM_FN fn)
{
    static const VARTYPE ets[] = {VT_CY, VT_DATE, VT_ERROR, VT_R4, VT_I1, VT_UI1, VT_INT, VT_UINT};
    static const unsigned char pat[8] = {0x78, 0x56, 0x34, 0x12, 0x21, 0x43, 0x65, 0x87};
    unsigned k;

    for (k = 0; k < 8; k++) {
        V in;
        V out;
        HRESULT hr;

        memset(&in, 0, sizeof in);
        in.vt = ets[k];
        memcpy(in.u.pad, pat, sizeof pat);
        memset(&out, 0xab, sizeof out);
        hr = fn(&in, 0, &out);
        printf("InitVariantFromVariantArrayElem: scalar et=%04x hr=%08x", ets[k], (unsigned)hr);
        if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
        printf("\n");
    }
}

/* Arrays of element types the first test did not try, read by index. */
static void run_arr_elem(ELEM_FN fn)
{
    static const unsigned char i1[2] = {0x81, 0x7f};
    static const float r4[2] = {1.5f, -2.25f};
    static const LONGLONG cy[2] = {10000, -20000};
    static const ULONG err[2] = {0x80004005u, 7};
    static const ULONG ints[2] = {0x11223344u, 0x55667788u};
    static const VARTYPE ets[] = {VT_I1, VT_R4, VT_CY, VT_ERROR, VT_INT, VT_UINT};
    const void *bufs[6] = {i1, r4, cy, err, ints, ints};
    unsigned k, j;

    for (k = 0; k < 6; k++) {
        SAFEARRAY *sa = mk(ets[k], 2, 0, bufs[k]);
        V in;

        if (!sa) {
            printf("InitVariantFromVariantArrayElem: et=%04x create failed\n", ets[k]);
            continue;
        }
        memset(&in, 0, sizeof in);
        in.vt = VT_ARRAY | ets[k];
        in.u.parray = sa;
        for (j = 0; j < 3; j++) {
            V out;
            HRESULT hr;

            memset(&out, 0xab, sizeof out);
            hr = fn(&in, j, &out);
            printf("InitVariantFromVariantArrayElem: et=%04x idx=%u hr=%08x", ets[k], j, (unsigned)hr);
            if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
            printf("\n");
        }
    }
}

/* Booleans: BOOL input values other than 0 and 1, and VARIANT_BOOL values other than -1 and 0. */
static void run_bool(BARR_FN init, TOARR_FN to, GET_FN get_b)
{
    static const BOOL bools[3] = {2, 0x10000, 0};
    static const VARIANT_BOOL vbs[3] = {1, 0x7fff, 0};
    V out;
    HRESULT hr;
    unsigned j;
    SAFEARRAY *sa;
    V in;
    BOOL got[3];
    ULONG cnt = 0x55555555u;
    unsigned char buf[8];

    memset(&out, 0xab, sizeof out);
    hr = init(bools, 3, &out);
    printf("InitVariantFromBooleanArray: 2,65536,0 hr=%08x vt=%04x", (unsigned)hr, out.vt);
    if (SUCCEEDED(hr) && out.u.parray) {
        VARIANT_BOOL *d = NULL;
        if (SUCCEEDED(SafeArrayAccessData(out.u.parray, (void **)&d))) {
            printf(" elems");
            for (j = 0; j < 3; j++) printf(" %04x", (unsigned)(unsigned short)d[j]);
            SafeArrayUnaccessData(out.u.parray);
        }
    }
    printf("\n");

    sa = mk(VT_BOOL, 3, 0, vbs);
    if (!sa) {
        printf("VariantToBooleanArray: create failed\n");
        return;
    }
    memset(&in, 0, sizeof in);
    in.vt = VT_ARRAY | VT_BOOL;
    in.u.parray = sa;
    memset(got, 0x5a, sizeof got);
    hr = to(&in, got, 3, &cnt);
    printf("VariantToBooleanArray: 1,7fff,0 hr=%08x cnt=%08x vals", (unsigned)hr, (unsigned)cnt);
    for (j = 0; j < 3; j++) printf(" %08x", (unsigned)got[j]);
    printf("\n");

    memset(buf, 0xab, sizeof buf);
    hr = get_b(&in, 1, buf);
    printf("VariantGetBooleanElem: idx=1 hr=%08x ret=", (unsigned)hr);
    hexb(buf, 4);
    printf("\n");
}

/* Two shapes of the first test's kind: one-based arrays and two-dimensional arrays. */
static void run_shapes(ELEM_FN var_elem, ELEM_FN pv_elem, GET_FN get, TOARR_FN to, TOALLOC_FN toalloc)
{
    static const LONG vals[4] = {11, 22, 33, 44};
    SAFEARRAYBOUND b[2];
    SAFEARRAY *sa;
    unsigned char *d;
    SAFEARRAY *sa2;

    sa = mk(VT_I4, 2, 1, vals);
    if (sa)
        run_shape("var lb1", sa, VT_I4, var_elem, get, to, toalloc);
    else
        printf("lb1: create failed\n");
    sa = mk(VT_I4, 2, 1, vals);
    if (sa)
        run_shape("pv lb1", sa, VT_I4, pv_elem, get, to, toalloc);

    b[0].cElements = 2;
    b[0].lLbound = 0;
    b[1].cElements = 2;
    b[1].lLbound = 0;
    sa2 = SafeArrayCreate(VT_I4, 2, b);
    if (!sa2) {
        printf("dims2: create failed\n");
        return;
    }
    if (SUCCEEDED(SafeArrayAccessData(sa2, (void **)&d))) {
        memcpy(d, vals, sizeof vals);
        SafeArrayUnaccessData(sa2);
    }
    run_shape("var dims2", sa2, VT_I4, var_elem, get, to, toalloc);
}

/* String vectors from a single PROPVARIANT string: semicolons, empty items, NULL pointers, and integer scalars. */
static void run_pvvec(PVVEC_FN fn)
{
    static const WCHAR c0[] = L"a;;b", c1[] = L";a;", c2[] = L";", c3[] = L"a;b;";
    static const WCHAR *cases[4] = {c0, c1, c2, c3};
    static const char *names[4] = {"a;;b", ";a;", ";", "a;b;"};
    unsigned k;

    for (k = 0; k < 4; k++) {
        V in;
        V out;
        HRESULT hr;

        memset(&in, 0, sizeof in);
        in.vt = VT_LPWSTR;
        in.u.pwszVal = (WCHAR *)cases[k];
        memset(&out, 0xab, sizeof out);
        hr = fn(&in, &out);
        printf("InitPropVariantVectorFromPropVariant: lpwstr %s hr=%08x", names[k], (unsigned)hr);
        if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
        printf("\n");
    }
    {
        V in;
        V out;
        HRESULT hr;

        memset(&in, 0, sizeof in);
        in.vt = VT_LPWSTR;
        in.u.pwszVal = NULL;
        memset(&out, 0xab, sizeof out);
        hr = fn(&in, &out);
        printf("InitPropVariantVectorFromPropVariant: lpwstr null hr=%08x", (unsigned)hr);
        if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
        printf("\n");

        memset(&in, 0, sizeof in);
        in.vt = VT_BSTR;
        in.u.bstrVal = NULL;
        memset(&out, 0xab, sizeof out);
        hr = fn(&in, &out);
        printf("InitPropVariantVectorFromPropVariant: bstr null hr=%08x", (unsigned)hr);
        if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
        printf("\n");
    }
    {
        static const VARTYPE sc[] = {VT_INT, VT_UINT};
        unsigned i;

        for (i = 0; i < 2; i++) {
            V in;
            V out;
            HRESULT hr;

            memset(&in, 0, sizeof in);
            in.vt = sc[i];
            in.u.lVal = 5;
            memset(&out, 0xab, sizeof out);
            hr = fn(&in, &out);
            printf("InitPropVariantVectorFromPropVariant: scalar vt=%04x hr=%08x", sc[i], (unsigned)hr);
            if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
            printf("\n");
        }
    }
}

/* STRRET: an offset with no id list, an offset into a real id list, and what a WSTR leaves behind. */
static void run_strret(const char *nm, STRRET_FN fn)
{
    static const WCHAR wide[] = L"wide";
    STRRET_T sr;
    V out;
    HRESULT hr;
    WCHAR *p;

    memset(&sr, 0, sizeof sr);
    sr.uType = 1;
    sr.u.uOffset = 2;
    memset(&out, 0xab, sizeof out);
    hr = fn(&sr, NULL, &out);
    printf("%s: offset2 nopidl hr=%08x", nm, (unsigned)hr);
    if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
    printf(" after_type=%u\n", sr.uType);

    memset(&sr, 0, sizeof sr);
    sr.uType = 1;
    sr.u.uOffset = 2;
    memset(&out, 0xab, sizeof out);
    hr = fn(&sr, pidl_buf, &out);
    printf("%s: offset2 pidl hr=%08x", nm, (unsigned)hr);
    if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
    printf(" after_type=%u\n", sr.uType);

    p = CoTaskMemAlloc(sizeof wide);
    memcpy(p, wide, sizeof wide);
    memset(&sr, 0, sizeof sr);
    sr.uType = 0;
    sr.u.pOleStr = p;
    memset(&out, 0xab, sizeof out);
    hr = fn(&sr, NULL, &out);
    printf("%s: wstr hr=%08x", nm, (unsigned)hr);
    if (SUCCEEDED(hr)) show(&out); else printf(" vt=%04x", out.vt);
    printf(" after_type=%u ptr=%s\n", sr.uType, sr.u.pOleStr ? "set" : "null");
}

/* FILETIME values from SYSTEMTIME, one per call, through the single and the array converter. */
static void run_filetime(FT1_FN one, FTA_FN arr)
{
    static const SYSTEMTIME sts[] = {
        {1601, 1, 0, 1, 0, 0, 0, 0},
        {1899, 12, 0, 30, 0, 0, 0, 0},
        {1900, 1, 0, 1, 12, 0, 0, 500},
        {1999, 12, 0, 31, 23, 59, 59, 999},
        {2000, 2, 0, 29, 6, 30, 15, 250},
        {9999, 12, 0, 31, 23, 59, 59, 999}
    };
    unsigned k;

    for (k = 0; k < sizeof sts / sizeof sts[0]; k++) {
        FILETIME ft;
        V v;
        V a;
        HRESULT hr;

        if (!SystemTimeToFileTime(&sts[k], &ft)) {
            printf("SystemTimeToFileTime: %u failed\n", k);
            continue;
        }
        memset(&v, 0xab, sizeof v);
        hr = one(&ft, &v);
        printf("InitVariantFromFileTime: %04d-%02d-%02d %02d:%02d:%02d.%03d hr=%08x vt=%04x",
               sts[k].wYear, sts[k].wMonth, sts[k].wDay, sts[k].wHour, sts[k].wMinute, sts[k].wSecond,
               sts[k].wMilliseconds, (unsigned)hr, v.vt);
        if (SUCCEEDED(hr)) {
            printf(" bits=");
            p64(dbits(v.u.dblVal));
        }
        printf("\n");

        memset(&a, 0xab, sizeof a);
        hr = arr(&ft, 1, &a);
        printf("InitVariantFromFileTimeArray: %04d-%02d-%02d hr=%08x vt=%04x", sts[k].wYear, sts[k].wMonth,
               sts[k].wDay, (unsigned)hr, a.vt);
        if (SUCCEEDED(hr)) {
            double *d = NULL;
            if (SUCCEEDED(SafeArrayAccessData(a.u.parray, (void **)&d))) {
                printf(" bits=");
                p64(dbits(d[0]));
                SafeArrayUnaccessData(a.u.parray);
            }
        }
        printf("\n");
    }
}

static void *gp(HMODULE m, const char *name)
{
    void *f = (void *)GetProcAddress(m, name);

    if (!f)
        printf("%s: missing\n", name);
    return f;
}

int main(void)
{
    HMODULE prop = LoadLibraryA("propsys.dll");
    ELEM_FN pvvec_elem, var_elem;
    GET_FN get_i4, get_bool;
    TOARR_FN to_i4, to_bool;
    TOALLOC_FN toalloc_i4;
    BARR_FN init_bool;
    FT1_FN ft1;
    FTA_FN fta;
    STRRET_FN sr_pv, sr_var;
    PVVEC_FN pvvec;

    if (!prop) {
        printf("propsys: missing\n");
        return 1;
    }
    pvvec_elem = (ELEM_FN)gp(prop, "InitPropVariantFromPropVariantVectorElem");
    var_elem = (ELEM_FN)gp(prop, "InitVariantFromVariantArrayElem");
    get_i4 = (GET_FN)gp(prop, "VariantGetInt32Elem");
    get_bool = (GET_FN)gp(prop, "VariantGetBooleanElem");
    to_i4 = (TOARR_FN)gp(prop, "VariantToInt32Array");
    to_bool = (TOARR_FN)gp(prop, "VariantToBooleanArray");
    toalloc_i4 = (TOALLOC_FN)gp(prop, "VariantToInt32ArrayAlloc");
    init_bool = (BARR_FN)gp(prop, "InitVariantFromBooleanArray");
    ft1 = (FT1_FN)gp(prop, "InitVariantFromFileTime");
    fta = (FTA_FN)gp(prop, "InitVariantFromFileTimeArray");
    sr_pv = (STRRET_FN)gp(prop, "InitPropVariantFromStrRet");
    sr_var = (STRRET_FN)gp(prop, "InitVariantFromStrRet");
    pvvec = (PVVEC_FN)gp(prop, "InitPropVariantVectorFromPropVariant");

    if (pvvec_elem) run_vec_elem(pvvec_elem);
    if (var_elem) {
        run_scalars(var_elem);
        run_arr_elem(var_elem);
    }
    if (var_elem && pvvec_elem && get_i4 && to_i4 && toalloc_i4)
        run_shapes(var_elem, pvvec_elem, get_i4, to_i4, toalloc_i4);
    if (init_bool && to_bool && get_bool)
        run_bool(init_bool, to_bool, get_bool);
    if (pvvec)
        run_pvvec(pvvec);
    if (sr_pv)
        run_strret("InitPropVariantFromStrRet", sr_pv);
    if (sr_var)
        run_strret("InitVariantFromStrRet", sr_var);
    if (ft1 && fta)
        run_filetime(ft1, fta);
    return 0;
}
