/* SPDX-License-Identifier: LGPL-2.1-or-later */

/*
 * Tests for the NDR64 user marshaling functions of oleaut32:
 * BSTR_UserSize64, BSTR_UserMarshal64, BSTR_UserUnmarshal64, BSTR_UserFree64,
 * VARIANT_User*64 and LPSAFEARRAY_User*64.
 * Each call gets a USER_MARSHAL_CB set up the way the usrmarshal tests do it.
 * Results are printed as bytes or as what they mean, never as addresses.
 */

#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <propidl.h>

#define BUF_SIZE 256
#define FILL_BYTE 0xcc

typedef ULONG (WINAPI *bstr_size64_fn)(ULONG *, ULONG, BSTR *);
typedef unsigned char *(WINAPI *bstr_marshal64_fn)(ULONG *, unsigned char *, BSTR *);
typedef unsigned char *(WINAPI *bstr_unmarshal64_fn)(ULONG *, unsigned char *, BSTR *);
typedef void (WINAPI *bstr_free64_fn)(ULONG *, BSTR *);

typedef ULONG (WINAPI *variant_size64_fn)(ULONG *, ULONG, VARIANT *);
typedef unsigned char *(WINAPI *variant_marshal64_fn)(ULONG *, unsigned char *, VARIANT *);
typedef unsigned char *(WINAPI *variant_unmarshal64_fn)(ULONG *, unsigned char *, VARIANT *);
typedef void (WINAPI *variant_free64_fn)(ULONG *, VARIANT *);

typedef ULONG (WINAPI *safearray_size64_fn)(ULONG *, ULONG, LPSAFEARRAY *);
typedef unsigned char *(WINAPI *safearray_marshal64_fn)(ULONG *, unsigned char *, LPSAFEARRAY *);
typedef unsigned char *(WINAPI *safearray_unmarshal64_fn)(ULONG *, unsigned char *, LPSAFEARRAY *);
typedef void (WINAPI *safearray_free64_fn)(ULONG *, LPSAFEARRAY *);

static bstr_size64_fn p_bstr_size64;
static bstr_marshal64_fn p_bstr_marshal64;
static bstr_unmarshal64_fn p_bstr_unmarshal64;
static bstr_free64_fn p_bstr_free64;
static variant_size64_fn p_variant_size64;
static variant_marshal64_fn p_variant_marshal64;
static variant_unmarshal64_fn p_variant_unmarshal64;
static variant_free64_fn p_variant_free64;
static safearray_size64_fn p_safearray_size64;
static safearray_marshal64_fn p_safearray_marshal64;
static safearray_unmarshal64_fn p_safearray_unmarshal64;
static safearray_free64_fn p_safearray_free64;

/* The marshal context the functions get through their Flags pointer */
typedef struct
{
    USER_MARSHAL_CB umcb;
    MIDL_STUB_MESSAGE stub;
    RPC_MESSAGE rpc;
} cb_context;

static cb_context cb;

enum
{
    KIND_EMPTY,
    KIND_I4,
    KIND_I2,
    KIND_BSTR,
    KIND_BSTR_NULL,
    KIND_NULL,
    KIND_I4_REF,
    KIND_BSTR_REF,
    KIND_COUNT
};

static const char *variant_names[KIND_COUNT] =
{
    "VT_EMPTY",
    "VT_I4 0x12345678",
    "VT_I2 3",
    "VT_BSTR \"ab\"",
    "VT_BSTR NULL",
    "VT_NULL",
    "VT_I4|VT_BYREF to 7",
    "VT_BSTR|VT_BYREF to \"abc\"",
};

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

static void fill_buf(unsigned char *buf)
{
    memset(buf, FILL_BYTE, BUF_SIZE);
}

/* Array headers hold the address of the element data at offset 48 */
static const size_t SA_POINTER[1] = { 48 };

/* Print bytes. The 8-byte words at the offsets in masks hold addresses (they differ per run and
 * per boot), so they are printed as <pointer>. */
static void dump_bytes(const unsigned char *p, size_t n, const size_t *masks, size_t nmasks)
{
    size_t i = 0, m;
    int first = 1;

    if (!n)
    {
        printf("(none)");
        return;
    }
    while (i < n)
    {
        int masked = 0;

        for (m = 0; m < nmasks && !masked; m++)
            if (masks[m] == i && i + 8 <= n) masked = 1;
        if (masked)
        {
            printf("%s<pointer>", first ? "" : " ");
            first = 0;
            i += 8;
            continue;
        }
        printf("%s%02x", first ? "" : " ", p[i]);
        first = 0;
        i++;
    }
}

/* Print what a marshal call wrote: the used bytes and whether the rest of the buffer is untouched */
static void show_marshal(const char *label, unsigned char *buf, unsigned char *ret,
                         const size_t *masks, size_t nmasks)
{
    size_t used, i;
    int untouched = 1;

    if (!ret)
    {
        printf("%s: returned NULL\n", label);
        return;
    }
    used = (size_t)(ret - buf);
    if (used > BUF_SIZE)
    {
        printf("%s: returned past the buffer\n", label);
        return;
    }
    for (i = used; i < BUF_SIZE; i++)
        if (buf[i] != FILL_BYTE) untouched = 0;
    printf("%s: end +%lu, bytes ", label, (unsigned long)used);
    dump_bytes(buf, used, masks, nmasks);
    printf(", rest of buffer untouched: %s\n", untouched ? "yes" : "no");
}

/* Print a BSTR as quoted ASCII text with its length, or NULL */
static void put_bstr_text(BSTR s)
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
    printf("\" len %u", n);
}

static void show_bstr_value(BSTR s)
{
    put_bstr_text(s);
    printf("\n");
}

static void put_dword(unsigned char *p, DWORD v)
{
    p[0] = v & 0xff;
    p[1] = (v >> 8) & 0xff;
    p[2] = (v >> 16) & 0xff;
    p[3] = (v >> 24) & 0xff;
}

/* Build a BSTR wire image in the layout BSTR_UserMarshal64 writes:
 * 8-byte length, DWORD byte length, DWORD length, then the characters at +16 */
static void put_wire_bstr(unsigned char *p, DWORD len, DWORD len2, DWORD byte_len, const char *text)
{
    size_t i;

    put_dword(p, len);
    put_dword(p + 4, 0);
    put_dword(p + 8, byte_len);
    put_dword(p + 12, len2);
    for (i = 0; text[i]; i++)
    {
        p[16 + 2 * i] = text[i];
        p[17 + 2 * i] = 0;
    }
}

/* BSTR */

static void test_bstr_size(void)
{
    BSTR null_s = NULL, s_ab, s_empty, s_abc;
    ULONG r;

    if (!p_bstr_size64) return;
    s_ab = SysAllocString(L"ab");
    s_empty = SysAllocString(L"");
    s_abc = SysAllocString(L"abc");

    r = p_bstr_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &null_s);
    printf("BSTR_UserSize64: NULL, start 0 -> %lu\n", r);
    r = p_bstr_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 3, &null_s);
    printf("BSTR_UserSize64: NULL, start 3 -> %lu\n", r);
    r = p_bstr_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &s_ab);
    printf("BSTR_UserSize64: \"ab\", start 0 -> %lu\n", r);
    r = p_bstr_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 1, &s_ab);
    printf("BSTR_UserSize64: \"ab\", start 1 -> %lu\n", r);
    r = p_bstr_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 2, &s_ab);
    printf("BSTR_UserSize64: \"ab\", start 2 -> %lu\n", r);
    r = p_bstr_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 100, &s_ab);
    printf("BSTR_UserSize64: \"ab\", start 100 -> %lu\n", r);
    r = p_bstr_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 5, &s_abc);
    printf("BSTR_UserSize64: \"abc\", start 5 -> %lu\n", r);
    r = p_bstr_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &s_empty);
    printf("BSTR_UserSize64: \"\", start 0 -> %lu\n", r);

    SysFreeString(s_ab);
    SysFreeString(s_empty);
    SysFreeString(s_abc);
}

static void test_bstr_marshal(void)
{
    BSTR null_s = NULL, s_ab, s_empty, s_abc;
    unsigned char buf[BUF_SIZE], *ret;

    if (!p_bstr_marshal64) return;
    s_ab = SysAllocString(L"ab");
    s_empty = SysAllocString(L"");
    s_abc = SysAllocString(L"abc");

    fill_buf(buf);
    ret = p_bstr_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &null_s);
    show_marshal("BSTR_UserMarshal64: NULL, offset 0", buf, ret, NULL, 0);
    fill_buf(buf);
    ret = p_bstr_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &s_ab);
    show_marshal("BSTR_UserMarshal64: \"ab\", offset 0", buf, ret, NULL, 0);
    fill_buf(buf);
    ret = p_bstr_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf + 1, &s_ab);
    show_marshal("BSTR_UserMarshal64: \"ab\", offset 1", buf, ret, NULL, 0);
    fill_buf(buf);
    ret = p_bstr_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf + 3, &s_abc);
    show_marshal("BSTR_UserMarshal64: \"abc\", offset 3", buf, ret, NULL, 0);
    fill_buf(buf);
    ret = p_bstr_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &s_empty);
    show_marshal("BSTR_UserMarshal64: \"\", offset 0", buf, ret, NULL, 0);

    SysFreeString(s_ab);
    SysFreeString(s_empty);
    SysFreeString(s_abc);
}

static void test_bstr_unmarshal(void)
{
    BSTR src = NULL, s = NULL, old;
    unsigned char buf[BUF_SIZE], wire[BUF_SIZE], *ret;

    if (!p_bstr_unmarshal64) return;

    if (p_bstr_marshal64)
    {
        src = SysAllocString(L"ab");
        fill_buf(buf);
        p_bstr_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &src);
        SysFreeString(src);
        ret = p_bstr_unmarshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), buf, &s);
        printf("BSTR_UserUnmarshal64: round trip of \"ab\" into NULL, end +%ld, value ", (long)(ret - buf));
        show_bstr_value(s);
        SysFreeString(s);
        s = NULL;
    }

    memset(wire, 0, sizeof(wire));
    put_wire_bstr(wire, 1, 1, 2, "x");
    ret = p_bstr_unmarshal64(cb_prepare(wire, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), wire, &s);
    printf("BSTR_UserUnmarshal64: wire len 1 len2 1 byte_len 2 \"x\", end +%ld, value ", (long)(ret - wire));
    show_bstr_value(s);
    SysFreeString(s);
    s = NULL;

    memset(wire, 0, sizeof(wire));
    put_wire_bstr(wire, 2, 3, 4, "ab");
    ret = p_bstr_unmarshal64(cb_prepare(wire, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), wire, &s);
    printf("BSTR_UserUnmarshal64: wire len 2 len2 3 byte_len 4 \"ab\", end +%ld, value ", (long)(ret - wire));
    show_bstr_value(s);
    SysFreeString(s);
    s = NULL;

    memset(wire, 0, sizeof(wire));
    put_wire_bstr(wire, 5, 5, 2, "ab");
    ret = p_bstr_unmarshal64(cb_prepare(wire, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), wire, &s);
    printf("BSTR_UserUnmarshal64: wire len 5 len2 5 byte_len 2 \"ab\", end +%ld, value ", (long)(ret - wire));
    show_bstr_value(s);
    SysFreeString(s);
    s = NULL;

    memset(wire, 0, sizeof(wire));
    put_wire_bstr(wire, 0, 0, 0, "");
    ret = p_bstr_unmarshal64(cb_prepare(wire, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), wire, &s);
    printf("BSTR_UserUnmarshal64: wire len 0 len2 0 byte_len 0, end +%ld, value ", (long)(ret - wire));
    show_bstr_value(s);
    SysFreeString(s);
    s = NULL;

    memset(wire, 0, sizeof(wire));
    put_wire_bstr(wire, 0, 0, 0xffffffff, "");
    old = SysAllocString(L"old");
    s = old;
    ret = p_bstr_unmarshal64(cb_prepare(wire, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), wire, &s);
    printf("BSTR_UserUnmarshal64: wire null BSTR over \"old\", end +%ld, value ", (long)(ret - wire));
    show_bstr_value(s);
    SysFreeString(s);
    s = NULL;

    memset(wire, 0, sizeof(wire));
    put_wire_bstr(wire + 8, 2, 2, 4, "ab");
    ret = p_bstr_unmarshal64(cb_prepare(wire + 1, BUF_SIZE - 1, USER_MARSHAL_CB_UNMARSHALL), wire + 1, &s);
    printf("BSTR_UserUnmarshal64: wire \"ab\" at offset 8 with the buffer at offset 1, end +%ld, value ", (long)(ret - (wire + 1)));
    show_bstr_value(s);
    SysFreeString(s);
    s = NULL;

    memset(wire, 0, sizeof(wire));
    put_wire_bstr(wire, 2, 2, 4, "ab");
    old = SysAllocString(L"old");
    s = old;
    ret = p_bstr_unmarshal64(cb_prepare(wire, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), wire, &s);
    printf("BSTR_UserUnmarshal64: wire \"ab\" over \"old\", end +%ld, value ", (long)(ret - wire));
    show_bstr_value(s);
    SysFreeString(s);
}

static void test_bstr_free(void)
{
    BSTR s = SysAllocString(L"ab"), s2 = SysAllocString(L"abc"), n = NULL;

    if (!p_bstr_free64)
    {
        SysFreeString(s);
        SysFreeString(s2);
        return;
    }

    p_bstr_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &s);
    printf("BSTR_UserFree64: \"ab\" -> pointer %s\n", s ? "not NULL" : "NULL");
    p_bstr_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &n);
    printf("BSTR_UserFree64: NULL BSTR -> pointer %s\n", n ? "not NULL" : "NULL");
    p_bstr_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &s2);
    printf("BSTR_UserFree64: \"abc\" -> pointer %s\n", s2 ? "not NULL" : "NULL");
    s = SysAllocString(L"");
    p_bstr_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &s);
    printf("BSTR_UserFree64: \"\" -> pointer %s\n", s ? "not NULL" : "NULL");
    s = SysAllocString(L"abcdef");
    p_bstr_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &s);
    printf("BSTR_UserFree64: \"abcdef\" -> pointer %s\n", s ? "not NULL" : "NULL");
}

/* VARIANT */

static void make_variant(VARIANT *v, int kind, long *i4_store, BSTR *bstr_store)
{
    memset(v, 0, sizeof(*v));
    switch (kind)
    {
    case KIND_EMPTY:
        v->vt = VT_EMPTY;
        break;
    case KIND_I4:
        v->vt = VT_I4;
        v->lVal = 0x12345678;
        break;
    case KIND_I2:
        v->vt = VT_I2;
        v->iVal = 3;
        break;
    case KIND_BSTR:
        v->vt = VT_BSTR;
        v->bstrVal = SysAllocString(L"ab");
        break;
    case KIND_BSTR_NULL:
        v->vt = VT_BSTR;
        v->bstrVal = NULL;
        break;
    case KIND_NULL:
        v->vt = VT_NULL;
        break;
    case KIND_I4_REF:
        *i4_store = 7;
        v->vt = VT_I4 | VT_BYREF;
        v->plVal = i4_store;
        break;
    case KIND_BSTR_REF:
        *bstr_store = SysAllocString(L"abc");
        v->vt = VT_BSTR | VT_BYREF;
        v->pbstrVal = bstr_store;
        break;
    }
}

/* Free what make_variant allocated */
static void release_variant(VARIANT *v, int kind, BSTR *bstr_store)
{
    if (kind == KIND_BSTR) SysFreeString(v->bstrVal);
    if (kind == KIND_BSTR_REF) SysFreeString(*bstr_store);
}

static void show_variant(const char *label, VARIANT *v)
{
    printf("%s: vt %u", label, (unsigned int)v->vt);
    if (v->vt == VT_I4)
    {
        printf(", value %ld\n", v->lVal);
        return;
    }
    if (v->vt == VT_BSTR)
    {
        printf(", value ");
        show_bstr_value(v->bstrVal);
        return;
    }
    printf("\n");
}

static void test_variant_size(void)
{
    ULONG r;
    VARIANT v;
    long i4_store = 0;
    BSTR bstr_store = NULL;
    int k;

    if (!p_variant_size64) return;

    for (k = 0; k < KIND_COUNT; k++)
    {
        make_variant(&v, k, &i4_store, &bstr_store);
        r = p_variant_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &v);
        printf("VARIANT_UserSize64: %s, start 0 -> %lu\n", variant_names[k], r);
        release_variant(&v, k, &bstr_store);
    }

    make_variant(&v, KIND_BSTR, &i4_store, &bstr_store);
    r = p_variant_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 1, &v);
    printf("VARIANT_UserSize64: %s, start 1 -> %lu\n", variant_names[KIND_BSTR], r);
    release_variant(&v, KIND_BSTR, &bstr_store);

    make_variant(&v, KIND_I4, &i4_store, &bstr_store);
    r = p_variant_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 3, &v);
    printf("VARIANT_UserSize64: %s, start 3 -> %lu\n", variant_names[KIND_I4], r);
}

static void test_variant_marshal(void)
{
    VARIANT v;
    long i4_store = 0;
    BSTR bstr_store = NULL;
    unsigned char buf[BUF_SIZE], *ret;
    char label[128];
    size_t masks[1], nmasks;
    int k;
    static const int kinds[] = { KIND_EMPTY, KIND_I4, KIND_I2, KIND_BSTR, KIND_BSTR_NULL, KIND_BSTR_REF };

    if (!p_variant_marshal64) return;

    for (k = 0; k < (int)(sizeof(kinds) / sizeof(kinds[0])); k++)
    {
        make_variant(&v, kinds[k], &i4_store, &bstr_store);
        /* Offsets of the pointer words in the wire image of each kind */
        masks[0] = kinds[k] == KIND_BSTR_REF ? 32 : 24;
        nmasks = (kinds[k] == KIND_BSTR || kinds[k] == KIND_BSTR_REF) ? 1 : 0;
        fill_buf(buf);
        ret = p_variant_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &v);
        sprintf(label, "VARIANT_UserMarshal64: %s, offset 0", variant_names[kinds[k]]);
        show_marshal(label, buf, ret, masks, nmasks);
        release_variant(&v, kinds[k], &bstr_store);
    }
}

static void test_variant_unmarshal(void)
{
    VARIANT src, dst;
    long i4_store = 0;
    BSTR bstr_store = NULL;
    unsigned char buf[BUF_SIZE], *ret;
    char label[128];
    int k;
    static const int kinds[] = { KIND_EMPTY, KIND_I4, KIND_BSTR, KIND_NULL };

    if (!p_variant_unmarshal64 || !p_variant_marshal64) return;

    for (k = 0; k < (int)(sizeof(kinds) / sizeof(kinds[0])); k++)
    {
        make_variant(&src, kinds[k], &i4_store, &bstr_store);
        fill_buf(buf);
        p_variant_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &src);
        release_variant(&src, kinds[k], &bstr_store);

        memset(&dst, 0, sizeof(dst));
        ret = p_variant_unmarshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), buf, &dst);
        sprintf(label, "VARIANT_UserUnmarshal64: round trip of %s, end +%ld", variant_names[kinds[k]],
                (long)(ret - buf));
        show_variant(label, &dst);
        VariantClear(&dst);
    }
}

static void test_variant_free(void)
{
    VARIANT v;
    long i4_store = 0;
    BSTR bstr_store = NULL;

    if (!p_variant_free64) return;

    make_variant(&v, KIND_BSTR, &i4_store, &bstr_store);
    p_variant_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &v);
    printf("VARIANT_UserFree64: VT_BSTR \"ab\" -> vt %u, bstrVal %s\n", (unsigned int)v.vt,
           v.bstrVal ? "not NULL" : "NULL");

    make_variant(&v, KIND_I4, &i4_store, &bstr_store);
    p_variant_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &v);
    printf("VARIANT_UserFree64: VT_I4 -> vt %u\n", (unsigned int)v.vt);

    make_variant(&v, KIND_EMPTY, &i4_store, &bstr_store);
    p_variant_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &v);
    printf("VARIANT_UserFree64: VT_EMPTY -> vt %u\n", (unsigned int)v.vt);

    make_variant(&v, KIND_I2, &i4_store, &bstr_store);
    p_variant_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &v);
    printf("VARIANT_UserFree64: VT_I2 3 -> vt %u\n", (unsigned int)v.vt);

    make_variant(&v, KIND_NULL, &i4_store, &bstr_store);
    p_variant_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &v);
    printf("VARIANT_UserFree64: VT_NULL -> vt %u\n", (unsigned int)v.vt);

    make_variant(&v, KIND_BSTR_NULL, &i4_store, &bstr_store);
    p_variant_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &v);
    printf("VARIANT_UserFree64: VT_BSTR NULL -> vt %u\n", (unsigned int)v.vt);
}

/* LPSAFEARRAY */

/* One-dimensional array with lower bound 0: VT_I4 gives 1, 2, 3, ...; VT_UI1 gives 'A', 'B', ...;
 * VT_BSTR gives "ab", "c", "c", ... */
static SAFEARRAY *make_array(VARTYPE vt, LONG count)
{
    SAFEARRAY *psa = SafeArrayCreateVector(vt, 0, count);
    LONG i;

    for (i = 0; i < count; i++)
    {
        if (vt == VT_I4)
        {
            LONG v = i + 1;
            SafeArrayPutElement(psa, &i, &v);
        }
        else if (vt == VT_UI1)
        {
            unsigned char v = (unsigned char)(0x41 + i);
            SafeArrayPutElement(psa, &i, &v);
        }
        else if (vt == VT_BSTR)
        {
            BSTR b = SysAllocString(i ? L"c" : L"ab");
            SafeArrayPutElement(psa, &i, b);
            SysFreeString(b);
        }
    }
    return psa;
}

static void show_array(const char *label, SAFEARRAY *psa)
{
    LONG lb = 0, ub = -1, i;
    VARTYPE got = 0;

    printf("%s: ", label);
    if (!psa)
    {
        printf("NULL\n");
        return;
    }
    SafeArrayGetVartype(psa, &got);
    if (FAILED(SafeArrayGetLBound(psa, 1, &lb)) || FAILED(SafeArrayGetUBound(psa, 1, &ub)))
    {
        lb = 0;
        ub = -1;
    }
    printf("vartype %u, count %ld:", (unsigned int)got, ub - lb + 1);
    for (i = lb; i <= ub; i++)
    {
        if (got == VT_I4)
        {
            LONG v = 0;
            SafeArrayGetElement(psa, &i, &v);
            printf(" %ld", v);
        }
        else if (got == VT_UI1)
        {
            unsigned char v = 0;
            SafeArrayGetElement(psa, &i, &v);
            printf(" %u", v);
        }
        else if (got == VT_BSTR)
        {
            BSTR b = NULL;
            SafeArrayGetElement(psa, &i, &b);
            printf(" ");
            put_bstr_text(b);
            SysFreeString(b);
        }
    }
    printf("\n");
}

static void test_safearray_size(void)
{
    LPSAFEARRAY null_sa = NULL, i4, ui1, bstrs, empty;
    ULONG r;

    if (!p_safearray_size64) return;
    i4 = make_array(VT_I4, 3);
    ui1 = make_array(VT_UI1, 5);
    bstrs = make_array(VT_BSTR, 2);
    empty = make_array(VT_I4, 0);

    r = p_safearray_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &null_sa);
    printf("LPSAFEARRAY_UserSize64: NULL array, start 0 -> %lu\n", r);
    r = p_safearray_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 2, &null_sa);
    printf("LPSAFEARRAY_UserSize64: NULL array, start 2 -> %lu\n", r);
    r = p_safearray_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &i4);
    printf("LPSAFEARRAY_UserSize64: VT_I4 x3, start 0 -> %lu\n", r);
    r = p_safearray_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 1, &i4);
    printf("LPSAFEARRAY_UserSize64: VT_I4 x3, start 1 -> %lu\n", r);
    r = p_safearray_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &ui1);
    printf("LPSAFEARRAY_UserSize64: VT_UI1 x5, start 0 -> %lu\n", r);
    r = p_safearray_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 6, &ui1);
    printf("LPSAFEARRAY_UserSize64: VT_UI1 x5, start 6 -> %lu\n", r);
    r = p_safearray_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &bstrs);
    printf("LPSAFEARRAY_UserSize64: VT_BSTR x2 (\"ab\", \"c\"), start 0 -> %lu\n", r);
    r = p_safearray_size64(cb_prepare(NULL, 0, USER_MARSHAL_CB_BUFFER_SIZE), 0, &empty);
    printf("LPSAFEARRAY_UserSize64: VT_I4 x0, start 0 -> %lu\n", r);

    SafeArrayDestroy(i4);
    SafeArrayDestroy(ui1);
    SafeArrayDestroy(bstrs);
    SafeArrayDestroy(empty);
}

static void test_safearray_marshal(void)
{
    LPSAFEARRAY null_sa = NULL, i4, ui1, bstrs, empty;
    unsigned char buf[BUF_SIZE], *ret;

    if (!p_safearray_marshal64) return;
    i4 = make_array(VT_I4, 3);
    ui1 = make_array(VT_UI1, 5);
    bstrs = make_array(VT_BSTR, 2);
    empty = make_array(VT_I4, 0);

    fill_buf(buf);
    ret = p_safearray_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &null_sa);
    show_marshal("LPSAFEARRAY_UserMarshal64: NULL array, offset 0", buf, ret, NULL, 0);
    fill_buf(buf);
    ret = p_safearray_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &i4);
    show_marshal("LPSAFEARRAY_UserMarshal64: VT_I4 x3, offset 0", buf, ret, SA_POINTER, 1);
    fill_buf(buf);
    ret = p_safearray_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &ui1);
    show_marshal("LPSAFEARRAY_UserMarshal64: VT_UI1 x5, offset 0", buf, ret, SA_POINTER, 1);
    fill_buf(buf);
    ret = p_safearray_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &bstrs);
    show_marshal("LPSAFEARRAY_UserMarshal64: VT_BSTR x2, offset 0", buf, ret, SA_POINTER, 1);
    fill_buf(buf);
    ret = p_safearray_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &empty);
    show_marshal("LPSAFEARRAY_UserMarshal64: VT_I4 x0, offset 0", buf, ret, SA_POINTER, 1);

    SafeArrayDestroy(i4);
    SafeArrayDestroy(ui1);
    SafeArrayDestroy(bstrs);
    SafeArrayDestroy(empty);
}

/* Marshal src, then unmarshal the bytes into a NULL array and print both ends */
static void safearray_round_trip(const char *label, LPSAFEARRAY src)
{
    LPSAFEARRAY dst = NULL;
    unsigned char buf[BUF_SIZE], *end_m, *end_u;

    fill_buf(buf);
    end_m = p_safearray_marshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), buf, &src);
    end_u = p_safearray_unmarshal64(cb_prepare(buf, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), buf, &dst);
    printf("LPSAFEARRAY_UserUnmarshal64: round trip of %s, unmarshal end equals marshal end: %s\n", label,
           (end_m && end_u && end_m == end_u) ? "yes" : "no");
    show_array("  unmarshaled", dst);
    if (dst) SafeArrayDestroy(dst);
}

static void test_safearray_unmarshal(void)
{
    LPSAFEARRAY i4, ui1, bstrs, empty, null_sa = NULL, dst;
    unsigned char wire[BUF_SIZE], *ret;

    if (!p_safearray_unmarshal64 || !p_safearray_marshal64) return;

    i4 = make_array(VT_I4, 3);
    ui1 = make_array(VT_UI1, 5);
    bstrs = make_array(VT_BSTR, 2);
    empty = make_array(VT_I4, 0);

    safearray_round_trip("NULL array", null_sa);
    safearray_round_trip("VT_I4 x3", i4);
    safearray_round_trip("VT_UI1 x5", ui1);
    safearray_round_trip("VT_BSTR x2", bstrs);
    safearray_round_trip("VT_I4 x0", empty);

    /* Unmarshal over an array that already holds one element */
    dst = make_array(VT_I4, 1);
    fill_buf(wire);
    p_safearray_marshal64(cb_prepare(wire, BUF_SIZE, USER_MARSHAL_CB_MARSHALL), wire, &i4);
    ret = p_safearray_unmarshal64(cb_prepare(wire, BUF_SIZE, USER_MARSHAL_CB_UNMARSHALL), wire, &dst);
    printf("LPSAFEARRAY_UserUnmarshal64: VT_I4 x3 over an array of one element, end +%ld\n", (long)(ret - wire));
    show_array("  unmarshaled", dst);
    if (dst) SafeArrayDestroy(dst);

    SafeArrayDestroy(i4);
    SafeArrayDestroy(ui1);
    SafeArrayDestroy(bstrs);
    SafeArrayDestroy(empty);
}

static void test_safearray_free(void)
{
    LPSAFEARRAY a, n = NULL, b, e, u;

    if (!p_safearray_free64) return;
    a = make_array(VT_I4, 3);
    b = make_array(VT_BSTR, 2);

    p_safearray_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &a);
    printf("LPSAFEARRAY_UserFree64: VT_I4 x3 -> pointer %s\n", a ? "not NULL" : "NULL");
    p_safearray_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &n);
    printf("LPSAFEARRAY_UserFree64: NULL array -> pointer %s\n", n ? "not NULL" : "NULL");
    p_safearray_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &b);
    printf("LPSAFEARRAY_UserFree64: VT_BSTR x2 -> pointer %s\n", b ? "not NULL" : "NULL");

    e = make_array(VT_I4, 0);
    p_safearray_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &e);
    printf("LPSAFEARRAY_UserFree64: VT_I4 x0 -> pointer %s\n", e ? "not NULL" : "NULL");

    u = make_array(VT_UI1, 5);
    p_safearray_free64(cb_prepare(NULL, 0, USER_MARSHAL_CB_FREE), &u);
    printf("LPSAFEARRAY_UserFree64: VT_UI1 x5 -> pointer %s\n", u ? "not NULL" : "NULL");
}

int main(void)
{
    HMODULE mod = LoadLibraryA("oleaut32.dll");

    if (!mod)
    {
        printf("oleaut32.dll: not loaded\n");
        return 1;
    }

    p_bstr_size64 = (bstr_size64_fn)load_fn(mod, "BSTR_UserSize64");
    p_bstr_marshal64 = (bstr_marshal64_fn)load_fn(mod, "BSTR_UserMarshal64");
    p_bstr_unmarshal64 = (bstr_unmarshal64_fn)load_fn(mod, "BSTR_UserUnmarshal64");
    p_bstr_free64 = (bstr_free64_fn)load_fn(mod, "BSTR_UserFree64");
    p_variant_size64 = (variant_size64_fn)load_fn(mod, "VARIANT_UserSize64");
    p_variant_marshal64 = (variant_marshal64_fn)load_fn(mod, "VARIANT_UserMarshal64");
    p_variant_unmarshal64 = (variant_unmarshal64_fn)load_fn(mod, "VARIANT_UserUnmarshal64");
    p_variant_free64 = (variant_free64_fn)load_fn(mod, "VARIANT_UserFree64");
    p_safearray_size64 = (safearray_size64_fn)load_fn(mod, "LPSAFEARRAY_UserSize64");
    p_safearray_marshal64 = (safearray_marshal64_fn)load_fn(mod, "LPSAFEARRAY_UserMarshal64");
    p_safearray_unmarshal64 = (safearray_unmarshal64_fn)load_fn(mod, "LPSAFEARRAY_UserUnmarshal64");
    p_safearray_free64 = (safearray_free64_fn)load_fn(mod, "LPSAFEARRAY_UserFree64");

    test_bstr_size();
    test_bstr_marshal();
    test_bstr_unmarshal();
    test_bstr_free();
    test_variant_size();
    test_variant_marshal();
    test_variant_unmarshal();
    test_variant_free();
    test_safearray_size();
    test_safearray_marshal();
    test_safearray_unmarshal();
    test_safearray_free();

    return 0;
}
