/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Checks the shcore bridges between IStream and IRandomAccessStream. */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <wchar.h>

#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <objidl.h>
#include <windows.storage.streams.h>

/* IIDs, as in windows.storage.streams.idl, robuffer.idl, windows.foundation.idl and objidlbase.idl */
DEFINE_GUID(MY_IID_IRandomAccessStream, 0x905a0fe1, 0xbc53, 0x11df, 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda);
DEFINE_GUID(MY_IID_IInputStream, 0x905a0fe2, 0xbc53, 0x11df, 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda);
DEFINE_GUID(MY_IID_IOutputStream, 0x905a0fe6, 0xbc53, 0x11df, 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda);
DEFINE_GUID(MY_IID_IBuffer, 0x905a0fe0, 0xbc53, 0x11df, 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda);
DEFINE_GUID(MY_IID_IBufferByteAccess, 0x905a0fef, 0xbc53, 0x11df, 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda);
DEFINE_GUID(MY_IID_IBufferFactory, 0x71af914d, 0xc10f, 0x484b, 0xbc, 0x50, 0x14, 0xbc, 0x62, 0x3b, 0x3a, 0x27);
DEFINE_GUID(MY_IID_IRandomAccessStreamWithContentType, 0xcc254827, 0x4b3d, 0x438f, 0x92, 0x32, 0x10, 0xc7, 0x6b, 0xc7, 0xe0, 0x38);
DEFINE_GUID(MY_IID_IClosable, 0x30d5a829, 0x7fa4, 0x4026, 0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e);
DEFINE_GUID(MY_IID_IAgileObject, 0x94ea2b94, 0xe9cc, 0x49e0, 0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90);
DEFINE_GUID(MY_IID_IInspectable, 0xaf86e2e0, 0xb12d, 0x4c6a, 0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90);
DEFINE_GUID(MY_IID_IAsyncInfo, 0x00000036, 0x0000, 0x0000, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);
DEFINE_GUID(MY_IID_IStream, 0x0000000c, 0x0000, 0x0000, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);
DEFINE_GUID(MY_IID_ISequentialStream, 0x0c733a30, 0x2a1c, 0x11ce, 0xad, 0xe5, 0x00, 0xaa, 0x00, 0x44, 0x77, 0x3d);
DEFINE_GUID(MY_IID_IUnknown, 0x00000000, 0x0000, 0x0000, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);
DEFINE_GUID(MY_IID_IMarshal, 0x00000003, 0x0000, 0x0000, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

typedef HRESULT (WINAPI *fn_over_stream)(IStream *, int, const GUID *, void **);
typedef HRESULT (WINAPI *fn_stream_over_ra)(IUnknown *, const GUID *, void **);
typedef HRESULT (WINAPI *fn_on_file)(const WCHAR *, DWORD, const GUID *, void **);
typedef HRESULT (WINAPI *fn_ro_get_factory)(void *, const GUID *, void **);
typedef HRESULT (WINAPI *fn_create_string)(const WCHAR *, UINT32, void **);
typedef HRESULT (WINAPI *fn_delete_string)(void *);
typedef HRESULT (WINAPI *fn_create_hglobal)(HGLOBAL, BOOL, IStream **);
typedef HRESULT (WINAPI *fn_shstream_file)(const WCHAR *, DWORD, DWORD, BOOL, IStream *, IStream **);
typedef HRESULT (WINAPI *fn_ro_initialize)(int);
typedef void (WINAPI *fn_ro_uninitialize)(void);

static fn_over_stream g_over;
static fn_stream_over_ra g_stream_over;
static fn_on_file g_on_file;
static fn_ro_get_factory g_ro_get_factory;
static fn_create_string g_create_string;
static fn_delete_string g_delete_string;
static fn_create_hglobal g_create_hglobal;
static fn_shstream_file g_shstream_file;
static fn_ro_initialize g_ro_initialize;
static fn_ro_uninitialize g_ro_uninitialize;

static char sentinel;          /* marks an output pointer that the call did not touch */
static const GUID zero_iid;    /* all-zero IID */

/* Returns 1 when the group leaves this function out (GAP_LEFT lists it) */
static int skip(const char *name)
{
    char a[4000], b[200];
    if (!GetEnvironmentVariableA("GAP_LEFT", a, sizeof(a))) return 0;
    sprintf(b, ",%s,", name);
    return strstr(a, b) != NULL;
}

/* Method number i of a COM object, from its vtable */
static void *vslot(void *obj, int i)
{
    return (*(void ***)obj)[i];
}

static HRESULT qi(void *obj, const GUID *iid, void **out)
{
    return ((HRESULT (WINAPI *)(void *, const GUID *, void **))vslot(obj, 0))(obj, iid, out);
}

static ULONG rel(void *obj)
{
    if (!obj) return 0;
    return ((ULONG (WINAPI *)(void *))vslot(obj, 2))(obj);
}

/* IClosable::Close on an object that answers IClosable */
static HRESULT close_obj(void *obj)
{
    void *c = NULL;
    HRESULT hr = qi(obj, &MY_IID_IClosable, &c);
    if (SUCCEEDED(hr)) {
        hr = ((HRESULT (WINAPI *)(void *))vslot(c, 6))(c);
        rel(c);
    }
    return hr;
}

static const char *ppv_state(void *o)
{
    if (o == (void *)&sentinel) return "untouched";
    return o ? "set" : "null";
}

/* Lists the interfaces the object answers to */
static void answers(const char *tag, void *o)
{
    static const struct { const char *label; const GUID *iid; } list[] = {
        {"IStream", &MY_IID_IStream},
        {"ISequentialStream", &MY_IID_ISequentialStream},
        {"IRandomAccessStream", &MY_IID_IRandomAccessStream},
        {"IInputStream", &MY_IID_IInputStream},
        {"IOutputStream", &MY_IID_IOutputStream},
        {"IClosable", &MY_IID_IClosable},
        {"IRandomAccessStreamWithContentType", &MY_IID_IRandomAccessStreamWithContentType},
        {"IInspectable", &MY_IID_IInspectable},
        {"IAgileObject", &MY_IID_IAgileObject},
        {"IMarshal", &MY_IID_IMarshal},
    };
    size_t i;
    printf("%s: answers:", tag);
    for (i = 0; i < sizeof(list) / sizeof(list[0]); i++) {
        void *x = NULL;
        if (SUCCEEDED(qi(o, list[i].iid, &x))) {
            rel(x);
            printf(" %s", list[i].label);
        }
    }
    printf("\n");
}

/* Prints runs of consecutive values that give the same HRESULT */
struct run { int open; unsigned first, last; HRESULT hr; };

static void run_flush(const char *tag, const char *what, struct run *r)
{
    if (!r->open) return;
    if (r->first == r->last)
        printf("%s: %s %X: hr %08lX\n", tag, what, r->first, (unsigned long)r->hr);
    else
        printf("%s: %s %X-%X: hr %08lX\n", tag, what, r->first, r->last, (unsigned long)r->hr);
    r->open = 0;
}

static void run_add(const char *tag, const char *what, struct run *r, unsigned v, HRESULT hr)
{
    if (r->open && r->hr == hr && v == r->last + 1) {
        r->last = v;
        return;
    }
    run_flush(tag, what, r);
    r->open = 1;
    r->first = r->last = v;
    r->hr = hr;
}

/* Copies n bytes for output: printable bytes as they are, others as dots */
static const char *show(const char *src, unsigned n, char *dst)
{
    unsigned i;
    if (n > 63) n = 63;
    for (i = 0; i < n; i++)
        dst[i] = (src[i] >= 32 && src[i] < 127) ? src[i] : '.';
    dst[i] = 0;
    return dst;
}

/* IBuffer from Windows.Storage.Streams.Buffer, holding len bytes of data */
static void *new_buffer(UINT32 cap, const char *data, UINT32 len)
{
    static const WCHAR cls[] = L"Windows.Storage.Streams.Buffer";
    void *hs = NULL, *f = NULL, *b = NULL, *acc = NULL;
    BYTE *p = NULL;
    HRESULT hr;

    if (!g_create_string || !g_delete_string || !g_ro_get_factory) return NULL;
    hr = g_create_string(cls, (UINT32)wcslen(cls), &hs);
    if (FAILED(hr)) return NULL;
    hr = g_ro_get_factory(hs, &MY_IID_IBufferFactory, &f);
    g_delete_string(hs);
    if (FAILED(hr)) return NULL;
    hr = ((HRESULT (WINAPI *)(void *, UINT32, void **))vslot(f, 6))(f, cap, &b);
    rel(f);
    if (FAILED(hr)) return NULL;
    if (len) {
        if (FAILED(qi(b, &MY_IID_IBufferByteAccess, &acc))) { rel(b); return NULL; }
        ((HRESULT (WINAPI *)(void *, BYTE **))vslot(acc, 3))(acc, &p);
        if (p) memcpy(p, data, len);
        rel(acc);
    }
    /* IBuffer::put_Length */
    ((HRESULT (WINAPI *)(void *, UINT32))vslot(b, 8))(b, len);
    return b;
}

/* IBuffer::get_Length */
static UINT32 buf_len(void *b)
{
    UINT32 n = 0;
    ((HRESULT (WINAPI *)(void *, UINT32 *))vslot(b, 7))(b, &n);
    return n;
}

/* Copies the bytes of an IBuffer (up to max) into out */
static void buf_bytes(void *b, char *out, UINT32 max)
{
    void *acc = NULL;
    BYTE *p = NULL;
    UINT32 n = buf_len(b);
    if (n > max) n = max;
    if (n == 0 || FAILED(qi(b, &MY_IID_IBufferByteAccess, &acc))) return;
    ((HRESULT (WINAPI *)(void *, BYTE **))vslot(acc, 3))(acc, &p);
    if (p) memcpy(out, p, n);
    rel(acc);
}

/* Waits for an async operation: AsyncStatus (1 completed, 2 canceled, 3 error), -1 on timeout */
static int async_wait(void *op, HRESULT *err)
{
    void *info = NULL;
    int st = 0;
    DWORD t0 = GetTickCount();
    *err = S_OK;
    if (FAILED(qi(op, &MY_IID_IAsyncInfo, &info))) return -2;
    for (;;) {
        /* IAsyncInfo::get_Status */
        ((HRESULT (WINAPI *)(void *, int *))vslot(info, 7))(info, &st);
        if (st != 0) break;
        if (GetTickCount() - t0 > 5000) { st = -1; break; }
        Sleep(1);
    }
    if (st == 3)
        ((HRESULT (WINAPI *)(void *, HRESULT *))vslot(info, 8))(info, err);
    rel(info);
    return st;
}

/* GetResults of an async operation: slot 10 for the progress variant, 8 for the plain one */
static HRESULT async_result(void *op, int slot, void *out)
{
    return ((HRESULT (WINAPI *)(void *, void *))vslot(op, slot))(op, out);
}

struct rd { HRESULT call; int st; HRESULT err; UINT32 len; char data[64]; };
struct wr { HRESULT call; int st; HRESULT err; UINT32 written; };
struct fl { HRESULT call; int st; HRESULT err; unsigned char ok; };

/* IInputStream::ReadAsync on any object that answers IInputStream */
static void stream_read(void *s, UINT32 count, int opts, struct rd *r)
{
    void *in = NULL, *buf = NULL, *op = NULL, *res = NULL;
    memset(r, 0, sizeof(*r));
    r->st = -9;
    r->call = qi(s, &MY_IID_IInputStream, &in);
    if (FAILED(r->call)) return;
    buf = new_buffer(count, NULL, 0);
    if (!buf) { r->st = -8; rel(in); return; }
    r->call = ((HRESULT (WINAPI *)(void *, void *, UINT32, int, void **))vslot(in, 6))(in, buf, count, opts, &op);
    if (SUCCEEDED(r->call)) {
        r->st = async_wait(op, &r->err);
        if (r->st == 1 && SUCCEEDED(async_result(op, 10, &res)) && res) {
            r->len = buf_len(res);
            buf_bytes(res, r->data, sizeof(r->data));
            rel(res);
        }
        rel(op);
    }
    rel(buf);
    rel(in);
}

/* IOutputStream::WriteAsync on any object that answers IOutputStream */
static void stream_write(void *s, const char *data, UINT32 n, struct wr *w)
{
    void *out = NULL, *buf = NULL, *op = NULL;
    memset(w, 0, sizeof(*w));
    w->st = -9;
    w->call = qi(s, &MY_IID_IOutputStream, &out);
    if (FAILED(w->call)) return;
    buf = new_buffer(n, data, n);
    if (!buf) { w->st = -8; rel(out); return; }
    w->call = ((HRESULT (WINAPI *)(void *, void *, void **))vslot(out, 6))(out, buf, &op);
    if (SUCCEEDED(w->call)) {
        w->st = async_wait(op, &w->err);
        if (w->st == 1) async_result(op, 10, &w->written);
        rel(op);
    }
    rel(buf);
    rel(out);
}

/* IOutputStream::FlushAsync */
static void stream_flush(void *s, struct fl *f)
{
    void *out = NULL, *op = NULL;
    memset(f, 0, sizeof(*f));
    f->ok = 0xEE;
    f->st = -9;
    f->call = qi(s, &MY_IID_IOutputStream, &out);
    if (FAILED(f->call)) return;
    f->call = ((HRESULT (WINAPI *)(void *, void **))vslot(out, 7))(out, &op);
    if (SUCCEEDED(f->call)) {
        f->st = async_wait(op, &f->err);
        if (f->st == 1) async_result(op, 8, &f->ok);
        rel(op);
    }
    rel(out);
}

/* IRandomAccessStream members, vtable slots 6 to 14 as in windows.storage.streams.idl */
static HRESULT ra_size(void *s, ULONGLONG *v) { return ((HRESULT (WINAPI *)(void *, ULONGLONG *))vslot(s, 6))(s, v); }
static HRESULT ra_set_size(void *s, ULONGLONG v) { return ((HRESULT (WINAPI *)(void *, ULONGLONG))vslot(s, 7))(s, v); }
static HRESULT ra_get_in(void *s, ULONGLONG at, void **o) { return ((HRESULT (WINAPI *)(void *, ULONGLONG, void **))vslot(s, 8))(s, at, o); }
static HRESULT ra_get_out(void *s, ULONGLONG at, void **o) { return ((HRESULT (WINAPI *)(void *, ULONGLONG, void **))vslot(s, 9))(s, at, o); }
static HRESULT ra_position(void *s, ULONGLONG *v) { return ((HRESULT (WINAPI *)(void *, ULONGLONG *))vslot(s, 10))(s, v); }
static HRESULT ra_seek(void *s, ULONGLONG at) { return ((HRESULT (WINAPI *)(void *, ULONGLONG))vslot(s, 11))(s, at); }
static HRESULT ra_clone(void *s, void **o) { return ((HRESULT (WINAPI *)(void *, void **))vslot(s, 12))(s, o); }
static HRESULT ra_can_read(void *s, unsigned char *v) { return ((HRESULT (WINAPI *)(void *, unsigned char *))vslot(s, 13))(s, v); }
static HRESULT ra_can_write(void *s, unsigned char *v) { return ((HRESULT (WINAPI *)(void *, unsigned char *))vslot(s, 14))(s, v); }

/* Short text for one read, write or flush result */
static void fmt_read(char *dst, const struct rd *r)
{
    char sh[80];
    if (SUCCEEDED(r->call) && r->st == 1)
        sprintf(dst, "ok %lu \"%s\"", (unsigned long)r->len, show(r->data, r->len, sh));
    else
        sprintf(dst, "hr %08lX st %d err %08lX", (unsigned long)r->call, r->st, (unsigned long)r->err);
}

static void fmt_write(char *dst, const struct wr *w)
{
    if (SUCCEEDED(w->call) && w->st == 1)
        sprintf(dst, "ok wrote %lu", (unsigned long)w->written);
    else
        sprintf(dst, "hr %08lX st %d err %08lX", (unsigned long)w->call, w->st, (unsigned long)w->err);
}

static void fmt_flush(char *dst, const struct fl *f)
{
    if (SUCCEEDED(f->call) && f->st == 1)
        sprintf(dst, "ok result %u", (unsigned)f->ok);
    else
        sprintf(dst, "hr %08lX st %d err %08lX", (unsigned long)f->call, f->st, (unsigned long)f->err);
}

/* A memory IStream holding text, positioned at 0 */
static IStream *mem_stream(const char *text)
{
    IStream *s = NULL;
    ULONG n = (ULONG)strlen(text), w = 0;
    LARGE_INTEGER zero;
    if (!g_create_hglobal || FAILED(g_create_hglobal(NULL, TRUE, &s))) return NULL;
    IStream_Write(s, text, n, &w);
    zero.QuadPart = 0;
    IStream_Seek(s, zero, STREAM_SEEK_SET, NULL);
    return s;
}

/* Text for an IStream::Stat result */
static void fmt_stat(char *dst, IStream *s)
{
    STATSTG st;
    HRESULT hr;
    memset(&st, 0, sizeof(st));
    hr = IStream_Stat(s, &st, STATFLAG_NONAME);
    if (FAILED(hr))
        sprintf(dst, "stat hr %08lX", (unsigned long)hr);
    else
        sprintf(dst, "size %I64u type %lu mode %lX", (unsigned __int64)st.cbSize.QuadPart,
                (unsigned long)st.type, (unsigned long)st.grfMode);
}

/* Reads up to max bytes of an IStream from a fixed place; returns the text */
static void fmt_ms(char *dst, IStream *ms, LONGLONG at, ULONG max)
{
    char raw[80], sh[80];
    ULONG got = 0;
    LARGE_INTEGER li;
    if (max > 63) max = 63;
    li.QuadPart = at;
    IStream_Seek(ms, li, STREAM_SEEK_SET, NULL);
    IStream_Read(ms, raw, max, &got);
    sprintf(dst, "\"%s\" (%lu)", show(raw, got, sh), (unsigned long)got);
}

static HRESULT istream_seek(IStream *s, LONGLONG at, DWORD origin, ULONGLONG *pos)
{
    LARGE_INTEGER li;
    ULARGE_INTEGER np;
    HRESULT hr;
    li.QuadPart = at;
    np.QuadPart = 0;
    hr = IStream_Seek(s, li, origin, &np);
    *pos = np.QuadPart;
    return hr;
}

/* A path in the temp folder: GetTempPathW result, r3_strm_ plus the process id, _, leaf.
   The process id keeps two runs of this test apart. */
static void temp_path(WCHAR *path, const WCHAR *leaf)
{
    WCHAR dir[MAX_PATH], digits[16];
    DWORD pid = GetCurrentProcessId(), n = 0, i;
    GetTempPathW(MAX_PATH, dir);
    wcscpy(path, dir);
    wcscat(path, L"r3_strm_");
    do {
        digits[n++] = (WCHAR)(L'0' + pid % 10);
        pid /= 10;
    } while (pid);
    for (i = 0; i < n; i++) {
        WCHAR one[2];
        one[0] = digits[n - 1 - i];
        one[1] = 0;
        wcscat(path, one);
    }
    wcscat(path, L"_");
    wcscat(path, leaf);
}

static int make_file(const WCHAR *path, const char *data, DWORD n)
{
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD w = 0;
    int ok;
    if (h == INVALID_HANDLE_VALUE) return 0;
    ok = (n == 0) || (WriteFile(h, data, n, &w, NULL) && w == n);
    CloseHandle(h);
    return ok;
}

/* Reads a small file; returns the byte count, or -1 */
static DWORD read_file(const WCHAR *path, char *out, DWORD max)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    DWORD n = 0;
    if (h == INVALID_HANDLE_VALUE) return (DWORD)-1;
    ReadFile(h, out, max, &n, NULL);
    CloseHandle(h);
    return n;
}

/* Runs the IRandomAccessStream side over one object; ms is the IStream under it, or NULL */
static void exercise_ra(const char *tag, void *ra, IStream *ms)
{
    ULONGLONG v = 0, p = 0;
    HRESULT hr;
    unsigned char cr = 0, cw = 0;
    struct rd r;
    struct wr w;
    struct fl f;
    void *c = NULL, *in = NULL, *out = NULL, *cl = NULL;
    char a[120], b[120], d[120], e[120];
    char txt[120];

    strcpy(a, "-");
    strcpy(b, "-");
    strcpy(d, "-");
    strcpy(e, "-");
    strcpy(txt, "-");
    hr = ra_size(ra, &v);
    ra_position(ra, &p);
    ra_can_read(ra, &cr);
    ra_can_write(ra, &cw);
    printf("%s: size %I64u hr %08lX, pos %I64u, canRead %u, canWrite %u\n", tag,
           (unsigned __int64)v, (unsigned long)hr, (unsigned __int64)p, (unsigned)cr, (unsigned)cw);

    stream_read(ra, 3, 0, &r); fmt_read(a, &r);
    stream_read(ra, 10, 0, &r); fmt_read(b, &r);
    stream_read(ra, 4, 0, &r); fmt_read(d, &r);
    printf("%s: read 3 at 0: %s; read 10 at 3: %s; read 4 at end: %s\n", tag, a, b, d);

    hr = ra_seek(ra, 1);
    stream_read(ra, 2, 0, &r); fmt_read(a, &r);
    printf("%s: seek 1 hr %08lX, read 2: %s\n", tag, (unsigned long)hr, a);
    hr = ra_seek(ra, 100);
    stream_read(ra, 2, 0, &r); fmt_read(a, &r);
    printf("%s: seek 100 hr %08lX, read 2: %s\n", tag, (unsigned long)hr, a);

    ra_seek(ra, 2);
    stream_write(ra, "xy", 2, &w); fmt_write(a, &w);
    stream_flush(ra, &f); fmt_flush(b, &f);
    printf("%s: seek 2, write xy: %s; flush: %s\n", tag, a, b);
    if (ms) { fmt_ms(txt, ms, 0, 8); printf("%s: underlying: %s\n", tag, txt); }

    hr = ra_set_size(ra, 4);
    if (ms) fmt_stat(e, ms);
    printf("%s: set size 4 hr %08lX, underlying %s\n", tag, (unsigned long)hr, ms ? e : "-");
    hr = ra_set_size(ra, 6);
    if (ms) fmt_ms(txt, ms, 0, 6);
    printf("%s: set size 6 hr %08lX, underlying %s\n", tag, (unsigned long)hr, ms ? txt : "-");

    hr = ra_clone(ra, &cl);
    if (SUCCEEDED(hr)) {
        ra_position(cl, &v);
        ra_seek(cl, 2);
        stream_read(cl, 2, 0, &r); fmt_read(a, &r);
        ra_position(ra, &p);
        printf("%s: clone hr %08lX, pos %I64u, seek 2 read %s, original pos %I64u\n", tag,
               (unsigned long)hr, (unsigned __int64)v, a, (unsigned __int64)p);
        rel(cl);
    } else {
        printf("%s: clone hr %08lX\n", tag, (unsigned long)hr);
    }

    hr = ra_get_in(ra, 2, &in);
    if (SUCCEEDED(hr)) { stream_read(in, 4, 0, &r); fmt_read(a, &r); rel(in); }
    hr = ra_get_out(ra, 0, &out);
    if (SUCCEEDED(hr)) {
        stream_write(out, "Q", 1, &w); fmt_write(b, &w);
        rel(out);
    }
    if (ms) fmt_ms(txt, ms, 0, 6);
    printf("%s: input at 2 read %s; output at 0 write Q %s; underlying %s\n", tag,
           a, b, ms ? txt : "-");

    hr = qi(ra, &MY_IID_IClosable, &c);
    if (SUCCEEDED(hr)) {
        HRESULT hc = ((HRESULT (WINAPI *)(void *))vslot(c, 6))(c);
        printf("%s: IClosable hr %08lX, Close hr %08lX, ", tag, (unsigned long)hr, (unsigned long)hc);
        rel(c);
    } else {
        printf("%s: IClosable hr %08lX, ", tag, (unsigned long)hr);
    }
    hr = ra_size(ra, &v);
    printf("size after Close hr %08lX\n", (unsigned long)hr);
    if (ms) { fmt_stat(e, ms); printf("%s: underlying after release: %s\n", tag, e); }
}

/* ------------------------------------------------------------------ */

static void test_over_stream(void)
{
    static const char name[] = "CreateRandomAccessStreamOverStream";
    static const struct { const char *label; const GUID *iid; } iids[] = {
        {"IRandomAccessStream", &MY_IID_IRandomAccessStream},
        {"IInputStream", &MY_IID_IInputStream},
        {"IOutputStream", &MY_IID_IOutputStream},
        {"IStream", &MY_IID_IStream},
        {"IUnknown", &MY_IID_IUnknown},
        {"IRandomAccessStreamWithContentType", &MY_IID_IRandomAccessStreamWithContentType},
        {"IBuffer", &MY_IID_IBuffer},
        {"zero GUID", &zero_iid},
    };
    WCHAR path[MAX_PATH];
    IStream *ms, *fs = NULL;
    void *o;
    HRESULT hr;
    size_t i;
    unsigned k;
    struct run r;
    char tag[80], a[120];

    if (skip(name)) { printf("%s: skipped (left out of the group)\n", name); return; }
    if (!g_over) { printf("%s: missing\n", name); return; }

    for (i = 0; i < sizeof(iids) / sizeof(iids[0]); i++) {
        ms = mem_stream("ABCDEFGH");
        o = &sentinel;
        hr = g_over(ms, 0, iids[i].iid, &o);
        printf("%s: riid %s: hr %08lX, ppv %s\n", name, iids[i].label, (unsigned long)hr, ppv_state(o));
        if (i == 0 && SUCCEEDED(hr)) answers(name, o);
        if (SUCCEEDED(hr)) rel(o);
        rel(ms);
    }

    /* every options value: 0 to 255 and 0xFFFFFFFF */
    memset(&r, 0, sizeof(r));
    for (k = 0; k <= 256; k++) {
        unsigned val = (k < 256) ? k : 0xFFFFFFFFu;
        ms = mem_stream("ABCDEFGH");
        o = NULL;
        hr = g_over(ms, (int)val, &MY_IID_IRandomAccessStream, &o);
        if (SUCCEEDED(hr)) rel(o);
        rel(ms);
        run_add(name, "options", &r, val, hr);
    }
    run_flush(name, "options", &r);

    ms = mem_stream("ABCDEFGH");
    o = NULL;
    SetLastError(0xdeadbeef);
    hr = g_over(ms, 0, &zero_iid, &o);
    printf("%s: zero GUID: hr %08lX, GetLastError %08lX\n", name, (unsigned long)hr, (unsigned long)GetLastError());
    if (SUCCEEDED(hr)) rel(o);
    rel(ms);

    /* behaviour with each of the two documented options */
    for (k = 0; k < 2; k++) {
        sprintf(tag, "%s: options %u", name, k);
        ms = mem_stream("ABCDEFGH");
        o = NULL;
        hr = g_over(ms, (int)k, &MY_IID_IRandomAccessStream, &o);
        if (SUCCEEDED(hr)) {
            exercise_ra(tag, o, ms);
            rel(o);
        } else {
            printf("%s: hr %08lX\n", tag, (unsigned long)hr);
        }
        rel(ms);
    }

    /* read-only IStream from a file (STGM_READ) */
    temp_path(path, L"r3_strm_over_ro.bin");
    DeleteFileW(path);
    if (g_shstream_file && make_file(path, "ABCDEFGH", 8)) {
        hr = g_shstream_file(path, 0, 0, FALSE, NULL, &fs);
        if (SUCCEEDED(hr)) {
            o = NULL;
            hr = g_over(fs, 0, &MY_IID_IRandomAccessStream, &o);
            if (SUCCEEDED(hr)) {
                struct rd rx;
                struct wr wx;
                ULONGLONG v = 0;
                unsigned char cw = 0;
                ra_size(o, &v);
                ra_can_write(o, &cw);
                stream_read(o, 4, 0, &rx);
                fmt_read(a, &rx);
                stream_write(o, "x", 1, &wx);
                fmt_write(tag, &wx);
                printf("%s: read-only IStream: size %I64u canWrite %u, read 4 %s, write x %s\n", name,
                       (unsigned __int64)v, (unsigned)cw, a, tag);
                rel(o);
            } else {
                printf("%s: read-only IStream: hr %08lX\n", name, (unsigned long)hr);
            }
            rel(fs);
        } else {
            printf("%s: read-only IStream: SHCreateStreamOnFileEx hr %08lX\n", name, (unsigned long)hr);
        }
    }
    DeleteFileW(path);
}

static void test_stream_over_ra(void)
{
    static const char name[] = "CreateStreamOverRandomAccessStream";
    static const struct { const char *label; const GUID *iid; } iids[] = {
        {"IStream", &MY_IID_IStream},
        {"ISequentialStream", &MY_IID_ISequentialStream},
        {"IUnknown", &MY_IID_IUnknown},
        {"IRandomAccessStream", &MY_IID_IRandomAccessStream},
        {"IInspectable", &MY_IID_IInspectable},
        {"IInputStream", &MY_IID_IInputStream},
        {"zero GUID", &zero_iid},
    };
    WCHAR path[MAX_PATH], ro_path[MAX_PATH];
    IStream *ms = NULL;
    void *ra = NULL, *ra_rw = NULL, *ra_ro = NULL, *buf = NULL, *in_o = NULL, *out_o = NULL, *clos = NULL, *o;
    HRESULT hr;
    size_t i;

    if (skip(name)) { printf("%s: skipped (left out of the group)\n", name); return; }
    if (!g_stream_over) { printf("%s: missing\n", name); return; }

    ms = mem_stream("ABCDEFGH");
    if (g_over) hr = g_over(ms, 0, &MY_IID_IRandomAccessStream, &ra);
    temp_path(path, L"r3_strm_sos_rw.bin");
    temp_path(ro_path, L"r3_strm_sos_ro.bin");
    DeleteFileW(path);
    DeleteFileW(ro_path);
    if (g_on_file && make_file(path, "ABCDEFGH", 8))
        g_on_file(path, 1, &MY_IID_IRandomAccessStream, &ra_rw);
    if (g_on_file && make_file(ro_path, "ABCDEFGH", 8))
        g_on_file(ro_path, 0, &MY_IID_IRandomAccessStream, &ra_ro);
    buf = new_buffer(8, "ABCDEFGH", 8);
    if (ra) {
        ra_get_in(ra, 0, &in_o);
        ra_get_out(ra, 0, &out_o);
        qi(ra, &MY_IID_IClosable, &clos);
    }

    {
        static const char *labels[] = {
            "RA over IStream", "RA over file rw", "RA over file ro",
            "IBuffer", "IStream", "IInputStream", "IOutputStream", "IClosable"
        };
        void *objs[8];
        objs[0] = ra; objs[1] = ra_rw; objs[2] = ra_ro; objs[3] = buf;
        objs[4] = ms; objs[5] = in_o; objs[6] = out_o; objs[7] = clos;
        for (i = 0; i < 8; i++) {
            if (!objs[i]) {
                printf("%s: input %s: no object\n", name, labels[i]);
                continue;
            }
            o = &sentinel;
            hr = g_stream_over(objs[i], &MY_IID_IStream, &o);
            printf("%s: input %s, riid IStream: hr %08lX, ppv %s\n", name, labels[i],
                   (unsigned long)hr, ppv_state(o));
            if (SUCCEEDED(hr)) rel(o);
        }
    }

    if (ra) {
        for (i = 0; i < sizeof(iids) / sizeof(iids[0]); i++) {
            o = &sentinel;
            hr = g_stream_over(ra, iids[i].iid, &o);
            printf("%s: over RA, riid %s: hr %08lX, ppv %s\n", name, iids[i].label,
                   (unsigned long)hr, ppv_state(o));
            if (SUCCEEDED(hr)) {
                if (i == 0) answers(name, o);
                rel(o);
            }
        }

        o = NULL;
        SetLastError(0xdeadbeef);
        hr = g_stream_over(ra, &MY_IID_IBuffer, &o);
        printf("%s: over RA, riid IBuffer: hr %08lX, GetLastError %08lX\n", name,
               (unsigned long)hr, (unsigned long)GetLastError());
        if (SUCCEEDED(hr)) rel(o);

        o = NULL;
        hr = g_stream_over(ra, &MY_IID_IStream, &o);
        if (SUCCEEDED(hr)) {
            IStream *s = (IStream *)o;
            ULARGE_INTEGER ul, u0, u2;
            ULONGLONG np = 0, rv = 0;
            IStream *c = NULL;
            char t[120], x[120];
            const char *tg = "CreateStreamOverRandomAccessStream: RA";

            fmt_stat(x, s);
            printf("%s: start %s\n", tg, x);
            {
                char raw[80], sh[80];
                ULONG got = 0;
                IStream_Read(s, raw, 4, &got);
                sprintf(t, "read 4 %lu \"%s\"", (unsigned long)got, show(raw, got, sh));
                IStream_Read(s, raw, 10, &got);
                sprintf(x, "read 10 %lu \"%s\"", (unsigned long)got, show(raw, got, sh));
                printf("%s: %s; %s\n", tg, t, x);
            }
            hr = istream_seek(s, -1, STREAM_SEEK_SET, &np);
            printf("%s: seek -1 from start hr %08lX, pos %I64u\n", tg, (unsigned long)hr, (unsigned __int64)np);
            hr = istream_seek(s, 0, STREAM_SEEK_END, &np);
            printf("%s: seek 0 from end hr %08lX, pos %I64u\n", tg, (unsigned long)hr, (unsigned __int64)np);
            hr = istream_seek(s, 3, STREAM_SEEK_CUR, &np);
            {
                ULONG wr_n = 0;
                HRESULT hw = IStream_Write(s, "12", 2, &wr_n);
                fmt_stat(x, s);
                printf("%s: seek 3 from current hr %08lX, write 12 hr %08lX wrote %lu, %s\n", tg,
                       (unsigned long)hr, (unsigned long)hw, (unsigned long)wr_n, x);
            }
            u0.QuadPart = 0;
            u2.QuadPart = 2;
            ul.QuadPart = 4;
            hr = IStream_SetSize(s, ul);
            fmt_stat(x, s);
            printf("%s: SetSize 4 hr %08lX, %s\n", tg, (unsigned long)hr, x);
            hr = IStream_Clone(s, &c);
            if (SUCCEEDED(hr)) {
                ULONG got = 0;
                char raw[80], sh[80];
                istream_seek(c, 0, STREAM_SEEK_SET, &np);
                IStream_Read(c, raw, 2, &got);
                printf("%s: Clone hr %08lX, read 2 \"%s\"\n", tg, (unsigned long)hr, show(raw, got, sh));
                rel(c);
            } else {
                printf("%s: Clone hr %08lX\n", tg, (unsigned long)hr);
            }
            printf("%s: Commit hr %08lX, LockRegion hr %08lX, UnlockRegion hr %08lX\n", tg,
                   (unsigned long)IStream_Commit(s, STGC_DEFAULT),
                   (unsigned long)IStream_LockRegion(s, u0, u2, LOCK_EXCLUSIVE),
                   (unsigned long)IStream_UnlockRegion(s, u0, u2, LOCK_EXCLUSIVE));
            istream_seek(s, 0, STREAM_SEEK_SET, &np);
            {
                ULONG wr_n = 0;
                HRESULT hw = IStream_Write(s, "Z", 1, &wr_n);
                hr = ra_size(ra, &rv);
                printf("%s: write Z at 0 hr %08lX wrote %lu; RA size %I64u hr %08lX\n", tg,
                       (unsigned long)hw, (unsigned long)wr_n, (unsigned __int64)rv, (unsigned long)hr);
            }
            if (ms) { fmt_ms(t, ms, 0, 8); printf("%s: underlying %s\n", tg, t); }
            rel(s);
            hr = ra_size(ra, &rv);
            printf("%s: after IStream release RA size %I64u hr %08lX\n", tg, (unsigned __int64)rv, (unsigned long)hr);
        } else {
            printf("CreateStreamOverRandomAccessStream: over RA, riid IStream: hr %08lX\n", (unsigned long)hr);
        }
    }

    if (ra_ro) {
        o = NULL;
        hr = g_stream_over(ra_ro, &MY_IID_IStream, &o);
        if (SUCCEEDED(hr)) {
            IStream *s = (IStream *)o;
            ULONG wr_n = 0, got = 0;
            char raw[80], sh[80], x[120];
            LARGE_INTEGER zero;
            HRESULT hw;
            fmt_stat(x, s);
            hw = IStream_Write(s, "x", 1, &wr_n);
            zero.QuadPart = 0;
            IStream_Seek(s, zero, STREAM_SEEK_SET, NULL);
            IStream_Read(s, raw, 4, &got);
            printf("CreateStreamOverRandomAccessStream: read-only RA: %s; write x hr %08lX; read 4 \"%s\"\n",
                   x, (unsigned long)hw, show(raw, got, sh));
            rel(s);
        } else {
            printf("CreateStreamOverRandomAccessStream: read-only RA: hr %08lX\n", (unsigned long)hr);
        }
    }

    rel(clos);
    rel(out_o);
    rel(in_o);
    rel(buf);
    rel(ra_ro);
    rel(ra_rw);
    rel(ra);
    if (ms) rel(ms);
    DeleteFileW(path);
    DeleteFileW(ro_path);
}

static void test_on_file(void)
{
    static const char name[] = "CreateRandomAccessStreamOnFile";
    static const struct { const char *label; const GUID *iid; } iids[] = {
        {"IRandomAccessStream", &MY_IID_IRandomAccessStream},
        {"IInputStream", &MY_IID_IInputStream},
        {"IStream", &MY_IID_IStream},
        {"IUnknown", &MY_IID_IUnknown},
        {"zero GUID", &zero_iid},
    };
    WCHAR path[MAX_PATH], dirp[MAX_PATH], p[MAX_PATH], longp[600];
    WCHAR rel_missing[] = L"r3_strm_no_such_rel.bin";
    WCHAR empty[] = L"";
    void *o;
    HRESULT hr;
    size_t i, j, len;
    unsigned k;
    struct run r;
    struct rd rd;
    struct wr w;
    struct fl f;
    char buf[80], sh[80], a[120], b[120];
    DWORD got;
    HANDLE h;
    unsigned char cr = 0, cw = 0;
    ULONGLONG v = 0;

    if (skip(name)) { printf("%s: skipped (left out of the group)\n", name); return; }
    if (!g_on_file) { printf("%s: missing\n", name); return; }

    GetTempPathW(MAX_PATH, dirp);
    temp_path(path, L"r3_strm_file.bin");
    DeleteFileW(path);
    if (!make_file(path, "ABCDEFGH", 8)) {
        printf("%s: test file could not be made\n", name);
        return;
    }

    /* every access mode: 0 to 255 and 0xFFFFFFFF */
    memset(&r, 0, sizeof(r));
    for (k = 0; k <= 256; k++) {
        unsigned val = (k < 256) ? k : 0xFFFFFFFFu;
        o = NULL;
        hr = g_on_file(path, val, &MY_IID_IRandomAccessStream, &o);
        if (SUCCEEDED(hr)) { close_obj(o); rel(o); }
        run_add(name, "access mode", &r, val, hr);
    }
    run_flush(name, "access mode", &r);

    for (i = 0; i < sizeof(iids) / sizeof(iids[0]); i++) {
        o = &sentinel;
        hr = g_on_file(path, 0, iids[i].iid, &o);
        printf("%s: riid %s, mode 0: hr %08lX, ppv %s\n", name, iids[i].label,
               (unsigned long)hr, ppv_state(o));
        if (SUCCEEDED(hr)) {
            if (i == 0) answers(name, o);
            close_obj(o);
            rel(o);
        }
    }

    /* paths that fail */
    {
        struct { const char *label; const WCHAR *p; } cases[5];
        cases[0].label = "empty"; cases[0].p = empty;
        cases[1].label = "relative missing"; cases[1].p = rel_missing;
        cases[2].label = "temp folder"; cases[2].p = dirp;
        wcscpy(p, dirp);
        wcscat(p, L"r3_strm_no_such_dir\\x.bin");
        cases[3].label = "missing folder"; cases[3].p = p;
        wcscpy(longp, dirp);
        len = wcslen(longp);
        for (j = 0; j < 300; j++) longp[len + j] = L'a';
        longp[len + 300] = 0;
        wcscat(longp, L".bin");
        cases[4].label = "over MAX_PATH"; cases[4].p = longp;
        for (i = 0; i < 5; i++) {
            o = &sentinel;
            SetLastError(0xdeadbeef);
            hr = g_on_file(cases[i].p, 0, &MY_IID_IRandomAccessStream, &o);
            printf("%s: path %s: hr %08lX, ppv %s, GetLastError %08lX\n", name, cases[i].label,
                   (unsigned long)hr, ppv_state(o), (unsigned long)GetLastError());
            if (SUCCEEDED(hr)) { close_obj(o); rel(o); }
        }
    }

    /* a file another handle holds open exclusively */
    h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        o = &sentinel;
        hr = g_on_file(path, 0, &MY_IID_IRandomAccessStream, &o);
        printf("%s: held exclusively, mode 0: hr %08lX, ppv %s\n", name, (unsigned long)hr, ppv_state(o));
        if (SUCCEEDED(hr)) { close_obj(o); rel(o); }
        o = &sentinel;
        hr = g_on_file(path, 1, &MY_IID_IRandomAccessStream, &o);
        printf("%s: held exclusively, mode 1: hr %08lX, ppv %s\n", name, (unsigned long)hr, ppv_state(o));
        if (SUCCEEDED(hr)) { close_obj(o); rel(o); }
        CloseHandle(h);
    }

    /* read-only access */
    if (make_file(path, "ABCDEFGH", 8)) {
        o = NULL;
        hr = g_on_file(path, 0, &MY_IID_IRandomAccessStream, &o);
        if (SUCCEEDED(hr)) {
            ra_size(o, &v);
            ra_can_read(o, &cr);
            ra_can_write(o, &cw);
            stream_read(o, 8, 0, &rd); fmt_read(a, &rd);
            stream_write(o, "xy", 2, &w); fmt_write(b, &w);
            printf("%s: mode 0: size %I64u, canRead %u, canWrite %u, read 8 %s, write xy %s\n", name,
                   (unsigned __int64)v, (unsigned)cr, (unsigned)cw, a, b);
            close_obj(o);
            rel(o);
        } else {
            printf("%s: mode 0 open: hr %08lX\n", name, (unsigned long)hr);
        }
    }

    /* read-write access, then the bytes on disk */
    if (make_file(path, "ABCDEFGH", 8)) {
        o = NULL;
        hr = g_on_file(path, 1, &MY_IID_IRandomAccessStream, &o);
        if (SUCCEEDED(hr)) {
            exercise_ra("CreateRandomAccessStreamOnFile: mode 1", o, NULL);
            close_obj(o);
            rel(o);
        } else {
            printf("%s: mode 1 open: hr %08lX\n", name, (unsigned long)hr);
        }
        got = read_file(path, buf, sizeof(buf));
        printf("%s: mode 1: file after use %lu \"%s\"\n", name, (unsigned long)got, show(buf, got, sh));
    }

    /* empty file */
    if (make_file(path, NULL, 0)) {
        o = NULL;
        hr = g_on_file(path, 0, &MY_IID_IRandomAccessStream, &o);
        if (SUCCEEDED(hr)) {
            ra_size(o, &v);
            stream_read(o, 4, 0, &rd); fmt_read(a, &rd);
            printf("%s: empty file: size %I64u, read 4 %s\n", name, (unsigned __int64)v, a);
            close_obj(o);
            rel(o);
        } else {
            printf("%s: empty file: hr %08lX\n", name, (unsigned long)hr);
        }
    }

    printf("%s: delete test file after release: %s\n", name, DeleteFileW(path) ? "ok" : "failed");
}

int main(void)
{
    HMODULE shcore, combase, ole32, shlwapi;

    setvbuf(stdout, NULL, _IONBF, 0);

    shcore = LoadLibraryA("shcore.dll");
    combase = LoadLibraryA("combase.dll");
    ole32 = LoadLibraryA("ole32.dll");
    shlwapi = LoadLibraryA("shlwapi.dll");

    if (shcore) {
        g_over = (fn_over_stream)GetProcAddress(shcore, "CreateRandomAccessStreamOverStream");
        g_stream_over = (fn_stream_over_ra)GetProcAddress(shcore, "CreateStreamOverRandomAccessStream");
        g_on_file = (fn_on_file)GetProcAddress(shcore, "CreateRandomAccessStreamOnFile");
    }
    if (combase) {
        g_ro_initialize = (fn_ro_initialize)GetProcAddress(combase, "RoInitialize");
        g_ro_uninitialize = (fn_ro_uninitialize)GetProcAddress(combase, "RoUninitialize");
        g_ro_get_factory = (fn_ro_get_factory)GetProcAddress(combase, "RoGetActivationFactory");
        g_create_string = (fn_create_string)GetProcAddress(combase, "WindowsCreateString");
        g_delete_string = (fn_delete_string)GetProcAddress(combase, "WindowsDeleteString");
    }
    if (ole32) g_create_hglobal = (fn_create_hglobal)GetProcAddress(ole32, "CreateStreamOnHGlobal");
    if (shlwapi) g_shstream_file = (fn_shstream_file)GetProcAddress(shlwapi, "SHCreateStreamOnFileEx");

    if (g_ro_initialize) g_ro_initialize(1);

    test_over_stream();
    test_stream_over_ra();
    test_on_file();

    if (g_ro_uninitialize) g_ro_uninitialize();
    return 0;
}
