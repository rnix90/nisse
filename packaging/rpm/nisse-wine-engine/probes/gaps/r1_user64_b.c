/* SPDX-License-Identifier: LGPL-2.1-or-later */

/*
 * Second set of NDR64 user marshaling checks for oleaut32: odd byte length
 * BSTRs, BYREF scalars, array variants, multi-dimensional arrays, arrays
 * with NULL or VARIANT elements, arrays unmarshaled over existing ones,
 * VARIANT_UserFree64 and interface types.
 * Pointer words are printed as <pointer>; all other output is fixed.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>

#define BUF_SIZE 512
#define FILL_BYTE 0xcc

typedef ULONG (WINAPI *size_fn)(ULONG *, ULONG, void *);
typedef unsigned char *(WINAPI *marshal_fn)(ULONG *, unsigned char *, void *);
typedef void (WINAPI *free_fn)(ULONG *, void *);

static size_fn p_bstr_size, p_var_size, p_sa_size;
static marshal_fn p_bstr_marshal, p_bstr_unmarshal;
static marshal_fn p_var_marshal, p_var_unmarshal;
static marshal_fn p_sa_marshal, p_sa_unmarshal;
static free_fn p_var_free;

/* The marshal context the functions get through their Flags pointer */
typedef struct
{
    USER_MARSHAL_CB umcb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;
} cb_context;

static cb_context cb;

static void * WINAPI user_allocate(size_t size)
{
    return CoTaskMemAlloc(size);
}

static void WINAPI user_free(void *p)
{
    CoTaskMemFree(p);
}

/* Set up the context for one call and return the Flags pointer to pass in */
static ULONG *cb_prepare(unsigned char *buffer, unsigned int size, USER_MARSHAL_CB_TYPE type)
{
    memset(&cb, 0, sizeof(cb));
    cb.rpc.Buffer = buffer;
    cb.rpc.BufferLength = size;
    cb.stub.RpcMsg = &cb.rpc;
    cb.stub.Buffer = buffer;
    cb.stub.pfnAllocate = user_allocate;
    cb.stub.pfnFree = user_free;
    cb.umcb.Flags = MAKELONG(MSHCTX_DIFFERENTMACHINE, NDR_LOCAL_DATA_REPRESENTATION);
    cb.umcb.pStubMsg = &cb.stub;
    cb.umcb.Signature = USER_MARSHAL_CB_SIGNATURE;
    cb.umcb.CBType = type;
    return &cb.umcb.Flags;
}

static FARPROC load_fn(HMODULE mod, const char *name)
{
    FARPROC fn = GetProcAddress(mod, name);

    if (!fn) printf("%s: missing\n", name);
    return fn;
}

/* Print bytes; the 8-byte words at the offsets in masks are printed as <pointer> */
static void dump_bytes(const unsigned char *p, size_t n, const size_t *masks, size_t nmasks)
{
    size_t i = 0, m;
    int first = 1;

    while (i < n)
    {
        int masked = 0;

        for (m = 0; m < nmasks && !masked; m++)
            if (masks[m] == i && i + 8 <= n) masked = 1;
        printf("%s", first ? "" : " ");
        first = 0;
        if (masked)
        {
            printf("<pointer>");
            i += 8;
        }
        else
        {
            printf("%02x", p[i]);
            i++;
        }
    }
    if (first) printf("(none)");
}

/* Print the end offset and the bytes a marshal call wrote */
static void show_wire(const char *label, unsigned char *buf, unsigned char *end,
                      const size_t *masks, size_t nmasks)
{
    if (!end)
    {
        printf("%s: returned NULL\n", label);
        return;
    }
    printf("%s: end +%lu, bytes ", label, (unsigned long)(end - buf));
    dump_bytes(buf, end - buf, masks, nmasks);
    printf("\n");
}

/* Print a BSTR as quoted ASCII text with its lengths, or NULL */
static void put_bstr(BSTR s)
{
    UINT i, n;

    if (!s)
    {
        printf("NULL");
        return;
    }
    n = SysStringLen(s);
    printf("\"");
    for (i = 0; i < n; i++)
        printf("%c", s[i] >= 32 && s[i] < 127 ? (char)s[i] : '?');
    printf("\" len %u bytes %u", n, SysStringByteLen(s));
}

/* Print the value of a variant in a few types */
static void put_variant(VARIANT *v)
{
    printf("vt %u", V_VT(v));
    switch (V_VT(v))
    {
    case VT_I4: printf(" value %ld", V_I4(v)); break;
    case VT_I2: printf(" value %d", V_I2(v)); break;
    case VT_BSTR: printf(" "); put_bstr(V_BSTR(v)); break;
    case VT_DECIMAL: printf(" lo32 %lu", (unsigned long)v->decVal.Lo32); break;
    case VT_I4 | VT_BYREF: printf(" value %ld", *V_I4REF(v)); break;
    case VT_I2 | VT_BYREF: printf(" value %d", *V_I2REF(v)); break;
    case VT_R8 | VT_BYREF: printf(" value %.2f", *V_R8REF(v)); break;
    default: break;
    }
}

/* Print an array: bounds in rgsabound order, then the elements in memory order */
static void put_sa(LPSAFEARRAY psa)
{
    USHORT d;
    ULONG n = 1, i;
    VARTYPE vt = 0;
    void *data = NULL;

    if (!psa)
    {
        printf("NULL\n");
        return;
    }
    printf("cDims %u:", psa->cDims);
    for (d = 0; d < psa->cDims; d++)
    {
        printf(" [%lu lb %ld]", psa->rgsabound[d].cElements, psa->rgsabound[d].lLbound);
        n *= psa->rgsabound[d].cElements;
    }
    SafeArrayGetVartype(psa, &vt);
    SafeArrayAccessData(psa, &data);
    printf(", vartype %u:", vt);
    for (i = 0; i < n; i++)
    {
        printf(" ");
        switch (vt)
        {
        case VT_I2: printf("%d", ((short *)data)[i]); break;
        case VT_I4: printf("%ld", ((long *)data)[i]); break;
        case VT_I8: printf("%ld", (long)((__int64 *)data)[i]); break;
        case VT_R8: printf("%.2f", ((double *)data)[i]); break;
        case VT_BSTR: put_bstr(((BSTR *)data)[i]); break;
        case VT_VARIANT: put_variant(&((VARIANT *)data)[i]); break;
        default: printf("?"); break;
        }
    }
    SafeArrayUnaccessData(psa);
    printf("\n");
}

/* Return the data pointer of an array; the data stays valid until the array is destroyed */
static void *sa_data(SAFEARRAY *psa)
{
    void *pv = NULL;

    SafeArrayAccessData(psa, &pv);
    SafeArrayUnaccessData(psa);
    return pv;
}

/* Size, marshal and unmarshal one array, then print what came back */
static void sa_case(const char *label, SAFEARRAY *psa, int show_bytes)
{
    static const size_t masks[1] = { 48 };
    unsigned char buf[BUF_SIZE];
    unsigned char *end, *end2;
    LPSAFEARRAY p = psa, out = NULL;
    ULONG size;

    size = p_sa_size(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &p);
    printf("%s: size %lu\n", label, (unsigned long)size);
    memset(buf, FILL_BYTE, sizeof(buf));
    end = p_sa_marshal(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &p);
    printf("%s: marshal end +%lu, element size word 0x%lx, vt word 0x%lx\n", label,
           (unsigned long)(end - buf), *(ULONG *)(buf + 20), *(ULONG *)(buf + 24));
    if (show_bytes) show_wire(label, buf, end, masks, 1);
    end2 = p_sa_unmarshal(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), buf, &out);
    printf("%s: unmarshal end +%lu, ", label, (unsigned long)(end2 - buf));
    put_sa(out);
    SafeArrayDestroy(out);
    SafeArrayDestroy(psa);
}

/* Size, marshal and unmarshal one variant, then print what came back */
static void variant_case(const char *label, VARIANT *v, const size_t *masks, size_t nmasks)
{
    unsigned char buf[BUF_SIZE];
    unsigned char *end, *end2;
    VARIANT out;
    ULONG size;

    size = p_var_size(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, v);
    printf("%s: size %lu\n", label, (unsigned long)size);
    memset(buf, FILL_BYTE, sizeof(buf));
    end = p_var_marshal(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, v);
    show_wire(label, buf, end, masks, nmasks);
    memset(&out, 0, sizeof(out));
    end2 = p_var_unmarshal(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), buf, &out);
    printf("%s: unmarshal end +%lu, ", label, (unsigned long)(end2 - buf));
    put_variant(&out);
    printf("\n");
    if (V_VT(&out) & VT_ARRAY)
    {
        printf("%s: array ", label);
        put_sa((V_VT(&out) & VT_BYREF) ? *V_ARRAYREF(&out) : V_ARRAY(&out));
    }
}

/* BSTR with an odd byte length */
static void test_bstr_odd(void)
{
    static const size_t masks[1] = { 0 };
    BSTR s = SysAllocStringByteLen("abc", 3), out = NULL;
    unsigned char buf[BUF_SIZE];
    unsigned char *end, *end2;
    ULONG size;

    printf("odd BSTR: byte length %u, char length %u\n", SysStringByteLen(s), SysStringLen(s));
    size = p_bstr_size(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &s);
    printf("BSTR_UserSize64 odd: %lu\n", (unsigned long)size);
    memset(buf, FILL_BYTE, sizeof(buf));
    end = p_bstr_marshal(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &s);
    show_wire("BSTR_UserMarshal64 odd", buf, end, masks, 0);
    end2 = p_bstr_unmarshal(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), buf, &out);
    printf("BSTR_UserUnmarshal64 odd: end +%lu, ", (unsigned long)(end2 - buf));
    put_bstr(out);
    printf("\n");
    SysFreeString(out);
    SysFreeString(s);
}

/* BYREF scalars and a DECIMAL held by value */
static void test_byref_scalars(void)
{
    static const size_t masks[1] = { 32 };
    VARIANT v;
    short sv = 0x1234;
    double dv = 2.5;
    DECIMAL d;

    memset(&v, 0, sizeof(v));
    V_VT(&v) = VT_I2 | VT_BYREF;
    V_I2REF(&v) = &sv;
    variant_case("VT_I2|VT_BYREF 0x1234", &v, masks, 1);

    memset(&v, 0, sizeof(v));
    V_VT(&v) = VT_R8 | VT_BYREF;
    V_R8REF(&v) = &dv;
    variant_case("VT_R8|VT_BYREF 2.5", &v, masks, 1);

    memset(&d, 0, sizeof(d));
    d.wReserved = VT_DECIMAL;
    d.Lo32 = 42;
    memset(&v, 0, sizeof(v));
    memcpy(&v, &d, sizeof(d));
    variant_case("VT_DECIMAL 42", &v, NULL, 0);
}

/* Variants holding a one-dimensional I4 array by value and by reference */
static void test_array_variants(void)
{
    static const size_t masks_val[2] = { 24, 80 };
    static const size_t masks_ref[2] = { 32, 88 };
    SAFEARRAY *psa, *psa2;
    LONG *pl;
    VARIANT v;
    ULONG i;

    psa = SafeArrayCreateVector(VT_I4, 0, 3);
    pl = sa_data(psa);
    for (i = 0; i < 3; i++) pl[i] = i + 1;
    memset(&v, 0, sizeof(v));
    V_VT(&v) = VT_ARRAY | VT_I4;
    V_ARRAY(&v) = psa;
    variant_case("VT_ARRAY|VT_I4 {1,2,3}", &v, masks_val, 2);

    psa2 = SafeArrayCreateVector(VT_I4, 0, 3);
    pl = sa_data(psa2);
    for (i = 0; i < 3; i++) pl[i] = i + 7;
    memset(&v, 0, sizeof(v));
    V_VT(&v) = VT_ARRAY | VT_I4 | VT_BYREF;
    V_ARRAYREF(&v) = &psa2;
    variant_case("VT_ARRAY|VT_I4|VT_BYREF {7,8,9}", &v, masks_ref, 2);
}

/* Two-dimensional I4 array with bounds that differ per dimension */
static void test_sa_shapes(void)
{
    SAFEARRAYBOUND b[2];
    SAFEARRAY *psa;
    LONG *pl;
    ULONG i;

    b[0].cElements = 2;
    b[0].lLbound = 10;
    b[1].cElements = 3;
    b[1].lLbound = 20;
    psa = SafeArrayCreate(VT_I4, 2, b);
    pl = sa_data(psa);
    for (i = 0; i < 6; i++) pl[i] = i + 1;
    sa_case("2-D VT_I4 bounds {2 lb 10},{3 lb 20}", psa, 1);
}

/* Unmarshal a fixed wire of a 2x3 I4 array, bytes as Windows wrote them */
static void test_sa_wire_2d(void)
{
    static const char hex[] = "01 00 00 00 00 00 00 00 02 00 00 00 00 00 00 00 02 00 80 00 04 00 00 00 00 00 03 00 00 00 00 00 03 00 00 00 00 00 00 00 06 00 00 00 00 00 00 00 11 00 00 00 00 00 00 00 02 00 00 00 0a 00 00 00 03 00 00 00 14 00 00 00 06 00 00 00 00 00 00 00 01 00 00 00 02 00 00 00 03 00 00 00 04 00 00 00 05 00 00 00 06 00 00 00";
    unsigned char buf[BUF_SIZE];
    unsigned char *end;
    LPSAFEARRAY out = NULL;
    const char *p = hex;
    char *q;
    size_t n = 0;

    while (*p)
    {
        while (*p == ' ') p++;
        if (!*p) break;
        buf[n++] = (unsigned char)strtoul(p, &q, 16);
        p = q;
    }
    printf("fixed 2-D wire: %lu bytes\n", (unsigned long)n);
    end = p_sa_unmarshal(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), buf, &out);
    printf("fixed 2-D wire unmarshal: end +%lu, ", (unsigned long)(end - buf));
    put_sa(out);
    SafeArrayDestroy(out);
}

/* One-dimensional arrays of 2, 8 and 2-byte elements */
static void test_sa_scalars(void)
{
    SAFEARRAY *psa;
    short *ps;
    __int64 *pi;
    double *pd;

    psa = SafeArrayCreateVector(VT_I2, 0, 3);
    ps = sa_data(psa);
    ps[0] = 1; ps[1] = 2; ps[2] = 3;
    sa_case("VT_I2 {1,2,3}", psa, 1);

    psa = SafeArrayCreateVector(VT_I8, 0, 2);
    pi = sa_data(psa);
    pi[0] = 5; pi[1] = -6;
    sa_case("VT_I8 {5,-6}", psa, 1);

    psa = SafeArrayCreateVector(VT_R8, 0, 2);
    pd = sa_data(psa);
    pd[0] = 1.5; pd[1] = 2.25;
    sa_case("VT_R8 {1.5,2.25}", psa, 1);
}

/* BSTR array with a NULL element in the middle */
static void test_sa_bstr_null(void)
{
    SAFEARRAY *psa = SafeArrayCreateVector(VT_BSTR, 0, 3);
    BSTR *bs = sa_data(psa);

    bs[0] = SysAllocString(L"ab");
    bs[1] = NULL;
    bs[2] = SysAllocString(L"c");
    sa_case("VT_BSTR {ab,NULL,c}", psa, 1);
}

/* VARIANT array holding an I4 and a BSTR */
static void test_sa_variant(void)
{
    SAFEARRAY *psa = SafeArrayCreateVector(VT_VARIANT, 0, 2);
    VARIANT *vs = sa_data(psa);

    V_VT(&vs[0]) = VT_I4;
    V_I4(&vs[0]) = 7;
    V_VT(&vs[1]) = VT_BSTR;
    V_BSTR(&vs[1]) = SysAllocString(L"hi");
    sa_case("VT_VARIANT {7,hi}", psa, 0);
}

/* A wire array unmarshaled over an existing array of other bounds */
static void test_sa_over_existing(void)
{
    static const size_t masks[1] = { 48 };
    SAFEARRAYBOUND b1[2] = { { 2, 0 }, { 3, 0 } };
    SAFEARRAYBOUND b2[2] = { { 3, 0 }, { 2, 0 } };
    SAFEARRAY *wire_sa, *existing, *out;
    unsigned char buf[BUF_SIZE];
    unsigned char *end, *end2;
    LPSAFEARRAY p;
    LONG *pl;
    ULONG i;

    wire_sa = SafeArrayCreate(VT_I4, 2, b1);
    pl = sa_data(wire_sa);
    for (i = 0; i < 6; i++) pl[i] = i + 1;
    existing = SafeArrayCreate(VT_I4, 2, b2);
    pl = sa_data(existing);
    for (i = 0; i < 6; i++) pl[i] = 100 + i;

    p = wire_sa;
    memset(buf, FILL_BYTE, sizeof(buf));
    end = p_sa_marshal(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &p);
    show_wire("2x3 wire", buf, end, masks, 1);
    out = existing;
    end2 = p_sa_unmarshal(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), buf, &out);
    printf("unmarshal over existing 3x2: end +%lu, ", (unsigned long)(end2 - buf));
    put_sa(out);
    SafeArrayDestroy(out);
    SafeArrayDestroy(wire_sa);
}

/* Free a BYREF variant with a CoTaskMemAlloc'ed referent */
static void test_variant_free(void)
{
    VARIANT v;
    LONG *pl = CoTaskMemAlloc(sizeof(LONG));

    *pl = 9;
    memset(&v, 0, sizeof(v));
    V_VT(&v) = VT_I4 | VT_BYREF;
    V_I4REF(&v) = pl;
    p_var_free(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &v);
    printf("VARIANT_UserFree64 VT_I4|VT_BYREF: vt %u, pointer %s\n", V_VT(&v),
           V_BYREF(&v) ? "kept" : "cleared");
}

/* Interface and VT_VARIANT reference types; these may raise in Wine, so they run last */
static void test_interface_types(void)
{
    VARIANT v, inner;

    memset(&v, 0, sizeof(v));
    V_VT(&v) = VT_DISPATCH;
    V_DISPATCH(&v) = NULL;
    variant_case("VT_DISPATCH NULL", &v, NULL, 0);

    memset(&v, 0, sizeof(v));
    V_VT(&v) = VT_UNKNOWN;
    V_UNKNOWN(&v) = NULL;
    variant_case("VT_UNKNOWN NULL", &v, NULL, 0);

    memset(&inner, 0, sizeof(inner));
    V_VT(&inner) = VT_I4;
    V_I4(&inner) = 7;
    memset(&v, 0, sizeof(v));
    V_VT(&v) = VT_VARIANT | VT_BYREF;
    V_VARIANTREF(&v) = &inner;
    variant_case("VT_VARIANT|VT_BYREF to 7", &v, NULL, 0);

    sa_case("VT_UNKNOWN {NULL,NULL}", SafeArrayCreateVector(VT_UNKNOWN, 0, 2), 0);
}

int main(void)
{
    HMODULE mod;

    setvbuf(stdout, NULL, _IONBF, 0);
    mod = LoadLibraryA("oleaut32.dll");
    if (!mod)
    {
        printf("oleaut32.dll: not loaded\n");
        return 1;
    }
    p_bstr_size = (size_fn)load_fn(mod, "BSTR_UserSize64");
    p_bstr_marshal = (marshal_fn)load_fn(mod, "BSTR_UserMarshal64");
    p_bstr_unmarshal = (marshal_fn)load_fn(mod, "BSTR_UserUnmarshal64");
    p_var_size = (size_fn)load_fn(mod, "VARIANT_UserSize64");
    p_var_marshal = (marshal_fn)load_fn(mod, "VARIANT_UserMarshal64");
    p_var_unmarshal = (marshal_fn)load_fn(mod, "VARIANT_UserUnmarshal64");
    p_var_free = (free_fn)load_fn(mod, "VARIANT_UserFree64");
    p_sa_size = (size_fn)load_fn(mod, "LPSAFEARRAY_UserSize64");
    p_sa_marshal = (marshal_fn)load_fn(mod, "LPSAFEARRAY_UserMarshal64");
    p_sa_unmarshal = (marshal_fn)load_fn(mod, "LPSAFEARRAY_UserUnmarshal64");
    if (!p_bstr_size || !p_bstr_marshal || !p_bstr_unmarshal || !p_var_size || !p_var_marshal ||
        !p_var_unmarshal || !p_var_free || !p_sa_size || !p_sa_marshal || !p_sa_unmarshal)
    {
        printf("NDR64 functions not exported\n");
        return 0;
    }

    test_bstr_odd();
    test_byref_scalars();
    test_array_variants();
    test_sa_shapes();
    test_sa_wire_2d();
    test_sa_scalars();
    test_sa_bstr_null();
    test_sa_variant();
    test_sa_over_existing();
    test_variant_free();
    test_interface_types();
    return 0;
}
