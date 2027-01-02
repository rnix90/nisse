/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests urlmon URI and media type functions and shlwapi StrChrNW/StrChrNIW. */

#define _WIN32_WINNT 0x0600
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <urlmon.h>
#include <stdio.h>
#include <string.h>

typedef HRESULT (WINAPI *create_uri_mb_t)(LPCSTR, DWORD, DWORD, DWORD, DWORD_PTR, IUri **);
typedef HRESULT (WINAPI *register_media_t)(LPBC, UINT, LPCSTR *, CLSID *, DWORD);
typedef HRESULT (WINAPI *find_media_t)(LPBC, LPCSTR, CLSID *, DWORD);
typedef WCHAR *(WINAPI *strchr_n_t)(const WCHAR *, WCHAR, UINT);

/* Test CLSIDs: invented values, only used inside the bind context. */
static const CLSID clsid_a = {0x6b1a2f30, 0x0c4e, 0x4d2a, {0x9e, 0x11, 0x47, 0x61, 0x70, 0x21, 0x33, 0x01}};
static const CLSID clsid_b = {0x6b1a2f31, 0x0c4e, 0x4d2a, {0x9e, 0x11, 0x47, 0x61, 0x70, 0x21, 0x33, 0x02}};
static const CLSID clsid_c = {0x6b1a2f32, 0x0c4e, 0x4d2a, {0x9e, 0x11, 0x47, 0x61, 0x70, 0x21, 0x33, 0x03}};

static char sentinel_buf[16];

/* Names the HRESULTs the documentation mentions, else the hex code. */
static void hr_text(HRESULT hr, char *b)
{
    if (hr == S_OK) strcpy(b, "S_OK");
    else if (hr == E_INVALIDARG) strcpy(b, "E_INVALIDARG");
    else if (hr == E_OUTOFMEMORY) strcpy(b, "E_OUTOFMEMORY");
    else if (hr == E_POINTER) strcpy(b, "E_POINTER");
    else sprintf(b, "0x%08lX", (unsigned long)hr);
}

/* Says whether an output pointer is still the sentinel, NULL or set. */
static void ptr_state(const void *before, const void *after, char *b)
{
    if (after == before) strcpy(b, "unchanged");
    else if (after == NULL) strcpy(b, "NULL");
    else strcpy(b, "set");
}

/* Copies an absolute URI as printable ASCII, or says why it failed. */
static void uri_text(IUri *u, char *buf, size_t n)
{
    BSTR s = NULL;
    HRESULT hr = u->lpVtbl->GetAbsoluteUri(u, &s);
    if (FAILED(hr)) {
        char hb[32];
        hr_text(hr, hb);
        sprintf(buf, "GetAbsoluteUri %s", hb);
        return;
    }
    size_t i, o = 0, len = SysStringLen(s);
    for (i = 0; i < len && o + 8 < n; i++) {
        WCHAR c = s[i];
        if (c >= 32 && c < 127) buf[o++] = (char)c;
        else o += sprintf(buf + o, "<%04X>", (unsigned)c);
    }
    buf[o] = 0;
    SysFreeString(s);
}

static void uri_call(create_uri_mb_t f, const char *label, LPCSTR in,
                     DWORD enc, DWORD cp, DWORD cf, DWORD_PTR res)
{
    IUri *sentinel = (IUri *)(void *)sentinel_buf;
    IUri *u = sentinel;
    char hb[32], st[16], tb[512];
    HRESULT hr = f(in, enc, cp, cf, res, &u);
    hr_text(hr, hb);
    ptr_state(sentinel, u, st);
    if (SUCCEEDED(hr) && u && u != sentinel) {
        uri_text(u, tb, sizeof(tb));
        u->lpVtbl->Release(u);
        printf("CreateUriFromMultiByteString: %s: %s, out %s, uri %s\n", label, hb, st, tb);
    } else {
        printf("CreateUriFromMultiByteString: %s: %s, out %s\n", label, hb, st);
    }
}

static void test_create_uri(create_uri_mb_t f)
{
    static const char in_basic[] = "http://www.example.com/path/file.htm?x=1#top";
    static const char in_min[] = "http://example.com";
    static const char in_space[] = "http://example.com/a b";
    static const char in_nonascii[] = "http://h\xe9st/p\xe9th?q\xe9=1#f\xe9";
    static const char in_host[] = "http://\xe9.example.com/";
    static const char in_bad[] = "http://[";
    IUri *u = NULL;
    HRESULT hr;
    char hb[32];
    DWORD v;
    int s_ok = 0, inv = 0, other = 0;

    uri_call(f, "basic cp1252 default flags", in_basic, 0x1, 1252, 0, 0);
    uri_call(f, "minimal", in_min, 0x1, 1252, 0, 0);
    uri_call(f, "space in path", in_space, 0x1, 1252, 0, 0);
    uri_call(f, "non-ASCII path, UTF-8 flag", in_nonascii, 0x1, 1252, 0, 0);
    uri_call(f, "non-ASCII path, codepage flag", in_nonascii, 0x2, 1252, 0, 0);
    uri_call(f, "non-ASCII host, RFC flags", in_host, 0x25, 1252, 0, 0);
    uri_call(f, "broken URL", in_bad, 0x1, 1252, 0, 0);
    uri_call(f, "reserved 1", in_basic, 0x1, 1252, 0, 1);
    uri_call(f, "conflicting user info flags 0x3", in_nonascii, 0x3, 1252, 0, 0);
    uri_call(f, "conflicting host flags 0x18", in_host, 0x18, 1252, 0, 0);

    hr = f(in_basic, 0x1, 1252, 0, 0, NULL);
    hr_text(hr, hb);
    printf("CreateUriFromMultiByteString: NULL output pointer: %s\n", hb);

    {
        static const DWORD cps[] = {0, 1, 932, 65001, 12345};
        size_t i;
        for (i = 0; i < sizeof(cps) / sizeof(cps[0]); i++) {
            char label[64];
            sprintf(label, "codepage %lu with CP flag", (unsigned long)cps[i]);
            uri_call(f, label, in_nonascii, 0x2, cps[i], 0, 0);
        }
    }

    /* Every value of dwEncodingFlags: print the unusual answers and the counts. */
    for (v = 0; v <= 0x7F; v++) {
        u = NULL;
        hr = f(in_nonascii, v, 1252, 0, 0, &u);
        if (hr == S_OK) {
            s_ok++;
            if (u) u->lpVtbl->Release(u);
        } else if (hr == E_INVALIDARG) {
            inv++;
        } else {
            other++;
            hr_text(hr, hb);
            printf("CreateUriFromMultiByteString: flags loop value 0x%02lX: %s\n", (unsigned long)v, hb);
        }
    }
    printf("CreateUriFromMultiByteString: flags loop 0x00..0x7F: S_OK %d, E_INVALIDARG %d, other %d\n",
           s_ok, inv, other);
}

/* Registers types on a bind context and prints the result. */
static void register_case(register_media_t f, IBindCtx *bc, const char *label,
                          UINT n, LPCSTR *types, CLSID *clsids, DWORD res)
{
    char hb[32];
    HRESULT hr = f(bc, n, types, clsids, res);
    hr_text(hr, hb);
    printf("RegisterMediaTypeClass: %s: %s\n", label, hb);
}

/* Finds a type and compares its CLSID with the expected one. */
static void find_case(find_media_t f, IBindCtx *bc, const char *label, LPCSTR type,
                      const CLSID *expected, DWORD res)
{
    CLSID out;
    char hb[32];
    HRESULT hr;
    memset(&out, 0xAA, sizeof(out));
    hr = f(bc, type, &out, res);
    hr_text(hr, hb);
    if (SUCCEEDED(hr)) {
        const char *rel;
        if (!expected) rel = "found";
        else if (memcmp(&out, expected, sizeof(out)) == 0) rel = "equal to expected";
        else rel = "different from expected";
        printf("FindMediaTypeClass: %s: %s, clsid %s\n", label, hb, rel);
    } else {
        int changed = memcmp(&out, "\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa", sizeof(out)) != 0;
        printf("FindMediaTypeClass: %s: %s, clsid %s\n", label, hb, changed ? "changed" : "unchanged");
    }
}

static void test_media(register_media_t reg, find_media_t find)
{
    IBindCtx *bc = NULL, *bc2 = NULL;
    HRESULT hr;
    static const char *one[] = {"text/x-gap-test"};
    static const char *two[] = {"text/x-gap-two-a", "text/x-gap-two-b"};
    static const char *with_null[] = {"text/x-gap-test", NULL};
    static const char *plain[] = {"text/plain"};
    static const char *empty_type[] = {""};
    CLSID c1[1], c2[2];

    hr = CreateBindCtx(0, &bc);
    if (FAILED(hr) || !bc) {
        printf("RegisterMediaTypeClass: bind context: not created\n");
        return;
    }
    hr = CreateBindCtx(0, &bc2);
    if (FAILED(hr) || !bc2) {
        printf("RegisterMediaTypeClass: second bind context: not created\n");
        bc2 = NULL;
    }

    c1[0] = clsid_a;
    c2[0] = clsid_b;
    c2[1] = clsid_c;

    register_case(reg, bc, "zero types", 0, (LPCSTR *)one, c1, 0);
    register_case(reg, bc, "NULL element in types", 2, (LPCSTR *)with_null, c2, 0);
    register_case(reg, bc, "one type", 1, (LPCSTR *)one, c1, 0);
    find_case(find, bc, "registered type", "text/x-gap-test", &clsid_a, 0);
    register_case(reg, bc, "two types", 2, (LPCSTR *)two, c2, 0);
    find_case(find, bc, "first of two", "text/x-gap-two-a", &clsid_b, 0);
    find_case(find, bc, "second of two", "text/x-gap-two-b", &clsid_c, 0);
    register_case(reg, bc, "override text/plain", 1, (LPCSTR *)plain, c1, 0);
    find_case(find, bc, "override text/plain", "text/plain", &clsid_a, 0);
    register_case(reg, bc, "register again with other CLSID", 1, (LPCSTR *)one, &c2[1], 0);
    find_case(find, bc, "registered twice", "text/x-gap-test", &clsid_c, 0);
    register_case(reg, bc, "empty type string", 1, (LPCSTR *)empty_type, c1, 0);
    register_case(reg, bc, "reserved 1", 1, (LPCSTR *)one, c1, 1);

    find_case(find, bc, "unregistered type", "text/x-gap-unknown", NULL, 0);
    find_case(find, bc, "reserved 1", "text/x-gap-test", &clsid_c, 1);
    find_case(find, bc, "empty type string", "", NULL, 0);
    if (bc2) {
        find_case(find, bc2, "other bind context", "text/x-gap-test", NULL, 0);
        find_case(find, bc2, "other bind context, text/plain", "text/plain", NULL, 0);
    }

    {
        CLSID out;
        HRESULT hr2;
        char hb[32];
        memset(&out, 0xAA, sizeof(out));
        hr2 = find(bc, NULL, &out, 0);
        hr_text(hr2, hb);
        printf("FindMediaTypeClass: NULL type: %s, clsid %s\n", hb,
               memcmp(&out, "\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa\xaa", sizeof(out)) ? "changed" : "unchanged");
    }

    if (bc2) bc2->lpVtbl->Release(bc2);
    bc->lpVtbl->Release(bc);
}

static void strchr_case(strchr_n_t f, const char *name, const char *label,
                        const WCHAR *s, WCHAR ch, UINT max)
{
    WCHAR *p = f(s, ch, max);
    if (!p) printf("%s: %s: match 0x%04X max %lu -> NULL\n", name, label, (unsigned)ch, (unsigned long)max);
    else printf("%s: %s: match 0x%04X max %lu -> index %d\n", name, label, (unsigned)ch,
                (unsigned long)max, (int)(p - (WCHAR *)s));
}

static void test_strchr_nw(strchr_n_t f)
{
    static const WCHAR hello[] = L"hello World";
    static const WCHAR abc[] = L"abc";
    static const WCHAR empty[] = L"";
    static const WCHAR cafe[] = L"caf\u00e9";
    static const WCHAR ab0cd[] = {'a', 'b', 0, 'c', 'd', 0};
    static const WCHAR ab[] = L"ab";
    strchr_case(f, "StrChrNW", "hello World", hello, 'o', 20);
    strchr_case(f, "StrChrNW", "hello World", hello, 'O', 20);
    strchr_case(f, "StrChrNW", "hello World", hello, 'o', 4);
    strchr_case(f, "StrChrNW", "hello World", hello, 'o', 5);
    strchr_case(f, "StrChrNW", "hello World", hello, 'o', 0);
    strchr_case(f, "StrChrNW", "hello World", hello, 'W', 1000);
    strchr_case(f, "StrChrNW", "hello World", hello, 'z', 1000);
    strchr_case(f, "StrChrNW", "hello World", hello, 0, 20);
    strchr_case(f, "StrChrNW", "ab NUL cd", ab0cd, 'c', 10);
    strchr_case(f, "StrChrNW", "abc", abc, 'c', 3);
    strchr_case(f, "StrChrNW", "abc", abc, 'c', 2);
    strchr_case(f, "StrChrNW", "empty string", empty, 'a', 5);
    strchr_case(f, "StrChrNW", "empty string", empty, 0, 5);
    strchr_case(f, "StrChrNW", "caf e-acute", cafe, 0x00E9, 10);
    strchr_case(f, "StrChrNW", "caf E-acute", cafe, 0x00C9, 10);
    strchr_case(f, "StrChrNW", "abc", abc, 0, 0);
    strchr_case(f, "StrChrNW", "ab", ab, 'b', 2);
}

static void test_strchr_niw(strchr_n_t f)
{
    static const WCHAR abc[] = L"abc";
    static const WCHAR empty[] = L"";
    static const WCHAR cafe[] = L"caf\u00e9";
    static const WCHAR cafeup[] = L"CAF\u00c9";
    static const WCHAR ab0cd[] = {'a', 'b', 0, 'c', 'd', 0};
    static const WCHAR hello[] = L"hello World";
    strchr_case(f, "StrChrNIW", "hello World", hello, 'O', 20);
    strchr_case(f, "StrChrNIW", "hello World", hello, 'o', 4);
    strchr_case(f, "StrChrNIW", "hello World", hello, 'w', 20);
    strchr_case(f, "StrChrNIW", "hello World", hello, 'z', 1000);
    strchr_case(f, "StrChrNIW", "hello World", hello, 0, 20);
    strchr_case(f, "StrChrNIW", "ab NUL cd", ab0cd, 'c', 10);
    strchr_case(f, "StrChrNIW", "abc", abc, 'C', 3);
    strchr_case(f, "StrChrNIW", "abc", abc, 'C', 2);
    strchr_case(f, "StrChrNIW", "empty string", empty, 'a', 1000);
    strchr_case(f, "StrChrNIW", "abc", abc, 0, 0);
    strchr_case(f, "StrChrNIW", "caf e-acute", cafe, 0x00C9, 10);
    strchr_case(f, "StrChrNIW", "CAF E-acute", cafeup, 0x00E9, 10);
}

int main(void)
{
    HMODULE urlmon, shlwapi;
    create_uri_mb_t create_uri;
    register_media_t reg;
    find_media_t find;
    strchr_n_t strchr_nw, strchr_niw;

    setvbuf(stdout, NULL, _IONBF, 0);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    urlmon = LoadLibraryA("urlmon.dll");
    if (!urlmon) {
        printf("urlmon.dll: not loaded\n");
        return 1;
    }
    create_uri = (create_uri_mb_t)GetProcAddress(urlmon, "CreateUriFromMultiByteString");
    if (!create_uri) printf("CreateUriFromMultiByteString: missing\n");
    else test_create_uri(create_uri);

    reg = (register_media_t)GetProcAddress(urlmon, "RegisterMediaTypeClass");
    find = (find_media_t)GetProcAddress(urlmon, "FindMediaTypeClass");
    if (!reg) printf("RegisterMediaTypeClass: missing\n");
    if (!find) printf("FindMediaTypeClass: missing\n");
    if (reg && find) test_media(reg, find);

    shlwapi = LoadLibraryA("shlwapi.dll");
    if (!shlwapi) {
        printf("shlwapi.dll: not loaded\n");
    } else {
        strchr_nw = (strchr_n_t)GetProcAddress(shlwapi, "StrChrNW");
        strchr_niw = (strchr_n_t)GetProcAddress(shlwapi, "StrChrNIW");
        if (!strchr_nw) printf("StrChrNW: missing\n");
        else test_strchr_nw(strchr_nw);
        if (!strchr_niw) printf("StrChrNIW: missing\n");
        else test_strchr_niw(strchr_niw);
    }

    CoUninitialize();
    return 0;
}
