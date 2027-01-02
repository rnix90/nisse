/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Second round for the oleaut32 RPC user marshal routines: interface arrays
 * with their own IID, and NULL BSTRs in variants and BSTR arrays (size
 * against the bytes marshaled).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <propidl.h>

typedef unsigned char *(WINAPI *sa_marshal_fn)(ULONG *, unsigned char *, LPSAFEARRAY *);
typedef unsigned char *(WINAPI *sa_unmarshal_fn)(ULONG *, unsigned char *, LPSAFEARRAY *);
typedef ULONG (WINAPI *sa_size_fn)(ULONG *, ULONG, LPSAFEARRAY *);
typedef unsigned char *(WINAPI *var_marshal_fn)(ULONG *, unsigned char *, VARIANT *);
typedef unsigned char *(WINAPI *var_unmarshal_fn)(ULONG *, unsigned char *, VARIANT *);
typedef ULONG (WINAPI *var_size_fn)(ULONG *, ULONG, VARIANT *);

#define WIRE_SIZE 4096
#define CTX_DIFF MSHCTX_DIFFERENTMACHINE

static sa_marshal_fn p_sa_marshal;
static sa_unmarshal_fn p_sa_unmarshal;
static sa_size_fn p_sa_size;
static var_marshal_fn p_var_marshal;
static var_unmarshal_fn p_var_unmarshal;
static var_size_fn p_var_size;

/* An IID that is neither IUnknown nor IDispatch */
static const GUID test_iid = {0x6f2a1c40, 0x1d3e, 0x4b8a, {0x9c, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77}};

/*
 * Every call that may raise runs in its own thread. An exception that nothing
 * handles reaches guard_filter, which ends that thread with the exception code.
 */
typedef void (*job_fn)(void);

static DWORD WINAPI job_thread(LPVOID p)
{
    ((job_fn)p)();
    return 0;
}

static LONG WINAPI guard_filter(EXCEPTION_POINTERS *ep)
{
    ExitThread(ep->ExceptionRecord->ExceptionCode);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* Returns 0 when fn returned, else the exception code it raised */
static DWORD run_job(job_fn fn)
{
    DWORD code = 0;
    HANDLE h = CreateThread(NULL, 0, job_thread, (LPVOID)fn, 0, NULL);

    if (!h) return 0xffffffff;
    WaitForSingleObject(h, INFINITE);
    GetExitCodeThread(h, &code);
    CloseHandle(h);
    return code;
}

static void * __RPC_USER user_alloc(size_t size)
{
    return CoTaskMemAlloc(size);
}

static void __RPC_USER user_free(void *p)
{
    CoTaskMemFree(p);
}

/* A wire buffer filled with 0xaa, so that bytes nobody writes stay known */
static unsigned char *wire_new(void)
{
    unsigned char *p = malloc(WIRE_SIZE);

    memset(p, 0xaa, WIRE_SIZE);
    return p;
}

/* Build a USER_MARSHAL_CB the way RPC does; the tested call gets &cb.Flags */
static void cb_init(USER_MARSHAL_CB *cb, MIDL_STUB_MESSAGE *stub, RPC_MESSAGE *rpc,
                    unsigned char *buf, MSHCTX ctx, int type)
{
    memset(rpc, 0, sizeof(*rpc));
    rpc->Buffer = buf;
    rpc->BufferLength = WIRE_SIZE;

    memset(stub, 0, sizeof(*stub));
    stub->RpcMsg = rpc;
    stub->Buffer = buf;
    stub->pfnAllocate = user_alloc;
    stub->pfnFree = user_free;

    memset(cb, 0, sizeof(*cb));
    cb->Flags = MAKELONG(ctx, NDR_LOCAL_DATA_REPRESENTATION);
    cb->pStubMsg = stub;
    cb->Signature = USER_MARSHAL_CB_SIGNATURE;
    cb->CBType = type;
}

static void hex_dump(char *out, size_t n, const unsigned char *p, size_t len)
{
    size_t i;

    out[0] = 0;
    for (i = 0; i < len && strlen(out) + 4 < n; i++)
    {
        char b[4];
        sprintf(b, "%02x", p[i]);
        strcat(out, b);
    }
}

/* Shared state of the jobs below */
static unsigned char *g_buf;
static MSHCTX g_ctx;
static LPSAFEARRAY g_psa;
static VARIANT *g_var;
static ULONG g_flags;
static ULONG g_size;
static unsigned char *g_ret;

static void job_sa_marshal(void)
{
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;

    cb_init(&cb, &stub, &rpc, g_buf, g_ctx, USER_MARSHAL_CB_MARSHALL);
    g_ret = p_sa_marshal(&cb.Flags, g_buf, &g_psa);
}

static void job_sa_unmarshal(void)
{
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;

    cb_init(&cb, &stub, &rpc, g_buf, g_ctx, USER_MARSHAL_CB_UNMARSHALL);
    g_ret = p_sa_unmarshal(&cb.Flags, g_buf, &g_psa);
}

static void job_var_marshal(void)
{
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;

    cb_init(&cb, &stub, &rpc, g_buf, g_ctx, USER_MARSHAL_CB_MARSHALL);
    g_ret = p_var_marshal(&cb.Flags, g_buf, g_var);
}

static void job_var_unmarshal(void)
{
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;

    cb_init(&cb, &stub, &rpc, g_buf, g_ctx, USER_MARSHAL_CB_UNMARSHALL);
    g_ret = p_var_unmarshal(&cb.Flags, g_buf, g_var);
}

/* Marshal a safearray; returns the wire length, the bytes go to w */
static size_t marshal_sa(LPSAFEARRAY psa, unsigned char *w, DWORD *code)
{
    g_buf = w;
    g_ctx = CTX_DIFF;
    g_psa = psa;
    g_ret = NULL;
    *code = run_job(job_sa_marshal);
    return *code ? 0 : (size_t)(g_ret - w);
}

/* Unmarshal wire bytes into a NULL safearray and print what came out */
static void unmarshal_sa_print(const char *label, const unsigned char *wire, size_t len)
{
    unsigned char *w = wire_new();
    DWORD code;

    memcpy(w, wire, len);
    g_buf = w;
    g_ctx = CTX_DIFF;
    g_psa = NULL;
    g_ret = NULL;
    code = run_job(job_sa_unmarshal);
    if (code)
        printf("%s: unmarshal raised 0x%lx\n", label, (unsigned long)code);
    else
    {
        printf("%s: unmarshal ok, off %ld, cDims %u, features 0x%x, elements %lu\n", label,
               (long)(g_ret - w), g_psa->cDims, (unsigned)g_psa->fFeatures,
               (unsigned long)g_psa->rgsabound[0].cElements);
        SafeArrayDestroy(g_psa);
    }
    free(w);
}

/* Unmarshal a BSTR array wire and print each element: NULL or its length */
static void unmarshal_sa_bstr_print(const char *label, const unsigned char *wire, size_t len)
{
    unsigned char *w = wire_new();
    DWORD code;
    BSTR *d;
    ULONG i;

    memcpy(w, wire, len);
    g_buf = w;
    g_ctx = CTX_DIFF;
    g_psa = NULL;
    g_ret = NULL;
    code = run_job(job_sa_unmarshal);
    if (code)
        printf("%s: unmarshal raised 0x%lx\n", label, (unsigned long)code);
    else
    {
        d = g_psa->pvData;
        printf("%s: unmarshal ok, off %ld, cDims %u, features 0x%x", label,
               (long)(g_ret - w), g_psa->cDims, (unsigned)g_psa->fFeatures);
        for (i = 0; i < g_psa->rgsabound[0].cElements; i++)
            printf(", elem %lu %s", (unsigned long)i, d[i] ? "set" : "NULL");
        printf("\n");
        if (d[1]) printf("%s: elem 1 length %u\n", label, (unsigned)SysStringLen(d[1]));
        SafeArrayDestroy(g_psa);
    }
    free(w);
}

/* A one-dimensional array of vt with its interface id set to iid */
static void iid_case(const char *label, VARTYPE vt, const GUID *iid)
{
    SAFEARRAYBOUND b = {2, 0};
    LPSAFEARRAY psa = SafeArrayCreateEx(vt, 1, &b, NULL);
    unsigned char *w = wire_new();
    char hex[1024];
    DWORD code;
    size_t len;

    if (!psa)
    {
        printf("%s: create failed\n", label);
        free(w);
        return;
    }
    SafeArraySetIID(psa, iid);
    printf("%s: features 0x%x\n", label, (unsigned)psa->fFeatures);
    len = marshal_sa(psa, w, &code);
    if (code)
        printf("%s: marshal raised 0x%lx\n", label, (unsigned long)code);
    else
    {
        printf("%s: wire %lu bytes\n", label, (unsigned long)len);
        unmarshal_sa_print(label, w, len);
    }
    SafeArrayDestroy(psa);
    free(w);
}

/* A BSTR array with one NULL and one "ab": Size, then the wire */
static void null_bstr_array_case(void)
{
    SAFEARRAYBOUND b = {2, 0};
    LPSAFEARRAY psa = SafeArrayCreateEx(VT_BSTR, 1, &b, NULL);
    unsigned char *w = wire_new();
    BSTR *data;
    ULONG flags = MAKELONG(CTX_DIFF, NDR_LOCAL_DATA_REPRESENTATION);
    ULONG size;
    char hex[1024];
    DWORD code;
    size_t len;

    SafeArrayAccessData(psa, (void **)&data);
    data[0] = NULL;
    data[1] = SysAllocString(L"ab");
    SafeArrayUnaccessData(psa);

    len = marshal_sa(psa, w, &code);
    if (code)
        printf("BSTR array {NULL, ab}: marshal raised 0x%lx\n", (unsigned long)code);
    else
    {
        printf("BSTR array {NULL, ab}: wire %lu bytes\n", (unsigned long)len);
        unmarshal_sa_bstr_print("BSTR array {NULL, ab}", w, len);
    }
    SafeArrayDestroy(psa);
    free(w);
}

/* A VT_BSTR variant holding bstr (NULL or "ab"): Size, then the wire */
static void variant_bstr_case(const char *label, BSTR bstr)
{
    VARIANT v;
    unsigned char *w = wire_new();
    ULONG flags = MAKELONG(CTX_DIFF, NDR_LOCAL_DATA_REPRESENTATION);
    ULONG size;
    char hex[1024];
    DWORD code;
    size_t len;
    unsigned char *ret;

    VariantInit(&v);
    V_VT(&v) = VT_BSTR;
    V_BSTR(&v) = bstr;

    g_buf = w;
    g_ctx = CTX_DIFF;
    g_var = &v;
    g_ret = NULL;
    code = run_job(job_var_marshal);
    if (code)
    {
        printf("%s: marshal raised 0x%lx\n", label, (unsigned long)code);
    }
    else
    {
        ret = g_ret;
        len = ret - w;
        /* a string's wire bytes hold pointer-derived ids, so only NULL is shown */
        if (!bstr)
        {
            hex_dump(hex, sizeof(hex), w, len);
            printf("%s: wire %lu bytes %s\n", label, (unsigned long)len, hex);
        }
        else
            printf("%s: wire %lu bytes\n", label, (unsigned long)len);

        /* and back into a cleared variant */
        {
            VARIANT back;
            unsigned char *r = wire_new();

            memcpy(r, w, len);
            VariantInit(&back);
            g_buf = r;
            g_var = &back;
            g_ret = NULL;
            code = run_job(job_var_unmarshal);
            if (code)
                printf("%s: unmarshal raised 0x%lx\n", label, (unsigned long)code);
            else
                printf("%s: unmarshal vt 0x%x, bstr %s, off %ld\n", label,
                       (unsigned)V_VT(&back), V_BSTR(&back) ? "set" : "NULL",
                       (long)(g_ret - r));
            VariantClear(&back);
            free(r);
        }
    }
    VariantClear(&v);
    free(w);
}

int main(void)
{
    HMODULE oleaut;
    GUID iunk_guid;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);
    SetUnhandledExceptionFilter(guard_filter);

    oleaut = LoadLibraryA("oleaut32.dll");
    p_sa_marshal = (sa_marshal_fn)GetProcAddress(oleaut, "LPSAFEARRAY_UserMarshal");
    p_sa_unmarshal = (sa_unmarshal_fn)GetProcAddress(oleaut, "LPSAFEARRAY_UserUnmarshal");
    p_sa_size = (sa_size_fn)GetProcAddress(oleaut, "LPSAFEARRAY_UserSize");
    p_var_marshal = (var_marshal_fn)GetProcAddress(oleaut, "VARIANT_UserMarshal");
    p_var_unmarshal = (var_unmarshal_fn)GetProcAddress(oleaut, "VARIANT_UserUnmarshal");
    p_var_size = (var_size_fn)GetProcAddress(oleaut, "VARIANT_UserSize");

    if (!p_sa_marshal) printf("LPSAFEARRAY_UserMarshal: missing\n");
    if (!p_sa_unmarshal) printf("LPSAFEARRAY_UserUnmarshal: missing\n");
    if (!p_sa_size) printf("LPSAFEARRAY_UserSize: missing\n");
    if (!p_var_marshal) printf("VARIANT_UserMarshal: missing\n");
    if (!p_var_unmarshal) printf("VARIANT_UserUnmarshal: missing\n");
    if (!p_var_size) printf("VARIANT_UserSize: missing\n");
    if (!p_sa_marshal || !p_sa_unmarshal || !p_sa_size || !p_var_marshal || !p_var_unmarshal || !p_var_size)
        return 1;

    /* interface arrays: the IID decides the flags; the wire must keep them */
    iid_case("IUnknown array, custom IID", VT_UNKNOWN, &test_iid);
    iid_case("IDispatch array, custom IID", VT_DISPATCH, &test_iid);
    CLSIDFromString(L"{00000000-0000-0000-C000-000000000046}", &iunk_guid);
    iid_case("IUnknown array, IUnknown IID", VT_UNKNOWN, &iunk_guid);

    /* NULL BSTR: size against the bytes marshaled */
    variant_bstr_case("VT_BSTR variant NULL", NULL);
    variant_bstr_case("VT_BSTR variant ab", SysAllocString(L"ab"));
    null_bstr_array_case();

    return 0;
}
