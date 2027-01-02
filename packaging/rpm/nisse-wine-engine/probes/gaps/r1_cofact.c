/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests combase HSTRING helpers, Windows Runtime activation factories,
 * apartment shutdown callbacks and restricted error info. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

typedef void *HSTRG;
typedef void *RO_COOKIE;
typedef void *APT_COOKIE;
typedef HRESULT (WINAPI *insp_cb_t)(void *, UINT_PTR, UINT32, BYTE *);
typedef HRESULT (WINAPI *get_factory_t)(HSTRG, void **);

typedef HRESULT (WINAPI *fn_WindowsCreateString_t)(const WCHAR *, UINT32, HSTRG *);
typedef HRESULT (WINAPI *fn_WindowsDeleteString_t)(HSTRG);
typedef const WCHAR *(WINAPI *fn_WindowsGetStringRawBuffer_t)(HSTRG, UINT32 *);
typedef HRESULT (WINAPI *fn_WindowsInspectString_t)(UINT_PTR, USHORT, insp_cb_t, void *, UINT32 *, UINT_PTR *);
typedef HRESULT (WINAPI *fn_WindowsReplaceString_t)(HSTRG, HSTRG, HSTRG, HSTRG *);
typedef HRESULT (WINAPI *fn_RoInitialize_t)(int);
typedef void (WINAPI *fn_RoUninitialize_t)(void);
typedef void (WINAPI *fn_RoClearError_t)(void);
typedef HRESULT (WINAPI *fn_RoGetActivationFactory_t)(HSTRG, const GUID *, void **);
typedef HRESULT (WINAPI *fn_RoGetApartmentIdentifier_t)(UINT64 *);
typedef HRESULT (WINAPI *fn_RoRegisterForApartmentShutdown_t)(void *, UINT64 *, APT_COOKIE *);
typedef HRESULT (WINAPI *fn_RoUnregisterForApartmentShutdown_t)(APT_COOKIE);
typedef HRESULT (WINAPI *fn_RoRegisterActivationFactories_t)(HSTRG *, get_factory_t *, UINT32, RO_COOKIE *);
typedef void (WINAPI *fn_RoRevokeActivationFactories_t)(RO_COOKIE);
typedef HRESULT (WINAPI *fn_RoGetMatchingRestrictedErrorInfo_t)(HRESULT, void **);
typedef void (WINAPI *fn_SysFreeString_t)(void *);

static fn_WindowsCreateString_t p_WindowsCreateString;
static fn_WindowsDeleteString_t p_WindowsDeleteString;
static fn_WindowsGetStringRawBuffer_t p_WindowsGetStringRawBuffer;
static fn_WindowsInspectString_t p_WindowsInspectString;
static fn_WindowsReplaceString_t p_WindowsReplaceString;
static fn_RoInitialize_t p_RoInitialize;
static fn_RoUninitialize_t p_RoUninitialize;
static fn_RoClearError_t p_RoClearError;
static fn_RoGetActivationFactory_t p_RoGetActivationFactory;
static fn_RoGetApartmentIdentifier_t p_RoGetApartmentIdentifier;
static fn_RoRegisterForApartmentShutdown_t p_RoRegisterForApartmentShutdown;
static fn_RoUnregisterForApartmentShutdown_t p_RoUnregisterForApartmentShutdown;
static fn_RoRegisterActivationFactories_t p_RoRegisterActivationFactories;
static fn_RoRevokeActivationFactories_t p_RoRevokeActivationFactories;
static fn_RoGetMatchingRestrictedErrorInfo_t p_RoGetMatchingRestrictedErrorInfo;
static fn_SysFreeString_t p_SysFreeString;

static const GUID iid_unknown = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID iid_inspectable = {0xaf86e2e0, 0xb12d, 0x4c6a, {0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90}};
static const GUID iid_activation_factory = {0x00000035, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID iid_agile_object = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
static const GUID iid_apartment_shutdown = {0xa2f05a09, 0x27a2, 0x42b5, {0xbc, 0x0e, 0xac, 0x16, 0x3e, 0xf4, 0x9d, 0x9b}};

static int sentinel_obj;
#define SENT ((void *)&sentinel_obj)
#define SENT_ERR 0xdeadbeefUL

/* Object of IApartmentShutdown: counts calls and keeps the identifier it got. */
typedef struct ShutVtbl {
    HRESULT (WINAPI *QueryInterface)(void *, const GUID *, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    void (WINAPI *OnUninitialize)(void *, UINT64);
} ShutVtbl;

typedef struct ShutObj {
    const ShutVtbl *vtbl;
    LONG refs;
    int calls;
    UINT64 id;
} ShutObj;

/* Object of IActivationFactory; it also serves as IInspectable. */
typedef struct FactVtbl {
    HRESULT (WINAPI *QueryInterface)(void *, const GUID *, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    HRESULT (WINAPI *GetIids)(void *, ULONG *, GUID **);
    HRESULT (WINAPI *GetRuntimeClassName)(void *, HSTRG *);
    HRESULT (WINAPI *GetTrustLevel)(void *, int *);
    HRESULT (WINAPI *ActivateInstance)(void *, void **);
} FactVtbl;

typedef struct FactObj {
    const FactVtbl *vtbl;
    LONG refs;
} FactObj;

/* IRestrictedErrorInfo method table. */
typedef struct RestrVtbl {
    HRESULT (WINAPI *QueryInterface)(void *, const GUID *, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    HRESULT (WINAPI *GetErrorDetails)(void *, WCHAR **, HRESULT *, WCHAR **, WCHAR **);
    HRESULT (WINAPI *GetReference)(void *, WCHAR **);
} RestrVtbl;

static const WCHAR factory_class[] = L"Nisse.R1Cofact.Factory";
static const WCHAR missing_class[] = L"Nisse.R1Cofact.Missing";

static int insp_calls;
static int factory_calls;

static void put_hr(HRESULT hr)
{
    switch ((unsigned long)hr) {
    case 0x00000000UL: printf("S_OK"); break;
    case 0x00000001UL: printf("S_FALSE"); break;
    case 0x80004001UL: printf("E_NOTIMPL"); break;
    case 0x80004002UL: printf("E_NOINTERFACE"); break;
    case 0x80004003UL: printf("E_POINTER"); break;
    case 0x80004005UL: printf("E_FAIL"); break;
    case 0x8007000EUL: printf("E_OUTOFMEMORY"); break;
    case 0x80070057UL: printf("E_INVALIDARG"); break;
    case 0x80040154UL: printf("REGDB_E_CLASSNOTREG"); break;
    case 0x800401F0UL: printf("CO_E_NOTINITIALIZED"); break;
    case 0x800401F1UL: printf("CO_E_ALREADYINITIALIZED"); break;
    default: printf("0x%08lx", (unsigned long)hr); break;
    }
}

static void put_err(void)
{
    DWORD e = GetLastError();

    if (e == SENT_ERR)
        printf(" last error=unchanged");
    else
        printf(" last error=changed");
}

static void put_ascii(const WCHAR *s, UINT32 n)
{
    UINT32 i;

    for (i = 0; i < n; i++)
        putchar(s[i] < 128 ? (char)s[i] : '?');
}

static HSTRG mk(const WCHAR *s)
{
    HSTRG h = NULL;

    /* NULL pointer and empty text both give the empty HSTRING (NULL handle) */
    if (!s)
        return NULL;
    if (FAILED(p_WindowsCreateString(s, (UINT32)wcslen(s), &h)))
        return NULL;
    return h;
}

/* IUnknown and IApartmentShutdown methods for ShutObj */
static HRESULT WINAPI shut_qi(void *self, const GUID *riid, void **out)
{
    if (!out)
        return E_POINTER;
    /* the object is agile: it may be called from any apartment */
    if (!memcmp(riid, &iid_unknown, sizeof(GUID)) || !memcmp(riid, &iid_apartment_shutdown, sizeof(GUID))
            || !memcmp(riid, &iid_agile_object, sizeof(GUID))) {
        *out = self;
        ((ShutObj *)self)->refs++;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI shut_addref(void *self)
{
    return (ULONG)++((ShutObj *)self)->refs;
}

static ULONG WINAPI shut_release(void *self)
{
    return (ULONG)--((ShutObj *)self)->refs;
}

static void WINAPI shut_uninit(void *self, UINT64 id)
{
    ShutObj *o = self;

    o->calls++;
    o->id = id;
}

static const ShutVtbl shut_vtbl = {shut_qi, shut_addref, shut_release, shut_uninit};

/* IUnknown, IInspectable and IActivationFactory methods for FactObj */
static HRESULT WINAPI fact_qi(void *self, const GUID *riid, void **out)
{
    if (!out)
        return E_POINTER;
    if (!memcmp(riid, &iid_unknown, sizeof(GUID)) || !memcmp(riid, &iid_inspectable, sizeof(GUID))
            || !memcmp(riid, &iid_activation_factory, sizeof(GUID))) {
        *out = self;
        ((FactObj *)self)->refs++;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI fact_addref(void *self)
{
    return (ULONG)++((FactObj *)self)->refs;
}

static ULONG WINAPI fact_release(void *self)
{
    return (ULONG)--((FactObj *)self)->refs;
}

static HRESULT WINAPI fact_get_iids(void *self, ULONG *count, GUID **iids)
{
    (void)self;
    if (!count || !iids)
        return E_POINTER;
    return E_NOTIMPL;
}

static HRESULT WINAPI fact_get_class_name(void *self, HSTRG *name)
{
    (void)self;
    if (!name)
        return E_POINTER;
    return p_WindowsCreateString(factory_class, (UINT32)wcslen(factory_class), name);
}

static HRESULT WINAPI fact_get_trust(void *self, int *level)
{
    (void)self;
    if (!level)
        return E_POINTER;
    *level = 0; /* BaseTrust */
    return S_OK;
}

/* ActivateInstance returns the factory object itself as an IInspectable */
static HRESULT WINAPI fact_activate(void *self, void **instance)
{
    if (!instance)
        return E_POINTER;
    *instance = self;
    ((FactObj *)self)->refs++;
    return S_OK;
}

static const FactVtbl fact_vtbl = {fact_qi, fact_addref, fact_release, fact_get_iids,
                                   fact_get_class_name, fact_get_trust, fact_activate};

static FactObj factory_obj;
static ShutObj obj_a, obj_b, obj_c, obj_p;

/* Activation factory callback passed to RoRegisterActivationFactories */
static HRESULT WINAPI get_factory(HSTRG name, void **factory)
{
    (void)name;
    if (!factory)
        return E_POINTER;
    factory_calls++;
    *factory = &factory_obj;
    factory_obj.refs++;
    return S_OK;
}

/* Memory reader for WindowsInspectString: the target is this process */
static HRESULT WINAPI insp_cb(void *ctx, UINT_PTR addr, UINT32 len, BYTE *buf)
{
    (void)ctx;
    insp_calls++;
    if (!addr || !len || !buf || IsBadReadPtr((const void *)addr, len))
        return E_INVALIDARG;
    memcpy(buf, (const void *)addr, len);
    return S_OK;
}

static void inspect_case(const char *label, HSTRG h, USHORT machine)
{
    UINT32 len = (UINT32)SENT_ERR;
    UINT_PTR addr = (UINT_PTR)SENT;
    UINT32 rawlen = 0;
    const WCHAR *raw;
    HRESULT hr;

    insp_calls = 0;
    SetLastError(SENT_ERR);
    hr = p_WindowsInspectString((UINT_PTR)h, machine, insp_cb, NULL, &len, &addr);
    printf("%s: hr=", label);
    put_hr(hr);
    printf(" length=");
    if (len == (UINT32)SENT_ERR)
        printf("unchanged");
    else
        printf("%u", (unsigned)len);
    printf(" address=");
    if (addr == (UINT_PTR)SENT)
        printf("unchanged");
    else if (addr == 0)
        printf("NULL");
    else
        printf("set");
    printf(" callback=%s", insp_calls ? "used" : "not used");
    if (SUCCEEDED(hr) && h && addr != 0 && addr != (UINT_PTR)SENT) {
        raw = p_WindowsGetStringRawBuffer(h, &rawlen);
        printf(" content=%s", (len == rawlen && !memcmp((const void *)addr, raw, len * sizeof(WCHAR))) ? "match" : "differs");
    }
    put_err();
    printf("\n");
}

static void replace_case(const char *label, const WCHAR *src, const WCHAR *oldv, const WCHAR *newv)
{
    HSTRG a = mk(src), b = mk(oldv), c = mk(newv);
    HSTRG out = SENT;
    UINT32 n = 0;
    const WCHAR *raw;
    HRESULT hr;

    SetLastError(SENT_ERR);
    hr = p_WindowsReplaceString(a, b, c, &out);
    printf("%s: hr=", label);
    put_hr(hr);
    if (out == SENT) {
        printf(" newString=unchanged");
    } else if (!out) {
        printf(" newString=NULL");
    } else {
        raw = p_WindowsGetStringRawBuffer(out, &n);
        printf(" result=\"");
        put_ascii(raw, n);
        printf("\" length=%u", (unsigned)n);
    }
    put_err();
    printf("\n");
    if (SUCCEEDED(hr) && out && out != SENT)
        p_WindowsDeleteString(out);
    p_WindowsDeleteString(a);
    p_WindowsDeleteString(b);
    p_WindowsDeleteString(c);
}

static void print_error_info(HRESULT query)
{
    void *info = NULL;
    HRESULT hr;
    WCHAR *desc = NULL, *rdesc = NULL, *sid = NULL, *ref = NULL;
    HRESULT err = 0;
    RestrVtbl *v;

    SetLastError(SENT_ERR);
    hr = p_RoGetMatchingRestrictedErrorInfo(query, &info);
    printf("RoGetMatchingRestrictedErrorInfo(query): hr=");
    put_hr(hr);
    printf(" info=%s", info ? "returned" : "NULL");
    put_err();
    printf("\n");
    if (FAILED(hr) || !info)
        return;

    v = *(RestrVtbl **)info;
    hr = v->GetErrorDetails(info, &desc, &err, &rdesc, &sid);
    printf("  GetErrorDetails: hr=");
    put_hr(hr);
    printf(" error=");
    if (err == query)
        printf("same as query");
    else
        put_hr(err);
    printf(" description=%s", desc && *desc ? "set" : "empty");
    printf("\n");
    hr = v->GetReference(info, &ref);
    printf("  GetReference: hr=");
    put_hr(hr);
    printf("\n");

    if (p_SysFreeString) {
        p_SysFreeString(desc);
        p_SysFreeString(rdesc);
        p_SysFreeString(sid);
        p_SysFreeString(ref);
    }
    v->Release(info);
}

int main(void)
{
    HMODULE combase = LoadLibraryA("combase.dll");
    HMODULE oleaut = LoadLibraryA("oleaut32.dll");
    HSTRG missing = NULL, emptystr = NULL;
    void *factory = NULL;
    RO_COOKIE reg_cookie = NULL;
    APT_COOKIE cka = NULL, ckb = NULL, ckc = NULL, ckp = NULL;
    UINT64 ida = 0, idb = 0, idc = 0, idp = 0, apt_id = 0;
    get_factory_t cbs[1] = {get_factory};
    HRESULT hr;

    if (!combase) {
        printf("combase.dll: missing\n");
        return 1;
    }
    if (oleaut)
        p_SysFreeString = (fn_SysFreeString_t)(void *)GetProcAddress(oleaut, "SysFreeString");

#define LOAD(name, type) \
    do { \
        p_##name = (type)(void *)GetProcAddress(combase, #name); \
        if (!p_##name) \
            printf(#name ": missing\n"); \
    } while (0)
    LOAD(WindowsCreateString, fn_WindowsCreateString_t);
    LOAD(WindowsDeleteString, fn_WindowsDeleteString_t);
    LOAD(WindowsGetStringRawBuffer, fn_WindowsGetStringRawBuffer_t);
    LOAD(WindowsInspectString, fn_WindowsInspectString_t);
    LOAD(WindowsReplaceString, fn_WindowsReplaceString_t);
    LOAD(RoInitialize, fn_RoInitialize_t);
    LOAD(RoUninitialize, fn_RoUninitialize_t);
    LOAD(RoClearError, fn_RoClearError_t);
    LOAD(RoGetActivationFactory, fn_RoGetActivationFactory_t);
    LOAD(RoGetApartmentIdentifier, fn_RoGetApartmentIdentifier_t);
    LOAD(RoRegisterForApartmentShutdown, fn_RoRegisterForApartmentShutdown_t);
    LOAD(RoUnregisterForApartmentShutdown, fn_RoUnregisterForApartmentShutdown_t);
    LOAD(RoRegisterActivationFactories, fn_RoRegisterActivationFactories_t);
    LOAD(RoRevokeActivationFactories, fn_RoRevokeActivationFactories_t);
    LOAD(RoGetMatchingRestrictedErrorInfo, fn_RoGetMatchingRestrictedErrorInfo_t);
#undef LOAD
    if (!p_WindowsCreateString || !p_WindowsDeleteString || !p_WindowsGetStringRawBuffer) {
        printf("HSTRING helpers missing\n");
        return 1;
    }

    factory_obj.vtbl = &fact_vtbl;
    factory_obj.refs = 1;
    obj_a.vtbl = obj_b.vtbl = obj_c.vtbl = obj_p.vtbl = &shut_vtbl;
    obj_a.refs = obj_b.refs = obj_c.refs = obj_p.refs = 1;

    /* WindowsInspectString: the target is a valid HSTRING in this process */
    if (p_WindowsInspectString) {
        HSTRG hello = mk(L"Hello");
        HSTRG uni = mk(L"caf\x00e9");
#ifdef _WIN64
        USHORT native = 0x8664; /* IMAGE_FILE_MACHINE_AMD64 */
#else
        USHORT native = 0x014c; /* IMAGE_FILE_MACHINE_I386 */
#endif
        inspect_case("WindowsInspectString Hello native machine", hello, native);
        inspect_case("WindowsInspectString empty native machine", NULL, native);
        inspect_case("WindowsInspectString caf-e-acute native machine", uni, native);
        inspect_case("WindowsInspectString Hello bad machine 0xffff", hello, 0xffff);
        inspect_case("WindowsInspectString Hello machine 0", hello, 0);
#ifndef _WIN64
        inspect_case("WindowsInspectString Hello AMD64 on 32-bit", hello, 0x8664);
#endif
        p_WindowsDeleteString(hello);
        p_WindowsDeleteString(uni);
    }

    /* WindowsReplaceString */
    if (p_WindowsReplaceString) {
        replace_case("WindowsReplaceString a-b-c - +", L"a-b-c", L"-", L"+");
        replace_case("WindowsReplaceString abc x y (not found)", L"abc", L"x", L"y");
        replace_case("WindowsReplaceString a-b-c - NULL", L"a-b-c", L"-", NULL);
        replace_case("WindowsReplaceString xabyabz ab Q", L"xabyabz", L"ab", L"Q");
        replace_case("WindowsReplaceString aaaa aa b", L"aaaa", L"aa", L"b");
        replace_case("WindowsReplaceString abc b bb (longer)", L"abc", L"b", L"bb");
        replace_case("WindowsReplaceString abc abcd (old longer)", L"abc", L"abcd", L"x");
        replace_case("WindowsReplaceString empty source", L"", L"a", L"b");
        replace_case("WindowsReplaceString abc empty old", L"abc", L"", L"x");
        replace_case("WindowsReplaceString NULL old", L"abc", NULL, L"x");
        replace_case("WindowsReplaceString caf-e-acute e e", L"caf\x00e9", L"\x00e9", L"e");
        SetLastError(SENT_ERR);
        {
            HSTRG a = mk(L"abc");
            hr = p_WindowsReplaceString(a, a, a, NULL);
            printf("WindowsReplaceString NULL newString: hr=");
            put_hr(hr);
            put_err();
            printf("\n");
            p_WindowsDeleteString(a);
        }
    }

    /* Activation factories before RoInitialize */
    if (p_RoRegisterActivationFactories && p_WindowsCreateString) {
        HSTRG names[1];
        names[0] = mk(factory_class);
        reg_cookie = NULL;
        SetLastError(SENT_ERR);
        hr = p_RoRegisterActivationFactories(names, (get_factory_t *)cbs, 1, &reg_cookie);
        printf("RoRegisterActivationFactories before RoInitialize: hr=");
        put_hr(hr);
        put_err();
        printf("\n");
        if (SUCCEEDED(hr) && reg_cookie && p_RoRevokeActivationFactories)
            p_RoRevokeActivationFactories(reg_cookie);
        p_WindowsDeleteString(names[0]);
    }

    if (p_RoGetActivationFactory && p_WindowsCreateString) {
        HSTRG name = mk(factory_class);
        factory = SENT;
        hr = p_RoGetActivationFactory(name, &iid_activation_factory, &factory);
        printf("RoGetActivationFactory before RoInitialize: hr=");
        put_hr(hr);
        printf(" factory=%s\n", factory == SENT ? "unchanged" : (factory ? "set" : "NULL"));
        p_WindowsDeleteString(name);
    }

    /* Apartment shutdown registration before RoInitialize */
    if (p_RoRegisterForApartmentShutdown) {
        hr = p_RoRegisterForApartmentShutdown(&obj_p, &idp, &ckp);
        printf("RoRegisterForApartmentShutdown before RoInitialize: hr=");
        put_hr(hr);
        printf("\n");
        if (SUCCEEDED(hr) && ckp && p_RoUnregisterForApartmentShutdown) {
            hr = p_RoUnregisterForApartmentShutdown(ckp);
            printf("  RoUnregisterForApartmentShutdown: hr=");
            put_hr(hr);
            printf("\n");
        }
    }

    /* Round 1: activation factories and apartment shutdown */
    if (p_RoInitialize) {
        hr = p_RoInitialize(1); /* RO_INIT_MULTITHREADED */
        printf("RoInitialize round 1: hr=");
        put_hr(hr);
        printf("\n");
    }

    if (p_RoGetActivationFactory && p_WindowsCreateString) {
        missing = mk(missing_class);
        factory = SENT;
        hr = p_RoGetActivationFactory(missing, &iid_activation_factory, &factory);
        printf("RoGetActivationFactory unregistered class: hr=");
        put_hr(hr);
        printf(" factory=%s", factory == SENT ? "unchanged" : (factory ? "set" : "NULL"));
        put_err();
        printf("\n");
        p_WindowsDeleteString(missing);

        emptystr = mk(L"");
        factory = SENT;
        hr = p_RoGetActivationFactory(emptystr, &iid_activation_factory, &factory);
        printf("RoGetActivationFactory empty class name: hr=");
        put_hr(hr);
        printf(" factory=%s\n", factory == SENT ? "unchanged" : (factory ? "set" : "NULL"));
    }

    if (p_RoRegisterActivationFactories && p_WindowsCreateString) {
        HSTRG names[1];
        names[0] = mk(factory_class);

        reg_cookie = NULL;
        SetLastError(SENT_ERR);
        hr = p_RoRegisterActivationFactories(names, (get_factory_t *)cbs, 1, &reg_cookie);
        printf("RoRegisterActivationFactories: hr=");
        put_hr(hr);
        printf(" cookie=%s", reg_cookie ? "set" : "NULL");
        put_err();
        printf("\n");

        if (SUCCEEDED(hr) && reg_cookie && p_RoGetActivationFactory) {
            factory = NULL;
            factory_calls = 0;
            hr = p_RoGetActivationFactory(names[0], &iid_activation_factory, &factory);
            printf("  RoGetActivationFactory registered: hr=");
            put_hr(hr);
            printf(" callback=%s", factory_calls ? "used" : "not used");
            if (SUCCEEDED(hr) && factory) {
                FactVtbl *fv = *(FactVtbl **)factory;
                HSTRG rname = NULL;
                HRESULT h2 = fv->GetRuntimeClassName(factory, &rname);
                UINT32 rlen = 0;
                const WCHAR *rraw = NULL;

                printf(" class name=");
                if (SUCCEEDED(h2) && rname) {
                    rraw = p_WindowsGetStringRawBuffer(rname, &rlen);
                    printf("%s", (rlen == wcslen(factory_class) && !wcsncmp(rraw, factory_class, rlen)) ? "match" : "differs");
                    p_WindowsDeleteString(rname);
                } else {
                    printf("unavailable");
                }
                {
                    void *inst = NULL;
                    HRESULT h3 = fv->ActivateInstance(factory, &inst);
                    printf(" ActivateInstance: hr=");
                    put_hr(h3);
                    printf(" instance=%s", inst ? "set" : "NULL");
                    if (inst)
                        (*(FactVtbl **)inst)->Release(inst);
                }
                fv->Release(factory);
            }
            printf("\n");
            if (p_RoRevokeActivationFactories)
                p_RoRevokeActivationFactories(reg_cookie);
            printf("RoRevokeActivationFactories: done\n");

            factory = SENT;
            hr = p_RoGetActivationFactory(names[0], &iid_activation_factory, &factory);
            printf("RoGetActivationFactory after revoke: hr=");
            put_hr(hr);
            printf(" factory=%s\n", factory == SENT ? "unchanged" : (factory ? "set" : "NULL"));
        }
        p_WindowsDeleteString(names[0]);
    }

    /* Apartment shutdown: A and B registered, B removed before RoUninitialize */
    if (p_RoRegisterForApartmentShutdown && p_RoGetApartmentIdentifier) {
        hr = p_RoRegisterForApartmentShutdown((void *)&obj_a, &ida, &cka);
        printf("RoRegisterForApartmentShutdown A: hr=");
        put_hr(hr);
        printf(" cookie=%s\n", cka ? "set" : "NULL");

        hr = p_RoRegisterForApartmentShutdown((void *)&obj_b, &idb, &ckb);
        printf("RoRegisterForApartmentShutdown B: hr=");
        put_hr(hr);
        printf(" cookie=%s\n", ckb ? "set" : "NULL");

        hr = p_RoGetApartmentIdentifier(&apt_id);
        printf("RoGetApartmentIdentifier: hr=");
        put_hr(hr);
        printf(" A id=%s B id=%s apartment id=%s\n",
               ida == idb ? "same as B" : "differs from B",
               ida == apt_id ? "equal" : "differs",
               ida == 0 ? "zero" : "nonzero");

        if (p_RoUnregisterForApartmentShutdown) {
            hr = p_RoUnregisterForApartmentShutdown(ckb);
            printf("RoUnregisterForApartmentShutdown B: hr=");
            put_hr(hr);
            printf("\n");
        }
        printf("before RoUninitialize: A calls=%d B calls=%d\n", obj_a.calls, obj_b.calls);
    }

    if (p_RoClearError)
        p_RoClearError();
    print_error_info(E_FAIL);
    print_error_info(E_INVALIDARG);

    if (p_RoUninitialize)
        p_RoUninitialize();
    printf("after RoUninitialize round 1: A calls=%d B calls=%d A id matches registration=%s\n",
           obj_a.calls, obj_b.calls, obj_a.calls && obj_a.id == ida ? "yes" : "no");

    /* Round 2: a new registration is also called once at shutdown */
    if (p_RoInitialize && p_RoRegisterForApartmentShutdown && p_RoUninitialize) {
        hr = p_RoInitialize(1);
        printf("RoInitialize round 2: hr=");
        put_hr(hr);
        printf("\n");
        hr = p_RoRegisterForApartmentShutdown((void *)&obj_c, &idc, &ckc);
        printf("RoRegisterForApartmentShutdown C: hr=");
        put_hr(hr);
        printf("\n");
        p_RoUninitialize();
        printf("after RoUninitialize round 2: A calls=%d B calls=%d C calls=%d C id matches registration=%s\n",
               obj_a.calls, obj_b.calls, obj_c.calls, obj_c.calls && obj_c.id == idc ? "yes" : "no");
    }

    if (combase)
        FreeLibrary(combase);
    if (oleaut)
        FreeLibrary(oleaut);
    if (emptystr)
        p_WindowsDeleteString(emptystr);
    printf("done\n");
    return 0;
}
