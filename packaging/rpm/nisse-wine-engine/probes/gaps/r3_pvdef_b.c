/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests propsys conversions of text with signs, hex and 64-bit limits, of
   special doubles (NaN, infinity, 2^63), of DATE, CY and by-reference values. */

#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

typedef HRESULT (WINAPI *PV_TO_I32)(const PROPVARIANT *, LONG *);
typedef HRESULT (WINAPI *PV_TO_I64)(const PROPVARIANT *, LONGLONG *);
typedef HRESULT (WINAPI *PV_TO_U64)(const PROPVARIANT *, ULONGLONG *);
typedef HRESULT (WINAPI *PV_TO_BOOL)(const PROPVARIANT *, BOOL *);
typedef HRESULT (WINAPI *PV_TO_DBL)(const PROPVARIANT *, double *);
typedef LONG (WINAPI *PV_I32_DEF)(const PROPVARIANT *, LONG);
typedef LONGLONG (WINAPI *PV_I64_DEF)(const PROPVARIANT *, LONGLONG);
typedef BOOL (WINAPI *PV_BOOL_DEF)(const PROPVARIANT *, BOOL);
typedef double (WINAPI *PV_DBL_DEF)(const PROPVARIANT *, double);

static PV_TO_I32 p_i32;
static PV_TO_I64 p_i64;
static PV_TO_U64 p_u64;
static PV_TO_BOOL p_bool;
static PV_TO_DBL p_dbl;
static PV_I32_DEF p_i32d;
static PV_I64_DEF p_i64d;
static PV_BOOL_DEF p_boold;
static PV_DBL_DEF p_dbld;

/* Gets a function of propsys.dll by name; a missing one is reported. */
static void *load(const char *name) {
    HMODULE h = GetModuleHandleA("propsys.dll");
    void *f;

    if (!h) h = LoadLibraryA("propsys.dll");
    f = h ? (void *)GetProcAddress(h, name) : NULL;
    if (!f) printf("missing %s\n", name);
    return f;
}

/* Writes a 64-bit value as 16 hex digits, the same on every machine. */
static void hex64(char *out, ULONGLONG v) {
    sprintf(out, "%08lX%08lX", (unsigned long)(v >> 32), (unsigned long)(v & 0xFFFFFFFFUL));
}

/* Prints the results of every conversion of one value on one line. */
static void run(const char *label, const PROPVARIANT *pv) {
    char a[20], b[20], c[20];
    LONG l = 0;
    LONGLONG ll = 0;
    ULONGLONG ull = 0;
    BOOL bo = 0;
    double dv = 0, dd;
    HRESULT hr1, hr2, hr3, hr4, hr5;
    ULONGLONG db;

    hr1 = p_i32(pv, &l);
    hr2 = p_i64(pv, &ll);
    hr3 = p_u64(pv, &ull);
    hr4 = p_bool(pv, &bo);
    hr5 = p_dbl(pv, &dv);
    memcpy(&db, &dv, sizeof(db));
    hex64(a, (ULONGLONG)ll);
    hex64(b, ull);
    hex64(c, db);
    printf("%s: I32 %08lX %ld; I64 %08lX %s; U64 %08lX %s; BOOL %08lX %d; DBL %08lX %s; ",
           label, (unsigned long)hr1, (long)l, (unsigned long)hr2, a, (unsigned long)hr3, b,
           (unsigned long)hr4, (int)bo, (unsigned long)hr5, c);
    hex64(a, (ULONGLONG)p_i64d(pv, 77));
    dd = p_dbld(pv, -7.25);
    memcpy(&db, &dd, sizeof(db));
    hex64(b, db);
    printf("D32 %ld; D64 %s; DBOOL %d; DDBL %s\n", (long)p_i32d(pv, 77), a, (int)p_boold(pv, 42), b);
}

static PROPVARIANT mkw(const wchar_t *s) {
    PROPVARIANT p;
    memset(&p, 0, sizeof(p));
    p.vt = VT_BSTR;
    p.bstrVal = SysAllocString(s);
    return p;
}

static PROPVARIANT mka(const char *s) {
    PROPVARIANT p;
    memset(&p, 0, sizeof(p));
    p.vt = VT_LPSTR;
    p.pszVal = (char *)s;
    return p;
}

static PROPVARIANT mkr8(ULONGLONG bits) {
    PROPVARIANT p;
    memset(&p, 0, sizeof(p));
    p.vt = VT_R8;
    memcpy(&p.dblVal, &bits, sizeof(bits));
    return p;
}

int main(void) {
    PROPVARIANT p;
    BSTR bs;
    double dref = -2.5;
    VARIANT_BOOL vbool = VARIANT_TRUE;
    unsigned int fnanbits = 0x7FC00000;
    float fnan;

    p_i32 = (PV_TO_I32)load("PropVariantToInt32");
    p_i64 = (PV_TO_I64)load("PropVariantToInt64");
    p_u64 = (PV_TO_U64)load("PropVariantToUInt64");
    p_bool = (PV_TO_BOOL)load("PropVariantToBoolean");
    p_dbl = (PV_TO_DBL)load("PropVariantToDouble");
    p_i32d = (PV_I32_DEF)load("PropVariantToInt32WithDefault");
    p_i64d = (PV_I64_DEF)load("PropVariantToInt64WithDefault");
    p_boold = (PV_BOOL_DEF)load("PropVariantToBooleanWithDefault");
    p_dbld = (PV_DBL_DEF)load("PropVariantToDoubleWithDefault");
    memcpy(&fnan, &fnanbits, sizeof(fnan));

    /* Text: hex with a sign, 64-bit limits, exponents and words. */
    p = mkw(L"010"); run("BSTR 010", &p);
    p = mkw(L"-0x10"); run("BSTR -0x10", &p);
    p = mkw(L"-0"); run("BSTR -0", &p);
    p = mkw(L"9223372036854775808"); run("BSTR 2^63", &p);
    p = mkw(L"-9223372036854775808"); run("BSTR -2^63", &p);
    p = mkw(L"18446744073709551615"); run("BSTR 2^64-1", &p);
    p = mkw(L"18446744073709551616"); run("BSTR 2^64", &p);
    p = mkw(L"1e400"); run("BSTR 1e400", &p);
    p = mkw(L"1e-400"); run("BSTR 1e-400", &p);
    p = mkw(L".5"); run("BSTR .5", &p);
    p = mkw(L"nan"); run("BSTR nan", &p);
    p = mkw(L"inf"); run("BSTR inf", &p);
    p = mkw(L"-inf"); run("BSTR -inf", &p);
    p = mkw(L" true"); run("BSTR ' true'", &p);
    p = mkw(L"0x"); run("BSTR 0x", &p);
    p = mka("010"); run("LPSTR 010", &p);

    /* Doubles: NaN, infinity, the 64-bit limits and negative zero. */
    p = mkr8(0x7FF8000000000000ULL); run("VT_R8 NaN", &p);
    p = mkr8(0x7FF0000000000000ULL); run("VT_R8 +inf", &p);
    p = mkr8(0xFFF0000000000000ULL); run("VT_R8 -inf", &p);
    p = mkr8(0xC3E0000000000000ULL); run("VT_R8 -2^63", &p);
    p = mkr8(0x43E0000000000000ULL); run("VT_R8 2^63", &p);
    p = mkr8(0x8000000000000000ULL); run("VT_R8 -0.0", &p);
    memset(&p, 0, sizeof(p)); p.vt = VT_R4; p.fltVal = fnan; run("VT_R4 NaN", &p);
    memset(&p, 0, sizeof(p)); p.vt = VT_DATE; p.date = 2.5; run("VT_DATE 2.5", &p);
    memset(&p, 0, sizeof(p)); p.vt = VT_CY; p.cyVal.int64 = 25000; run("VT_CY 2.5", &p);
    memset(&p, 0, sizeof(p)); p.vt = VT_NULL; run("VT_NULL", &p);

    /* By-reference values. */
    bs = SysAllocString(L"12");
    memset(&p, 0, sizeof(p)); p.vt = VT_BYREF | VT_BSTR; p.pbstrVal = &bs; run("VT_BYREF BSTR 12", &p);
    memset(&p, 0, sizeof(p)); p.vt = VT_BYREF | VT_R8; p.pdblVal = &dref; run("VT_BYREF R8 -2.5", &p);
    memset(&p, 0, sizeof(p)); p.vt = VT_BYREF | VT_BOOL; p.pboolVal = &vbool; run("VT_BYREF BOOL TRUE", &p);

    return 0;
}
