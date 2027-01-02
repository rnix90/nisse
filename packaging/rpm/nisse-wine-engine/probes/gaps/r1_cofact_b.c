/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests error paths of combase apartment shutdown registration, activation
 * factory registration, the apartment identifier and restricted error info. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

typedef void *HSTRG;
typedef void *RO_COOKIE;
typedef void *APT_COOKIE;
typedef HRESULT (WINAPI *get_factory_t)(HSTRG, void **);

typedef HRESULT (WINAPI *fn_WindowsCreateString_t)(const WCHAR *, UINT32, HSTRG *);
typedef HRESULT (WINAPI *fn_WindowsDeleteString_t)(HSTRG);
typedef HRESULT (WINAPI *fn_RoInitialize_t)(int);
typedef void (WINAPI *fn_RoUninitialize_t)(void);
typedef HRESULT (WINAPI *fn_RoGetApartmentIdentifier_t)(UINT64 *);
typedef HRESULT (WINAPI *fn_RoRegisterForApartmentShutdown_t)(void *, UINT64 *, APT_COOKIE *);
typedef HRESULT (WINAPI *fn_RoUnregisterForApartmentShutdown_t)(APT_COOKIE);
typedef HRESULT (WINAPI *fn_RoRegisterActivationFactories_t)(HSTRG *, get_factory_t *, UINT32, RO_COOKIE *);
typedef HRESULT (WINAPI *fn_RoGetMatchingRestrictedErrorInfo_t)(HRESULT, void **);

static fn_WindowsCreateString_t p_WindowsCreateString;
static fn_WindowsDeleteString_t p_WindowsDeleteString;
static fn_RoInitialize_t p_RoInitialize;
static fn_RoUninitialize_t p_RoUninitialize;
static fn_RoGetApartmentIdentifier_t p_RoGetApartmentIdentifier;
static fn_RoRegisterForApartmentShutdown_t p_RoRegisterForApartmentShutdown;
static fn_RoUnregisterForApartmentShutdown_t p_RoUnregisterForApartmentShutdown;
static fn_RoRegisterActivationFactories_t p_RoRegisterActivationFactories;
static fn_RoGetMatchingRestrictedErrorInfo_t p_RoGetMatchingRestrictedErrorInfo;

static const GUID iid_unknown = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID iid_agile_object = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
static const GUID iid_apartment_shutdown = {0xa2f05a09, 0x27a2, 0x42b5, {0xbc, 0x0e, 0xac, 0x16, 0x3e, 0xf4, 0x9d, 0x9b}};

static int sentinel_obj;
#define SENT ((void *)&sentinel_obj)
#define SENT_ID 0x5a5a5a5a5a5a5a5aULL

/* Object of IApartmentShutdown; agile = 0 makes it refuse IAgileObject. */
typedef struct ShutVtbl {
    HRESULT (WINAPI *QueryInterface)(void *, const GUID *, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    void (WINAPI *OnUninitialize)(void *, UINT64);
} ShutVtbl;

typedef struct ShutObj {
    const ShutVtbl *vtbl;
    LONG refs;
    int agile;
    int calls;
} ShutObj;

typedef struct IUnkVtbl {
    HRESULT (WINAPI *QueryInterface)(void *, const GUID *, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
} IUnkVtbl;

static void put_hr(HRESULT hr)
{
    switch ((unsigned long)hr) {
    case 0x00000000UL: printf("S_OK"); break;
    case 0x00000001UL: printf("S_FALSE"); break;
    case 0x80004001UL: printf("E_NOTIMPL"); break;
    case 0x80004002UL: printf("E_NOINTERFACE"); break;
    case 0x80004003UL: printf("E_POINTER"); break;
    case 0x80004005UL: printf("E_FAIL"); break;
    case 0x8000FFFFUL: printf("E_UNEXPECTED"); break;
    case 0x8007000EUL: printf("E_OUTOFMEMORY"); break;
    case 0x80070057UL: printf("E_INVALIDARG"); break;
    case 0x80040154UL: printf("REGDB_E_CLASSNOTREG"); break;
    case 0x800401F0UL: printf("CO_E_NOTINITIALIZED"); break;
    case 0x800401F1UL: printf("CO_E_ALREADYINITIALIZED"); break;
    default: printf("0x%08lx", (unsigned long)hr); break;
    }
}

static void put_ptr(const void *p, const void *before)
{
    if (p == before)
        printf("unchanged");
    else if (!p)
        printf("NULL");
    else
        printf("set");
}

static void put_id(UINT64 id)
{
    if (id == SENT_ID)
        printf("unchanged");
    else
        printf("changed");
}

static HSTRG mk(const WCHAR *s)
{
    HSTRG h = NULL;

    if (FAILED(p_WindowsCreateString(s, (UINT32)wcslen(s), &h)))
        return NULL;
    return h;
}

static HRESULT WINAPI shut_qi(void *self, const GUID *riid, void **out)
{
    ShutObj *o = self;

    if (!out)
        return E_POINTER;
    if (!memcmp(riid, &iid_unknown, sizeof(GUID)) || !memcmp(riid, &iid_apartment_shutdown, sizeof(GUID))
            || (o->agile && !memcmp(riid, &iid_agile_object, sizeof(GUID)))) {
        *out = self;
        o->refs++;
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
    (void)id;
    ((ShutObj *)self)->calls++;
}

static const ShutVtbl shut_vtbl = {shut_qi, shut_addref, shut_release, shut_uninit};

static ShutObj obj_agile, obj_plain;

static HRESULT WINAPI get_factory(HSTRG name, void **factory)
{
    (void)name;
    (void)factory;
    return E_NOTIMPL;
}

/* RoRegisterForApartmentShutdown error paths; identifier and cookie are sentinels first */
static void shutdown_case(const char *label, void *callback, UINT64 *id_out, int use_cookie_ptr)
{
    APT_COOKIE ck = (APT_COOKIE)SENT;
    UINT64 id = SENT_ID;
    HRESULT hr;

    hr = p_RoRegisterForApartmentShutdown(callback, id_out ? id_out : &id,
                                          use_cookie_ptr ? &ck : NULL);
    printf("%s: hr=", label);
    put_hr(hr);
    printf(" identifier=");
    put_id(id_out ? *id_out : id);
    if (use_cookie_ptr) {
        printf(" cookie=");
        put_ptr(ck, SENT);
    }
    printf("\n");
    if (SUCCEEDED(hr) && ck != SENT)
        p_RoUnregisterForApartmentShutdown(ck);
}

/* null_out: pass a NULL output pointer instead of a real one */
static void error_info_case(const char *label, HRESULT query, int null_out)
{
    void *info = SENT;
    HRESULT hr;

    if (null_out)
        hr = p_RoGetMatchingRestrictedErrorInfo(query, NULL);
    else
        hr = p_RoGetMatchingRestrictedErrorInfo(query, &info);
    printf("%s: hr=", label);
    put_hr(hr);
    if (!null_out) {
        printf(" info=");
        put_ptr(info, SENT);
    }
    printf("\n");
    if (!null_out && info && info != SENT)
        (*(IUnkVtbl **)info)->Release(info);
}

int main(void)
{
    HMODULE combase = LoadLibraryA("combase.dll");
    HSTRG names[1], none = NULL;
    RO_COOKIE rcookie = (RO_COOKIE)SENT;
    get_factory_t cbs[1] = {get_factory};
    UINT64 id = SENT_ID;
    HRESULT hr;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (!combase) {
        printf("combase.dll: missing\n");
        return 1;
    }
#define LOAD(name, type) \
    do { \
        p_##name = (type)(void *)GetProcAddress(combase, #name); \
        if (!p_##name) \
            printf(#name ": missing\n"); \
    } while (0)
    LOAD(WindowsCreateString, fn_WindowsCreateString_t);
    LOAD(WindowsDeleteString, fn_WindowsDeleteString_t);
    LOAD(RoInitialize, fn_RoInitialize_t);
    LOAD(RoUninitialize, fn_RoUninitialize_t);
    LOAD(RoGetApartmentIdentifier, fn_RoGetApartmentIdentifier_t);
    LOAD(RoRegisterForApartmentShutdown, fn_RoRegisterForApartmentShutdown_t);
    LOAD(RoUnregisterForApartmentShutdown, fn_RoUnregisterForApartmentShutdown_t);
    LOAD(RoRegisterActivationFactories, fn_RoRegisterActivationFactories_t);
    LOAD(RoGetMatchingRestrictedErrorInfo, fn_RoGetMatchingRestrictedErrorInfo_t);
#undef LOAD
    if (!p_WindowsCreateString || !p_WindowsDeleteString) {
        printf("HSTRING helpers missing\n");
        return 1;
    }

    obj_agile.vtbl = obj_plain.vtbl = &shut_vtbl;
    obj_agile.refs = obj_plain.refs = 1;
    obj_agile.agile = 1;
    obj_plain.agile = 0;

    /* Before RoInitialize */
    if (p_RoGetApartmentIdentifier) {
        id = SENT_ID;
        hr = p_RoGetApartmentIdentifier(&id);
        printf("RoGetApartmentIdentifier before RoInitialize: hr=");
        put_hr(hr);
        printf(" identifier=");
        put_id(id);
        printf("\n");
    }
    if (p_RoUnregisterForApartmentShutdown) {
        hr = p_RoUnregisterForApartmentShutdown(NULL);
        printf("RoUnregisterForApartmentShutdown NULL before RoInitialize: hr=");
        put_hr(hr);
        printf("\n");
    }

    hr = p_RoInitialize(1);
    printf("RoInitialize: hr=");
    put_hr(hr);
    printf("\n");

    /* Apartment shutdown argument checks */
    if (p_RoUnregisterForApartmentShutdown) {
        hr = p_RoUnregisterForApartmentShutdown(NULL);
        printf("RoUnregisterForApartmentShutdown NULL: hr=");
        put_hr(hr);
        printf("\n");
    }
    if (p_RoRegisterForApartmentShutdown) {
        shutdown_case("RoRegisterForApartmentShutdown non-agile callback", &obj_plain, NULL, 1);
        printf("non-agile callback calls=%d refs=%ld\n", obj_plain.calls, (long)obj_plain.refs);
    }

    /* Restricted error info for success codes and NULL output */
    if (p_RoGetMatchingRestrictedErrorInfo) {
        error_info_case("RoGetMatchingRestrictedErrorInfo S_OK", S_OK, 0);
        error_info_case("RoGetMatchingRestrictedErrorInfo S_FALSE", S_FALSE, 0);
        error_info_case("RoGetMatchingRestrictedErrorInfo E_INVALIDARG", E_INVALIDARG, 0);
    }

    /* Activation factory registration argument checks */
    if (p_RoRegisterActivationFactories && p_WindowsCreateString) {
        names[0] = mk(L"Nisse.R1Cofact.Missing");

        rcookie = (RO_COOKIE)SENT;
        hr = p_RoRegisterActivationFactories(names, cbs, 0, &rcookie);
        printf("RoRegisterActivationFactories count 0: hr=");
        put_hr(hr);
        printf(" cookie=");
        put_ptr(rcookie, SENT);
        printf("\n");

        rcookie = (RO_COOKIE)SENT;
        rcookie = (RO_COOKIE)SENT;
        hr = p_RoRegisterActivationFactories(&none, cbs, 1, &rcookie);
        printf("RoRegisterActivationFactories empty class name: hr=");
        put_hr(hr);
        printf(" cookie=");
        put_ptr(rcookie, SENT);
        printf("\n");

        p_WindowsDeleteString(names[0]);
    }

    if (p_RoUninitialize)
        p_RoUninitialize();
    printf("RoUninitialize done\n");
    if (combase)
        FreeLibrary(combase);
    printf("done\n");
    return 0;
}
