/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Second propsys element test: lower bounds, two-dimensional arrays, blanks in string lists, odd VARIANT_BOOL values. */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

typedef HRESULT (WINAPI *pfn_init_str_vec)(PCWSTR, PROPVARIANT *);
typedef ULONG (WINAPI *pfn_pv_count)(const PROPVARIANT *);
typedef ULONG (WINAPI *pfn_v_count)(const VARIANT *);
typedef HRESULT (WINAPI *pfn_get_bool)(const PROPVARIANT *, ULONG, BOOL *);
typedef HRESULT (WINAPI *pfn_get_i16)(const PROPVARIANT *, ULONG, SHORT *);
typedef HRESULT (WINAPI *pfn_get_i32)(const PROPVARIANT *, ULONG, LONG *);
typedef HRESULT (WINAPI *pfn_get_str)(const PROPVARIANT *, ULONG, WCHAR **);

static pfn_init_str_vec p_InitStr;
static pfn_pv_count p_PvCount;
static pfn_v_count p_VCount;
static pfn_get_bool p_GetBool;
static pfn_get_i16 p_GetI16;
static pfn_get_i32 p_GetI32;
static pfn_get_str p_GetStr;

static FARPROC load_fn(HMODULE mod, const char *name)
{
    FARPROC fn = GetProcAddress(mod, name);

    if (!fn)
        printf("%s: missing\n", name);
    return fn;
}

/* Prints the code units of a NUL terminated string in hex, so blanks and controls show. */
static void print_codes(const WCHAR *w)
{
    putchar('[');
    for (; *w; w++)
        printf(w[1] ? "%X," : "%X", (unsigned int)*w);
    putchar(']');
}

/* Splits a string with p_InitStr and prints every item. */
static void test_string_list(const WCHAR *input, const char *label)
{
    PROPVARIANT pv;
    HRESULT hr;
    ULONG i;

    memset(&pv, 0, sizeof(pv));
    hr = p_InitStr(input, &pv);
    printf("InitPropVariantFromStringAsVector: %s: hr=0x%08lX vt=0x%X", label, (unsigned long)hr, pv.vt);
    if (SUCCEEDED(hr) && (pv.vt & VT_VECTOR))
    {
        printf(" count=%lu", (unsigned long)pv.calpwstr.cElems);
        for (i = 0; i < pv.calpwstr.cElems; i++)
        {
            printf(" item%lu=", (unsigned long)i);
            print_codes(pv.calpwstr.pElems[i]);
        }
    }
    printf("\n");
    PropVariantClear(&pv);
}

/* Lower bound 5: the element getters and the string getter are compared. */
static void test_lower_bound(void)
{
    SAFEARRAY *sa, *sbs;
    SAFEARRAYBOUND bound = { 3, 5 };
    SAFEARRAYBOUND sbound = { 2, 5 };
    PROPVARIANT pv;
    LONG idx, i;
    LONG value;
    BSTR str;
    WCHAR *ret;
    HRESULT hr;

    sa = SafeArrayCreate(VT_I4, 1, &bound);
    for (idx = 5; idx < 8; idx++)
    {
        value = (idx - 4) * 10;
        SafeArrayPutElement(sa, &idx, &value);
    }
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_ARRAY | VT_I4;
    pv.parray = sa;
    printf("lower bound I4: count=%lu\n", (unsigned long)p_PvCount(&pv));
    for (i = 0; i < 4; i++)
    {
        value = -1;
        hr = p_GetI32(&pv, i, &value);
        printf("PropVariantGetInt32Elem: lbound 5 array idx %ld: hr=0x%08lX value=%ld\n", (long)i,
               (unsigned long)hr, (long)value);
    }
    SafeArrayDestroy(sa);

    sbs = SafeArrayCreate(VT_BSTR, 1, &sbound);
    str = SysAllocString(L"first");
    idx = 5;
    SafeArrayPutElement(sbs, &idx, str);
    SysFreeString(str);
    str = SysAllocString(L"second");
    idx = 6;
    SafeArrayPutElement(sbs, &idx, str);
    SysFreeString(str);
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_ARRAY | VT_BSTR;
    pv.parray = sbs;
    for (i = 0; i < 2; i++)
    {
        ret = NULL;
        hr = p_GetStr(&pv, i, &ret);
        printf("PropVariantGetStringElem: lbound 5 BSTR array idx %ld: hr=0x%08lX ret=", (long)i,
               (unsigned long)hr);
        if (SUCCEEDED(hr))
            print_codes(ret);
        printf("\n");
        CoTaskMemFree(ret);
    }
    SafeArrayDestroy(sbs);
}

/* Two dimensions (2 by 3): count and element reads in linear order. */
static void test_two_dim(void)
{
    SAFEARRAY *sa;
    SAFEARRAYBOUND bounds[2] = { { 2, 0 }, { 3, 0 } };
    LONG ix[2], value;
    PROPVARIANT pv;
    VARIANT v;
    LONG i;
    HRESULT hr;
    int r, c;

    sa = SafeArrayCreate(VT_I4, 2, bounds);
    for (r = 0; r < 2; r++)
        for (c = 0; c < 3; c++)
        {
            ix[0] = r;
            ix[1] = c;
            value = r * 3 + c + 1;
            SafeArrayPutElement(sa, ix, &value);
        }
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_ARRAY | VT_I4;
    pv.parray = sa;
    memset(&v, 0, sizeof(v));
    V_VT(&v) = VT_ARRAY | VT_I4;
    V_ARRAY(&v) = sa;
    printf("two dim I4: PropVariantGetElementCount=%lu VariantGetElementCount=%lu\n",
           (unsigned long)p_PvCount(&pv), (unsigned long)p_VCount(&v));
    for (i = 0; i < 7; i++)
    {
        value = -1;
        hr = p_GetI32(&pv, i, &value);
        printf("PropVariantGetInt32Elem: two dim idx %ld: hr=0x%08lX value=%ld\n", (long)i,
               (unsigned long)hr, (long)value);
    }
    SafeArrayDestroy(sa);
}

/* VARIANT_BOOL values other than -1 and 0, scalar and in a safe array. */
static void test_bool_odd(void)
{
    PROPVARIANT pv;
    SAFEARRAY *sa;
    VARIANT_BOOL vb;
    BOOL value;
    LONG idx;
    HRESULT hr;

    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_BOOL;
    pv.boolVal = 2;
    value = -1;
    hr = p_GetBool(&pv, 0, &value);
    printf("PropVariantGetBooleanElem: scalar VT_BOOL 2: hr=0x%08lX value=%ld\n", (unsigned long)hr, (long)value);

    sa = SafeArrayCreateVector(VT_BOOL, 0, 2);
    idx = 0;
    vb = VARIANT_TRUE;
    SafeArrayPutElement(sa, &idx, &vb);
    idx = 1;
    vb = VARIANT_FALSE;
    SafeArrayPutElement(sa, &idx, &vb);
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_ARRAY | VT_BOOL;
    pv.parray = sa;
    for (idx = 0; idx < 3; idx++)
    {
        value = -1;
        hr = p_GetBool(&pv, idx, &value);
        printf("PropVariantGetBooleanElem: VT_ARRAY|VT_BOOL idx %ld: hr=0x%08lX value=%ld\n", (long)idx,
               (unsigned long)hr, (long)value);
    }
    SafeArrayDestroy(sa);
}

/* Element getter of another type than the array holds, and of an empty array. */
static void test_mismatch(void)
{
    SAFEARRAY *sa;
    PROPVARIANT pv;
    SHORT s = -1;
    LONG l = -1;
    HRESULT hr;

    sa = SafeArrayCreateVector(VT_I4, 0, 2);
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_ARRAY | VT_I4;
    pv.parray = sa;
    hr = p_GetI16(&pv, 0, &s);
    printf("PropVariantGetInt16Elem: VT_ARRAY|VT_I4 idx 0: hr=0x%08lX value=%d\n", (unsigned long)hr, (int)s);
    SafeArrayDestroy(sa);

    sa = SafeArrayCreateVector(VT_I4, 0, 0);
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_ARRAY | VT_I4;
    pv.parray = sa;
    hr = p_GetI32(&pv, 0, &l);
    printf("PropVariantGetInt32Elem: empty VT_ARRAY|VT_I4 idx 0: hr=0x%08lX\n", (unsigned long)hr);
    SafeArrayDestroy(sa);
}

int main(void)
{
    HMODULE propsys;

    setvbuf(stdout, NULL, _IONBF, 0);
    propsys = LoadLibraryA("propsys.dll");
    if (!propsys)
    {
        printf("propsys.dll: missing\n");
        return 1;
    }
    p_InitStr = (pfn_init_str_vec)load_fn(propsys, "InitPropVariantFromStringAsVector");
    p_PvCount = (pfn_pv_count)load_fn(propsys, "PropVariantGetElementCount");
    p_VCount = (pfn_v_count)load_fn(propsys, "VariantGetElementCount");
    p_GetBool = (pfn_get_bool)load_fn(propsys, "PropVariantGetBooleanElem");
    p_GetI16 = (pfn_get_i16)load_fn(propsys, "PropVariantGetInt16Elem");
    p_GetI32 = (pfn_get_i32)load_fn(propsys, "PropVariantGetInt32Elem");
    p_GetStr = (pfn_get_str)load_fn(propsys, "PropVariantGetStringElem");
    if (!p_InitStr || !p_PvCount || !p_VCount || !p_GetBool || !p_GetI16 || !p_GetI32 || !p_GetStr)
        return 1;

    test_string_list(L"\tx\t;\r\ny\n", "tabs and CR LF");
    test_string_list(L"a\tb", "inner tab");
    test_string_list(L" \t ; \t ", "blank items");
    test_lower_bound();
    test_two_dim();
    test_bool_odd();
    test_mismatch();
    return 0;
}
