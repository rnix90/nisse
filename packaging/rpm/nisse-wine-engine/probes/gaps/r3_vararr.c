/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests the propsys array, vector, STRRET and resource helpers. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned short VARTYPE;
typedef short VARIANT_BOOL;
typedef WCHAR *BSTR;
typedef struct tagSAFEARRAY SAFEARRAY;

#define VT_EMPTY 0
#define VT_NULL 1
#define VT_I2 2
#define VT_I4 3
#define VT_R4 4
#define VT_R8 5
#define VT_CY 6
#define VT_DATE 7
#define VT_BSTR 8
#define VT_DISPATCH 9
#define VT_ERROR 10
#define VT_BOOL 11
#define VT_VARIANT 12
#define VT_UNKNOWN 13
#define VT_DECIMAL 14
#define VT_I1 16
#define VT_UI1 17
#define VT_UI2 18
#define VT_UI4 19
#define VT_I8 20
#define VT_UI8 21
#define VT_INT 22
#define VT_UINT 23
#define VT_LPWSTR 31
#define VT_FILETIME 64
#define VT_VECTOR 0x1000
#define VT_ARRAY 0x2000
#define VT_BYREF 0x4000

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
        USHORT uiVal;
        LONG lVal;
        ULONG ulVal;
        LONGLONG llVal;
        ULONGLONG ullVal;
        double dblVal;
        BSTR bstrVal;
        SAFEARRAY *parray;
        WCHAR *pwszVal;
        FILETIME ft;
        struct { ULONG cElems; void *pElems; } ca;
        unsigned char pad[VPAD];
    } u;
} V;

typedef struct {
    UINT uType;
    union { WCHAR *pOleStr; UINT uOffset; char cStr[260]; } u;
} STRRET_T;

#ifndef PART
#define PART 63
#endif

/* Loaded at run time: the SDK declares these with other parameter types. */
typedef HRESULT (WINAPI *CLEAR_FN)(V *);
static CLEAR_FN gVC, gPVC;
static HRESULT vclear(V *v) { return gVC(v); }
static HRESULT pvclear(V *v) { return gPVC(v); }
LPVOID WINAPI CoTaskMemAlloc(SIZE_T n);
void WINAPI CoTaskMemFree(LPVOID p);
SAFEARRAY *WINAPI SafeArrayCreateVector(VARTYPE vt, LONG lb, ULONG n);
HRESULT WINAPI SafeArrayAccessData(SAFEARRAY *sa, void **data);
HRESULT WINAPI SafeArrayUnaccessData(SAFEARRAY *sa);
HRESULT WINAPI SafeArrayGetVartype(SAFEARRAY *sa, VARTYPE *vt);
UINT WINAPI SafeArrayGetDim(SAFEARRAY *sa);
HRESULT WINAPI SafeArrayGetLBound(SAFEARRAY *sa, UINT d, LONG *l);
HRESULT WINAPI SafeArrayGetUBound(SAFEARRAY *sa, UINT d, LONG *l);
UINT WINAPI SafeArrayGetElemsize(SAFEARRAY *sa);
BSTR WINAPI SysAllocString(const WCHAR *s);

typedef struct { const char *name; VARTYPE vt; unsigned csize; } FAM;
static const FAM fams[] = {
    {"Boolean", VT_BOOL, 4},   {"Int16", VT_I2, 2},        {"UInt16", VT_UI2, 2},
    {"Int32", VT_I4, 4},       {"UInt32", VT_UI4, 4},      {"Int64", VT_I8, 8},
    {"UInt64", VT_UI8, 8},     {"Double", VT_R8, 8},       {"String", VT_BSTR, sizeof(void *)},
    {"FileTime", VT_FILETIME, 8}
};
#define NFAM (sizeof fams / sizeof fams[0])

/* Source VARTYPEs tried by every reader. */
static const VARTYPE SRCV[] = {
    VT_EMPTY, VT_NULL, VT_I2, VT_I4, VT_R8, VT_DATE, VT_BSTR, VT_BOOL,
    VT_VARIANT, VT_UI1, VT_I8, VT_UNKNOWN
};
#define NSRC (sizeof SRCV / sizeof SRCV[0])
static const VARTYPE SCAL[] = {VT_EMPTY, VT_NULL, VT_I4, VT_R8, VT_BSTR, VT_BOOL, VT_VARIANT};
#define NSCAL (sizeof SCAL / sizeof SCAL[0])
static const VARTYPE PVT[] = {VT_BOOL, VT_I2, VT_UI2, VT_I4, VT_UI4, VT_I8, VT_UI8, VT_R8, VT_DATE, VT_BSTR, VT_LPWSTR, VT_FILETIME};
#define NPVT (sizeof PVT / sizeof PVT[0])
static const VARTYPE PVS[] = {VT_I2, VT_UI2, VT_I4, VT_UI4, VT_I8, VT_UI8, VT_R8, VT_BOOL, VT_DATE, VT_FILETIME, VT_BSTR, VT_LPWSTR, VT_EMPTY, VT_NULL, VT_I1, VT_UI1, VT_R4, VT_CY, VT_ERROR};
#define NPVS (sizeof PVS / sizeof PVS[0])

static const WCHAR *strs[4] = {L"12", L"x", L"", L"-3"};
static const unsigned long long V2[2] = {1, 2};
static HMODULE prop;

/* Returns 1 when the lane leaves this function out (GAP_LEFT lists it). */
static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

static void *getf(const char *name)
{
    void *f = (void *)GetProcAddress(prop, name);
    if (!f) printf("%s: missing\n", name);
    return f;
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

static int wlen(const WCHAR *s)
{
    int n = 0;
    while (s[n]) n++;
    return n;
}

static WCHAR *dupw(const WCHAR *s)
{
    int n = wlen(s) + 1;
    WCHAR *p = CoTaskMemAlloc(n * sizeof(WCHAR));
    memcpy(p, s, n * sizeof(WCHAR));
    return p;
}

static void pstr(const WCHAR *s)
{
    if (!s) { printf("null"); return; }
    printf("\"");
    while (*s) {
        WCHAR c = *s++;
        printf("%c", (c >= 32 && c < 127) ? (char)c : '?');
    }
    printf("\"");
}

static unsigned esz(VARTYPE t)
{
    switch (t) {
    case VT_BOOL: case VT_I2: case VT_UI2: return 2;
    case VT_I1: case VT_UI1: return 1;
    case VT_I4: case VT_UI4: case VT_ERROR: case VT_INT: case VT_UINT: case VT_R4: return 4;
    case VT_BSTR: case VT_LPWSTR: case VT_UNKNOWN: case VT_DISPATCH: return sizeof(void *);
    case VT_VARIANT: return sizeof(V);
    case VT_DECIMAL: return 16;
    default: return 8;
    }
}

/* Prints one element of a SAFEARRAY or vector, by its VARTYPE. */
static void pelem(VARTYPE et, const unsigned char *p)
{
    switch (et) {
    case VT_BOOL: case VT_I2: case VT_UI2:
        printf(" %04x", *(const unsigned short *)p); break;
    case VT_I4: case VT_UI4: case VT_ERROR: case VT_INT: case VT_UINT: case VT_R4:
        printf(" %08x", *(const unsigned *)p); break;
    case VT_BSTR: case VT_LPWSTR:
        printf(" "); pstr(*(WCHAR * const *)p); break;
    case VT_VARIANT:
        printf(" vt=%04x:%08x", *(const unsigned short *)p, *(const unsigned *)(p + 8)); break;
    case VT_UNKNOWN: case VT_DISPATCH:
        printf(" %s", *(void * const *)p ? "ptr" : "null"); break;
    case VT_I1: case VT_UI1:
        printf(" %02x", *p); break;
    case VT_DECIMAL:
        printf(" dec"); break;
    default:
        printf(" "); p64(*(const unsigned long long *)p); break;
    }
}

static void sent(V *v) { memset(v, 0xab, sizeof *v); }
static int unch(const V *v) { return v->vt == 0xabab; }

static void pscalar(const V *v)
{
    unsigned long long bits;
    switch (v->vt) {
    case VT_EMPTY: case VT_NULL:
        break;
    case VT_BSTR:
        printf(" "); pstr(v->u.bstrVal); break;
    case VT_LPWSTR:
        printf(" "); pstr(v->u.pwszVal); break;
    case VT_R8: case VT_DATE:
        printf(" bits="); p64(dbits(v->u.dblVal)); break;
    case VT_FILETIME:
        memcpy(&bits, &v->u.ft, 8);
        printf(" bits="); p64(bits); break;
    case VT_BOOL: case VT_I2: case VT_UI2:
        printf(" val=%04x", v->u.uiVal); break;
    case VT_I4: case VT_UI4: case VT_ERROR: case VT_INT: case VT_UINT:
        printf(" val=%08x", (unsigned)v->u.ulVal); break;
    default:
        printf(" val="); p64(v->u.ullVal); break;
    }
}

/* Prints a VARIANT or PROPVARIANT: its type, and for arrays and vectors the elements (at most 8). */
static void pv(const V *v)
{
    VARTYPE base = v->vt & 0x0fff;
    unsigned i, n;
    if (unch(v)) { printf("unchanged"); return; }
    printf("vt=%04x", v->vt);
    if ((v->vt & VT_ARRAY) && !(v->vt & VT_BYREF)) {
        SAFEARRAY *sa = v->u.parray;
        VARTYPE et = 0;
        UINT dims;
        LONG lb = 0, ub = -1;
        void *d;
        UINT es;
        if (!sa) { printf(" parray=null"); return; }
        dims = SafeArrayGetDim(sa);
        SafeArrayGetVartype(sa, &et);
        if (dims == 1) {
            SafeArrayGetLBound(sa, 1, &lb);
            SafeArrayGetUBound(sa, 1, &ub);
        }
        printf(" dims=%u et=%04x lb=%ld ub=%ld", dims, et, (long)lb, (long)ub);
        if (dims == 1 && ub >= lb) {
            n = (unsigned)(ub - lb + 1);
            es = SafeArrayGetElemsize(sa);
            SafeArrayAccessData(sa, &d);
            printf(" elems");
            for (i = 0; i < n && i < 4; i++) pelem(et, (unsigned char *)d + i * es);
            if (n > 4) printf(" ...");
            SafeArrayUnaccessData(sa);
        }
    } else if (v->vt & VT_VECTOR) {
        n = (unsigned)v->u.ca.cElems;
        printf(" count=%u", n);
        if (v->u.ca.pElems) {
            printf(" elems");
            for (i = 0; i < n && i < 8; i++)
                pelem(base, (unsigned char *)v->u.ca.pElems + i * esz(base));
            if (n > 8) printf(" ...");
        }
    } else {
        pscalar(v);
    }
}

static void clear_v(V *v, int isvar)
{
    if (unch(v)) return;
    if (isvar) vclear(v); else pvclear(v);
}

/* Builds a VT_ARRAY|et with n elements (lower bound 0) from vals. */
static V mk_array(VARTYPE et, unsigned n, const unsigned long long *vals)
{
    V v;
    SAFEARRAY *sa;
    void *base;
    unsigned i, es;
    memset(&v, 0, sizeof v);
    sa = SafeArrayCreateVector(et, 0, n);
    if (!sa) return v;
    es = SafeArrayGetElemsize(sa);
    SafeArrayAccessData(sa, &base);
    for (i = 0; i < n; i++) {
        unsigned char *p = (unsigned char *)base + i * es;
        memset(p, 0, es);
        if (et == VT_BSTR) {
            *(BSTR *)(void *)p = SysAllocString(strs[i % 4]);
        } else if (et == VT_VARIANT) {
            *(unsigned short *)p = VT_I4;
            *(unsigned *)(p + 8) = i + 1;
        } else if (et == VT_UNKNOWN || et == VT_DISPATCH) {
            /* NULL interface pointers */
        } else {
            memcpy(p, &vals[i], es < 8 ? es : 8);
        }
    }
    SafeArrayUnaccessData(sa);
    v.vt = VT_ARRAY | et;
    v.u.parray = sa;
    return v;
}

static V mk_scalar_s(VARTYPE vt, const WCHAR *s)
{
    V v;
    memset(&v, 0, sizeof v);
    v.vt = vt;
    if (vt == VT_BSTR) v.u.bstrVal = SysAllocString(s);
    else if (vt == VT_LPWSTR) v.u.pwszVal = dupw(s);
    else if (vt == VT_R8 || vt == VT_DATE) v.u.dblVal = 1.0;
    else if (vt == VT_FILETIME) v.u.ft.dwLowDateTime = 1;
    else if (vt == VT_UNKNOWN || vt == VT_DISPATCH || vt == VT_DECIMAL || vt == VT_VARIANT) { }
    else v.u.llVal = 1;
    return v;
}

static V mk_scalar(VARTYPE vt) { return mk_scalar_s(vt, strs[0]); }

/* Builds a VT_VECTOR|et with n elements. */
static V mk_pvvec(VARTYPE et, unsigned n)
{
    V v;
    unsigned es = esz(et), i;
    unsigned char *b;
    memset(&v, 0, sizeof v);
    b = CoTaskMemAlloc(n * es + 8);
    memset(b, 0, n * es + 8);
    for (i = 0; i < n; i++) {
        if (et == VT_BSTR) {
            ((BSTR *)(void *)b)[i] = SysAllocString(strs[i % 4]);
        } else if (et == VT_LPWSTR) {
            ((WCHAR **)(void *)b)[i] = dupw(strs[i % 4]);
        } else {
            unsigned long long x = i + 1;
            memcpy(b + i * es, &x, es < 8 ? es : 8);
        }
    }
    v.vt = VT_VECTOR | et;
    v.u.ca.cElems = n;
    v.u.ca.pElems = b;
    return v;
}

static unsigned long long fam_val(const FAM *f, unsigned i)
{
    static const unsigned long long iv[4] = {0, 1, 0xffffffffffffffffULL, 0x8000000000000000ULL};
    static const double dv[4] = {0.0, -1.5, 2.25, 1e300};
    i &= 3;
    switch (f->vt) {
    case VT_R8: return dbits(dv[i]);
    case VT_FILETIME: return i == 2 ? 0x7fffffffffffffffULL : (i == 3 ? 0x01d8000000000000ULL : (i == 1 ? 1 : 0));
    case VT_BOOL: return i == 3 ? 0xffffffffULL : (i == 2 ? 2 : (i == 1 ? 1 : 0));
    case VT_I2: case VT_UI2: return i == 2 ? 0xffff : (i == 3 ? 0x8000 : (i == 1 ? 1 : 0));
    case VT_I4: case VT_UI4: return i == 2 ? 0xffffffffULL : (i == 3 ? 0x80000000ULL : (i == 1 ? 1 : 0));
    default: return iv[i];
    }
}

/* Builds a C array of n elements of the family's type. */
static void *mkc(const FAM *f, unsigned n)
{
    unsigned char *b = calloc(1, n * f->csize + 8);
    unsigned i;
    for (i = 0; i < n; i++) {
        if (f->vt == VT_BSTR) {
            ((const WCHAR **)(void *)b)[i] = strs[i % 4];
        } else {
            unsigned long long x = fam_val(f, i);
            memcpy(b + i * f->csize, &x, f->csize);
        }
    }
    return b;
}

/* Prints one cell of a C array of the family's type. */
static void pcell(const FAM *f, const unsigned char *p)
{
    if (f->vt == VT_BSTR) { printf(" "); pstr(*(WCHAR * const *)p); return; }
    if (f->csize == 2) printf(" %04x", *(const unsigned short *)p);
    else if (f->csize == 4) printf(" %08x", *(const unsigned *)p);
    else { printf(" "); p64(*(const unsigned long long *)p); }
}

/* ---- InitVariantFromXArray and InitVariantFromFileTimeArray ---- */

typedef HRESULT (WINAPI *INIT_FN)(const void *, ULONG, V *);

static void run_init(const FAM *f)
{
    static const unsigned counts[] = {0, 1, 2, 1000};
    char nm[80];
    INIT_FN fn;
    unsigned k;
    V out;
    sprintf(nm, "InitVariantFrom%sArray", f->name);
    fn = (INIT_FN)getf(nm);
    if (!fn || skip(nm)) return;
    for (k = 0; k < 4; k++) {
        void *buf = mkc(f, counts[k]);
        HRESULT hr;
        sent(&out);
        hr = fn(buf, counts[k], &out);
        printf("%s: count=%u hr=%08x ", nm, counts[k], (unsigned)hr);
        pv(&out);
        printf("\n");
        clear_v(&out, 1);
        free(buf);
    }
    /* NULL buffer with zero count */
    sent(&out);
    {
        HRESULT hr = fn(NULL, 0, &out);
        printf("%s: null-buffer count=0 hr=%08x ", nm, (unsigned)hr);
        pv(&out);
        printf("\n");
        clear_v(&out, 1);
    }
    if (f->vt == VT_BSTR) {
        /* NULL element inside the array */
        void *buf = mkc(f, 2);
        HRESULT hr;
        ((const WCHAR **)buf)[0] = NULL;
        sent(&out);
        hr = fn(buf, 2, &out);
        printf("%s: null-element count=2 hr=%08x ", nm, (unsigned)hr);
        pv(&out);
        printf("\n");
        clear_v(&out, 1);
        free(buf);
    }
}

/* ---- VariantToXArray and VariantToXArrayAlloc ---- */

typedef HRESULT (WINAPI *TO_FN)(const V *, void *, ULONG, ULONG *);
typedef HRESULT (WINAPI *TOA_FN)(const V *, void **, ULONG *);
typedef HRESULT (WINAPI *EL_FN)(const V *, ULONG, void *);

static WCHAR sbuf[8][256];

static void to_one(const FAM *f, const char *nm, void *fn, int alloc, const V *src,
                   unsigned crg, const char *label)
{
    HRESULT hr;
    ULONG cnt = 0xdeadbeef;
    unsigned i;
    if (!alloc) {
        unsigned char buf[64];
        WCHAR **rows = (WCHAR **)(void *)buf;
        if (f->vt == VT_BSTR) {
            memset(sbuf, 0, sizeof sbuf);
            for (i = 0; i < 8; i++) rows[i] = sbuf[i];
        } else {
            memset(buf, 0x5a, sizeof buf);
        }
        hr = ((TO_FN)fn)(src, buf, crg, &cnt);
        printf("%s: %s crg=%u hr=%08x cnt=%08x cells", nm, label, crg, (unsigned)hr, (unsigned)cnt);
        for (i = 0; i < 8; i++) pcell(f, buf + i * f->csize);
        printf("\n");
    } else {
        void *outp = NULL;
        hr = ((TOA_FN)fn)(src, &outp, &cnt);
        printf("%s: %s hr=%08x cnt=%08x", nm, label, (unsigned)hr, (unsigned)cnt);
        if (!outp) {
            printf(" array=null\n");
            return;
        }
        printf(" cells");
        for (i = 0; i < cnt && i < 8; i++) pcell(f, (unsigned char *)outp + i * f->csize);
        printf("\n");
        if (f->vt == VT_BSTR) {
            for (i = 0; i < cnt; i++) CoTaskMemFree(((WCHAR **)outp)[i]);
        }
        CoTaskMemFree(outp);
    }
}

static void run_to(const FAM *f, int alloc)
{
    char nm[80];
    void *fn;
    unsigned k, j;
    sprintf(nm, alloc ? "VariantTo%sArrayAlloc" : "VariantTo%sArray", f->name);
    fn = getf(nm);
    if (!fn || skip(nm)) return;
    for (k = 0; k < NSRC; k++) {
        V src = mk_array(SRCV[k], 2, V2);
        to_one(f, nm, fn, alloc, &src, 8, "arr2");
        if (SRCV[k] == f->vt) {
            for (j = 0; j < 4; j++) to_one(f, nm, fn, alloc, &src, j, "arr2-sweep");
            {
                V e = mk_array(f->vt, 0, V2);
                to_one(f, nm, fn, alloc, &e, 0, "arr0");
                to_one(f, nm, fn, alloc, &e, 8, "arr0");
                vclear(&e);
            }
        }
        vclear(&src);
    }
    for (k = 0; k < NSCAL; k++) {
        V s = mk_scalar(SCAL[k]);
        to_one(f, nm, fn, alloc, &s, 8, "scalar");
        clear_v(&s, 1);
    }
    {
        V s = mk_scalar(f->vt);
        to_one(f, nm, fn, alloc, &s, 8, "scalar-family");
        clear_v(&s, 1);
    }
}

/* ---- VariantGetXElem ---- */

static void run_elem(const FAM *f)
{
    char nm[80];
    void *fn;
    unsigned k, j;
    static const unsigned aidx[4] = {0, 1, 2, 0xffffffffu};
    sprintf(nm, "VariantGet%sElem", f->name);
    fn = getf(nm);
    if (!fn || skip(nm)) return;
    for (k = 0; k < NSRC; k++) {
        V src = mk_array(SRCV[k], 2, V2);
        for (j = 0; j < 4; j++) {
            HRESULT hr;
            if (f->vt == VT_BSTR) {
                WCHAR *s = NULL;
                hr = ((HRESULT (WINAPI *)(const V *, ULONG, WCHAR **))fn)(&src, aidx[j], &s);
                printf("%s: arr2 src=%04x idx=%08x hr=%08x ret=", nm, SRCV[k], aidx[j], (unsigned)hr);
                pstr(s);
                printf("\n");
                if (s) CoTaskMemFree(s);
            } else {
                unsigned char rb[8];
                memset(rb, 0x5a, sizeof rb);
                hr = ((EL_FN)fn)(&src, aidx[j], rb);
                printf("%s: arr2 src=%04x idx=%08x hr=%08x ret", nm, SRCV[k], aidx[j], (unsigned)hr);
                pcell(f, rb);
                printf("\n");
            }
        }
        vclear(&src);
    }
    for (k = 0; k < NSCAL; k++) {
        for (j = 0; j < 2; j++) {
            V s = mk_scalar(SCAL[k]);
            HRESULT hr;
            if (f->vt == VT_BSTR) {
                WCHAR *r = NULL;
                hr = ((HRESULT (WINAPI *)(const V *, ULONG, WCHAR **))fn)(&s, aidx[j], &r);
                printf("%s: scalar src=%04x idx=%08x hr=%08x ret=", nm, SCAL[k], aidx[j], (unsigned)hr);
                pstr(r);
                printf("\n");
                if (r) CoTaskMemFree(r);
            } else {
                unsigned char rb[8];
                memset(rb, 0x5a, sizeof rb);
                hr = ((EL_FN)fn)(&s, aidx[j], rb);
                printf("%s: scalar src=%04x idx=%08x hr=%08x ret", nm, SCAL[k], aidx[j], (unsigned)hr);
                pcell(f, rb);
                printf("\n");
            }
            clear_v(&s, 1);
        }
    }
}

/* ---- InitPropVariantFromPropVariantVectorElem ---- */

typedef HRESULT (WINAPI *PVE_FN)(const V *, ULONG, V *);

static void run_pve(void)
{
    const char *nm = "InitPropVariantFromPropVariantVectorElem";
    PVE_FN fn = (PVE_FN)getf(nm);
    static const unsigned idx[4] = {0, 1, 2, 0xffffffffu};
    unsigned k, j;
    if (!fn || skip(nm)) return;
    for (k = 0; k < NPVT; k++) {
        V src = mk_pvvec(PVT[k], 2);
        for (j = 0; j < 4; j++) {
            V out;
            HRESULT hr;
            sent(&out);
            hr = fn(&src, idx[j], &out);
            printf("%s: vector2 et=%04x idx=%08x hr=%08x ", nm, PVT[k], idx[j], (unsigned)hr);
            pv(&out);
            printf("\n");
            clear_v(&out, 0);
        }
        pvclear(&src);
    }
    for (k = 0; k < NPVT; k++) {
        V src = mk_scalar(PVT[k]);
        for (j = 0; j < 2; j++) {
            V out;
            HRESULT hr;
            sent(&out);
            hr = fn(&src, idx[j], &out);
            printf("%s: scalar vt=%04x idx=%08x hr=%08x ", nm, PVT[k], idx[j], (unsigned)hr);
            pv(&out);
            printf("\n");
            clear_v(&out, 0);
        }
        pvclear(&src);
    }
    for (k = 0; k < NSRC; k++) {
        V src = mk_array(SRCV[k], 2, V2);
        for (j = 0; j < 3; j++) {
            V out;
            HRESULT hr;
            sent(&out);
            hr = fn(&src, idx[j], &out);
            printf("%s: array2 src=%04x idx=%08x hr=%08x ", nm, SRCV[k], idx[j], (unsigned)hr);
            pv(&out);
            printf("\n");
            clear_v(&out, 0);
        }
        pvclear(&src);
    }
    {
        V src = mk_pvvec(VT_I4, 0);
        V out;
        HRESULT hr;
        sent(&out);
        hr = fn(&src, 0, &out);
        printf("%s: vector0 et=%04x idx=00000000 hr=%08x ", nm, VT_I4, (unsigned)hr);
        pv(&out);
        printf("\n");
        clear_v(&out, 0);
        pvclear(&src);
    }
}

/* ---- InitPropVariantVectorFromPropVariant ---- */

typedef HRESULT (WINAPI *PVV_FN)(const V *, V *);

static void pvv_one(PVV_FN fn, const char *nm, V *src, const char *label)
{
    V out;
    HRESULT hr;
    sent(&out);
    hr = fn(src, &out);
    printf("%s: %s hr=%08x ", nm, label, (unsigned)hr);
    pv(&out);
    printf("\n");
    clear_v(&out, 0);
}

static void run_pvv(void)
{
    const char *nm = "InitPropVariantVectorFromPropVariant";
    PVV_FN fn = (PVV_FN)getf(nm);
    unsigned k;
    if (!fn || skip(nm)) return;
    for (k = 0; k < NPVS; k++) {
        V src = mk_scalar(PVS[k]);
        char label[40];
        sprintf(label, "scalar vt=%04x", PVS[k]);
        pvv_one(fn, nm, &src, label);
        pvclear(&src);
    }
    {
        V src = mk_scalar_s(VT_BSTR, L"1;2;;3");
        pvv_one(fn, nm, &src, "bstr-semicolons");
        pvclear(&src);
        src = mk_scalar_s(VT_LPWSTR, L"a;b");
        pvv_one(fn, nm, &src, "lpwstr-semicolons");
        pvclear(&src);
        src = mk_scalar_s(VT_LPWSTR, L"");
        pvv_one(fn, nm, &src, "lpwstr-empty");
        pvclear(&src);
        src = mk_scalar_s(VT_BSTR, L"");
        pvv_one(fn, nm, &src, "bstr-empty");
        pvclear(&src);
    }
    {
        V src = mk_pvvec(VT_I4, 2);
        pvv_one(fn, nm, &src, "vector2 et=0003");
        pvclear(&src);
    }
    for (k = 0; k < NSRC; k++) {
        V src = mk_array(SRCV[k], 2, V2);
        char label[40];
        sprintf(label, "array2 src=%04x", SRCV[k]);
        pvv_one(fn, nm, &src, label);
        pvclear(&src);
    }
}

/* ---- InitVariantFromVariantArrayElem ---- */

typedef HRESULT (WINAPI *VAE_FN)(const V *, ULONG, V *);

static void run_vae(void)
{
    const char *nm = "InitVariantFromVariantArrayElem";
    VAE_FN fn = (VAE_FN)getf(nm);
    static const unsigned idx[4] = {0, 1, 2, 0xffffffffu};
    unsigned k, j;
    if (!fn || skip(nm)) return;
    for (k = 0; k < NSRC; k++) {
        V src = mk_array(SRCV[k], 2, V2);
        for (j = 0; j < 4; j++) {
            V out;
            HRESULT hr;
            sent(&out);
            hr = fn(&src, idx[j], &out);
            printf("%s: arr2 src=%04x idx=%08x hr=%08x ", nm, SRCV[k], idx[j], (unsigned)hr);
            pv(&out);
            printf("\n");
            clear_v(&out, 1);
        }
        vclear(&src);
    }
    for (k = 0; k < NSCAL; k++) {
        V src = mk_scalar(SCAL[k]);
        for (j = 0; j < 2; j++) {
            V out;
            HRESULT hr;
            sent(&out);
            hr = fn(&src, idx[j], &out);
            printf("%s: scalar vt=%04x idx=%08x hr=%08x ", nm, SCAL[k], idx[j], (unsigned)hr);
            pv(&out);
            printf("\n");
            clear_v(&out, 1);
        }
        clear_v(&src, 1);
    }
}

/* ---- InitPropVariantFromStrRet and InitVariantFromStrRet ---- */

typedef HRESULT (WINAPI *SR_FN)(void *, const void *, V *);
static unsigned char idl[256];

static void sr_one(const char *nm, SR_FN fn, int isvar, const char *label, UINT type,
                   const char *ansi, WCHAR *wide, UINT off, const void *pidl)
{
    STRRET_T sr;
    V out;
    HRESULT hr;
    memset(&sr, 0, sizeof sr);
    sr.uType = type;
    if (type == 0) sr.u.pOleStr = wide;
    else if (type == 1) sr.u.uOffset = off;
    else if (type == 2 && ansi) {
        size_t n = strlen(ansi);
        memcpy(sr.u.cStr, ansi, n + 1);
    } else sr.u.pOleStr = NULL;
    sent(&out);
    hr = fn(&sr, pidl, &out);
    printf("%s: %s type=%u hr=%08x ", nm, label, type, (unsigned)hr);
    pv(&out);
    printf(" after_type=%u\n", sr.uType);
    clear_v(&out, isvar);
}

static void run_strret(const char *nm, int isvar)
{
    SR_FN fn = (SR_FN)getf(nm);
    static char longs[260];
    UINT t;
    if (!fn || skip(nm)) return;
    memset(longs, 'a', 259);
    longs[259] = 0;
    sr_one(nm, fn, isvar, "wstr", 0, NULL, dupw(L"wide text"), 0, idl);
    sr_one(nm, fn, isvar, "wstr-null", 0, NULL, NULL, 0, idl);
    sr_one(nm, fn, isvar, "wstr-empty", 0, NULL, dupw(L""), 0, idl);
    sr_one(nm, fn, isvar, "wstr-nopidl", 0, NULL, dupw(L"no pidl"), 0, NULL);
    sr_one(nm, fn, isvar, "offset4", 1, NULL, NULL, 4, idl);
    sr_one(nm, fn, isvar, "offset100", 1, NULL, NULL, 100, idl);
    sr_one(nm, fn, isvar, "offset200-empty", 1, NULL, NULL, 200, idl);
    sr_one(nm, fn, isvar, "cstr", 2, "cstr text", NULL, 0, idl);
    sr_one(nm, fn, isvar, "cstr-empty", 2, "", NULL, 0, idl);
    sr_one(nm, fn, isvar, "cstr-259", 2, longs, NULL, 0, idl);
    sr_one(nm, fn, isvar, "cstr-nopidl", 2, "nopidl", NULL, 0, NULL);
    for (t = 3; t <= 8; t++) sr_one(nm, fn, isvar, "unknown-type", t, NULL, NULL, 0, idl);
}

/* ---- InitPropVariantFromResource and InitVariantFromResource ---- */

typedef HRESULT (WINAPI *RES_FN)(HINSTANCE, UINT, V *);
typedef struct { unsigned id, len; } RENT;
static const RENT rents[] = {
    {0, 4}, {1, 3}, {2, 0}, {16, 255}, {32, 256}, {48, 259}, {64, 260},
    {80, 1023}, {96, 1024}, {112, 4096}, {0xffff, 3}
};
#define NRENT (sizeof rents / sizeof rents[0])
static HMODULE res_mod;
static char res_path[MAX_PATH];

static WCHAR rchar(const RENT *e, unsigned j)
{
    if (e->id == 0) return (WCHAR)"zero"[j];
    if (e->id == 1) return (WCHAR)"one"[j];
    if (e->id == 0xffff) return (WCHAR)"max"[j];
    return (WCHAR)('a' + j % 26);
}

static int make_res(void)
{
    char self[MAX_PATH], dir[MAX_PATH];
    HANDLE h;
    static const unsigned blocks[] = {1, 2, 3, 4, 5, 6, 7, 8, 4096};
    unsigned b, s, k, failed = 0;
    unsigned char *data = calloc(1, 16 * (2 + 2 * 4096) + 64);
    if (!data) return 0;
    if (!GetModuleFileNameA(NULL, self, MAX_PATH)) { free(data); return 0; }
    if (!GetTempPathA(MAX_PATH, dir)) { free(data); return 0; }
    if (!GetTempFileNameA(dir, "gap", 0, res_path)) { free(data); return 0; }
    if (!CopyFileA(self, res_path, FALSE)) { DeleteFileA(res_path); free(data); return 0; }
    h = BeginUpdateResourceA(res_path, FALSE);
    if (!h) { DeleteFileA(res_path); free(data); return 0; }
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        unsigned pos = 0;
        memset(data, 0, 16 * (2 + 2 * 4096) + 64);
        for (s = 0; s < 16; s++) {
            const RENT *found = NULL;
            for (k = 0; k < NRENT; k++)
                if (((rents[k].id >> 4) + 1) == blocks[b] && (rents[k].id & 15) == s) found = &rents[k];
            if (found) {
                unsigned j;
                *(WORD *)(data + pos) = (WORD)found->len;
                pos += 2;
                for (j = 0; j < found->len; j++) {
                    *(WORD *)(data + pos) = (WORD)rchar(found, j);
                    pos += 2;
                }
            } else {
                *(WORD *)(data + pos) = 0;
                pos += 2;
            }
        }
        if (!UpdateResourceA(h, MAKEINTRESOURCEA(6), MAKEINTRESOURCEA(blocks[b]), 0, data, pos))
            failed = 1;
    }
    if (!EndUpdateResourceA(h, failed)) failed = 1;
    free(data);
    if (failed) { DeleteFileA(res_path); return 0; }
    res_mod = LoadLibraryExA(res_path, NULL, LOAD_LIBRARY_AS_DATAFILE);
    return res_mod != NULL;
}

static void res_one(const char *nm, RES_FN fn, int isvar, UINT id, HINSTANCE h, const char *hlabel)
{
    V out;
    HRESULT hr;
    DWORD err;
    sent(&out);
    SetLastError(0xdeadbeef);
    hr = fn(h, id, &out);
    err = GetLastError();
    printf("%s: id=%08x hinst=%s hr=%08x err=%08x ", nm, id, hlabel, (unsigned)hr, (unsigned)err);
    if (unch(&out)) {
        printf("unchanged\n");
        return;
    }
    if (out.vt == VT_BSTR || out.vt == VT_LPWSTR) {
        const WCHAR *s = out.vt == VT_BSTR ? out.u.bstrVal : out.u.pwszVal;
        int n = s ? wlen(s) : 0;
        printf("vt=%04x len=%u", out.vt, (unsigned)n);
        if (n) printf(" first=%04x last=%04x", (unsigned)s[0], (unsigned)s[n - 1]);
        printf("\n");
    } else {
        pv(&out);
        printf("\n");
    }
    clear_v(&out, isvar);
}

static void run_res(const char *nm, int isvar)
{
    RES_FN fn = (RES_FN)getf(nm);
    static const UINT ids[] = {0, 1, 2, 3, 15, 16, 17, 32, 48, 64, 80, 96, 112, 0xffff, 0x10000, 0x10001};
    unsigned i;
    if (!fn || skip(nm)) return;
    if (!res_mod) {
        printf("%s: resource file unavailable\n", nm);
        return;
    }
    for (i = 0; i < sizeof ids / sizeof ids[0]; i++) res_one(nm, fn, isvar, ids[i], res_mod, "module");
    res_one(nm, fn, isvar, 0, NULL, "null");
    res_one(nm, fn, isvar, 16, NULL, "null");
    res_one(nm, fn, isvar, 0, GetModuleHandleA(NULL), "exe");
    res_one(nm, fn, isvar, 16, GetModuleHandleA(NULL), "exe");
}

/* ---- ClearVariantArray ---- */

typedef void (WINAPI *CLR_FN)(V *, UINT);

static void run_clear(void)
{
    const char *nm = "ClearVariantArray";
    CLR_FN fn = (CLR_FN)getf(nm);
    V arr[3];
    unsigned i;
    if (!fn || skip(nm)) return;
    memset(arr, 0, sizeof arr);
    arr[0] = mk_scalar_s(VT_BSTR, L"12");
    arr[1] = mk_array(VT_I4, 2, V2);
    arr[2] = mk_scalar(VT_I4);
    fn(arr, 3);
    printf("%s: n=3 after:", nm);
    for (i = 0; i < 3; i++) printf(" vt=%04x", arr[i].vt);
    printf("\n");
    fn(arr, 0);
    printf("%s: n=0 ok\n", nm);
    fn(NULL, 0);
    printf("%s: null n=0 ok\n", nm);
}

int main(void)
{
    unsigned i;
    setvbuf(stdout, NULL, _IONBF, 0);
    prop = LoadLibraryA("propsys.dll");
    if (!prop) {
        printf("propsys: missing\n");
        return 1;
    }
    gVC = (CLEAR_FN)GetProcAddress(LoadLibraryA("oleaut32.dll"), "VariantClear");
    gPVC = (CLEAR_FN)GetProcAddress(LoadLibraryA("ole32.dll"), "PropVariantClear");
    for (i = 0; i < NFAM; i++) {
        if (PART & 1) run_init(&fams[i]);
        if (fams[i].vt == VT_FILETIME) continue;
        if (PART & 2) run_to(&fams[i], 0);
        if (PART & 2) run_to(&fams[i], 1);
        if (PART & 2) run_elem(&fams[i]);
    }
    if (PART & 4) run_pve();
    if (PART & 4) run_pvv();
    if (PART & 4) run_vae();
    if (PART & 8) run_strret("InitPropVariantFromStrRet", 0);
    if (PART & 8) run_strret("InitVariantFromStrRet", 1);
    if (!(PART & 16)) goto clear_part;
    if (make_res()) {
        run_res("InitPropVariantFromResource", 0);
        run_res("InitVariantFromResource", 1);
        FreeLibrary(res_mod);
        DeleteFileA(res_path);
    } else {
        printf("InitPropVariantFromResource: resource file unavailable\n");
        printf("InitVariantFromResource: resource file unavailable\n");
    }
clear_part:
    if (PART & 32) run_clear();
    return 0;
}
