/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* An IStream over a random access stream that the program made itself: what the wrapper asks it, and Stat. */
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

static void stat_line(IStream *s, const char *what, DWORD flag)
{
    STATSTG st;
    HRESULT hr;

    memset(&st, 0xcc, sizeof(st));
    hr = IStream_Stat(s, &st, flag);
    printf("%s flag %lu: %08lx", what, flag, hr);
    if (SUCCEEDED(hr))
    {
        printf(" type %lu size %lu mode %08lx name ", st.type, st.cbSize.LowPart, st.grfMode);
        if (!st.pwcsName) printf("none");
        else { printf("\"%ls\"", st.pwcsName); CoTaskMemFree(st.pwcsName); }
    }
    printf("\n");
}

int main(void)
{
    HRESULT (WINAPI *over)(void *, const GUID *, void **) =
        (void *)GetProcAddress(LoadLibraryA("shcore.dll"), "CreateStreamOverRandomAccessStream");
    struct ras r = { vtbl, 1, 0, 100, 0 };
    IStream *s = NULL, *copy = NULL;
    ULARGE_INTEGER pos;
    LARGE_INTEGER move;
    HRESULT hr;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    hr = over(&r, &MY_STREAM, (void **)&s);
    printf("over: %08lx %s\n", hr, s ? "stream" : "none");
    if (!s) return 0;
    stat_line(s, "read only", STATFLAG_NONAME);
    stat_line(s, "read only", STATFLAG_DEFAULT);
    r.can_write = 1;
    stat_line(s, "writable", STATFLAG_NONAME);
    stat_line(s, "writable", STATFLAG_DEFAULT);
    move.QuadPart = -10;
    hr = IStream_Seek(s, move, STREAM_SEEK_END, &pos);
    printf("seek: %08lx %lu own %lu\n", hr, pos.LowPart, (DWORD)r.pos);
    hr = IStream_Clone(s, &copy);
    printf("clone: %08lx\n", hr);
    return 0;
}
