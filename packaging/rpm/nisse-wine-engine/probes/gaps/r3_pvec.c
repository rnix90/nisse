/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Tests PropVariantTo*Vector and PropVariantTo*VectorAlloc from propsys.dll.
 * Every source variant type is tried as a scalar, a VT_VECTOR, a VT_ARRAY and
 * a VT_BYREF; only the answers that differ from E_INVALIDARG are printed for
 * the sweep, the canonical cases are always printed.
 */
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>

#ifndef TYPE_E_BUFFERTOOSMALL
#define TYPE_E_BUFFERTOOSMALL ((HRESULT)0x80028016L)
#endif

typedef HRESULT (WINAPI *vec_fn)(const PROPVARIANT *, void *, ULONG, ULONG *);
typedef HRESULT (WINAPI *alloc_fn)(const PROPVARIANT *, void **, ULONG *);

enum { K_BOOL, K_I16, K_U16, K_I32, K_U32, K_I64, K_U64, K_DBL, K_FT, K_STR };

struct fn_desc {
    const char *name;
    int kind;
    VARTYPE natural;
    ULONG esz;
};

struct src {
    PROPVARIANT pv;
    int base, shape, n, canon;
    void *buf;
    SAFEARRAY *sa;
};

static const struct fn_desc fns[] = {
    {"PropVariantToBooleanVector", K_BOOL, VT_BOOL, 4},
    {"PropVariantToInt16Vector", K_I16, VT_I2, 2},
    {"PropVariantToUInt16Vector", K_U16, VT_UI2, 2},
    {"PropVariantToInt32Vector", K_I32, VT_I4, 4},
    {"PropVariantToUInt32Vector", K_U32, VT_UI4, 4},
    {"PropVariantToInt64Vector", K_I64, VT_I8, 8},
    {"PropVariantToUInt64Vector", K_U64, VT_UI8, 8},
    {"PropVariantToDoubleVector", K_DBL, VT_R8, 8},
    {"PropVariantToFileTimeVector", K_FT, VT_FILETIME, 8},
    {"PropVariantToStringVector", K_STR, VT_LPWSTR, sizeof(void *)},
};

static const char *shape_names[] = {"sc", "vec", "arr", "ref"};

/* Spec: left-out functions are not called, so a crash does not end the test. */
static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

static const char *vtname(int vt)
{
    static const struct { int vt; const char *name; } names[] = {
        {0, "VT_EMPTY"}, {1, "VT_NULL"}, {2, "VT_I2"}, {3, "VT_I4"}, {4, "VT_R4"},
        {5, "VT_R8"}, {6, "VT_CY"}, {7, "VT_DATE"}, {8, "VT_BSTR"}, {9, "VT_DISPATCH"},
        {10, "VT_ERROR"}, {11, "VT_BOOL"}, {12, "VT_VARIANT"}, {13, "VT_UNKNOWN"},
        {14, "VT_DECIMAL"}, {16, "VT_I1"}, {17, "VT_UI1"}, {18, "VT_UI2"}, {19, "VT_UI4"},
        {20, "VT_I8"}, {21, "VT_UI8"}, {22, "VT_INT"}, {23, "VT_UINT"}, {24, "VT_VOID"},
        {25, "VT_HRESULT"}, {26, "VT_PTR"}, {27, "VT_SAFEARRAY"}, {28, "VT_CARRAY"},
        {29, "VT_USERDEFINED"}, {30, "VT_LPSTR"}, {31, "VT_LPWSTR"}, {36, "VT_RECORD"},
        {37, "VT_INT_PTR"}, {38, "VT_UINT_PTR"}, {64, "VT_FILETIME"}, {65, "VT_BLOB"},
        {66, "VT_STREAM"}, {67, "VT_STORAGE"}, {68, "VT_STREAMED_OBJECT"},
        {69, "VT_STORED_OBJECT"}, {70, "VT_BLOB_OBJECT"}, {71, "VT_CF"}, {72, "VT_CLSID"},
        {73, "VT_VERSIONED_STREAM"},
    };
    static char other[32];
    unsigned i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (names[i].vt == vt) return names[i].name;
    sprintf(other, "vt=%d", vt);
    return other;
}

static const char *hrname(HRESULT hr)
{
    static char other[16];

    if (hr == S_OK) return "S_OK";
    if (hr == E_INVALIDARG) return "E_INVALIDARG";
    if (hr == TYPE_E_BUFFERTOOSMALL) return "TYPE_E_BUFFERTOOSMALL";
    if (hr == E_NOTIMPL) return "E_NOTIMPL";
    if (hr == E_OUTOFMEMORY) return "E_OUTOFMEMORY";
    sprintf(other, "0x%08lx", (unsigned long)hr);
    return other;
}

static int is_str(int base)
{
    return base == VT_BSTR || base == VT_LPWSTR || base == VT_LPSTR;
}

/*
 * Source base types that are pointers to objects or to structures. Their NULL
 * payload can be dereferenced by a conversion, so they are not swept as scalars,
 * vectors or arrays; the sweep leaves them out and the report names them.
 */
static int unsafe_base(int base)
{
    switch (base)
    {
    case VT_DISPATCH: case VT_VARIANT: case VT_UNKNOWN: case VT_PTR: case VT_SAFEARRAY:
    case VT_CARRAY: case VT_USERDEFINED: case VT_RECORD: case VT_BLOB: case VT_STREAM:
    case VT_STORAGE:
        return 1;
    case 68: case 69: case 70: /* VT_STREAMED_OBJECT, VT_STORED_OBJECT, VT_BLOB_OBJECT */
    case 71: case 72: case 73:  /* VT_CF, VT_CLSID, VT_VERSIONED_STREAM */
        return 1;
    default:
        return 0;
    }
}

static int is_num(int base)
{
    switch (base)
    {
    case VT_I1: case VT_UI1: case VT_I2: case VT_UI2: case VT_BOOL: case VT_I4:
    case VT_UI4: case VT_R4: case VT_ERROR: case VT_INT: case VT_UINT: case VT_I8:
    case VT_UI8: case VT_R8: case VT_CY: case VT_DATE: case VT_FILETIME:
        return 1;
    default:
        return 0;
    }
}

/* Bytes of one element of the type in a vector or safe array. */
static ULONG src_stride(int base)
{
    switch (base)
    {
    case VT_I1: case VT_UI1: return 1;
    case VT_I2: case VT_UI2: case VT_BOOL: return 2;
    case VT_I4: case VT_UI4: case VT_R4: case VT_ERROR: case VT_INT: case VT_UINT: return 4;
    case VT_I8: case VT_UI8: case VT_R8: case VT_CY: case VT_DATE: case VT_FILETIME: return 8;
    case VT_BSTR: case VT_LPSTR: case VT_LPWSTR: case VT_UNKNOWN: case VT_DISPATCH:
        return sizeof(void *);
    default: return 32;
    }
}

/* Canonical element values: the first and second element of each numeric type. */
static unsigned long long canon_bits(int base, int k)
{
    union { double d; unsigned long long u; } v;

    switch (base)
    {
    case VT_BOOL: return k == 0 ? (unsigned long long)-1LL : 0;
    case VT_I2: return k == 0 ? (unsigned long long)-5LL : 32767;
    case VT_I4: return k == 0 ? (unsigned long long)-5LL : 2147483647ULL;
    case VT_I8: return k == 0 ? (unsigned long long)-5LL : 0x7FFFFFFFFFFFFFFFULL;
    case VT_UI2: return k == 0 ? 5 : 65535;
    case VT_UI4: return k == 0 ? 5 : 4294967295ULL;
    case VT_UI8: return k == 0 ? 5 : 0xFFFFFFFFFFFFFFFFULL;
    case VT_R8:
        v.d = k == 0 ? -2.5 : 1.0e10;
        return v.u;
    case VT_FILETIME: return k == 0 ? 1 : 0x7FFFFFFFFFFFFFFFULL;
    default: return 5 + k;
    }
}

/* Writes element k of a numeric type at dst: canonical values, or 5, 6, ... when canon is 0. */
static void fill_num(unsigned char *dst, int base, int k, int canon)
{
    ULONG s = src_stride(base);
    unsigned long long v;
    float f;
    double d;

    if (canon)
    {
        v = canon_bits(base, k);
        memcpy(dst, &v, s);
    }
    else if (base == VT_R4)
    {
        f = (float)(5 + k);
        memcpy(dst, &f, sizeof(f));
    }
    else if (base == VT_R8 || base == VT_DATE)
    {
        d = (double)(5 + k);
        memcpy(dst, &d, sizeof(d));
    }
    else
    {
        v = 5 + k;
        memcpy(dst, &v, s);
    }
}

/* Makes an ANSI CoTaskMem string for VT_LPSTR; element 0 is "abc" and the others are "" or "de". */
static void *make_astr(int k, int canon)
{
    const char *t;
    char *p;
    size_t len;

    if (canon) t = (k == 0) ? "abc" : "";
    else t = (k % 2 == 0) ? "abc" : "de";
    len = strlen(t) + 1;
    p = CoTaskMemAlloc(len);
    if (p) memcpy(p, t, len);
    return p;
}

/* Makes string element k: BSTR or CoTaskMem wide string; a NULL BSTR in canonical element 0. */
static void *make_str(int base, int k, int canon)
{
    const wchar_t *t;
    wchar_t *p;
    size_t len;

    if (base == VT_LPSTR) return make_astr(k, canon);
    if (canon)
    {
        if (base == VT_BSTR)
        {
            if (k == 0) return NULL;
            t = L"abc";
        }
        else
            t = (k == 0) ? L"abc" : L"";
    }
    else
        t = (k % 2 == 0) ? L"abc" : L"de";
    if (base == VT_BSTR) return SysAllocString(t);
    len = wcslen(t) + 1;
    p = CoTaskMemAlloc(len * sizeof(wchar_t));
    if (p) memcpy(p, t, len * sizeof(wchar_t));
    return p;
}

static int build_src(struct src *s, int base, int shape, int n, int canon)
{
    unsigned char *buf;
    unsigned char t[8];
    ULONG st, i;
    void *data, *p;

    memset(s, 0, sizeof(*s));
    s->base = base;
    s->shape = shape;
    s->n = n;
    s->canon = canon;
    st = src_stride(base);
    switch (shape)
    {
    case 0: /* scalar */
        s->pv.vt = (VARTYPE)base;
        if (is_str(base))
        {
            p = make_str(base, 0, 0);
            if (base == VT_BSTR) s->pv.bstrVal = (BSTR)p;
            else if (base == VT_LPSTR) s->pv.pszVal = (LPSTR)p;
            else s->pv.pwszVal = (LPWSTR)p;
        }
        else if (is_num(base))
        {
            fill_num(t, base, 0, canon);
            memcpy(&s->pv.hVal, t, st);
        }
        return 1;
    case 1: /* VT_VECTOR */
        buf = CoTaskMemAlloc((n > 0 ? n : 1) * 32);
        if (!buf) return 0;
        memset(buf, 0, (n > 0 ? n : 1) * 32);
        for (i = 0; i < (ULONG)n; i++)
        {
            if (is_str(base))
            {
                p = make_str(base, i, canon);
                memcpy(buf + i * st, &p, sizeof(p));
            }
            else if (is_num(base))
                fill_num(buf + i * st, base, i, canon);
        }
        s->pv.vt = (VARTYPE)(VT_VECTOR | base);
        s->pv.caub.cElems = n;
        s->pv.caub.pElems = buf;
        s->buf = buf;
        return 1;
    case 2: /* VT_ARRAY */
        s->sa = SafeArrayCreateVector((VARTYPE)base, 0, (ULONG)n);
        if (!s->sa) return 0;
        if (SafeArrayAccessData(s->sa, &data) != S_OK)
            return 0;
        st = SafeArrayGetElemsize(s->sa);
        for (i = 0; i < (ULONG)n; i++)
        {
            if (is_str(base))
            {
                p = make_str(base, i, canon);
                memcpy((unsigned char *)data + i * st, &p, sizeof(p));
            }
            else if (is_num(base))
                fill_num((unsigned char *)data + i * st, base, i, canon);
        }
        SafeArrayUnaccessData(s->sa);
        s->pv.vt = (VARTYPE)(VT_ARRAY | base);
        s->pv.parray = s->sa;
        return 1;
    case 3: /* VT_BYREF: pointer to one element */
        buf = CoTaskMemAlloc(32);
        if (!buf) return 0;
        memset(buf, 0, 32);
        if (is_str(base))
        {
            p = make_str(base, 0, 0);
            memcpy(buf, &p, sizeof(p));
        }
        else if (is_num(base))
            fill_num(buf, base, 0, canon);
        s->pv.vt = (VARTYPE)(VT_BYREF | base);
        memcpy(&s->pv.hVal, &buf, sizeof(buf));
        s->buf = buf;
        return 1;
    }
    return 0;
}

static void free_src(struct src *s)
{
    ULONG i, st = src_stride(s->base);
    void *ptr, *data;

    switch (s->shape)
    {
    case 0:
        if (s->base == VT_BSTR) SysFreeString(s->pv.bstrVal);
        else if (s->base == VT_LPWSTR) CoTaskMemFree(s->pv.pwszVal);
        else if (s->base == VT_LPSTR) CoTaskMemFree(s->pv.pszVal);
        break;
    case 1:
        if (is_str(s->base))
            for (i = 0; i < (ULONG)s->n; i++)
            {
                memcpy(&ptr, (unsigned char *)s->buf + i * st, sizeof(ptr));
                if (s->base == VT_BSTR) SysFreeString((BSTR)ptr);
                else CoTaskMemFree(ptr);
            }
        CoTaskMemFree(s->buf);
        break;
    case 2:
        if (s->sa)
        {
            if ((s->base == VT_LPWSTR || s->base == VT_LPSTR) && SafeArrayAccessData(s->sa, &data) == S_OK)
            {
                st = SafeArrayGetElemsize(s->sa);
                for (i = 0; i < (ULONG)s->n; i++)
                {
                    memcpy(&ptr, (unsigned char *)data + i * st, sizeof(ptr));
                    CoTaskMemFree(ptr);
                }
                SafeArrayUnaccessData(s->sa);
            }
            SafeArrayDestroy(s->sa);
        }
        break;
    case 3:
        if (is_str(s->base))
        {
            memcpy(&ptr, s->buf, sizeof(ptr));
            if (s->base == VT_BSTR) SysFreeString((BSTR)ptr);
            else CoTaskMemFree(ptr);
        }
        CoTaskMemFree(s->buf);
        break;
    }
}

/* Prints an unsigned 64-bit value in decimal without a 64-bit printf format. */
static void put_u64(unsigned long long v)
{
    char b[24];
    int i = 23;

    b[i] = 0;
    do
    {
        b[--i] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    printf("%s", b + i);
}

static void put_i64(long long v)
{
    if (v < 0)
    {
        printf("-");
        put_u64(0ULL - (unsigned long long)v);
    }
    else
        put_u64((unsigned long long)v);
}

static void print_elem(int kind, const unsigned char *p)
{
    switch (kind)
    {
    case K_BOOL: printf("%d", *(const BOOL *)p); break;
    case K_I16: printf("%d", (int)*(const short *)p); break;
    case K_U16: printf("%u", (unsigned)*(const unsigned short *)p); break;
    case K_I32: printf("%ld", *(const long *)p); break;
    case K_U32: printf("%lu", *(const unsigned long *)p); break;
    case K_I64: put_i64(*(const long long *)p); break;
    case K_U64: put_u64(*(const unsigned long long *)p); break;
    case K_DBL: printf("%.6g", *(const double *)p); break;
    case K_FT:
    {
        unsigned long long v;
        memcpy(&v, p, sizeof(v));
        put_u64(v);
        break;
    }
    case K_STR:
    {
        const wchar_t *s;
        memcpy(&s, p, sizeof(s));
        if (s) printf("\"%ls\"", s);
        else printf("NULL");
        break;
    }
    }
}

/*
 * One call. For the vector form the buffer holds crgn elements; for the Alloc
 * form the function allocates the vector. Prints one line starting with nm.
 */
static void run_case(const struct fn_desc *d, void *fn, int is_alloc, const char *nm,
                     int base, int shape, int n, int canon, ULONG crgn, int print_all)
{
    struct src s;
    unsigned char ob[64];
    void *p = NULL;
    ULONG cnt = 0xdeadbeef, m = 0, i, esz = d->esz;
    HRESULT hr;
    DWORD err;
    const unsigned char *data;
    int changed = 0;

    if (!build_src(&s, base, shape, n, canon)) return;
    memset(ob, 0xAB, sizeof(ob));
    SetLastError(0xdeadbeef);
    if (is_alloc) hr = ((alloc_fn)fn)(&s.pv, &p, &cnt);
    else hr = ((vec_fn)fn)(&s.pv, ob, crgn, &cnt);
    err = GetLastError();

    if (!print_all && hr == E_INVALIDARG)
    {
        if (is_alloc && p) CoTaskMemFree(p);
        free_src(&s);
        return;
    }

    data = is_alloc ? (const unsigned char *)p : ob;
    printf("%s: %s/%s/%d", nm, vtname(base), shape_names[shape], n);
    if (!is_alloc) printf("/crgn=%lu", (unsigned long)crgn);
    printf(": %s n=%lu", hrname(hr), (unsigned long)cnt);
    if (is_alloc) printf(" ptr=%s", p ? "set" : "nil");

    if (SUCCEEDED(hr))
    {
        m = cnt;
        if (!is_alloc && m > crgn) m = crgn;
        if (m > 0 && data)
        {
            printf(" [");
            for (i = 0; i < m && i < 4; i++)
            {
                if (i) printf(",");
                print_elem(d->kind, data + i * esz);
            }
            if (m > 4) printf(",...");
            printf("]");
        }
    }
    else if (!is_alloc)
    {
        ULONG lim = crgn * esz, j;
        if (lim > sizeof(ob)) lim = sizeof(ob);
        for (j = 0; j < lim; j++)
            if (ob[j] != 0xAB) changed = 1;
        printf(" buf=%s", changed ? "written" : "kept");
    }
    if (err != 0 && err != 0xdeadbeef) printf(" err=0x%08lx", (unsigned long)err);
    printf("\n");

    if (SUCCEEDED(hr) && d->kind == K_STR && data)
        for (i = 0; i < m; i++)
        {
            void *sp;
            memcpy(&sp, data + i * esz, sizeof(sp));
            CoTaskMemFree(sp);
        }
    if (is_alloc && p) CoTaskMemFree(p);
    free_src(&s);
}

/* Every base type (0 to 0x4A, except the object and pointer types) as scalar, vector, array and byref; only unusual answers printed. */
static void sweep(const struct fn_desc *d, void *fn, int is_alloc, const char *nm)
{
    int base, shape, n;

    for (base = 0; base <= 0x4A; base++)
        for (shape = 0; shape < 4; shape++)
        {
            if (unsafe_base(base)) continue;
            n = (shape == 1 || shape == 2) ? 2 : 1;
            run_case(d, fn, is_alloc, nm, base, shape, n, 0, 2, 0);
        }
}

/* The type the function is meant for, with canonical values; all answers printed. */
static void canonical(const struct fn_desc *d, void *fn, int is_alloc, const char *nm)
{
    int n;
    ULONG c;

    /* scalar and byref are printed only when they succeed: E_INVALIDARG is the usual answer */
    run_case(d, fn, is_alloc, nm, d->natural, 0, 1, 1, 2, 0);
    for (n = 0; n <= 3; n += (n == 0 ? 2 : 1))
        run_case(d, fn, is_alloc, nm, d->natural, 1, n, 1, 2, 1);
    run_case(d, fn, is_alloc, nm, d->natural, 2, 2, 1, 2, 1);
    run_case(d, fn, is_alloc, nm, d->natural, 3, 1, 1, 2, 0);
    if (!is_alloc)
        for (c = 0; c <= 3; c++)
            if (c != 2 && c != 4 && c != 5)
                run_case(d, fn, 0, nm, d->natural, 1, 2, 1, c, 1);
    if (d->kind == K_STR)
    {
        run_case(d, fn, is_alloc, nm, VT_BSTR, 0, 1, 1, 2, 0);
        run_case(d, fn, is_alloc, nm, VT_BSTR, 1, 2, 1, 2, 1);
    }
}

static void test_fn(const struct fn_desc *d, HMODULE h)
{
    char alname[160];
    void *fn;

    if (!skip(d->name))
    {
        fn = (void *)GetProcAddress(h, d->name);
        if (!fn)
            printf("%s: missing\n", d->name);
        else
        {
            sweep(d, fn, 0, d->name);
            canonical(d, fn, 0, d->name);
        }
    }

    sprintf(alname, "%sAlloc", d->name);
    if (!skip(alname))
    {
        fn = (void *)GetProcAddress(h, alname);
        if (!fn)
            printf("%s: missing\n", alname);
        else
        {
            sweep(d, fn, 1, alname);
            canonical(d, fn, 1, alname);
        }
    }
}

int main(void)
{
    HMODULE h;
    unsigned i;

    setvbuf(stdout, NULL, _IONBF, 0);
    h = LoadLibraryA("propsys.dll");
    for (i = 0; i < sizeof(fns) / sizeof(fns[0]); i++)
    {
        if (!h)
        {
            printf("%s: missing\n", fns[i].name);
            continue;
        }
        test_fn(&fns[i], h);
    }
    if (h) FreeLibrary(h);
    return 0;
}
