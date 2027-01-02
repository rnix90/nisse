/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Second test of the NDR64 user marshaling functions: registered clipboard
 * formats, remote buffers with bad sizes, bitmaps with a bad size field,
 * empty HSTRING values and empty SNB lists.
 * Every line starts with the name of the function it is about.
 */

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <setjmp.h>

#define P(name, ...) do { printf("%s: ", (name)); printf(__VA_ARGS__); printf("\n"); } while (0)

typedef ULONG (WINAPI *size_fn)(ULONG *, ULONG, void *);
typedef unsigned char *(WINAPI *marshal_fn)(ULONG *, unsigned char *, void *);
typedef void (WINAPI *free_fn)(ULONG *, void *);
typedef long (WINAPI *wcs_fn)(const WCHAR *, UINT32, void **);
typedef long (WINAPI *wds_fn)(void *);
typedef const WCHAR *(WINAPI *wgr_fn)(void *, UINT32 *);
typedef void *(WINAPI *ctm_alloc_fn)(SIZE_T);
typedef void (WINAPI *ctm_free_fn)(void *);

static HMODULE mods[2];
static wcs_fn p_wcs;
static wds_fn p_wds;
static wgr_fn p_wgr;
static ctm_alloc_fn p_ctm_alloc;
static ctm_free_fn p_ctm_free;

/* Set by the test cases before guarded() runs one of the thunks below. */
static size_fn g_size;
static marshal_fn g_marshal, g_unmarshal;
static free_fn g_free;
static ULONG g_fl, g_start, g_res;
static void *g_obj;
static unsigned char *g_buf, *g_ret;

static jmp_buf guard_jb;
static volatile LONG in_guard;
static volatile DWORD last_exc;

static LONG CALLBACK guard_handler(EXCEPTION_POINTERS *ep)
{
    if (in_guard)
    {
        last_exc = ep->ExceptionRecord->ExceptionCode;
        in_guard = 0;
        longjmp(guard_jb, 1);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void *get_fn(const char *name)
{
    FARPROC p = NULL;
    int i;
    for (i = 0; i < 2 && !p; i++)
        if (mods[i]) p = GetProcAddress(mods[i], name);
    return (void *)p;
}

static void th_size(void) { g_res = g_size(&g_fl, g_start, g_obj); }
static void th_marshal(void) { g_ret = g_marshal(&g_fl, g_buf, g_obj); }
static void th_unmarshal(void) { g_ret = g_unmarshal(&g_fl, g_buf, g_obj); }

/* Runs fn and returns 0, or the exception code it raised. */
static DWORD guarded(void (*fn)(void))
{
    in_guard = 1;
    if (setjmp(guard_jb))
        return last_exc;
    fn();
    in_guard = 0;
    return 0;
}

/* Writes n bytes as hex pairs into out. */
static void hex(const unsigned char *b, int n, char *out, size_t sz)
{
    size_t len = 0;
    int i;
    out[0] = 0;
    for (i = 0; i < n; i++)
        len += snprintf(out + len, sz - len, "%s%02x", i ? " " : "", b[i]);
}

/* Registered clipboard formats: the size, the marshal and the free code. */
static void test_registered_cf(void)
{
    static const ULONG flags[] = { 0x0, 0x10, 0x2 };
    const char *name = "CLIPFORMAT_UserMarshal64";
    WCHAR fmt[] = L"r2_hwnd64_b_format";
    UINT cf = RegisterClipboardFormatW(fmt);
    WORD v = (WORD)cf;
    unsigned char buf[256];
    char hx[200];
    DWORD exc;
    size_t i;

    g_size = (size_fn)get_fn("CLIPFORMAT_UserSize64");
    g_marshal = (marshal_fn)get_fn("CLIPFORMAT_UserMarshal64");
    P("CLIPFORMAT_UserSize64", "registered format in the registered range: %s",
      cf >= 0xc000 ? "yes" : "no");

    for (i = 0; i < sizeof(flags) / sizeof(flags[0]); i++)
    {
        g_fl = flags[i];
        g_start = 0;
        g_obj = &v;
        exc = guarded(th_size);
        if (exc) P("CLIPFORMAT_UserSize64", "flags 0x%lx: exception 0x%lx", (unsigned long)flags[i], (unsigned long)exc);
        else P("CLIPFORMAT_UserSize64", "flags 0x%lx: size %lu", (unsigned long)flags[i], (unsigned long)g_res);

        memset(buf, 0, sizeof(buf));
        g_buf = buf;
        g_fl = flags[i];
        g_obj = &v;
        exc = guarded(th_marshal);
        if (exc) P(name, "flags 0x%lx: exception 0x%lx", (unsigned long)flags[i], (unsigned long)exc);
        else
        {
            hex(buf, 12, hx, sizeof(hx));
            P(name, "flags 0x%lx: bytes %ld, first 12 [%s]", (unsigned long)flags[i],
              (long)(g_ret - buf), hx);
        }
    }
}

/* A remote CLIPFORMAT buffer, and an inproc buffer holding a registered value. */
static void test_cf_unmarshal(void)
{
    const char *name = "CLIPFORMAT_UserUnmarshal64";
    unsigned char buf[32];
    WORD out;
    DWORD exc;

    g_unmarshal = (marshal_fn)get_fn(name);

    memset(buf, 0, sizeof(buf));
    buf[0] = 0x57; buf[1] = 0x64; buf[2] = 0x74; buf[3] = 0x52;
    buf[8] = 1;
    out = 0;
    g_buf = buf;
    g_fl = 0;
    g_obj = &out;
    exc = guarded(th_unmarshal);
    if (exc) P(name, "remote context: exception 0x%lx", (unsigned long)exc);
    else P(name, "remote context: offset %ld, value %u", (long)(g_ret - buf), (unsigned)out);

    buf[3] = 0x48;
    buf[8] = 0x01; buf[9] = 0xc0;
    out = 0;
    exc = guarded(th_unmarshal);
    if (exc) P(name, "inproc context, value 0xc001: exception 0x%lx", (unsigned long)exc);
    else P(name, "inproc context, value 0xc001: offset %ld, value 0x%x", (long)(g_ret - buf), (unsigned)out);
}

/* Remote HGLOBAL buffers whose repeated size or handle does not match. */
static void test_hglobal_remote(void)
{
    const char *name = "HGLOBAL_UserUnmarshal64";
    static const char *lbl[] = { "size4 is 5 but size is 4", "handle4 differs from handle" };
    unsigned char buf[64];
    HGLOBAL h;
    DWORD exc;
    int k;

    g_unmarshal = (marshal_fn)get_fn(name);
    for (k = 0; k < 2; k++)
    {
        memset(buf, 0, sizeof(buf));
        buf[0] = 0x57; buf[1] = 0x64; buf[2] = 0x74; buf[3] = 0x52;
        buf[8] = 0x34; buf[9] = 0x12;
        buf[16] = 4;
        buf[24] = k == 1 ? 0x35 : 0x34; buf[25] = 0x12;
        buf[28] = k == 0 ? 5 : 4;
        buf[32] = 1; buf[33] = 2; buf[34] = 3; buf[35] = 4;
        h = NULL;
        g_buf = buf;
        g_fl = 0;
        g_obj = &h;
        exc = guarded(th_unmarshal);
        if (exc) P(name, "%s: exception 0x%lx", lbl[k], (unsigned long)exc);
        else
        {
            P(name, "%s: offset %ld, handle %s, size %lu", lbl[k], (long)(g_ret - buf),
              h ? "non-null" : "null", h ? (unsigned long)GlobalSize(h) : 0UL);
            if (h) GlobalFree(h);
        }
    }
}

/* A real bitmap marshaled by Windows, with its size field (offset 16) changed. */
static void test_hbitmap_size(void)
{
    const char *name = "HBITMAP_UserUnmarshal64";
    static const ULONGLONG sizes[] = { 0, 9999 };
    unsigned char base[256], buf[256];
    HBITMAP bm = CreateBitmap(4, 4, 1, 1, NULL), out;
    DWORD exc;
    size_t k;

    g_size = (size_fn)get_fn("HBITMAP_UserSize64");
    g_marshal = (marshal_fn)get_fn("HBITMAP_UserMarshal64");
    g_unmarshal = (marshal_fn)get_fn(name);

    memset(base, 0, sizeof(base));
    g_buf = base;
    g_fl = 0;
    g_obj = &bm;
    exc = guarded(th_marshal);
    if (exc)
    {
        P("HBITMAP_UserMarshal64", "exception 0x%lx", (unsigned long)exc);
        DeleteObject(bm);
        return;
    }

    for (k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++)
    {
        memcpy(buf, base, sizeof(buf));
        memcpy(buf + 16, &sizes[k], sizeof(sizes[k]));
        out = NULL;
        g_buf = buf;
        g_fl = 0;
        g_obj = &out;
        exc = guarded(th_unmarshal);
        if (exc) P(name, "size field %lu: exception 0x%lx", (unsigned long)sizes[k], (unsigned long)exc);
        else
        {
            P(name, "size field %lu: offset %ld, handle %s", (unsigned long)sizes[k],
              (long)(g_ret - buf), out ? "non-null" : "null");
            if (out) DeleteObject(out);
        }
    }
    DeleteObject(bm);
}

/* Empty and one-character HSTRING values, marshaled and unmarshaled again. */
static void test_hstring_empty(void)
{
    static const ULONG flags[] = { 0x0, 0x10 };
    static const WCHAR *texts[] = { L"", L"a" };
    static const UINT32 lens[] = { 0, 1 };
    unsigned char buf[64];
    char hx[200];
    size_t t, i;

    g_size = (size_fn)get_fn("HSTRING_UserSize64");
    g_marshal = (marshal_fn)get_fn("HSTRING_UserMarshal64");
    g_unmarshal = (marshal_fn)get_fn("HSTRING_UserUnmarshal64");

    for (t = 0; t < sizeof(texts) / sizeof(texts[0]); t++)
    {
        void *hs = NULL, *back = NULL;
        DWORD exc;

        if (!p_wcs || p_wcs(texts[t], lens[t], &hs) != 0 || !hs)
        {
            P("HSTRING_UserSize64", "setup failed for length %u", (unsigned)lens[t]);
            continue;
        }
        for (i = 0; i < sizeof(flags) / sizeof(flags[0]); i++)
        {
            g_fl = flags[i];
            g_start = 0;
            g_obj = &hs;
            exc = guarded(th_size);
            if (exc) P("HSTRING_UserSize64", "length %u, flags 0x%lx: exception 0x%lx",
                       (unsigned)lens[t], (unsigned long)flags[i], (unsigned long)exc);
            else P("HSTRING_UserSize64", "length %u, flags 0x%lx: size %lu",
                   (unsigned)lens[t], (unsigned long)flags[i], (unsigned long)g_res);

            memset(buf, 0, sizeof(buf));
            g_buf = buf;
            g_fl = flags[i];
            g_obj = &hs;
            exc = guarded(th_marshal);
            if (exc) P("HSTRING_UserMarshal64", "length %u, flags 0x%lx: exception 0x%lx",
                       (unsigned)lens[t], (unsigned long)flags[i], (unsigned long)exc);
            else
            {
                hex(buf, (int)(g_ret - buf) < 16 ? (int)(g_ret - buf) : 16, hx, sizeof(hx));
                P("HSTRING_UserMarshal64", "length %u, flags 0x%lx: bytes %ld, first [%s]",
                  (unsigned)lens[t], (unsigned long)flags[i], (long)(g_ret - buf), hx);
                if (i == 0)
                {
                    /* the bytes from flags 0 unmarshal to the same text */
                    g_buf = buf;
                    g_fl = 0;
                    g_obj = &back;
                    exc = guarded(th_unmarshal);
                    if (exc) P("HSTRING_UserUnmarshal64", "length %u: exception 0x%lx",
                               (unsigned)lens[t], (unsigned long)exc);
                    else
                    {
                        UINT32 len = 0;
                        const WCHAR *raw = p_wgr(back, &len);
                        P("HSTRING_UserUnmarshal64", "length %u: offset %ld, length %u",
                          (unsigned)lens[t], (long)(g_ret - buf), (unsigned)len);
                        (void)raw;
                    }
                    if (back) p_wds(back);
                    back = NULL;
                }
            }
        }
        p_wds(hs);
    }
}

/* Empty SNB lists: one with only the terminator, one with an empty string. */
static void test_snb_empty(void)
{
    static const int counts[] = { 0, 1 };
    unsigned char buf[64];
    char hx[200];
    size_t k;

    g_size = (size_fn)get_fn("SNB_UserSize64");
    g_marshal = (marshal_fn)get_fn("SNB_UserMarshal64");

    for (k = 0; k < sizeof(counts) / sizeof(counts[0]); k++)
    {
        WCHAR **arr, *s = NULL;
        WCHAR **snb;
        DWORD exc;

        arr = p_ctm_alloc(2 * sizeof(*arr));
        arr[1] = NULL;
        if (counts[k])
        {
            s = p_ctm_alloc(sizeof(WCHAR));
            s[0] = 0;
            arr[0] = s;
        }
        else arr[0] = NULL;
        snb = arr;

        g_start = 0;
        g_fl = 0;
        g_obj = &snb;
        exc = guarded(th_size);
        if (exc) P("SNB_UserSize64", "strings %d: exception 0x%lx", counts[k], (unsigned long)exc);
        else P("SNB_UserSize64", "strings %d: size %lu", counts[k], (unsigned long)g_res);

        memset(buf, 0, sizeof(buf));
        g_buf = buf;
        exc = guarded(th_marshal);
        if (exc) P("SNB_UserMarshal64", "strings %d: exception 0x%lx", counts[k], (unsigned long)exc);
        else
        {
            hex(buf, (int)(g_ret - buf) < 16 ? (int)(g_ret - buf) : 16, hx, sizeof(hx));
            P("SNB_UserMarshal64", "strings %d: bytes %ld, first [%s]", counts[k], (long)(g_ret - buf), hx);
        }

        if (s) p_ctm_free(s);
        p_ctm_free(arr);
    }
}

int main(void)
{
    AddVectoredExceptionHandler(1, guard_handler);
    mods[0] = LoadLibraryA("ole32.dll");
    mods[1] = LoadLibraryA("combase.dll");
    p_wcs = (wcs_fn)get_fn("WindowsCreateString");
    p_wds = (wds_fn)get_fn("WindowsDeleteString");
    p_wgr = (wgr_fn)get_fn("WindowsGetStringRawBuffer");
    p_ctm_alloc = (ctm_alloc_fn)get_fn("CoTaskMemAlloc");
    p_ctm_free = (ctm_free_fn)get_fn("CoTaskMemFree");

    test_registered_cf();
    test_cf_unmarshal();
    test_hglobal_remote();
    test_hbitmap_size();
    test_hstring_empty();
    test_snb_empty();

    return 0;
}
