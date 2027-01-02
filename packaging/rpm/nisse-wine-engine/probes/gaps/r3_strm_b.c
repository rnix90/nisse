/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Checks the file and stream bridges of shcore: file modes, sharing, read-only files, long paths,
   write-only streams, stat flags of the wrapper, and calls from a thread without COM. */

#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <objidl.h>
#include <windows.storage.streams.h>

/* IID of windows.storage.streams.idl */
DEFINE_GUID(MY_IID_IRandomAccessStream, 0x905a0fe1, 0xbc53, 0x11df, 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda);
DEFINE_GUID(MY_IID_IStream, 0x0000000c, 0x0000, 0x0000, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

typedef HRESULT (WINAPI *fn_on_file)(const WCHAR *, DWORD, const GUID *, void **);
typedef HRESULT (WINAPI *fn_over_stream)(IStream *, int, const GUID *, void **);
typedef HRESULT (WINAPI *fn_stream_over_ra)(IUnknown *, const GUID *, void **);
typedef HRESULT (WINAPI *fn_shstream_file)(const WCHAR *, DWORD, DWORD, BOOL, IStream *, IStream **);
typedef HRESULT (WINAPI *fn_ro_initialize)(int);
typedef void (WINAPI *fn_ro_uninitialize)(void);
typedef void (WINAPI *fn_task_free)(void *);

static fn_on_file g_on_file;
static fn_over_stream g_over;
static fn_stream_over_ra g_stream_over;
static fn_shstream_file g_shstream_file;
static fn_ro_initialize g_ro_initialize;
static fn_ro_uninitialize g_ro_uninitialize;
static fn_task_free g_task_free;

static WCHAR thread_path[1024];
static HRESULT thread_hr;

/* Method number i of a COM object, from its vtable */
static void *vslot(void *obj, int i)
{
    return (*(void ***)obj)[i];
}

/* IUnknown::Release */
static ULONG rel(void *obj)
{
    if (!obj) return 0;
    return ((ULONG (WINAPI *)(void *))vslot(obj, 2))(obj);
}

/* IRandomAccessStream::get_CanWrite */
static HRESULT ra_can_write(void *ra, unsigned char *v)
{
    return ((HRESULT (WINAPI *)(void *, unsigned char *))vslot(ra, 14))(ra, v);
}

/* Path in the temp folder: GetTempPathW result, r3_strm_b_ plus the process id, _, leaf */
static void make_path(WCHAR *path, const WCHAR *leaf)
{
    WCHAR digits[16];
    DWORD pid = GetCurrentProcessId(), n = 0, i;

    GetTempPathW(MAX_PATH, path);
    wcscat(path, L"r3_strm_b_");
    do {
        digits[n++] = (WCHAR)(L'0' + pid % 10);
        pid /= 10;
    } while (pid);
    for (i = n; i > 0; i--) {
        WCHAR one[2];
        one[0] = digits[i - 1];
        one[1] = 0;
        wcscat(path, one);
    }
    wcscat(path, L"_");
    wcscat(path, leaf);
}

/* Creates a file with n bytes of data; returns 1 on success */
static int put_file(const WCHAR *path, const char *data, DWORD n)
{
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD w = 0;
    int ok;

    if (h == INVALID_HANDLE_VALUE) return 0;
    ok = WriteFile(h, data, n, &w, NULL) && w == n;
    CloseHandle(h);
    return ok;
}

/* Text of the first 8 bytes of a file, printable bytes as they are */
static void file_text(const WCHAR *path, char *dst)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    char raw[8];
    DWORD got = 0, i;

    if (h == INVALID_HANDLE_VALUE) {
        strcpy(dst, "open failed");
        return;
    }
    ReadFile(h, raw, sizeof(raw), &got, NULL);
    CloseHandle(h);
    for (i = 0; i < got; i++)
        dst[i] = (raw[i] >= 32 && raw[i] < 127) ? raw[i] : '.';
    dst[got] = 0;
}

/* CreateRandomAccessStreamOnFile with a mode; canWrite, then a one-byte write through an IStream */
static void mode_case(const WCHAR *path, DWORD mode)
{
    void *ra = NULL;
    unsigned char cw = 9;
    IStream *w = NULL;
    HRESULT hr, hr_w;
    ULONG n = 0;
    char txt[64];

    put_file(path, "ABCDEFGH", 8);
    hr = g_on_file(path, mode, &MY_IID_IRandomAccessStream, &ra);
    if (FAILED(hr)) {
        printf("file mode %08lX: hr %08lX\n", (unsigned long)mode, (unsigned long)hr);
        return;
    }
    ra_can_write(ra, &cw);
    hr = g_stream_over((IUnknown *)ra, &MY_IID_IStream, (void **)&w);
    rel(ra);
    if (FAILED(hr)) {
        printf("file mode %08lX: stream wrap hr %08lX\n", (unsigned long)mode, (unsigned long)hr);
        return;
    }
    hr_w = IStream_Write(w, "x", 1, &n);
    IStream_Release(w);
    file_text(path, txt);
    printf("file mode %08lX: canWrite %u, write x hr %08lX wrote %lu, file \"%s\"\n", (unsigned long)mode,
           (unsigned)cw, (unsigned long)hr_w, (unsigned long)n, txt);
}

/* A second handle open on the file while the stream is opened with mode 0 and mode 1 */
static void share_case(const WCHAR *path, const char *label, DWORD hold_access, DWORD hold_share)
{
    HANDLE h;
    DWORD mode;

    put_file(path, "ABCDEFGH", 8);
    h = CreateFileW(path, hold_access, hold_share, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        printf("share %s: holder failed, error %lu\n", label, (unsigned long)GetLastError());
        return;
    }
    for (mode = 0; mode <= 1; mode++) {
        void *ra = NULL;
        HRESULT hr = g_on_file(path, mode, &MY_IID_IRandomAccessStream, &ra);
        printf("share %s: mode %lu hr %08lX\n", label, (unsigned long)mode, (unsigned long)hr);
        rel(ra);
    }
    CloseHandle(h);
}

/* A read-only file: mode 0 and mode 1 */
static void readonly_case(const WCHAR *path)
{
    DWORD mode;

    put_file(path, "ABCDEFGH", 8);
    SetFileAttributesW(path, FILE_ATTRIBUTE_READONLY);
    for (mode = 0; mode <= 1; mode++) {
        void *ra = NULL;
        HRESULT hr = g_on_file(path, mode, &MY_IID_IRandomAccessStream, &ra);
        printf("read-only attribute file mode %lu: hr %08lX\n", (unsigned long)mode, (unsigned long)hr);
        rel(ra);
    }
    SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(path);
}

/* A file whose path has the given length, made in a folder of its own; full=1 adds the \\?\ prefix */
static void long_case(const WCHAR *root, DWORD total, BOOL prefixed)
{
    WCHAR dir[1024], sub[1024], path[1024], full[1024];
    size_t k, len_sub, namelen, i;
    DWORD mode;

    wcscpy(dir, root);
    CreateDirectoryW(dir, NULL);
    wcscpy(sub, dir);
    wcscat(sub, L"\\");
    k = wcslen(sub);
    for (i = 0; i < 100; i++) sub[k + i] = L'q';
    sub[k + 100] = 0;
    CreateDirectoryW(sub, NULL);

    len_sub = wcslen(sub);
    namelen = total - len_sub - 1;
    wcscpy(path, sub);
    wcscat(path, L"\\");
    k = wcslen(path);
    for (i = 0; i < namelen - 4; i++) path[k + i] = L'n';
    path[k + namelen - 4] = 0;
    wcscat(path, L".bin");

    wcscpy(full, L"\\\\?\\");
    wcscat(full, path);
    if (!put_file(full, "ABCDEFGH", 8)) {
        printf("long path %lu: create failed\n", (unsigned long)total);
    } else {
        const WCHAR *use = prefixed ? full : path;
        for (mode = 0; mode <= 1; mode++) {
            void *ra = NULL;
            HRESULT hr = g_on_file(use, mode, &MY_IID_IRandomAccessStream, &ra);
            printf("long path %lu %s (length %lu): mode %lu hr %08lX\n", (unsigned long)total,
                   prefixed ? "prefixed" : "plain", (unsigned long)wcslen(use), (unsigned long)mode,
                   (unsigned long)hr);
            rel(ra);
        }
        DeleteFileW(full);
    }
    RemoveDirectoryW(sub);
    RemoveDirectoryW(dir);
}

/* CreateRandomAccessStreamOverStream on a stream opened with grf; canWrite, then a write */
static void over_stream_case(const WCHAR *path, DWORD grf, const char *label)
{
    IStream *s = NULL, *w = NULL;
    void *ra = NULL;
    unsigned char cw = 9;
    HRESULT hr, hr_w;
    ULONG n = 0;

    put_file(path, "ABCDEFGH", 8);
    hr = g_shstream_file(path, grf, 0, FALSE, NULL, &s);
    if (FAILED(hr)) {
        printf("over stream %s: SHCreateStreamOnFileEx hr %08lX\n", label, (unsigned long)hr);
        return;
    }
    hr = g_over(s, 0, &MY_IID_IRandomAccessStream, &ra);
    if (FAILED(hr)) {
        printf("over stream %s: hr %08lX\n", label, (unsigned long)hr);
        IStream_Release(s);
        return;
    }
    ra_can_write(ra, &cw);
    hr = g_stream_over((IUnknown *)ra, &MY_IID_IStream, (void **)&w);
    rel(ra);
    if (SUCCEEDED(hr)) {
        hr_w = IStream_Write(w, "x", 1, &n);
        printf("over stream %s: canWrite %u, write x hr %08lX wrote %lu\n", label, (unsigned)cw,
               (unsigned long)hr_w, (unsigned long)n);
        IStream_Release(w);
    } else {
        printf("over stream %s: canWrite %u, wrap hr %08lX\n", label, (unsigned)cw, (unsigned long)hr);
    }
    IStream_Release(s);
}

/* Stat of the IStream wrapper around a random access stream: flags give the size, grfMode and name presence */
static void stat_case(const WCHAR *path, DWORD mode, const char *label)
{
    void *ra = NULL;
    IStream *w = NULL;
    STATSTG st;
    HRESULT hr;

    put_file(path, "ABCDEFGH", 8);
    hr = g_on_file(path, mode, &MY_IID_IRandomAccessStream, &ra);
    if (FAILED(hr)) {
        printf("stat %s: open hr %08lX\n", label, (unsigned long)hr);
        return;
    }
    hr = g_stream_over((IUnknown *)ra, &MY_IID_IStream, (void **)&w);
    rel(ra);
    if (FAILED(hr)) {
        printf("stat %s: wrap hr %08lX\n", label, (unsigned long)hr);
        return;
    }
    memset(&st, 0, sizeof(st));
    hr = IStream_Stat(w, &st, STATFLAG_NONAME);
    if (SUCCEEDED(hr))
        printf("stat %s NONAME: hr %08lX size %lu type %lu grfMode %08lX\n", label, (unsigned long)hr,
               (unsigned long)st.cbSize.QuadPart, (unsigned long)st.type, (unsigned long)st.grfMode);
    else
        printf("stat %s NONAME: hr %08lX\n", label, (unsigned long)hr);

    memset(&st, 0, sizeof(st));
    hr = IStream_Stat(w, &st, STATFLAG_DEFAULT);
    printf("stat %s DEFAULT: hr %08lX name %s\n", label, (unsigned long)hr, st.pwcsName ? "set" : "null");
    if (st.pwcsName && g_task_free) g_task_free(st.pwcsName);
    IStream_Release(w);
}

/* Thread body: no CoInitialize on this thread, so the call is made without COM */
static DWORD WINAPI no_com_thread(void *arg)
{
    IStream *s = NULL;
    void *ra = NULL;
    HRESULT hr;

    (void)arg;
    hr = g_shstream_file(thread_path, 0, 0, FALSE, NULL, &s);
    if (SUCCEEDED(hr)) {
        hr = g_over(s, 0, &MY_IID_IRandomAccessStream, &ra);
        IStream_Release(s);
        if (SUCCEEDED(hr)) rel(ra);
    }
    thread_hr = hr;
    return 0;
}

static void test_no_com_thread(void)
{
    HANDLE t;

    make_path(thread_path, L"nocom.bin");
    put_file(thread_path, "ABCDEFGH", 8);
    t = CreateThread(NULL, 0, no_com_thread, NULL, 0, NULL);
    if (!t) {
        printf("no COM thread: CreateThread failed\n");
    } else {
        WaitForSingleObject(t, INFINITE);
        CloseHandle(t);
        printf("no COM thread: CreateRandomAccessStreamOverStream hr %08lX\n", (unsigned long)thread_hr);
    }
    DeleteFileW(thread_path);
}

int main(void)
{
    HMODULE shcore = LoadLibraryA("shcore.dll");
    HMODULE shlwapi = LoadLibraryA("shlwapi.dll");
    HMODULE combase = LoadLibraryA("combase.dll");
    HMODULE ole32 = LoadLibraryA("ole32.dll");
    WCHAR path[1024];
    DWORD mode;

    if (shcore) {
        g_on_file = (fn_on_file)GetProcAddress(shcore, "CreateRandomAccessStreamOnFile");
        g_over = (fn_over_stream)GetProcAddress(shcore, "CreateRandomAccessStreamOverStream");
        g_stream_over = (fn_stream_over_ra)GetProcAddress(shcore, "CreateStreamOverRandomAccessStream");
    }
    if (shlwapi) g_shstream_file = (fn_shstream_file)GetProcAddress(shlwapi, "SHCreateStreamOnFileEx");
    if (combase) {
        g_ro_initialize = (fn_ro_initialize)GetProcAddress(combase, "RoInitialize");
        g_ro_uninitialize = (fn_ro_uninitialize)GetProcAddress(combase, "RoUninitialize");
    }
    if (!g_on_file || !g_over || !g_stream_over || !g_shstream_file) {
        printf("missing exports\n");
        return 1;
    }
    if (ole32) g_task_free = (fn_task_free)GetProcAddress(ole32, "CoTaskMemFree");
    if (g_ro_initialize) g_ro_initialize(1);

    for (mode = 0; mode <= 3; mode++) {
        make_path(path, L"modes.bin");
        mode_case(path, mode);
    }
    make_path(path, L"modes.bin");
    mode_case(path, 0x80000000);
    mode_case(path, 0xFFFFFFFF);
    DeleteFileW(path);

    make_path(path, L"share.bin");
    share_case(path, "A holder RW share RW", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE);
    share_case(path, "B holder RW share R", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ);
    share_case(path, "C holder R share R", GENERIC_READ, FILE_SHARE_READ);
    share_case(path, "D holder R share RW", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE);
    DeleteFileW(path);

    make_path(path, L"readonly.bin");
    readonly_case(path);

    make_path(path, L"long");
    long_case(path, 259, FALSE);
    long_case(path, 260, FALSE);
    long_case(path, 300, FALSE);
    long_case(path, 300, TRUE);

    make_path(path, L"wo.bin");
    over_stream_case(path, 0, "STGM_READ");
    over_stream_case(path, 1, "STGM_WRITE");
    over_stream_case(path, 2, "STGM_READWRITE");
    DeleteFileW(path);

    make_path(path, L"stat.bin");
    stat_case(path, 1, "RW");
    stat_case(path, 0, "RO");
    DeleteFileW(path);

    test_no_com_thread();

    if (g_ro_uninitialize) g_ro_uninitialize();
    return 0;
}
