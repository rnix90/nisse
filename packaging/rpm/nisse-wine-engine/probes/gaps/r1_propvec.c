/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests the propsys vector, element and count helpers of propvarutil.h. */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* Element kinds of the vector and element helpers. */
enum elem_kind
{
    EK_BOOL,
    EK_I16,
    EK_U16,
    EK_I32,
    EK_U32,
    EK_I64,
    EK_U64,
    EK_DBL,
    EK_FT,
    EK_COUNT
};

static const char *const elem_getter_name[EK_COUNT] =
{
    "PropVariantGetBooleanElem",
    "PropVariantGetInt16Elem",
    "PropVariantGetUInt16Elem",
    "PropVariantGetInt32Elem",
    "PropVariantGetUInt32Elem",
    "PropVariantGetInt64Elem",
    "PropVariantGetUInt64Elem",
    "PropVariantGetDoubleElem",
    "PropVariantGetFileTimeElem"
};

static const char *const vector_init_name[EK_COUNT] =
{
    "InitPropVariantFromBooleanVector",
    "InitPropVariantFromInt16Vector",
    "InitPropVariantFromUInt16Vector",
    "InitPropVariantFromInt32Vector",
    "InitPropVariantFromUInt32Vector",
    "InitPropVariantFromInt64Vector",
    "InitPropVariantFromUInt64Vector",
    "InitPropVariantFromDoubleVector",
    "InitPropVariantFromFileTimeVector"
};

/* Prototypes of the functions under test, as in propvarutil.h. */
typedef void (WINAPI *pfn_clear_array)(PROPVARIANT *, UINT);
typedef HRESULT (WINAPI *pfn_init_ft)(const FILETIME *, PROPVARIANT *);
typedef HRESULT (WINAPI *pfn_init_vec)(const void *, ULONG, PROPVARIANT *);
typedef HRESULT (WINAPI *pfn_init_str_vec)(PCWSTR, PROPVARIANT *);
typedef ULONG (WINAPI *pfn_pv_count)(const PROPVARIANT *);
typedef ULONG (WINAPI *pfn_v_count)(const VARIANT *);
typedef HRESULT (WINAPI *pfn_get_str)(const PROPVARIANT *, ULONG, WCHAR **);
typedef HRESULT (WINAPI *pfn_get_elem)(const PROPVARIANT *, ULONG, void *);

/* Value buffer used for every element getter. */
union elem_val
{
    BOOL b;
    SHORT i16;
    USHORT u16;
    LONG i32;
    ULONG u32;
    LONGLONG i64;
    ULONGLONG u64;
    DOUBLE dbl;
    FILETIME ft;
};

static pfn_clear_array p_ClearPropVariantArray;
static pfn_init_ft p_InitPropVariantFromFileTime;
static pfn_init_str_vec p_InitPropVariantFromStringAsVector;
static pfn_pv_count p_PropVariantGetElementCount;
static pfn_v_count p_VariantGetElementCount;
static pfn_get_str p_PropVariantGetStringElem;
static pfn_init_vec init_vec_fn[EK_COUNT];
static pfn_get_elem get_elem_fn[EK_COUNT];

/* Sentinel that the string getter must leave in ret when it fails. */
static WCHAR sentinel_text[] = L"";

static FARPROC load_fn(HMODULE mod, const char *name)
{
    FARPROC fn = GetProcAddress(mod, name);

    if (!fn)
        printf("%s: missing\n", name);
    return fn;
}

static void print_wide(const WCHAR *w)
{
    putchar('"');
    for (; *w; w++)
        putchar((char)*w);
    putchar('"');
}

static WCHAR *dup_wide(const WCHAR *s)
{
    WCHAR *copy = CoTaskMemAlloc((wcslen(s) + 1) * sizeof(WCHAR));

    if (copy)
        wcscpy(copy, s);
    return copy;
}

/* Prints an unsigned 64-bit value in decimal. */
static void put_u64(ULONGLONG v)
{
    char buf[24];
    int n = 0;

    do
    {
        buf[n++] = (char)('0' + (int)(v % 10));
        v /= 10;
    } while (v);
    while (n)
        putchar(buf[--n]);
}

static void print_elem(enum elem_kind k, const union elem_val *v)
{
    switch (k)
    {
    case EK_BOOL: printf("%ld", (long)v->b); break;
    case EK_I16: printf("%d", (int)v->i16); break;
    case EK_U16: printf("%u", (unsigned int)v->u16); break;
    case EK_I32: printf("%ld", (long)v->i32); break;
    case EK_U32: printf("%lu", (unsigned long)v->u32); break;
    case EK_I64:
        if (v->i64 < 0)
        {
            putchar('-');
            put_u64(0 - (ULONGLONG)v->i64);
        }
        else
            put_u64((ULONGLONG)v->i64);
        break;
    case EK_U64: put_u64(v->u64); break;
    case EK_DBL: printf("%.4f", v->dbl); break;
    case EK_FT:
        printf("%08lX:%08lX", (unsigned long)v->ft.dwHighDateTime,
               (unsigned long)v->ft.dwLowDateTime);
        break;
    default: break;
    }
}

/* Calls the getter for kind k; the output is zeroed first, so a failure shows what was left. */
static HRESULT get_elem(enum elem_kind k, const PROPVARIANT *pv, ULONG idx, union elem_val *out)
{
    memset(out, 0, sizeof(*out));
    return get_elem_fn[k](pv, idx, out);
}

/* Vector init of kind k with inputs described by text; prints count and each element. */
static void vector_case(enum elem_kind k, const char *text, const void *src, ULONG n)
{
    PROPVARIANT pv;
    union elem_val v;
    HRESULT hr;
    ULONG count = 0, i;

    memset(&pv, 0, sizeof(pv));
    hr = init_vec_fn[k](src, n, &pv);
    printf("%s: %s: hr=0x%08lX", vector_init_name[k], text, (unsigned long)hr);
    if (SUCCEEDED(hr))
    {
        count = p_PropVariantGetElementCount(&pv);
        printf(" vt=0x%X count=%lu elems=[", (unsigned int)pv.vt, (unsigned long)count);
        for (i = 0; i < count; i++)
        {
            HRESULT eh = get_elem(k, &pv, i, &v);

            if (i)
                putchar(',');
            if (SUCCEEDED(eh))
                print_elem(k, &v);
            else
                printf("err0x%08lX", (unsigned long)eh);
        }
        printf("]");
        hr = get_elem(k, &pv, count, &v);
        printf(" past end: hr=0x%08lX value=", (unsigned long)hr);
        print_elem(k, &v);
    }
    printf("\n");
    PropVariantClear(&pv);
}

/* The four standard inputs for each vector kind. */
static void vector_cases(enum elem_kind k, const void *src, ULONG n, const char *text)
{
    char label[128];

    if (!init_vec_fn[k])
        return;
    sprintf(label, "%s count %lu", text, (unsigned long)n);
    vector_case(k, label, src, n);
    sprintf(label, "NULL count %lu", (unsigned long)n);
    vector_case(k, label, NULL, n);
    vector_case(k, "count 0", src, 0);
    vector_case(k, "NULL count 0", NULL, 0);
    sprintf(label, "%s count 1", text);
    vector_case(k, label, src, 1);
}

/* Reads a vector built by the init function: the last index, one past it, and the first. */
static void getter_vector_case(enum elem_kind k, const void *src, ULONG n)
{
    PROPVARIANT pv;
    union elem_val v;
    HRESULT hr;
    ULONG idx[3];
    int i;

    if (!get_elem_fn[k] || !init_vec_fn[k])
        return;
    memset(&pv, 0, sizeof(pv));
    hr = init_vec_fn[k](src, n, &pv);
    if (FAILED(hr))
    {
        printf("%s: vector of %lu: init hr=0x%08lX\n", elem_getter_name[k], (unsigned long)n,
               (unsigned long)hr);
        return;
    }
    idx[0] = n - 1;
    idx[1] = n;
    idx[2] = 0;
    for (i = 0; i < 3; i++)
    {
        hr = get_elem(k, &pv, idx[i], &v);
        printf("%s: VT_VECTOR vt=0x%X count %lu index %lu: hr=0x%08lX value=", elem_getter_name[k],
               (unsigned int)pv.vt, (unsigned long)n, (unsigned long)idx[i], (unsigned long)hr);
        print_elem(k, &v);
        printf("\n");
    }
    PropVariantClear(&pv);
}

/* Builds a scalar PROPVARIANT of the type of kind k. */
static void make_scalar(PROPVARIANT *pv, enum elem_kind k)
{
    memset(pv, 0, sizeof(*pv));
    switch (k)
    {
    case EK_BOOL: pv->vt = VT_BOOL; pv->boolVal = VARIANT_TRUE; break;
    case EK_I16: pv->vt = VT_I2; pv->iVal = -7; break;
    case EK_U16: pv->vt = VT_UI2; pv->uiVal = 7; break;
    case EK_I32: pv->vt = VT_I4; pv->lVal = -70000; break;
    case EK_U32: pv->vt = VT_UI4; pv->ulVal = 70000; break;
    case EK_I64: pv->vt = VT_I8; pv->hVal.QuadPart = -9; break;
    case EK_U64: pv->vt = VT_UI8; pv->uhVal.QuadPart = 9; break;
    case EK_DBL: pv->vt = VT_R8; pv->dblVal = 2.5; break;
    case EK_FT:
        pv->vt = VT_FILETIME;
        pv->filetime.dwLowDateTime = 0x11111111;
        pv->filetime.dwHighDateTime = 0x01000000;
        break;
    default: break;
    }
}

/* A scalar must be read with index 0 by its own getter; other indexes and other getters fail. */
static void scalar_case(enum elem_kind k)
{
    enum elem_kind wrong = (k == EK_I32) ? EK_I16 : EK_I32;
    PROPVARIANT pv;
    union elem_val v;
    HRESULT hr;

    if (!get_elem_fn[k])
        return;
    make_scalar(&pv, k);
    hr = get_elem(k, &pv, 0, &v);
    printf("%s: scalar vt=0x%X index 0: hr=0x%08lX value=", elem_getter_name[k],
           (unsigned int)pv.vt, (unsigned long)hr);
    print_elem(k, &v);
    printf("\n");

    hr = get_elem(k, &pv, 1, &v);
    printf("%s: scalar vt=0x%X index 1: hr=0x%08lX value=", elem_getter_name[k],
           (unsigned int)pv.vt, (unsigned long)hr);
    print_elem(k, &v);
    printf("\n");

    hr = get_elem(wrong, &pv, 0, &v);
    printf("%s: scalar vt=0x%X index 0: hr=0x%08lX value=", elem_getter_name[wrong],
           (unsigned int)pv.vt, (unsigned long)hr);
    print_elem(wrong, &v);
    printf("\n");
}

static void test_clear_array(void)
{
    PROPVARIANT arr[6], zero;
    PROPVARIANT none[1];
    SAFEARRAY *sa;
    LONG idx;
    UINT i;
    BSTR bstr;
    static const char *const names[6] =
    {
        "VT_LPWSTR", "VT_I4", "VT_VECTOR|VT_LPWSTR", "VT_BSTR", "VT_EMPTY", "VT_ARRAY|VT_I4"
    };

    if (!p_ClearPropVariantArray)
        return;
    memset(&zero, 0, sizeof(zero));
    memset(arr, 0, sizeof(arr));

    /* A string, a long, a vector of two strings, a BSTR, an empty value, and a safe array. */
    arr[0].vt = VT_LPWSTR;
    arr[0].pwszVal = dup_wide(L"abc");
    arr[1].vt = VT_I4;
    arr[1].lVal = 42;
    arr[2].vt = VT_VECTOR | VT_LPWSTR;
    arr[2].calpwstr.cElems = 2;
    arr[2].calpwstr.pElems = CoTaskMemAlloc(2 * sizeof(WCHAR *));
    arr[2].calpwstr.pElems[0] = dup_wide(L"x");
    arr[2].calpwstr.pElems[1] = dup_wide(L"yz");
    arr[3].vt = VT_BSTR;
    arr[3].bstrVal = SysAllocString(L"bst");
    arr[4].vt = VT_EMPTY;
    sa = SafeArrayCreateVector(VT_I4, 0, 4);
    arr[5].vt = VT_ARRAY | VT_I4;
    arr[5].parray = sa;

    p_ClearPropVariantArray(arr, 6);
    for (i = 0; i < 6; i++)
        printf("ClearPropVariantArray: 6 values, element %u (%s): vt after=0x%X, all zero=%s\n",
               i, names[i], (unsigned int)arr[i].vt,
               memcmp(&arr[i], &zero, sizeof(zero)) == 0 ? "yes" : "no");

    /* Count 0 leaves the values alone. */
    memset(none, 0, sizeof(none));
    none[0].vt = VT_LPWSTR;
    none[0].pwszVal = dup_wide(L"keep");
    p_ClearPropVariantArray(none, 0);
    printf("ClearPropVariantArray: count 0 with VT_LPWSTR: vt after=0x%X\n", (unsigned int)none[0].vt);
    PropVariantClear(none);

    /* Empty values and an array with no elements. */
    memset(arr, 0, sizeof(arr));
    arr[0].vt = VT_EMPTY;
    arr[1].vt = VT_EMPTY;
    sa = SafeArrayCreateVector(VT_BSTR, 0, 0);
    arr[2].vt = VT_ARRAY | VT_BSTR;
    arr[2].parray = sa;
    p_ClearPropVariantArray(arr, 3);
    printf("ClearPropVariantArray: 2 empty values and an empty VT_ARRAY|VT_BSTR: vt after=0x%X 0x%X 0x%X\n",
           (unsigned int)arr[0].vt, (unsigned int)arr[1].vt, (unsigned int)arr[2].vt);

    /* A vector of unsigned long and an array of two BSTR elements. */
    memset(arr, 0, sizeof(arr));
    arr[0].vt = VT_VECTOR | VT_UI4;
    arr[0].caul.cElems = 3;
    arr[0].caul.pElems = CoTaskMemAlloc(3 * sizeof(ULONG));
    arr[0].caul.pElems[0] = 1;
    arr[0].caul.pElems[1] = 2;
    arr[0].caul.pElems[2] = 3;
    sa = SafeArrayCreateVector(VT_BSTR, 0, 2);
    idx = 0;
    bstr = SysAllocString(L"one");
    SafeArrayPutElement(sa, &idx, bstr);
    SysFreeString(bstr);
    idx = 1;
    bstr = SysAllocString(L"two");
    SafeArrayPutElement(sa, &idx, bstr);
    SysFreeString(bstr);
    arr[1].vt = VT_ARRAY | VT_BSTR;
    arr[1].parray = sa;
    p_ClearPropVariantArray(arr, 2);
    printf("ClearPropVariantArray: VT_VECTOR|VT_UI4 of 3 and VT_ARRAY|VT_BSTR of 2: vt after=0x%X 0x%X, all zero=%s\n",
           (unsigned int)arr[0].vt, (unsigned int)arr[1].vt,
           memcmp(&arr[0], &zero, sizeof(zero)) == 0 &&
           memcmp(&arr[1], &zero, sizeof(zero)) == 0 ? "yes" : "no");
}

static void test_init_filetime(void)
{
    static const FILETIME ft = {0x12345678, 0x01CD1234};
    static const FILETIME zero_ft = {0, 0};
    static const FILETIME max_ft = {0xFFFFFFFF, 0xFFFFFFFF};
    static const FILETIME one_ft = {1, 0};
    static const FILETIME top_ft = {0, 0x80000000};
    static const struct
    {
        const char *label;
        const FILETIME *ft;
    } cases[5] =
    {
        {"{lo 0x12345678, hi 0x01CD1234}", &ft},
        {"{0, 0}", &zero_ft},
        {"{0xFFFFFFFF, 0xFFFFFFFF}", &max_ft},
        {"{1, 0}", &one_ft},
        {"{0, 0x80000000}", &top_ft}
    };
    PROPVARIANT pv;
    HRESULT hr;
    UINT i;

    if (!p_InitPropVariantFromFileTime)
        return;
    for (i = 0; i < 5; i++)
    {
        memset(&pv, 0, sizeof(pv));
        hr = p_InitPropVariantFromFileTime(cases[i].ft, &pv);
        printf("InitPropVariantFromFileTime: %s: hr=0x%08lX vt=0x%X filetime=%08lX:%08lX\n",
               cases[i].label, (unsigned long)hr, (unsigned int)pv.vt,
               (unsigned long)pv.filetime.dwHighDateTime,
               (unsigned long)pv.filetime.dwLowDateTime);
        PropVariantClear(&pv);
    }
}

static void test_vectors(void)
{
    static const BOOL bools[3] = {TRUE, FALSE, 2};
    static const SHORT i16[3] = {3, -1, 32767};
    static const USHORT u16[3] = {0, 7, 65535};
    static const LONG i32[3] = {-2, 0, 2147483647L};
    static const ULONG u32[3] = {0, 4294967295UL, 5};
    static const LONGLONG i64[3] = {-1, 0, 9000000000LL};
    static const ULONGLONG u64[3] = {0, 18446744073709551615ULL, 1};
    static const DOUBLE dbl[3] = {3.5, -2.25, 0.0};
    static const FILETIME fts[3] = {{0x12345678, 0x01CD1234}, {0, 0}, {0xFFFFFFFF, 0xFFFFFFFF}};

    vector_cases(EK_BOOL, bools, 3, "{TRUE,FALSE,2}");
    getter_vector_case(EK_BOOL, bools, 3);
    vector_cases(EK_I16, i16, 3, "{3,-1,32767}");
    getter_vector_case(EK_I16, i16, 3);
    vector_cases(EK_U16, u16, 3, "{0,7,65535}");
    getter_vector_case(EK_U16, u16, 3);
    vector_cases(EK_I32, i32, 3, "{-2,0,2147483647}");
    getter_vector_case(EK_I32, i32, 3);
    vector_cases(EK_U32, u32, 3, "{0,4294967295,5}");
    getter_vector_case(EK_U32, u32, 3);
    vector_cases(EK_I64, i64, 3, "{-1,0,9000000000}");
    getter_vector_case(EK_I64, i64, 3);
    vector_cases(EK_U64, u64, 3, "{0,18446744073709551615,1}");
    getter_vector_case(EK_U64, u64, 3);
    vector_cases(EK_DBL, dbl, 3, "{3.5,-2.25,0.0}");
    getter_vector_case(EK_DBL, dbl, 3);
    vector_cases(EK_FT, fts, 3, "{{lo 0x12345678,hi 0x01CD1234},{0,0},{max,max}}");
    getter_vector_case(EK_FT, fts, 3);
}

static void test_scalars(void)
{
    enum elem_kind k;

    for (k = EK_BOOL; k < EK_COUNT; k++)
        scalar_case(k);
}

static void string_vector_case(const WCHAR *input, const char *label)
{
    PROPVARIANT pv;
    WCHAR *s;
    HRESULT hr;
    ULONG count, i;

    if (!p_InitPropVariantFromStringAsVector)
        return;
    memset(&pv, 0, sizeof(pv));
    hr = p_InitPropVariantFromStringAsVector(input, &pv);
    printf("InitPropVariantFromStringAsVector: %s: hr=0x%08lX vt=0x%X", label,
           (unsigned long)hr, (unsigned int)pv.vt);
    if (SUCCEEDED(hr))
    {
        count = p_PropVariantGetElementCount(&pv);
        printf(" count=%lu elems=[", (unsigned long)count);
        for (i = 0; i < count; i++)
        {
            s = NULL;
            hr = p_PropVariantGetStringElem(&pv, i, &s);
            if (i)
                putchar(',');
            if (SUCCEEDED(hr))
            {
                print_wide(s);
                CoTaskMemFree(s);
            }
            else
                printf("err0x%08lX", (unsigned long)hr);
        }
        printf("]");
    }
    printf("\n");
    PropVariantClear(&pv);
}

static void test_string_vector(void)
{
    string_vector_case(L"a; b; c", "\"a; b; c\"");
    string_vector_case(L"  x ;; y  ", "\"  x ;; y  \"");
    string_vector_case(L"single", "\"single\"");
    string_vector_case(L"", "\"\"");
    string_vector_case(L";;", "\";;\"");
    string_vector_case(NULL, "NULL");
}

static void string_elem_case(const char *label, const PROPVARIANT *pv, ULONG idx)
{
    WCHAR *ret = sentinel_text;
    HRESULT hr;

    if (!p_PropVariantGetStringElem)
        return;
    hr = p_PropVariantGetStringElem(pv, idx, &ret);
    printf("PropVariantGetStringElem: %s vt=0x%X index %lu: hr=0x%08lX ret=",
           label, (unsigned int)pv->vt, (unsigned long)idx, (unsigned long)hr);
    if (ret == NULL)
        printf("NULL");
    else if (ret == sentinel_text)
        printf("unchanged");
    else
    {
        print_wide(ret);
        CoTaskMemFree(ret);
    }
    printf("\n");
}

static void test_string_elem(void)
{
    PROPVARIANT lpw, bstr_null, bstr_val, arr, i4, empty, vec;
    SAFEARRAY *sa;
    LONG idx;
    BSTR b;

    memset(&lpw, 0, sizeof(lpw));
    lpw.vt = VT_LPWSTR;
    lpw.pwszVal = dup_wide(L"abc");

    memset(&bstr_null, 0, sizeof(bstr_null));
    bstr_null.vt = VT_BSTR;
    bstr_null.bstrVal = NULL;

    memset(&bstr_val, 0, sizeof(bstr_val));
    bstr_val.vt = VT_BSTR;
    bstr_val.bstrVal = SysAllocString(L"bst");

    memset(&arr, 0, sizeof(arr));
    sa = SafeArrayCreateVector(VT_BSTR, 0, 2);
    idx = 0;
    b = SysAllocString(L"first");
    SafeArrayPutElement(sa, &idx, b);
    SysFreeString(b);
    idx = 1;
    b = SysAllocString(L"second");
    SafeArrayPutElement(sa, &idx, b);
    SysFreeString(b);
    arr.vt = VT_ARRAY | VT_BSTR;
    arr.parray = sa;

    memset(&i4, 0, sizeof(i4));
    i4.vt = VT_I4;
    i4.lVal = 5;

    memset(&empty, 0, sizeof(empty));
    empty.vt = VT_EMPTY;

    memset(&vec, 0, sizeof(vec));
    vec.vt = VT_LPWSTR | VT_VECTOR;
    vec.calpwstr.cElems = 2;
    vec.calpwstr.pElems = CoTaskMemAlloc(2 * sizeof(WCHAR *));
    vec.calpwstr.pElems[0] = dup_wide(L"v0");
    vec.calpwstr.pElems[1] = dup_wide(L"v1");

    string_elem_case("VT_LPWSTR", &lpw, 0);
    string_elem_case("VT_LPWSTR", &lpw, 1);
    string_elem_case("VT_BSTR NULL", &bstr_null, 0);
    string_elem_case("VT_BSTR", &bstr_val, 0);
    string_elem_case("VT_BSTR", &bstr_val, 1);
    string_elem_case("VT_ARRAY|VT_BSTR", &arr, 0);
    string_elem_case("VT_ARRAY|VT_BSTR", &arr, 1);
    string_elem_case("VT_ARRAY|VT_BSTR", &arr, 2);
    printf("MARK before vector string elem\n");
    string_elem_case("VT_VECTOR|VT_LPWSTR", &vec, 1);
    printf("MARK after vector string elem\n");
    string_elem_case("VT_VECTOR|VT_LPWSTR", &vec, 2);
    string_elem_case("VT_I4", &i4, 0);
    string_elem_case("VT_EMPTY", &empty, 0);

    PropVariantClear(&lpw);
    PropVariantClear(&bstr_null);
    PropVariantClear(&bstr_val);
    PropVariantClear(&arr);
    PropVariantClear(&vec);
}

static void count_case(const char *label, const PROPVARIANT *pv)
{
    printf("PropVariantGetElementCount: %s vt=0x%X: count=%lu\n", label,
           (unsigned int)pv->vt, (unsigned long)p_PropVariantGetElementCount(pv));
}

static void test_pv_count(void)
{
    PROPVARIANT pv;
    SAFEARRAY *sa;
    PROPVARIANT vec16, strvec;

    if (!p_PropVariantGetElementCount)
        return;

    memset(&pv, 0, sizeof(pv));
    count_case("VT_EMPTY", &pv);
    pv.vt = VT_NULL;
    count_case("VT_NULL", &pv);
    pv.vt = VT_I4;
    pv.lVal = 3;
    count_case("scalar", &pv);
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_LPWSTR;
    pv.pwszVal = dup_wide(L"abc");
    count_case("VT_LPWSTR", &pv);
    PropVariantClear(&pv);

    memset(&vec16, 0, sizeof(vec16));
    if (init_vec_fn[EK_I16])
    {
        static const SHORT five[5] = {1, 2, 3, 4, 5};

        init_vec_fn[EK_I16](five, 5, &vec16);
        count_case("VT_VECTOR|VT_I2 of 5", &vec16);
        PropVariantClear(&vec16);
        init_vec_fn[EK_I16](NULL, 0, &vec16);
        count_case("VT_VECTOR|VT_I2 of 0", &vec16);
        PropVariantClear(&vec16);
    }

    memset(&strvec, 0, sizeof(strvec));
    if (p_InitPropVariantFromStringAsVector)
    {
        p_InitPropVariantFromStringAsVector(L"p;q", &strvec);
        count_case("VT_VECTOR|VT_LPWSTR of 2", &strvec);
        PropVariantClear(&strvec);
    }

    memset(&pv, 0, sizeof(pv));
    sa = SafeArrayCreateVector(VT_I4, 0, 4);
    pv.vt = VT_ARRAY | VT_I4;
    pv.parray = sa;
    count_case("VT_ARRAY|VT_I4 of 4", &pv);
    PropVariantClear(&pv);

    memset(&pv, 0, sizeof(pv));
    sa = SafeArrayCreateVector(VT_I4, 0, 0);
    pv.vt = VT_ARRAY | VT_I4;
    pv.parray = sa;
    count_case("VT_ARRAY|VT_I4 of 0", &pv);
    PropVariantClear(&pv);
}

static void variant_count_case(const char *label, VARIANT *v)
{
    printf("VariantGetElementCount: %s vt=0x%X: count=%lu\n", label,
           (unsigned int)V_VT(v), (unsigned long)p_VariantGetElementCount(v));
}

static void test_variant_count(void)
{
    VARIANT v;
    SAFEARRAY *sa;

    if (!p_VariantGetElementCount)
        return;

    memset(&v, 0, sizeof(v));
    variant_count_case("VT_EMPTY", &v);
    V_VT(&v) = VT_I4;
    V_I4(&v) = 9;
    variant_count_case("VT_I4", &v);

    memset(&v, 0, sizeof(v));
    sa = SafeArrayCreateVector(VT_I4, 0, 4);
    V_VT(&v) = VT_ARRAY | VT_I4;
    V_ARRAY(&v) = sa;
    variant_count_case("VT_ARRAY|VT_I4 of 4", &v);
    SafeArrayDestroy(sa);

    memset(&v, 0, sizeof(v));
    sa = SafeArrayCreateVector(VT_I4, 0, 0);
    V_VT(&v) = VT_ARRAY | VT_I4;
    V_ARRAY(&v) = sa;
    variant_count_case("VT_ARRAY|VT_I4 of 0", &v);
    SafeArrayDestroy(sa);

    memset(&v, 0, sizeof(v));
    sa = SafeArrayCreateVector(VT_BSTR, 0, 2);
    V_VT(&v) = VT_ARRAY | VT_BSTR;
    V_ARRAY(&v) = sa;
    variant_count_case("VT_ARRAY|VT_BSTR of 2", &v);
    SafeArrayDestroy(sa);
}

int main(void)
{
    HMODULE propsys;
    enum elem_kind k;

    setvbuf(stdout, NULL, _IONBF, 0);
    propsys = LoadLibraryA("propsys.dll");
    if (!propsys)
    {
        printf("propsys.dll: missing\n");
        return 1;
    }

    p_ClearPropVariantArray = (pfn_clear_array)load_fn(propsys, "ClearPropVariantArray");
    p_InitPropVariantFromFileTime = (pfn_init_ft)load_fn(propsys, "InitPropVariantFromFileTime");
    p_InitPropVariantFromStringAsVector = (pfn_init_str_vec)load_fn(propsys, "InitPropVariantFromStringAsVector");
    p_PropVariantGetElementCount = (pfn_pv_count)load_fn(propsys, "PropVariantGetElementCount");
    p_VariantGetElementCount = (pfn_v_count)load_fn(propsys, "VariantGetElementCount");
    p_PropVariantGetStringElem = (pfn_get_str)load_fn(propsys, "PropVariantGetStringElem");
    for (k = EK_BOOL; k < EK_COUNT; k++)
    {
        init_vec_fn[k] = (pfn_init_vec)load_fn(propsys, vector_init_name[k]);
        get_elem_fn[k] = (pfn_get_elem)load_fn(propsys, elem_getter_name[k]);
    }

    test_clear_array();
    test_init_filetime();
    test_string_vector();
    test_string_elem();
    test_pv_count();
    test_variant_count();
    test_scalars();
    test_vectors();
    return 0;
}
