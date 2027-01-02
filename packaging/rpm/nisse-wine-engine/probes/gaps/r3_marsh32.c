/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Tests for the oleaut32 RPC user marshal routines:
 * BSTR_UserUnmarshal, LPSAFEARRAY_UserMarshal, LPSAFEARRAY_UserUnmarshal,
 * VARIANT_UserUnmarshal and VARIANT_UserFree.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <propidl.h>

typedef unsigned char *(WINAPI *bstr_unmarshal_fn)(ULONG *, unsigned char *, BSTR *);
typedef unsigned char *(WINAPI *sa_marshal_fn)(ULONG *, unsigned char *, LPSAFEARRAY *);
typedef unsigned char *(WINAPI *sa_unmarshal_fn)(ULONG *, unsigned char *, LPSAFEARRAY *);
typedef unsigned char *(WINAPI *var_marshal_fn)(ULONG *, unsigned char *, VARIANT *);
typedef unsigned char *(WINAPI *var_unmarshal_fn)(ULONG *, unsigned char *, VARIANT *);
typedef void (WINAPI *var_free_fn)(ULONG *, VARIANT *);

/* BSTR wire header: char count, byte count (0xffffffff for NULL), char count again */
typedef struct
{
    DWORD len;
    DWORD byte_len;
    DWORD len2;
} bstr_wire_t;

static bstr_unmarshal_fn p_bstr_unmarshal;
static sa_marshal_fn p_sa_marshal;
static sa_unmarshal_fn p_sa_unmarshal;
static var_marshal_fn p_var_marshal;
static var_unmarshal_fn p_var_unmarshal;
static var_free_fn p_var_free;

#define WIRE_SIZE 4096
#define CTX_DIFF MSHCTX_DIFFERENTMACHINE

/* returns 1 when the function is left out of the tested program */
static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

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

/* appends " item" to a list that is printed as one line */
static void list_add(char *list, size_t n, const char *item)
{
    if (strlen(list) + strlen(item) + 2 < n)
    {
        strcat(list, " ");
        strcat(list, item);
    }
}

static void * __RPC_USER user_alloc(size_t size)
{
    return CoTaskMemAlloc(size);
}

static void __RPC_USER user_free(void *p)
{
    CoTaskMemFree(p);
}

static unsigned char *wire_new(void)
{
    return calloc(1, WIRE_SIZE);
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

/* BSTR as ASCII, other characters as \x escapes; at most 16 characters shown */
static void fmt_bstr(char *out, size_t n, BSTR s)
{
    size_t pos, i, len;

    if (!s)
    {
        strcpy(out, "NULL");
        return;
    }
    len = SysStringLen(s);
    pos = sprintf(out, "len=%lu bytes=%lu \"", (unsigned long)len,
                  (unsigned long)SysStringByteLen(s));
    if (len > 16) len = 16;
    for (i = 0; i < len && pos + 16 < n; i++)
    {
        if (s[i] >= 32 && s[i] < 127) out[pos++] = (char)s[i];
        else pos += sprintf(out + pos, "\\x%04x", (unsigned)s[i]);
    }
    out[pos++] = '"';
    if (SysStringLen(s) > 16)
    {
        out[pos++] = '.';
        out[pos++] = '.';
    }
    out[pos] = 0;
}

/* BSTR_UserUnmarshal */

static unsigned char *jb_buf;
static int jb_start;
static MSHCTX jb_ctx;
static BSTR jb_s;
static unsigned char *jb_ret;

static void job_bstr(void)
{
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;

    cb_init(&cb, &stub, &rpc, jb_buf, jb_ctx, USER_MARSHAL_CB_UNMARSHALL);
    jb_ret = p_bstr_unmarshal(&cb.Flags, jb_buf + jb_start, &jb_s);
}

static void bstr_case(const char *label, const WCHAR *prior, DWORD len, DWORD byte_len,
                      DWORD len2, const WCHAR *data, DWORD ndata, int start, MSHCTX ctx)
{
    unsigned char *buf = wire_new();
    bstr_wire_t *w = (bstr_wire_t *)(buf + ((start + 3) & ~3));
    char before[256], after[256];
    DWORD code;

    w->len = len;
    w->byte_len = byte_len;
    w->len2 = len2;
    if (data) memcpy(w + 1, data, ndata * sizeof(WCHAR));

    jb_s = prior ? SysAllocString(prior) : NULL;
    fmt_bstr(before, sizeof(before), jb_s);
    jb_buf = buf;
    jb_start = start;
    jb_ctx = ctx;
    jb_ret = NULL;
    code = run_job(job_bstr);

    if (code)
    {
        /* the check that raises comes before the string is changed */
        fmt_bstr(after, sizeof(after), jb_s);
        printf("BSTR_UserUnmarshal: %s: %s, raised 0x%lx, left %s\n", label, before,
               (unsigned long)code, after);
    }
    else
    {
        fmt_bstr(after, sizeof(after), jb_s);
        printf("BSTR_UserUnmarshal: %s: %s -> %s, off %ld\n", label, before, after,
               (long)(jb_ret - buf));
    }
    if (!code) SysFreeString(jb_s);
    free(buf);
}

static void test_bstr_unmarshal(void)
{
    static const WCHAR hello[] = {'h','e','l','l','o',0};
    static const WCHAR abcde[] = {'a','b','c','d','e',0};
    static const WCHAR zero_in[] = {'a',0,'b'};
    static const WCHAR two[] = {'a','b'};
    int i;

    i = 0;

    bstr_case("NULL prior, len 5", NULL, 5, 10, 5, hello, 5, 0, CTX_DIFF);
    bstr_case("same length, new text", abcde, 5, 10, 5, L"vwxyz", 5, 0, CTX_DIFF);
    bstr_case("shorter than prior", abcde, 3, 6, 3, L"xyz", 3, 0, CTX_DIFF);
    bstr_case("longer than prior", L"ab", 5, 10, 5, hello, 5, 0, CTX_DIFF);
    bstr_case("NULL marker, prior set", abcde, 0, 0xffffffff, 0, NULL, 0, 0, CTX_DIFF);
    bstr_case("NULL marker, prior NULL", NULL, 0, 0xffffffff, 0, NULL, 0, 0, CTX_DIFF);
    bstr_case("empty, prior NULL", NULL, 0, 0, 0, NULL, 0, 0, CTX_DIFF);
    bstr_case("empty, prior set", abcde, 0, 0, 0, NULL, 0, 0, CTX_DIFF);
    bstr_case("len 5, byte_len 0", NULL, 5, 0, 5, hello, 5, 0, CTX_DIFF);
    bstr_case("len 5, byte_len 2", NULL, 5, 2, 5, hello, 5, 0, CTX_DIFF);
    bstr_case("len 5, byte_len 8", NULL, 5, 8, 5, hello, 5, 0, CTX_DIFF);
    bstr_case("len 5, byte_len 11", NULL, 5, 11, 5, hello, 5, 0, CTX_DIFF);
    bstr_case("len 5, byte_len 0xfffffffe", NULL, 5, 0xfffffffe, 5, hello, 5, 0, CTX_DIFF);
    bstr_case("len 5 byte_len 12, prior set", abcde, 5, 12, 5, hello, 5, 0, CTX_DIFF);
    bstr_case("len 3, len2 2", NULL, 3, 6, 2, L"abc", 3, 0, CTX_DIFF);
    bstr_case("len 2, len2 3", NULL, 2, 4, 3, two, 2, 0, CTX_DIFF);
    bstr_case("embedded NUL", NULL, 3, 6, 3, zero_in, 3, 0, CTX_DIFF);
    bstr_case("data shorter than len", NULL, 5, 10, 5, two, 2, 0, CTX_DIFF);
    bstr_case("start offset 1", NULL, 5, 10, 5, hello, 5, 1, CTX_DIFF);
    bstr_case("start offset 2", NULL, 5, 10, 5, hello, 5, 2, CTX_DIFF);
    bstr_case("start offset 3", NULL, 5, 10, 5, hello, 5, 3, CTX_DIFF);
    bstr_case("local context", NULL, 5, 10, 5, hello, 5, 0, MSHCTX_LOCAL);
}

/* SAFEARRAY helpers */

static LPSAFEARRAY make_sa_i2(LONG lb, ULONG ce, short base)
{
    SAFEARRAYBOUND sab;
    LPSAFEARRAY psa;
    short *d;
    ULONG i;

    sab.cElements = ce;
    sab.lLbound = lb;
    psa = SafeArrayCreate(VT_I2, 1, &sab);
    if (!psa) return NULL;
    SafeArrayAccessData(psa, (void **)&d);
    for (i = 0; i < ce; i++) d[i] = base + (short)i;
    SafeArrayUnaccessData(psa);
    return psa;
}

static LPSAFEARRAY make_sa_i2_2d(void)
{
    SAFEARRAYBOUND sab[2];
    LPSAFEARRAY psa;
    short *d;
    int i;

    sab[0].cElements = 2;
    sab[0].lLbound = 1;
    sab[1].cElements = 3;
    sab[1].lLbound = 10;
    psa = SafeArrayCreate(VT_I2, 2, sab);
    if (!psa) return NULL;
    SafeArrayAccessData(psa, (void **)&d);
    for (i = 0; i < 6; i++) d[i] = 10 + i;
    SafeArrayUnaccessData(psa);
    return psa;
}

/* Array as text: dims, vartype, [lb,count] per dimension in storage order, values if few */
static void sa_desc(char *out, size_t n, LPSAFEARRAY psa)
{
    size_t pos;
    UINT d, dims;
    VARTYPE vt = 0;
    LONG lb, ub, cells = 1, i;
    short *v;

    if (!psa)
    {
        strcpy(out, "NULL");
        return;
    }
    dims = SafeArrayGetDim(psa);
    SafeArrayGetVartype(psa, &vt);
    pos = sprintf(out, "d%u vt%u", dims, (unsigned)vt);
    for (d = 1; d <= dims; d++)
    {
        lb = 0;
        ub = -1;
        SafeArrayGetLBound(psa, d, &lb);
        SafeArrayGetUBound(psa, d, &ub);
        cells *= ub - lb + 1;
        pos += sprintf(out + pos, " [%ld,%ld]", (long)lb, (long)(ub - lb + 1));
    }
    if (vt == VT_I2 && psa->pvData && cells > 0 && cells <= 6)
    {
        v = psa->pvData;
        pos += sprintf(out + pos, " v");
        for (i = 0; i < cells; i++)
            pos += sprintf(out + pos, "%d", v[i]);
    }
}

/* Wire layout of a marshaled array, as text */
static void dump_sa_wire(char *out, size_t n, const unsigned char *buf)
{
    const unsigned char *p = buf;
    ULONG ptr, cbelem, clocks, sftype, cells, ptr2, cells2, i;
    USHORT wcdims, feat;
    size_t pos;

    ptr = *(const ULONG *)p; p += 4;
    if (!ptr)
    {
        sprintf(out, "ptr0");
        return;
    }
    p += 4;
    wcdims = *(const USHORT *)p; p += 2;
    feat = *(const USHORT *)p; p += 2;
    cbelem = *(const ULONG *)p; p += 4;
    clocks = *(const ULONG *)p; p += 4;
    sftype = *(const ULONG *)p; p += 4;
    cells = *(const ULONG *)p; p += 4;
    /* the second flag is a pointer value on Windows, so only its presence is printed */
    ptr2 = *(const ULONG *)p; p += 4;
    pos = sprintf(out, "f0x%x es%lu cl%u vt%u sf%lu c%lu %s",
                  (unsigned)feat, (unsigned long)cbelem, (unsigned)LOWORD(clocks),
                  (unsigned)HIWORD(clocks), (unsigned long)sftype, (unsigned long)cells,
                  ptr2 ? "data" : "nodata");
    if (sftype == 0x800d)
    {
        /* SF_HAVEIID: the interface id follows the flag */
        pos += sprintf(out + pos, " iid");
        p += 16;
    }
    /* SAFEARRAYBOUND on the wire: element count first, then lower bound */
    for (i = 0; i < wcdims; i++)
    {
        ULONG ce = *(const ULONG *)p;
        LONG lb = *(const LONG *)(p + 4);
        p += 8;
        pos += sprintf(out + pos, " [%ld,%lu]", (long)lb, (unsigned long)ce);
    }
    cells2 = *(const ULONG *)p; p += 4;
    sprintf(out + pos, " c2=%lu", (unsigned long)cells2);
}

/* LPSAFEARRAY_UserMarshal */

static unsigned char *jm_buf;
static MSHCTX jm_ctx;
static LPSAFEARRAY jm_psa;
static unsigned char *jm_ret;

static void job_sa_marshal(void)
{
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;

    cb_init(&cb, &stub, &rpc, jm_buf, jm_ctx, USER_MARSHAL_CB_MARSHALL);
    jm_ret = p_sa_marshal(&cb.Flags, jm_buf, &jm_psa);
}

static void sa_marshal_case(const char *label, LPSAFEARRAY psa, MSHCTX ctx)
{
    unsigned char *buf = wire_new();
    char desc[256], out[256];
    DWORD code;

    sa_desc(desc, sizeof(desc), psa);
    jm_buf = buf;
    jm_ctx = ctx;
    jm_psa = psa;
    jm_ret = NULL;
    code = run_job(job_sa_marshal);

    if (code)
        printf("LPSAFEARRAY_UserMarshal: %s: %s -> raised 0x%lx\n", label, desc, (unsigned long)code);
    else
    {
        dump_sa_wire(out, sizeof(out), buf);
        printf("LPSAFEARRAY_UserMarshal: %s: %s -> off %ld %s\n", label, desc,
               (long)(jm_ret - buf), out);
    }
    free(buf);
}

/* element type -> wire offset, sftype, element size; one summary line */
static void sa_marshal_vt_case(VARTYPE vt, char *list, size_t n)
{
    unsigned char *buf = wire_new();
    SAFEARRAYBOUND sab;
    LPSAFEARRAY psa;
    DWORD code;
    char item[64];

    sab.cElements = 3;
    sab.lLbound = 0;
    psa = SafeArrayCreate(vt, 1, &sab);
    if (!psa)
    {
        sprintf(item, "%u:nocreate", (unsigned)vt);
        list_add(list, n, item);
        free(buf);
        return;
    }
    jm_buf = buf;
    jm_ctx = CTX_DIFF;
    jm_psa = psa;
    jm_ret = NULL;
    code = run_job(job_sa_marshal);

    if (code)
        sprintf(item, "%u:raised%lx", (unsigned)vt, (unsigned long)code);
    else
        sprintf(item, "%u:%ld/%lu/%lu", (unsigned)vt, (long)(jm_ret - buf),
                (unsigned long)*(ULONG *)(buf + 20), (unsigned long)*(ULONG *)(buf + 12));
    list_add(list, n, item);
    SafeArrayDestroy(psa);
    free(buf);
}

static void test_sa_marshal(void)
{
    LPSAFEARRAY psa;
    SAFEARRAYBOUND sab;
    static const VARTYPE vts[] = {VT_I2, VT_I4, VT_R4, VT_R8, VT_CY, VT_DATE, VT_BSTR,
                                  VT_DISPATCH, VT_ERROR, VT_BOOL, VT_VARIANT, VT_UNKNOWN,
                                  VT_DECIMAL, VT_I1, VT_UI1, VT_UI2, VT_UI4, VT_I8, VT_UI8,
                                  VT_INT, VT_UINT};
    size_t k;
    static char list[1024];

    sa_marshal_case("NULL", NULL, CTX_DIFF);

    psa = make_sa_i2(5, 10, 100);
    sa_marshal_case("1-D I2 lb5 n10", psa, CTX_DIFF);
    psa->cLocks = 7;
    sa_marshal_case("cLocks 7", psa, CTX_DIFF);
    SafeArrayDestroy(psa);

    psa = make_sa_i2(-3, 1, 9);
    sa_marshal_case("1-D I2 lb-3 n1", psa, CTX_DIFF);
    SafeArrayDestroy(psa);

    psa = make_sa_i2(0, 0, 0);
    sa_marshal_case("1-D I2 n0", psa, CTX_DIFF);
    SafeArrayDestroy(psa);

    psa = make_sa_i2_2d();
    sa_marshal_case("2-D I2", psa, MSHCTX_LOCAL);
    sa_marshal_case("2-D I2, diff", psa, CTX_DIFF);
    SafeArrayDestroy(psa);

    sab.cElements = 3;
    sab.lLbound = 0;
    psa = SafeArrayCreate(VT_BSTR, 1, &sab);
    {
        BSTR *bs;
        SafeArrayAccessData(psa, (void **)&bs);
        bs[0] = SysAllocString(L"a");
        bs[1] = SysAllocString(L"bc");
        bs[2] = NULL;
        SafeArrayUnaccessData(psa);
    }
    sa_marshal_case("1-D BSTR n3", psa, CTX_DIFF);
    SafeArrayDestroy(psa);

    for (k = 0; k < sizeof(vts) / sizeof(vts[0]); k++)
        sa_marshal_vt_case(vts[k], list, sizeof(list));
    printf("LPSAFEARRAY_UserMarshal: vt:off/sf/es%s\n", list);
}

/* LPSAFEARRAY_UserUnmarshal */

static unsigned char *ju_buf;
static MSHCTX ju_ctx;
static LPSAFEARRAY ju_psa;
static unsigned char *ju_ret;

static void job_sa_unmarshal(void)
{
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;

    cb_init(&cb, &stub, &rpc, ju_buf, ju_ctx, USER_MARSHAL_CB_UNMARSHALL);
    ju_ret = p_sa_unmarshal(&cb.Flags, ju_buf, &ju_psa);
}

/* Unmarshal a copy of a wire image into psa (may be NULL) and print the result */
static void sa_unmarshal_case(const char *label, const unsigned char *wire, size_t wlen,
                              LPSAFEARRAY psa, MSHCTX ctx)
{
    unsigned char *buf = wire_new();
    LPSAFEARRAY old = psa;
    DWORD code;
    char before[256], after[256];

    memcpy(buf, wire, wlen);
    sa_desc(before, sizeof(before), psa);
    ju_buf = buf;
    ju_ctx = ctx;
    ju_psa = psa;
    ju_ret = NULL;
    code = run_job(job_sa_unmarshal);
    psa = ju_psa;

    if (code)
    {
        /* after a raise the old pointer may be freed, so it is compared, never read */
        printf("LPSAFEARRAY_UserUnmarshal: %s: %s -> raised 0x%lx, ptr %s\n", label, before,
               (unsigned long)code, psa == old ? "same" : (psa ? "new" : "NULL"));
        if (psa != old && psa) SafeArrayDestroy(psa);
    }
    else
    {
        sa_desc(after, sizeof(after), psa);
        printf("LPSAFEARRAY_UserUnmarshal: %s: %s -> %s, off %ld\n", label, before, after,
               (long)(ju_ret - buf));
        if (psa) SafeArrayDestroy(psa);
    }
    free(buf);
}

/* Marshal an array into a fresh wire image; the caller frees it */
static unsigned char *wire_from_sa(LPSAFEARRAY psa, MSHCTX ctx, size_t *len)
{
    unsigned char *buf = wire_new();
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;
    unsigned char *ret;

    cb_init(&cb, &stub, &rpc, buf, ctx, USER_MARSHAL_CB_MARSHALL);
    ret = p_sa_marshal(&cb.Flags, buf, &psa);
    *len = ret - buf;
    return buf;
}

/* one feature bit set in the wire flags: prints only the result */
static void sa_feat_case(int bit, const unsigned char *t, size_t tl)
{
    unsigned char *w = wire_new();
    DWORD code;
    LPSAFEARRAY psa = make_sa_i2(5, 10, 7);
    LPSAFEARRAY old = psa;

    memcpy(w, t, tl);
    *(USHORT *)(w + 10) = *(USHORT *)(w + 10) | (USHORT)(1u << bit);
    ju_buf = w;
    ju_ctx = CTX_DIFF;
    ju_psa = psa;
    ju_ret = NULL;
    code = run_job(job_sa_unmarshal);
    if (code)
    {
        printf("LPSAFEARRAY_UserUnmarshal: feat 0x%x: raised 0x%lx\n", 1u << bit, (unsigned long)code);
        if (ju_psa != old && ju_psa) SafeArrayDestroy(ju_psa);
    }
    else
    {
        printf("LPSAFEARRAY_UserUnmarshal: feat 0x%x: ok\n", 1u << bit);
        if (ju_psa) SafeArrayDestroy(ju_psa);
    }
    free(w);
}

static void test_sa_unmarshal(void)
{
    unsigned char *t1, *t2, *t2l, *zero, *w;
    size_t l1, l2, l2l, k;
    LPSAFEARRAY psa, prior;
    DWORD code;
    int bit;
    static char wraise[512], wunusual[512];

    psa = make_sa_i2(5, 10, 100);
    t1 = wire_from_sa(psa, CTX_DIFF, &l1);
    SafeArrayDestroy(psa);

    psa = make_sa_i2_2d();
    t2 = wire_from_sa(psa, CTX_DIFF, &l2);
    t2l = wire_from_sa(psa, MSHCTX_LOCAL, &l2l);
    SafeArrayDestroy(psa);

    zero = wire_new();

    sa_unmarshal_case("1-D into NULL", t1, l1, NULL, CTX_DIFF);
    sa_unmarshal_case("2-D into NULL", t2, l2, NULL, CTX_DIFF);
    sa_unmarshal_case("2-D into NULL, local", t2l, l2l, NULL, MSHCTX_LOCAL);

    sa_unmarshal_case("null wire, prior set", zero, 4, make_sa_i2(0, 10, 7), CTX_DIFF);
    sa_unmarshal_case("null wire, prior NULL", zero, 4, NULL, CTX_DIFF);

    sa_unmarshal_case("same size, prior [0,10]", t1, l1, make_sa_i2(0, 10, 7), CTX_DIFF);
    sa_unmarshal_case("prior [0,3]", t1, l1, make_sa_i2(0, 3, 7), CTX_DIFF);
    sa_unmarshal_case("1-D wire, prior 2-D", t1, l1, make_sa_i2_2d(), CTX_DIFF);

    {
        SAFEARRAYBOUND s4;
        s4.cElements = 10;
        s4.lLbound = 0;
        prior = SafeArrayCreate(VT_I4, 1, &s4);
        sa_unmarshal_case("1-D wire, prior VT_I4", t1, l1, prior, CTX_DIFF);
    }

    /* wire cDims field is 2, the wire array header says 1 */
    w = wire_new();
    memcpy(w, t1, l1);
    *(ULONG *)(w + 4) = 2;
    psa = make_sa_i2(0, 10, 7);
    sa_unmarshal_case("cDims 2 vs 1", w, l1, psa, CTX_DIFF);
    free(w);

    /* trailing cell count is 5, header cell count is 10 */
    w = wire_new();
    memcpy(w, t1, l1);
    *(ULONG *)(w + 40) = 5;
    sa_unmarshal_case("trailer 5 vs 10", w, l1, NULL, CTX_DIFF);
    free(w);

    for (bit = 0; bit < 16; bit++)
        sa_feat_case(bit, t1, l1);

    /* the vartype in the high word of cLocks decides the new array's type */
    for (k = 0; k <= 0x18; k++)
    {
        unsigned char *buf;
        VARTYPE got = 0;
        char item[64];

        if (k == 15) continue;
        buf = wire_new();
        memcpy(buf, t1, l1);
        *(USHORT *)(buf + 18) = (USHORT)k;
        ju_buf = buf;
        ju_ctx = CTX_DIFF;
        ju_psa = NULL;
        ju_ret = NULL;
        code = run_job(job_sa_unmarshal);
        psa = ju_psa;
        if (code)
        {
            sprintf(item, "%u:%lx", (unsigned)k, (unsigned long)code);
            list_add(wraise, sizeof(wraise), item);
        }
        else
        {
            if (psa) SafeArrayGetVartype(psa, &got);
            if (got != (VARTYPE)k || !ju_ret)
            {
                sprintf(item, "%u:got%u", (unsigned)k, (unsigned)got);
                list_add(wunusual, sizeof(wunusual), item);
            }
        }
        if (psa) SafeArrayDestroy(psa);
        free(buf);
    }
    printf("LPSAFEARRAY_UserUnmarshal: wvt raised%s\n", wraise);
    printf("LPSAFEARRAY_UserUnmarshal: wvt unusual%s\n", wunusual);

    free(t1);
    free(t2);
    free(t2l);
    free(zero);
}

/* VARIANT_UserUnmarshal */

static void fmt_var(char *out, size_t n, const VARIANT *v, int depth)
{
    VARTYPE vt = V_VT(v);
    char inner[256];
    size_t pos;

    pos = sprintf(out, "vt0x%x", (unsigned)vt);
    if (vt & VT_ARRAY)
    {
        sprintf(out + pos, " array");
        return;
    }
    switch (vt)
    {
    case VT_EMPTY: sprintf(out + pos, " EMPTY"); break;
    case VT_I2: sprintf(out + pos, " %d", (int)V_I2(v)); break;
    case VT_I4: sprintf(out + pos, " %ld", (long)V_I4(v)); break;
    case VT_UI1: sprintf(out + pos, " %u", (unsigned)V_UI1(v)); break;
    case VT_BOOL: sprintf(out + pos, " %d", (int)V_BOOL(v)); break;
    case VT_I8: sprintf(out + pos, " %I64d", (LONGLONG)V_I8(v)); break;
    case VT_R8: sprintf(out + pos, " %ld/100", (long)(V_R8(v) * 100)); break;
    case VT_BSTR:
        sprintf(out + pos, " ");
        fmt_bstr(out + strlen(out), n - strlen(out), V_BSTR(v));
        break;
    case VT_DECIMAL:
        sprintf(out + pos, " scale%u lo%I64u", (unsigned)V_DECIMAL(v).scale,
                (unsigned __int64)V_DECIMAL(v).Lo64);
        break;
    case VT_I2 | VT_BYREF:
        if (V_I2REF(v)) sprintf(out + pos, " ref %d", (int)*V_I2REF(v));
        else sprintf(out + pos, " ref NULL");
        break;
    case VT_I4 | VT_BYREF:
        if (V_I4REF(v)) sprintf(out + pos, " ref %ld", (long)*V_I4REF(v));
        else sprintf(out + pos, " ref NULL");
        break;
    case VT_BSTR | VT_BYREF:
        if (V_BSTRREF(v) && *V_BSTRREF(v))
        {
            sprintf(out + pos, " ref ");
            fmt_bstr(out + strlen(out), n - strlen(out), *V_BSTRREF(v));
        }
        else sprintf(out + pos, " ref NULL");
        break;
    case VT_VARIANT | VT_BYREF:
        if (V_VARIANTREF(v) && depth < 1)
        {
            fmt_var(inner, sizeof(inner), V_VARIANTREF(v), depth + 1);
            sprintf(out + pos, " ref {%s}", inner);
        }
        else sprintf(out + pos, " ref NULL");
        break;
    default:
        if (vt & VT_BYREF) sprintf(out + pos, " ref");
        break;
    }
}

static unsigned char *jv_buf;
static MSHCTX jv_ctx;
static VARIANT *jv_var;
static unsigned char *jv_ret;

static void job_var_unmarshal(void)
{
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;

    cb_init(&cb, &stub, &rpc, jv_buf, jv_ctx, USER_MARSHAL_CB_UNMARSHALL);
    jv_ret = p_var_unmarshal(&cb.Flags, jv_buf, jv_var);
}

static unsigned char *wire_from_var(VARIANT *v, MSHCTX ctx, size_t *len)
{
    unsigned char *buf = wire_new();
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;
    unsigned char *ret;

    cb_init(&cb, &stub, &rpc, buf, ctx, USER_MARSHAL_CB_MARSHALL);
    ret = p_var_marshal(&cb.Flags, buf, v);
    *len = ret - buf;
    return buf;
}

static void var_unmarshal_case(const char *label, const unsigned char *wire, size_t wlen,
                               VARIANT *prior, MSHCTX ctx)
{
    unsigned char *buf = wire_new();
    DWORD code;
    char before[256], after[256];

    memcpy(buf, wire, wlen);
    fmt_var(before, sizeof(before), prior, 0);
    jv_buf = buf;
    jv_ctx = ctx;
    jv_var = prior;
    jv_ret = NULL;
    code = run_job(job_var_unmarshal);

    if (code)
        printf("VARIANT_UserUnmarshal: %s: %s -> raised 0x%lx\n", label, before, (unsigned long)code);
    else
    {
        fmt_var(after, sizeof(after), prior, 0);
        printf("VARIANT_UserUnmarshal: %s: %s -> %s, off %ld\n", label, before, after,
               (long)(jv_ret - buf));
    }
    free(buf);
}

/* Marshal src, then unmarshal it into a prior value of one of four kinds */
static void var_roundtrip(const char *label, VARIANT *src, int prior_kind, MSHCTX ctx)
{
    unsigned char *wire;
    size_t wlen;
    VARIANT dst;
    BSTR old;
    char l[200];

    wire = wire_from_var(src, ctx, &wlen);
    VariantInit(&dst);
    switch (prior_kind)
    {
    case 1:
        V_VT(&dst) = VT_I4;
        V_I4(&dst) = 5;
        break;
    case 2:
        old = SysAllocString(L"old");
        V_VT(&dst) = VT_BSTR;
        V_BSTR(&dst) = old;
        break;
    case 3:
        V_VT(&dst) = VT_I2 | VT_BYREF;
        V_I2REF(&dst) = NULL;
        break;
    default:
        break;
    }
    sprintf(l, "%s/p%d", label, prior_kind);
    var_unmarshal_case(l, wire, wlen, &dst, ctx);
    VariantClear(&dst);
    free(wire);
}

static void test_var_unmarshal(void)
{
    VARIANT s[14];
    short i2 = 42;
    BSTR b;
    SAFEARRAYBOUND sab;
    LPSAFEARRAY sa, sa2;
    VARIANT inner;
    DECIMAL dec;
    unsigned char *wire;
    size_t wlen;
    int i;
    DWORD code;
    unsigned k, f;
    static char wraise[1024], wunusual[512];
    static const VARTYPE loop_vts[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14,
                                       15, 16, 17, 18, 19, 20, 21, 22, 23, 24};
    static const VARTYPE loop_flags[] = {0, VT_BYREF, VT_ARRAY, VT_ARRAY | VT_BYREF};

    for (i = 0; i < 14; i++) VariantInit(&s[i]);

    V_VT(&s[0]) = VT_I4;
    V_I4(&s[0]) = 0x12345678;

    V_VT(&s[1]) = VT_BSTR;
    V_BSTR(&s[1]) = SysAllocString(L"marshal test");

    V_VT(&s[2]) = VT_BSTR;
    V_BSTR(&s[2]) = NULL;

    V_VT(&s[3]) = VT_I2 | VT_BYREF;
    V_I2REF(&s[3]) = &i2;

    b = SysAllocString(L"byref");
    V_VT(&s[4]) = VT_BSTR | VT_BYREF;
    V_BSTRREF(&s[4]) = &b;

    sab.cElements = 3;
    sab.lLbound = 0;
    sa = SafeArrayCreate(VT_I2, 1, &sab);
    V_VT(&s[5]) = VT_ARRAY | VT_I2;
    V_ARRAY(&s[5]) = sa;

    sa2 = SafeArrayCreate(VT_I2, 1, &sab);
    V_VT(&s[6]) = VT_ARRAY | VT_I2 | VT_BYREF;
    V_ARRAYREF(&s[6]) = &sa2;

    VariantInit(&inner);
    V_VT(&inner) = VT_I4;
    V_I4(&inner) = 7;
    V_VT(&s[7]) = VT_VARIANT | VT_BYREF;
    V_VARIANTREF(&s[7]) = &inner;

    V_VT(&s[8]) = VT_I8;
    V_I8(&s[8]) = (LONGLONG)0x123456789;

    V_VT(&s[9]) = VT_EMPTY;

    V_VT(&s[10]) = VT_R8;
    V_R8(&s[10]) = 3.5;

    V_VT(&s[11]) = VT_BOOL;
    V_BOOL(&s[11]) = VARIANT_TRUE;

    V_VT(&s[12]) = VT_UI1;
    V_UI1(&s[12]) = 200;

    memset(&dec, 0, sizeof(dec));
    dec.scale = 2;
    dec.Lo64 = 12345;
    V_VT(&s[13]) = VT_DECIMAL;
    V_DECIMAL(&s[13]) = dec;

    for (i = 0; i < 14; i++)
    {
        char label[32];
        sprintf(label, "s%d", i);
        wire = wire_from_var(&s[i], CTX_DIFF, &wlen);
        free(wire);
        var_roundtrip(label, &s[i], 0, CTX_DIFF);
    }

    var_roundtrip("s0", &s[0], 1, CTX_DIFF);
    var_roundtrip("s1", &s[1], 2, CTX_DIFF);
    var_roundtrip("s3", &s[3], 3, CTX_DIFF);
    var_roundtrip("s0", &s[0], 0, MSHCTX_LOCAL);

    /* every VT value as the wire type, with zero data behind the header */
    wraise[0] = 0;
    wunusual[0] = 0;
    for (f = 0; f < sizeof(loop_flags) / sizeof(loop_flags[0]); f++)
    {
        for (k = 0; k < sizeof(loop_vts) / sizeof(loop_vts[0]); k++)
        {
            unsigned char *buf = wire_new();
            VARIANT dst;
            VARTYPE vt = (VARTYPE)(loop_vts[k] | loop_flags[f]);
            char item[64];

            /* variant_wire_t: clSize, rpcReserved, vt, three reserved words */
            *(DWORD *)buf = 0;
            *(DWORD *)(buf + 4) = 0;
            *(USHORT *)(buf + 8) = vt;
            VariantInit(&dst);
            jv_buf = buf;
            jv_ctx = CTX_DIFF;
            jv_var = &dst;
            jv_ret = NULL;
            code = run_job(job_var_unmarshal);
            if (code)
            {
                sprintf(item, "%x:%lx", (unsigned)vt, (unsigned long)code);
                list_add(wraise, sizeof(wraise), item);
            }
            else if (V_VT(&dst) != vt || !jv_ret)
            {
                sprintf(item, "%x:got%x", (unsigned)vt, (unsigned)V_VT(&dst));
                list_add(wunusual, sizeof(wunusual), item);
            }
            if (!code) VariantClear(&dst);
            free(buf);
        }
    }
    printf("VARIANT_UserUnmarshal: wvt raised%s\n", wraise);
    printf("VARIANT_UserUnmarshal: wvt unusual%s\n", wunusual);

    /* s[5] owns sa through VariantClear; sa2 and b are only referenced by pointer */
    for (i = 0; i < 14; i++) VariantClear(&s[i]);
    SafeArrayDestroy(sa2);
    SysFreeString(b);
}

/* VARIANT_UserFree */

static LONG unk_refs;
static int unk_released;

static HRESULT WINAPI unk_qi(void *self, REFIID iid, void **out)
{
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI unk_addref(void *self)
{
    return ++unk_refs;
}

static ULONG WINAPI unk_release(void *self)
{
    ULONG r = --unk_refs;
    if (!r) unk_released = 1;
    return r;
}

static void *unk_vtbl[3] = {(void *)unk_qi, (void *)unk_addref, (void *)unk_release};
static void *unk_obj[1] = {(void *)unk_vtbl};

static VARIANT *jf_var;
static unsigned char jf_buf[WIRE_SIZE];

static void job_var_free(void)
{
    USER_MARSHAL_CB cb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;

    cb_init(&cb, &stub, &rpc, jf_buf, CTX_DIFF, USER_MARSHAL_CB_FREE);
    p_var_free(&cb.Flags, jf_var);
}

static void free_case(const char *label, VARIANT *v)
{
    DWORD code;
    char before[256], after[256];

    fmt_var(before, sizeof(before), v, 0);
    unk_released = 0;
    jf_var = v;
    code = run_job(job_var_free);
    if (code)
        printf("VARIANT_UserFree: %s: %s -> raised 0x%lx\n", label, before, (unsigned long)code);
    else
    {
        fmt_var(after, sizeof(after), v, 0);
        printf("VARIANT_UserFree: %s: %s -> %s, obj %s\n", label, before, after,
               unk_released ? "freed" : "kept");
    }
}

static void test_var_free(void)
{
    VARIANT v;
    BSTR *bref;
    LONG *lref;
    SAFEARRAY **saref;
    VARIANT *vref;
    IUnknown **uref;
    IUnknown *obj = (IUnknown *)unk_obj;
    SAFEARRAYBOUND sab;
    unsigned k, f;
    DWORD code;
    static char flist[1024];
    static const VARTYPE loop_vts[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14,
                                       15, 16, 17, 18, 19, 20, 21, 22, 23, 24};
    static const VARTYPE loop_flags[] = {0, VT_BYREF, VT_ARRAY, VT_ARRAY | VT_BYREF};

    VariantInit(&v);
    V_VT(&v) = VT_BSTR;
    V_BSTR(&v) = SysAllocString(L"free me");
    free_case("BSTR", &v);

    bref = CoTaskMemAlloc(sizeof(*bref));
    *bref = SysAllocString(L"free by ref");
    VariantInit(&v);
    V_VT(&v) = VT_BSTR | VT_BYREF;
    V_BSTRREF(&v) = bref;
    free_case("BSTR ref", &v);

    bref = CoTaskMemAlloc(sizeof(*bref));
    *bref = NULL;
    VariantInit(&v);
    V_VT(&v) = VT_BSTR | VT_BYREF;
    V_BSTRREF(&v) = bref;
    free_case("BSTR ref NULL", &v);

    lref = CoTaskMemAlloc(sizeof(*lref));
    *lref = 9;
    VariantInit(&v);
    V_VT(&v) = VT_I4 | VT_BYREF;
    V_I4REF(&v) = lref;
    free_case("I4 ref", &v);

    VariantInit(&v);
    V_VT(&v) = VT_I4 | VT_BYREF;
    V_I4REF(&v) = NULL;
    free_case("I4 ref NULL", &v);

    VariantInit(&v);
    V_VT(&v) = VT_UNKNOWN;
    V_UNKNOWN(&v) = obj;
    unk_refs = 1;
    free_case("IUnknown", &v);

    uref = CoTaskMemAlloc(sizeof(*uref));
    *uref = obj;
    unk_refs = 1;
    VariantInit(&v);
    V_VT(&v) = VT_UNKNOWN | VT_BYREF;
    V_UNKNOWNREF(&v) = uref;
    free_case("IUnknown ref", &v);

    uref = CoTaskMemAlloc(sizeof(*uref));
    *uref = NULL;
    VariantInit(&v);
    V_VT(&v) = VT_UNKNOWN | VT_BYREF;
    V_UNKNOWNREF(&v) = uref;
    free_case("IUnknown ref NULL", &v);

    sab.cElements = 3;
    sab.lLbound = 0;
    VariantInit(&v);
    V_VT(&v) = VT_ARRAY | VT_I2;
    V_ARRAY(&v) = SafeArrayCreate(VT_I2, 1, &sab);
    free_case("array", &v);

    saref = CoTaskMemAlloc(sizeof(*saref));
    *saref = SafeArrayCreate(VT_I2, 1, &sab);
    VariantInit(&v);
    V_VT(&v) = VT_ARRAY | VT_I2 | VT_BYREF;
    V_ARRAYREF(&v) = saref;
    free_case("array ref", &v);

    vref = CoTaskMemAlloc(sizeof(*vref));
    VariantInit(vref);
    V_VT(vref) = VT_BSTR;
    V_BSTR(vref) = SysAllocString(L"nested");
    VariantInit(&v);
    V_VT(&v) = VT_VARIANT | VT_BYREF;
    V_VARIANTREF(&v) = vref;
    free_case("VARIANT ref BSTR", &v);

    VariantInit(&v);
    V_VT(&v) = VT_VARIANT | VT_BYREF;
    V_VARIANTREF(&v) = NULL;
    free_case("VARIANT ref NULL", &v);

    VariantInit(&v);
    free_case("EMPTY", &v);

    /* every VT value with zero contents, with each by-ref and array flag */
    for (f = 0; f < sizeof(loop_flags) / sizeof(loop_flags[0]); f++)
    {
        for (k = 0; k < sizeof(loop_vts) / sizeof(loop_vts[0]); k++)
        {
            VARTYPE vt = (VARTYPE)(loop_vts[k] | loop_flags[f]);
            char item[64];

            VariantInit(&v);
            V_VT(&v) = vt;
            if (vt & VT_BYREF)
            {
                void *ref = CoTaskMemAlloc(64);
                memset(ref, 0, 64);
                V_BYREF(&v) = ref;
            }
            jf_var = &v;
            code = run_job(job_var_free);
            if (code)
            {
                sprintf(item, "%x:%lx", (unsigned)vt, (unsigned long)code);
                list_add(flist, sizeof(flist), item);
            }
            else if (V_VT(&v) != VT_EMPTY)
            {
                sprintf(item, "%x:left%x", (unsigned)vt, (unsigned)V_VT(&v));
                list_add(flist, sizeof(flist), item);
            }
        }
    }
    printf("VARIANT_UserFree: wvt unusual%s\n", flist);
}

int main(void)
{
    HMODULE oleaut;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitialize(NULL);
    SetUnhandledExceptionFilter(guard_filter);

    oleaut = LoadLibraryA("oleaut32.dll");
    p_bstr_unmarshal = (bstr_unmarshal_fn)GetProcAddress(oleaut, "BSTR_UserUnmarshal");
    p_sa_marshal = (sa_marshal_fn)GetProcAddress(oleaut, "LPSAFEARRAY_UserMarshal");
    p_sa_unmarshal = (sa_unmarshal_fn)GetProcAddress(oleaut, "LPSAFEARRAY_UserUnmarshal");
    p_var_marshal = (var_marshal_fn)GetProcAddress(oleaut, "VARIANT_UserMarshal");
    p_var_unmarshal = (var_unmarshal_fn)GetProcAddress(oleaut, "VARIANT_UserUnmarshal");
    p_var_free = (var_free_fn)GetProcAddress(oleaut, "VARIANT_UserFree");

    if (!p_bstr_unmarshal) printf("BSTR_UserUnmarshal: missing\n");
    if (!p_sa_marshal) printf("LPSAFEARRAY_UserMarshal: missing\n");
    if (!p_sa_unmarshal) printf("LPSAFEARRAY_UserUnmarshal: missing\n");
    if (!p_var_unmarshal) printf("VARIANT_UserUnmarshal: missing\n");
    if (!p_var_free) printf("VARIANT_UserFree: missing\n");

    if (p_bstr_unmarshal && !skip("BSTR_UserUnmarshal"))
        test_bstr_unmarshal();
    if (p_sa_marshal && !skip("LPSAFEARRAY_UserMarshal"))
        test_sa_marshal();
    if (p_sa_unmarshal && p_sa_marshal && !skip("LPSAFEARRAY_UserUnmarshal") &&
        !skip("LPSAFEARRAY_UserMarshal"))
        test_sa_unmarshal();
    if (p_var_unmarshal && p_var_marshal && !skip("VARIANT_UserUnmarshal") &&
        !skip("VARIANT_UserMarshal"))
        test_var_unmarshal();
    if (p_var_free && !skip("VARIANT_UserFree"))
        test_var_free();

    CoUninitialize();
    return 0;
}
