/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests the propsys conversion helpers: *WithDefault, VariantToDosDateTime,
   VariantToFileTime, VariantToStrRet and PropVariantToStrRet. */

#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* Returns 1 when the named function is left out of this run. */
static int skip(const char *name) {
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

/* STRRET as declared in shtypes.h: type word plus the union. */
typedef struct {
    UINT uType;
    union {
        LPWSTR pOleStr;
        UINT uOffset;
        char cStr[260];
    } u;
} STRRET_T;

#define MY_STRRET_WSTR 0

typedef struct { VARTYPE vt; const char *name; } VTDESC;

/* Every VARTYPE that has a value in a PROPVARIANT; VT_UNKNOWN, VT_DISPATCH,
   VT_STREAM and the like are left out because they are COM objects. */
static const VTDESC vtlist[] = {
    {VT_EMPTY, "VT_EMPTY"}, {VT_NULL, "VT_NULL"}, {VT_I2, "VT_I2"}, {VT_I4, "VT_I4"},
    {VT_R4, "VT_R4"}, {VT_R8, "VT_R8"}, {VT_CY, "VT_CY"}, {VT_DATE, "VT_DATE"},
    {VT_BSTR, "VT_BSTR"}, {VT_ERROR, "VT_ERROR"}, {VT_BOOL, "VT_BOOL"}, {VT_DECIMAL, "VT_DECIMAL"},
    {VT_I1, "VT_I1"}, {VT_UI1, "VT_UI1"}, {VT_UI2, "VT_UI2"}, {VT_UI4, "VT_UI4"},
    {VT_I8, "VT_I8"}, {VT_UI8, "VT_UI8"}, {VT_INT, "VT_INT"}, {VT_UINT, "VT_UINT"},
    {VT_LPSTR, "VT_LPSTR"}, {VT_LPWSTR, "VT_LPWSTR"}, {VT_FILETIME, "VT_FILETIME"},
    {VT_BLOB, "VT_BLOB"}, {VT_I4 | VT_VECTOR, "VT_I4|VT_VECTOR"},
    {VT_LPWSTR | VT_VECTOR, "VT_LPWSTR|VT_VECTOR"}, {VT_I4 | VT_BYREF, "VT_I4|VT_BYREF"},
    {VT_I4 | VT_ARRAY, "VT_I4|VT_ARRAY"}
};
#define NVT ((int)(sizeof(vtlist) / sizeof(vtlist[0])))

/* Extra values: limits, limit+1, fractions and strings. */
typedef struct {
    const char *label;
    VARTYPE vt;
    LONGLONG i;
    double d;
    const wchar_t *w;
} EXTRA;

static const EXTRA extras[] = {
    {"VT_BOOL 1", VT_BOOL, 1, 0, NULL},
    {"VT_BOOL 2", VT_BOOL, 2, 0, NULL},
    {"VT_I4 32767", VT_I4, 32767, 0, NULL},
    {"VT_I4 32768", VT_I4, 32768, 0, NULL},
    {"VT_I4 -32768", VT_I4, -32768, 0, NULL},
    {"VT_I4 -32769", VT_I4, -32769, 0, NULL},
    {"VT_I4 70000", VT_I4, 70000, 0, NULL},
    {"VT_I4 -1", VT_I4, -1, 0, NULL},
    {"VT_I4 2147483647", VT_I4, 2147483647, 0, NULL},
    {"VT_I4 -2147483648", VT_I4, -2147483647 - 1, 0, NULL},
    {"VT_I8 2147483648", VT_I8, 2147483648LL, 0, NULL},
    {"VT_I8 -2147483649", VT_I8, -2147483649LL, 0, NULL},
    {"VT_I8 9223372036854775807", VT_I8, 9223372036854775807LL, 0, NULL},
    {"VT_UI8 18446744073709551615", VT_UI8, -1, 0, NULL},
    {"VT_R8 2.5", VT_R8, 0, 2.5, NULL},
    {"VT_R8 2.7", VT_R8, 0, 2.7, NULL},
    {"VT_R8 -2.5", VT_R8, 0, -2.5, NULL},
    {"VT_R8 -0.4", VT_R8, 0, -0.4, NULL},
    {"VT_R8 40000", VT_R8, 0, 40000.0, NULL},
    {"VT_R8 1e10", VT_R8, 0, 1e10, NULL},
    {"VT_R8 -1e10", VT_R8, 0, -1e10, NULL},
    {"VT_R8 1e19", VT_R8, 0, 1e19, NULL},
    {"VT_BSTR 123", VT_BSTR, 0, 0, L"123"},
    {"VT_BSTR -7", VT_BSTR, 0, 0, L"-7"},
    {"VT_BSTR 0x10", VT_BSTR, 0, 0, L"0x10"},
    {"VT_BSTR 1e3", VT_BSTR, 0, 0, L"1e3"},
    {"VT_BSTR 2.5", VT_BSTR, 0, 0, L"2.5"},
    {"VT_BSTR ' 12 '", VT_BSTR, 0, 0, L" 12 "},
    {"VT_BSTR abc", VT_BSTR, 0, 0, L"abc"},
    {"VT_BSTR empty", VT_BSTR, 0, 0, L""},
    {"VT_BSTR true", VT_BSTR, 0, 0, L"true"},
    {"VT_BSTR 9999999999", VT_BSTR, 0, 0, L"9999999999"},
    {"VT_BSTR 2000-01-01", VT_BSTR, 0, 0, L"2000-01-01"},
    {"VT_BSTR 1/1/2000 12:00", VT_BSTR, 0, 0, L"1/1/2000 12:00"}
};
#define NEXTRA ((int)(sizeof(extras) / sizeof(extras[0])))
/* Index of the "VT_BSTR abc" entry above. */
#define NEXTRA_ABC 28

/* Default values passed to the conversions. */
#define DEF_INT 77
#define DEF_BOOL 42
#define DEF_DBL (-7.25)
static const LONGLONG defsweep[] = {0, -1, 1000000};
#define NDEF ((int)(sizeof(defsweep) / sizeof(defsweep[0])))

enum { K_BOOL, K_DBL, K_I16, K_I32, K_I64, K_U16, K_U32, K_U64 };

typedef BOOL (WINAPI *fnp_bool)(const PROPVARIANT *, BOOL);
typedef BOOL (WINAPI *fnv_bool)(const VARIANT *, BOOL);
typedef double (WINAPI *fnp_dbl)(const PROPVARIANT *, double);
typedef double (WINAPI *fnv_dbl)(const VARIANT *, double);
typedef SHORT (WINAPI *fnp_i16)(const PROPVARIANT *, SHORT);
typedef SHORT (WINAPI *fnv_i16)(const VARIANT *, SHORT);
typedef LONG (WINAPI *fnp_i32)(const PROPVARIANT *, LONG);
typedef LONG (WINAPI *fnv_i32)(const VARIANT *, LONG);
typedef LONGLONG (WINAPI *fnp_i64)(const PROPVARIANT *, LONGLONG);
typedef LONGLONG (WINAPI *fnv_i64)(const VARIANT *, LONGLONG);
typedef USHORT (WINAPI *fnp_u16)(const PROPVARIANT *, USHORT);
typedef USHORT (WINAPI *fnv_u16)(const VARIANT *, USHORT);
typedef ULONG (WINAPI *fnv_u32)(const VARIANT *, ULONG);
typedef ULONGLONG (WINAPI *fnp_u64)(const PROPVARIANT *, ULONGLONG);
typedef ULONGLONG (WINAPI *fnv_u64)(const VARIANT *, ULONGLONG);
typedef HRESULT (WINAPI *fnv_dos)(const VARIANT *, WORD *, WORD *);
typedef HRESULT (WINAPI *fnv_ft)(const VARIANT *, int, FILETIME *);
typedef HRESULT (WINAPI *fnp_sr)(const PROPVARIANT *, STRRET_T *);
typedef HRESULT (WINAPI *fnv_sr)(const VARIANT *, STRRET_T *);

static HMODULE propsys;
static LONG byref_long = 123;

static LPWSTR dup_w(const wchar_t *s) {
    size_t n = (wcslen(s) + 1) * sizeof(wchar_t);
    LPWSTR p = CoTaskMemAlloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

static LPSTR dup_a(const char *s) {
    size_t n = strlen(s) + 1;
    LPSTR p = CoTaskMemAlloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

/* Fills pv with a value of type vt, as a valid union member. */
static void make_pv(PROPVARIANT *pv, VARTYPE vt) {
    LONG *vals;
    ULONG lo;
    LONGLONG c;
    memset(pv, 0, sizeof(*pv));
    pv->vt = vt;
    switch (vt) {
    case VT_I2: pv->iVal = 123; break;
    case VT_I4: pv->lVal = 123; break;
    case VT_R4: pv->fltVal = 123.5f; break;
    case VT_R8: pv->dblVal = 123.5; break;
    case VT_CY: c = 1234500; memcpy(&pv->cyVal, &c, sizeof(c)); break;
    case VT_DATE: pv->date = 123.5; break;
    case VT_BSTR: pv->bstrVal = SysAllocString(L"123"); break;
    case VT_ERROR: pv->scode = 123; break;
    case VT_BOOL: pv->boolVal = VARIANT_TRUE; break;
    case VT_DECIMAL:
        /* DECIMAL: wReserved is the vt word, Lo32 sits at offset 8. */
        lo = 123;
        memcpy((unsigned char *)pv + 8, &lo, sizeof(lo));
        break;
    case VT_I1: pv->cVal = 12; break;
    case VT_UI1: pv->bVal = 123; break;
    case VT_UI2: pv->uiVal = 123; break;
    case VT_UI4: pv->ulVal = 123; break;
    case VT_I8: pv->hVal.QuadPart = 123; break;
    case VT_UI8: pv->uhVal.QuadPart = 123; break;
    case VT_INT: pv->intVal = 123; break;
    case VT_UINT: pv->uintVal = 123; break;
    case VT_LPSTR: pv->pszVal = dup_a("123"); break;
    case VT_LPWSTR: pv->pwszVal = dup_w(L"123"); break;
    case VT_FILETIME:
        pv->filetime.dwLowDateTime = 0x256D4000;
        pv->filetime.dwHighDateTime = 0x01BF53EB;
        break;
    case VT_BLOB:
        pv->blob.cbSize = 4;
        pv->blob.pBlobData = CoTaskMemAlloc(4);
        memcpy(pv->blob.pBlobData, "1234", 4);
        break;
    case VT_I4 | VT_VECTOR:
        vals = CoTaskMemAlloc(3 * sizeof(LONG));
        vals[0] = 3; vals[1] = 1; vals[2] = 4;
        pv->cal.cElems = 3;
        pv->cal.pElems = vals;
        break;
    case VT_LPWSTR | VT_VECTOR:
        pv->calpwstr.cElems = 2;
        pv->calpwstr.pElems = CoTaskMemAlloc(2 * sizeof(LPWSTR));
        pv->calpwstr.pElems[0] = dup_w(L"3");
        pv->calpwstr.pElems[1] = dup_w(L"1");
        break;
    case VT_I4 | VT_BYREF: pv->plVal = &byref_long; break;
    case VT_I4 | VT_ARRAY: pv->parray = SafeArrayCreateVector(VT_I4, 0, 3); break;
    default: break;
    }
}

/* Fills pv from an extra table entry. */
static void make_extra(PROPVARIANT *pv, const EXTRA *e) {
    memset(pv, 0, sizeof(*pv));
    pv->vt = e->vt;
    switch (e->vt) {
    case VT_BOOL: pv->boolVal = (VARIANT_BOOL)e->i; break;
    case VT_I4: pv->lVal = (LONG)e->i; break;
    case VT_I8: pv->hVal.QuadPart = e->i; break;
    case VT_UI8: pv->uhVal.QuadPart = (ULONGLONG)e->i; break;
    case VT_R8: pv->dblVal = e->d; break;
    case VT_BSTR: pv->bstrVal = SysAllocString(e->w); break;
    default: break;
    }
}

/* Makes a VT_DATE value. */
static void make_date(PROPVARIANT *pv, double d) {
    memset(pv, 0, sizeof(*pv));
    pv->vt = VT_DATE;
    pv->date = d;
}

/* Prints a double with 10 significant digits. */
static void dbl_text(double d, char *out) {
    sprintf(out, "%.10g", d);
}

/* Text of the default value used in a line. */
static void def_text(int kind, LONGLONG dl, double dd, char *out) {
    if (kind == K_DBL) dbl_text(dd, out);
    else sprintf(out, "%I64d", dl);
}

/* Calls one *WithDefault conversion and formats its result. */
static void call_conv(int kind, int isvar, FARPROC fn, const PROPVARIANT *pv,
                      LONGLONG dl, double dd, char *res) {
    const VARIANT *v = (const VARIANT *)pv;
    switch (kind) {
    case K_BOOL: {
        BOOL r = isvar ? ((fnv_bool)fn)(v, (BOOL)dl) : ((fnp_bool)fn)(pv, (BOOL)dl);
        sprintf(res, "%d", (int)r);
        break;
    }
    case K_DBL: {
        double r = isvar ? ((fnv_dbl)fn)(v, dd) : ((fnp_dbl)fn)(pv, dd);
        dbl_text(r, res);
        break;
    }
    case K_I16: {
        SHORT r = isvar ? ((fnv_i16)fn)(v, (SHORT)dl) : ((fnp_i16)fn)(pv, (SHORT)dl);
        sprintf(res, "%d", (int)r);
        break;
    }
    case K_I32: {
        LONG r = isvar ? ((fnv_i32)fn)(v, (LONG)dl) : ((fnp_i32)fn)(pv, (LONG)dl);
        sprintf(res, "%ld", (long)r);
        break;
    }
    case K_I64: {
        LONGLONG r = isvar ? ((fnv_i64)fn)(v, dl) : ((fnp_i64)fn)(pv, dl);
        sprintf(res, "%I64d", r);
        break;
    }
    case K_U16: {
        USHORT r = isvar ? ((fnv_u16)fn)(v, (USHORT)dl) : ((fnp_u16)fn)(pv, (USHORT)dl);
        sprintf(res, "%u", (unsigned)r);
        break;
    }
    case K_U32: {
        ULONG r = ((fnv_u32)fn)(v, (ULONG)dl);
        sprintf(res, "%lu", (unsigned long)r);
        break;
    }
    case K_U64: {
        ULONGLONG r = isvar ? ((fnv_u64)fn)(v, (ULONGLONG)dl) : ((fnp_u64)fn)(pv, (ULONGLONG)dl);
        sprintf(res, "%I64u", r);
        break;
    }
    }
}

static LONGLONG def_of(int kind) {
    return kind == K_BOOL ? DEF_BOOL : DEF_INT;
}

/* Runs one conversion over every VARTYPE, the extra values and the defaults. */
static void run_conv(const char *name, int kind, int isvar) {
    FARPROC fn;
    PROPVARIANT pv;
    char res[128], dt[128];
    int i, j;

    if (skip(name)) { printf("%s: skipped\n", name); return; }
    fn = GetProcAddress(propsys, name);
    if (!fn) { printf("%s: missing\n", name); return; }

    def_text(kind, def_of(kind), DEF_DBL, dt);
    for (i = 0; i < NVT; i++) {
        make_pv(&pv, vtlist[i].vt);
        call_conv(kind, isvar, fn, &pv, def_of(kind), DEF_DBL, res);
        printf("%s: %s default=%s -> %s\n", name, vtlist[i].name, dt, res);
        PropVariantClear(&pv);
    }
    for (i = 0; i < NEXTRA; i++) {
        make_extra(&pv, &extras[i]);
        call_conv(kind, isvar, fn, &pv, def_of(kind), DEF_DBL, res);
        printf("%s: %s default=%s -> %s\n", name, extras[i].label, dt, res);
        PropVariantClear(&pv);
    }
    /* Each default value is tried alone with three sources: an empty value
       (conversion fails), an I4 123 (converts) and a BSTR "abc" (fails). */
    for (j = 0; j < NDEF; j++) {
        char dj[128];
        def_text(kind, defsweep[j], (double)defsweep[j], dj);
        make_pv(&pv, VT_EMPTY);
        call_conv(kind, isvar, fn, &pv, defsweep[j], (double)defsweep[j], res);
        printf("%s: VT_EMPTY default=%s -> %s\n", name, dj, res);
        PropVariantClear(&pv);
        make_pv(&pv, VT_I4);
        call_conv(kind, isvar, fn, &pv, defsweep[j], (double)defsweep[j], res);
        printf("%s: VT_I4 123 default=%s -> %s\n", name, dj, res);
        PropVariantClear(&pv);
        make_extra(&pv, &extras[NEXTRA_ABC]);
        call_conv(kind, isvar, fn, &pv, defsweep[j], (double)defsweep[j], res);
        printf("%s: VT_BSTR abc default=%s -> %s\n", name, dj, res);
        PropVariantClear(&pv);
    }
}

/* Result text of one VariantToDosDateTime call, with what was left in the WORDs. */
static void dos_text(FARPROC fn, const VARIANT *v, char *out) {
    WORD d = 0xAAAA, t = 0xBBBB;
    HRESULT hr = ((fnv_dos)fn)(v, &d, &t);
    sprintf(out, "hr=0x%08lX date=0x%04X time=0x%04X", (unsigned long)hr,
            (unsigned)d, (unsigned)t);
}

/* Prints a result line unless it is the usual one (the same as usual), which is counted. */
static void emit_usual(const char *fname, const char *label, const char *res,
                       const char *usual, int *same) {
    if (!strcmp(res, usual)) (*same)++;
    else printf("%s: %s %s\n", fname, label, res);
}

static void run_dos(void) {
    /* Day serials move one at a time (29221 is 1980-01-01, the DOS minimum),
       then the time fraction moves alone, then both together. */
    static const double dates[] = {29220.0, 29221.0, 29222.0, 29251.0, 29252.0,
                                   29586.0, 29587.0, 36525.0, 2958465.0, 2958466.0,
                                   29221.0 + 1.0 / 86400, 29221.0 + 1.0 / 24,
                                   29221.0 + 0.25, 29221.0 + 0.5, 29221.0 + 0.75,
                                   29221.0 + 23.0 / 24, 29221.0 + 0.999988,
                                   29221.0 + 0.999999, 29222.0 + 0.5, 36525.0 + 0.5,
                                   2.5, 123.5, -1.0};
    FARPROC fn;
    PROPVARIANT pv;
    char lbl[128], res[128], usual[128];
    int i, same = 0;
    const char *name = "VariantToDosDateTime";

    if (skip(name)) { printf("%s: skipped\n", name); return; }
    fn = GetProcAddress(propsys, name);
    if (!fn) { printf("%s: missing\n", name); return; }
    /* The usual answer is the one for an empty value; only other answers are printed. */
    make_pv(&pv, VT_EMPTY);
    dos_text(fn, (const VARIANT *)&pv, usual);
    PropVariantClear(&pv);
    for (i = 0; i < NVT; i++) {
        make_pv(&pv, vtlist[i].vt);
        dos_text(fn, (const VARIANT *)&pv, res);
        emit_usual(name, vtlist[i].name, res, usual, &same);
        PropVariantClear(&pv);
    }
    for (i = 0; i < NEXTRA; i++) {
        make_extra(&pv, &extras[i]);
        dos_text(fn, (const VARIANT *)&pv, res);
        emit_usual(name, extras[i].label, res, usual, &same);
        PropVariantClear(&pv);
    }
    printf("%s: %d other inputs give the usual answer: %s\n", name, same, usual);
    for (i = 0; i < (int)(sizeof(dates) / sizeof(dates[0])); i++) {
        make_date(&pv, dates[i]);
        sprintf(lbl, "VT_DATE %.6f", dates[i]);
        dos_text(fn, (const VARIANT *)&pv, res);
        printf("%s: %s %s\n", name, lbl, res);
    }
}

/* Classifies a FILETIME as UTC, local or other, from the UTC result. */
static const char *ft_kind(const FILETIME *ft, const FILETIME *utc, const FILETIME *loc) {
    int is_utc = !memcmp(ft, utc, sizeof(*ft));
    int is_loc = !memcmp(ft, loc, sizeof(*ft));
    /* On a machine whose time zone is UTC, local and UTC are the same value. */
    if (is_utc && is_loc) return "utc=local";
    if (is_utc) return "utc";
    if (is_loc) return "local";
    return "other";
}

/* Result text of one VariantToFileTime call. The time zone is not printed:
   the result is named utc or local by comparing it with the UTC result. */
static void ft_text(FARPROC fn, const VARIANT *v, int flags, char *out) {
    FILETIME preset, ft, utc, loc;
    HRESULT hr, h0;
    const char *kind;

    preset.dwLowDateTime = 0x11111111;
    preset.dwHighDateTime = 0x22222222;
    ft = preset;
    hr = ((fnv_ft)fn)(v, flags, &ft);
    if (FAILED(hr)) {
        sprintf(out, "hr=0x%08lX ft=%s", (unsigned long)hr,
                memcmp(&ft, &preset, sizeof(ft)) ? "changed" : "unchanged");
        return;
    }
    utc = preset;
    h0 = ((fnv_ft)fn)(v, 0, &utc);
    if (FAILED(h0)) utc = preset;
    loc = utc;
    FileTimeToLocalFileTime(&utc, &loc);
    kind = ft_kind(&ft, &utc, &loc);
    if (!strcmp(kind, "utc") || !strcmp(kind, "utc=local"))
        sprintf(out, "hr=0x%08lX kind=%s ft=%08lX%08lX", (unsigned long)hr, kind,
                (unsigned long)ft.dwHighDateTime, (unsigned long)ft.dwLowDateTime);
    else
        sprintf(out, "hr=0x%08lX kind=%s", (unsigned long)hr, kind);
}

static void run_filetime(void) {
    static const double dates[] = {36525.0, 36525.5, 29221.0, 29221.5, 0.0, -1.0, 2.5, 123.5};
    /* PSTIME_FLAGS has two values; the others are tried to see what happens. */
    static const int flags[] = {-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 16, 0x10000, 0x7fffffff, INT_MIN};
    FARPROC fn;
    PROPVARIANT pv;
    char lbl[128], res[128], usual[128];
    int i, f, same = 0;
    const char *name = "VariantToFileTime";

    if (skip(name)) { printf("%s: skipped\n", name); return; }
    fn = GetProcAddress(propsys, name);
    if (!fn) { printf("%s: missing\n", name); return; }
    /* Flags: the usual answer is the one for flags 0 (UTC); others are printed. */
    make_date(&pv, 36525.0);
    ft_text(fn, (const VARIANT *)&pv, 0, usual);
    for (f = 0; f < (int)(sizeof(flags) / sizeof(flags[0])); f++) {
        ft_text(fn, (const VARIANT *)&pv, flags[f], res);
        if (!strcmp(res, usual)) same++;
        else printf("%s: VT_DATE 36525.000000 flags=%d %s\n", name, flags[f], res);
    }
    printf("%s: VT_DATE 36525.000000, %d flag values give the usual answer: %s\n",
           name, same, usual);
    PropVariantClear(&pv);
    /* Other types: the usual answer is the one for an empty value. */
    same = 0;
    make_pv(&pv, VT_EMPTY);
    ft_text(fn, (const VARIANT *)&pv, 0, usual);
    PropVariantClear(&pv);
    for (i = 0; i < NVT; i++) {
        make_pv(&pv, vtlist[i].vt);
        ft_text(fn, (const VARIANT *)&pv, 0, res);
        emit_usual(name, vtlist[i].name, res, usual, &same);
        PropVariantClear(&pv);
    }
    for (i = 0; i < NEXTRA; i++) {
        make_extra(&pv, &extras[i]);
        ft_text(fn, (const VARIANT *)&pv, 0, res);
        emit_usual(name, extras[i].label, res, usual, &same);
        PropVariantClear(&pv);
    }
    printf("%s: %d other inputs give the usual answer: %s\n", name, same, usual);
    for (i = 0; i < (int)(sizeof(dates) / sizeof(dates[0])); i++) {
        make_date(&pv, dates[i]);
        sprintf(lbl, "VT_DATE %.6f", dates[i]);
        ft_text(fn, (const VARIANT *)&pv, 0, res);
        printf("%s: %s flags=0 %s\n", name, lbl, res);
        ft_text(fn, (const VARIANT *)&pv, 1, res);
        printf("%s: %s flags=1 %s\n", name, lbl, res);
    }
}

/* Prints one StrRet result. The text is printed only for types whose text
   does not depend on locale or on an unstable format. */
static void sr_text(FARPROC fn, int isvar, const PROPVARIANT *pv, int textok, char *out) {
    STRRET_T sr;
    HRESULT hr;
    int n;
    memset(&sr, 0, sizeof(sr));
    sr.uType = 9999;
    if (isvar) hr = ((fnv_sr)fn)((const VARIANT *)pv, &sr);
    else hr = ((fnp_sr)fn)(pv, &sr);
    n = sprintf(out, "hr=0x%08lX uType=%u", (unsigned long)hr, sr.uType);
    if (SUCCEEDED(hr) && sr.uType == MY_STRRET_WSTR && sr.u.pOleStr) {
        if (textok)
            sprintf(out + n, " text=\"%.40ls\" len=%u", sr.u.pOleStr,
                    (unsigned)wcslen(sr.u.pOleStr));
        else
            sprintf(out + n, " len=%u", (unsigned)wcslen(sr.u.pOleStr));
        CoTaskMemFree(sr.u.pOleStr);
    }
}

static int text_ok(VARTYPE vt) {
    switch (vt) {
    case VT_EMPTY: case VT_I1: case VT_I2: case VT_I4: case VT_I8:
    case VT_UI1: case VT_UI2: case VT_UI4: case VT_UI8: case VT_INT: case VT_UINT:
    case VT_BSTR: case VT_LPSTR: case VT_LPWSTR:
    case VT_I4 | VT_VECTOR: case VT_LPWSTR | VT_VECTOR: case VT_I4 | VT_BYREF:
        return 1;
    default:
        return 0;
    }
}

/* Runs one StrRet conversion over every VARTYPE and the extra values. The
   VariantToStrRet answers are mostly failures, so only the answers that differ
   from the one for an empty value are printed. */
static void run_strret(const char *name, int isvar) {
    FARPROC fn;
    PROPVARIANT pv;
    static wchar_t longw[301];
    char res[256], usual[256];
    BSTR lb;
    int i, same = 0;

    if (skip(name)) { printf("%s: skipped\n", name); return; }
    fn = GetProcAddress(propsys, name);
    if (!fn) { printf("%s: missing\n", name); return; }
    make_pv(&pv, VT_EMPTY);
    sr_text(fn, isvar, &pv, 1, usual);
    PropVariantClear(&pv);
    for (i = 0; i < NVT; i++) {
        make_pv(&pv, vtlist[i].vt);
        sr_text(fn, isvar, &pv, text_ok(vtlist[i].vt), res);
        if (isvar) emit_usual(name, vtlist[i].name, res, usual, &same);
        else printf("%s: %s %s\n", name, vtlist[i].name, res);
        PropVariantClear(&pv);
    }
    for (i = 0; i < NEXTRA; i++) {
        make_extra(&pv, &extras[i]);
        sr_text(fn, isvar, &pv, text_ok(extras[i].vt), res);
        if (isvar) emit_usual(name, extras[i].label, res, usual, &same);
        else printf("%s: %s %s\n", name, extras[i].label, res);
        PropVariantClear(&pv);
    }
    if (isvar) printf("%s: %d other inputs give the usual answer: %s\n", name, same, usual);
    /* A BSTR longer than MAX_PATH. */
    for (i = 0; i < 300; i++) longw[i] = L'x';
    longw[300] = 0;
    lb = SysAllocString(longw);
    memset(&pv, 0, sizeof(pv));
    pv.vt = VT_BSTR;
    pv.bstrVal = lb;
    sr_text(fn, isvar, &pv, 1, res);
    printf("%s: VT_BSTR 300 chars %s\n", name, res);
    PropVariantClear(&pv);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);
    propsys = LoadLibraryA("propsys.dll");
    if (!propsys) {
        printf("propsys.dll: missing\n");
        CoUninitialize();
        return 0;
    }

    /* The functions with the most detail come first, because a test display
       shows only the first part of the output. */
    run_dos();
    run_filetime();
    run_strret("VariantToStrRet", 1);
    run_strret("PropVariantToStrRet", 0);

    run_conv("PropVariantToBooleanWithDefault", K_BOOL, 0);
    run_conv("PropVariantToDoubleWithDefault", K_DBL, 0);
    run_conv("PropVariantToInt16WithDefault", K_I16, 0);
    run_conv("PropVariantToInt32WithDefault", K_I32, 0);
    run_conv("PropVariantToInt64WithDefault", K_I64, 0);
    run_conv("PropVariantToUInt16WithDefault", K_U16, 0);
    run_conv("PropVariantToUInt64WithDefault", K_U64, 0);

    run_conv("VariantToBooleanWithDefault", K_BOOL, 1);
    run_conv("VariantToDoubleWithDefault", K_DBL, 1);
    run_conv("VariantToInt16WithDefault", K_I16, 1);
    run_conv("VariantToInt32WithDefault", K_I32, 1);
    run_conv("VariantToInt64WithDefault", K_I64, 1);
    run_conv("VariantToUInt16WithDefault", K_U16, 1);
    run_conv("VariantToUInt32WithDefault", K_U32, 1);
    run_conv("VariantToUInt64WithDefault", K_U64, 1);

    CoUninitialize();
    return 0;
}
