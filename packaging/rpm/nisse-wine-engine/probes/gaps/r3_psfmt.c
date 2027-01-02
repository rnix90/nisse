/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests the propsys helper functions: descriptions, names, formatting, coercion, lookup, values */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <objbase.h>
#include <propsys.h>
#include <propkey.h>
#include <propidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

typedef HRESULT (WINAPI *t_getdescbyname)(LPCWSTR, REFIID, void **);
typedef HRESULT (WINAPI *t_getdesc)(REFPROPERTYKEY, REFIID, void **);
typedef HRESULT (WINAPI *t_getname)(REFPROPERTYKEY, PWSTR *);
typedef HRESULT (WINAPI *t_fmt)(REFPROPERTYKEY, REFPROPVARIANT, PROPDESC_FORMAT_FLAGS, LPWSTR, DWORD);
typedef HRESULT (WINAPI *t_fmtalloc)(REFPROPERTYKEY, REFPROPVARIANT, PROPDESC_FORMAT_FLAGS, PWSTR *);
typedef HRESULT (WINAPI *t_coerce)(REFPROPERTYKEY, PROPVARIANT *);
typedef HRESULT (WINAPI *t_lookup)(PCWSTR, CLSID *);
typedef HRESULT (WINAPI *t_getpv)(IPropertyStore *, IPropertyDescription *, PROPVARIANT *);
typedef HRESULT (WINAPI *t_setpv)(IPropertyStore *, IPropertyDescription *, REFPROPVARIANT);
typedef HRESULT (WINAPI *t_getnamed)(PCUSERIALIZEDPROPSTORAGE, DWORD, LPCWSTR, PROPVARIANT *);
typedef HRESULT (WINAPI *t_create)(REFIID, void **);

static HMODULE g_ps;
static t_getdescbyname p_getdescbyname;
static t_getdesc p_getdesc;
static t_getname p_getname;
static t_fmt p_fmt;
static t_fmtalloc p_fmtalloc;
static t_coerce p_coerce;
static t_lookup p_lookup;
static t_getpv p_getpv;
static t_setpv p_setpv;
static t_getnamed p_getnamed;
static t_create p_create;

/* Summary property set, and a made-up property set */
static const GUID g_summary = { 0xF29F85E0, 0x4FF9, 0x1068, { 0xAB, 0x91, 0x08, 0x00, 0x2B, 0x27, 0xB3, 0xD9 } };
static const GUID g_fake = { 0x5a1c7e10, 0x1b2c, 0x4d3e, { 0x8f, 0x40, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc } };

/* Left-out check from the gap tool: do not call a function named in GAP_LEFT */
static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

/* Name of an HRESULT, or its hex value */
static const char *hrname(HRESULT hr)
{
    static char bufs[4][24];
    static unsigned idx;
    char *b = bufs[idx++ & 3];
    unsigned long v = (unsigned long)hr;
    if (v == (unsigned long)S_OK) return "S_OK";
    if (v == (unsigned long)S_FALSE) return "S_FALSE";
    if (v == (unsigned long)E_INVALIDARG) return "E_INVALIDARG";
    if (v == (unsigned long)E_NOINTERFACE) return "E_NOINTERFACE";
    if (v == (unsigned long)E_FAIL) return "E_FAIL";
    if (v == (unsigned long)E_OUTOFMEMORY) return "E_OUTOFMEMORY";
    if (v == (unsigned long)E_NOTIMPL) return "E_NOTIMPL";
    if (v == (unsigned long)E_ACCESSDENIED) return "E_ACCESSDENIED";
    if (v == (unsigned long)TYPE_E_ELEMENTNOTFOUND) return "TYPE_E_ELEMENTNOTFOUND";
    if (v == (unsigned long)TYPE_E_TYPEMISMATCH) return "TYPE_E_TYPEMISMATCH";
    if (v == (unsigned long)INPLACE_S_TRUNCATED) return "INPLACE_S_TRUNCATED";
    sprintf(b, "0x%08lx", v);
    return b;
}

/* What an output pointer holds after a call: NULL, unchanged from the sentinel, or set */
static const char *ptrstate(void *p, void *sentinel)
{
    if (p == NULL) return "NULL";
    if (p == sentinel) return "unchanged";
    return "set";
}

/* Wide string to printable ASCII, at most maxc characters */
static void wtoa_lim(const WCHAR *s, size_t maxc, char *out, size_t n)
{
    size_t i = 0, k;
    if (!s) { strcpy(out, "(null)"); return; }
    for (k = 0; k < maxc && s[k]; k++) {
        char tmp[16];
        if (s[k] >= 32 && s[k] < 127 && s[k] != '\\') { tmp[0] = (char)s[k]; tmp[1] = 0; }
        else sprintf(tmp, "\\x%04x", (unsigned)s[k]);
        if (i + strlen(tmp) + 1 >= n) break;
        strcpy(out + i, tmp);
        i += strlen(tmp);
    }
    out[i] = 0;
}

static void wtoa(const WCHAR *s, char *out, size_t n)
{
    wtoa_lim(s, (size_t)-1, out, n);
}

static void pv_clear_raw(PROPVARIANT *pv) { memset(pv, 0, sizeof(*pv)); }

static void pv_ui4(PROPVARIANT *pv, ULONG v) { pv_clear_raw(pv); pv->vt = VT_UI4; pv->ulVal = v; }
static void pv_ui8(PROPVARIANT *pv, ULONGLONG v) { pv_clear_raw(pv); pv->vt = VT_UI8; pv->uhVal.QuadPart = v; }
static void pv_i4(PROPVARIANT *pv, LONG v) { pv_clear_raw(pv); pv->vt = VT_I4; pv->lVal = v; }
static void pv_r8(PROPVARIANT *pv, double v) { pv_clear_raw(pv); pv->vt = VT_R8; pv->dblVal = v; }
static void pv_bool(PROPVARIANT *pv, VARIANT_BOOL v) { pv_clear_raw(pv); pv->vt = VT_BOOL; pv->boolVal = v; }
static void pv_ft(PROPVARIANT *pv, FILETIME ft) { pv_clear_raw(pv); pv->vt = VT_FILETIME; pv->filetime = ft; }

/* String owned by the variant (CoTaskMemAlloc), NULL pointer allowed */
static void pv_str(PROPVARIANT *pv, const WCHAR *s)
{
    pv_clear_raw(pv);
    pv->vt = VT_LPWSTR;
    if (!s) { pv->pwszVal = NULL; return; }
    pv->pwszVal = CoTaskMemAlloc((wcslen(s) + 1) * sizeof(WCHAR));
    wcscpy(pv->pwszVal, s);
}

static void pv_vec(PROPVARIANT *pv, const WCHAR **items, ULONG n)
{
    ULONG i;
    pv_clear_raw(pv);
    pv->vt = VT_VECTOR | VT_LPWSTR;
    pv->calpwstr.cElems = n;
    pv->calpwstr.pElems = CoTaskMemAlloc(sizeof(LPWSTR) * (n ? n : 1));
    for (i = 0; i < n; i++) {
        pv->calpwstr.pElems[i] = CoTaskMemAlloc((wcslen(items[i]) + 1) * sizeof(WCHAR));
        wcscpy(pv->calpwstr.pElems[i], items[i]);
    }
}

/* Variant as text: type and value */
static void pvtext(const PROPVARIANT *pv, char *out, size_t n)
{
    char t[256];
    ULONG i;
    size_t len;
    switch (pv->vt) {
    case VT_EMPTY: sprintf(out, "empty"); break;
    case VT_NULL: sprintf(out, "null"); break;
    case VT_LPWSTR: wtoa(pv->pwszVal, t, sizeof(t)); sprintf(out, "str[%s]", t); break;
    case VT_UI4: sprintf(out, "ui4 %lu", (unsigned long)pv->ulVal); break;
    case VT_I4: sprintf(out, "i4 %ld", (long)pv->lVal); break;
    case VT_UI8:
        sprintf(out, "ui8 %08lx%08lx", (unsigned long)pv->uhVal.HighPart, (unsigned long)pv->uhVal.LowPart);
        break;
    case VT_BOOL: sprintf(out, "bool %d", (int)pv->boolVal); break;
    case VT_R8: sprintf(out, "r8 %.3f", pv->dblVal); break;
    case VT_FILETIME:
        sprintf(out, "filetime %08lx%08lx", (unsigned long)pv->filetime.dwHighDateTime,
                (unsigned long)pv->filetime.dwLowDateTime);
        break;
    case VT_VECTOR | VT_LPWSTR:
        sprintf(out, "vector %lu:", (unsigned long)pv->calpwstr.cElems);
        for (i = 0; i < pv->calpwstr.cElems; i++) {
            wtoa(pv->calpwstr.pElems[i], t, sizeof(t));
            len = strlen(out);
            snprintf(out + len, n - len, " [%s]", t);
        }
        break;
    default: sprintf(out, "vt 0x%04x", (unsigned)pv->vt); break;
    }
}

/* Name of a known key, or "other" */
static int key_eq(const PROPERTYKEY *a, const PROPERTYKEY *b)
{
    return IsEqualGUID(&a->fmtid, &b->fmtid) && a->pid == b->pid;
}

static void mkkey(PROPERTYKEY *k, const GUID *g, DWORD pid)
{
    k->fmtid = *g;
    k->pid = pid;
}

static const char *keylabel(REFPROPERTYKEY k)
{
    if (key_eq(k, &PKEY_Title)) return "Title";
    if (key_eq(k, &PKEY_Size)) return "Size";
    if (key_eq(k, &PKEY_Rating)) return "Rating";
    if (key_eq(k, &PKEY_DateModified)) return "DateModified";
    if (key_eq(k, &PKEY_Keywords)) return "Keywords";
    if (key_eq(k, &PKEY_Music_Genre)) return "Music.Genre";
    if (key_eq(k, &PKEY_FileAttributes)) return "FileAttributes";
    if (IsEqualGUID(&k->fmtid, &g_fake)) return "fake-fmtid";
    return "other";
}

static void make_keys(PROPERTYKEY *k)
{
    k[0] = PKEY_Title;
    k[1] = PKEY_Size;
    k[2] = PKEY_Rating;
    k[3] = PKEY_DateModified;
    k[4] = PKEY_Keywords;
    k[5] = PKEY_Music_Genre;
    mkkey(&k[6], &g_fake, 2);
    k[7] = PKEY_Title;
    k[7].pid = 999;
}

static const char *const key_labels[8] = {
    "Title", "Size", "Rating", "DateModified", "Keywords", "Music.Genre", "fake-fmtid pid 2", "Title pid 999"
};

static int all_zero(const CLSID *c)
{
    const unsigned char *p = (const unsigned char *)c;
    unsigned i;
    for (i = 0; i < sizeof(*c); i++) if (p[i]) return 0;
    return 1;
}

/* Interface used for property descriptions: release a description */
static void desc_release(void *obj)
{
    IUnknown *u = (IUnknown *)obj;
    u->lpVtbl->Release(u);
}

static IPropertyDescription *desc_for(REFPROPERTYKEY k)
{
    IPropertyDescription *d = NULL;
    if (!p_getdesc) return NULL;
    if (FAILED(p_getdesc(k, &IID_IPropertyDescription, (void **)&d))) return NULL;
    return d;
}

/* PSGetPropertyDescriptionByName: canonical names, legacy names, bad names, riids */
static void test_getdescbyname(void)
{
    static const WCHAR *names[] = {
        L"System.Title", L"System.Rating", L"System.Size", L"System.DateModified",
        L"System.Keywords", L"System.Music.Genre", L"System.Photo.ISOSpeed",
        L"Title", L"Name", L"Size", L"Rating", L"Write", L"Keywords", L"DocTitle",
        L"system.title", L"SYSTEM.TITLE", L" System.Title", L"System.Title ",
        L"System.NoSuchProperty", L"", L"System", L"Name/Extra"
    };
    static const struct { const char *n; const IID *iid; } iids[] = {
        { "IPropertyDescription", &IID_IPropertyDescription },
        { "IPropertyDescriptionAliasInfo", &IID_IPropertyDescriptionAliasInfo },
        { "IPropertyDescriptionSearchInfo", &IID_IPropertyDescriptionSearchInfo },
        { "IPropertyStore", &IID_IPropertyStore },
        { "IUnknown", &IID_IUnknown },
    };
    unsigned i, j;
    void *obj;
    HRESULT hr;

    if (!p_getdescbyname || skip("PSGetPropertyDescriptionByName")) return;

    for (i = 0; i < ARRAY_SIZE(names); i++) {
        char nm[200], cn[300];
        obj = (void *)1;
        hr = p_getdescbyname(names[i], &IID_IPropertyDescription, &obj);
        wtoa(names[i], nm, sizeof(nm));
        if (SUCCEEDED(hr) && obj) {
            IPropertyDescription *d = obj;
            LPWSTR canon = NULL;
            VARTYPE vt = 0;
            IPropertyDescription_GetCanonicalName(d, &canon);
            IPropertyDescription_GetPropertyType(d, &vt);
            wtoa(canon, cn, sizeof(cn));
            printf("PSGetPropertyDescriptionByName: name=[%s] %s canonical=[%s] vt 0x%04x\n",
                   nm, hrname(hr), cn, (unsigned)vt);
            CoTaskMemFree(canon);
            desc_release(d);
        } else {
            printf("PSGetPropertyDescriptionByName: name=[%s] %s out %s\n",
                   nm, hrname(hr), ptrstate(obj, (void *)1));
        }
    }

    /* Same name, each riid */
    for (j = 0; j < ARRAY_SIZE(iids); j++) {
        obj = (void *)1;
        hr = p_getdescbyname(L"System.Title", iids[j].iid, &obj);
        printf("PSGetPropertyDescriptionByName: name=[System.Title] riid=%s %s out %s\n",
               iids[j].n, hrname(hr), ptrstate(obj, (void *)1));
        if (SUCCEEDED(hr) && obj) desc_release(obj);
    }

    /* Unknown riid */
    {
        static const GUID nothing = { 0x00000001, 0x0002, 0x0003, { 4, 5, 6, 7, 8, 9, 10, 11 } };
        obj = (void *)1;
        hr = p_getdescbyname(L"System.Title", &nothing, &obj);
        printf("PSGetPropertyDescriptionByName: name=[System.Title] riid=unknown %s out %s\n",
               hrname(hr), ptrstate(obj, (void *)1));
    }
}

/* PSGetPropertyDescription: keys, riids, unknown keys, NULL output, pid scan */
static void test_getdesc(void)
{
    PROPERTYKEY k[8], pk;
    static const struct { const char *n; const IID *iid; } iids[] = {
        { "IPropertyDescription", &IID_IPropertyDescription },
        { "IPropertyDescriptionAliasInfo", &IID_IPropertyDescriptionAliasInfo },
        { "IPropertyDescriptionSearchInfo", &IID_IPropertyDescriptionSearchInfo },
        { "IPropertyStore", &IID_IPropertyStore },
    };
    unsigned i, j, pid, found = 0;
    void *obj;
    HRESULT hr;

    if (!p_getdesc || skip("PSGetPropertyDescription")) return;
    make_keys(k);

    for (i = 0; i < 8; i++) {
        obj = (void *)1;
        hr = p_getdesc(&k[i], &IID_IPropertyDescription, &obj);
        if (SUCCEEDED(hr) && obj) {
            IPropertyDescription *d = obj;
            PROPERTYKEY got;
            LPWSTR canon = NULL;
            char cn[300];
            memset(&got, 0, sizeof(got));
            IPropertyDescription_GetPropertyKey(d, &got);
            IPropertyDescription_GetCanonicalName(d, &canon);
            wtoa(canon, cn, sizeof(cn));
            printf("PSGetPropertyDescription: key=%s %s canonical=[%s] key %s\n", key_labels[i],
                   hrname(hr), cn, key_eq(&got, &k[i]) ? "matches" : "differs");
            CoTaskMemFree(canon);
            desc_release(d);
        } else {
            printf("PSGetPropertyDescription: key=%s %s out %s\n", key_labels[i], hrname(hr),
                   ptrstate(obj, (void *)1));
        }
    }

    /* Same key, each riid */
    for (j = 0; j < ARRAY_SIZE(iids); j++) {
        obj = (void *)1;
        hr = p_getdesc(&k[0], iids[j].iid, &obj);
        printf("PSGetPropertyDescription: key=Title riid=%s %s out %s\n", iids[j].n, hrname(hr),
               ptrstate(obj, (void *)1));
        if (SUCCEEDED(hr) && obj) desc_release(obj);
    }

    /* Same pid, other property set: not found */
    mkkey(&pk, &g_fake, 2);
    obj = (void *)1;
    hr = p_getdesc(&pk, &IID_IPropertyDescription, &obj);
    printf("PSGetPropertyDescription: fake-fmtid pid 2 %s out %s\n", hrname(hr), ptrstate(obj, (void *)1));

    /* Scan of the summary property set: which pids exist */
    for (pid = 0; pid <= 60; pid++) {
        mkkey(&pk, &g_summary, pid);
        obj = (void *)1;
        hr = p_getdesc(&pk, &IID_IPropertyDescription, &obj);
        if (SUCCEEDED(hr) && obj) {
            IPropertyDescription *d = obj;
            LPWSTR canon = NULL;
            char cn[300];
            found++;
            IPropertyDescription_GetCanonicalName(d, &canon);
            wtoa(canon, cn, sizeof(cn));
            printf("PSGetPropertyDescription: summary pid %u found canonical=[%s]\n", pid, cn);
            CoTaskMemFree(canon);
            desc_release(d);
        }
    }
    printf("PSGetPropertyDescription: summary pids 0-60 found %u\n", found);
}

/* PSGetNameFromPropertyKey: names of keys, unknown keys, output pointer after failure */
static void test_getname(void)
{
    PROPERTYKEY k[8], pk;
    unsigned i, pid, found = 0;
    PWSTR name;
    HRESULT hr;

    if (!p_getname || skip("PSGetNameFromPropertyKey")) return;
    make_keys(k);

    for (i = 0; i < 8; i++) {
        char nm[300];
        name = (PWSTR)(ULONG_PTR)1;
        hr = p_getname(&k[i], &name);
        if (SUCCEEDED(hr) && name) {
            wtoa(name, nm, sizeof(nm));
            printf("PSGetNameFromPropertyKey: key=%s %s name=[%s]\n", key_labels[i], hrname(hr), nm);
            CoTaskMemFree(name);
        } else {
            printf("PSGetNameFromPropertyKey: key=%s %s out %s\n", key_labels[i], hrname(hr),
                   ptrstate((void *)name, (void *)(ULONG_PTR)1));
        }
    }

    for (pid = 0; pid <= 60; pid++) {
        mkkey(&pk, &g_summary, pid);
        name = (PWSTR)(ULONG_PTR)1;
        hr = p_getname(&pk, &name);
        if (SUCCEEDED(hr) && name) {
            char nm[300];
            found++;
            wtoa(name, nm, sizeof(nm));
            printf("PSGetNameFromPropertyKey: summary pid %u %s name=[%s]\n", pid, hrname(hr), nm);
            CoTaskMemFree(name);
        }
    }
    printf("PSGetNameFromPropertyKey: summary pids 0-60 found %u\n", found);

    mkkey(&pk, &g_fake, 2);
    name = (PWSTR)(ULONG_PTR)1;
    hr = p_getname(&pk, &name);
    printf("PSGetNameFromPropertyKey: fake-fmtid pid 2 %s out %s\n", hrname(hr),
           ptrstate((void *)name, (void *)(ULONG_PTR)1));
}

/* One PSFormatForDisplay or PSFormatForDisplayAlloc call; text in buf, null flag set for Alloc */
static HRESULT run_fmt(int alloc, REFPROPERTYKEY key, const PROPVARIANT *pv, DWORD flags,
                       WCHAR *buf, size_t cap, int *nullp)
{
    HRESULT hr;
    buf[0] = 0;
    *nullp = 0;
    if (!alloc) return p_fmt(key, pv, flags, buf, (DWORD)cap);
    {
        PWSTR out = NULL;
        hr = p_fmtalloc(key, pv, flags, &out);
        *nullp = (out == NULL);
        if (out) {
            wcsncpy(buf, out, cap - 1);
            buf[cap - 1] = 0;
            CoTaskMemFree(out);
        }
    }
    return hr;
}

static void make_sig(char *sig, size_t n, HRESULT hr, int nullp, const WCHAR *buf)
{
    char txt[600];
    wtoa(buf, txt, sizeof(txt));
    snprintf(sig, n, "%s%s text=[%s]", hrname(hr), nullp ? " ptr=NULL" : "", txt);
}

/* Formats a key and value with every flag value: prints each distinct answer once */
static void fmt_loop(int alloc, const char *label, REFPROPERTYKEY key, const PROPVARIANT *pv)
{
    static char seen[400][700];
    unsigned nseen = 0, f;
    const char *fn = alloc ? "PSFormatForDisplayAlloc" : "PSFormatForDisplay";
    static const DWORD extra[] = { 0x4000, 0x8000, 0x10000, 0x80000000UL };
    DWORD flags;
    unsigned x;

    for (f = 0; f <= 0x3FFF + ARRAY_SIZE(extra); f++) {
        WCHAR buf[256];
        char sig[700];
        HRESULT hr;
        int nullp = 0;
        unsigned s;
        int dup = 0;

        flags = (f <= 0x3FFF) ? f : extra[f - 0x4000];
        hr = run_fmt(alloc, key, pv, flags, buf, ARRAY_SIZE(buf), &nullp);
        make_sig(sig, sizeof(sig), hr, nullp, buf);
        if (f == 0) {
            strcpy(seen[nseen++], sig);
            printf("%s: %s key=%s flags=0x%04lx %s\n", fn, label, keylabel(key), (unsigned long)flags, sig);
        } else {
            for (s = 0; s < nseen; s++) if (!strcmp(seen[s], sig)) { dup = 1; break; }
            if (!dup) {
                if (nseen < ARRAY_SIZE(seen)) strcpy(seen[nseen++], sig);
                printf("%s: %s key=%s flags=0x%04lx %s\n", fn, label, keylabel(key), (unsigned long)flags, sig);
            }
        }
    }
    x = (unsigned)nseen;
    printf("%s: %s key=%s distinct answers %u\n", fn, label, keylabel(key), x);
}

static void fmt_one(const char *label, REFPROPERTYKEY key, const PROPVARIANT *pv, DWORD flags, DWORD cch)
{
    WCHAR buf[128];
    char txt[600];
    HRESULT hr;
    unsigned i;
    for (i = 0; i < ARRAY_SIZE(buf); i++) buf[i] = L'X';
    hr = p_fmt(key, pv, flags, buf, cch);
    wtoa_lim(buf, cch, txt, sizeof(txt));
    printf("PSFormatForDisplay: %s key=%s flags=0x%04lx cch=%lu %s text=[%s]\n", label, keylabel(key),
           (unsigned long)flags, (unsigned long)cch, hrname(hr), txt);
}

static void fmt_one_alloc(const char *label, REFPROPERTYKEY key, const PROPVARIANT *pv, DWORD flags)
{
    PWSTR out = (PWSTR)(ULONG_PTR)1;
    char txt[600];
    HRESULT hr = p_fmtalloc(key, pv, flags, &out);
    if (out && out != (PWSTR)(ULONG_PTR)1) {
        wtoa(out, txt, sizeof(txt));
        printf("PSFormatForDisplayAlloc: %s key=%s flags=0x%04lx %s text=[%s]\n", label, keylabel(key),
               (unsigned long)flags, hrname(hr), txt);
        CoTaskMemFree(out);
    } else {
        printf("PSFormatForDisplayAlloc: %s key=%s flags=0x%04lx %s out %s\n", label, keylabel(key),
               (unsigned long)flags, hrname(hr), ptrstate((void *)out, (void *)(ULONG_PTR)1));
    }
}

static void test_format(void)
{
    PROPVARIANT v;
    FILETIME ft;
    SYSTEMTIME st;
    static const WCHAR *vec_items[] = { L"alpha", L"beta" };
    PROPERTYKEY fake;
    DWORD cch;

    if (!p_fmt || skip("PSFormatForDisplay")) return;
    mkkey(&fake, &g_fake, 2);

    memset(&st, 0, sizeof(st));
    st.wYear = 2010; st.wMonth = 6; st.wDay = 15; st.wHour = 12;
    SystemTimeToFileTime(&st, &ft);

    pv_str(&v, L"Hello World");
    fmt_one("string", &PKEY_Title, &v, 0, 64);
    fmt_one("string", &PKEY_Title, &v, PDFF_FILENAME, 64);
    fmt_one("string", &PKEY_Title, &v, PDFF_PREFIXNAME, 64);
    PropVariantClear(&v);

    pv_str(&v, L"");
    fmt_one("empty string", &PKEY_Title, &v, 0, 64);
    PropVariantClear(&v);
    pv_str(&v, L"   ");
    fmt_one("spaces", &PKEY_Title, &v, 0, 64);
    PropVariantClear(&v);
    pv_str(&v, L"a\tb\nc\r\x200e" L"d");
    fmt_one("control chars", &PKEY_Title, &v, 0, 64);
    PropVariantClear(&v);
    pv_str(&v, NULL);
    fmt_one("NULL string pointer", &PKEY_Title, &v, 0, 64);
    PropVariantClear(&v);

    pv_clear_raw(&v);
    fmt_one("VT_EMPTY", &PKEY_Title, &v, 0, 64);
    fmt_one("VT_EMPTY", &fake, &v, 0, 64);
    v.vt = VT_NULL;
    fmt_one("VT_NULL", &PKEY_Title, &v, 0, 64);

    pv_ui8(&v, 1048576);
    fmt_one("size 1 MiB", &PKEY_Size, &v, 0, 64);
    pv_ui8(&v, 0);
    fmt_one("size 0", &PKEY_Size, &v, 0, 64);
    pv_ui8(&v, 1023);
    fmt_one("size 1023", &PKEY_Size, &v, 0, 64);
    pv_ui8(&v, 1536);
    fmt_one("size 1536", &PKEY_Size, &v, 0, 64);
    pv_ui8(&v, 12345678901ULL);
    fmt_one("size big", &PKEY_Size, &v, 0, 64);
    pv_ui8(&v, 0xFFFFFFFFFFFFFFFFULL);
    fmt_one("size max", &PKEY_Size, &v, 0, 64);
    pv_ui4(&v, 42);
    fmt_one("size as ui4", &PKEY_Size, &v, 0, 64);

    pv_ui4(&v, 3);
    fmt_one("rating 3", &PKEY_Rating, &v, 0, 64);
    pv_ui4(&v, 0);
    fmt_one("rating 0", &PKEY_Rating, &v, 0, 64);
    pv_ui4(&v, 99);
    fmt_one("rating 99", &PKEY_Rating, &v, 0, 64);

    pv_ft(&v, ft);
    fmt_one("date", &PKEY_DateModified, &v, 0, 64);
    fmt_one("date", &PKEY_DateModified, &v, PDFF_SHORTTIME, 64);
    fmt_one("date", &PKEY_DateModified, &v, PDFF_LONGTIME, 64);
    fmt_one("date", &PKEY_DateModified, &v, PDFF_LONGDATE, 64);
    fmt_one("date", &PKEY_DateModified, &v, PDFF_HIDETIME, 64);
    fmt_one("date", &PKEY_DateModified, &v, PDFF_HIDEDATE, 64);
    fmt_one("date", &PKEY_DateModified, &v, PDFF_SHORTDATE, 64);
    PropVariantClear(&v);

    pv_vec(&v, vec_items, 2);
    fmt_one("vector of strings", &PKEY_Keywords, &v, 0, 64);
    PropVariantClear(&v);
    pv_vec(&v, vec_items, 0);
    fmt_one("empty vector", &PKEY_Keywords, &v, 0, 64);
    PropVariantClear(&v);

    pv_ui4(&v, 0x1801);
    fmt_one("file attributes RCO", &PKEY_FileAttributes, &v, 0, 64);
    PropVariantClear(&v);
    pv_ui4(&v, 42);
    fmt_one("unknown key, ui4", &fake, &v, 0, 64);
    pv_str(&v, L"plain text");
    fmt_one("unknown key, string", &fake, &v, 0, 64);
    PropVariantClear(&v);
    pv_bool(&v, VARIANT_TRUE);
    fmt_one("unknown key, bool", &fake, &v, 0, 64);
    fmt_one("title, bool", &PKEY_Title, &v, 0, 64);
    PropVariantClear(&v);
    pv_r8(&v, 3.5);
    fmt_one("unknown key, double", &fake, &v, 0, 64);
    PropVariantClear(&v);

    /* Buffer sizes with a string of five characters */
    pv_str(&v, L"Hello");
    for (cch = 0; cch <= 7; cch++) fmt_one("buffer size", &PKEY_Title, &v, 0, cch);
    PropVariantClear(&v);

    /* Every flag value; prints each distinct answer */
    pv_str(&v, L"Hello World");
    fmt_loop(0, "string", &PKEY_Title, &v);
    PropVariantClear(&v);
    pv_ui8(&v, 1048576);
    fmt_loop(0, "size", &PKEY_Size, &v);
    pv_ft(&v, ft);
    fmt_loop(0, "date", &PKEY_DateModified, &v);
    PropVariantClear(&v);
    pv_ui4(&v, 3);
    fmt_loop(0, "rating", &PKEY_Rating, &v);
    pv_ui4(&v, 0x1801);
    fmt_loop(0, "attributes", &PKEY_FileAttributes, &v);
    pv_ui4(&v, 42);
    fmt_loop(0, "unknown ui4", &fake, &v);
    PropVariantClear(&v);
}

static void test_formatalloc(void)
{
    PROPVARIANT v;
    FILETIME ft;
    SYSTEMTIME st;
    static const WCHAR *vec_items[] = { L"alpha", L"beta" };

    if (!p_fmtalloc || skip("PSFormatForDisplayAlloc")) return;

    memset(&st, 0, sizeof(st));
    st.wYear = 2010; st.wMonth = 6; st.wDay = 15; st.wHour = 12;
    SystemTimeToFileTime(&st, &ft);

    pv_str(&v, L"Hello World");
    fmt_one_alloc("string", &PKEY_Title, &v, PDFF_DEFAULT);
    fmt_one_alloc("string", &PKEY_Title, &v, PDFF_FILENAME);
    PropVariantClear(&v);
    pv_str(&v, L"");
    fmt_one_alloc("empty string", &PKEY_Title, &v, PDFF_DEFAULT);
    PropVariantClear(&v);
    pv_str(&v, NULL);
    fmt_one_alloc("NULL string pointer", &PKEY_Title, &v, PDFF_DEFAULT);
    PropVariantClear(&v);
    pv_clear_raw(&v);
    fmt_one_alloc("VT_EMPTY", &PKEY_Title, &v, PDFF_DEFAULT);
    v.vt = VT_NULL;
    fmt_one_alloc("VT_NULL", &PKEY_Title, &v, PDFF_DEFAULT);
    pv_ui8(&v, 1048576);
    fmt_one_alloc("size 1 MiB", &PKEY_Size, &v, PDFF_DEFAULT);
    pv_ui8(&v, 0);
    fmt_one_alloc("size 0", &PKEY_Size, &v, PDFF_DEFAULT);
    pv_ui4(&v, 3);
    fmt_one_alloc("rating 3", &PKEY_Rating, &v, PDFF_DEFAULT);
    pv_ft(&v, ft);
    fmt_one_alloc("date", &PKEY_DateModified, &v, PDFF_DEFAULT);
    fmt_one_alloc("date", &PKEY_DateModified, &v, PDFF_LONGDATE | PDFF_LONGTIME);
    PropVariantClear(&v);
    pv_vec(&v, vec_items, 2);
    fmt_one_alloc("vector of strings", &PKEY_Keywords, &v, PDFF_DEFAULT);
    PropVariantClear(&v);
    pv_bool(&v, VARIANT_TRUE);
    fmt_one_alloc("bool", &PKEY_Title, &v, PDFF_DEFAULT);
    PropVariantClear(&v);

    /* Every flag value, with the result of PSFormatForDisplay compared */
    pv_str(&v, L"Hello World");
    fmt_loop(1, "string", &PKEY_Title, &v);
    PropVariantClear(&v);
    pv_ui8(&v, 1048576);
    fmt_loop(1, "size", &PKEY_Size, &v);
    pv_ft(&v, ft);
    fmt_loop(1, "date", &PKEY_DateModified, &v);
    PropVariantClear(&v);
    pv_ui4(&v, 3);
    fmt_loop(1, "rating", &PKEY_Rating, &v);
    PropVariantClear(&v);
}

/* Coerces one value in place, then prints the result */
static void coerce_show(const char *label, REFPROPERTYKEY key, PROPVARIANT *pv)
{
    char t[600];
    HRESULT hr = p_coerce(key, pv);
    pvtext(pv, t, sizeof(t));
    printf("PSCoerceToCanonicalValue: %s key=%s %s value=%s\n", label, keylabel(key), hrname(hr), t);
    PropVariantClear(pv);
}

/* Coerces a value of every base type with zero payload, printing each distinct result */
static void coerce_type_loop(REFPROPERTYKEY key)
{
    static char seen[64][700];
    unsigned nseen = 0, vt, s;
    static const unsigned skipv[] = { 8, 9, 12, 13, 26, 27, 28, 29, 30, 31 };
    for (vt = 0; vt <= 64; vt++) {
        PROPVARIANT pv;
        HRESULT hr;
        char sig[700], t[600];
        unsigned k;
        int skipit = 0, dup = 0;
        if (vt == 32 || vt == 33 || (vt > 31 && vt != 64)) continue;
        for (k = 0; k < ARRAY_SIZE(skipv); k++) if (skipv[k] == vt) skipit = 1;
        if (skipit) continue;
        pv_clear_raw(&pv);
        pv.vt = (VARTYPE)vt;
        hr = p_coerce(key, &pv);
        pvtext(&pv, t, sizeof(t));
        sprintf(sig, "%s %s", hrname(hr), t);
        for (s = 0; s < nseen; s++) if (!strcmp(seen[s], sig)) dup = 1;
        if (!dup) {
            if (nseen < ARRAY_SIZE(seen)) strcpy(seen[nseen++], sig);
            printf("PSCoerceToCanonicalValue: type loop key=%s input vt 0x%04x -> %s\n", keylabel(key), vt, sig);
        }
        PropVariantClear(&pv);
    }
}

static void test_coerce(void)
{
    PROPVARIANT v;
    FILETIME ft, zero;
    SYSTEMTIME st;
    static const WCHAR *dup_items[] = { L"a", L"a" };
    static const WCHAR *ord_items[] = { L"b", L"a" };
    static const WCHAR *kw_items[] = { L"Friend/Bob", L"Friend" };

    if (!p_coerce || skip("PSCoerceToCanonicalValue")) return;

    memset(&st, 0, sizeof(st));
    st.wYear = 2010; st.wMonth = 6; st.wDay = 15; st.wHour = 12;
    SystemTimeToFileTime(&st, &ft);
    zero.dwLowDateTime = 0;
    zero.dwHighDateTime = 0;

    pv_clear_raw(&v);
    coerce_show("VT_EMPTY", &PKEY_Title, &v);
    v.vt = VT_NULL;
    coerce_show("VT_NULL", &PKEY_Title, &v);
    pv_str(&v, L"  Hello  ");
    coerce_show("padded string", &PKEY_Title, &v);
    pv_str(&v, L"");
    coerce_show("empty string", &PKEY_Title, &v);
    pv_str(&v, L"   ");
    coerce_show("spaces", &PKEY_Title, &v);
    pv_str(&v, NULL);
    coerce_show("NULL string pointer", &PKEY_Title, &v);
    pv_str(&v, L"Hello");
    coerce_show("plain string", &PKEY_Title, &v);
    pv_i4(&v, 42);
    coerce_show("i4 to title", &PKEY_Title, &v);
    pv_bool(&v, VARIANT_TRUE);
    coerce_show("bool to title", &PKEY_Title, &v);
    pv_r8(&v, 2.5);
    coerce_show("double to title", &PKEY_Title, &v);

    pv_ui4(&v, 7);
    coerce_show("ui4 7 to rating", &PKEY_Rating, &v);
    pv_ui4(&v, 0xFFFFFFFFUL);
    coerce_show("ui4 max to rating", &PKEY_Rating, &v);
    pv_str(&v, L"3");
    coerce_show("string 3 to rating", &PKEY_Rating, &v);
    pv_str(&v, L"abc");
    coerce_show("string abc to rating", &PKEY_Rating, &v);
    pv_r8(&v, 3.7);
    coerce_show("double 3.7 to rating", &PKEY_Rating, &v);
    pv_i4(&v, -5);
    coerce_show("i4 -5 to rating", &PKEY_Rating, &v);
    pv_ui8(&v, 77);
    coerce_show("ui8 77 to rating", &PKEY_Rating, &v);

    pv_ui4(&v, 7);
    coerce_show("ui4 7 to size", &PKEY_Size, &v);
    pv_i4(&v, -5);
    coerce_show("i4 -5 to size", &PKEY_Size, &v);
    pv_str(&v, L"1234");
    coerce_show("string 1234 to size", &PKEY_Size, &v);

    pv_ft(&v, ft);
    coerce_show("valid filetime to date", &PKEY_DateModified, &v);
    pv_ft(&v, zero);
    coerce_show("zero filetime to date", &PKEY_DateModified, &v);
    pv_ui4(&v, 5);
    coerce_show("ui4 to date", &PKEY_DateModified, &v);

    pv_vec(&v, kw_items, 2);
    coerce_show("keywords with tree path", &PKEY_Keywords, &v);
    pv_vec(&v, dup_items, 2);
    coerce_show("keywords with duplicate", &PKEY_Keywords, &v);
    pv_vec(&v, ord_items, 2);
    coerce_show("keywords reversed", &PKEY_Keywords, &v);
    pv_vec(&v, ord_items, 0);
    coerce_show("keywords empty vector", &PKEY_Keywords, &v);
    pv_str(&v, L"single");
    coerce_show("string to keywords", &PKEY_Keywords, &v);

    pv_ui4(&v, 5);
    coerce_show("unknown key ui4", &(PROPERTYKEY){ { 0x5a1c7e10, 0x1b2c, 0x4d3e, { 0x8f, 0x40, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc } }, 2 }, &v);

    /* Every rating value from 0 to 99; prints the ones that change */
    {
        unsigned r;
        for (r = 0; r <= 99; r++) {
            PROPVARIANT rv;
            HRESULT hr;
            char t[600];
            pv_ui4(&rv, r);
            hr = p_coerce(&PKEY_Rating, &rv);
            pvtext(&rv, t, sizeof(t));
            if (hr != S_OK || rv.vt != VT_UI4 || rv.ulVal != r)
                printf("PSCoerceToCanonicalValue: rating loop input %u -> %s %s\n", r, hrname(hr), t);
            PropVariantClear(&rv);
        }
    }

    /* Every base type with zero payload */
    coerce_type_loop(&PKEY_Rating);
    coerce_type_loop(&PKEY_Title);
}

/* PSLookupPropertyHandlerCLSID: extensions, case, empty and missing paths */
static void lookup_one(const char *label, const WCHAR *path, CLSID *out_clsid)
{
    CLSID c;
    HRESULT hr;
    const char *state;
    memset(&c, 0xAA, sizeof(c));
    hr = p_lookup(path, &c);
    if (SUCCEEDED(hr)) state = all_zero(&c) ? "zero" : "valid";
    else if (all_zero(&c)) state = "zeroed";
    else if (c.Data1 == 0xAAAAAAAA) state = "unchanged";
    else state = "set";
    printf("PSLookupPropertyHandlerCLSID: %s %s clsid %s\n", label, hrname(hr), state);
    if (out_clsid) *out_clsid = c;
}

static void test_lookup(void)
{
    static const WCHAR *exts[] = {
        L".txt", L".TXT", L".jpg", L".JPG", L".png", L".mp3", L".mp4", L".wav", L".docx", L".xlsx",
        L".pptx", L".pdf", L".html", L".zip", L".exe", L".dll", L".lnk", L".bmp", L".flac", L".csv",
        L".gap_unknown_ext_xyz", L""
    };
    static const WCHAR *paths[] = {
        L"", L"file.txt", L"C:\\", L"C:\\gap_r3_psfmt_missing", L"C:\\gap_r3_psfmt_missing\\file.txt"
    };
    unsigned i;
    CLSID a, b;

    if (!p_lookup || skip("PSLookupPropertyHandlerCLSID")) return;

    for (i = 0; i < ARRAY_SIZE(paths); i++) {
        char lab[64];
        sprintf(lab, "path %u", i);
        lookup_one(lab, paths[i], NULL);
    }
    for (i = 0; i < ARRAY_SIZE(exts); i++) {
        WCHAR path[260];
        char lab[80], ext[64];
        wtoa(exts[i], ext, sizeof(ext));
        wcscpy(path, L"C:\\gap_r3_psfmt_missing\\file");
        wcscat(path, exts[i]);
        sprintf(lab, "ext [%s]", ext);
        lookup_one(lab, path, NULL);
    }

    /* Same extension in lower and upper case */
    {
        WCHAR p1[260], p2[260];
        HRESULT h1, h2;
        wcscpy(p1, L"C:\\gap_r3_psfmt_missing\\file.txt");
        wcscpy(p2, L"C:\\gap_r3_psfmt_missing\\file.TXT");
        memset(&a, 0, sizeof(a));
        memset(&b, 0, sizeof(b));
        h1 = p_lookup(p1, &a);
        h2 = p_lookup(p2, &b);
        printf("PSLookupPropertyHandlerCLSID: .txt and .TXT %s / %s, clsid %s\n", hrname(h1), hrname(h2),
               memcmp(&a, &b, sizeof(a)) == 0 ? "same" : "different");
    }
}

/* In-memory IPropertyStore used as the store for PSGetPropertyValue and PSSetPropertyValue */
typedef struct Mock {
    IPropertyStoreVtbl *lpVtbl;
    LONG ref;
    DWORD n;
    PROPERTYKEY keys[8];
    PROPVARIANT vals[8];
    HRESULT get_hr;
    HRESULT set_hr;
    DWORD set_calls;
    DWORD commit_calls;
    PROPERTYKEY last_key;
    VARTYPE last_vt;
} Mock;

static int mock_index(const Mock *m, REFPROPERTYKEY k)
{
    DWORD i;
    for (i = 0; i < m->n; i++) if (key_eq(&m->keys[i], k)) return (int)i;
    return -1;
}

static void mock_put(Mock *m, REFPROPERTYKEY k, const PROPVARIANT *pv)
{
    int i = mock_index(m, k);
    if (i < 0) {
        if (m->n >= ARRAY_SIZE(m->keys)) return;
        i = (int)m->n++;
        m->keys[i] = *k;
        memset(&m->vals[i], 0, sizeof(m->vals[i]));
    } else {
        PropVariantClear(&m->vals[i]);
    }
    PropVariantCopy(&m->vals[i], pv);
}

static HRESULT STDMETHODCALLTYPE ms_QueryInterface(IPropertyStore *This, REFIID riid, void **ppv)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IPropertyStore)) {
        *ppv = This;
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE ms_AddRef(IPropertyStore *This)
{
    Mock *m = (Mock *)This;
    return (ULONG)InterlockedIncrement(&m->ref);
}

static ULONG STDMETHODCALLTYPE ms_Release(IPropertyStore *This)
{
    Mock *m = (Mock *)This;
    return (ULONG)InterlockedDecrement(&m->ref);
}

static HRESULT STDMETHODCALLTYPE ms_GetCount(IPropertyStore *This, DWORD *c)
{
    Mock *m = (Mock *)This;
    *c = m->n;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE ms_GetAt(IPropertyStore *This, DWORD i, PROPERTYKEY *k)
{
    Mock *m = (Mock *)This;
    if (i >= m->n) return E_INVALIDARG;
    *k = m->keys[i];
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE ms_GetValue(IPropertyStore *This, REFPROPERTYKEY k, PROPVARIANT *pv)
{
    Mock *m = (Mock *)This;
    int i;
    PropVariantInit(pv);
    if (m->get_hr != S_OK) return m->get_hr;
    i = mock_index(m, k);
    if (i < 0) return S_OK;
    return PropVariantCopy(pv, &m->vals[i]);
}

static HRESULT STDMETHODCALLTYPE ms_SetValue(IPropertyStore *This, REFPROPERTYKEY k, REFPROPVARIANT pv)
{
    Mock *m = (Mock *)This;
    m->set_calls++;
    m->last_key = *k;
    m->last_vt = pv->vt;
    if (m->set_hr != S_OK) return m->set_hr;
    mock_put(m, k, pv);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE ms_Commit(IPropertyStore *This)
{
    Mock *m = (Mock *)This;
    m->commit_calls++;
    return S_OK;
}

static IPropertyStoreVtbl mock_vtbl = {
    ms_QueryInterface, ms_AddRef, ms_Release, ms_GetCount, ms_GetAt, ms_GetValue, ms_SetValue, ms_Commit
};

static Mock *mock_new(void)
{
    Mock *m = calloc(1, sizeof(*m));
    m->lpVtbl = &mock_vtbl;
    m->ref = 1;
    return m;
}

static void mock_free(Mock *m)
{
    DWORD i;
    for (i = 0; i < m->n; i++) PropVariantClear(&m->vals[i]);
    free(m);
}

static void test_getpv(void)
{
    Mock *m;
    IPropertyDescription *d;
    PROPVARIANT out, v;
    HRESULT hr;
    unsigned i;

    if (!p_getpv || skip("PSGetPropertyValue")) return;

    m = mock_new();
    pv_str(&v, L"Hello");
    mock_put(m, &PKEY_Title, &v);
    PropVariantClear(&v);
    pv_ui4(&v, 4);
    mock_put(m, &PKEY_Rating, &v);
    PropVariantClear(&v);
    pv_ft(&v, (FILETIME){ 0, 0 });
    mock_put(m, &PKEY_DateModified, &v);
    PropVariantClear(&v);

    {
        const PROPERTYKEY *keys[] = { &PKEY_Title, &PKEY_Rating, &PKEY_Size, &PKEY_DateModified, &PKEY_Keywords };
        static const char *labels[] = { "Title", "Rating", "Size", "DateModified", "Keywords" };
        for (i = 0; i < ARRAY_SIZE(keys); i++) {
            char t[600];
            d = desc_for(keys[i]);
            if (!d) { printf("PSGetPropertyValue: %s no description\n", labels[i]); continue; }
            out.vt = 0x7777;
            hr = p_getpv((IPropertyStore *)m, d, &out);
            pvtext(&out, t, sizeof(t));
            printf("PSGetPropertyValue: store has %s ppd=%s %s value=%s\n", labels[i], labels[i], hrname(hr), t);
            if (SUCCEEDED(hr)) PropVariantClear(&out);
            desc_release(d);
        }
    }

    /* Store whose GetValue fails */
    m->get_hr = E_FAIL;
    d = desc_for(&PKEY_Title);
    if (d) {
        out.vt = 0x7777;
        hr = p_getpv((IPropertyStore *)m, d, &out);
        {
            char t[600];
            pvtext(&out, t, sizeof(t));
            printf("PSGetPropertyValue: failing store Title %s out %s\n", hrname(hr),
                   out.vt == 0x7777 ? "unchanged" : t);
        }
        if (SUCCEEDED(hr)) PropVariantClear(&out);
        desc_release(d);
    }
    m->get_hr = S_OK;

    /* Same store, description of a property that is present, checked twice */
    d = desc_for(&PKEY_Title);
    if (d) {
        for (i = 0; i < 2; i++) {
            char t[600];
            out.vt = 0x7777;
            hr = p_getpv((IPropertyStore *)m, d, &out);
            pvtext(&out, t, sizeof(t));
            printf("PSGetPropertyValue: repeat %u Title %s value=%s\n", i + 1, hrname(hr), t);
            PropVariantClear(&out);
        }
        desc_release(d);
    }

    mock_free(m);
}

static void test_setpv(void)
{
    Mock *m;
    IPropertyDescription *dt, *dr, *ds, *dd;
    HRESULT hr;
    unsigned step;

    if (!p_setpv || skip("PSSetPropertyValue")) return;

    m = mock_new();
    dt = desc_for(&PKEY_Title);
    dr = desc_for(&PKEY_Rating);
    ds = desc_for(&PKEY_Size);
    dd = desc_for(&PKEY_DateModified);
    if (!dt || !dr || !ds || !dd) { printf("PSSetPropertyValue: no description\n"); return; }

    for (step = 0; step < 14; step++) {
        char label[64], stored[600];
        DWORD sc = m->set_calls, cc = m->commit_calls;
        IPropertyDescription *d = dt;
        PROPVARIANT val;
        const PROPERTYKEY *k = &PKEY_Title;
        int have;
        switch (step) {
        case 0: d = dt; k = &PKEY_Title; pv_str(&val, L"New title"); strcpy(label, "Title string"); break;
        case 1: d = dt; k = &PKEY_Title; pv_str(&val, L"  spaced  "); strcpy(label, "Title padded"); break;
        case 2: d = dt; k = &PKEY_Title; pv_str(&val, L""); strcpy(label, "Title empty"); break;
        case 3: d = dt; k = &PKEY_Title; pv_clear_raw(&val); strcpy(label, "Title VT_EMPTY"); break;
        case 4: d = dt; k = &PKEY_Title; pv_clear_raw(&val); val.vt = VT_NULL; strcpy(label, "Title VT_NULL"); break;
        case 5: d = dt; k = &PKEY_Title; pv_i4(&val, 42); strcpy(label, "Title from i4"); break;
        case 6: d = dr; k = &PKEY_Rating; pv_ui4(&val, 5); strcpy(label, "Rating ui4"); break;
        case 7: d = dr; k = &PKEY_Rating; pv_str(&val, L"4"); strcpy(label, "Rating from string"); break;
        case 8: d = dr; k = &PKEY_Rating; pv_r8(&val, 3.7); strcpy(label, "Rating from double"); break;
        case 9: d = ds; k = &PKEY_Size; pv_ui8(&val, 1234); strcpy(label, "Size ui8"); break;
        case 10: d = dd; k = &PKEY_DateModified; pv_ft(&val, (FILETIME){ 0, 0 }); strcpy(label, "DateModified zero"); break;
        case 11: d = dt; k = &PKEY_Title; pv_str(&val, L"Fails"); strcpy(label, "Title with failing store"); m->set_hr = E_FAIL; break;
        case 12: d = dt; k = &PKEY_Title; pv_str(&val, L"Fails again"); strcpy(label, "Title with failing store, again"); break;
        default: d = dr; k = &PKEY_Rating; pv_ui4(&val, 1); strcpy(label, "Rating after failing store"); m->set_hr = S_OK; break;
        }
        hr = p_setpv((IPropertyStore *)m, d, &val);
        have = mock_index(m, k);
        if (have >= 0) pvtext(&m->vals[have], stored, sizeof(stored));
        else strcpy(stored, "absent");
        {
            char sv[600];
            pvtext(&val, sv, sizeof(sv));
            printf("PSSetPropertyValue: %s %s key=%s sent %s store received key %s vt 0x%04x\n", label,
                   hrname(hr), keylabel(&m->last_key), sv,
                   key_eq(&m->last_key, k) ? "matches" : "differs", (unsigned)m->last_vt);
        }
        printf("PSSetPropertyValue: %s set calls +%lu commit calls +%lu stored %s\n", label,
               (unsigned long)(m->set_calls - sc), (unsigned long)(m->commit_calls - cc), stored);
        PropVariantClear(&val);
    }
    mock_free(m);
    desc_release(dt);
    desc_release(dr);
    desc_release(ds);
    desc_release(dd);
}

/* PSGetNamedPropertyFromPropertyStorage: a serialized store from a memory store, names and sizes */
static void test_getnamed(void)
{
    static const WCHAR *names[] = {
        L"System.Title", L"Title", L"System.Rating", L"Rating", L"System.Size",
        L"NoSuchName", L"", L"system.title", L"gap.custom"
    };
    static const char *cbl[] = { "full", "zero", "minus one" };
    IPropertyStore *store = NULL;
    IPersistSerializedPropStorage *pers = NULL;
    SERIALIZEDPROPSTORAGE *psps = NULL;
    DWORD cb = 0, i, c;
    HRESULT hr;
    PROPVARIANT v;
    PROPERTYKEY fk;

    if (!p_getnamed || skip("PSGetNamedPropertyFromPropertyStorage")) return;
    if (!p_create) {
        printf("PSGetNamedPropertyFromPropertyStorage: no memory property store\n");
        return;
    }

    hr = p_create(&IID_IPropertyStore, (void **)&store);
    if (FAILED(hr)) {
        printf("PSGetNamedPropertyFromPropertyStorage: memory store %s\n", hrname(hr));
        return;
    }
    pv_str(&v, L"Hello");
    IPropertyStore_SetValue(store, &PKEY_Title, &v);
    PropVariantClear(&v);
    pv_ui4(&v, 4);
    IPropertyStore_SetValue(store, &PKEY_Rating, &v);
    mkkey(&fk, &g_fake, 7);
    pv_ui4(&v, 99);
    IPropertyStore_SetValue(store, &fk, &v);

    hr = IPropertyStore_QueryInterface(store, &IID_IPersistSerializedPropStorage, (void **)&pers);
    printf("PSGetNamedPropertyFromPropertyStorage: IPersistSerializedPropStorage %s\n", hrname(hr));
    if (FAILED(hr)) {
        IPropertyStore_Release(store);
        return;
    }
    hr = IPersistSerializedPropStorage_GetPropertyStorage(pers, &psps, &cb);
    printf("PSGetNamedPropertyFromPropertyStorage: GetPropertyStorage %s, buffer %s\n", hrname(hr),
           (SUCCEEDED(hr) && psps && cb) ? "present" : "absent");

    if (SUCCEEDED(hr) && psps && cb) {
        for (i = 0; i < ARRAY_SIZE(names); i++) {
            for (c = 0; c < 3; c++) {
                DWORD use = c == 0 ? cb : (c == 1 ? 0 : cb - 1);
                char nm[200], t[600];
                pv_clear_raw(&v);
                v.vt = 0x7777;
                hr = p_getnamed((PCUSERIALIZEDPROPSTORAGE)psps, use, names[i], &v);
                wtoa(names[i], nm, sizeof(nm));
                pvtext(&v, t, sizeof(t));
                printf("PSGetNamedPropertyFromPropertyStorage: name=[%s] cb=%s %s out %s\n", nm, cbl[c],
                       hrname(hr), v.vt == 0x7777 ? "unchanged" : t);
                if (SUCCEEDED(hr)) PropVariantClear(&v);
            }
        }
    }

    if (psps) CoTaskMemFree(psps);
    if (pers) ((IUnknown *)pers)->lpVtbl->Release((IUnknown *)pers);
    IPropertyStore_Release(store);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    g_ps = LoadLibraryA("propsys.dll");
    if (!g_ps) {
        printf("propsys.dll: load failed\n");
        return 1;
    }
#define LOAD(var, type, name) var = (type)GetProcAddress(g_ps, name); if (!var) printf("%s: missing\n", name)
    LOAD(p_getdescbyname, t_getdescbyname, "PSGetPropertyDescriptionByName");
    LOAD(p_getdesc, t_getdesc, "PSGetPropertyDescription");
    LOAD(p_getname, t_getname, "PSGetNameFromPropertyKey");
    LOAD(p_fmt, t_fmt, "PSFormatForDisplay");
    LOAD(p_fmtalloc, t_fmtalloc, "PSFormatForDisplayAlloc");
    LOAD(p_coerce, t_coerce, "PSCoerceToCanonicalValue");
    LOAD(p_lookup, t_lookup, "PSLookupPropertyHandlerCLSID");
    LOAD(p_getpv, t_getpv, "PSGetPropertyValue");
    LOAD(p_setpv, t_setpv, "PSSetPropertyValue");
    LOAD(p_getnamed, t_getnamed, "PSGetNamedPropertyFromPropertyStorage");
    LOAD(p_create, t_create, "PSCreateMemoryPropertyStore");
#undef LOAD

    test_getdescbyname();
    test_getdesc();
    test_getname();
    test_format();
    test_formatalloc();
    test_coerce();
    test_lookup();
    test_getpv();
    test_setpv();
    test_getnamed();

    CoUninitialize();
    return 0;
}
