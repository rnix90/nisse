/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* An IStream over a random access stream that the program made itself: the wrapper keeps its own position,
   and moves the program's stream only when it reads or writes. */
#include <stdio.h>
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <objidl.h>

DEFINE_GUID(MY_RAS, 0x905a0fe1, 0xbc53, 0x11df, 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda);
DEFINE_GUID(MY_UNK, 0, 0, 0, 0xc0, 0, 0, 0, 0, 0, 0, 0x46);
DEFINE_GUID(MY_STREAM, 0x0000000c, 0, 0, 0xc0, 0, 0, 0, 0, 0, 0, 0x46);

struct ras { void **vtbl; LONG ref; UINT64 pos; UINT64 size; BYTE can_write; };

static HRESULT WINAPI qi(struct ras *r, const GUID *iid, void **out)
{
    if (IsEqualGUID(iid, &MY_UNK) || IsEqualGUID(iid, &MY_RAS)) { *out = r; r->ref++; return S_OK; }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI addref(struct ras *r) { return ++r->ref; }
static ULONG WINAPI release(struct ras *r) { return --r->ref; }
static HRESULT WINAPI notimpl2(struct ras *r, void *a, void *b) { return E_NOTIMPL; }
static HRESULT WINAPI notimpl1(struct ras *r, void *a) { return E_NOTIMPL; }
static HRESULT WINAPI get_size(struct ras *r, UINT64 *v) { *v = r->size; return S_OK; }
static HRESULT WINAPI put_size(struct ras *r, UINT64 v) { r->size = v; return S_OK; }
static HRESULT WINAPI at(struct ras *r, UINT64 p, void **out) { *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI get_pos(struct ras *r, UINT64 *v) { *v = r->pos; return S_OK; }
static HRESULT WINAPI seek(struct ras *r, UINT64 v) { r->pos = v; return S_OK; }
static HRESULT WINAPI clone(struct ras *r, void **out) { *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI can_read(struct ras *r, BYTE *v) { *v = 1; return S_OK; }
static HRESULT WINAPI can_write(struct ras *r, BYTE *v) { *v = r->can_write; return S_OK; }

static void *vtbl[] = { qi, addref, release, notimpl2, notimpl1, notimpl1, get_size, put_size, at, at,
                        get_pos, seek, clone, can_read, can_write };


static void where(const char *what, IStream *s, struct ras *r, LONGLONG by, DWORD origin)
{
    ULARGE_INTEGER pos;
    LARGE_INTEGER move;
    HRESULT hr;

    pos.QuadPart = 777;
    move.QuadPart = by;
    hr = IStream_Seek(s, move, origin, &pos);
    printf("%s: %08lx at %lu, own stream at %lu\n", what, hr, pos.LowPart, (DWORD)r->pos);
}

int main(void)
{
    HRESULT (WINAPI *over)(void *, const GUID *, void **) =
        (void *)GetProcAddress(LoadLibraryA("shcore.dll"), "CreateStreamOverRandomAccessStream");
    struct ras r = { vtbl, 1, 7, 100, 1 };
    IStream *s = NULL, *copy = NULL;
    ULARGE_INTEGER size;
    BYTE buf[8] = {0};
    ULONG n;
    HRESULT hr;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    hr = over(&r, &MY_STREAM, (void **)&s);
    printf("over: %08lx\n", hr);
    if (!s) return 0;
    where("new", s, &r, 0, STREAM_SEEK_CUR);
    where("set 5", s, &r, 5, STREAM_SEEK_SET);
    where("5 on", s, &r, 5, STREAM_SEEK_CUR);
    where("10 before the end", s, &r, -10, STREAM_SEEK_END);
    where("before the start", s, &r, -200, STREAM_SEEK_CUR);
    where("afterwards", s, &r, 0, STREAM_SEEK_CUR);
    n = 777;
    hr = IStream_Read(s, buf, 0, &n);
    printf("read 0: %08lx %lu, own stream at %lu\n", hr, n, (DWORD)r.pos);
    hr = IStream_Read(s, buf, 4, &n);
    printf("read 4: %08lx, own stream at %lu\n", hr, (DWORD)r.pos);
    r.pos = 50;
    where("own stream moved", s, &r, 0, STREAM_SEEK_CUR);
    hr = IStream_Write(s, buf, 4, &n);
    printf("write 4: %08lx, own stream at %lu\n", hr, (DWORD)r.pos);
    size.QuadPart = 20;
    hr = IStream_SetSize(s, size);
    printf("size 20: %08lx %lu\n", hr, (DWORD)r.size);
    where("smaller now", s, &r, 0, STREAM_SEEK_CUR);
    hr = IStream_Commit(s, 0);
    printf("commit: %08lx\n", hr);
    hr = IStream_Clone(s, &copy);
    printf("clone: %08lx %s\n", hr, copy ? "stream" : "none");
    printf("released: %lu\n", IStream_Release(s));
    printf("own references: %ld\n", r.ref);
    return 0;
}
