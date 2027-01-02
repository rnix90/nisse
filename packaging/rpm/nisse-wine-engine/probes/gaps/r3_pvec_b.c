/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Tests PropVariantTo*Vector(Alloc) and PropVariantToStringVectorAlloc from
 * propsys.dll on inputs a real program can pass: empty vectors with no buffer,
 * NULL strings in vectors and in scalars, safe arrays with a lower bound of 1,
 * and two-dimensional safe arrays.
 */
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>

typedef HRESULT (WINAPI *vec_fn)(const PROPVARIANT *, void *, ULONG, ULONG *);
typedef HRESULT (WINAPI *alloc_fn)(const PROPVARIANT *, void **, ULONG *);

static HMODULE propsys;

static void print_hr(const char *name, HRESULT hr, ULONG cnt)
{
    printf("%s: 0x%08lx n=%lu", name, (unsigned long)hr, (unsigned long)cnt);
}

static void print_i32s(const LONG *p, ULONG n)
{
    ULONG i;

    printf(" [");
    for (i = 0; i < n; i++)
        printf(i ? ",%ld" : "%ld", (long)p[i]);
    printf("]");
}

static void print_strs(WCHAR **p, ULONG n)
{
    ULONG i;

    printf(" [");
    for (i = 0; i < n; i++)
    {
        if (i) printf(",");
        if (p[i]) printf("\"%ls\"", p[i]);
        else printf("NULL");
    }
    printf("]");
}

/* Frees a vector made by a ...VectorAlloc function with n elements of strings. */
static void free_strs(WCHAR **p, ULONG n)
{
    ULONG i;

    if (!p) return;
    for (i = 0; i < n; i++)
        CoTaskMemFree(p[i]);
    CoTaskMemFree(p);
}

/* An empty Int32 vector with no element pointer, given no buffer and no size. */
static void case_empty_int32(void)
{
    vec_fn vf = (vec_fn)GetProcAddress(propsys, "PropVariantToInt32Vector");
    alloc_fn af = (alloc_fn)GetProcAddress(propsys, "PropVariantToInt32VectorAlloc");
    PROPVARIANT pv;
    ULONG cnt = 0xdeadbeef;
    void *p = NULL;
    HRESULT hr;

    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_VECTOR | VT_I4;
    pv.cai.cElems = 0;
    pv.cai.pElems = NULL;
    hr = vf(&pv, NULL, 0, &cnt);
    print_hr("empty Int32Vector", hr, cnt);
    printf("\n");
    cnt = 0xdeadbeef;
    hr = af(&pv, &p, &cnt);
    print_hr("empty Int32VectorAlloc", hr, cnt);
    printf(" ptr=%s\n", p ? "set" : "nil");
    CoTaskMemFree(p);
}

/* An empty Boolean vector with no buffer and no size. */
static void case_empty_bool(void)
{
    vec_fn vf = (vec_fn)GetProcAddress(propsys, "PropVariantToBooleanVector");
    PROPVARIANT pv;
    ULONG cnt = 0xdeadbeef;
    HRESULT hr;

    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_VECTOR | VT_BOOL;
    pv.cabool.cElems = 0;
    pv.cabool.pElems = NULL;
    hr = vf(&pv, NULL, 0, &cnt);
    print_hr("empty BooleanVector", hr, cnt);
    printf("\n");
}

/* A scalar BSTR that is NULL. */
static void case_null_scalar_bstr(void)
{
    alloc_fn af = (alloc_fn)GetProcAddress(propsys, "PropVariantToStringVectorAlloc");
    PROPVARIANT pv;
    WCHAR **p = NULL;
    ULONG cnt = 0xdeadbeef;
    HRESULT hr;

    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_BSTR;
    pv.bstrVal = NULL;
    hr = af(&pv, (void **)&p, &cnt);
    print_hr("StringVectorAlloc null BSTR", hr, cnt);
    if (SUCCEEDED(hr)) print_strs(p, cnt);
    printf("\n");
    free_strs(p, cnt);
}

/* A one-dimensional Int32 safe array whose lower bound is 1. */
static void case_lbound1_int32(void)
{
    vec_fn vf = (vec_fn)GetProcAddress(propsys, "PropVariantToInt32Vector");
    alloc_fn af = (alloc_fn)GetProcAddress(propsys, "PropVariantToInt32VectorAlloc");
    SAFEARRAYBOUND b;
    SAFEARRAY *sa;
    LONG *data = NULL;
    LONG buf[4] = {0, 0, 0, 0};
    PROPVARIANT pv;
    void *p = NULL;
    ULONG cnt = 0xdeadbeef;
    HRESULT hr;

    b.cElements = 2;
    b.lLbound = 1;
    sa = SafeArrayCreate(VT_I4, 1, &b);
    if (!sa) return;
    if (SafeArrayAccessData(sa, (void **)&data) == S_OK)
    {
        data[0] = 7;
        data[1] = 8;
        SafeArrayUnaccessData(sa);
    }
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_ARRAY | VT_I4;
    pv.parray = sa;
    hr = vf(&pv, buf, 4, &cnt);
    print_hr("lbound1 Int32Vector", hr, cnt);
    if (SUCCEEDED(hr)) print_i32s(buf, cnt);
    printf("\n");
    cnt = 0xdeadbeef;
    hr = af(&pv, &p, &cnt);
    print_hr("lbound1 Int32VectorAlloc", hr, cnt);
    if (SUCCEEDED(hr)) print_i32s(p, cnt);
    printf("\n");
    CoTaskMemFree(p);
    SafeArrayDestroy(sa);
}

/* A string safe array of BSTRs whose lower bound is 1. */
static void case_lbound1_bstr(void)
{
    alloc_fn af = (alloc_fn)GetProcAddress(propsys, "PropVariantToStringVectorAlloc");
    SAFEARRAYBOUND b;
    SAFEARRAY *sa;
    BSTR *data = NULL;
    PROPVARIANT pv;
    WCHAR **p = NULL;
    ULONG cnt = 0xdeadbeef;
    HRESULT hr;

    b.cElements = 2;
    b.lLbound = 1;
    sa = SafeArrayCreate(VT_BSTR, 1, &b);
    if (!sa) return;
    if (SafeArrayAccessData(sa, (void **)&data) == S_OK)
    {
        data[0] = SysAllocString(L"abc");
        data[1] = SysAllocString(L"de");
        SafeArrayUnaccessData(sa);
    }
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_ARRAY | VT_BSTR;
    pv.parray = sa;
    hr = af(&pv, (void **)&p, &cnt);
    print_hr("lbound1 StringVectorAlloc", hr, cnt);
    if (SUCCEEDED(hr)) print_strs(p, cnt);
    printf("\n");
    free_strs(p, cnt);
    SafeArrayDestroy(sa);
}

/* A two-dimensional Int32 safe array with two elements. */
static void case_two_dim_int32(void)
{
    alloc_fn af = (alloc_fn)GetProcAddress(propsys, "PropVariantToInt32VectorAlloc");
    SAFEARRAYBOUND b[2];
    SAFEARRAY *sa;
    PROPVARIANT pv;
    void *p = NULL;
    ULONG cnt = 0xdeadbeef;
    HRESULT hr;

    b[0].cElements = 2;
    b[0].lLbound = 0;
    b[1].cElements = 1;
    b[1].lLbound = 0;
    sa = SafeArrayCreate(VT_I4, 2, b);
    if (!sa) return;
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_ARRAY | VT_I4;
    pv.parray = sa;
    hr = af(&pv, &p, &cnt);
    print_hr("two-dim Int32VectorAlloc", hr, cnt);
    printf(" ptr=%s\n", p ? "set" : "nil");
    CoTaskMemFree(p);
    SafeArrayDestroy(sa);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    propsys = LoadLibraryA("propsys.dll");
    if (!propsys)
    {
        printf("propsys.dll missing\n");
        return 0;
    }
    case_empty_int32();
    case_empty_bool();
    case_null_scalar_bstr();
    case_lbound1_int32();
    case_lbound1_bstr();
    case_two_dim_int32();
    FreeLibrary(propsys);
    return 0;
}
