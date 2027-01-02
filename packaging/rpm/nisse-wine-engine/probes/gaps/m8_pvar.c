/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Copyright 2027 the nisse project */
/* propsys: failed 64-bit conversions, vectors of money, errors and ANSI text, references, and text of numbers and dates */
#define COBJMACROS
#include <stdio.h>
#include <math.h>
#include <windows.h>
#include <ole2.h>
#include <propvarutil.h>
static void text(const char *n, PROPVARIANT *v) { WCHAR *s = (WCHAR *)1; HRESULT hr = PropVariantToStringAlloc(v, &s); printf("Text: %s: %08lx %ls\n", n, hr, hr == S_OK && s ? s : L"-"); }
int main(void)
{
    static const double d[] = { 0, 1, -1, 0.1, 1.0 / 3, 1e15, 1e16, 123456789012345678.0, 1e300, 1e-5, 1e-300, 0.30000000000000004, 1.5e-7, 100000, 1234567.891 };
    static const double day[] = { 0, 1, -1, -1.25, 1.25, 36526.999999, 2.5, -657434, 2958465.9999, 1e9 };
    static WCHAR *ws[] = { L"a", L"b", L"c" }; static char *as[] = { "a", "b", "c" }; static CY cy[2]; static SCODE sc[2] = { 5, E_FAIL }; int i; PROPVARIANT v, o; HRESULT hr; VARIANT va; LONG l = 42; double dd = 1.5; BSTR bs = SysAllocString(L"ref"); VARIANT_BOOL vb = VARIANT_TRUE; SHORT sh = 7; float fl = 2.5f; FILETIME ft = { 0 };
    setvbuf(stdout, NULL, _IONBF, 0); CoInitialize(0); cy[0].int64 = 12345; cy[1].int64 = -5;
    for (i = 0; i < 4; i++) { static WCHAR *t[] = { L"abc", L"99999999999999999999", L"-5", L" 12" }; LONGLONG r = 77; ULONGLONG u = 77; v.vt = VT_LPWSTR; v.pwszVal = t[i]; hr = PropVariantToInt64(&v, &r); printf("PropVariantToInt64: %ls: %08lx %I64d\n", t[i], hr, r); hr = PropVariantToUInt64(&v, &u); printf("PropVariantToUInt64: %ls: %08lx %I64u\n", t[i], hr, u); }
    for (i = 0; i < 15; i++) { char n[40]; sprintf(n, "double %d", i); v.vt = VT_R8; v.dblVal = d[i]; text(n, &v); sprintf(n, "float %d", i); v.vt = VT_R4; v.fltVal = (float)d[i]; text(n, &v); }
    for (i = 0; i < 10; i++) { char n[40]; sprintf(n, "date %d", i); v.vt = VT_DATE; v.date = day[i]; text(n, &v); }
    v.vt = VT_FILETIME; v.filetime = ft; text("filetime 0", &v);
#define B(t, p) v.vt = VT_BYREF | t; v.plVal = (LONG *)&p; text("reference " #t, &v)
    B(VT_I4, l); B(VT_R8, dd); B(VT_BSTR, bs); B(VT_BOOL, vb); B(VT_I2, sh); B(VT_R4, fl); B(VT_DATE, dd); B(VT_CY, cy[0]); B(VT_ERROR, sc[0]);
    v.vt = VT_CY; v.cyVal = cy[0]; text("money", &v); v.vt = VT_ERROR; v.scode = E_FAIL; text("error", &v); v.vt = VT_BLOB; v.blob.cbSize = 0; v.blob.pBlobData = 0; text("empty blob", &v);
    for (i = 0; i < 4; i++)
    {
        static const struct { VARTYPE t; void *p; const char *n; } q[] = { { VT_CY, cy, "money" }, { VT_ERROR, sc, "errors" }, { VT_LPWSTR, ws, "wide text" }, { VT_LPSTR, as, "ansi text" } }; int c; 
        for (c = 0; c < 4; c++) { char n[60]; if (c > 2 && i < 2) continue; sprintf(n, "vector of %d %s", c, q[i].n); v.vt = VT_VECTOR | q[i].t; v.caub.cElems = c; v.caub.pElems = q[i].p; text(n, &v);
            VariantInit(&va); hr = PropVariantToVariant(&v, &va); printf("PropVariantToVariant: %s: %08lx type %x", n, hr, va.vt); if (va.vt & VT_ARRAY) { LONG u; SafeArrayGetUBound(V_ARRAY(&va), 1, &u); printf(" upper %ld", u); if (q[i].t == VT_CY && c) printf(" first %I64d", ((CY *)V_ARRAY(&va)->pvData)->int64); if (q[i].t == VT_ERROR && c) printf(" first %lx", *(SCODE *)V_ARRAY(&va)->pvData); } printf("\n"); }
    }
    for (i = 0; i < 6; i++) { static const VARTYPE to[] = { VT_I4, VT_UI1, VT_LPWSTR, VT_BOOL, VT_R8, VT_DATE }; v.vt = VT_LPWSTR; v.pwszVal = L"12"; o.vt = VT_UI2; o.uhVal.QuadPart = 0x1122334455667788; hr = PropVariantChangeType(&o, &v, 0, to[i]); printf("PropVariantChangeType: text 12 to %d: %08lx type %d\n", to[i], hr, o.vt); v.pwszVal = L"zz"; o.vt = VT_UI2; o.uhVal.QuadPart = 0x1122334455667788; hr = PropVariantChangeType(&o, &v, 0, to[i]); printf("PropVariantChangeType: text zz to %d: %08lx type %d\n", to[i], hr, o.vt); }
    for (i = 0; i < 3; i++) { v.vt = VT_I4; v.lVal = 300; hr = PropVariantChangeType(&v, &v, 0, i == 0 ? VT_UI1 : i == 1 ? VT_LPWSTR : VT_I8); printf("PropVariantChangeType: in place %d: %08lx type %d\n", i, hr, v.vt); }
    return 0;
}
