/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests WSDUriEncode and WSDUriDecode on size limits, malformed UTF-8 escapes and surrogates. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>

typedef HRESULT (WINAPI *uri_fn)(LPCWSTR, DWORD, LPWSTR *, DWORD *);
typedef void (WINAPI *free_fn)(void *);

static uri_fn p_Enc, p_Dec;
static free_fn p_Free;

/* HRESULT name for the codes this test meets; other codes in hex. */
static const char *hrs(HRESULT h)
{
    static char buf[16];
    switch ((unsigned long)h) {
    case 0UL: return "S_OK";
    case 0x80004003UL: return "E_POINTER";
    case 0x80070057UL: return "E_INVALIDARG";
    case 0x80004005UL: return "E_FAIL";
    case 0x8007000EUL: return "E_OUTOFMEMORY";
    }
    sprintf(buf, "0x%08lX", (unsigned long)h);
    return buf;
}

/* Print n UTF-16 units as ASCII text, escaping anything else. */
static void pw(const WCHAR *s, DWORD n)
{
    DWORD i;
    printf("\"");
    for (i = 0; i < n; i++) {
        if (s[i] >= 0x20 && s[i] < 0x7f) putchar((int)s[i]);
        else printf("\\x%04x", (unsigned)s[i]);
    }
    printf("\"");
}

/* Fill a new buffer with n copies of one unit. */
static WCHAR *rep(WCHAR unit, DWORD n)
{
    WCHAR *p = malloc((n + 1) * sizeof(WCHAR));
    DWORD i;
    for (i = 0; i < n; i++) p[i] = unit;
    p[n] = 0;
    return p;
}

/* Run one call, print the result; show prints the output text. */
static void run(uri_fn fn, const char *name, const char *label, const WCHAR *src, DWORD cch, int show)
{
    WCHAR *out = (WCHAR *)1;
    DWORD cc = 0xAAAAAAAAu;
    HRESULT hr = fn(src, cch, &out, &cc);

    printf("%s: %s -> %s", name, label, hrs(hr));
    if (hr == S_OK && out && out != (WCHAR *)1) {
        printf(", cchOut %lu", (unsigned long)cc);
        if (show) { printf(", out "); pw(out, cc); }
        p_Free(out);
    } else {
        printf(", out %s", out == (WCHAR *)1 ? "untouched" : out ? "set" : "NULL");
        printf(", cchOut %s", cc == 0xAAAAAAAAu ? "untouched" : "written");
    }
    printf("\n");
}

static void test_encode(void)
{
    static const WCHAR nul_in[] = L"a\0b";
    static const WCHAR low_only[] = L"\xdc00";
    static const WCHAR high_a[] = L"\xd800" L"a";
    static const WCHAR high_high_low[] = L"\xd800\xd800\xdc00";
    WCHAR *big, *sp;

    big = rep(L'a', 8191);
    run(p_Enc, "WSDUriEncode", "8191 a cch 8191", big, 8191, 0);
    free(big);

    sp = rep(L' ', 2730);
    run(p_Enc, "WSDUriEncode", "2730 spaces (out 8190)", sp, 2730, 0);
    free(sp);

    sp = rep(L' ', 2731);
    run(p_Enc, "WSDUriEncode", "2731 spaces (out 8193)", sp, 2731, 0);
    free(sp);

    run(p_Enc, "WSDUriEncode", "embedded NUL a,0,b cch 3", nul_in, 3, 1);
    run(p_Enc, "WSDUriEncode", "lone low U+DC00", low_only, 1, 1);
    run(p_Enc, "WSDUriEncode", "high then a cch 2", high_a, 2, 1);
    run(p_Enc, "WSDUriEncode", "high high low cch 3", high_high_low, 3, 1);
}

static void test_decode(void)
{
    WCHAR *big;

    run(p_Dec, "WSDUriDecode", "%C0%80 cch 6", L"%C0%80", 6, 1);
    run(p_Dec, "WSDUriDecode", "%E0%80%80 cch 9", L"%E0%80%80", 9, 1);
    run(p_Dec, "WSDUriDecode", "%ED%A0%80 cch 9", L"%ED%A0%80", 9, 1);
    run(p_Dec, "WSDUriDecode", "%F4%90%80%80 cch 12", L"%F4%90%80%80", 12, 1);
    run(p_Dec, "WSDUriDecode", "%F0%80%80%80 cch 12", L"%F0%80%80%80", 12, 1);
    run(p_Dec, "WSDUriDecode", "%E2%82%41 cch 9", L"%E2%82%41", 9, 1);
    run(p_Dec, "WSDUriDecode", "%E2%41 cch 6", L"%E2%41", 6, 1);
    run(p_Dec, "WSDUriDecode", "%F0%9F%41 cch 9", L"%F0%9F%41", 9, 1);
    run(p_Dec, "WSDUriDecode", "%E2%82 at end cch 6", L"%E2%82", 6, 1);
    run(p_Dec, "WSDUriDecode", "%E2abc cch 6", L"%E2abc", 6, 1);
    run(p_Dec, "WSDUriDecode", "%E2%82%AC%41 cch 12", L"%E2%82%AC%41", 12, 1);

    big = rep(L'a', 8191);
    run(p_Dec, "WSDUriDecode", "8191 a cch 8191", big, 8191, 0);
    free(big);

    big = rep(L'a', 8192);
    run(p_Dec, "WSDUriDecode", "8192 a cch 8192", big, 8192, 0);
    free(big);

    big = malloc(8191 * sizeof(WCHAR));
    {
        DWORD i;
        for (i = 0; i + 2 < 8190; i += 3) { big[i] = L'%'; big[i + 1] = L'2'; big[i + 2] = L'0'; }
        big[8190] = 0;
        run(p_Dec, "WSDUriDecode", "%20 x2730 cch 8190", big, 8190, 0);
    }
    free(big);
}

int main(void)
{
    HMODULE hm = LoadLibraryA("wsdapi.dll");

    setvbuf(stdout, NULL, _IONBF, 0);
    if (!hm) { printf("wsdapi.dll: missing\n"); return 1; }
    p_Enc = (uri_fn)GetProcAddress(hm, "WSDUriEncode");
    p_Dec = (uri_fn)GetProcAddress(hm, "WSDUriDecode");
    p_Free = (free_fn)GetProcAddress(hm, "WSDFreeLinkedMemory");
    if (!p_Enc || !p_Dec || !p_Free) { printf("URI functions missing\n"); return 1; }

    test_encode();
    test_decode();
    return 0;
}
